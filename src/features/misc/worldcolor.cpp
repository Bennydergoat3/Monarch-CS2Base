#include "features/misc/worldcolor.h"

#include "core/addresses.h"
#include "core/detour.h"
#include "core/log.h"
#include "core/pattern.h"
#include "features/visuals/visuals.h"

#include "features/visuals/materials.h"
#include "sdk/offsets.h"

#include <windows.h>

#include <cstring>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <unordered_map>

namespace vsp::misc {

namespace {

using draw_array_fn = void(__fastcall*)(std::uintptr_t, std::uintptr_t, std::uintptr_t);
using draw_object_fn = std::uintptr_t(__fastcall*)(std::uintptr_t, std::uintptr_t,
                                                  std::uintptr_t, int, int, std::uintptr_t,
                                                  std::uintptr_t, std::uintptr_t);
using material_name_fn = const char*(__fastcall*)(void*);
draw_array_fn g_original = nullptr;
draw_object_fn g_object_original = nullptr;
bool g_attempted = false;
std::uintptr_t g_queue_global = 0;

std::uintptr_t find_queue_global() {
    const std::uintptr_t found =
        pattern::find("scenesystem.dll", "scenesystem.dll:48 8B 05 ?? ?? ?? ?? 48 C1 E1 04");
    if (!found) return 0;

    const auto displacement = visuals::rd<std::int32_t>(found + 3);
    return found + 7 + static_cast<std::intptr_t>(displacement);
}

std::uint32_t fnv1a(const char* text) {
    std::uint32_t hash = 2166136261u;
    while (text && *text) {
        hash ^= static_cast<std::uint32_t>(static_cast<unsigned char>(*text++));
        hash *= 16777619u;
    }
    return hash;
}

const char* material_path(std::uintptr_t material) {
    if (!material) return nullptr;
    __try {
        const auto table = *reinterpret_cast<void***>(material);
        if (!table || !table[0]) return nullptr;
        return reinterpret_cast<material_name_fn>(table[0])(reinterpret_cast<void*>(material));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

std::uint32_t material_hash(std::uintptr_t material) {
    const char* name = material_path(material);
    return name ? fnv1a(name) : 0;
}

bool is_prop_material(std::uintptr_t material) {
    const char* name = material_path(material);
    return name && std::strstr(name, "materials/models/") != nullptr;
}

unsigned char mix_channel(unsigned char source, unsigned char tint, float brightness, float strength) {
    float target = static_cast<float>(tint) * brightness;
    if (target > 255.0f) target = 255.0f;
    const float mixed = static_cast<float>(source) + (target - static_cast<float>(source)) * strength;
    if (mixed < 0.0f) return 0;
    if (mixed > 255.0f) return 255;
    return static_cast<unsigned char>(mixed);
}

std::mutex g_wall_lock;
std::unordered_map<std::uintptr_t, std::uint32_t> g_wall_original;

bool is_cloud_or_sun(std::uint32_t hash) {
    static const std::uint32_t special[] = {
        fnv1a("materials/effects/clouds_001.vmat"),
        fnv1a("materials/de_vertigo/vertigo_clouds_001.vmat"),
        fnv1a("materials/models/props/de_nuke/hr_nuke/nuke_skydome_001/nuke_clouds_003.vmat"),
        fnv1a("materials/models/props/de_nuke/hr_nuke/nuke_skydome_001/nuke_clouds_002.vmat"),
        fnv1a("materials/models/props/de_nuke/hr_nuke/nuke_skydome_001/nuke_clouds_001.vmat"),
        fnv1a("materials/sun/overlay.vmat"),
        fnv1a("materials/effects/glows/sun_glow_001.vmat"),
        fnv1a("materials/effects/glows/sun_disc_glow_001.vmat"),
        fnv1a("materials/effects/glows/sun_disc_glow_003.vmat"),
        fnv1a("materials/effects/glows/sun_disc_glow_004.vmat"),
        fnv1a("materials/de_train/hr_train_s2/effects/sun_disc_glow_01_clouded.vmat"),
    };
    for (const std::uint32_t entry : special) {
        if (entry == hash) return true;
    }
    return false;
}

void apply_meshes(std::uintptr_t batch, int batch_count) {
    const visuals::world_settings& world = visuals::cfg().world;
    if (!batch || batch_count <= 0 || batch_count > (1 << 20)) return;

    if (!world.world_color && !world.world_texture && !world.sun_color) {
        std::lock_guard<std::mutex> lock(g_wall_lock);
        for (const auto& entry : g_wall_original) {
            const std::uint32_t packed = entry.second;
            visuals::write_bytes(entry.first, &packed, sizeof(packed));
        }
        g_wall_original.clear();
        return;
    }

    const float strength = world.world_tint_strength < 0.0f   ? 0.0f
                           : world.world_tint_strength > 1.0f ? 1.0f
                                                              : world.world_tint_strength;
    const float brightness = world.world_brightness < 0.0f   ? 0.0f
                             : world.world_brightness > 2.0f ? 2.0f
                                                             : world.world_brightness;

    for (int i = 0; i < batch_count; ++i) {
        const std::uintptr_t mesh = batch + static_cast<std::size_t>(i) * 0x70;

        const std::uintptr_t material = visuals::rd<std::uintptr_t>(mesh + 0x20);
        if (!material) continue;

        const std::uint32_t hash = material_hash(material);
        if (!hash) continue;

        const bool special = is_cloud_or_sun(hash);
        if (special && !world.sun_color) continue;

        const bool prop = world.world_props && is_prop_material(material);
        ImU32 tint = special ? world.sun_tint : prop ? world.world_props_tint : world.world_tint;

        if (world.world_texture && !special) {
            const std::uintptr_t replacement = materials::find(world.world_texture_material);
            if (replacement) {
                visuals::write_bytes(mesh + 0x20, &replacement, sizeof(replacement));
                visuals::write_bytes(mesh + 0x28, &replacement, sizeof(replacement));
                tint = world.world_texture_tint;
            }
        }

        unsigned char source[4]{};
        if (!visuals::safe_copy(source, mesh + 0x50, sizeof(source))) continue;

        const float use_strength = special ? 1.0f : strength;
        const float use_brightness = special ? 1.0f : brightness;

        unsigned char out[4]{};
        out[0] = mix_channel(source[0], static_cast<unsigned char>(tint & 0xFF), use_brightness, use_strength);
        out[1] = mix_channel(source[1], static_cast<unsigned char>((tint >> 8) & 0xFF), use_brightness, use_strength);
        out[2] = mix_channel(source[2], static_cast<unsigned char>((tint >> 16) & 0xFF), use_brightness, use_strength);
        out[3] = source[3];
        {
            std::lock_guard<std::mutex> lock(g_wall_lock);
            if (g_wall_original.find(mesh + 0x50) == g_wall_original.end()) {
                if (g_wall_original.size() > 65536) g_wall_original.clear();
                std::uint32_t packed = 0;
                std::memcpy(&packed, source, sizeof(packed));
                g_wall_original[mesh + 0x50] = packed;
            }
        }
        visuals::write_bytes(mesh + 0x50, out, sizeof(out));
    }
}

void apply_records(std::uintptr_t object_array) {
    const visuals::world_settings& world = visuals::cfg().world;
    if (!object_array || (!world.world_color && !world.sun_color && !world.ambient_color &&
                          !world.nightmode && !world.fullbright)) return;

    const std::uintptr_t object_data = visuals::rd<std::uintptr_t>(object_array + 0x8);
    if (!object_data) return;

    const std::uintptr_t queue = visuals::rd<std::uintptr_t>(g_queue_global);
    if (!queue) return;

    const std::uintptr_t base = visuals::rd<std::uintptr_t>(queue + 0x18);
    if (!base) return;

    const int count = visuals::rd<int>(object_data + 0x4);
    const int index = visuals::rd<int>(object_data + 0x30);
    if (count <= 0 || count > (1 << 20) || index < 0 || index > (1 << 22)) return;

    const ImU32 lighting_tint = world.sun_color   ? world.sun_tint
                                : world.ambient_color ? world.ambient_tint
                                                      : world.world_tint;
    const unsigned char r = static_cast<unsigned char>(lighting_tint & 0xFF);
    const unsigned char g = static_cast<unsigned char>((lighting_tint >> 8) & 0xFF);
    const unsigned char b = static_cast<unsigned char>((lighting_tint >> 16) & 0xFF);

    const float strength = world.world_tint_strength < 0.0f   ? 0.0f
                           : world.world_tint_strength > 1.0f ? 1.0f
                                                              : world.world_tint_strength;
    const float brightness = world.world_brightness < 0.0f   ? 0.0f
                             : world.world_brightness > 2.0f ? 2.0f
                                                             : world.world_brightness;

    for (int i = 0; i < count; ++i) {

        const std::uintptr_t color_address =
            base + (static_cast<std::size_t>(index) + i) * 48;
        unsigned char rgba[4]{};
        if (!visuals::safe_copy(rgba, color_address, sizeof(rgba))) continue;
        if (world.fullbright) {
            const float k = std::clamp(world.fullbright_intensity, 1.0f, 8.0f);
            for (int channel = 0; channel < 3; ++channel) {
                const float value = static_cast<float>((world.fullbright_color >> (channel * 8)) & 0xFF) / 255.0f * k;
                rgba[channel] = static_cast<unsigned char>(std::clamp(value, 0.0f, 1.0f) * 255.0f);
            }
        } else {
            rgba[0] = mix_channel(rgba[0], r, brightness, strength);
            rgba[1] = mix_channel(rgba[1], g, brightness, strength);
            rgba[2] = mix_channel(rgba[2], b, brightness, strength);
        }
        if (world.nightmode) {
            const float amount = std::clamp(world.nightmode_exposure, 0.0f, 1.0f);
            for (int channel = 0; channel < 3; ++channel) {
                const float night = static_cast<float>((world.nightmode_color >> (channel * 8)) & 0xFF);
                rgba[channel] = static_cast<unsigned char>(
                    std::clamp(255.0f + (night - 255.0f) * amount, 0.0f, 255.0f));
            }
        }
        visuals::write_bytes(color_address, rgba, sizeof(rgba));
    }
}

std::mutex g_range_lock;
std::unordered_map<std::uintptr_t, std::uint32_t> g_range_original;

std::uint32_t read_u32(std::uintptr_t address) {
    std::uint32_t value = 0;
    if (!visuals::safe_copy(&value, address, sizeof(value))) return 0;
    return value;
}

void write_u32(std::uintptr_t address, std::uint32_t value) {
    visuals::write_bytes(address, &value, sizeof(value));
}

struct mesh_range {
    std::uintptr_t base{};
    int count{};
};

mesh_range read_mesh_range(std::uintptr_t object_array) {
    mesh_range range{};
    if (!object_array) return range;
    __try {
        const std::uintptr_t head = *reinterpret_cast<std::uintptr_t*>(object_array);
        if (head < 0x10000) return range;
        const std::uintptr_t object = *reinterpret_cast<std::uintptr_t*>(head + 0x28);
        if (object < 0x10000) return range;
        const std::uintptr_t base = *reinterpret_cast<std::uintptr_t*>(object + 0x168);
        const int count = *reinterpret_cast<int*>(object + 0x194);
        if (base < 0x10000 || count <= 0 || count > 8192) return range;
        range.base = base;
        range.count = count;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        range = mesh_range{};
    }
    return range;
}

void apply_wall_color(std::uintptr_t object_array) {
    const visuals::world_settings& world = visuals::cfg().world;
    const mesh_range range = read_mesh_range(object_array);
    if (!range.base || range.count <= 0) return;

    constexpr std::size_t stride = 0x50;
    constexpr std::size_t color_offset = 0x28;

    if (!world.wall_color) {
        std::lock_guard<std::mutex> lock(g_range_lock);
        if (g_range_original.empty()) return;
        for (int i = 0; i < range.count; ++i) {
            const std::uintptr_t address =
                range.base + stride * static_cast<std::size_t>(i) + color_offset;
            const auto found = g_range_original.find(address);
            if (found == g_range_original.end()) continue;
            write_u32(address, found->second);
            g_range_original.erase(found);
        }
        return;
    }

    const std::uint32_t packed = world.wall_color_value;
    for (int i = 0; i < range.count; ++i) {
        const std::uintptr_t address =
            range.base + stride * static_cast<std::size_t>(i) + color_offset;
        {
            std::lock_guard<std::mutex> lock(g_range_lock);
            if (g_range_original.find(address) == g_range_original.end()) {
                if (g_range_original.size() > 16384) g_range_original.clear();
                g_range_original[address] = read_u32(address);
            }
        }
        write_u32(address, packed);
    }
}

void write_color(std::uintptr_t address, ImU32 colour) {
    const unsigned char rgba[4] = { static_cast<unsigned char>(colour & 0xFF),
                                    static_cast<unsigned char>((colour >> 8) & 0xFF),
                                    static_cast<unsigned char>((colour >> 16) & 0xFF),
                                    static_cast<unsigned char>((colour >> 24) & 0xFF) };
    visuals::write_bytes(address, rgba, sizeof(rgba));
}

struct named_cache {
    std::uintptr_t entity = 0;
    unsigned long long stamp = 0;
};

bool name_matches(const char* name, const char* wanted) {
    char normalized[64]{};
    std::size_t length = 0;
    for (const char* p = name; p && *p && length + 1 < sizeof(normalized); ++p) {
        if (*p == '_' || *p == ' ') continue;
        char c = *p;
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        normalized[length++] = c;
    }
    normalized[length] = '\0';

    char needle[64]{};
    std::size_t needle_length = 0;
    for (const char* p = wanted; p && *p && needle_length + 1 < sizeof(needle); ++p) {
        if (*p == '_' || *p == ' ') continue;
        char c = *p;
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        needle[needle_length++] = c;
    }
    needle[needle_length] = '\0';

    return needle_length && std::strstr(normalized, needle) != nullptr;
}

std::uintptr_t find_named(std::uintptr_t system, const char* wanted, named_cache& cache) {
    const unsigned long long now = GetTickCount64();
    if (cache.entity && visuals::rd<std::uintptr_t>(cache.entity + 0x10) &&
        now - cache.stamp < 1000) {
        return cache.entity;
    }

    cache.entity = 0;
    cache.stamp = now;
    for (int index = 1; index < 4096; ++index) {
        const std::uintptr_t ent = visuals::entity_at(system, index);
        if (!ent) continue;

        const std::uintptr_t identity = visuals::rd<std::uintptr_t>(ent + 0x10);
        if (!identity) continue;
        const std::uintptr_t name_address = visuals::rd<std::uintptr_t>(identity + 0x20);
        if (!name_address) continue;

        char name[64]{};
        if (!visuals::safe_copy(name, name_address, sizeof(name) - 1)) continue;
        if (!name_matches(name, wanted)) continue;

        cache.entity = ent;
        return cache.entity;
    }
    return 0;
}

named_cache g_light_cache{};

std::uintptr_t __fastcall object_hook(std::uintptr_t a1, std::uintptr_t a2, std::uintptr_t batch,
                                      int batch_count, int a5, std::uintptr_t a6,
                                      std::uintptr_t a7, std::uintptr_t a8) {
    __try {
        apply_meshes(batch, batch_count);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }

    return g_object_original ? g_object_original(a1, a2, batch, batch_count, a5, a6, a7, a8)
                             : 0;
}

void __fastcall hook(std::uintptr_t self, std::uintptr_t a2, std::uintptr_t object_array) {
    g_original(self, a2, object_array);
    __try {
        apply_records(object_array);

        apply_wall_color(object_array);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

}

void tick_world_colour(std::uintptr_t system) {
    const visuals::world_settings& world = visuals::cfg().world;
    if (!system) return;
    if (!world.ambient_color && !world.sun_color && !world.nightmode && !world.fullbright) return;

    const std::uintptr_t light = find_named(system, "light_environment", g_light_cache);
    const std::uintptr_t component =
        light ? visuals::rd<std::uintptr_t>(light + off::lightenv::component) : 0;

    if (component) {
        if (world.ambient_color) {
            write_color(component + off::lightenv::skyambient, world.ambient_tint);
            write_color(component + off::lightenv::skycolor, world.ambient_tint);
        }
        if (world.sun_color) write_color(component + off::lightenv::color, world.sun_tint);
        if (world.nightmode) {
            const float amount = std::clamp(world.nightmode_exposure, 0.0f, 1.0f);
            const float dim = 1.0f - amount * 0.85f;
            const ImU32 night = IM_COL32(static_cast<int>(world.nightmode_color & 0xFF) * dim,
                                         static_cast<int>((world.nightmode_color >> 8) & 0xFF) * dim,
                                         static_cast<int>((world.nightmode_color >> 16) & 0xFF) * dim, 255);
            write_color(component + off::lightenv::color, night);
            write_color(component + off::lightenv::skycolor, night);
            write_color(component + off::lightenv::skyambient, night);
        }
        if (world.fullbright) {
            const float k = std::clamp(world.fullbright_intensity, 1.0f, 8.0f);
            const ImU32 bright = IM_COL32(
                static_cast<int>(std::clamp(static_cast<float>(world.fullbright_color & 0xFF) / 255.0f * k, 0.0f, 1.0f) * 255.0f),
                static_cast<int>(std::clamp(static_cast<float>((world.fullbright_color >> 8) & 0xFF) / 255.0f * k, 0.0f, 1.0f) * 255.0f),
                static_cast<int>(std::clamp(static_cast<float>((world.fullbright_color >> 16) & 0xFF) / 255.0f * k, 0.0f, 1.0f) * 255.0f), 255);
            write_color(component + off::lightenv::color, bright);
            write_color(component + off::lightenv::skycolor, bright);
            write_color(component + off::lightenv::skyambient, bright);
        }
    }

    static int tick = 0;
    static std::uintptr_t logged_light = 0;
    if (++tick % 600 == 0 && light != logged_light) {
        log::write("world colour: light_environment=%p component=%p",
                   reinterpret_cast<void*>(light), reinterpret_cast<void*>(component));
        logged_light = light;
    }
}

bool install_world_color() {
    if (g_original) return true;
    if (g_attempted) return false;
    g_attempted = true;

    g_queue_global = find_queue_global();
    if (!g_queue_global) log::write("world colour: light data queue not found");

    const std::uintptr_t target = pattern::find(
        "scenesystem.dll",
        "scenesystem.dll:48 8B C4 48 89 50 ?? 48 89 48 ?? 55 53 56 57 41 54 41 55 41 56 41 57 48 8D A8 ?? ?? ?? ?? 48 81 EC ?? ?? ?? ?? 0F 29 70");
    if (!target) {
        log::write("world colour: draw_scene_object_array not found");
        return false;
    }

    void* original = nullptr;
    if (!detour::install(reinterpret_cast<void*>(target), reinterpret_cast<void*>(&hook),
                         &original)) {
        log::write("world colour: detour refused");
        return false;
    }

    g_original = reinterpret_cast<draw_array_fn>(original);

    const std::uintptr_t object_target =
        pattern::find("scenesystem.dll", addr::drawsceneobject);
    if (!object_target) {
        log::write("world colour: draw_scene_object not found (primitive tint disabled)");
    } else {
        void* object_original = nullptr;
        if (detour::install(reinterpret_cast<void*>(object_target),
                            reinterpret_cast<void*>(&object_hook), &object_original)) {
            g_object_original = reinterpret_cast<draw_object_fn>(object_original);
            log::write("world colour: primitive tint hooked at %p",
                       reinterpret_cast<void*>(object_target));
        } else {
            log::write("world colour: primitive detour refused");
        }
    }
    log::write("world colour: hooked %p queue=%p", reinterpret_cast<void*>(target),
               reinterpret_cast<void*>(g_queue_global));
    return true;
}

}
