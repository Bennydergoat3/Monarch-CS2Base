#pragma once

#include <cstdint>

namespace vsp::materials {

enum style : int {
    matte = 0,
    matte_ignorez,
    flat,
    flat_ignorez,
    glow,
    glow_ignorez,
    outlines,
    outlines_ignorez,
    bloom,
    bloom_ignorez,
    liquid,
    liquid_ignorez,
    metallic,
    electric,
    hologram,
    hologram_ignorez,
    distortion,
    distortion_ignorez,
    pearl,
    count,
};

const char* const* names();

bool init();
bool ready();

std::uintptr_t find(int style_index);

int with_through_walls(int style_index, bool through);

enum shading : int {
    shaded_lit = 0,
    shaded_unlit,
    shaded_additive,
};

shading shading_of(int style_index);

std::uintptr_t create_from_source(const char* source, const char* name);

}
