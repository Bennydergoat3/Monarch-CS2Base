#include "overlay/window.h"
#include "core/config.h"
#include "menu/menu.h"
#include "menu/preview.h"
#include "menu/fonts.hpp"
#include "overlay/device.h"

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

#include <d3d11.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <windows.h>
#include <wincodec.h>

#include "features/visuals/visuals.h"
#include "features/combat/combat.h"
#include "features/hud/hud.h"
#include "features/misc/sounds.h"
#include "features/misc/viewmodel.h"
#include "features/skins/skins.h"
#include "features/visuals/grenades.h"
#include "features/misc/movement.h"

#include <cstdio>
#include <string>
#include <vector>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hwnd, UINT msg, WPARAM wp,
                                                            LPARAM lp);

namespace vsp::win {

namespace {

ID3D11Device* g_device = nullptr;
ID3D11DeviceContext* g_context = nullptr;
IDXGISwapChain* g_swap = nullptr;
ID3D11RenderTargetView* g_target = nullptr;
bool g_running = true;

void make_target() {
    ID3D11Texture2D* back = nullptr;
    if (SUCCEEDED(g_swap->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&back))) &&
        back) {
        g_device->CreateRenderTargetView(back, nullptr, &g_target);
        back->Release();
    }
}

LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp)) return 1;
    switch (msg) {
    case WM_SIZE:
        if (g_device && wp != SIZE_MINIMIZED) {
            if (g_target) {
                g_target->Release();
                g_target = nullptr;
            }
            g_swap->ResizeBuffers(0, (UINT)LOWORD(lp), (UINT)HIWORD(lp), DXGI_FORMAT_UNKNOWN, 0);
            make_target();
        }
        return 0;
    case WM_DESTROY:
        g_running = false;
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

std::vector<ImVec2> g_clicks;

std::vector<ImVec2> g_drag_from;
std::vector<ImVec2> g_drag_to;

std::vector<ImVec2> g_rclicks;
int g_click_tab = -1;
int g_click_sub = 0;
std::vector<std::string> g_click_text;
std::string g_pending_text;
std::string g_click_log;
std::string g_cfg_save;
std::string g_cfg_load;
std::string g_cfg_test;
bool g_shot_outline = false;
std::wstring shot_dir();

void click_args() {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return;
    for (int i = 1; i < argc; ++i) {
        const std::wstring arg = argv[i];
        if (arg == L"--type" && i + 3 < argc) {
            const double x = _wtof(argv[++i]);
            const double y = _wtof(argv[++i]);
            const std::wstring text = argv[++i];
            g_clicks.push_back(ImVec2((float)x, (float)y));
            g_click_text.emplace_back(text.begin(), text.end());
        } else if (arg == L"--click" && i + 2 < argc) {
            const double x = _wtof(argv[++i]);
            const double y = _wtof(argv[++i]);
            g_clicks.push_back(ImVec2((float)x, (float)y));
            g_click_text.emplace_back();
        } else if (arg == L"--rclick" && i + 2 < argc) {
            const double x = _wtof(argv[++i]);
            const double y = _wtof(argv[++i]);
            g_rclicks.push_back(ImVec2((float)x, (float)y));
        } else if (arg == L"--drag" && i + 4 < argc) {
            const double x1 = _wtof(argv[++i]);
            const double y1 = _wtof(argv[++i]);
            const double x2 = _wtof(argv[++i]);
            const double y2 = _wtof(argv[++i]);
            g_drag_from.push_back(ImVec2((float)x1, (float)y1));
            g_drag_to.push_back(ImVec2((float)x2, (float)y2));
        } else if (arg == L"--page" && i + 2 < argc) {
            g_click_tab = _wtoi(argv[++i]);
            g_click_sub = _wtoi(argv[++i]);
        } else if (arg == L"--cfgsave" && i + 1 < argc) {
            const std::wstring name = argv[++i];
            g_cfg_save.assign(name.begin(), name.end());
        } else if (arg == L"--cfgload" && i + 1 < argc) {
            const std::wstring name = argv[++i];
            g_cfg_load.assign(name.begin(), name.end());
        } else if (arg == L"--cfgtest" && i + 1 < argc) {
            const std::wstring name = argv[++i];
            g_cfg_test.assign(name.begin(), name.end());
        } else if (arg == L"--outline") {
            g_shot_outline = true;
        }
    }
    LocalFree(argv);

    if (g_shot_outline && !shot_dir().empty()) {
        vsp::visuals::cfg().text_outline = true;
        vsp::visuals::cfg().text_size = 18.0f;
    }
}

std::wstring shot_dir() {
    std::wstring out;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return out;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::wstring(argv[i]) == L"--shot") out = argv[i + 1];
    }
    LocalFree(argv);
    return out;
}

