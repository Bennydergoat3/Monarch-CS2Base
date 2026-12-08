#include "cvar.h"
#include <windows.h>
#include <cstring>
#include "../features/visuals/visuals.h"

namespace vsp::cvar {
namespace {
using create_interface_fn = void* (*)(const char* name, int* return_code);

std::uintptr_t g_icvar = 0;
bool g_tried = false;

std::uintptr_t find_interface(const char* iface) {
    static const char* const modules[] = { "tier0.dll", "engine2.dll", "client.dll" };
    for (const char* module : modules) {
        const HMODULE handle = GetModuleHandleA(module);
        if (!handle) continue;
        const auto create = reinterpret_cast<create_interface_fn>(
            GetProcAddress(handle, "CreateInterface"));
        if (!create) continue;
        int code = 0;
        if (void* result = create(iface, &code)) return reinterpret_cast<std::uintptr_t>(result);
    }
    return 0;
}

bool name_matches(std::uintptr_t cvar, const char* name) {
    const std::uintptr_t name_ptr = visuals::rd<std::uintptr_t>(cvar);
    if (!name_ptr) return false;
    char buffer[96]{};
    if (!visuals::safe_copy(buffer, name_ptr, sizeof(buffer) - 1)) return false;
    return _stricmp(buffer, name) == 0;
}

void* cvar_by_name(const char* name) {
    const auto base = g_icvar;
    if (!base) return nullptr;

    const std::uintptr_t array = visuals::rd<std::uintptr_t>(base + 0x40);
    const std::uint32_t count = visuals::rd<std::uint16_t>(base + 0x58);
    if (array && count > 0 && count < 20000) {
        for (std::uint32_t i = 0; i < count; ++i) {
            const std::uintptr_t cvar = visuals::rd<std::uintptr_t>(array + i * 8);
            if (cvar && name_matches(cvar, name)) return reinterpret_cast<void*>(cvar);
        }
        return nullptr;
    }

    const auto allocation = visuals::rd<std::uint16_t>(base + 0x4A);
    const auto capacity = static_cast<std::uint16_t>(allocation & 0x7FFF);
    const std::uintptr_t container = visuals::rd<std::uintptr_t>(base + 0x50);
    if (!container || capacity == 0) return nullptr;

    for (std::uint16_t i = 0; i < capacity; ++i) {
        const std::uintptr_t cvar = visuals::rd<std::uintptr_t>(container + i * 0x10);
        if (cvar && name_matches(cvar, name)) return reinterpret_cast<void*>(cvar);
    }
    return nullptr;
}
}

bool ready() {
    if (!g_tried) {
        g_tried = true;
        g_icvar = find_interface("VEngineCvar007");
    }
    return g_icvar != 0;
}

std::uintptr_t find(const char* name) {
    if (!ready()) return 0;
    return reinterpret_cast<std::uintptr_t>(cvar_by_name(name));
}

bool set_float(const char* name, float value) {
    const std::uintptr_t cvar = find(name);
    if (!cvar) return false;
    return set_float_at(cvar, value);
}

bool set_float_at(std::uintptr_t cvar, float value) {
    if (!cvar) return false;

    const std::uint32_t type = visuals::rd<std::uint16_t>(cvar + 0x28);
    if (type == 0) {
        const unsigned char byte = value != 0.0f ? 1 : 0;
        visuals::write_bytes(cvar + 0x58, &byte, sizeof(byte));
        return true;
    }
    if (type == 3) {
        const std::int32_t integer = static_cast<std::int32_t>(value);
        visuals::write_bytes(cvar + 0x58, &integer, sizeof(integer));
        return true;
    }

    visuals::write_bytes(cvar + 0x58, &value, sizeof(value));
    return true;
}

float get_float(const char* name, float fallback) {
    const std::uintptr_t cvar = find(name);
    if (!cvar) return fallback;

    const std::uint32_t type = visuals::rd<std::uint16_t>(cvar + 0x28);
    if (type == 0) return visuals::rd<std::uint8_t>(cvar + 0x58) != 0 ? 1.0f : 0.0f;
    if (type == 3) return static_cast<float>(visuals::rd<std::int32_t>(cvar + 0x58));
    return visuals::rd<float>(cvar + 0x58);
}

bool get_bool_at(std::uintptr_t cvar, bool fallback) {
    if (!cvar) return fallback;

    const std::uint32_t type = visuals::rd<std::uint16_t>(cvar + 0x28);
    if (type != 0) return fallback;
    return visuals::rd<std::uint8_t>(cvar + 0x58) != 0;
}
}
