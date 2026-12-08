#include "features/visuals/visuals.h"

#include "overlay/scale.h"
#include "menu/theme.h"

#include <algorithm>
#include <cstdio>

namespace vsp::visuals {

ImVec4 draw_armor(const player& p, ImDrawList* target) {
    settings& s = cfg();
    if (!s.armor || p.armor <= 0) return ImVec4{ 0.f, 0.f, 0.f, 0.f };
    ImDrawList* dl = target ? target : ImGui::GetBackgroundDrawList();

    const float thickness = std::max(1.0f, scale::px(s.armor_thickness));

    const float push = (s.health && s.health_side == s.armor_side)
                           ? std::max(1.0f, scale::px(s.health_thickness)) + scale::px(2.0f)
                           : 0.0f;
    const esp_bar_geometry bar = esp_bar_rect(p, s.armor_side, thickness, push);
    const bool vertical = bar.side == esp_side_left || bar.side == esp_side_right;

    const float clamped =
        std::clamp(smooth_bar_fraction(p.pawn, static_cast<float>(p.armor) / 100.0f, s.armor_smooth),
                   0.0f, 1.0f);

    ImVec2 fill_min = bar.min;
    ImVec2 fill_max = bar.max;
    if (vertical) {
        const float h = bar.max.y - bar.min.y;
        fill_min.y = bar.max.y - h * clamped;
    } else {
        const float w = bar.max.x - bar.min.x;
        fill_max.x = bar.min.x + w * clamped;
    }

    const float edge = scale::px(1.0f);
    dl->AddRect(ImVec2(bar.min.x - edge, bar.min.y - edge),
                ImVec2(bar.max.x + edge, bar.max.y + edge), IM_COL32(0, 0, 0, 190), 0.0f,
                0, scale::px(2.0f));

    if (s.armor_gradient)
        dl->AddRectFilledMultiColor(fill_min, fill_max, s.colorarmor, s.colorarmor,
                                    s.colorarmor2, s.colorarmor2);
    else
        dl->AddRectFilled(fill_min, fill_max, s.colorarmor);

    if (s.armor_text) {
        char buffer[16]{};
        std::snprintf(buffer, sizeof(buffer), "%d", p.armor);
        const ImVec2 size = text_size(buffer);
        ImVec2 at{};

        if (vertical) {
            const float mid = (bar.min.y + bar.max.y) * 0.5f - size.y * 0.5f;
            at = ImVec2(bar.side == esp_side_left ? bar.min.x - scale::px(5.0f) - size.x
                                                  : bar.max.x + scale::px(5.0f),
                        mid);
        } else {
            at = ImVec2((bar.min.x + bar.max.x) * 0.5f - size.x * 0.5f,
                        bar.side == esp_side_top ? bar.min.y - size.y - scale::px(2.0f)
                                                 : bar.max.y + scale::px(2.0f));
        }
        text(dl, at, s.colorarmor, buffer);
    }

    return ImVec4{ bar.min.x - edge, bar.min.y - edge, bar.max.x + edge, bar.max.y + edge };
}

}
