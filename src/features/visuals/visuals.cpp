#include "features/visuals/visuals.h"

#include "overlay/bloom2d.h"

#include "core/log.h"
#include "features/misc/effects.h"
#include "features/misc/removals.h"
#include "features/misc/worldcolor.h"
#include "features/misc/scene.h"
#include "features/misc/viewmodel.h"
#include "features/skins/econ.h"
#include "features/skins/skins.h"
#include "features/visuals/chams.h"
#include "features/visuals/grenades.h"
#include "features/visuals/glow.h"
#include "sdk/offsets.h"
#include "overlay/scale.h"
#include "menu/fonts.hpp"
#include "menu/theme.h"

#include <windows.h>

#include <cfloat>
#include <cmath>
#include <unordered_map>

#include <cmath>

namespace vsp::visuals {

namespace {

constexpr int k_controllers = 64;
constexpr std::size_t k_bonestride = 0x20;
constexpr DWORD k_refresh_ms = 500;

std::uintptr_t module(const wchar_t* name) {
    return reinterpret_cast<std::uintptr_t>(GetModuleHandleW(name));
}

vec3 bone_position(const std::uintptr_t bones, int id) {
    return rd<vec3>(bones + k_bonestride * static_cast<std::size_t>(id));
}

struct cache_entry {
    std::uintptr_t controller = 0;
    std::uintptr_t pawn = 0;
    std::uintptr_t scene = 0;
    std::uintptr_t bones = 0;
    std::uintptr_t weaponservices = 0;
    std::uintptr_t observerservices = 0;
    std::uintptr_t moneyservices = 0;
    char name[64]{};
    bool hasname = false;
    DWORD stamp = 0;
};

cache_entry g_cache[k_controllers + 1];
scene_state g_state;

void refresh_entry(cache_entry& entry, std::uintptr_t system, int index) {
    entry = cache_entry{};
    entry.controller = entity_at(system, index);
    if (!entry.controller) return;

    const std::uint32_t handle = rd<std::uint32_t>(entry.controller + off::controller::playerpawn);
    entry.pawn = entity_from_handle(system, handle);
    if (!entry.pawn) return;

    entry.scene = rd<std::uintptr_t>(entry.pawn + off::entity::gamescenenode);
    if (entry.scene) entry.bones = rd<std::uintptr_t>(entry.scene + off::scene::bones);
    entry.weaponservices = rd<std::uintptr_t>(entry.pawn + off::pawn::weaponservices);
    entry.observerservices = rd<std::uintptr_t>(entry.pawn + off::pawn::observerservices);
    entry.moneyservices = rd<std::uintptr_t>(entry.controller + off::controller::money);

    char raw[64]{};
    if (safe_copy(raw, entry.controller + off::controller::rawname, sizeof(raw) - 1)) {
        raw[sizeof(raw) - 1] = '\0';
        if (raw[0] >= 0x20 && raw[0] <= 0x7E) {
            std::memcpy(entry.name, raw, sizeof(entry.name));
            entry.hasname = true;
        }
    }
}

}

const scene_state& state() { return g_state; }

bool write_bytes(std::uintptr_t address, const void* source, std::size_t size) {
    if (!address || address < 0x10000 || !source || !size) return false;
    __try {
        std::memcpy(reinterpret_cast<void*>(address), source, size);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

bool safe_copy(void* destination, std::uintptr_t source, std::size_t size) {
    if (!source || source < 0x10000 || source > 0x7FFFFFFFFFFFULL) return false;
    if (!destination || !size) return false;
    __try {
        std::memcpy(destination, reinterpret_cast<const void*>(source), size);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

std::uintptr_t entity_at(std::uintptr_t system, int index) {
    if (index <= 0) return 0;

    const std::uintptr_t chunk = rd<std::uintptr_t>(system + 0x10 + 8 * (index >> 9));
    if (!chunk) return 0;
    const std::uintptr_t identity = chunk + 0x70 * (index & 0x1FF);
    return rd<std::uintptr_t>(identity);
}

float smooth_bar_fraction(std::uintptr_t subject, float target, bool smooth) {
    static std::unordered_map<std::uintptr_t, float> values;
    if (!smooth) {
        values[subject] = target;
        return target;
    }
    if (values.size() > 256) values.clear();

    auto found = values.find(subject);
    float& value =
        found == values.end() ? values.emplace(subject, target).first->second : found->second;

    const float dt = std::min(ImGui::GetIO().DeltaTime, 0.1f);
    value += (target - value) * std::min(1.0f, dt * 9.0f);
    if (std::abs(target - value) < 0.002f) value = target;
    return value;
}

std::uintptr_t entity_from_handle(std::uintptr_t system, std::uint32_t handle) {
    if (!handle || handle == 0xFFFFFFFF) return 0;
    return entity_at(system, static_cast<int>(handle & 0x7FFF));
}

std::uint16_t item_definition(std::uintptr_t entity) {
    if (!entity) return 0;
    const std::uintptr_t view = entity + off::econ::attributemanager + off::econ::item;
    return rd<std::uint16_t>(view + off::econ::itemdef);
}

std::uintptr_t active_weapon(const player& p) {
    if (!p.weaponservices) return 0;
    return entity_from_handle(p.system,
                              rd<std::uint32_t>(p.weaponservices +
                                                off::weaponservices::activeweapon));
}

bool world_to_screen(const matrix& view, const vec3& point, ImVec2& out) {
    const float w = view.m[12] * point.x + view.m[13] * point.y + view.m[14] * point.z + view.m[15];
    if (w < 0.01f) return false;
    const float x = view.m[0] * point.x + view.m[1] * point.y + view.m[2] * point.z + view.m[3];
    const float y = view.m[4] * point.x + view.m[5] * point.y + view.m[6] * point.z + view.m[7];
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    out.x = size.x * 0.5f + (x / w) * (size.x * 0.5f);
    out.y = size.y * 0.5f - (y / w) * (size.y * 0.5f);
    return true;
}

ImFont* esp_font() {
    int slot = ::ui::text_fonts::inter_500_10;
    if (cfg().text_font == 1)
        slot = ::ui::text_fonts::actay_wide_700_15;
    else if (cfg().text_font == 2)
        slot = ::ui::text_fonts::minecraft_16;
    ImFont* font = ::ui::slot_font(slot);
    return font ? font : ImGui::GetFont();
}

namespace {

bool g_preview_text = false;

float preview_text_floor(float size) {

    const float floor = 13.0f;
    if (!g_preview_text) return size;
    return size * 1.3f < floor ? floor : size * 1.3f;
}

}

void esp_set_preview(bool value) { g_preview_text = value; }

static float esp_text_size_px() {
    const float size = preview_text_floor(
        scale::px(cfg().text_size < 6.0f ? 6.0f : cfg().text_size) * esp_text_scale());
    return size < 1.0f ? 1.0f : std::roundf(size);
}

ImVec2 text_size(const char* value) {
    if (!value || !*value) return ImVec2{};
    ImFont* font = esp_font();
    const float size = esp_text_size_px();
    ImVec2 out = font ? font->CalcTextSizeA(size, FLT_MAX, 0.0f, value)
                      : ImGui::CalcTextSize(value);

    if (cfg().text_outline || g_preview_text) {
        out.x += 2.0f;
        out.y += 2.0f;
    }
    return out;
}

float text_height() {
    const float size = preview_text_floor(
        scale::px((cfg().text_size < 6.0f ? 6.0f : cfg().text_size) + 2.0f) * esp_text_scale());
    const float rounded = size < 1.0f ? 1.0f : std::roundf(size);
    return (cfg().text_outline || g_preview_text) ? rounded + 2.0f : rounded;
}

void text(ImDrawList* dl, ImVec2 pos, ImU32 color, const char* value) {
    if (!dl || !value || !*value) return;
    ImFont* font = esp_font();
    const float size = esp_text_size_px();

    const ImVec2 anchored{ std::floorf(pos.x), std::floorf(pos.y) };

    const auto draw = [&](ImVec2 at, ImU32 col) {
        ImVec2 pixel{ at.x, at.y };
        if (font) dl->AddText(font, size, pixel, col, value);
        else dl->AddText(pixel, col, value);
    };

    const int alpha = static_cast<int>((color >> IM_COL32_A_SHIFT) & 0xFF);
    const bool outline = cfg().text_outline || g_preview_text;
    if (alpha > 0 && outline) {

        float ring = (size - 7.0f) / 9.0f;
        ring = ring < 0.45f ? 0.45f : ring > 1.0f ? 1.0f : ring;

        if (g_preview_text) ring = 1.0f;
        const ImU32 ring_colour = IM_COL32(0, 0, 0, static_cast<int>(alpha * ring));
        draw(ImVec2(anchored.x - 1.0f, anchored.y), ring_colour);
        draw(ImVec2(anchored.x + 1.0f, anchored.y), ring_colour);
        draw(ImVec2(anchored.x, anchored.y - 1.0f), ring_colour);
        draw(ImVec2(anchored.x, anchored.y + 1.0f), ring_colour);
    } else if (alpha > 0) {
        draw(ImVec2(anchored.x + 1.0f, anchored.y + 1.0f),
             IM_COL32(0, 0, 0, alpha * 3 / 5));
    }

    draw(anchored, color);
}

settings& cfg() {
    static settings value;
    return value;
}

cached_info cached_at(int index) {
    cached_info info{};
    if (index <= 0 || index > k_controllers) return info;
    const cache_entry& entry = g_cache[index];
    info.pawn = entry.pawn;
    info.observerservices = entry.observerservices;
    if (entry.hasname) info.name = entry.name;
    return info;
}

namespace {

const char* weapon_label(int def) {
    switch (def) {
    case 1: return "deagle";
    case 2: return "elite";
    case 3: return "fiveseven";
    case 4: return "glock";
    case 7: return "ak47";
    case 8: return "aug";
    case 9: return "awp";
    case 10: return "famas";
    case 11: return "g3sg1";
    case 13: return "galil";
    case 14: return "m249";
    case 16: return "m4a4";
    case 17: return "mac10";
    case 19: return "p90";
    case 23: return "mp5";
    case 24: return "ump45";
    case 25: return "xm1014";
    case 26: return "bizon";
    case 27: return "mag7";
    case 28: return "negev";
    case 29: return "sawedoff";
    case 30: return "tec9";
    case 31: return "zeus";
    case 32: return "p2000";
    case 33: return "mp7";
    case 34: return "mp9";
    case 35: return "nova";
    case 36: return "p250";
    case 38: return "scar20";
    case 39: return "sg556";
    case 40: return "ssg08";
    case 60: return "m4a1-s";
    case 61: return "usp-s";
    case 63: return "cz75";
    case 64: return "revolver";
    default: return "weapon";
    }
}

const char* grenade_label(int def) {
    switch (def) {
    case 43: return "flashbang";
    case 44: return "hegrenade";
    case 45: return "smoke";
    case 46: return "molotov";
    case 47: return "decoy";
    case 48: return "incgrenade";
    default: return "grenade";
    }
}

int item_kind(int def) {
    if (def == 49) return 0;
    if (def >= 43 && def <= 48) return 2;

    if (def <= 0 || def > 64) return -1;
    if (def == 42 || def == 59) return -1;
    return 1;
}

bool weapon_carried(std::uintptr_t system, std::uintptr_t pawn, std::uintptr_t weapon) {
    const std::uintptr_t services = rd<std::uintptr_t>(pawn + off::pawn::weaponservices);
    if (!services) return false;
    const int count = rd<int>(services + off::weaponservices::myweapons);
    const std::uintptr_t list =
        rd<std::uintptr_t>(services + off::weaponservices::myweapons + 8);
    if (!list || count <= 0 || count > 64) return false;
    for (int i = 0; i < count; ++i) {
        if (entity_from_handle(system, rd<std::uint32_t>(list + 4 * i)) == weapon) return true;
    }
    return false;
}

bool sane_hull(const vec3& mins, const vec3& maxs) {
    const float ex = maxs.x - mins.x;
    const float ey = maxs.y - mins.y;
    const float ez = maxs.z - mins.z;
    if (!std::isfinite(mins.x) || !std::isfinite(mins.y) || !std::isfinite(mins.z)) return false;
    if (!std::isfinite(maxs.x) || !std::isfinite(maxs.y) || !std::isfinite(maxs.z)) return false;
    return ex > 0.5f && ey > 0.5f && ez > 0.25f && ex < 120.0f && ey < 120.0f && ez < 120.0f;
}

vec3 rotate_hull(const vec3& local, const vec3& angles) {
    constexpr float deg = 3.14159265358979f / 180.0f;
    const float sp = std::sin(angles.x * deg), cp = std::cos(angles.x * deg);
    const float sy = std::sin(angles.y * deg), cy = std::cos(angles.y * deg);
    const float sr = std::sin(angles.z * deg), cr = std::cos(angles.z * deg);

    const float fx = cp * cy, fy = cp * sy, fz = -sp;
    const float rx = sr * sp * cy - cr * sy, ry = sr * sp * sy + cr * cy, rz = sr * cp;
    const float ux = cr * sp * cy + sr * sy, uy = cr * sp * sy - sr * cy, uz = cr * cp;

    return vec3{ local.x * fx + local.y * rx + local.z * ux,
                 local.x * fy + local.y * ry + local.z * uy,
                 local.x * fz + local.y * rz + local.z * uz };
}

bool collect_world_items() {
    settings& s = cfg();
    const bool chams_on = s.cham_c4.enabled || s.cham_weapon_drop.enabled || s.cham_grenade.enabled;
    if (!s.items_c4 && !s.items_weapons && !s.items_grenades && !chams_on) return false;
    if (!g_state.system) return false;

    const std::uintptr_t system = g_state.system;
    const int start = k_controllers + 1;
    for (int index = start; index < 4096; ++index) {
        const std::uintptr_t ent = entity_at(system, index);
        if (!ent) continue;

        const int def = item_definition(ent);
        const int kind = item_kind(def);
        if (kind < 0) continue;

        const std::uint32_t owner = rd<std::uint32_t>(ent + off::entity::ownerentity);
        if (owner && owner != 0xFFFFFFFF) {
            const std::uintptr_t parent = entity_from_handle(system, owner);
            if (parent && weapon_carried(system, parent, ent)) continue;
        }

        const std::uintptr_t scene = rd<std::uintptr_t>(ent + off::entity::gamescenenode);
        if (!scene) continue;
        const vec3 origin = rd<vec3>(scene + off::scene::origin);
        if (origin.x == 0.0f && origin.y == 0.0f && origin.z == 0.0f) continue;

        if (g_state.item_count >= 192) break;
        world_item& item = g_state.items[g_state.item_count++];
        item.entity = ent;
        item.kind = kind;
        item.def = def;
        item.origin = origin;

        const vec3 mins = rd<vec3>(ent + off::entity::collision + 0x40);
        const vec3 maxs = rd<vec3>(ent + off::entity::collision + 0x4C);
        if (sane_hull(mins, maxs)) {
            item.mins = mins;
            item.maxs = maxs;
            item.hull = true;
        }
        item.angles = rd<vec3>(scene + off::scene::rotation);
    }
    static int last_count = -1;
    static int tick = 0;
    if (g_state.item_count != last_count || ++tick % 300 == 0) {
        log::write("items: c4=%d weapons=%d grenades=%d found=%d", s.items_c4 ? 1 : 0,
                   s.items_weapons ? 1 : 0, s.items_grenades ? 1 : 0, g_state.item_count);
        last_count = g_state.item_count;
    }
    return g_state.item_count > 0;
}

void draw_world_items() {
    settings& s = cfg();
    if (!g_state.item_count) return;

    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    for (int i = 0; i < g_state.item_count; ++i) {
        const world_item& item = g_state.items[i];

        bool on = false;
        cham_layer layer{};
        item_box box{};
        const char* label = "";
        if (item.kind == 0) {
            on = s.items_c4;
            layer = s.cham_c4;
            box = s.box_c4;
            label = "c4";
        } else if (item.kind == 1) {
            on = s.items_weapons;
            layer = s.cham_weapon_drop;
            box = s.box_weapon;
            label = weapon_label(item.def);
        } else {
            on = s.items_grenades;
            layer = s.cham_grenade;
            box = s.box_grenade;
            label = grenade_label(item.def);
        }
        const bool show_name = on || s.item_names;
        if (!show_name && !box.enabled) continue;

        vec3 mins = item.mins;
        vec3 maxs = item.maxs;
        if (!item.hull) {
            if (item.kind == 0) {
                mins = vec3{ -7.0f, -6.0f, -2.0f };
                maxs = vec3{ 7.0f, 6.0f, 8.0f };
            } else if (item.kind == 1) {
                mins = vec3{ -15.0f, -4.0f, -2.0f };
                maxs = vec3{ 15.0f, 4.0f, 4.0f };
            } else {
                mins = vec3{ -3.0f, -3.0f, -1.0f };
                maxs = vec3{ 3.0f, 3.0f, 3.0f };
            }
        }

        ImVec2 corner[8]{};
        bool valid[8]{};
        float top_y = FLT_MAX;
        float centre_x = 0.0f;
        int shown = 0;
        for (int c = 0; c < 8; ++c) {
            const vec3 local{ (c & 1) ? maxs.x : mins.x, (c & 2) ? maxs.y : mins.y,
                              (c & 4) ? maxs.z : mins.z };
            const vec3 turned = rotate_hull(local, item.angles);
            const vec3 world{ item.origin.x + turned.x, item.origin.y + turned.y,
                              item.origin.z + turned.z };
            valid[c] = world_to_screen(g_state.view, world, corner[c]);
            if (!valid[c]) continue;
            top_y = corner[c].y < top_y ? corner[c].y : top_y;
            centre_x += corner[c].x;
            ++shown;
        }
        if (shown < 2) continue;
        centre_x /= static_cast<float>(shown);

        ImU32 colour = layer.color;
        if ((colour & 0xFF000000u) < 0x60000000u) colour |= 0xC0000000u;

        ImU32 box_colour = box.color;
        if ((box_colour & 0xFF000000u) < 0x60000000u) box_colour |= 0xC0000000u;

        static const int edges[12][2] = { { 0, 1 }, { 1, 3 }, { 3, 2 }, { 2, 0 }, { 4, 5 }, { 5, 7 },
                                          { 7, 6 }, { 6, 4 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };

        if (box.enabled) {
            for (const auto& edge : edges)
                if (valid[edge[0]] && valid[edge[1]])
                    dl->AddLine(corner[edge[0]], corner[edge[1]], IM_COL32(0, 0, 0, 190),
                                scale::px_min(3.0f));
            for (const auto& edge : edges)
                if (valid[edge[0]] && valid[edge[1]])
                    dl->AddLine(corner[edge[0]], corner[edge[1]], box_colour,
                                scale::px_min(1.4f));
        }

        if (!show_name) continue;

        const ImVec2 size = text_size(label);
        text(dl, ImVec2(centre_x - size.x * 0.5f, top_y - size.y - scale::px(3.0f)), colour,
             label);
    }
}

}

void render() {
    {
        static DWORD last = 0;
        const DWORD now = GetTickCount();
        if (!skins::econ::ready() && now - last > 1000) {
            last = now;
            skins::econ::init();
        }
    }

    settings& s = cfg();

    const std::uintptr_t client = module(L"client.dll");
    if (!client) return;
    const std::uintptr_t system = rd<std::uintptr_t>(client + off::client::entitylist);
    if (!system) return;

    const std::uintptr_t local = rd<std::uintptr_t>(client + off::client::playerpawn);
    if (!local) return;
    const int localteam = rd<std::uint8_t>(local + off::entity::team);

    world w{};
    w.client = client;
    w.system = system;
    w.view = rd<matrix>(client + off::client::viewmatrix);

    g_state = scene_state{};
    g_state.client = client;
    g_state.system = system;
    g_state.local = local;
    g_state.localteam = localteam;
    g_state.view = w.view;

    LARGE_INTEGER frequency{}, start{}, finish{};
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&start);

    esp_set_text_scale(1.0f);
    collect_world_items();

    const DWORD now = GetTickCount();
    int controllers = 0;
    int pawns = 0;
    int drawn = 0;
    for (int index = 1; index <= k_controllers; ++index) {
        cache_entry& entry = g_cache[index];

        const std::uintptr_t scene_now =
            entry.pawn ? rd<std::uintptr_t>(entry.pawn + off::entity::gamescenenode) : 0;
        if (!entry.pawn || !scene_now || now - entry.stamp > k_refresh_ms) {
            refresh_entry(entry, system, index);
            entry.stamp = now;
        }
        if (!entry.pawn) continue;
        ++controllers;

        const std::uintptr_t pawn = entry.pawn;
        const std::uintptr_t scene = entry.scene;
        if (!scene) continue;
        if (pawn == local) continue;

        const int team = rd<std::uint8_t>(pawn + off::entity::team);
        if (team != 2 && team != 3) continue;

        const int health = rd<int>(pawn + off::entity::health);
        if (health <= 0 || health > 100) continue;

        if (rd<std::uint8_t>(scene + off::scene::dormant)) continue;

        player p{};
        p.index = index;
        p.pawn = pawn;
        p.controller = entry.controller;
        p.system = system;
        p.weaponservices = entry.weaponservices;
        p.moneyservices = entry.moneyservices;
        if (entry.hasname) {
            std::memcpy(p.name, entry.name, sizeof(p.name));
            p.hasname = true;
        }
        p.steamid = entry.controller
                        ? rd<std::uint64_t>(entry.controller + off::controller::steamid)
                        : 0;
        p.health = health;
        p.armor = rd<int>(pawn + off::pawn::armorvalue);
        p.team = team;
        p.view = w.view;
        p.origin = rd<vec3>(scene + off::scene::origin);

        const std::uintptr_t bones = entry.bones;
        if (bones) {
            const vec3 headpos = bone_position(bones, bone_head);
            if (headpos.x != 0.0f || headpos.y != 0.0f || headpos.z != 0.0f) {
                p.hasbones = true;
                for (int b = 0; b < bone_count; ++b) p.bone[b] = bone_position(bones, b);
            }
        }

        if (g_state.count < k_controllers) g_state.players[g_state.count++] = p;
        ++pawns;

        if (s.teamcheck && team == localteam) continue;

        vec3 head = p.hasbones ? p.bone[bone_head] : p.origin;
        vec3 lfoot = p.hasbones ? p.bone[bone_lfoot] : p.origin;
        vec3 rfoot = p.hasbones ? p.bone[bone_rfoot] : p.origin;

        if (lfoot.x == 0.0f && lfoot.y == 0.0f && lfoot.z == 0.0f) lfoot = p.origin;
        if (rfoot.x == 0.0f && rfoot.y == 0.0f && rfoot.z == 0.0f) rfoot = p.origin;

        if (!p.hasbones) head.z += 68.0f;
        head.z += 9.0f;

        vec3 ground = p.origin;
        ground.z -= 2.0f;

        ImVec2 head_screen{};
        ImVec2 lfoot_screen{};
        ImVec2 rfoot_screen{};
        ImVec2 ground_screen{};
        if (!world_to_screen(w.view, head, head_screen)) continue;
        if (!world_to_screen(w.view, lfoot, lfoot_screen)) continue;
        if (!world_to_screen(w.view, rfoot, rfoot_screen)) continue;
        if (!world_to_screen(w.view, ground, ground_screen)) continue;

        float foot_y = lfoot_screen.y > rfoot_screen.y ? lfoot_screen.y : rfoot_screen.y;
        if (ground_screen.y > foot_y) foot_y = ground_screen.y;
        foot_y += scale::px(2.0f);
        p.top = head_screen;
        p.feet = ImVec2(head_screen.x, foot_y);

        p.height = p.feet.y - p.top.y;
        if (p.height < scale::px(4.0f) || p.height > scale::px(1200.0f)) continue;
        p.width = p.height * 0.7f;
        p.onscreen = true;

        ++drawn;

        float factor = p.height / scale::px(170.0f);
        if (factor < 0.9f) factor = 0.9f;
        if (factor > 1.15f) factor = 1.15f;
        esp_set_text_scale(factor);

        esp_reset_text_slots();
        if (s.box) draw_box(p);
        if (s.skeleton) draw_skeleton(p);
        if (s.health) draw_health(p);
        if (s.armor) draw_armor(p);
        if (s.name) draw_name(p);
        if (s.flags) draw_flags(p);
        if (s.head_circle && p.hasbones) draw_head_circle(p);
        if (s.avatar) {
            avatar_request(p.steamid);
            draw_avatar(p);
        }
        if (s.defusing || s.planting || s.reloading) draw_indicators(p);
        if (s.sound) sound_tick(p);
    }

    esp_set_text_scale(1.0f);
    if (s.spectators) draw_spectators(w);
    draw_world_items();
    bloom2d::begin_frame(true);
    grenades::render();
    grenades::on_render();

    chams::update_targets();
    ::vsp::misc::tick_removals();
    ::vsp::misc::tick_world_colour(system);
    ::vsp::viewmodel::tick();
    effects::tick();
    skins::tick();
    apply_glow();
    effects::render();

    QueryPerformanceCounter(&finish);
    const double elapsed_ms =
        1000.0 * static_cast<double>(finish.QuadPart - start.QuadPart) /
        static_cast<double>(frequency.QuadPart);

    static double total_ms = 0.0;
    static int samples = 0;
    static int frame = 0;
    total_ms += elapsed_ms;
    ++samples;
    if (++frame % 300 == 0) {
        log::write("visuals: controllers=%d pawns=%d drawn=%d localteam=%d avg=%.3fms",
                   controllers, pawns, drawn, localteam, total_ms / samples);
        total_ms = 0.0;
        samples = 0;
    }
}

}