bool save_png(const wchar_t* path, ID3D11Texture2D* texture, UINT width, UINT height) {
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;

    ID3D11Texture2D* staging = nullptr;
    if (FAILED(g_device->CreateTexture2D(&desc, nullptr, &staging))) return false;
    g_context->CopyResource(staging, texture);

    D3D11_MAPPED_SUBRESOURCE map{};
    if (FAILED(g_context->Map(staging, 0, D3D11_MAP_READ, 0, &map))) {
        staging->Release();
        return false;
    }

    bool ok = false;
    IWICImagingFactory* factory = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(&factory)))) {
        IWICStream* stream = nullptr;
        if (SUCCEEDED(factory->CreateStream(&stream)) &&
            SUCCEEDED(stream->InitializeFromFilename(path, GENERIC_WRITE))) {
            IWICBitmapEncoder* encoder = nullptr;
            if (SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
                SUCCEEDED(encoder->Initialize(stream, WICBitmapEncoderNoCache))) {
                IWICBitmapFrameEncode* frame = nullptr;
                IPropertyBag2* props = nullptr;
                if (SUCCEEDED(encoder->CreateNewFrame(&frame, &props)) && frame) {
                    frame->Initialize(props);
                    frame->SetSize(width, height);
                    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
                    frame->SetPixelFormat(&format);
                    if (IsEqualGUID(format, GUID_WICPixelFormat32bppBGRA)) {

                        const UINT stride = width * 4u;
                        std::vector<BYTE> pixels(static_cast<std::size_t>(stride) * height);
                        for (UINT row = 0; row < height; ++row) {
                            const BYTE* src = static_cast<const BYTE*>(map.pData) + map.RowPitch * row;
                            BYTE* dst = pixels.data() + static_cast<std::size_t>(stride) * row;
                            for (UINT x = 0; x < width; ++x) {
                                dst[4 * x + 0] = src[4 * x + 2];
                                dst[4 * x + 1] = src[4 * x + 1];
                                dst[4 * x + 2] = src[4 * x + 0];
                                dst[4 * x + 3] = src[4 * x + 3];
                            }
                        }
                        ok = SUCCEEDED(frame->WritePixels(height, stride, stride * height,
                                                          pixels.data()));
                    }
                    frame->Commit();
                    frame->Release();
                }
                if (props) props->Release();
                encoder->Commit();
                encoder->Release();
            }
            stream->Release();
        }
        factory->Release();
    }

    g_context->Unmap(staging, 0);
    staging->Release();
    return ok;
}

