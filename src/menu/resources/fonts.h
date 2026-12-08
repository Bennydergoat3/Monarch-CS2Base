#pragma once

#include <windows.h>

#include <imgui.h>

#include "faicons.h"
#include "heading.h"

inline ImFont* g_uiFont = nullptr;
inline ImFont* g_hdrFont = nullptr;
inline ImFont* g_iconFont = nullptr;

inline ImFont* g_numFont = nullptr;

inline ImFont* MenuFileFont( const char* path, float size )
{
    if ( GetFileAttributesA( path ) == INVALID_FILE_ATTRIBUTES )
        return nullptr;

    ImFontConfig cfg;
    cfg.OversampleH = 2;
    cfg.OversampleV = 2;
    return ImGui::GetIO( ).Fonts->AddFontFromFileTTF( path, size, &cfg );
}

inline void MenuLoadFonts( )
{
    ImGuiIO& io = ImGui::GetIO( );
    static const ImWchar ascii[ ] = { 0x20, 0x7E, 0 };

    g_uiFont = MenuFileFont( "C:\\Windows\\Fonts\\verdana.ttf", 15.0f );
    g_hdrFont = MenuFileFont( "C:\\Windows\\Fonts\\verdana.ttf", 12.0f );

    if ( !g_uiFont )
    {
        ImFontConfig ui;
        ui.FontDataOwnedByAtlas = false;
        ui.OversampleH = 2;
        ui.OversampleV = 2;
        g_uiFont = io.Fonts->AddFontFromMemoryTTF( (void*)HEADING_TTF, (int)HEADING_TTF_SIZE, 14.0f, &ui, ascii );
        g_hdrFont = g_uiFont;
    }
    else if ( !g_hdrFont )
    {
        g_hdrFont = g_uiFont;
    }

    static const ImWchar fa[ ] = { 0xF000, 0xF8FF, 0 };
    ImFontConfig icons;
    icons.FontDataOwnedByAtlas = false;
    icons.OversampleH = 2;
    icons.OversampleV = 2;
    g_iconFont = io.Fonts->AddFontFromMemoryTTF( (void*)FA_ICONS_TTF, (int)FA_ICONS_TTF_SIZE, 15.0f, &icons, fa );

    g_numFont = g_uiFont;

    io.Fonts->Build( );
    io.FontDefault = g_uiFont ? g_uiFont : io.Fonts->Fonts[ 0 ];
}
