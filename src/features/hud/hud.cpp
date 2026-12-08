#include "features/hud/hud.h"

#include "core/addresses.h"
#include "core/log.h"
#include "core/pattern.h"
#include "features/misc/tracer.h"
#include "features/visuals/visuals.h"
#include "sdk/offsets.h"
#include "menu/fonts.hpp"

#include "overlay/device.h"

#include "imgui.h"

#include <d3d11.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <vector>

namespace vsp::hud {

namespace {

const ImU32 k_text = IM_COL32(238, 239, 244, 255);
const ImU32 k_muted = IM_COL32(148, 150, 162, 255);
const ImU32 k_faint = IM_COL32(148, 150, 162, 150);
const ImU32 k_red = IM_COL32(255, 112, 112, 255);
const ImU32 k_warm = IM_COL32(255, 176, 128, 255);
const ImU32 k_green = IM_COL32(150, 216, 162, 255);

ImU32 fade(ImU32 colour, float amount) {
    if (amount < 0.f) amount = 0.f;
    if (amount > 1.f) amount = 1.f;
    const int alpha = static_cast<int>(static_cast<float>((colour >> 24) & 0xFF) * amount);
    return (colour & 0x00FFFFFFu) | (static_cast<ImU32>(alpha) << 24);
}

ImU32 mix(ImU32 a, ImU32 b, float t) {
    if (t < 0.f) t = 0.f;
    if (t > 1.f) t = 1.f;
    const auto part = [&](int shift) {
        const float av = static_cast<float>((a >> shift) & 0xFF);
        const float bv = static_cast<float>((b >> shift) & 0xFF);
        return static_cast<int>(av + (bv - av) * t);
    };
    return IM_COL32(part(0), part(8), part(16), part(24));
}

float clock_seconds() {
    static const auto start = std::chrono::steady_clock::now();
    return std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
}

void format(char* buffer, std::size_t size, const char* text, ...) {
    va_list args;
    va_start(args, text);
    vsnprintf(buffer, size, text, args);
    va_end(args);
}

float text_width(int slot, const char* text) {
    ImFont* font = ::ui::slot_font(slot);
    const float size = ::ui::slot_font_size(slot);
    if (!font || !text) return 0.f;
    return font->CalcTextSizeA(size, FLT_MAX, 0.f, text).x;
}

void text(ImDrawList* draw, int slot, float x, float y, ImU32 colour, const char* str) {
    if (!str || !*str || (colour & IM_COL32_A_MASK) == 0) return;
    ::ui::draw_text_line(draw, slot, ImVec2{ x, y + ::ui::slot_font_ascent(slot) }, 0,
                              colour, str);
}

void text_right(ImDrawList* draw, int slot, float x, float y, ImU32 colour, const char* str) {
    text(draw, slot, x - text_width(slot, str), y, colour, str);
}

void text_center(ImDrawList* draw, int slot, float center_x, float y, ImU32 colour,
                 const char* str) {
    text(draw, slot, center_x - text_width(slot, str) * 0.5f, y, colour, str);
}

void clip_text(char* out, std::size_t size, const char* in, float max_width) {
    snprintf(out, size, "%s", in && *in ? in : "?");
    const int slot = ::ui::text_fonts::inter_500_10;
    if (text_width(slot, out) <= max_width) return;

    char cut[64];
    std::size_t length = std::strlen(out);
    while (length > 1) {
        --length;
        snprintf(cut, sizeof(cut), "%.*s..", static_cast<int>(length), out);
        if (text_width(slot, cut) <= max_width) {
            snprintf(out, size, "%s", cut);
            return;
        }
    }
}

ID3D11Texture2D* g_blur_texture = nullptr;
ID3D11ShaderResourceView* g_blur_view = nullptr;
ID3D11Texture2D* g_staging = nullptr;
int g_blur_w = 0;
int g_blur_h = 0;

void box_blur(std::uint32_t* pixels, int width, int height, int radius) {
    if (radius < 1) return;
    std::vector<std::uint32_t> copy(pixels, pixels + static_cast<std::size_t>(width) * height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            int r = 0, g = 0, b = 0, count = 0;
            for (int oy = -radius; oy <= radius; ++oy) {
                for (int ox = -radius; ox <= radius; ++ox) {
                    const int sx = std::clamp(x + ox, 0, width - 1);
                    const int sy = std::clamp(y + oy, 0, height - 1);
                    const std::uint32_t value = copy[static_cast<std::size_t>(sy) * width + sx];
                    b += value & 0xff;
                    g += (value >> 8) & 0xff;
                    r += (value >> 16) & 0xff;
                    ++count;
                }
            }
            pixels[static_cast<std::size_t>(y) * width + x] =
                0xff000000u | ((b / count) << 16) | ((g / count) << 8) | (r / count);
        }
    }
}

void release_blur() {
    if (g_blur_view) g_blur_view->Release();
    if (g_blur_texture) g_blur_texture->Release();
    if (g_staging) g_staging->Release();
    g_blur_view = nullptr;
    g_blur_texture = nullptr;
    g_staging = nullptr;
    g_blur_w = g_blur_h = 0;
}

void capture_backdrop(ID3D11Device* device, IDXGISwapChain* swap, const ImVec2& display) {
    if (!device || !swap) return;

    ID3D11Texture2D* back = nullptr;
    if (FAILED(swap->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&back))) ||
        !back)
        return;

    D3D11_TEXTURE2D_DESC source{};
    back->GetDesc(&source);

    constexpr int downscale = 10;
    const int out_w = std::max(1, static_cast<int>(source.Width) / downscale);
    const int out_h = std::max(1, static_cast<int>(source.Height) / downscale);

    if (!g_staging || g_blur_w != out_w || g_blur_h != out_h) {
        release_blur();
        g_blur_w = out_w;
        g_blur_h = out_h;

        D3D11_TEXTURE2D_DESC target{};
        target.Width = static_cast<UINT>(out_w);
        target.Height = static_cast<UINT>(out_h);
        target.MipLevels = 1;
        target.ArraySize = 1;
        target.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        target.SampleDesc.Count = 1;
        target.Usage = D3D11_USAGE_DEFAULT;
        target.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        device->CreateTexture2D(&target, nullptr, &g_blur_texture);

        D3D11_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = target.Format;
        view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        view.Texture2D.MipLevels = 1;
        device->CreateShaderResourceView(g_blur_texture, &view, &g_blur_view);

        D3D11_TEXTURE2D_DESC staging = source;
        staging.Usage = D3D11_USAGE_STAGING;
        staging.BindFlags = 0;
        staging.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        staging.MiscFlags = 0;
        device->CreateTexture2D(&staging, nullptr, &g_staging);
    }

    if (!g_staging || !g_blur_texture || !g_blur_view) {
        back->Release();
        return;
    }

    ID3D11DeviceContext* context = nullptr;
    device->GetImmediateContext(&context);
    if (!context) {
        back->Release();
        return;
    }

    context->CopyResource(g_staging, back);
    back->Release();

    D3D11_MAPPED_SUBRESOURCE map{};
    if (SUCCEEDED(context->Map(g_staging, 0, D3D11_MAP_READ, 0, &map))) {
        std::vector<std::uint32_t> pixels(static_cast<std::size_t>(out_w) * out_h);
        const auto* base = static_cast<const unsigned char*>(map.pData);
        const float scale_x =
            display.x > 0.f ? static_cast<float>(source.Width) / display.x : 1.f;
        const float scale_y =
            display.y > 0.f ? static_cast<float>(source.Height) / display.y : 1.f;

        for (int y = 0; y < out_h; ++y) {
            const int sy = std::clamp(static_cast<int>((y * downscale + downscale / 2) * scale_y), 0,
                                      static_cast<int>(source.Height) - 1);
            const auto* row =
                reinterpret_cast<const std::uint32_t*>(base + static_cast<std::size_t>(sy) *
                                                                 map.RowPitch);
            for (int x = 0; x < out_w; ++x) {
                const int sx = std::clamp(static_cast<int>((x * downscale + downscale / 2) * scale_x),
                                          0, static_cast<int>(source.Width) - 1);
                const std::uint32_t value = row[sx];
                const int b = value & 0xff;
                const int g = (value >> 8) & 0xff;
                const int r = (value >> 16) & 0xff;
                pixels[static_cast<std::size_t>(y) * out_w + x] =
                    0xff000000u | (b << 16) | (g << 8) | r;
            }
        }

        context->Unmap(g_staging, 0);
        box_blur(pixels.data(), out_w, out_h, 1);
        context->UpdateSubresource(g_blur_texture, 0, nullptr, pixels.data(),
                                   static_cast<UINT>(out_w) * 4u, 0);
    }

    context->Release();
}

