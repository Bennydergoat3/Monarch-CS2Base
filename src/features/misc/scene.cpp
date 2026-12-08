#include "features/misc/scene.h"

#include "core/detour.h"
#include "core/log.h"
#include "core/pattern.h"
#include "features/visuals/visuals.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vsp::misc {

namespace {

namespace hash {
constexpr std::uint32_t dof = 0x2ACAB07C;
constexpr std::uint32_t bloom_scale = 0x565EAF76;
constexpr std::uint32_t bloom_threshold = 0xBA98A9B0;
constexpr std::uint32_t bloom_width = 0x2AE72B37;
constexpr std::uint32_t bloom_strength = 0xB692902E;
constexpr std::uint32_t bloom_skybox = 0x1313A424;
constexpr std::uint32_t gamma = 0x24470A87;
}

struct alignas(16) vec4 {
    float x, y, z, w;
};

using set_float_fn = std::uintptr_t(__fastcall*)(void*, std::uint32_t, void*);
using fog_fn = std::uintptr_t(__fastcall*)(void*, int*);
using light_fn = std::uintptr_t(__fastcall*)(std::uintptr_t, std::uintptr_t, std::uintptr_t);
using frost_fn = void(__fastcall*)(void*, void*, float*);

set_float_fn g_set_float = nullptr;
light_fn g_light_original = nullptr;
frost_fn g_frost_original = nullptr;
fog_fn g_fog_original = nullptr;
bool g_attempted = false;
bool g_installed = false;

std::uintptr_t call_target(std::uintptr_t site) {
    if (!site) return 0;
    const auto rel = visuals::rd<std::int32_t>(site + 1);
    return site + 5 + static_cast<std::uintptr_t>(static_cast<std::ptrdiff_t>(rel));
}

float unit(unsigned int value) {
    return static_cast<float>(value & 0xFFu) / 255.0f;
}

std::uintptr_t __fastcall shader_hook(void* map, std::uint32_t id, void*& value) {
    const visuals::world_settings& world = visuals::cfg().world;
    thread_local vec4 storage{};
    const auto set = [&](float x, float y, float z, float w) {
        storage = { x, y, z, w };
        value = &storage;
    };

    if (world.bloom >= 0.0f) {
        const float t = std::clamp(world.bloom, 0.0f, 1.0f);
        switch (id) {
        case hash::bloom_scale: { const float v = 0.3f + t * 1.2f; set(v, v, v, v); break; }
        case hash::bloom_threshold: { const float v = 1.5f - t * 1.2f; set(v, v, v, v); break; }
        case hash::bloom_width: { const float v = 0.5f + t * 1.5f; set(v, v, v, v); break; }
        case hash::bloom_strength: { const float v = 0.2f + t * 0.6f; set(v, v, v, v); break; }
        case hash::bloom_skybox: { const float v = 0.1f + t * 0.4f; set(v, v, v, v); break; }
        default: break;
        }
    } else if (world.dof && id == hash::dof) {
        const float near_plane = std::max(world.dof_near, 0.0f);
        const float far_plane = std::max(world.dof_far, near_plane + 1.0f);
        set(0.0f, near_plane, far_plane, far_plane * 1.6f);
    } else if (world.gamma && id == hash::gamma) {
        const float v = std::clamp(world.gamma_amount, 0.2f, 3.0f);
        set(v, v, v, v);
    }

    return g_set_float ? g_set_float(map, id, value) : 0;
}

std::uintptr_t __fastcall fog_hook(void* output, int* mode) {
    if (output && mode) {
        *mode = 0;
        return 0;
    }
    return g_fog_original ? g_fog_original(output, mode) : 0;
}

std::uintptr_t __fastcall light_hook(std::uintptr_t a1, std::uintptr_t object, std::uintptr_t a3) {
    static bool entered = false;
    if (!entered) {
        entered = true;
        log::write("scene: light hook entered (object=%p)", reinterpret_cast<void*>(object));
    }
    const visuals::world_settings& world = visuals::cfg().world;
    float saved[3]{};
    bool changed = false;
    if (object) {
        __try {
            auto* color = reinterpret_cast<float*>(object + 0xE4);
            float out[3]{ color[0], color[1], color[2] };
            if (world.fullbright) {
                const float intensity = std::clamp(world.fullbright_intensity, 1.0f, 8.0f);
                out[0] = unit(world.fullbright_color) * intensity;
                out[1] = unit(world.fullbright_color >> 8) * intensity;
                out[2] = unit(world.fullbright_color >> 16) * intensity;
            } else if (world.nightmode) {
                const float amount = std::clamp(world.nightmode_exposure, 0.0f, 1.0f);
                const float dim = 1.0f - amount * 0.85f;
                out[0] *= unit(world.nightmode_color) * dim;
                out[1] *= unit(world.nightmode_color >> 8) * dim;
                out[2] *= unit(world.nightmode_color >> 16) * dim;
            }
            if (out[0] != color[0] || out[1] != color[1] || out[2] != color[2]) {
                saved[0] = color[0];
                saved[1] = color[1];
                saved[2] = color[2];
                color[0] = out[0];
                color[1] = out[1];
                color[2] = out[2];
                changed = true;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            changed = false;
        }
    }

    const std::uintptr_t result = g_light_original ? g_light_original(a1, object, a3) : 0;
    if (changed) {
        __try {
            auto* color = reinterpret_cast<float*>(object + 0xE4);
            color[0] = saved[0];
            color[1] = saved[1];
            color[2] = saved[2];
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    return result;
}

void __fastcall frost_hook(void* state, void* pawn, float* position) {
    static bool entered = false;
    if (!entered) {
        entered = true;
        log::write("scene: frost hook entered (state=%p)", state);
    }
    const visuals::world_settings& world = visuals::cfg().world;
    if (state) {
        __try {

            const float value = world.frost ? std::clamp(world.frost_intensity, 0.0f, 1.0f) : 0.0f;
            auto* base = static_cast<std::uint8_t*>(state);
            *reinterpret_cast<float*>(base + 0x00) = value;
            *reinterpret_cast<float*>(base + 0x04) = value;
            *reinterpret_cast<float*>(base + 0x08) = 0.0f;
            *reinterpret_cast<bool*>(base + 0x1C) = value > 0.0f;
            *reinterpret_cast<float*>(base + 0x24) = value;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    if (g_frost_original) g_frost_original(state, pawn, position);
}

template <typename Fn>
bool hook(Fn detour, std::uintptr_t target, void** original, const char* name) {
    if (!target) {
        log::write("scene: %s signature not found", name);
        return false;
    }
    if (!detour::install(reinterpret_cast<void*>(target), reinterpret_cast<void*>(detour), original)) {
        log::write("scene: %s detour refused", name);
        return false;
    }
    log::write("scene: %s hooked at %p", name, reinterpret_cast<void*>(target));
    return true;
}

}

bool install_scene() {
    if (g_attempted) return g_installed;
    if (!pattern::module_base("client.dll") || !pattern::module_base("scenesystem.dll"))
        return false;
    g_attempted = true;

    void* fog_original = nullptr;
    if (hook<>(reinterpret_cast<fog_fn>(&fog_hook),
           pattern::find("client.dll",
                         "client.dll:48 89 5C 24 ? 48 89 6C 24 ? 48 89 74 24 ? 48 89 4C 24 ? 57 41 54 "
                         "41 55 41 56 41 57 48 83 EC 20 48 63 02"),
           &fog_original, "fog"))
        g_fog_original = reinterpret_cast<fog_fn>(fog_original);

    void* light_original = nullptr;
    if (hook<>(reinterpret_cast<light_fn>(&light_hook),
                call_target(pattern::find("scenesystem.dll", "scenesystem.dll:E8 ? ? ? ? 44 0F 28 5C 24 60")),
                &light_original, "scene lighting")) {
        g_light_original = reinterpret_cast<light_fn>(light_original);
    }

    void* frost_original = nullptr;
    if (hook<>(reinterpret_cast<frost_fn>(&frost_hook),
                pattern::find("client.dll",
                              "client.dll:40 55 57 41 56 41 57 48 8D 6C 24 ? 48 81 EC ? ? ? ? 4C 8B F2 4D 8B "
                              "F8 48"),
                &frost_original, "frost")) {
        g_frost_original = reinterpret_cast<frost_fn>(frost_original);
    }

    g_installed = g_fog_original || g_light_original || g_frost_original;
    return g_installed;
}

}
