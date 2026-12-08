#pragma once

#include <imgui.h>

namespace Menu {

    inline ImU32 kWindowBg = IM_COL32(45, 45, 45, 255);
    inline ImU32 kCardBg   = IM_COL32(51, 51, 51, 255);
    inline ImU32 kPanelBg  = IM_COL32(51, 51, 51, 255);

    inline ImU32 kPink  = IM_COL32(255, 139, 179, 255);
    inline ImU32 kTextHi = IM_COL32(238, 238, 243, 255);
    inline ImU32 kText   = IM_COL32(226, 226, 233, 255);
    inline constexpr ImU32 kDim = IM_COL32(118, 118, 128, 255);

    inline ImU32 kLine  = IM_COL32(255, 255, 255, 20);
    inline constexpr ImU32 kField = IM_COL32(255, 255, 255, 24);
    inline ImU32 kTrack = IM_COL32(255, 255, 255, 40);
    inline ImU32 kHover = IM_COL32(255, 255, 255, 14);
    inline constexpr ImU32 kInset = IM_COL32(0, 0, 0, 60);
}