bool g_captured = false;
ImTextureID g_blur_id = 0;

void prepare_blur(const ImVec2& display) {
    g_captured = false;
    g_blur_id = 0;
    if (!g_blur_view) return;
    g_captured = true;
    g_blur_id = static_cast<ImTextureID>(reinterpret_cast<intptr_t>(g_blur_view));
}

void panel(ImDrawList* draw, ImVec2 min, ImVec2 max, float radius, float alpha,
           const ImVec2& display, bool shadow = true) {
    if (shadow) {
        draw->AddRectFilled(ImVec2{ min.x, min.y + 4.f }, ImVec2{ max.x, max.y + 6.f },
                            fade(IM_COL32(0, 0, 0, 255), 0.22f * alpha), radius);
    }
    if (g_captured && display.x > 0.f && display.y > 0.f) {
        const ImVec2 uv0{ min.x / display.x, min.y / display.y };
        const ImVec2 uv1{ max.x / display.x, max.y / display.y };
        draw->AddImageRounded(g_blur_id, min, max, uv0, uv1,
                              fade(IM_COL32(255, 255, 255, 255), 0.85f * alpha), radius);
    }
    draw->AddRectFilled(min, max, fade(IM_COL32(15, 16, 19, 255), 0.50f * alpha), radius);
    draw->AddRectFilled(min, ImVec2{ max.x, min.y + 1.f },
                        fade(IM_COL32(255, 255, 255, 255), 0.06f * alpha), radius);
    draw->AddRect(min, max, fade(IM_COL32(255, 255, 255, 255), 0.08f * alpha), radius, 0, 1.f);
}

