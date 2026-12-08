#pragma once

namespace upd {
namespace patterns {

namespace named {
inline constexpr const char* overrideview      = "client.dll:40 53 57 48 83 EC ?? 48 8B FA E8";
inline constexpr const char* generateprimitives = "scenesystem.dll:48 8B C4 48 89 58 ?? 4C 89 40 ?? 48 89 50";
inline constexpr const char* initpathbuffer    = "client.dll:48 89 5C 24 ?? 57 48 83 EC ?? 8B 41 ?? 48 8D 79";
inline constexpr const char* precacheresource  = "resourcesystem.dll:40 53 55 57 48 81 EC 80 00 00 00";
inline constexpr const char* drawsceneobject   = "scenesystem.dll:48 8B C4 4C 89 40 ?? 48 89 50 ?? 55 53 41 57";
inline constexpr const char* plantedc4         = "client.dll:488B1D*????????488BD34C8B81";
inline constexpr const char* viewmodeloffsets  = "client.dll:48 8B C4 55 56 57 41 57 48 8D A8 ?? ?? ?? ?? 48 81 EC ?? ?? ?? ?? 48 8B F9";
inline constexpr const char* drawlegs          = "client.dll:4C 8B DC 55 53 56 57 41 56";
inline constexpr const char* renderscope       = "client.dll:48 8B C4 53 57 48 83 EC ?? 48 8B FA";
inline constexpr const char* rendercrosshair   = "client.dll:48895C24??574883EC??488BD9E8????????4885C0";
inline constexpr const char* tracefilterinit   = "client.dll:48895C24??48897424??574883EC??0FB641??33FF24";
inline constexpr const char* tracebulletinit   = "client.dll:48895C24??48897424??574883EC??488D79??33F6C747";
inline constexpr const char* tracebullet       = "client.dll:48895C24??48896C24??48897424??57415641574883EC??????????4D8D71";
inline constexpr const char* preparematerial   = "materialsystem2.dll:48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 30 48 8B 59 20";
inline constexpr const char* createMaterial    = "materialsystem2.dll:48 89 5C 24 ?? 48 89 6C 24 ?? 48 89 74 24 ?? 48 89 7C 24 ?? 41 56 48 81 EC ?? ?? ?? ?? 48 8B 05";
inline constexpr const char* pixelShaderCreate = "rendersystemdx11.dll:48 8B C4 55 56 48 8D 6C 24 88 48 81 EC 78 01 00 00 48 89 78 E8 45 32 DB 4C 89 60 E0 4C 8B E2 4C 89 68 D8 4C 8B E9 4C 89 70 D0 45 33 F6 4C 89 78 C8 8B 05 ?? ?? ?? ?? 49 63 F0 44 89 74 24 30 44 88 5C 24 34 83 F8 05";
inline constexpr const char* kv3load           = "tier0.dll:44 24 28 48 89 7C 24 20 E8 ?? ?? ?? ?? 0F B6 D8 8B 4C 24 44";
inline constexpr const char* kv3alloc          = "tier0.dll:40 53 48 83 EC 30 80 FA 06 0F B6 C2 41 B9 16";
inline constexpr const char* kv3destroy        = "tier0.dll:40 57 41 57 48 83 EC 38 4C 8B 01 44 8B FA 49 8B C0 48 8B F9 48 C1 E8 02";
}

namespace inline_sigs {
inline constexpr const char* frame_stage       = "client.dll:48 89 5C 24 ?? 48 89 6C 24 ?? 57 48 83 EC ?? 48 8B F9 33 ED 48 8B 89";
inline constexpr const char* invalidate_desc   = "client.dll:48 89 5C 24 ?? 48 89 74 24 ?? 57 48 83 EC 20 48 8D B9 ?? ?? ?? ?? 48 8B F1";
inline constexpr const char* set_bodygroup     = "client.dll:85 D2 0F 88 ?? ?? ?? ?? 55 56 57";
inline constexpr const char* get_viewmodel     = "client.dll:40 53 48 83 EC 20 48 8B D9 E8 ?? ?? ?? ?? 48 83 BB 88 03 00 00 00";
inline constexpr const char* set_player_model  = "client.dll:40 53 48 83 EC ?? 48 8B D9 4C 8B C2 48 8B 0D ?? ?? ?? ?? 48 8D 54 24";
inline constexpr const char* item_schema       = "client.dll:48 83 EC 28 48 8B 05 ?? ?? ?? ?? 48 85 C0 0F 85 81";
inline constexpr const char* world_queue       = "scenesystem.dll:48 8B 05 ?? ?? ?? ?? 48 C1 E1 04";
inline constexpr const char* draw_object_array = "scenesystem.dll:48 8B C4 48 89 50 ?? 48 89 48 ?? 55 53 56 57 41 54 41 55 41 56 41 57 48 8D A8 ?? ?? ?? ?? 48 81 EC ?? ?? ?? ?? 0F 29 70";
inline constexpr const char* draw_skybox_array = "scenesystem.dll:45 85 C9 0F 8E ?? ?? ?? ?? 4C 8B DC";
inline constexpr const char* exec_cmd          = "engine2.dll:48 8B C4 48 89 58 ? 48 89 68 ? 48 89 70 ? 57 41 56 41 57 48 81 EC ? ? ? ? 0F 29 70 ? 41 0F B6 E9";
inline constexpr const char* create_move       = "client.dll:85 D2 0F 85 ? ? ? ? 48 8B C4 44 88 40 18";
inline constexpr const char* trace_filter      = "client.dll:48 89 5C 24 ? 48 89 74 24 ? 57 48 83 EC ? 0F B6 41 ? 33 FF C7 41";
inline constexpr const char* trace_bbox_call   = "client.dll:E8 ? ? ? ? 0F 2F 75 4C";
inline constexpr const char* trace_shape       = "client.dll:48 89 54 24 ? 48 89 4C 24 ? 55 53 56 57 41 54 41 56 41 57 48 8D AC 24 F0 DB FF FF";
inline constexpr const char* trace_filter_ray  = "client.dll:48 89 5C 24 ? 48 89 74 24 ? 57 48 83 EC ? 0F B6 41 ? 33 FF C7 41";
inline constexpr const char* event_controller  = "client.dll:488D05*????????4D8BF8488901+80~";
inline constexpr const char* event_float       = "client.dll:>E8????????0F28D8895C2420";
inline constexpr const char* event_int         = "client.dll:>E8????????3D00800000";
inline constexpr const char* event_dispatch    = "client.dll:40535641544883EC30488BF6";
inline constexpr const char* event_slot        = "client.dll:488B0D*????????488B01FF50??FFC3";
}

}
}
