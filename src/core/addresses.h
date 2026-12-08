#pragma once

#include <cstdint>

namespace addr {

namespace client {
inline constexpr std::uintptr_t buildmodernskin = 0xE42820;
inline constexpr std::uintptr_t attributeset = 0x11A2D30;
inline constexpr std::uintptr_t meshgroupmask = 0xAC7690;
inline constexpr std::uintptr_t regenerateskins = 0x829E50;
}

inline constexpr const char* overrideview =
    "client.dll:40 53 57 48 83 EC ?? 48 8B FA E8";
inline constexpr const char* generateprimitives =
    "scenesystem.dll:48 8B C4 48 89 58 ?? 4C 89 40 ?? 48 89 50";
inline constexpr const char* initpathbuffer =
    "client.dll:48 89 5C 24 ?? 57 48 83 EC ?? 8B 41 ?? 48 8D 79";
inline constexpr const char* precacheresource =
    "resourcesystem.dll:40 53 55 57 48 81 EC 80 00 00 00";

inline constexpr const char* drawsceneobject =
    "scenesystem.dll:48 8B C4 4C 89 40 ?? 48 89 50 ?? 55 53 41 57";
inline constexpr const char* plantedc4 =
    "client.dll:488B1D*????????488BD34C8B81";
inline constexpr const char* viewmodeloffsets =
    "client.dll:48 8B C4 55 56 57 41 57 48 8D A8 ?? ?? ?? ?? 48 81 EC ?? ?? ?? ?? 48 8B F9";
inline constexpr const char* drawlegs =
    "client.dll:4C 8B DC 55 53 56 57 41 56";
inline constexpr const char* renderscope =
    "client.dll:48 8B C4 53 57 48 83 EC ?? 48 8B FA";
inline constexpr const char* rendercrosshair =
    "client.dll:48895C24??574883EC??488BD9E8????????4885C0";

inline constexpr const char* preparematerial =
    "materialsystem2.dll:48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 30 48 8B 59 20";
inline constexpr const char* createMaterial =
    "materialsystem2.dll:48 89 5C 24 ?? 48 89 6C 24 ?? 48 89 74 24 ?? 48 89 7C 24 ?? 41 56 48 81 EC ?? ?? ?? ?? 48 8B 05";
inline constexpr const char* pixelShaderCreate =
    "rendersystemdx11.dll:48 8B C4 55 56 48 8D 6C 24 88 48 81 EC 78 01 00 00 48 89 78 E8 45 32 DB 4C 89 60 E0 4C 8B E2 4C 89 68 D8 4C 8B E9 4C 89 70 D0 45 33 F6 4C 89 78 C8 8B 05 ?? ?? ?? ?? 49 63 F0 44 89 74 24 30 44 88 5C 24 34 83 F8 05";
inline constexpr const char* kv3load =
    "tier0.dll:44 24 28 48 89 7C 24 20 E8 ?? ?? ?? ?? 0F B6 D8 8B 4C 24 44";
inline constexpr const char* kv3alloc =
    "tier0.dll:40 53 48 83 EC 30 80 FA 06 0F B6 C2 41 B9 16";
inline constexpr const char* kv3destroy =
    "tier0.dll:40 57 41 57 48 83 EC 38 4C 8B 01 44 8B FA 49 8B C0 48 8B F9 48 C1 E8 02";

}
