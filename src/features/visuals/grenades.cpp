#include "features/visuals/grenades.h"

#include "overlay/bloom2d.h"

#include "core/log.h"
#include "core/pattern.h"
#include "core/cvar.h"
#include "features/visuals/visuals.h"
#include "sdk/offsets.h"

#include "imgui.h"

#include <windows.h>

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <mutex>

namespace vsp::grenades {

namespace {

settings g_settings;

enum grenade_kind : int {
    kind_smoke = 0,
    kind_molotov,
    kind_flash,
    kind_he,
    kind_decoy,
    kind_other,
    kind_count,
};

const char* kind_label(int kind) {
    switch (kind) {
    case kind_smoke: return "smoke";
    case kind_molotov: return "molotov";
    case kind_flash: return "flash";
    case kind_he: return "he";
    case kind_decoy: return "decoy";
    default: return "grenade";
    }
}

bool contains_ci(const char* haystack, const char* needle) {
    if (!haystack || !needle) return false;
    const std::size_t length = std::strlen(needle);
    for (const char* p = haystack; *p; ++p) {
        std::size_t i = 0;
        while (i < length && p[i]) {
            char a = p[i];
            char b = needle[i];
            if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
            if (a != b) break;
            ++i;
        }
        if (i == length) return true;
    }
    return false;
}

int classify(const char* name) {
    if (contains_ci(name, "smokegrenade")) return kind_smoke;
    if (contains_ci(name, "molotov") || contains_ci(name, "incendiary")) return kind_molotov;
    if (contains_ci(name, "flashbang")) return kind_flash;
    if (contains_ci(name, "hegrenade")) return kind_he;
    if (contains_ci(name, "decoy")) return kind_decoy;
    return kind_other;
}

bool entity_position(std::uintptr_t entity, visuals::vec3& out) {
    const std::uintptr_t node = visuals::rd<std::uintptr_t>(entity + off::entity::gamescenenode);
    if (!node) return false;
    return visuals::safe_copy(&out, node + off::scene::origin, sizeof(out));
}

constexpr std::uintptr_t k_weapon_type = 0x520;
constexpr std::uintptr_t k_throw_velocity = 0x858;
constexpr std::uintptr_t k_pin_pulled = 0x1F63;
constexpr std::uintptr_t k_throw_animating = 0x1F65;
constexpr std::uintptr_t k_throw_time = 0x1F68;
constexpr std::uintptr_t k_throw_strength = 0x1F70;

constexpr std::uint64_t k_mask_grenade = 0x1C200Bull;
constexpr int k_trace_type = 4;
constexpr int k_filter_type = 7;

constexpr float k_tick = 1.f / 64.f;
constexpr float k_gravity = 800.f * 0.4f;
constexpr float k_elasticity = 0.45f;
constexpr float k_radius = 2.f;
constexpr float k_degrees = 0.017453292f;
constexpr int k_path_points = 1026;
constexpr int k_sample_ticks = 1;
constexpr int k_bounce_slots = 64;
constexpr int k_maximum_ticks = 1024;
constexpr int k_contacts_per_tick = 4;
constexpr float k_collision_skin = 1.0f / 32.0f;

constexpr char k_trace_shape_sig[] =
    "48 89 54 24 ? 48 89 4C 24 ? 55 53 56 57 41 54 41 56 41 57 48 8D AC 24 F0 DB FF FF";
constexpr char k_filter_sig[] = "48 89 5C 24 ? 48 89 74 24 ? 57 48 83 EC ? 0F B6 41 ? 33 FF C7 41";

struct ray_shape {
    visuals::vec3 a;
    visuals::vec3 b;
    float radius;
    std::byte pad0[0x0C];
    std::uint8_t kind;
    std::byte pad1[7];
};

static_assert(sizeof(ray_shape) == 0x30, "ray shape");

struct trace_filter {
    std::byte data[0xA4];
};

struct game_trace {
    void* surface;
    std::uintptr_t hit_entity;
    void* hitbox_data;
    std::byte pad0[0x38];
    std::uint32_t contents;
    std::byte pad1[0x24];
    visuals::vec3 start;
    visuals::vec3 end;
    visuals::vec3 normal;
    visuals::vec3 position;
    std::byte pad2[0x4];
    float fraction;
    std::byte pad3[0x6];
    bool all_solid;
    std::byte pad4[0x8f];
};

static_assert(offsetof(game_trace, normal) == 0x90, "trace layout");
static_assert(offsetof(game_trace, fraction) == 0xAC, "trace layout");
static_assert(sizeof(game_trace) >= 0x140, "trace layout");

using filter_init_fn = void(__fastcall*)(trace_filter*, std::uintptr_t, std::uint64_t, std::uint8_t,
                                        int);
using trace_shape_fn = bool(__fastcall*)(void*, ray_shape*, visuals::vec3*, visuals::vec3*,
                                        trace_filter*, game_trace*);

filter_init_fn g_filter_init = nullptr;
trace_shape_fn g_trace_shape = nullptr;
int g_trace_state = 0;

bool trace_ready() {
    if (g_trace_state) return g_trace_state > 0;

    const std::uintptr_t shape = pattern::find("client.dll", k_trace_shape_sig);
    const std::uintptr_t filter = pattern::find("client.dll", k_filter_sig);
    if (!shape || !filter) {
        g_trace_state = -1;
        log::write("grenade predict: trace signatures not found (shape=%p filter=%p)",
                   reinterpret_cast<void*>(shape), reinterpret_cast<void*>(filter));
        return false;
    }

    g_trace_shape = reinterpret_cast<trace_shape_fn>(shape);
    g_filter_init = reinterpret_cast<filter_init_fn>(filter);
    g_trace_state = 1;
    log::write("grenade predict: trace ready (shape=%p filter=%p)",
               reinterpret_cast<void*>(shape), reinterpret_cast<void*>(filter));
    return true;
}

bool trace_sphere(std::uintptr_t pawn, const visuals::vec3& start, const visuals::vec3& end,
                  visuals::vec3& out_end, visuals::vec3& out_normal, float& out_fraction,
                  bool& out_sky) {
    out_end = end;
    out_normal = { 0.f, 0.f, 1.f };
    out_fraction = 1.f;
    out_sky = false;

    const std::uintptr_t client = visuals::state().client;
    if (!client || !pawn) return false;

    const std::uintptr_t world = visuals::rd<std::uintptr_t>(client + off::client::phys2world);
    if (!world) return false;

    trace_filter filter{};
    g_filter_init(&filter, pawn, k_mask_grenade, static_cast<std::uint8_t>(k_trace_type),
                  k_filter_type);

    ray_shape shape{};
    shape.b.x = k_radius;
    shape.kind = 1;

    visuals::vec3 from = start;
    visuals::vec3 to = end;

    game_trace result{};
    __try {
        g_trace_shape(reinterpret_cast<void*>(world), &shape, &from, &to, &filter, &result);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_trace_state = -1;
        log::write("grenade predict: trace faulted");
        return false;
    }

    float fraction = result.fraction;
    if (!(fraction >= 0.f) || fraction > 1.f) fraction = 1.f;

    out_fraction = fraction;
    out_normal = result.normal;
    out_sky = (result.contents & 0x8u) != 0;
    out_end = { start.x + (end.x - start.x) * fraction, start.y + (end.y - start.y) * fraction,
                start.z + (end.z - start.z) * fraction };
    return true;
}

int kind_from_def(std::uint16_t def) {
    switch (def) {
    case 43: return kind_flash;
    case 44: return kind_he;
    case 45: return kind_smoke;
    case 46: return kind_molotov;
    case 48: return kind_molotov;
    case 47: return kind_decoy;
    default: return kind_other;
    }
}

std::uintptr_t held_grenade(std::uintptr_t system, std::uintptr_t pawn, int& kind) {
    kind = kind_other;
    if (!system || !pawn) return 0;

    const std::uintptr_t services = visuals::rd<std::uintptr_t>(pawn + off::pawn::weaponservices);
    if (!services) return 0;

    const std::uintptr_t weapon = visuals::entity_from_handle(
        system, visuals::rd<std::uint32_t>(services + off::weaponservices::activeweapon));
    if (!weapon) return 0;

    const std::uintptr_t vdata = visuals::rd<std::uintptr_t>(weapon + off::entity::subclassid + 0x8);
    if (!vdata) return 0;

    const std::uint16_t def = visuals::rd<std::uint16_t>(
        weapon + off::econ::attributemanager + off::econ::item + off::econ::itemdef);
    int found = kind_from_def(def);

    if (found == kind_other && visuals::rd<std::uint32_t>(vdata + k_weapon_type) == 9u) {
        const std::uintptr_t identity = visuals::rd<std::uintptr_t>(weapon + 0x10);
        const std::uintptr_t name_address =
            identity ? visuals::rd<std::uintptr_t>(identity + 0x20) : 0;
        char name[64]{};
        if (name_address && visuals::safe_copy(name, name_address, sizeof(name) - 1)) {
            found = classify(name);
        }
    }

    if (found == kind_other) return 0;

    kind = found;
    return weapon;
}

struct path {
    visuals::vec3 points[k_path_points]{};
    int count = 0;
    visuals::vec3 bounces[k_bounce_slots]{};
    int bounce_count = 0;
    visuals::vec3 rest{};
    float seconds = 0.f;
    bool valid = false;
};

constexpr float k_gravity_scale = 0.4f;

struct flight_profile {
    float gravity{};
    float fuse_seconds = 1.5f;
    float rest_speed{};
    float floor_normal_z{};
    bool floor_detonates = false;
    bool rest_detonates = false;
    bool delayed_fuse = false;
};

flight_profile profile_for(int kind) {
    flight_profile profile{};
    profile.gravity = cvar::get_float("sv_gravity", 800.0f) * k_gravity_scale;

    if (kind == kind_molotov) {
        const float slope = cvar::get_float("weapon_molotov_maxdetonateslope", 45.0f);
        profile.fuse_seconds = 2.0f;
        profile.floor_normal_z = std::cosf(slope * k_degrees);
        profile.floor_detonates = true;
        return profile;
    }

    if (kind == kind_smoke || kind == kind_decoy) {
        profile.fuse_seconds = 2.0f;
        profile.rest_speed = kind == kind_decoy ? 0.2f : 0.1f;
        profile.rest_detonates = true;
        return profile;
    }

    profile.delayed_fuse = kind == kind_flash || kind == kind_he;
    return profile;
}

struct step_result {
    visuals::vec3 position{};
    visuals::vec3 velocity{};
    bool collided = false;
    visuals::vec3 collision_normal{};
};

visuals::vec3 reflected_velocity(const visuals::vec3& incoming, const visuals::vec3& normal) {
    const float dot = incoming.x * normal.x + incoming.y * normal.y + incoming.z * normal.z;
    visuals::vec3 reflected{ incoming.x - normal.x * (dot * 2.0f),
                            incoming.y - normal.y * (dot * 2.0f),
                            incoming.z - normal.z * (dot * 2.0f) };
    float elasticity = k_elasticity;
    if (elasticity < 0.0f) elasticity = 0.0f;
    if (elasticity > 0.9f) elasticity = 0.9f;
    reflected.x *= elasticity;
    reflected.y *= elasticity;
    reflected.z *= elasticity;
    return reflected;
}

step_result advance(std::uintptr_t pawn, const visuals::vec3& position,
                     const visuals::vec3& velocity, float gravity) {
    step_result result{};
    result.velocity = velocity;
    const float next_vertical_speed = velocity.z - gravity * k_tick;
    const visuals::vec3 displacement{ velocity.x * k_tick, velocity.y * k_tick,
                                      (velocity.z + next_vertical_speed) * 0.5f * k_tick };
    result.velocity.z = next_vertical_speed;
    result.position = position;

    visuals::vec3 movement = displacement;
    float remaining_fraction = 1.0f;
    for (int contact = 0;
         contact < k_contacts_per_tick &&
         movement.x * movement.x + movement.y * movement.y + movement.z * movement.z > 1e-8f;
         ++contact) {
        const visuals::vec3 target{ result.position.x + movement.x,
                                    result.position.y + movement.y,
                                    result.position.z + movement.z };
        visuals::vec3 end{}, normal{};
        float fraction = 1.0f;
        bool sky = false;
        if (!trace_sphere(pawn, result.position, target, end, normal, fraction, sky)) break;
        if (fraction >= 0.99f) {
            result.position = end;
            break;
        }

        result.position = { end.x + normal.x * k_collision_skin,
                            end.y + normal.y * k_collision_skin,
                            end.z + normal.z * k_collision_skin };
        result.collided = true;
        result.collision_normal = normal;
        result.velocity = reflected_velocity(result.velocity, normal);
        if (normal.z > 0.7f) {
            const float speed_sqr = result.velocity.x * result.velocity.x +
                                    result.velocity.y * result.velocity.y +
                                    result.velocity.z * result.velocity.z;
            if (speed_sqr > 96000.0f) {
                const float length = std::sqrtf(speed_sqr);
                const float alignment = (result.velocity.x * normal.x +
                                         result.velocity.y * normal.y +
                                         result.velocity.z * normal.z) / length;
                if (alignment > 0.5f) {
                    const float damp = 1.5f - alignment;
                    result.velocity.x *= damp;
                    result.velocity.y *= damp;
                    result.velocity.z *= damp;
                }
            }
            if (speed_sqr < 400.0f) {
                result.velocity = {};
                break;
            }
        }

        remaining_fraction *= 1.0f - fraction;
        if (remaining_fraction <= 1e-4f) break;
        movement = { result.velocity.x * (remaining_fraction * k_tick),
                     result.velocity.y * (remaining_fraction * k_tick),
                     result.velocity.z * (remaining_fraction * k_tick) };
    }
    return result;
}

bool fuse_complete(const flight_profile& profile, const visuals::vec3& velocity, int tick) {
    if (profile.rest_detonates) {
        const float horizontal = std::hypotf(velocity.x, velocity.y);
        const int interval = static_cast<int>(0.2f / k_tick);
        return interval > 0 && horizontal < profile.rest_speed && tick % interval == 0;
    }

    if (profile.delayed_fuse)
        return (static_cast<float>(tick) - 8.0f) * k_tick > profile.fuse_seconds;
    return static_cast<float>(tick) * k_tick > profile.fuse_seconds;
}

void simulate(std::uintptr_t pawn, int kind, visuals::vec3 pos, visuals::vec3 vel, path& out,
              float remaining_lifetime = -1.f) {
    out = path{};
    const flight_profile profile = profile_for(kind);

    visuals::vec3 position = pos;
    visuals::vec3 velocity = vel;
    int collisions = 0;
    int end_tick = -1;

    for (int tick = 0; tick < k_maximum_ticks; ++tick) {
        if (tick % k_sample_ticks == 0 && out.count < k_path_points) out.points[out.count++] = position;

        const step_result step = advance(pawn, position, velocity, profile.gravity);
        position = step.position;
        velocity = step.velocity;
        if (step.collided) {
            ++collisions;
            if (out.bounce_count < k_bounce_slots) out.bounces[out.bounce_count++] = position;
            if (profile.floor_detonates && step.collision_normal.z >= profile.floor_normal_z) {
                end_tick = tick;
                break;
            }
        }

        const bool stopped = std::fabsf(velocity.x) < 20.0f && std::fabsf(velocity.y) < 20.0f &&
                             velocity.x * velocity.x + velocity.y * velocity.y +
                                     velocity.z * velocity.z < 400.0f;
        const bool remaining_fuse_complete = std::isfinite(remaining_lifetime) &&
                                             remaining_lifetime >= 0.0f &&
                                             static_cast<float>(tick) * k_tick >= remaining_lifetime;
        if (remaining_fuse_complete || fuse_complete(profile, velocity, tick) || collisions > 20 ||
            stopped) {
            end_tick = tick;
            break;
        }
    }

    if (end_tick < 0) return;

    out.rest = position;
    out.seconds = static_cast<float>(end_tick) * k_tick;
    if (out.count == 0) {
        out.points[out.count++] = position;
    } else {
        const visuals::vec3& last = out.points[out.count - 1];
        const float dx = position.x - last.x;
        const float dy = position.y - last.y;
        const float dz = position.z - last.z;
        if (dx * dx + dy * dy + dz * dz > 1.0f && out.count < k_path_points)
            out.points[out.count++] = position;
    }
    out.valid = out.count > 1;
}

void throw_setup(std::uintptr_t pawn, std::uintptr_t weapon, float pitch, float yaw,
                 visuals::vec3& origin, visuals::vec3& velocity) {
    float strength = 1.f;
    if (visuals::rd<unsigned char>(weapon + k_pin_pulled) != 0) {
        strength = visuals::rd<float>(weapon + k_throw_strength);
        if (!(strength >= 0.f) || strength > 1.f) strength = 1.f;
        if (std::fabsf(strength - 0.5f) <= 0.1f) strength = 0.5f;
    }

    if (pitch > 90.f) pitch -= 360.f;
    else if (pitch < -90.f) pitch += 360.f;
    pitch -= (90.f - std::fabsf(pitch)) * (10.f / 90.f);

    const float rp = pitch * k_degrees;
    const float ry = yaw * k_degrees;
    const visuals::vec3 forward{ std::cosf(rp) * std::cosf(ry), std::cosf(rp) * std::sinf(ry),
                                 -std::sinf(rp) };

    visuals::vec3 eye{};
    entity_position(pawn, eye);
    visuals::vec3 offset{};
    if (visuals::safe_copy(&offset, pawn + off::entity::viewoffset, sizeof(offset))) {
        eye.x += offset.x;
        eye.y += offset.y;
        eye.z += offset.z;
    }
    eye.z += strength * 12.f - 12.f;

    const visuals::vec3 probe{ eye.x + forward.x * 22.f, eye.y + forward.y * 22.f,
                               eye.z + forward.z * 22.f };
    visuals::vec3 hit{}, normal{};
    float fraction = 1.f;
    bool sky = false;
    if (trace_sphere(pawn, eye, probe, hit, normal, fraction, sky) && fraction < 0.99f) {
        origin = { hit.x - forward.x * 6.f, hit.y - forward.y * 6.f, hit.z - forward.z * 6.f };
    } else {
        origin = { eye.x + forward.x * 16.f, eye.y + forward.y * 16.f, eye.z + forward.z * 16.f };
    }

    const std::uintptr_t vdata = visuals::rd<std::uintptr_t>(weapon + off::entity::subclassid + 0x8);
    float throw_velocity = vdata ? visuals::rd<float>(vdata + k_throw_velocity) : 750.f;
    if (!std::isfinite(throw_velocity) || throw_velocity <= 1.f) throw_velocity = 750.f;
    float base_speed = throw_velocity * 0.9f;
    if (base_speed < 15.f) base_speed = 15.f;
    if (base_speed > 750.f) base_speed = 750.f;
    const float speed = (strength * 0.7f + 0.3f) * base_speed;

    visuals::vec3 player_velocity{};
    visuals::safe_copy(&player_velocity, pawn + off::entity::velocity, sizeof(player_velocity));

    velocity = { forward.x * speed + player_velocity.x * 1.25f,
                 forward.y * speed + player_velocity.y * 1.25f,
                 forward.z * speed + player_velocity.z * 1.25f };
}

void draw_square_marker(ImDrawList* dl, const ImVec2& center, float size, ImU32 color) {
    const float half = size * 0.5f;
    const int alpha = static_cast<int>((color >> IM_COL32_A_SHIFT) & 0xFF);
    dl->AddRectFilled(ImVec2(center.x - half - 1.0f, center.y - half - 1.0f),
                      ImVec2(center.x + half + 1.0f, center.y + half + 1.0f),
                      IM_COL32(0, 0, 0, alpha));
    dl->AddRectFilled(ImVec2(center.x - half, center.y - half),
                      ImVec2(center.x + half, center.y + half), color);
}

void draw_path(const visuals::scene_state& st, ImDrawList* dl, const path& flight, int kind,
               float opacity = 1.0f) {
    (void)kind;
    if (!flight.valid || flight.count < 2) return;

    const ImU32 colour = g_settings.predict_colour;
    float thickness = g_settings.predict_thickness;
    if (thickness < 0.5f) thickness = 0.5f;

    for (int index = 1; index < flight.count; ++index) {
        ImVec2 from{}, to{};
        if (!visuals::world_to_screen(st.view, flight.points[index - 1], from)) continue;
        if (!visuals::world_to_screen(st.view, flight.points[index], to)) continue;

        const int span = flight.count - 1 > 1 ? flight.count - 1 : 1;
        const float progress = static_cast<float>(index - 1) / static_cast<float>(span);
        const float fade = opacity * (1.0f - progress * 0.6f);
        float alpha = static_cast<float>((colour >> IM_COL32_A_SHIFT) & 0xFF) * fade;
        if (alpha < 0.0f) alpha = 0.0f;
        if (alpha > 255.0f) alpha = 255.0f;
        const ImU32 tinted = (colour & 0x00FFFFFF) | (static_cast<ImU32>(alpha) << IM_COL32_A_SHIFT);
        if (g_settings.predict_bloom) {

            const float alpha = static_cast<float>((g_settings.predict_bloom_colour >>
                IM_COL32_A_SHIFT) & 0xFF) * fade;
            const float clamped = alpha < 0.0f ? 0.0f : alpha > 255.0f ? 255.0f : alpha;
            const unsigned colour = (g_settings.predict_bloom_colour & 0x00FFFFFFu) |
                (static_cast<unsigned>(clamped) << 24);
            bloom2d::add_segment(from.x, from.y, to.x, to.y, thickness,
                                 g_settings.predict_bloom_radius, colour);
        }
        dl->AddLine(from, to, tinted, thickness);
    }

    if (g_settings.predict_bounces) {
        for (int index = 0; index < flight.bounce_count; ++index) {
            ImVec2 at{};
            if (!visuals::world_to_screen(st.view, flight.bounces[index], at)) continue;
            const ImU32 bounce = (g_settings.predict_bounce_colour & 0x00FFFFFF) |
                (static_cast<ImU32>(static_cast<float>((g_settings.predict_bounce_colour >>
                    IM_COL32_A_SHIFT) & 0xFF) * opacity) << IM_COL32_A_SHIFT);
            draw_square_marker(dl, at, g_settings.predict_bounce_size, bounce);
        }
    }

    ImVec2 endpoint{};
    if (visuals::world_to_screen(st.view, flight.rest, endpoint)) {
        const ImU32 end_colour = (g_settings.predict_endpoint_colour & 0x00FFFFFF) |
            (static_cast<ImU32>(static_cast<float>((g_settings.predict_endpoint_colour >>
                IM_COL32_A_SHIFT) & 0xFF) * opacity) << IM_COL32_A_SHIFT);
        draw_square_marker(dl, endpoint, g_settings.predict_endpoint_size, end_colour);
    }
}

constexpr std::uintptr_t k_thrower_handle = 0x1290;

constexpr std::uintptr_t k_initial_position = 0x12B0;
constexpr std::uintptr_t k_initial_velocity = 0x12BC;

constexpr unsigned long long k_detonate_fade = 2500ull;
constexpr unsigned long long k_missing_grace = 500ull;

struct live_flight {
    std::uintptr_t entity = 0;
    path traj{};
    int kind = kind_other;
    bool detonated = false;
    unsigned long long detonate_stamp = 0;
    unsigned long long last_seen = 0;
};

live_flight g_live[16]{};

constexpr std::uintptr_t k_explode_began = 0x12FC;

bool projectile_alive(std::uintptr_t system, int kind, std::uintptr_t pawn) {
    if (!system || !pawn || kind == kind_other) return false;

    for (int index = 64; index < 4096; ++index) {
        const std::uintptr_t entity = visuals::entity_at(system, index);
        if (!entity) continue;

        const std::uintptr_t identity = visuals::rd<std::uintptr_t>(entity + 0x10);
        if (!identity) continue;
        const std::uintptr_t name_address = visuals::rd<std::uintptr_t>(identity + 0x20);
        if (!name_address) continue;

        char name[64]{};
        if (!visuals::safe_copy(name, name_address, sizeof(name) - 1)) continue;
        if (!contains_ci(name, "projectile")) continue;
        if (classify(name) != kind) continue;
        if (visuals::rd<unsigned char>(entity + k_explode_began) != 0) continue;
        if (kind == kind_smoke &&
            visuals::rd<unsigned char>(entity + off::smoke::didsmoke) != 0) {
            continue;
        }

        const std::uintptr_t thrower = visuals::entity_from_handle(
            system, visuals::rd<std::uint32_t>(entity + k_thrower_handle));
        if (thrower != pawn) continue;
        if (g_settings.local_only && thrower != pawn) continue;

        return true;
    }

    return false;
}

struct snapshot {
    path flight{};
    path display{};
    int kind = kind_other;
    unsigned long long stamp = 0;
    unsigned long long blend_stamp = 0;
    bool valid = false;
};

void blend_display(path& display, const path& target, unsigned long long now,
                   unsigned long long& blend_stamp) {
    const bool matches = display.count == target.count && display.bounce_count == target.bounce_count;
    if (!matches || display.count == 0) {
        display = target;
        blend_stamp = now;
        return;
    }
    const float dt = blend_stamp ? std::min(static_cast<float>(now - blend_stamp) / 1000.f, 0.05f)
                                 : 1.f / 120.f;
    blend_stamp = now;
    float blend = 1.f - std::exp(-dt / 0.022f);
    if (blend < 0.f) blend = 0.f;
    if (blend > 1.f) blend = 1.f;
    for (int i = 0; i < target.count; ++i) {
        display.points[i].x += (target.points[i].x - display.points[i].x) * blend;
        display.points[i].y += (target.points[i].y - display.points[i].y) * blend;
        display.points[i].z += (target.points[i].z - display.points[i].z) * blend;
    }
    for (int i = 0; i < target.bounce_count; ++i) {
        display.bounces[i].x += (target.bounces[i].x - display.bounces[i].x) * blend;
        display.bounces[i].y += (target.bounces[i].y - display.bounces[i].y) * blend;
        display.bounces[i].z += (target.bounces[i].z - display.bounces[i].z) * blend;
    }
    display.rest.x += (target.rest.x - display.rest.x) * blend;
    display.rest.y += (target.rest.y - display.rest.y) * blend;
    display.rest.z += (target.rest.z - display.rest.z) * blend;
    display.seconds = target.seconds;
    display.valid = true;
    display.count = target.count;
    display.bounce_count = target.bounce_count;
}

snapshot g_snapshot;
std::mutex g_snapshot_lock;

constexpr unsigned long long k_throw_cooldown = 1000ull;
constexpr unsigned long long k_preview_interval = 8ull;

unsigned long long throw_linger_ms() {
    const float seconds = g_settings.linger;
    if (!(seconds > 0.f)) return 0ull;
    if (seconds > 60.f) return 60000ull;
    return static_cast<unsigned long long>(seconds * 1000.f);
}
bool g_was_holding = false;

bool g_pin_held = false;
unsigned long long g_last_throw = 0;

void clear_snapshot() {
    std::lock_guard<std::mutex> guard(g_snapshot_lock);
    g_snapshot.valid = false;
}

void update_live(std::uintptr_t system, std::uintptr_t pawn, unsigned long long now) {
    bool seen[16]{};
    for (int index = 64; index < 4096; ++index) {
        const std::uintptr_t entity = visuals::entity_at(system, index);
        if (!entity) continue;

        const std::uintptr_t identity = visuals::rd<std::uintptr_t>(entity + 0x10);
        const std::uintptr_t name_address = identity ? visuals::rd<std::uintptr_t>(identity + 0x20) : 0;
        char name[64]{};
        if (!name_address || !visuals::safe_copy(name, name_address, sizeof(name) - 1)) continue;
        if (!contains_ci(name, "projectile")) continue;
        const int kind = classify(name);
        if (kind == kind_other) continue;

        const std::uintptr_t thrower = visuals::entity_from_handle(
            system, visuals::rd<std::uint32_t>(entity + k_thrower_handle));
        if (thrower != pawn) continue;

        const bool exploded = visuals::rd<unsigned char>(entity + k_explode_began) != 0 ||
                              (kind == kind_smoke &&
                               visuals::rd<unsigned char>(entity + off::smoke::didsmoke) != 0);

        live_flight* slot = nullptr;
        for (live_flight& entry : g_live) {
            if (entry.entity == entity) { slot = &entry; break; }
        }
        if (!slot) {
            for (live_flight& entry : g_live) {
                if (!entry.entity) { slot = &entry; break; }
            }
        }
        if (!slot) continue;
        seen[slot - g_live] = true;

        if (slot->entity != entity) {
            visuals::vec3 initial{}, velocity{};
            if (!visuals::safe_copy(&initial, entity + k_initial_position, sizeof(initial))) continue;
            if (!visuals::safe_copy(&velocity, entity + k_initial_velocity, sizeof(velocity))) continue;
            if (!(velocity.x * velocity.x + velocity.y * velocity.y + velocity.z * velocity.z > 1.0f))
                continue;
            *slot = live_flight{};
            slot->entity = entity;
            slot->kind = kind;
            simulate(pawn, kind, initial, velocity, slot->traj);
        }
        slot->last_seen = now;
        if (exploded && !slot->detonated) {
            slot->detonated = true;
            slot->detonate_stamp = now;
        }
    }

    for (live_flight& entry : g_live) {
        if (!entry.entity) continue;
        if (!seen[&entry - g_live]) {
            if (!entry.detonated) {
                entry.detonated = true;
                entry.detonate_stamp = now;
            } else if (now - entry.last_seen >= k_missing_grace &&
                       now - entry.detonate_stamp > k_detonate_fade) {
                entry = live_flight{};
            }
        }

    }
}

bool live_active(unsigned long long now) {
    for (const live_flight& entry : g_live) {
        if (!entry.entity) continue;
        if (!entry.detonated) return true;
        if (now - entry.detonate_stamp <= k_detonate_fade) return true;
    }
    return false;
}

bool throw_path_held(unsigned long long now) {
    if (live_active(now)) return true;
    return g_last_throw != 0 && now - g_last_throw < throw_linger_ms();
}

void tick() {
    if (!g_settings.predict || !trace_ready()) {
        clear_snapshot();
        return;
    }

    const visuals::scene_state& st = visuals::state();
    if (!st.client || !st.system) {
        clear_snapshot();
        return;
    }

    const std::uintptr_t pawn = visuals::rd<std::uintptr_t>(st.client + off::client::playerpawn);
    if (!pawn) {
        clear_snapshot();
        return;
    }

    const unsigned long long now = GetTickCount64();
    update_live(st.system, pawn, now);

    int kind = kind_other;
    const std::uintptr_t weapon = held_grenade(st.system, pawn, kind);
    if (!weapon) {
        g_was_holding = false;
        g_pin_held = false;

        if (!throw_path_held(now)) clear_snapshot();
        return;
    }

    const bool pin_held = visuals::rd<unsigned char>(weapon + k_pin_pulled) != 0;
    if (g_was_holding && !pin_held) g_last_throw = now;
    g_was_holding = pin_held;
    g_pin_held = pin_held;
    if (!pin_held && now - g_last_throw >= k_throw_cooldown) {

        if (!throw_path_held(now)) clear_snapshot();
        return;
    }

    {
        std::lock_guard<std::mutex> guard(g_snapshot_lock);
        if (g_snapshot.valid && now - g_snapshot.stamp < k_preview_interval) return;
    }

    float pitch = 0.f;
    float yaw = 0.f;
    if (!visuals::safe_copy(&pitch, st.client + off::client::viewangles, sizeof(pitch)) ||
        !visuals::safe_copy(&yaw, st.client + off::client::viewangles + 4, sizeof(yaw))) {
        clear_snapshot();
        return;
    }

    visuals::vec3 origin{}, velocity{};
    throw_setup(pawn, weapon, pitch, yaw, origin, velocity);

    path flight{};
    simulate(pawn, kind, origin, velocity, flight);
    if (!flight.valid) {
        clear_snapshot();
        return;
    }

    static bool reported = false;
    if (!reported) {
        reported = true;
        log::write("grenade predict: path %s points=%d seconds=%.2f", kind_label(kind), flight.count,
                   flight.seconds);
    }

    std::lock_guard<std::mutex> guard(g_snapshot_lock);
    blend_display(g_snapshot.display, flight, now, g_snapshot.blend_stamp);
    g_snapshot.flight = flight;
    g_snapshot.kind = kind;
    g_snapshot.stamp = now;
    g_snapshot.valid = true;
}

}

settings& cfg() { return g_settings; }

void render() {
    if (!g_settings.predict) return;

    const visuals::scene_state& st = visuals::state();
    if (!st.system || !st.view.m[0]) return;

    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (!dl) return;

    for (int index = 64; index < 4096; ++index) {
        const std::uintptr_t entity = visuals::entity_at(st.system, index);
        if (!entity) continue;

        const std::uintptr_t identity = visuals::rd<std::uintptr_t>(entity + 0x10);
        if (!identity) continue;
        const std::uintptr_t name_address = visuals::rd<std::uintptr_t>(identity + 0x20);
        if (!name_address) continue;

        char name[64]{};
        if (!visuals::safe_copy(name, name_address, sizeof(name) - 1)) continue;
        if (!contains_ci(name, "projectile")) continue;

        const int kind = classify(name);
        if (kind == kind_other) continue;

        const bool smoke_live = kind == kind_smoke &&
                                visuals::rd<unsigned char>(entity + off::smoke::didsmoke) != 0;

        visuals::vec3 origin{};
        if (!entity_position(entity, origin)) continue;

        ImVec2 at{};
        if (!visuals::world_to_screen(st.view, origin, at)) continue;

        char label[64]{};
        std::snprintf(label, sizeof(label), "%s%s", kind_label(kind), smoke_live ? " (live)" : "");

        visuals::text(dl, at, g_settings.predict_colour, label);
    }
}

void on_create_move() {
    tick();
}

void on_render() {
    if (!g_settings.predict) return;

    const visuals::scene_state& st = visuals::state();
    if (!st.system || !st.local || !st.client || !st.view.m[0]) return;

    path flight{};
    int kind = kind_other;
    {
        std::lock_guard<std::mutex> guard(g_snapshot_lock);
        if (!g_snapshot.valid) return;
        flight = g_snapshot.display.count >= 2 ? g_snapshot.display : g_snapshot.flight;
        kind = g_snapshot.kind;
    }

    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (!dl) return;

    const unsigned long long now = GetTickCount64();

    bool live_drawn = false;
    for (const live_flight& entry : g_live) {
        if (!entry.entity || entry.traj.count < 2) continue;
        float opacity = 1.0f;
        if (entry.detonated) {
            const float age = static_cast<float>(now - entry.detonate_stamp) /
                              static_cast<float>(k_detonate_fade);
            opacity = age < 0.0f ? 0.0f : age > 1.0f ? 0.0f : 1.0f - age;
        }
        if (opacity <= 0.0f) continue;
        draw_path(st, dl, entry.traj, entry.kind, opacity);
        live_drawn = true;
    }

    if (g_pin_held || !live_drawn) draw_path(st, dl, flight, kind);
}

}