void render_shots(const std::wstring& dir) {
    ImVec2 frame = ui::menu::size( );

    frame.x += ui::preview::panel_width( );
    const UINT width = static_cast< UINT >( frame.x );
    const UINT height = static_cast< UINT >( frame.y );

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;

    ID3D11Texture2D* target = nullptr;
    if (FAILED(g_device->CreateTexture2D(&desc, nullptr, &target))) return;

    ID3D11RenderTargetView* view = nullptr;
    if (FAILED(g_device->CreateRenderTargetView(target, nullptr, &view))) {
        target->Release();
        return;
    }

    const float clear[4] = { 12.0f / 255.0f, 12.0f / 255.0f, 12.0f / 255.0f, 1.0f };

    for (int tab = 0; tab < ui::menu::tab_count(); ++tab) {
        const int subs = ui::menu::subtab_count(tab);
        for (int sub = 0; sub < subs; ++sub) {
            ui::menu::set_preview(tab, sub);

            ImGui_ImplDX11_NewFrame();
            ImGui_ImplWin32_NewFrame();
            ImGuiIO& io = ImGui::GetIO();
            io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
            io.DeltaTime = 1.0f / 60.0f;
            ImGui::NewFrame();
            ui::menu::draw(ImVec2(0.0f, 0.0f),
                           ImVec2(static_cast<float>(width), static_cast<float>(height)));
            ImGui::Render();

            g_context->OMSetRenderTargets(1, &view, nullptr);
            g_context->ClearRenderTargetView(view, clear);
            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

            wchar_t path[512];
            swprintf_s(path, L"%s\\tab%d_sub%d.png", dir.c_str(), tab, sub);
            if (!save_png(path, target, width, height)) {
                OutputDebugStringW(L"monarch: shot save failed\n");
            }
        }
    }

    const auto write_probe = [&]() {
        const auto& v = vsp::visuals::cfg();
        const std::wstring out = dir + L"\\probe.txt";
        FILE* file = nullptr;
        if (_wfopen_s(&file, out.c_str(), L"w") == 0 && file) {
            fprintf(file,
                    "c4=%d weapon_drop=%d grenade=%d c4_mat=%d c4_color=%08X skybox=%d worldcolor=%d "
                    "props=%d recoil=%d hm=%d hmcol=%08X\n",
                    (int)v.cham_c4.enabled, (int)v.cham_weapon_drop.enabled, (int)v.cham_grenade.enabled,
                    v.cham_c4.material, (unsigned)v.cham_c4.color, (int)v.world.skybox,
                    (int)v.world.world_color, (int)v.world.world_props, (int)v.camera.remove_recoil,
                    (int)v.effects.hitmarker, (unsigned)v.effects.hitmarker_color);
            fprintf(file, "%s", g_click_log.c_str());
            fclose(file);
        }
    };

    if (!g_clicks.empty() || !g_drag_from.empty() || !g_rclicks.empty()) {
        if (g_click_tab >= 0) ui::menu::set_preview(g_click_tab, g_click_sub);

        const auto frame = [&](float mx, float my, bool down, const wchar_t* name, bool right = false) {
            ImGui_ImplDX11_NewFrame();
            ImGui_ImplWin32_NewFrame();
            ImGuiIO& io = ImGui::GetIO();
            io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
            io.DeltaTime = 1.0f / 60.0f;
            io.AddFocusEvent(true);
            io.AddMousePosEvent(mx, my);
            io.AddMouseButtonEvent(right ? 1 : 0, down);
            if (!g_pending_text.empty()) io.AddInputCharactersUTF8(g_pending_text.c_str());
            ImGui::NewFrame();
            ui::menu::draw(ImVec2(0.0f, 0.0f), ImVec2(static_cast<float>(width), static_cast<float>(height)));
            ImGui::Render();
            g_context->OMSetRenderTargets(1, &view, nullptr);
            g_context->ClearRenderTargetView(view, clear);
            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

            char line[160];
            std::snprintf(line, sizeof(line), "%d,%d down=%d hovered=%d active=%d\n", (int)mx, (int)my,
                          down ? 1 : 0, (int)ImGui::IsAnyItemHovered(), (int)ImGui::IsAnyItemActive());
            g_click_log += line;

            if (name) {
                wchar_t path[512];
                swprintf_s(path, L"%s\\%s", dir.c_str(), name);
                save_png(path, target, width, height);
            }
        };

        frame(0.0f, 0.0f, false, nullptr);
        for (std::size_t i = 0; i < g_rclicks.size(); ++i) {
            const ImVec2 point = g_rclicks[i];
            frame(point.x, point.y, false, nullptr);
            frame(point.x, point.y, false, nullptr);
            frame(point.x, point.y, true, nullptr, true);
            frame(point.x, point.y, false, nullptr);
            frame(point.x, point.y, false, L"rclick.png");
        }

        for (std::size_t i = 0; i < g_clicks.size(); ++i) {
            const ImVec2 point = g_clicks[i];
            frame(point.x, point.y, false, nullptr);
            frame(point.x, point.y, false, nullptr);
            frame(point.x, point.y, true, nullptr);
            frame(point.x, point.y, false, nullptr);
            if (!g_click_text[i].empty()) {
                g_pending_text = g_click_text[i];
                frame(point.x, point.y, false, nullptr);
                g_pending_text.clear();
            }
            frame(point.x, point.y, false, L"probe.png");
        }

        for (std::size_t i = 0; i < g_drag_from.size(); ++i) {
            const ImVec2 from = g_drag_from[i];
            const ImVec2 to = g_drag_to[i];
            frame(from.x, from.y, false, nullptr);
            frame(from.x, from.y, false, nullptr);
            frame(from.x, from.y, true, nullptr);
            for (int step = 1; step <= 10; ++step) {
                const float f = (float)step / 10.f;

                frame(from.x + (to.x - from.x) * f, from.y + (to.y - from.y) * f, true,
                      step == 5 ? L"dragmid.png" : nullptr);
            }
            frame(to.x, to.y, false, nullptr);
            frame(to.x, to.y, false, L"drag.png");

            const auto& v = vsp::visuals::cfg();
            char line[200];
            std::snprintf(line, sizeof(line),
                          "drag %d->%d flags=%d,%d,%d,%d,%d,%d,%d,%d name=%d/%d health=%d armor=%d\n",
                          (int)from.x, (int)to.x, v.flag_side[0], v.flag_side[1], v.flag_side[2],
                          v.flag_side[3], v.flag_side[4], v.flag_side[5], v.flag_side[6],
                          v.flag_side[7], v.name_side, v.name_lane, v.health_side, v.armor_side);
            g_click_log += line;
        }

        write_probe();
    }

    if (!g_cfg_save.empty() || !g_cfg_load.empty()) {
        if (!g_cfg_save.empty()) vsp::config::save(g_cfg_save);
        if (!g_cfg_load.empty()) vsp::config::load(g_cfg_load);
        write_probe();
    }

    if (!g_cfg_test.empty()) {
        vsp::visuals::cfg().effects.hitmarker = true;
        vsp::visuals::cfg().effects.hitmarker_color = 0xAA112233u;
        vsp::visuals::cfg().world.skybox = true;
        vsp::visuals::cfg().cham_c4.material = 2;
        vsp::visuals::cfg().box_c4.enabled = true;
        vsp::visuals::cfg().item_names = true;
        vsp::visuals::cfg().box_weapon.color = 0xAA445566u;
        vsp::visuals::cfg().cham_enemy.glow = false;
        vsp::visuals::cfg().camera.key = 0x46;
        vsp::visuals::cfg().camera.mode = 1;
        vsp::skins::cfg().side = 1;
        vsp::skins::cfg().sides[ 1 ].weapon_kits[ 7 ] = 424242;
        vsp::skins::cfg().sides[ 1 ].weapon = 7;
        vsp::viewmodel::cfg().fov = 71.5f;
        vsp::viewmodel::cfg().knife_other_hand = true;
        vsp::viewmodel::cfg().knife_hand = 1;
        vsp::viewmodel::cfg().static_hands = true;
        vsp::combat::cfg().aim.fov = 9;
        vsp::hud::cfg().scale = 1.37f;
        vsp::sounds::cfg().hit_choice = 2;
        vsp::grenades::cfg().linger = 1.25f;
        vsp::grenades::cfg().predict = true;
        vsp::grenades::cfg().predict_thickness = 3.5f;
        vsp::movement::cfg().bhop = true;
        vsp::movement::cfg().key = 0x20;
        vsp::visuals::cfg().effects.tracers = true;
        vsp::visuals::cfg().effects.tracer_thickness = 2.5f;
        vsp::visuals::cfg().effects.tracer_max = 17;
        vsp::visuals::cfg().effects.tracer_cubes = false;
        vsp::visuals::cfg().avatar = true;
        vsp::visuals::cfg().head_circle = true;
        vsp::visuals::cfg().world.nightmode = true;

        const bool saved = vsp::config::save(g_cfg_test);
        const std::size_t files_before = vsp::config::list().size();

        vsp::visuals::cfg() = {};
        vsp::skins::cfg() = {};
        vsp::viewmodel::cfg() = {};
        vsp::combat::cfg() = {};
        vsp::hud::cfg() = {};
        vsp::sounds::cfg() = {};
        vsp::grenades::cfg() = {};
        vsp::movement::cfg() = {};

        const bool loaded = vsp::config::load(g_cfg_test);
        const bool visuals_ok = vsp::visuals::cfg().effects.hitmarker &&
                                vsp::visuals::cfg().effects.hitmarker_color == 0xAA112233u &&
                                vsp::visuals::cfg().world.skybox &&
                                vsp::visuals::cfg().cham_c4.material == 2 &&
                                vsp::visuals::cfg().box_c4.enabled &&
                                vsp::visuals::cfg().item_names &&
                                vsp::visuals::cfg().box_weapon.color == 0xAA445566u &&
                                !vsp::visuals::cfg().cham_enemy.glow &&
                                vsp::visuals::cfg().camera.key == 0x46 &&
                                vsp::visuals::cfg().camera.mode == 1;
        const bool rest_ok = vsp::skins::cfg().side == 1 &&
                             vsp::skins::cfg().sides[ 1 ].weapon_kits[ 7 ] == 424242 &&
                             vsp::skins::cfg().sides[ 1 ].weapon == 7 &&
                             vsp::skins::cfg().sides[ 0 ].weapon_kits[ 7 ] == 0 &&
                             vsp::viewmodel::cfg().fov == 71.5f &&
                             vsp::viewmodel::cfg().knife_other_hand &&
                             vsp::viewmodel::cfg().knife_hand == 1 &&
                             vsp::viewmodel::cfg().static_hands &&
                             vsp::combat::cfg().aim.fov == 9 &&
                             vsp::hud::cfg().scale == 1.37f &&
                             vsp::sounds::cfg().hit_choice == 2 &&
                             vsp::grenades::cfg().linger == 1.25f &&
                             vsp::grenades::cfg().predict &&
                             vsp::grenades::cfg().predict_thickness == 3.5f &&
                             vsp::movement::cfg().bhop &&
                             vsp::movement::cfg().key == 0x20 &&
                             vsp::visuals::cfg().effects.tracers &&
                             vsp::visuals::cfg().effects.tracer_thickness == 2.5f &&
                             vsp::visuals::cfg().effects.tracer_max == 17 &&
                             !vsp::visuals::cfg().effects.tracer_cubes &&
                             vsp::visuals::cfg().avatar &&
                             vsp::visuals::cfg().head_circle &&
                             vsp::visuals::cfg().world.nightmode;

        const std::string renamed_to = g_cfg_test + "_b";
        const bool renamed = vsp::config::rename(g_cfg_test, renamed_to);
        const bool autoload_ok =
            vsp::config::set_autoload(renamed_to) && vsp::config::autoload() == renamed_to;
        const bool erased = vsp::config::erase(renamed_to) && vsp::config::autoload().empty();

        char report[512];
        std::snprintf(report, sizeof(report),
                      "cfgtest files=%zu saved=%d loaded=%d visuals=%d rest=%d renamed=%d autoload=%d erased=%d\n",
                      files_before, (int)saved, (int)loaded, (int)visuals_ok, (int)rest_ok, (int)renamed,
                      (int)autoload_ok, (int)erased);

        const std::wstring out = dir + L"\\cfgt.txt";
        FILE* file = nullptr;
        if (_wfopen_s(&file, out.c_str(), L"w") == 0 && file) {
            fprintf(file, "%s", report);
            fclose(file);
        }
    }

    view->Release();
    target->Release();
}

}

