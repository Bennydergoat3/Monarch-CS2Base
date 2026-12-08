#pragma once

#include <imgui.h>
#include <cmath>
#include "faicons.h"
#include "fonts.h"
#include "theme.h"

namespace Menu {

    inline ImU32 Fade(ImU32 c, float a)
    {
        int al = (int)((float)((c >> IM_COL32_A_SHIFT) & 0xFF) * a);
        return (c & ~IM_COL32_A_MASK) | ((ImU32)al << IM_COL32_A_SHIFT);
    }

    inline void DrawCheckbox(ImDrawList* dl, ImVec2 p, float prog, bool hot, float size = 18.0f)
    {
        const float grow = 1.0f;
        const float s = size * grow;
        const ImVec2 c(p.x + size * 0.5f, p.y + size * 0.5f);
        const ImVec2 a(c.x - s * 0.5f, c.y - s * 0.5f), b(c.x + s * 0.5f, c.y + s * 0.5f);
        dl->AddRectFilled(ImVec2(a.x + 0.5f, a.y + 0.5f), ImVec2(b.x - 0.5f, b.y - 0.5f), IM_COL32(255, 255, 255, hot ? 40 : 24), 4.0f);
        if (prog > 0.0f)
            dl->AddRectFilled(ImVec2(a.x + 0.5f, a.y + 0.5f), ImVec2(b.x - 0.5f, b.y - 0.5f), Fade(kPink, prog), 4.0f);
        if (prog > 0.0f)
        {
            const ImU32 tick = Fade(IM_COL32(46, 12, 26, 255), prog);
            dl->AddLine(ImVec2(a.x + s * 0.22f, a.y + s * 0.52f), ImVec2(a.x + s * 0.42f, a.y + s * 0.74f), tick, 2.0f);
            dl->AddLine(ImVec2(a.x + s * 0.42f, a.y + s * 0.74f), ImVec2(a.x + s * 0.80f, a.y + s * 0.28f), tick, 2.0f);
        }
    }

    inline ImU32 HueOf(float h)
    {
        float r, g, b;
        ImGui::ColorConvertHSVtoRGB(h, 1.0f, 1.0f, r, g, b);
        return IM_COL32((int)(r * 255.0f), (int)(g * 255.0f), (int)(b * 255.0f), 255);
    }

    inline void DrawHue(ImDrawList* dl, ImVec2 a, ImVec2 b)
    {
        const int n = 32;
        const float w = (b.x - a.x) / (float)n;
        for (int i = 0; i < n; ++i)
        {
            const ImU32 l = HueOf((float)i / (float)n), r = HueOf((float)(i + 1) / (float)n);
            dl->AddRectFilledMultiColor(ImVec2(a.x + w * i, a.y), ImVec2(a.x + w * (i + 1), b.y), l, r, r, l);
        }
    }

    inline void RoundCorners(ImDrawList* dl, ImVec2 a, ImVec2 b, float r, ImU32 bg)
    {
        if (r <= 1.0f)
            return;
        const float deg = 3.14159265f / 180.0f;
        struct C { float cx, cy, a0, a1; };
        const C cs[4] = {
            { a.x + r, a.y + r, 270.0f, 180.0f },
            { b.x - r, a.y + r, 270.0f, 360.0f },
            { b.x - r, b.y - r, 0.0f,   90.0f  },
            { a.x + r, b.y - r, 90.0f,  180.0f }
        };
        const ImVec2 corners[4] = { a, ImVec2(b.x, a.y), b, ImVec2(a.x, b.y) };
        ImVec2 pts[8];
        for (int i = 0; i < 4; ++i)
        {
            int n = 0;
            pts[n++] = corners[i];
            for (int s = 0; s <= 6; ++s)
            {
                const float t = (cs[i].a0 + (cs[i].a1 - cs[i].a0) * (float)s / 6.0f) * deg;
                pts[n++] = ImVec2(cs[i].cx + cosf(t) * r, cs[i].cy + sinf(t) * r);
            }
            dl->AddConvexPolyFilled(pts, n, bg);
        }
    }