constexpr int k_max_hits = 6;
constexpr int k_hit_name = 32;

struct hit_entry {
    char name[k_hit_name] = {};
    int damage = 0;
    int health = 0;
    int hitgroup = 0;
    float time = 0.f;
    float y = 0.f;
    float vy = 0.f;
    float alpha = 0.f;
};

hit_entry g_hits[k_max_hits]{};
int g_hit_count = 0;

const char* hitgroup_name(int group) {
    switch (group) {
    case 1: return "head";
    case 2: return "chest";
    case 3: return "stomach";
    case 4: return "left arm";
    case 5: return "right arm";
    case 6: return "left leg";
    case 7: return "right leg";
    default: return "body";
    }
}

void spring_step(float& value, float& velocity, float target, float dt, float stiffness,
                 float damping) {
    const float force = (target - value) * stiffness - velocity * damping;
    velocity += force * dt;
    value += velocity * dt;
}

std::uintptr_t local_controller() {
    const std::uintptr_t base = pattern::module_base("client.dll");
    return base ? visuals::rd<std::uintptr_t>(base + off::client::playercontroller) : 0;
}

bool is_local_controller(std::uintptr_t candidate) {
    if (!candidate) return false;
    const std::uintptr_t direct = local_controller();
    if (direct && direct == candidate) return true;

    const visuals::scene_state& scene = visuals::state();
    for (int i = 0; i < scene.count; ++i) {
        const visuals::player& entry = scene.players[i];
        if (entry.controller == candidate && entry.pawn && entry.pawn == scene.local) return true;
    }
    return false;
}

void push_hit(const char* name, int damage, int health, int hitgroup) {
    for (int i = k_max_hits - 1; i > 0; --i) g_hits[i] = g_hits[i - 1];
    hit_entry& entry = g_hits[0];
    snprintf(entry.name, sizeof(entry.name), "%s", name && *name ? name : "?");
    entry.damage = damage;
    entry.health = health;
    entry.hitgroup = hitgroup;
    entry.time = clock_seconds();
    entry.y = -1000.f;
    entry.vy = 0.f;
    entry.alpha = 0.f;
    g_hit_count = std::min(g_hit_count + 1, k_max_hits);
}

