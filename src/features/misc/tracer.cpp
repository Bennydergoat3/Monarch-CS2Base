#include "features/misc/tracer.h"

#include "core/detour.h"
#include "features/hud/hud.h"
#include "features/misc/deatheffect.h"
#include "features/misc/sounds.h"
#include "core/log.h"
#include "core/pattern.h"
#include "features/visuals/visuals.h"
#include "sdk/offsets.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace vsp::tracer {

namespace {

using create_interface_fn = void*(__fastcall*)(const char* name, int* return_code);
using add_listener_fn = bool(__fastcall*)(void* self, void* listener, const char* name,
                                          bool server_side);
using fire_event_fn = void*(__fastcall*)(void* self, void* event);
using get_controller_fn = std::uintptr_t(__fastcall*)(std::uintptr_t self, const void* key);
using get_float_fn = float(__fastcall*)(std::uintptr_t self, const char* name,
                                        float default_value);
using get_int_fn = int(__fastcall*)(std::uintptr_t self, const char* name,
                                    int default_value);

struct key_t {
    std::uintptr_t hash;
    const char* str;
};

constexpr int k_max_listeners = 4;

struct event_slot {
    void** vtable;
    int debug_id;
    void (*handler)(void*);
};

event_slot g_slots[k_max_listeners]{};
int g_slot_count = 0;
void* g_listener_vtable[3]{};

struct shot_line {
    visuals::vec3 start{};
    visuals::vec3 impact[ 8 ]{};
    int impact_count = 0;
    float time = 0.0f;
};

struct impact_t {
    visuals::vec3 position{};
    float time = 0.0f;
};

constexpr int k_max_buffered = 16;
constexpr int k_max_tracers = 64;
constexpr int k_max_impacts = 64;

impact_t g_buffered[k_max_buffered]{};
int g_buffered_count = 0;
visuals::vec3 g_eye{};
float g_buffered_time = -1.0f;

shot_line g_tracers[k_max_tracers]{};
int g_tracer_count = 0;

impact_t g_impacts[k_max_impacts]{};
int g_impact_count = 0;

volatile long g_lock = 0;

struct guard {
    guard() {
        while (InterlockedCompareExchange(&g_lock, 1, 0) != 0) YieldProcessor();
    }
    ~guard() { InterlockedExchange(&g_lock, 0); }
};

get_controller_fn g_get_controller = nullptr;
get_float_fn g_get_float = nullptr;
get_int_fn g_get_int = nullptr;
fire_event_fn g_dispatch_original = nullptr;
bool g_attempted = false;
bool g_registered = false;
unsigned long g_seen_events = 0;

float game_time() {
    const std::uintptr_t globals = visuals::rd<std::uintptr_t>(
        pattern::module_base("client.dll") + off::client::globalvars);
    if (!globals) return 0.0f;

    return visuals::rd<float>(globals + 0x30);
}

bool local_eye(visuals::vec3& out) {
    const std::uintptr_t base = pattern::module_base("client.dll");
    const std::uintptr_t pawn = visuals::rd<std::uintptr_t>(base + off::client::playerpawn);
    if (!pawn || !visuals::rd<int>(pawn + off::entity::health)) return false;

    const std::uintptr_t scene = visuals::rd<std::uintptr_t>(pawn + off::entity::gamescenenode);
    if (!scene) return false;

    visuals::vec3 origin{};
    visuals::vec3 offset{};
    if (!visuals::safe_copy(&origin, scene + off::scene::origin, sizeof(origin))) return false;
    if (!visuals::safe_copy(&offset, pawn + off::entity::viewoffset, sizeof(offset))) return false;

    out = visuals::vec3{ origin.x + offset.x, origin.y + offset.y, origin.z + offset.z };
    return true;
}

float dot(const visuals::vec3& a, const visuals::vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

float length(const visuals::vec3& v) { return std::sqrt(dot(v, v)); }

void push_tracer(const visuals::vec3& start, const visuals::vec3* impacts, int count,
                 float time) {
    const int limit = std::clamp(visuals::cfg().effects.tracer_max, 1, k_max_tracers);
    while (g_tracer_count >= limit) {
        std::memmove(&g_tracers[0], &g_tracers[1], sizeof(shot_line) * (k_max_tracers - 1));
        --g_tracer_count;
    }

    shot_line& shot = g_tracers[g_tracer_count++];
    shot = shot_line{};
    shot.start = start;
    shot.time = time;
    shot.impact_count = count > 8 ? 8 : (count < 0 ? 0 : count);
    for (int i = 0; i < shot.impact_count; ++i) shot.impact[i] = impacts[i];
}

void push_impact(const visuals::vec3& position, float time) {
    if (g_impact_count >= k_max_impacts) {
        std::memmove(&g_impacts[0], &g_impacts[1], sizeof(impact_t) * (k_max_impacts - 1));
        --g_impact_count;
    }
    g_impacts[g_impact_count++] = impact_t{ position, time };
}

void flush() {
    if (!g_buffered_count) return;

    const visuals::effects_settings& cfg = visuals::cfg().effects;
    const visuals::vec3 final_pos = g_buffered[g_buffered_count - 1].position;

    const visuals::vec3 ray{ final_pos.x - g_eye.x, final_pos.y - g_eye.y, final_pos.z - g_eye.z };
    const float ray_len = length(ray);
    if (ray_len < 0.1f) return;

    const visuals::vec3 dir{ ray.x / ray_len, ray.y / ray_len, ray.z / ray_len };

    visuals::vec3 corrected[8]{};
    int corrected_count = 0;
    for (int i = 0; i < g_buffered_count && corrected_count < 8; ++i) {
        const visuals::vec3 to{ g_buffered[i].position.x - g_eye.x,
                                g_buffered[i].position.y - g_eye.y,
                                g_buffered[i].position.z - g_eye.z };
        const float proj = dot(to, dir);
        const float along = proj > 0.0f ? proj : 0.0f;
        const visuals::vec3 point{ g_eye.x + dir.x * along, g_eye.y + dir.y * along,
                                   g_eye.z + dir.z * along };

        if (cfg.impacts) push_impact(point, g_buffered_time);
        corrected[corrected_count++] = point;
    }

    if (cfg.tracers && corrected_count) push_tracer(g_eye, corrected, corrected_count, g_buffered_time);
}

void on_bullet_impact(void* event_address) {
    const std::uintptr_t event = reinterpret_cast<std::uintptr_t>(event_address);
    if (!event) return;

    const key_t userid{ 0, "userid" };
    const std::uintptr_t controller = g_get_controller(event, &userid);

    const float x = g_get_float(event, "x", 0.0f);
    const float y = g_get_float(event, "y", 0.0f);
    const float z = g_get_float(event, "z", 0.0f);
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return;

    const std::uintptr_t local = visuals::rd<std::uintptr_t>(
        pattern::module_base("client.dll") + off::client::playercontroller);
    const bool mine = local ? controller == local : controller != 0;

    if (g_seen_events < 3) {
        ++g_seen_events;
        log::write("tracer: bullet_impact local=%p shooter=%p mine=%d at %.1f %.1f %.1f",
                   reinterpret_cast<void*>(local), reinterpret_cast<void*>(controller), mine ? 1 : 0,
                   x, y, z);
    }
    if (!mine) return;

    const float time = game_time();

    guard lock;

    if (time != g_buffered_time) {
        flush();
        g_buffered_count = 0;
        g_buffered_time = time;

        visuals::vec3 eye{};
        if (local_eye(eye)) g_eye = eye;
    }

    if (g_buffered_count >= k_max_buffered) g_buffered_count = 0;
    g_buffered[g_buffered_count++] = impact_t{ visuals::vec3{ x, y, z }, time };
}

void player_hurt_handler(void* event) {

    if (event) {
        const std::uintptr_t attacker = event_controller(event, "attacker");
        const std::uintptr_t victim = event_controller(event, "userid");
        const std::uintptr_t local = visuals::rd<std::uintptr_t>(
            pattern::module_base("client.dll") + off::client::playercontroller);
        const int damage = event_int(event, "dmg_health", 0);
        if (attacker && victim && local && attacker == local && attacker != victim && damage > 0)
            sounds::play_hit();
    }

    hud::on_player_hurt(event);
}

void bullet_impact_handler(void* event) {
    if (visuals::cfg().effects.tracers || visuals::cfg().effects.impacts) on_bullet_impact(event);
}

void* __fastcall fire_game_event(void* self, void* event) {
    __try {
        auto* slot = reinterpret_cast<event_slot*>(self);
        if (slot >= &g_slots[0] && slot < &g_slots[k_max_listeners] && slot->handler)
            slot->handler(event);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static bool once = false;
        if (!once) {
            once = true;
            log::write("tracer: fault inside event listener (contained)");
        }
    }
    return nullptr;
}

int __fastcall get_event_debug_id(void* self) {
    return reinterpret_cast<event_slot*>(self)->debug_id;
}

const char* event_name(std::uintptr_t event) {
    __try {
        void** table = *reinterpret_cast<void***>(event);
        using name_fn = const char*(__fastcall*)(void*);
        return reinterpret_cast<name_fn>(table[1])(reinterpret_cast<void*>(event));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void* __fastcall dispatch_hook(void* self, void* event) {
    __try {
        if (event) {
            const char* name = event_name(reinterpret_cast<std::uintptr_t>(event));
            if (name && std::strcmp(name, "bullet_impact") == 0) bullet_impact_handler(event);
            else if (name && std::strcmp(name, "player_death") == 0) death_effect::on_event(event);
            else if (name && std::strcmp(name, "player_hurt") == 0) player_hurt_handler(event);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static bool once = false;
        if (!once) {
            once = true;
            log::write("tracer: fault inside dispatch hook (contained)");
        }
    }
    return g_dispatch_original ? g_dispatch_original(self, event) : nullptr;
}

create_interface_fn create_interface(const char* module) {
    const HMODULE handle = GetModuleHandleA(module);
    if (!handle) return nullptr;
    return reinterpret_cast<create_interface_fn>(
        reinterpret_cast<void*>(GetProcAddress(handle, "CreateInterface")));
}

}

std::uintptr_t event_controller(void* event, const char* key) {
    if (!event || !g_get_controller) return 0;
    const key_t query{ 0, key };
    __try {
        return g_get_controller(reinterpret_cast<std::uintptr_t>(event), &query);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

float event_float(void* event, const char* key, float default_value) {
    if (!event || !g_get_float) return default_value;
    __try {
        return g_get_float(reinterpret_cast<std::uintptr_t>(event), key, default_value);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return default_value;
    }
}

int event_int(void* event, const char* key, int default_value) {
    if (!event || !g_get_int) return default_value;
    __try {
        return g_get_int(reinterpret_cast<std::uintptr_t>(event), key, default_value);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return default_value;
    }
}

float current_time() { return game_time(); }

bool install() {
    if (g_registered || g_dispatch_original) return true;
    if (g_attempted) return false;
    g_attempted = true;

    g_get_controller = reinterpret_cast<get_controller_fn>(pattern::find(
        "client.dll", "client.dll:488D05*????????4D8BF8488901+80~"));
    g_get_float = reinterpret_cast<get_float_fn>(pattern::find(
        "client.dll", "client.dll:>E8????????0F28D8895C2420"));
    g_get_int = reinterpret_cast<get_int_fn>(pattern::find(
        "client.dll", "client.dll:>E8????????3D00800000"));
    log::write("tracer: event getters controller=%p float=%p int=%p",
               reinterpret_cast<void*>(g_get_controller), reinterpret_cast<void*>(g_get_float),
               reinterpret_cast<void*>(g_get_int));
    if (!g_get_controller || !g_get_float) {
        log::write("tracer: event getters missing (controller=%p float=%p)",
                   reinterpret_cast<void*>(g_get_controller), reinterpret_cast<void*>(g_get_float));
        return false;
    }

    const std::uintptr_t base = pattern::module_base("client.dll");

    const std::uintptr_t dispatch = pattern::find(
        "client.dll", "client.dll:40535641544883EC30488BF2");

    std::uintptr_t slot = 0;
    for (std::uintptr_t cursor = 0; cursor < base + 0x4000000;) {
        const std::uintptr_t candidate = pattern::find_from(
            cursor, "client.dll", "client.dll:488B0D*????????488B01FF50??FFC3");
        if (!candidate) break;
        cursor = candidate + 1;

        const std::uintptr_t object = visuals::rd<std::uintptr_t>(candidate);
        if (object) {
            const std::uintptr_t table = visuals::rd<std::uintptr_t>(object);
            const std::uintptr_t entry = table ? visuals::rd<std::uintptr_t>(table + 8 * 8) : 0;
            if (dispatch && entry != dispatch) continue;
            if (!entry) continue;
        }

        slot = candidate;
        if (object) break;
    }

    void* manager = nullptr;
    for (int i = 0; i < 120 && !manager; ++i) {
        if (slot) manager = visuals::rd<void*>(slot);
        if (manager) break;

        if (i == 20) {
            create_interface_fn create = create_interface("client.dll");
            if (!create) create = create_interface("engine2.dll");
            if (create) manager = create("GameEventSystemClientV001", nullptr);
            if (manager) break;
        }
        Sleep(250);
    }
    if (!manager) {
        log::write("tracer: no game event manager (slot=+0x%llx value=%p)",
                   (unsigned long long)(slot ? slot - base : 0),
                   slot ? visuals::rd<void*>(slot) : nullptr);
        return false;
    }

    void** table = reinterpret_cast<void**>(visuals::rd<std::uintptr_t>(
        reinterpret_cast<std::uintptr_t>(manager)));
    if (!table || !table[3]) {
        log::write("tracer: manager %p has no vtable", manager);
        return false;
    }

    if (dispatch && reinterpret_cast<std::uintptr_t>(table[8]) != dispatch) {
        log::write("tracer: manager %p does not dispatch through FireEventClientSide (%p)",
                   manager, reinterpret_cast<void*>(dispatch));
        return false;
    }

    log::write("tracer: manager=%p slot=+0x%llx add_listener=+0x%llx dispatch=+0x%llx",
               manager, (unsigned long long)(slot ? slot - base : 0),
               (unsigned long long)(reinterpret_cast<std::uintptr_t>(table[3]) - base),
               (unsigned long long)(reinterpret_cast<std::uintptr_t>(table[8]) - base));

    auto add = reinterpret_cast<add_listener_fn>(table[3]);

    g_listener_vtable[0] = nullptr;
    g_listener_vtable[1] = reinterpret_cast<void*>(&fire_game_event);
    g_listener_vtable[2] = reinterpret_cast<void*>(&get_event_debug_id);

    const auto register_event = [&](const char* name, void (*handler)(void*)) {
        if (g_slot_count >= k_max_listeners) return false;

        event_slot& entry = g_slots[g_slot_count];
        entry.vtable = g_listener_vtable;
        entry.debug_id = g_slot_count + 1;
        entry.handler = handler;

        if (!add(manager, &entry, name, false)) return false;
        ++g_slot_count;
        return true;
    };

    const bool bullet_ok = register_event("bullet_impact", &bullet_impact_handler);
    const bool death_ok = register_event("player_death", &death_effect::on_event);
    const bool hurt_ok = register_event("player_hurt", &player_hurt_handler);
    g_registered = bullet_ok || death_ok || hurt_ok;

    log::write("tracer: listeners bullet_impact=%d player_death=%d player_hurt=%d",
               bullet_ok ? 1 : 0, death_ok ? 1 : 0, hurt_ok ? 1 : 0);

    if (g_registered) return true;

    log::write("tracer: AddListener refused, hooking FireEventClientSide");
    if (!table[8]) return false;

    void* original = nullptr;
    if (!detour::install(table[8], reinterpret_cast<void*>(&dispatch_hook), &original)) {
        log::write("tracer: detour refused at %p", table[8]);
        return false;
    }
    g_dispatch_original = reinterpret_cast<fire_event_fn>(original);
    log::write("tracer: manager=%p dispatch hooked at %p", manager, table[8]);
    return true;
}

namespace {

ImU32 scaled(ImU32 color, float factor) {
    if (factor < 0.0f) factor = 0.0f;
    if (factor > 1.0f) factor = 1.0f;
    const auto alpha = static_cast<ImU32>(static_cast<float>((color >> 24) & 0xFF) * factor);
    return (color & 0x00FFFFFFu) | (alpha << 24);
}

void draw_tracers(ImDrawList* dl, const visuals::scene_state& st,
                  const visuals::effects_settings& cfg, float time) {
    const float duration = cfg.tracer_duration > 0.05f ? cfg.tracer_duration : 0.05f;
    const float thickness = cfg.tracer_thickness > 0.5f ? cfg.tracer_thickness : 1.5f;
    const float near_fade = cfg.tracer_fade_near;
    const float far_fade = cfg.tracer_fade_far > near_fade + 1.0f
        ? cfg.tracer_fade_far : near_fade + 1.0f;

    visuals::vec3 camera{};
    (void)local_eye(camera);

    static constexpr int faces[6][4]{
        { 0, 4, 6, 2 }, { 1, 3, 7, 5 }, { 0, 1, 5, 4 },
        { 2, 6, 7, 3 }, { 0, 2, 3, 1 }, { 4, 5, 7, 6 },
    };
    static constexpr int edges[12][2]{
        { 0, 1 }, { 0, 2 }, { 0, 4 }, { 1, 3 }, { 1, 5 }, { 2, 3 },
        { 2, 6 }, { 3, 7 }, { 4, 5 }, { 4, 6 }, { 5, 7 }, { 6, 7 },
    };

    const auto clip_line = [&](const visuals::vec3& a, const visuals::vec3& b,
                               ImVec2& s0, ImVec2& s1) -> bool {
        const visuals::matrix& v = st.view;
        const auto tf = [&](const visuals::vec3& p, float& x, float& y, float& w) {
            x = v.m[0] * p.x + v.m[1] * p.y + v.m[2] * p.z + v.m[3];
            y = v.m[4] * p.x + v.m[5] * p.y + v.m[6] * p.z + v.m[7];
            w = v.m[12] * p.x + v.m[13] * p.y + v.m[14] * p.z + v.m[15];
        };
        float x0 = 0.f, y0 = 0.f, w0 = 0.f, x1 = 0.f, y1 = 0.f, w1 = 0.f;
        tf(a, x0, y0, w0);
        tf(b, x1, y1, w1);
        if (w0 < 0.01f && w1 < 0.01f) return false;
        if (w0 < 0.01f) {
            const float t = (0.01f - w0) / (w1 - w0);
            x0 += t * (x1 - x0); y0 += t * (y1 - y0); w0 = 0.01f;
        } else if (w1 < 0.01f) {
            const float t = (0.01f - w1) / (w0 - w1);
            x1 += t * (x0 - x1); y1 += t * (y0 - y1); w1 = 0.01f;
        }
        const ImVec2 size = ImGui::GetIO().DisplaySize;
        s0 = ImVec2(size.x * 0.5f * (1.f + x0 / w0), size.y * 0.5f * (1.f - y0 / w0));
        s1 = ImVec2(size.x * 0.5f * (1.f + x1 / w1), size.y * 0.5f * (1.f - y1 / w1));
        return true;
    };

    int write = 0;
    for (int i = 0; i < g_tracer_count; ++i) {
        const float elapsed = time - g_tracers[i].time;
        if (elapsed < 0.0f || elapsed > duration) continue;
        g_tracers[write++] = g_tracers[i];

        const shot_line& shot = g_tracers[write - 1];
        const float fade = std::pow(std::clamp(1.0f - elapsed / duration, 0.0f, 1.0f), 2.0f);
        const ImU32 base = scaled(cfg.tracer_color, fade);
        const int base_alpha = static_cast<int>((base >> 24) & 0xFFu);
        if (base_alpha <= 0) continue;

        if (cfg.tracer_cubes) {
            for (int k = 0; k < shot.impact_count; ++k) {
                const visuals::vec3& hole = shot.impact[k];
                ImVec2 screen[8]{};
                bool visible = true;
                for (int c = 0; c < 8 && visible; ++c) {
                    const visuals::vec3 corner{
                        hole.x + ((c & 1) ? cfg.tracer_cube_half : -cfg.tracer_cube_half),
                        hole.y + ((c & 2) ? cfg.tracer_cube_half : -cfg.tracer_cube_half),
                        hole.z + ((c & 4) ? cfg.tracer_cube_half : -cfg.tracer_cube_half),
                    };
                    visible = visuals::world_to_screen(st.view, corner, screen[c]);
                }
                if (!visible) continue;

                const int face_alpha = static_cast<int>(std::clamp(
                    cfg.tracer_cube_face_alpha * fade, 0.0f, 255.0f));
                const int edge_alpha = static_cast<int>(std::clamp(
                    static_cast<float>((cfg.tracer_cube_edge >> 24) & 0xFFu) * fade, 0.0f, 255.0f));
                const ImU32 face_color = (cfg.tracer_cube_edge & 0x00FFFFFFu)
                    | (static_cast<ImU32>(face_alpha) << 24);
                const ImU32 edge_color = (cfg.tracer_cube_edge & 0x00FFFFFFu)
                    | (static_cast<ImU32>(edge_alpha) << 24);
                const float edge_thickness = std::clamp(cfg.tracer_thickness * 0.75f, 1.0f, 3.0f);

                if (face_alpha > 0) {
                    const int front[3]{
                        camera.x >= hole.x ? 1 : 0,
                        camera.y >= hole.y ? 3 : 2,
                        camera.z >= hole.z ? 5 : 4 };
                    for (const int face : front) {
                        const ImVec2 quad[4]{ screen[faces[face][0]], screen[faces[face][1]],
                                              screen[faces[face][2]], screen[faces[face][3]] };
                        dl->AddConvexPolyFilled(quad, 4, face_color);
                    }
                }
                for (const auto& edge : edges)
                    dl->AddLine(screen[edge[0]], screen[edge[1]], edge_color, edge_thickness);
            }
        }

        if (cfg.tracer_line) {
            int furthest = 0;
            float best = -1.0f;
            for (int k = 0; k < shot.impact_count; ++k) {
                const float dx = shot.impact[k].x - shot.start.x;
                const float dy = shot.impact[k].y - shot.start.y;
                const float dz = shot.impact[k].z - shot.start.z;
                const float d = dx * dx + dy * dy + dz * dz;
                if (d > best) { best = d; furthest = k; }
            }
            if (shot.impact_count == 0 || best <= 1.0f) continue;

            const visuals::vec3& end = shot.impact[furthest];
            constexpr int steps = 24;
            visuals::vec3 prev = shot.start;
            for (int s = 1; s <= steps; ++s) {
                const float t = static_cast<float>(s) / static_cast<float>(steps);
                const visuals::vec3 cur{
                    shot.start.x + (end.x - shot.start.x) * t,
                    shot.start.y + (end.y - shot.start.y) * t,
                    shot.start.z + (end.z - shot.start.z) * t };

                const float mx = (prev.x + cur.x) * 0.5f - camera.x;
                const float my = (prev.y + cur.y) * 0.5f - camera.y;
                const float mz = (prev.z + cur.z) * 0.5f - camera.z;
                const float distance = std::sqrt(mx * mx + my * my + mz * mz);
                const float k = std::clamp((distance - near_fade) / (far_fade - near_fade),
                                           0.0f, 1.0f);
                const int alpha = static_cast<int>(static_cast<float>(base_alpha) * k);

                if (alpha > 0) {
                    ImVec2 s0{};
                    ImVec2 s1{};
                    if (clip_line(prev, cur, s0, s1)) {
                        if (cfg.tracer_bloom) {
                            const ImU32 glow = (base & 0x00FFFFFFu)
                                | (static_cast<ImU32>(alpha / 2) << 24);
                            dl->AddLine(s0, s1, glow, thickness * 2.5f);
                        }
                        const ImU32 segment = (base & 0x00FFFFFFu)
                            | (static_cast<ImU32>(alpha) << 24);
                        dl->AddLine(s0, s1, segment, thickness);
                    }
                }
                prev = cur;
            }
        }
    }
    g_tracer_count = write;
}

void draw_impacts(ImDrawList* dl, const visuals::scene_state& st,
                  const visuals::effects_settings& cfg, float time) {
    const float duration = cfg.impact_duration > 0.05f ? cfg.impact_duration : 0.05f;
    constexpr float half_size = 1.75f;

    static constexpr int faces[6][4]{
        { 0, 3, 2, 1 }, { 4, 5, 6, 7 }, { 0, 1, 5, 4 },
        { 2, 3, 7, 6 }, { 0, 4, 7, 3 }, { 1, 2, 6, 5 },
    };
    static constexpr int edges[12][2]{
        { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 }, { 4, 5 }, { 5, 6 },
        { 6, 7 }, { 7, 4 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 },
    };

    int write = 0;
    for (int i = 0; i < g_impact_count; ++i) {
        const float elapsed = time - g_impacts[i].time;
        if (elapsed < 0.0f || elapsed > duration) continue;
        g_impacts[write++] = g_impacts[i];

        const float progress = elapsed / duration;
        const float fade = 1.0f - progress * progress;
        if (fade <= 0.0f) continue;

        ImVec2 pts[8]{};
        bool visible = true;
        for (int c = 0; c < 8 && visible; ++c) {
            const visuals::vec3 corner{
                g_impacts[i].position.x + ((c & 1) ? half_size : -half_size),
                g_impacts[i].position.y + ((c & 2) ? half_size : -half_size),
                g_impacts[i].position.z + ((c & 4) ? half_size : -half_size),
            };
            visible = visuals::world_to_screen(st.view, corner, pts[c]);
        }
        if (!visible) continue;

        const ImU32 edge = scaled(cfg.impact_color, fade);
        const ImU32 fill = scaled(cfg.impact_color, fade * 0.25f);

        for (const auto& f : faces) {
            const ImVec2 quad[4]{ pts[f[0]], pts[f[1]], pts[f[2]], pts[f[3]] };
            dl->AddConvexPolyFilled(quad, 4, fill);
        }
        for (const auto& e : edges) dl->AddLine(pts[e[0]], pts[e[1]], edge, 1.0f);
    }
    g_impact_count = write;
}

}

void render() {
    const visuals::effects_settings& cfg = visuals::cfg().effects;
    if (!cfg.tracers && !cfg.impacts) return;

    const visuals::scene_state& st = visuals::state();
    if (!st.count || !st.local) return;

    const float time = game_time();

    guard lock;

    if (g_buffered_count && time != g_buffered_time) {
        flush();
        g_buffered_count = 0;
        g_buffered_time = -1.0f;
    }

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    if (cfg.tracers) draw_tracers(dl, st, cfg, time);
    if (cfg.impacts) draw_impacts(dl, st, cfg, time);
}

}
