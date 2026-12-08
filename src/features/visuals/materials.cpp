#include "features/visuals/materials.h"

#include "core/addresses.h"
#include "core/log.h"
#include "core/pattern.h"
#include "features/visuals/materialtemplates.h"
#include "sdk/offsets.h"

#include <windows.h>

#include <cstdio>
#include <vector>

namespace vsp::materials {

namespace {

const char* const k_names[style::count] = {
    "matte",       "matte ignorez",      "flat",        "flat ignorez",
    "glow",        "glow ignorez",       "outlines",    "outlines ignorez",
    "bloom",       "bloom ignorez",      "liquid",      "liquid ignorez",
    "metallic",    "electric",           "hologram",    "hologram ignorez",
    "distortion",  "distortion ignorez", "pearl",
};

const char* const k_sources[style::count] = {
    templates::matte,       templates::matte_ignorez,     templates::flat,
    templates::flat_ignorez, templates::glow,             templates::glow_ignorez,
    templates::outlines,    templates::outlines_ignorez,  templates::bloom,
    templates::bloom_ignorez, templates::liquid,          templates::liquid_ignorez,
    templates::metallic,    templates::electric,          templates::hologram,
    templates::hologram_ignorez, templates::distortion,   templates::distortion_ignorez,
    templates::pearl,
};

std::uintptr_t g_loaded[style::count]{};
bool g_ready = false;
bool g_attempted = false;

struct key_values3 {
    std::uint64_t metadata;
    std::uint64_t payload;
};

struct kv3_id {
    const char* format;
    std::uintptr_t guid_low;
    std::uintptr_t guid_high;
};

struct strong_handle {
    const void* binding;
};

std::vector<strong_handle> g_handles;

using kv3_set_fn = key_values3*(__fastcall*)(key_values3*, unsigned, unsigned);
using kv3_load_fn = bool(__fastcall*)(key_values3*, void*, const char*, const kv3_id*, void*,
                                      unsigned);
using kv3_destroy_fn = void(__fastcall*)(key_values3*, unsigned);
using material_create_fn = void*(__fastcall*)(void*, strong_handle*, const char*, key_values3*,
                                              int, bool);

std::uintptr_t load(kv3_set_fn set, kv3_load_fn loadkv3, kv3_destroy_fn destroy,
                    material_create_fn create, const char* source, const char* name) {
    const kv3_id id{ "generic", 0x41B818518343427EULL, 0xB5F447C23C0CDF8CULL };

    key_values3 kv{};
    if (set(&kv, 1u, 6u) != &kv) {
        log::write("materials: kv3 init failed for %s", name);
        return 0;
    }

    strong_handle handle{};
    const bool loaded = loadkv3(&kv, nullptr, source, &id, nullptr, 0u);
    if (loaded) create(nullptr, &handle, name, &kv, 0, true);
    destroy(&kv, 0u);

    if (!loaded || !handle.binding) {
        log::write("materials: %s failed (loaded=%d handle=%p)", name, loaded ? 1 : 0,
                   handle.binding);
        return 0;
    }

    const auto material = *reinterpret_cast<const std::uintptr_t*>(handle.binding);
    if (material) g_handles.push_back(handle);
    else log::write("materials: %s produced no material", name);
    return material;
}

kv3_set_fn g_set = nullptr;
kv3_destroy_fn g_destroy = nullptr;
material_create_fn g_create = nullptr;
kv3_load_fn g_loadkv3 = nullptr;
bool g_engine_ready = false;
bool g_engine_attempted = false;

bool engine() {
    if (g_engine_ready) return true;
    if (g_engine_attempted) return false;
    if (!GetModuleHandleA("materialsystem2.dll") || !GetModuleHandleA("tier0.dll")) return false;
    g_engine_attempted = true;

    g_set = reinterpret_cast<kv3_set_fn>(pattern::find("tier0.dll", addr::kv3alloc));
    g_destroy = reinterpret_cast<kv3_destroy_fn>(pattern::find("tier0.dll", addr::kv3destroy));
    g_create = reinterpret_cast<material_create_fn>(
        pattern::find("materialsystem2.dll", addr::createMaterial));

    const HMODULE tier0 = GetModuleHandleA("tier0.dll");
    g_loadkv3 = tier0 ? reinterpret_cast<kv3_load_fn>(GetProcAddress(
                            tier0, "?LoadKV3@@YA_NPEAVKeyValues3@@PEAVCUtlString@@PEBDAEBUKV3ID_t@@2I@Z"))
                      : nullptr;

    if (!g_set || !g_destroy || !g_create || !g_loadkv3) {
        log::write("materials: missing engine function (kv3=%p destroy=%p create=%p load=%p)",
                   reinterpret_cast<void*>(g_set), reinterpret_cast<void*>(g_destroy),
                   reinterpret_cast<void*>(g_create), reinterpret_cast<void*>(g_loadkv3));
        return false;
    }
    g_engine_ready = true;
    return true;
}

}

const char* const* names() { return k_names; }

bool ready() { return g_ready; }

std::uintptr_t find(int style_index) {
    if (style_index < 0 || style_index >= style::count) return 0;
    return g_loaded[style_index];
}

int with_through_walls(int style_index, bool through) {
    static constexpr int pairs[][2] = {
        { style::matte, style::matte_ignorez },
        { style::flat, style::flat_ignorez },
        { style::glow, style::glow_ignorez },
        { style::outlines, style::outlines_ignorez },
        { style::bloom, style::bloom_ignorez },
        { style::liquid, style::liquid_ignorez },
        { style::hologram, style::hologram_ignorez },
        { style::distortion, style::distortion_ignorez },
    };

    for (const auto& pair : pairs) {
        if (style_index == pair[0] || style_index == pair[1]) {
            return through ? pair[1] : pair[0];
        }
    }

    return style_index;
}

shading shading_of(int style_index) {
    switch (style_index) {
    case style::matte:
    case style::matte_ignorez:
    case style::metallic:
    case style::pearl:
        return shaded_lit;
    case style::glow:
    case style::glow_ignorez:
    case style::outlines:
    case style::outlines_ignorez:
    case style::distortion:
    case style::distortion_ignorez:
        return shaded_additive;
    default:
        return shaded_unlit;
    }
}

bool init() {
    if (g_ready) return true;
    if (g_attempted) return false;
    if (!engine()) return false;
    g_attempted = true;

    int made = 0;
    for (int i = 0; i < style::count; ++i) {
        char path[96];
        char file[64];

        const char* name = k_names[i];
        int len = 0;
        while (*name && len < 60) {
            file[len] = (*name == ' ') ? '_' : *name;
            ++name;
            ++len;
        }
        file[len] = '\0';
        snprintf(path, sizeof(path), "materials/dev/monarch_%s.vmat", file);
        g_loaded[i] = load(g_set, g_loadkv3, g_destroy, g_create, k_sources[i], path);
        if (g_loaded[i]) ++made;
    }

    g_ready = made > 0;
    log::write("materials: %d/%d cham materials created", made, static_cast<int>(style::count));
    return g_ready;
}

std::uintptr_t create_from_source(const char* source, const char* name) {
    if (!source || !name || !*name) return 0;
    if (!engine()) return 0;
    return load(g_set, g_loadkv3, g_destroy, g_create, source, name);
}

}