void draw_hitlogs(ImDrawList* draw, const ImVec2& display, float scale) {
    if (!g_hit_count) return;

    const float now = clock_seconds();
    const float life = std::clamp(cfg().hitlog_duration, 1.f, 10.f);
    const float dt = std::clamp(ImGui::GetIO().DeltaTime, 1.f / 240.f, 1.f / 30.f);
    const float row_h = 24.f * scale;
    const float width = 208.f * scale;
    const float gap = 5.f * scale;
    const float x = display.x - 18.f * scale - width;

    float cursor = display.y * 0.40f;

    for (int i = 0; i < g_hit_count; ++i) {
        hit_entry& entry = g_hits[i];
        const float age = now - entry.time;
        if (age < 0.f || age > life + 0.6f) continue;

        const bool expired = age > life - 0.45f;
        if (entry.y <= -999.f) entry.y = cursor - row_h * 0.8f;

        spring_step(entry.y, entry.vy, cursor, dt, 240.f, 25.f);
        const float target_alpha = expired ? 0.f : 1.f;
        entry.alpha += (target_alpha - entry.alpha) * std::min(1.f, dt * (expired ? 8.f : 16.f));
        if (entry.alpha < 0.005f) continue;

        const float alpha = entry.alpha;
        const ImVec2 min{ x + (1.f - alpha) * 9.f * scale, entry.y };
        const ImVec2 max{ min.x + width, min.y + row_h };

        const bool kill = entry.health <= 0;
        const bool head = entry.hitgroup == 1;

        panel(draw, min, max, 8.f * scale, alpha, display, false);

        const ImU32 accent = kill ? k_red : (head ? k_warm : k_text);
        draw->AddRectFilled(ImVec2{ min.x + 9.f * scale, min.y + 7.f * scale },
                            ImVec2{ min.x + 11.f * scale, min.y + row_h - 7.f * scale },
                            fade(accent, 0.85f * alpha), 1.f * scale);

        char damage[24];
        format(damage, sizeof(damage), "-%d", entry.damage);

        const float damage_w = text_width(::ui::text_fonts::inter_500_10, damage);
        const float tag_w = text_width(::ui::text_fonts::inter_500_10, hitgroup_name(entry.hitgroup));

        char name[k_hit_name];
        const float room = width - 32.f * scale - damage_w - tag_w - 20.f * scale;
        clip_text(name, sizeof(name), entry.name, room);

        const float line_y = min.y + (row_h - 12.f * scale) * 0.5f;
        text(draw, ::ui::text_fonts::inter_500_10, min.x + 18.f * scale, line_y,
             fade(k_text, alpha), name);

        const float tag_x =
            min.x + 18.f * scale + text_width(::ui::text_fonts::inter_500_10, name) + 7.f * scale;
        if (tag_x + tag_w < min.x + width - damage_w - 12.f * scale) {
            text(draw, ::ui::text_fonts::inter_500_10, tag_x, line_y,
                 fade(k_muted, 0.85f * alpha), hitgroup_name(entry.hitgroup));
        }

        text_right(draw, ::ui::text_fonts::inter_500_10, min.x + width - 11.f * scale, line_y,
                   fade(accent, alpha), damage);

        cursor += (row_h + gap) * alpha;
    }
}

constexpr int k_samples = 96;
float g_samples[k_samples]{};
int g_sample_count = 0;
int g_sample_head = 0;

std::uintptr_t local_pawn() {
    const std::uintptr_t base = pattern::module_base("client.dll");
    return base ? visuals::rd<std::uintptr_t>(base + off::client::playerpawn) : 0;
}

bool pawn_origin(std::uintptr_t pawn, visuals::vec3& out) {
    if (!pawn) return false;
    const std::uintptr_t scene = visuals::rd<std::uintptr_t>(pawn + off::entity::gamescenenode);
    if (!scene) return false;
    out = visuals::rd<visuals::vec3>(scene + off::scene::origin);
    return out.x == out.x && std::abs(out.x) < 1.0e6f;
}

