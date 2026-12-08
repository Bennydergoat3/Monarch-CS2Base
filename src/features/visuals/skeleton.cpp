#include "features/visuals/visuals.h"

#include "overlay/scale.h"
#include "menu/theme.h"

namespace vsp::visuals {

namespace {

constexpr int g_links[][2] = {
    { bone_head, bone_neck },
    { bone_neck, bone_spine2 },
    { bone_spine2, bone_spine1 },
    { bone_spine1, bone_pelvis },
    { bone_spine2, bone_lupperarm },
    { bone_lupperarm, bone_lforearm },
    { bone_lforearm, bone_lhand },
    { bone_spine2, bone_rupperarm },
    { bone_rupperarm, bone_rforearm },
    { bone_rforearm, bone_rhand },
    { bone_pelvis, bone_lthigh },
    { bone_lthigh, bone_lcalf },
    { bone_lcalf, bone_lfoot },
    { bone_pelvis, bone_rthigh },
    { bone_rthigh, bone_rcalf },
    { bone_rcalf, bone_rfoot },
};

}

void draw_skeleton(const player& p, ImDrawList* target) {
    if (!p.hasbones) return;

    ImVec2 points[bone_count]{};
    bool valid[bone_count]{};
    for (int b = 0; b < bone_count; ++b)
        valid[b] = (p.bone[b].x != 0.0f || p.bone[b].y != 0.0f || p.bone[b].z != 0.0f) &&
                   world_to_screen(p.view, p.bone[b], points[b]);

    draw_skeleton_screen(points, valid, target);
}

void draw_skeleton_screen(const ImVec2* points, const bool* valid, ImDrawList* target) {
    ImDrawList* dl = target ? target : ImGui::GetBackgroundDrawList();

    const float thickness = cfg().skeleton_thickness < 0.5f
                                ? 0.5f
                                : scale::px(cfg().skeleton_thickness);
    const float edge = thickness + scale::px(1.5f);

    for (const auto& link : g_links)
        if (valid[link[0]] && valid[link[1]])
            dl->AddLine(points[link[0]], points[link[1]], IM_COL32(0, 0, 0, 210), edge);
    for (const auto& link : g_links)
        if (valid[link[0]] && valid[link[1]])
            dl->AddLine(points[link[0]], points[link[1]], cfg().colorskeleton, thickness);

    if (cfg().skeleton_joints)
        for (int b = 0; b < bone_count; ++b)
            if (valid[b])
            {
                dl->AddCircleFilled(points[b], thickness + scale::px(1.2f), IM_COL32(0, 0, 0, 210), 8);
                dl->AddCircleFilled(points[b], thickness < 1.0f ? 1.0f : thickness,
                                     cfg().colorskeleton, 8);
            }
}

}