    inline void DrawChecker(ImDrawList* dl, ImVec2 a, ImVec2 b)
    {
        for (float y = a.y; y < b.y; y += 6.0f)
            for (float x = a.x; x < b.x; x += 6.0f)
            {
                const bool odd = ((int)((x - a.x) / 6.0f) + (int)((y - a.y) / 6.0f)) & 1;
                const float cw = (b.x - x) < 6.0f ? (b.x - x) : 6.0f;
                const float ch = (b.y - y) < 6.0f ? (b.y - y) : 6.0f;
                dl->AddRectFilled(ImVec2(x, y), ImVec2(x + cw, y + ch), odd ? IM_COL32(70, 70, 74, 255) : IM_COL32(95, 95, 100, 255));
            }
    }

    inline void DrawSwitch(ImDrawList* dl, ImVec2 p, float on, bool hot, float w = 38.0f, float h = 20.0f)
    {
        const ImU32 trk = on > 0.5f ? kPink : IM_COL32(255, 255, 255, hot ? 44 : 28);
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), trk, h * 0.5f);
        dl->AddCircleFilled(ImVec2(p.x + h * 0.5f + (w - h) * on, p.y + h * 0.5f), h * 0.35f, IM_COL32(250, 250, 252, 255));
    }

    inline void DrawKeycap(ImDrawList* dl, ImVec2 a, ImVec2 b, const char* text, ImFont* font, float size, bool capturing)
    {
        (void)capturing;
        dl->AddRectFilled(ImVec2(a.x + 0.5f, a.y + 0.5f), ImVec2(b.x - 0.5f, b.y - 0.5f), IM_COL32(255, 255, 255, 24), 4.0f);
        dl->AddRect(ImVec2(a.x + 0.5f, a.y + 0.5f), ImVec2(b.x - 0.5f, b.y - 0.5f), IM_COL32(255, 255, 255, 55), 4.0f);

        if (font && text && text[0]) {
            const ImVec2 extent = font->CalcTextSizeA(size, 4096.0f, 0.0f, text);
            const ImVec2 at(a.x + ((b.x - a.x) - extent.x) * 0.5f,
                            a.y + ((b.y - a.y) - extent.y) * 0.5f);
            dl->AddText(font, size, at, kText, text);
        }
    }

    inline void DrawToast(ImDrawList* dl, ImFont* uiFont, ImVec2 a, float w, const char* title, const char* body, const char* glyph)
    {
        const float h = 64.0f;
        const ImVec2 b(a.x + w, a.y + h);
        dl->AddRectFilled(a, b, IM_COL32(51, 51, 51, 255), 6.0f);
        dl->AddRect(ImVec2(a.x + 0.5f, a.y + 0.5f), ImVec2(b.x - 0.5f, b.y - 0.5f), IM_COL32(255, 255, 255, 20), 6.0f);

        const ImVec2 ic0(a.x + 14.0f, a.y + 19.0f), ic1(a.x + 40.0f, a.y + 45.0f);
        dl->AddRectFilled(ic0, ic1, IM_COL32(255, 139, 179, 45), 8.0f);
        if (g_iconFont && glyph)
            dl->AddText(g_iconFont, 13.0f, ImVec2(ic0.x + 7.0f, ic0.y + 6.0f), kPink, glyph);

        if (uiFont)
        {
            dl->AddText(uiFont, 13.0f, ImVec2(a.x + 52.0f, a.y + 14.0f), IM_COL32(240, 240, 245, 255), title);
            dl->AddText(uiFont, 12.0f, ImVec2(a.x + 52.0f, a.y + 34.0f), kDim, body);
        }
        if (g_iconFont)
        {
            dl->AddRectFilled(ImVec2(b.x - 32.0f, b.y - 46.0f), ImVec2(b.x - 8.0f, b.y - 22.0f), IM_COL32(255, 255, 255, 20), 4.0f);
            dl->AddText(g_iconFont, 12.0f, ImVec2(b.x - 25.0f, b.y - 40.0f), kDim, ICON_FA_XMARK);
        }
    }

    inline void DrawField(ImDrawList* dl, ImVec2 a, ImVec2 b, ImFont* font, ImFont* iconFont, const char* text, const char* chevron, bool open)
    {
        dl->AddRectFilled(a, b, IM_COL32(0, 0, 0, 60), 4.0f);
        dl->AddRect(a, b, open ? kPink : kLine, 4.0f);
        if (font)
            dl->AddText(font, 14.0f, ImVec2(a.x + 10.0f, a.y + 6.0f), kText, text);
        if (iconFont && chevron)
            dl->AddText(iconFont, 12.0f, ImVec2(b.x - 24.0f, a.y + 8.0f), kDim, chevron);
    }
}