void sample_speed() {
    const std::uintptr_t pawn = local_pawn();
    if (!pawn || visuals::rd<int>(pawn + off::entity::health) <= 0) return;

    visuals::vec3 origin{};
    if (!pawn_origin(pawn, origin)) return;

    const std::uintptr_t base = pattern::module_base("client.dll");
    const std::uintptr_t globals = base ? visuals::rd<std::uintptr_t>(base + off::client::globalvars) : 0;
    if (!globals) return;
    const float game_time = visuals::rd<float>(globals + 0x30);

    static visuals::vec3 last_origin{};
    static float last_time = -1.f;
    static bool primed = false;

    if (!primed) {
        last_origin = origin;
        last_time = game_time;
        primed = true;
        return;
    }

    const float delta = game_time - last_time;
    if (delta <= 0.0001f || delta > 0.5f) {
        last_origin = origin;
        last_time = game_time;
        return;
    }

    const float dx = origin.x - last_origin.x;
    const float dy = origin.y - last_origin.y;
    const float speed = std::sqrt(dx * dx + dy * dy) / delta;
    last_origin = origin;
    last_time = game_time;

    if (speed > 4000.f) return;
    g_samples[g_sample_head] = speed;
    g_sample_head = (g_sample_head + 1) % k_samples;
    g_sample_count = std::min(g_sample_count + 1, k_samples);
}

void draw_velocity(ImDrawList* draw, const ImVec2& display, float scale) {
    const float width = 196.f * scale;
    const float height = 74.f * scale;
    const ImVec2 min{ 18.f * scale, display.y - 18.f * scale - height };
    const ImVec2 max{ min.x + width, min.y + height };

    panel(draw, min, max, 9.f * scale, 1.f, display);

    const float pad = 12.f * scale;
    const float current =
        g_sample_count ? g_samples[(g_sample_head + k_samples - 1) % k_samples] : 0.f;

    text(draw, ::ui::text_fonts::inter_500_10, min.x + pad, min.y + 10.f * scale, k_muted,
         "velocity");

    char value[16];
    format(value, sizeof(value), "%d", static_cast<int>(current + 0.5f));
    text_right(draw, ::ui::text_fonts::inter_500_22, max.x - pad, min.y + 7.f * scale,
               k_text, value);
    text_right(draw, ::ui::text_fonts::inter_500_10,
               max.x - pad - text_width(::ui::text_fonts::inter_500_22, value) - 4.f * scale,
               min.y + 15.f * scale, k_faint, "u/s");

    const ImVec2 plot_min{ min.x + pad, min.y + 30.f * scale };
    const ImVec2 plot_max{ max.x - pad, max.y - 11.f * scale };
    draw->AddRectFilled(plot_min, plot_max, fade(IM_COL32(255, 255, 255, 255), 0.035f),
                        4.f * scale);
    draw->AddLine(ImVec2{ plot_min.x, (plot_min.y + plot_max.y) * 0.5f },
                  ImVec2{ plot_max.x, (plot_min.y + plot_max.y) * 0.5f },
                  fade(IM_COL32(255, 255, 255, 255), 0.05f), 1.f);

    float peak = 0.f;
    for (int i = 0; i < g_sample_count; ++i) peak = std::max(peak, g_samples[i]);

    static float ceiling = 320.f;
    const float wanted = std::max(320.f, peak * 1.15f);
    ceiling += (wanted - ceiling) * std::min(1.f, ImGui::GetIO().DeltaTime * 3.f);

    if (g_sample_count > 1) {
        const float step = (plot_max.x - plot_min.x) / static_cast<float>(k_samples - 1);
        ImVec2 previous{};
        bool has_previous = false;

        for (int i = 0; i < g_sample_count; ++i) {
            const int index = (g_sample_head + k_samples - g_sample_count + i) % k_samples;
            const float speed = std::min(g_samples[index], ceiling);
            const float px = plot_min.x + static_cast<float>(i) * step;
            const float py =
                plot_max.y - (speed / ceiling) * (plot_max.y - plot_min.y - 2.f * scale) - 1.f * scale;
            const ImVec2 point{ px, py };

            if (has_previous) {
                draw->AddQuadFilled(ImVec2{ previous.x, previous.y }, point,
                                    ImVec2{ point.x, plot_max.y }, ImVec2{ previous.x, plot_max.y },
                                    fade(IM_COL32(238, 239, 244, 255), 0.10f));
                draw->AddLine(previous, point, fade(k_text, 0.80f), 1.4f * scale);
            }
            previous = point;
            has_previous = true;
        }

        if (has_previous) {
            draw->AddCircleFilled(previous, 4.f * scale, fade(k_text, 0.12f));
            draw->AddCircleFilled(previous, 2.f * scale, k_text);
        }
    }
}

