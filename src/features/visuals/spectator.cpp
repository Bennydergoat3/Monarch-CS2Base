#include "features/visuals/visuals.h"

#include "sdk/offsets.h"
#include "overlay/scale.h"
#include "menu/theme.h"

#include <windows.h>

namespace vsp::visuals {

void draw_spectators(const world& w) {
    const std::uintptr_t local = rd<std::uintptr_t>(w.client + off::client::playerpawn);
    if (!local) return;

    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    float y = scale::px(12.0f);

    for (int index = 1; index <= 64; ++index) {
        const cached_info info = cached_at(index);
        if (!info.pawn || !info.observerservices || !info.name) continue;

        if (rd<std::uint8_t>(info.observerservices + off::observer::mode) == 0) continue;

        const std::uintptr_t target = entity_from_handle(
            w.system, rd<std::uint32_t>(info.observerservices + off::observer::target));
        if (target != local) continue;

        char line[96]{};
        wsprintfA(line, "spectating: %s", info.name);
        text(dl, ImVec2(scale::px(14.0f), y), cfg().colorspectator, line);
        y += scale::px(12.0f);
        if (y > scale::px(100.0f)) break;
    }
}

}