int run() {
    WNDCLASSEXW wc{ sizeof(wc) };
    wc.style = CS_CLASSDC;
    wc.lpfnWndProc = proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.hbrBackground = CreateSolidBrush(RGB(12, 12, 12));
    wc.lpszClassName = L"monarchui";
    RegisterClassExW(&wc);

    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;

    const ImVec2 ui_size = ui::menu::size();
    const float margin = 8.f;
    RECT rect{ 0, 0, static_cast<LONG>(ui_size.x + ui::preview::panel_width() + margin * 2.f),
                       static_cast<LONG>(ui_size.y + margin * 2.f) };
    AdjustWindowRect(&rect, style, FALSE);
    const int win_w = rect.right - rect.left;
    const int win_h = rect.bottom - rect.top;

    MONITORINFO monitor{ sizeof(monitor) };
    GetMonitorInfoW(MonitorFromWindow(nullptr, MONITOR_DEFAULTTOPRIMARY), &monitor);
    const int win_x = monitor.rcWork.left + (monitor.rcWork.right - monitor.rcWork.left - win_w) / 2;
    const int win_y = monitor.rcWork.top + (monitor.rcWork.bottom - monitor.rcWork.top - win_h) / 2;

    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"monarch ui preview", style, win_x, win_y,
                                win_w, win_h, nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd) return 1;

    const BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));

    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    if (FAILED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
                                             D3D11_SDK_VERSION, &sd, &g_swap, &g_device, nullptr,
                                             &g_context)))
        return 2;
    make_target();

    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    ImGui::StyleColorsDark();

    render::g_d3d.device = g_device;
    render::g_d3d.swap = g_swap;
    render::g_d3d.window = hwnd;
    ::ui::load_fonts();
    ui::menu::load_fonts();

    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_device, g_context);

    click_args();

    if (!g_cfg_load.empty()) vsp::config::load(g_cfg_load);
    const std::wstring shots = shot_dir();
    if (!shots.empty()) {
        render_shots(shots);
        g_running = false;
    }

    if (shots.empty()) ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    while (g_running) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) g_running = false;
        }
        if (!g_running) break;

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        ui::menu::draw(ImVec2(margin, margin), ImGui::GetIO().DisplaySize);
        ImGui::Render();

        const float clear[4] = { 12.0f / 255.0f, 12.0f / 255.0f, 12.0f / 255.0f, 1.0f };
        g_context->OMSetRenderTargets(1, &g_target, nullptr);
        g_context->ClearRenderTargetView(g_target, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_swap->Present(1, 0);
    }

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    if (g_target) g_target->Release();
    if (g_swap) g_swap->Release();
    if (g_context) g_context->Release();
    if (g_device) g_device->Release();
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return 0;
}

}