namespace planted {
constexpr std::uintptr_t ticking = 0x1288;
constexpr std::uintptr_t site = 0x128C;
constexpr std::uintptr_t blow = 0x12B8;
constexpr std::uintptr_t exploded = 0x12BD;
constexpr std::uintptr_t length = 0x12C0;
constexpr std::uintptr_t defusing = 0x12C4;
constexpr std::uintptr_t defused = 0x12DC;
}

std::uintptr_t planted_slot() {
    static std::uintptr_t slot = 0;
    static float next_attempt = 0.f;

    const float now = clock_seconds();
    if (slot || now < next_attempt) return slot;
    next_attempt = now + 2.f;

    std::uintptr_t cursor = pattern::module_base("client.dll");
    for (int i = 0; i < 8; ++i) {
        const std::uintptr_t candidate = pattern::find_from(cursor, "client.dll", addr::plantedc4);
        if (!candidate) {
            static bool warned = false;
            if (!warned) {
                warned = true;
                log::write("hud: planted c4 signature not found, bomb overlay disabled");
            }
            break;
        }
        cursor = candidate + 1;

        const std::uintptr_t entity = visuals::rd<std::uintptr_t>(candidate);
        if (!entity || entity < 0x10000) continue;

        const int site = visuals::rd<int>(entity + planted::site);
        const float length = visuals::rd<float>(entity + planted::length);
        if (site < 0 || site > 3) continue;
        if (length < 0.f || length > 180.f) continue;

        slot = candidate;
        log::write("hud: planted c4 global at +0x%llx", static_cast<unsigned long long>(candidate -
                                                                                    pattern::module_base("client.dll")));
        break;
    }
    return slot;
}

int explosion_damage(float distance, int armor) {
    constexpr float base_damage = 650.f;
    constexpr float radius = 2275.f;
    const float sigma = radius / 3.f;
    float damage = base_damage * std::exp(-(distance * distance) / (2.f * sigma * sigma));
    if (armor > 0) {
        constexpr float armor_ratio = 0.5f;
        constexpr float armor_bonus = 0.5f;
        float absorbed = damage * armor_ratio;
        float cost = (damage - absorbed) * armor_bonus;
        if (cost > static_cast<float>(armor)) {
            cost = static_cast<float>(armor) * (1.f / armor_bonus);
            absorbed = damage - cost;
        }
        damage = absorbed;
    }
    return static_cast<int>(std::floor(std::max(0.f, damage)));
}

struct bomb_state {
    bool active = false;
    int site = 0;
    float remaining = 0.f;
    float length = 0.f;
    bool defusing = false;
    int damage = 0;
    bool lethal = false;
    bool wearing = false;
};

bomb_state read_bomb() {
    bomb_state state{};
    const std::uintptr_t slot = planted_slot();
    if (!slot) return state;

    const std::uintptr_t entity = visuals::rd<std::uintptr_t>(slot);
    if (!entity || entity < 0x10000) return state;
    if (visuals::rd<bool>(entity + planted::defused)) return state;
    if (!visuals::rd<bool>(entity + planted::ticking)) return state;

    const std::uintptr_t base = pattern::module_base("client.dll");
    const std::uintptr_t globals = visuals::rd<std::uintptr_t>(base + off::client::globalvars);
    if (!globals) return state;

    const float now = visuals::rd<float>(globals + 0x30);
    const float blow = visuals::rd<float>(entity + planted::blow);
    if (blow <= 0.f) return state;

    float remaining = blow - now;
    if (visuals::rd<bool>(entity + planted::exploded) || remaining < -1.5f) return state;
    if (remaining < 0.f) remaining = 0.f;

    state.active = true;
    state.site = std::clamp(visuals::rd<int>(entity + planted::site), 0, 3);
    state.remaining = remaining;
    state.length = std::max(1.f, visuals::rd<float>(entity + planted::length));
    state.defusing = visuals::rd<bool>(entity + planted::defusing);

    const std::uintptr_t pawn = local_pawn();
    if (!pawn) return state;
    const int health = visuals::rd<int>(pawn + off::entity::health);
    if (health <= 0) return state;

    visuals::vec3 pawn_position{};
    visuals::vec3 bomb_position{};
    if (!pawn_origin(pawn, pawn_position)) return state;

    const std::uintptr_t scene = visuals::rd<std::uintptr_t>(entity + off::entity::gamescenenode);
    if (!scene) return state;
    bomb_position = visuals::rd<visuals::vec3>(scene + off::scene::origin);

    const float dx = bomb_position.x - pawn_position.x;
    const float dy = bomb_position.y - pawn_position.y;
    const float dz = bomb_position.z - pawn_position.z;
    state.damage = explosion_damage(std::sqrt(dx * dx + dy * dy + dz * dz),
                                    visuals::rd<int>(pawn + off::pawn::armorvalue));
    state.lethal = state.damage >= health;
    state.wearing = true;
    return state;
}

