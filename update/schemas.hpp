#pragma once

#include <cstdint>

namespace upd {
namespace schemas {

namespace scene {
inline constexpr std::uintptr_t owner       = 0x30;
inline constexpr std::uintptr_t parent      = 0x38;
inline constexpr std::uintptr_t child       = 0x40;
inline constexpr std::uintptr_t nextsibling = 0x48;
inline constexpr std::uintptr_t scale       = 0xC4;
inline constexpr std::uintptr_t absscale     = 0xE0;
}

namespace model {
inline constexpr std::uintptr_t meshgroupmask = 0x208;
}

namespace econ {
inline constexpr std::uintptr_t attributemanager   = 0x1290;
inline constexpr std::uintptr_t fallbackpaintkit    = 0x18A8;
inline constexpr std::uintptr_t fallbackseed        = 0x18AC;
inline constexpr std::uintptr_t fallbackwear        = 0x18B0;
inline constexpr std::uintptr_t fallbackstattrak    = 0x18B4;
inline constexpr std::uintptr_t viewmodelattachment = 0x18D8;
inline constexpr std::uintptr_t compositematerial   = 0x610;
}

namespace attributes {
inline constexpr std::uintptr_t item = 0x50;
}

namespace itemview {
inline constexpr std::uintptr_t restorematerial = 0x1B8;
inline constexpr std::uintptr_t defindex        = 0x1BA;
inline constexpr std::uintptr_t itemid          = 0x1C8;
inline constexpr std::uintptr_t itemidhigh      = 0x1D0;
inline constexpr std::uintptr_t itemidlow       = 0x1D4;
inline constexpr std::uintptr_t accountid       = 0x1D8;
inline constexpr std::uintptr_t initialized     = 0x1E8;
inline constexpr std::uintptr_t disallowsoc     = 0x1E9;
inline constexpr std::uintptr_t attributelist   = 0x208;
inline constexpr std::uintptr_t networked       = 0x280;
}

namespace attribute {
inline constexpr std::uintptr_t count  = 0x8;
inline constexpr std::uintptr_t data   = 0x10;
inline constexpr std::uintptr_t stride = 0x48;
inline constexpr std::uintptr_t def    = 0x30;
inline constexpr std::uintptr_t value  = 0x34;
}

namespace pawn {
inline constexpr std::uintptr_t hudmodelarms = 0x1DD8;
inline constexpr std::uintptr_t lefthanded   = 0x1DE8;
inline constexpr std::uintptr_t isscoped     = 0x1ED0;
}

namespace hudmodel {
inline constexpr std::uintptr_t swayx = 0x1284;
inline constexpr std::uintptr_t swayy = 0x1288;
inline constexpr std::uintptr_t swayz = 0x128C;
}

namespace weapons {
inline constexpr std::uintptr_t active = 0x60;
}

namespace viewsetup {
inline constexpr std::uintptr_t fov          = 0x498;
inline constexpr std::uintptr_t fovviewmodel = 0x49C;
inline constexpr std::uintptr_t origin       = 0x4A0;
inline constexpr std::uintptr_t angles       = 0x4B8;
inline constexpr std::uintptr_t aspect       = 0x4D4;
inline constexpr std::uintptr_t flags        = 0x551;
inline constexpr std::uint8_t  explicit_aspect = 1u << 1;
}

namespace schema {
inline constexpr std::uintptr_t paintkitstable  = 0x2A0;
inline constexpr std::uintptr_t paintkitstride  = 0x20;
inline constexpr std::uintptr_t paintkitptr     = 0x18;
}

}
}
