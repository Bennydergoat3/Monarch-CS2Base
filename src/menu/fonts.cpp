#include "menu/fonts.hpp"

#include <windows.h>

#include <cfloat>

namespace ui
{

namespace
{

ImFont* g_fonts[ text_fonts::count ]{};
float g_sizes[ text_fonts::count ]{};

constexpr float k_slot_sizes[ text_fonts::count ] = {
    10.0f,
    22.0f,
    15.0f,
    13.0f,
};

const char* const k_font_candidates[ ] = {
    "C:\\Windows\\Fonts\\seguisb.ttf",
    "C:\\Windows\\Fonts\\segoeui.ttf",
    "C:\\Windows\\Fonts\\arial.ttf",
};

ImFont* load_slot( float size )
{
    static const ImWchar ascii[ ] = { 0x20, 0x7E, 0 };
    ImGuiIO& io = ImGui::GetIO( );

    for ( const char* path : k_font_candidates )
    {
        if ( GetFileAttributesA( path ) == INVALID_FILE_ATTRIBUTES )
            continue;

        ImFontConfig cfg;
        cfg.OversampleH = 2;
        cfg.OversampleV = 2;

        cfg.RasterizerDensity = 4.0f;
        if ( ImFont* font = io.Fonts->AddFontFromFileTTF( path, size, &cfg, ascii ) )
            return font;
    }

    return io.Fonts->AddFontDefault( );
}

}

void load_fonts( )
{
    for ( int slot = 0; slot < text_fonts::count; ++slot )
    {
        if ( g_fonts[ slot ] )
            continue;

        g_sizes[ slot ] = k_slot_sizes[ slot ];
        g_fonts[ slot ] = load_slot( k_slot_sizes[ slot ] );
    }

    ImGui::GetIO( ).Fonts->Build( );
}

bool fonts_ready( )
{
    for ( int slot = 0; slot < text_fonts::count; ++slot )
        if ( !g_fonts[ slot ] )
            return false;
    return true;
}

ImFont* slot_font( int slot )
{
    if ( slot < 0 || slot >= text_fonts::count )
        slot = 0;
    return g_fonts[ slot ];
}

float slot_font_size( int slot )
{
    if ( slot < 0 || slot >= text_fonts::count )
        slot = 0;
    return g_sizes[ slot ] > 1.0f ? g_sizes[ slot ] : k_slot_sizes[ slot ];
}

float slot_font_ascent( int slot )
{
    ImFont* font = slot_font( slot );
    if ( !font )
        return slot_font_size( slot ) * 0.8f;

    const float size = slot_font_size( slot );
    const float base = font->FontSize > 0.f ? font->FontSize : 1.f;
    return font->Ascent * ( size / base );
}

void draw_text_line( ImDrawList* draw, int slot, ImVec2 position, int align, ImU32 color, const char* value )
{
    ImFont* font = slot_font( slot );
    if ( !draw || !font || !value || !*value )
        return;

    const float size = slot_font_size( slot );
    float x = position.x;
    if ( align == 1 )
        x -= font->CalcTextSizeA( size, FLT_MAX, 0.f, value ).x * 0.5f;
    else if ( align == 2 )
        x -= font->CalcTextSizeA( size, FLT_MAX, 0.f, value ).x;

    draw->AddText( font, size, ImVec2( x, position.y - slot_font_ascent( slot ) ), color, value );
}

}
