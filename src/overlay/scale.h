#pragma once

#include <imgui.h>

namespace vsp::scale {

void update(void* hwnd);

float px(float value);
float px_min(float value);

struct ui_scope {
    ui_scope();
    ~ui_scope();
    ui_scope(const ui_scope&) = delete;
    ui_scope& operator=(const ui_scope&) = delete;
};

}