void draw_bomb(ImDrawList* draw, const ImVec2& display, float scale, const bomb_state& bomb) {
    static float presence = 0.f;
    static float presence_velocity = 0.f;
    static float shown_progress = 0.f;
    static bomb_state last{};

    const float dt = std::clamp(ImGui::GetIO().DeltaTime, 1.f / 240.f, 1.f / 30.f);
    if (bomb.active) last = bomb;

    spring_step(presence, presence_velocity, bomb.active ? 1.f : 0.f, dt, 220.f, 24.f);
    if (!bomb.active && presence <= 0.02f) {
        presence = 0.f;
        last = bomb_state{};
        return;
    }

    const bomb_state& info = bomb.active ? bomb : last;
    const float alpha = std::clamp(presence, 0.f, 1.f);

    const float pop = 0.94f + 0.06f * presence;

    const float width = 264.f * scale * pop;
    const float height = 54.f * scale * pop;
    const float x = (display.x - width) * 0.5f;
    const float y = 70.f * scale - (1.f - alpha) * 14.f * scale;
    const float radius = 11.f * scale;

    const ImVec2 min{ x, y };
    const ImVec2 max{ x + width, y + height };

    const float urgency = std::clamp(1.f - info.remaining / 6.f, 0.f, 1.f);
    const float pulse = 0.5f + 0.5f * std::sin(clock_seconds() * 6.5f);

    if (info.remaining <= 10.f) {
        draw->AddRectFilled(ImVec2{ min.x - 2.f, min.y - 2.f }, ImVec2{ max.x + 2.f, max.y + 2.f },
                            fade(k_red, (0.05f + 0.10f * pulse) * alpha * urgency), radius + 2.f);
    }

    panel(draw, min, max, radius, alpha, display);

    if (info.remaining <= 10.f) {
        draw->AddRect(min, max, fade(k_red, (0.18f + 0.40f * pulse) * alpha), radius, 0,
                      1.f * scale);
    }

    const float pad = 12.f * scale;
    const ImVec2 pill_min{ min.x + pad, min.y + height * 0.5f - 12.f * scale };
    const ImVec2 pill_max{ pill_min.x + 28.f * scale, pill_min.y + 24.f * scale };
    const char site_letter[2] = { static_cast<char>('A' + info.site), '\0' };
    draw->AddRectFilled(pill_min, pill_max, fade(IM_COL32(255, 255, 255, 255), 0.10f * alpha),
                        7.f * scale);
    draw->AddRect(pill_min, pill_max, fade(IM_COL32(255, 255, 255, 255), 0.10f * alpha),
                  7.f * scale, 0, 1.f);
    text_center(draw, ::ui::text_fonts::actay_wide_700_15,
                (pill_min.x + pill_max.x) * 0.5f, pill_min.y + 4.f * scale, fade(k_text, alpha),
                site_letter);

    char site_label[32];
    format(site_label, sizeof(site_label), "site %s%s", site_letter,
           info.defusing ? "  defusing" : "");
    text(draw, ::ui::text_fonts::inter_500_10, pill_max.x + 10.f * scale, min.y + 9.f * scale,
         fade(info.defusing ? k_green : k_muted, alpha), site_label);

    char timer[24];
    format(timer, sizeof(timer), "%.1f", info.remaining);

    const float fraction = info.remaining - std::floor(info.remaining);
    const float tick = info.remaining <= 10.f ? std::exp(-(1.f - fraction) * 7.f) : 0.f;
    const ImU32 base_timer = info.remaining <= 10.f ? mix(k_warm, k_red, urgency) : k_text;
    const ImU32 timer_colour = mix(base_timer, IM_COL32(255, 255, 255, 255), 0.35f * tick);
    const float timer_x = pill_max.x + 10.f * scale;
    text(draw, ::ui::text_fonts::inter_500_22, timer_x, min.y + 21.f * scale,
         fade(timer_colour, alpha), timer);
    text(draw, ::ui::text_fonts::inter_500_10,
         timer_x + text_width(::ui::text_fonts::inter_500_22, timer) + 4.f * scale,
         min.y + 29.f * scale, fade(k_faint, alpha), "s");

    if (cfg().bomb_damage && info.wearing) {
        char damage[24];
        format(damage, sizeof(damage), "-%d", info.damage);
        const ImU32 damage_colour = info.lethal ? k_red : k_green;
        const float right = max.x - pad;

        text_right(draw, ::ui::text_fonts::inter_500_22, right, min.y + 12.f * scale,
                   fade(damage_colour, alpha), damage);
        text_right(draw, ::ui::text_fonts::inter_500_10, right, min.y + 33.f * scale,
                   fade(info.lethal ? k_red : k_muted, alpha), info.lethal ? "lethal" : "hp");
    }

    const float target = std::clamp(info.length > 0.f ? info.remaining / info.length : 0.f, 0.f, 1.f);
    shown_progress += (target - shown_progress) * std::min(1.f, dt * 9.f);
    const ImU32 bar = info.remaining <= 10.f ? mix(k_warm, k_red, urgency) : k_text;
    draw->AddRectFilled(ImVec2{ min.x + 1.f, max.y - 3.f * scale },
                        ImVec2{ min.x + 1.f + (width - 2.f) * shown_progress, max.y - 1.f },
                        fade(bar, 0.55f * alpha), 1.f * scale);
}

}

