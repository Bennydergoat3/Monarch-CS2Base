#pragma once

#include <imgui.h>

namespace vsp::grenades {

struct settings {

    bool predict = false;
    float linger = 3.0f;
    bool local_only = false;
    bool predict_bounces = true;
    float predict_thickness = 2.0f;
    ImU32 predict_colour = IM_COL32(255, 255, 255, 200);

    bool predict_bloom = true;
    float predict_bloom_radius = 3.0f;
    ImU32 predict_bloom_colour = IM_COL32(120, 170, 255, 58);
    float predict_bounce_size = 4.0f;
    ImU32 predict_bounce_colour = IM_COL32(120, 170, 255, 235);
    float predict_endpoint_size = 8.0f;
    ImU32 predict_endpoint_colour = IM_COL32(255, 255, 255, 235);
};

settings& cfg();

void render();

void on_create_move();

void on_render();

}
