#include "features/visuals/visuals.h"

#include "overlay/scale.h"

#include <algorithm>
#include <cstring>

namespace vsp::visuals {
namespace {

constexpr int kSideCount = 4;
constexpr int kLaneCount = 3;

int g_placed[ kSideCount ][ kLaneCount ]{ };
float g_text_scale = 1.0f;

float bar_thickness(const settings& s, int side) {
    float thickness = 0.0f;
    if (s.health && s.health_side == side)
        thickness += std::max(1.0f, scale::px(s.health_thickness)) + scale::px(2.0f);
    if (s.armor && s.armor_side == side)
        thickness += std::max(1.0f, scale::px(s.armor_thickness)) + scale::px(2.0f);
    thickness *= g_text_scale;
    return std::max(1.0f, thickness);
}

}

float esp_bar_extent(const player& p, int side) {
    (void)p;
    return scale::px(3.0f) * g_text_scale + bar_thickness(cfg(), std::clamp(side, 0, 3));
}

esp_bar_geometry esp_bar_rect(const player& p, int side, float thickness, float push) {
    const ImVec2 mn = box_min(p);
    const ImVec2 mx = box_max(p);
    const float t = std::max(1.0f, thickness);
    const float offset = scale::px(3.0f) + push;

    esp_bar_geometry bar{};
    bar.side = std::clamp(side, 0, 3);
    switch (bar.side) {
    case esp_side_right:
        bar.min = ImVec2(mx.x + offset, mn.y);
        bar.max = ImVec2(mx.x + offset + t, mx.y);
        break;
    case esp_side_top:
        bar.min = ImVec2(mn.x, mn.y - offset - t);
        bar.max = ImVec2(mx.x, mn.y - offset);
        break;
    case esp_side_bottom:
        bar.min = ImVec2(mn.x, mx.y + offset);
        bar.max = ImVec2(mx.x, mx.y + offset + t);
        break;
    default:
        bar.min = ImVec2(mn.x - offset - t, mn.y);
        bar.max = ImVec2(mn.x - offset, mx.y);
        break;
    }
    return bar;
}

void esp_reset_text_slots( ) {
    std::memset( g_placed, 0, sizeof( g_placed ) );
}

ImVec4 esp_text_slot(const player& p, int order, int side, int lane, float width,
                     float height) {
    (void)order;
    const ImVec2 mn = box_min(p);
    const ImVec2 mx = box_max(p);
    side = std::clamp(side, 0, 3);
    lane = std::clamp(lane, 0, 2);

    const float push = esp_bar_extent(p, side);
    const float gap = scale::px(6.0f) * g_text_scale;
    const float step = height + scale::px(1.0f) * g_text_scale;
    const int placed = g_placed[side][lane];
    const float rows = static_cast<float>(placed);

    float x = mn.x;
    float y = mn.y;
    if (side == esp_side_left || side == esp_side_right) {

        int fit = step > 0.0f ? static_cast<int>((mx.y - mn.y - height) / step) : 0;
        if (fit < 0) fit = 0;
        const int index = static_cast<int>(rows);
        switch (lane) {
        case 1:
            y = (mn.y + mx.y) * 0.5f - height * 0.5f;
            if (index >= fit / 2 + 1) y = mn.y - step * (index - fit / 2);
            break;
        case 2:
            y = mx.y - height - step * rows;
            break;
        default:
            y = index < fit ? mn.y + step * rows : mn.y - step * (index - fit + 1);
            break;
        }
    } else {
        y = side == esp_side_top ? mn.y - gap - push - height - step * rows
                                 : mx.y + gap + push + step * rows;
        switch (lane) {
        case 0: x = mn.x; break;
        case 1: x = (mn.x + mx.x) * 0.5f - width * 0.5f; break;
        default: x = mx.x - width; break;
        }
    }

    if (side == esp_side_left) x = mn.x - gap - push - width;
    else if (side == esp_side_right) x = mx.x + gap + push;

    ++g_placed[side][lane];

    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const float max_x = std::max(1.0f, display.x - width - 1.0f);
    const float max_y = std::max(1.0f, display.y - height - 1.0f);
    x = std::clamp(x, 1.0f, max_x);
    y = std::clamp(y, 1.0f, max_y);
    return ImVec4{ x, y, x + width, y + height };
}

void esp_set_text_scale(float value) {
    if (!(value > 0.0f)) value = 1.0f;
    if (value < 0.75f) value = 0.75f;
    if (value > 1.5f) value = 1.5f;
    g_text_scale = value;
}

float esp_text_scale() { return g_text_scale; }

}