void on_player_hurt(void* event) {
    if (!cfg().hitlogs || !event) return;

    const std::uintptr_t attacker = tracer::event_controller(event, "attacker");
    const std::uintptr_t victim = tracer::event_controller(event, "userid");
    if (!attacker || !victim) return;
    if (!is_local_controller(attacker) || is_local_controller(victim)) return;

    const int damage = tracer::event_int(event, "dmg_health", 0);
    if (damage <= 0 || damage > 1000) return;

    const int health = tracer::event_int(event, "health", 1);
    const int hitgroup = tracer::event_int(event, "hitgroup", 0);

    char raw[k_hit_name] = {};
    if (!visuals::safe_copy(raw, victim + off::controller::rawname, sizeof(raw) - 1)) return;
    raw[sizeof(raw) - 1] = '\0';
    if (raw[0] < 0x20 || raw[0] > 0x7E) return;

    push_hit(raw, damage, health, hitgroup);
}

void render(bool menu_open) {
    if (!cfg().hitlogs && !cfg().velocity && !cfg().bomb) return;
    if (!pattern::module_base("client.dll")) return;

    if (menu_open) {
        if (cfg().velocity) sample_speed();
        return;
    }

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    if (!draw) return;

    const ImVec2 display = ImGui::GetIO().DisplaySize;
    if (display.x < 32.f || display.y < 32.f) return;

    const float scale = std::clamp(cfg().scale, 0.75f, 1.5f);
    const bomb_state bomb = cfg().bomb ? read_bomb() : bomb_state{};
    const bool visible = cfg().velocity || bomb.active || (cfg().hitlogs && g_hit_count > 0);

    if (::ui::fonts_ready() && visible) {

        static int frame = 0;
        if (render::g_d3d.device && render::g_d3d.swap && (frame++ % 5) == 0)
            capture_backdrop(render::g_d3d.device, render::g_d3d.swap, display);
        prepare_blur(display);
    } else {
        g_captured = false;
        g_blur_id = 0;
    }

    if (cfg().bomb) draw_bomb(draw, display, scale, bomb);
    if (cfg().velocity) draw_velocity(draw, display, scale);
    if (cfg().hitlogs) draw_hitlogs(draw, display, scale);

    if (cfg().velocity) sample_speed();
}

}
