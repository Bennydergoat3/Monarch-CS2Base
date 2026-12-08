#pragma once

#include <cstdint>

namespace vsp::chams {

std::uint32_t health_colour( int health );

void set_death_highlight(std::uintptr_t pawn, std::uint32_t color, float seconds);

void update_targets();

bool install();

}
