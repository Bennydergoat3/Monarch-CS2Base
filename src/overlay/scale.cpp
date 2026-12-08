#include "overlay/scale.h"

#include <algorithm>
#include <windows.h>

namespace vsp::scale {

namespace {

float g_windows = 1.0f;
int g_ui_depth = 0;

float query_dpi(HWND window) {
    UINT dpi = 96;

    static HMODULE user32 = ::GetModuleHandleA("user32.dll");
    typedef UINT(WINAPI * get_dpi_for_window_fn)(HWND);
    static get_dpi_for_window_fn get_dpi_for_window = nullptr;
    if (!get_dpi_for_window && user32)
        get_dpi_for_window =
            reinterpret_cast<get_dpi_for_window_fn>(::GetProcAddress(user32, "GetDpiForWindow"));
    if (get_dpi_for_window && window) {
        const UINT value = get_dpi_for_window(window);
        if (value >= 48)
            dpi = value;
    }

    if (dpi == 96 && window) {
        static HMODULE shcore = ::LoadLibraryA("shcore.dll");
        typedef HRESULT(WINAPI * get_dpi_for_monitor_fn)(HMONITOR, int, UINT*, UINT*);
        static get_dpi_for_monitor_fn get_dpi_for_monitor = nullptr;
        if (!get_dpi_for_monitor && shcore)
            get_dpi_for_monitor = reinterpret_cast<get_dpi_for_monitor_fn>(
                ::GetProcAddress(shcore, "GetDpiForMonitor"));
        if (get_dpi_for_monitor) {
            UINT xdpi = 96, ydpi = 96;
            const HMONITOR monitor = ::MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
            if (SUCCEEDED(get_dpi_for_monitor(monitor, 0 , &xdpi, &ydpi))) {
                if (xdpi >= 48)
                    dpi = xdpi;
                else if (ydpi >= 48)
                    dpi = ydpi;
            }
        }
    }

    return static_cast<float>(dpi) / 96.0f;
}

float factor() {
    if (g_ui_depth > 0)
        return 1.0f;

    const float height = ImGui::GetIO().DisplaySize.y;
    const float factor = ((height > 1.0f ? height : 1080.0f) / 1080.0f) * g_windows;
    return std::clamp(factor, 0.5f, 4.0f);
}

}

void update(void* hwnd) {
    const float scale = query_dpi(static_cast<HWND>(hwnd));
    if (scale > 0.0f)
        g_windows = scale;
}

float px(float value) {
    return value * factor();
}

float px_min(float value) {
    return std::max(1.0f, px(value));
}

ui_scope::ui_scope() {
    ++g_ui_depth;
}

ui_scope::~ui_scope() {
    if (g_ui_depth > 0)
        --g_ui_depth;
}

}
