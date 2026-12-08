#pragma once

#include <cstdint>

namespace upd {
namespace offsets {

namespace client {
inline constexpr std::uintptr_t entitylist       = 0x27145B0;
inline constexpr std::uintptr_t playercontroller = 0x2536300;
inline constexpr std::uintptr_t playerpawn       = 0x255EAB8;
inline constexpr std::uintptr_t viewmatrix       = 0x25643D0;
inline constexpr std::uintptr_t viewangles       = 0x2574BE8;
inline constexpr std::uintptr_t globalvars       = 0x222AAD0;
inline constexpr std::uintptr_t gamerules        = 0x255E3F8;
inline constexpr std::uintptr_t input            = 0x2574560;
inline constexpr std::uintptr_t weaponC4         = 0x24C2C00;
inline constexpr std::uintptr_t phys2world       = 0x2221B10;
}

namespace engine {
inline constexpr std::uintptr_t buildnumber   = 0x6B2D1C;
inline constexpr std::uintptr_t networkclient = 0x9AFB70;
inline constexpr std::uintptr_t localplayer   = 0xF8;
inline constexpr std::uintptr_t tickcount     = 0x398;
}

namespace buttons {
inline constexpr std::uintptr_t jump    = 0x222EE90;
inline constexpr std::uintptr_t attack  = 0x222E980;
inline constexpr std::uintptr_t attack2 = 0x222EA10;
inline constexpr std::uintptr_t forward = 0x222EBC0;
inline constexpr std::uintptr_t back    = 0x222EC50;
inline constexpr std::uintptr_t left    = 0x222ECE0;
inline constexpr std::uintptr_t right   = 0x222ED70;
inline constexpr std::uintptr_t duck    = 0x222EF20;
inline constexpr std::uintptr_t use     = 0x222EE00;
inline constexpr std::uintptr_t reload  = 0x222E8F0;
inline constexpr std::uintptr_t sprint  = 0x222E860;
}

namespace addresses {
inline constexpr std::uintptr_t buildmodernskin = 0xE42820;
inline constexpr std::uintptr_t attributeset    = 0x11A2D30;
inline constexpr std::uintptr_t meshgroupmask   = 0xAC7690;
inline constexpr std::uintptr_t regenerateskins = 0x829E50;
}

namespace entity {
inline constexpr std::uintptr_t gamescenenode = 0x330;
inline constexpr std::uintptr_t collision     = 0xD30;
inline constexpr std::uintptr_t ownerentity   = 0x520;
inline constexpr std::uintptr_t maxhealth     = 0x348;
inline constexpr std::uintptr_t health        = 0x34C;
inline constexpr std::uintptr_t velocity      = 0x3F8;
inline constexpr std::uintptr_t lifestate      = 0x354;
inline constexpr std::uintptr_t team          = 0x3E7;
inline constexpr std::uintptr_t subclassid    = 0x380;
inline constexpr std::uintptr_t viewoffset    = 0xF60;
}

namespace scene {
inline constexpr std::uintptr_t origin     = 0xC8;
inline constexpr std::uintptr_t rotation   = 0xD4;
inline constexpr std::uintptr_t dormant    = 0x103;
inline constexpr std::uintptr_t modelstate = 0x140;
inline constexpr std::uintptr_t bones      = 0x1C0;
}

namespace pawn {
inline constexpr std::uintptr_t shotsfired        = 0x1EE8;
inline constexpr std::uintptr_t eyeangles         = 0x3630;
inline constexpr std::uintptr_t armorvalue        = 0x1F00;
inline constexpr std::uintptr_t weaponservices    = 0x12F0;
inline constexpr std::uintptr_t itemservices      = 0x12F8;
inline constexpr std::uintptr_t observerservices  = 0x1308;
inline constexpr std::uintptr_t isscoped          = 0x1ED0;
inline constexpr std::uintptr_t isdefusing        = 0x1ED2;
inline constexpr std::uintptr_t flashduration     = 0x1510;
inline constexpr std::uintptr_t spotted           = 0x1EC0;
}

namespace lightenv {
inline constexpr std::uintptr_t component  = 0x1098;
inline constexpr std::uintptr_t color      = 0x78;
inline constexpr std::uintptr_t brightness = 0x80;
inline constexpr std::uintptr_t skycolor   = 0x190;
inline constexpr std::uintptr_t skyambient = 0x198;
}

namespace envsky {
inline constexpr std::uintptr_t tint         = 0x10AC;
inline constexpr std::uintptr_t tintlighting = 0x10B0;
}

namespace weaponservices {
inline constexpr std::uintptr_t myweapons    = 0x48;
inline constexpr std::uintptr_t activeweapon = 0x60;
}

namespace itemservices {
inline constexpr std::uintptr_t hasdefuser = 0x48;
inline constexpr std::uintptr_t hashelmet  = 0x49;
}

namespace econ {
inline constexpr std::uintptr_t attributemanager = 0x1290;
inline constexpr std::uintptr_t item             = 0x50;
inline constexpr std::uintptr_t itemdef          = 0x1BA;
}

namespace smoke {
inline constexpr std::uintptr_t didsmoke  = 0x1364;
inline constexpr std::uintptr_t tickbegin = 0x1360;
inline constexpr std::uintptr_t spawned   = 0x13AA;
}

namespace weapon {
inline constexpr std::uintptr_t reloading = 0x1A7C;
}

namespace planted {
inline constexpr std::uintptr_t ticking  = 0x1288;
inline constexpr std::uintptr_t site     = 0x128C;
inline constexpr std::uintptr_t blow     = 0x12B8;
inline constexpr std::uintptr_t exploded = 0x12BD;
inline constexpr std::uintptr_t length   = 0x12C0;
inline constexpr std::uintptr_t defusing = 0x12C4;
inline constexpr std::uintptr_t defused  = 0x12DC;
}

namespace c4 {
inline constexpr std::uintptr_t startedarming = 0x1F68;
}

namespace observer {
inline constexpr std::uintptr_t mode   = 0x48;
inline constexpr std::uintptr_t target = 0x4C;
}

namespace controller {
inline constexpr std::uintptr_t name       = 0x878;
inline constexpr std::uintptr_t rawname    = 0x6FC;
inline constexpr std::uintptr_t playerpawn = 0x92C;
inline constexpr std::uintptr_t money      = 0x818;
inline constexpr std::uintptr_t account    = 0x40;
inline constexpr std::uintptr_t hashelmet  = 0x941;
inline constexpr std::uintptr_t hasdefuser = 0x940;
}

namespace features {

inline constexpr std::uintptr_t vdata_damage         = 0x820;
inline constexpr std::uintptr_t vdata_headshot       = 0x824;
inline constexpr std::uintptr_t vdata_armor_ratio    = 0x828;
inline constexpr std::uintptr_t vdata_penetration    = 0x82C;
inline constexpr std::uintptr_t vdata_range          = 0x830;
inline constexpr std::uintptr_t vdata_range_modifier = 0x834;

inline constexpr std::uintptr_t k_subclass_id     = 0x380;
inline constexpr std::uintptr_t k_gloves_item_view = 0x17A0;
inline constexpr std::uintptr_t k_reapply_gloves   = 0x179D;

inline constexpr std::uintptr_t k_glow           = 0xDE8;
inline constexpr std::uintptr_t k_glow_type      = 0x30;
inline constexpr std::uintptr_t k_glow_range     = 0x38;
inline constexpr std::uintptr_t k_glow_range_min = 0x3C;
inline constexpr std::uintptr_t k_glow_color     = 0x40;
inline constexpr std::uintptr_t k_glowing        = 0x51;

inline constexpr std::uintptr_t k_weapon_type     = 0x520;
inline constexpr std::uintptr_t k_throw_velocity  = 0x858;
inline constexpr std::uintptr_t k_pin_pulled      = 0x1F63;
inline constexpr std::uintptr_t k_throw_animating = 0x1F65;
inline constexpr std::uintptr_t k_throw_time      = 0x1F68;
inline constexpr std::uintptr_t k_throw_strength  = 0x1F70;
inline constexpr std::uintptr_t k_thrower_handle  = 0x1290;
inline constexpr std::uintptr_t k_explode_began   = 0x12FC;

inline constexpr std::uintptr_t k_flags                = 0x3F4;
inline constexpr std::uintptr_t k_actual_move_type     = 0x526;
inline constexpr std::uintptr_t k_movement_services    = 0x1330;
inline constexpr std::uintptr_t k_collision            = 0xD30;
inline constexpr std::uintptr_t k_collision_mins       = 0x40;
inline constexpr std::uintptr_t k_collision_maxs       = 0x4C;
inline constexpr std::uintptr_t k_duck_amount          = 0x40C;
inline constexpr std::uintptr_t k_trace_this           = 0x638;
inline constexpr std::uintptr_t k_services_owner       = 0x38;
inline constexpr std::uintptr_t k_owner_collision_mask = 0xD48;

inline constexpr std::uintptr_t k_input_block   = 0x228;
inline constexpr std::uintptr_t k_block_angles  = 0x460;
inline constexpr std::uintptr_t k_block_forward = 0x50;
inline constexpr std::uintptr_t k_block_side    = 0x54;
inline constexpr std::uintptr_t k_move_type     = 0x525;

inline constexpr std::uintptr_t k_param_count  = 0x18;
inline constexpr std::uintptr_t k_param_array  = 0x20;
inline constexpr std::uintptr_t k_param_stride = 0x40;
inline constexpr std::uintptr_t k_param_name   = 0x28;

inline constexpr std::uintptr_t k_material_binding = 0xD0;
inline constexpr std::uintptr_t k_sky_color        = 0xE8;
}

}
}
