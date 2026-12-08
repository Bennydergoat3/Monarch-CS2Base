#include "menu/menu.h"

#include "resources/components.h"
#include "resources/fonts.h"
#include "resources/logomonarch.h"
#include "core/config.h"
#include "resources/weaponphotos.h"
#include "resources/theme.h"
#include "overlay/device.h"
#include "menu/preview.h"

#include <d3d11.h>

#define STB_IMAGE_IMPLEMENTATION
#include "resources/stb_image.h"

#include "features/combat/combat.h"
#include "features/hud/hud.h"
#include "features/misc/sounds.h"
#include "features/misc/movement.h"
#include "features/misc/viewmodel.h"
#include "features/skins/econ.h"
#include "features/skins/vpk.h"
#include "features/skins/skins.h"
#include "features/visuals/grenades.h"
#include "features/visuals/materials.h"
#include "features/visuals/visuals.h"

#include <windows.h>

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <string>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace ui::menu
{

namespace
{

ImFont* num_font( )
{
    return g_numFont ? g_numFont : g_uiFont;
}

constexpr int k_tabs = 12;
constexpr float k_width = 760.f;
constexpr float k_height = 650.f;
constexpr float k_sidebar = 190.f;
constexpr float k_header = 56.f;
constexpr float k_content_x = 200.f;
constexpr float k_content_w = k_width - k_content_x - 10.f;
constexpr float k_col_gap = 12.f;
constexpr float k_col_w = ( k_content_w - k_col_gap ) * 0.5f;
constexpr float k_row = 34.f;
constexpr float k_row_slider = 34.f;

enum page : int
{
    page_aimbot = 0,
    page_trigger,
    page_players,
    page_chams,
    page_items,
    page_world,
    page_view,
    page_movement,
    page_effects,
    page_hud,
    page_skins,
    page_configs,
};

struct nav_item
{
    const char* label;
    const char* icon;
    const char* group;
};

const nav_item k_nav[ k_tabs ] = {
    { "aimbot", ICON_FA_CROSSHAIRS, "aimbot" },
    { "triggerbot", ICON_FA_BULLSEYE, nullptr },
    { "players", ICON_FA_USERS, "visuals" },
    { "chams", ICON_FA_CUBE, nullptr },
    { "items", ICON_FA_BOX, nullptr },
    { "world", ICON_FA_GLOBE, nullptr },
    { "view", ICON_FA_EYE, nullptr },
    { "movement", ICON_FA_PLAY, nullptr },
    { "effects", ICON_FA_DOT_CIRCLE, "effects" },
    { "hud", ICON_FA_BELL, nullptr },
    { "skins", ICON_FA_PLAY, "misc" },
    { "configs", ICON_FA_SAVE, nullptr },
};

int g_page = 0;
ImVec2 g_drag{ 0.f, 0.f };
bool g_focus_request = false;

std::unordered_map<const void*, float>& anims( )
{
    static std::unordered_map<const void*, float> map;
    return map;
}

float clamp01( float value )
{
    return value < 0.f ? 0.f : ( value > 1.f ? 1.f : value );
}

float approach( float& slot, float target, float speed = 16.f )
{
    slot += ( target - slot ) * std::min( 1.f, ImGui::GetIO( ).DeltaTime * speed );
    return slot;
}

float ease_out( float value )
{
    const float inv = 1.f - clamp01( value );
    return 1.f - inv * inv * inv;
}

ImU32 with_alpha( ImU32 colour, float alpha )
{
    const ImU32 a = (ImU32)( ( ( colour >> 24 ) & 0xFFu ) * clamp01( alpha ) );
    return ( colour & 0x00FFFFFFu ) | ( a << 24 );
}

std::unordered_map<ImGuiID, float>& slide_anims( )
{
    static std::unordered_map<ImGuiID, float> map;
    return map;
}

std::unordered_map<const void*, float>& pop_anims( )
{
    static std::unordered_map<const void*, float> map;
    return map;
}

float popup_pop( const void* key, bool open, float speed = 15.f )
{
    auto& map = pop_anims( );
    auto found = map.find( key );
    float& value =
        found == map.end( ) ? map.emplace( key, open ? 1.f : 0.f ).first->second : found->second;

    approach( value, open ? 1.f : 0.f, open ? speed : speed * 1.7f );
    return value;
}

bool g_popup_closing = false;

int fade_mark( ImDrawList* dl )
{
    return dl->VtxBuffer.Size;
}

void fade_apply( ImDrawList* dl, int mark, float alpha )
{
    const float a = clamp01( alpha );
    if ( a >= 0.999f )
        return;
    for ( int i = mark; i < dl->VtxBuffer.Size; ++i )
    {
        ImU32& colour = dl->VtxBuffer[ i ].col;
        const ImU32 scaled = (ImU32)( ( ( colour >> 24 ) & 0xFFu ) * a );
        colour = ( colour & 0x00FFFFFFu ) | ( scaled << 24 );
    }
}

bool over_overlay( );
bool Hit( const char* id, ImVec2 size );

float RowSwitch( ImDrawList* dl, float x, float y, float w, const char* label, bool& value )
{
    ImGui::SetCursorScreenPos( ImVec2( x, y ) );
    ImGui::PushID( label );
    ImGui::PushID( &value );
    const bool clicked = Hit( "##switch", ImVec2( w, k_row ) );
    const bool hot = ImGui::IsItemHovered( );
    ImGui::PopID( );
    ImGui::PopID( );

    if ( clicked )
        value = !value;

    auto& map = anims( );
    auto found = map.find( &value );
    float& anim = found == map.end( ) ? map.emplace( &value, value ? 1.f : 0.f ).first->second : found->second;
    anim += ( ( value ? 1.f : 0.f ) - anim ) * std::min( 1.f, ImGui::GetIO( ).DeltaTime * 16.f );

    dl->AddText( g_uiFont, 14.f, ImVec2( x + 12.f, y ), hot ? Menu::kTextHi : Menu::kText, label );
    Menu::DrawSwitch( dl, ImVec2( x + w - 46.f, y + 1.f ), anim, hot, 34.f, 18.f );
    return y + k_row;
}

struct combo_popup
{
    bool open = false;
    int scroll = 0;
    const void* key = nullptr;
    int* value = nullptr;
    const char* const* names = nullptr;
    int count = 0;
    ImVec2 anchor{};
    int opened = -1;
    ImVec2 rect0{};
    ImVec2 rect1{};
    int drawn = -1000;
};

combo_popup g_combo;

struct color_popup
{
    bool open = false;
    const void* key = nullptr;
    ImU32* color = nullptr;
    ImVec2 anchor{};
    int opened = -1;
    float h = 0.f, s = 1.f, v = 1.f, a = 1.f;
    ImVec2 rect0{};
    ImVec2 rect1{};
    int drawn = -1000;
};

color_popup g_pick;

struct esp_popup
{
    bool open = false;
    int key = 0;
    ImVec2 anchor{};
    int opened = -1;
    ImVec2 rect0{};
    ImVec2 rect1{};

    ImVec2 trigger0{};
    ImVec2 trigger1{};
    int drawn = -1000;
};

esp_popup g_esp;

struct keymode_popup
{
    bool open = false;
    int* mode = nullptr;
    ImVec2 anchor{};
    ImVec2 rect0{};
    ImVec2 rect1{};
    int opened = -1;
    int drawn = -1000;
};

keymode_popup g_keymode;

int g_widget_depth = 1;

bool in_rect( ImVec2 point, ImVec2 min, ImVec2 max )
{
    return max.x > min.x && max.y > min.y && point.x >= min.x && point.x <= max.x && point.y >= min.y &&
           point.y <= max.y;
}

bool over_overlay( )
{

    if ( ImGui::IsAnyItemActive( ) )
        return false;

    const int frame = ImGui::GetFrameCount( );
    const ImVec2 mouse = ImGui::GetIO( ).MousePos;
    if ( g_widget_depth >= 0 )
    {
        if ( g_pick.open && frame - g_pick.drawn <= 1 &&
             in_rect( mouse, g_pick.rect0, g_pick.rect1 ) )
            return true;
        if ( g_combo.open && frame - g_combo.drawn <= 1 &&
             in_rect( mouse, g_combo.rect0, g_combo.rect1 ) )
            return true;
        if ( g_keymode.open && frame - g_keymode.drawn <= 1 &&
             in_rect( mouse, g_keymode.rect0, g_keymode.rect1 ) )
            return true;
    }
    return g_widget_depth >= 1 && g_esp.open && frame - g_esp.drawn <= 1 &&
           in_rect( mouse, g_esp.rect0, g_esp.rect1 );
}

bool Hit( const char* id, ImVec2 size )
{
    if ( !g_popup_closing && !over_overlay( ) )
        return ImGui::InvisibleButton( id, size );

    const ImVec2 cursor = ImGui::GetCursorScreenPos( );
    ImGui::SetCursorScreenPos( ImVec2( cursor.x - 10000.f, cursor.y ) );
    ImGui::InvisibleButton( id, size );
    ImGui::SetCursorScreenPos( cursor );
    return false;
}

struct depth_scope
{
    int previous;
    explicit depth_scope( int depth ) : previous( g_widget_depth ) { g_widget_depth = depth; }
    ~depth_scope( ) { g_widget_depth = previous; }
};

float RowEsp( ImDrawList* dl, float x, float y, float w, const char* label, bool& value, int key,
              ImU32* color = nullptr )
{
    const float switch_x = x + w - 46.f;
    const float dots_x = key > 0 ? switch_x - 24.f : switch_x;
    const float swatch_x = color ? dots_x - 26.f : dots_x;

    bool picker_open = false;
    if ( color )
    {
        const ImVec2 sw( swatch_x, y - 1.f ), se( sw.x + 20.f, sw.y + 20.f );
        picker_open = g_pick.open && g_pick.key == color;

        ImGui::SetCursorScreenPos( sw );
        ImGui::PushID( 7000 + key );
        ImGui::PushID( color );
        const bool sw_clicked = Hit( "##swatch", ImVec2( 20.f, 20.f ) );
        const bool sw_hot = ImGui::IsItemHovered( );
        ImGui::PopID( );
        ImGui::PopID( );

        if ( sw_clicked )
        {
            const bool same = picker_open;
            g_combo.open = false;
            g_pick.open = !same;
            g_pick.key = color;
            g_pick.color = color;
            g_pick.anchor = sw;
            g_pick.opened = ImGui::GetFrameCount( );
            const ImVec4 c = ImGui::ColorConvertU32ToFloat4( *color );
            ImGui::ColorConvertRGBtoHSV( c.x, c.y, c.z, g_pick.h, g_pick.s, g_pick.v );
            g_pick.a = c.w;
        }

        if ( ( ( *color >> IM_COL32_A_SHIFT ) & 0xFF ) < 255 )
            Menu::DrawChecker( dl, sw, se );
        dl->AddRectFilled( sw, se, *color, 4.f );
        if ( sw_hot )
            dl->AddRectFilled( sw, se, IM_COL32( 255, 255, 255, 28 ), 4.f );
        dl->AddRect( sw, se, ( sw_hot || picker_open ) ? Menu::kPink : Menu::kLine, 4.f );
    }

    bool options_open = false;
    if ( key > 0 )
    {

        const ImVec2 dots( dots_x, y + 1.f );
        ImGui::SetCursorScreenPos( dots );
        ImGui::PushID( 5000 + key );
        const bool dots_clicked = Hit( "##dots", ImVec2( 18.f, 18.f ) );
        const bool dots_hot = ImGui::IsItemHovered( );
        ImGui::PopID( );

        options_open = g_esp.open && g_esp.key == key;
        if ( dots_clicked )
        {
            const bool same = options_open;
            g_esp.open = !same;
            g_esp.key = key;
            g_esp.anchor = ImVec2( dots.x + 9.f, dots.y );
            g_esp.trigger0 = ImVec2( dots.x - 2.f, dots.y - 1.f );
            g_esp.trigger1 = ImVec2( dots.x + 20.f, dots.y + 19.f );
            g_esp.opened = ImGui::GetFrameCount( );
        }

        if ( dots_hot || options_open )
            dl->AddRectFilled( ImVec2( dots.x - 2.f, dots.y - 1.f ), ImVec2( dots.x + 20.f, dots.y + 19.f ),
                               Menu::kHover, 4.f );
        for ( int i = 0; i < 3; ++i )
            dl->AddCircleFilled( ImVec2( dots.x + 3.f + (float)i * 5.f, dots.y + 9.f ), 1.7f,
                                 ( dots_hot || options_open ) ? Menu::kPink : Menu::kDim );
    }

    ImGui::SetCursorScreenPos( ImVec2( x, y ) );
    ImGui::PushID( label );
    ImGui::PushID( &value );
    const bool clicked = Hit( "##esp", ImVec2( w - 12.f, k_row ) );
    const bool hot = ImGui::IsItemHovered( );
    ImGui::PopID( );
    ImGui::PopID( );

    if ( clicked )
        value = !value;

    auto& map = anims( );
    auto found = map.find( &value );
    float& anim = found == map.end( ) ? map.emplace( &value, value ? 1.f : 0.f ).first->second : found->second;
    anim += ( ( value ? 1.f : 0.f ) - anim ) * std::min( 1.f, ImGui::GetIO( ).DeltaTime * 16.f );

    dl->AddText( g_uiFont, 14.f, ImVec2( x + 12.f, y ), hot ? Menu::kTextHi : Menu::kText, label );
    Menu::DrawSwitch( dl, ImVec2( switch_x, y + 1.f ), anim, hot, 34.f, 18.f );
    return y + k_row;
}

float RowSlider( ImDrawList* dl, float x, float y, float w, const char* label, float& value, float lo, float hi,
                 const char* fmt )
{
    const float tx0 = x + 150.f;
    const float tx1 = x + w - 12.f;

    ImGui::SetCursorScreenPos( ImVec2( tx0, y - 6.f ) );
    ImGui::PushID( label );
    ImGui::PushID( &value );
    const ImGuiID glide_id = ImGui::GetID( "##slider" );
    Hit( "##slider", ImVec2( tx1 - tx0, 26.f ) );
    if ( ImGui::IsItemActive( ) )
    {
        const float raw = ( ImGui::GetIO( ).MousePos.x - tx0 ) / ( tx1 - tx0 );
        value = lo + ( hi - lo ) * std::clamp( raw, 0.f, 1.f );
    }
    const bool hot = ImGui::IsItemHovered( );
    ImGui::PopID( );
    ImGui::PopID( );

    value = std::clamp( value, lo, hi );
    const float t = hi > lo ? ( value - lo ) / ( hi - lo ) : 0.f;

    auto& glides = slide_anims( );
    auto glide = glides.find( glide_id );
    float& shown = glide == glides.end( ) ? glides.emplace( glide_id, t ).first->second : glide->second;
    approach( shown, t, 26.f );

    dl->AddText( g_uiFont, 14.f, ImVec2( x + 12.f, y ), hot ? Menu::kTextHi : Menu::kText, label );

    char buffer[ 32 ];
    std::snprintf( buffer, sizeof( buffer ), fmt, value );
    dl->AddText( num_font( ), 13.f, ImVec2( x + 112.f, y ), Menu::kDim, buffer );

    const ImVec2 s0( tx0, y + 2.f ), s1( tx1, y + 16.f );
    dl->AddRectFilled( s0, s1, Menu::kField, 4.f );
    dl->AddRect( ImVec2( s0.x + 0.5f, s0.y + 0.5f ), ImVec2( s1.x - 0.5f, s1.y - 0.5f ), IM_COL32( 255, 255, 255, 55 ),
                 4.f );
    if ( shown > 0.001f )
        dl->AddRectFilled( ImVec2( s0.x + 2.f, s0.y + 2.f ),
                           ImVec2( s0.x + 2.f + ( s1.x - s0.x - 4.f ) * shown, s1.y - 2.f ), Menu::kPink, 3.f );

    {
        const float head = s0.x + 2.f + ( s1.x - s0.x - 4.f ) * shown;
        const float knob = 3.6f + ( hot ? 1.4f : 0.f );
        dl->AddCircleFilled( ImVec2( head, ( s0.y + s1.y ) * 0.5f ), knob, IM_COL32( 255, 255, 255, 235 ), 16 );
    }
    return y + k_row;
}

ImTextureID upload_png( const unsigned char* data, int len )
{
    if ( !render::g_d3d.device )
        return 0;

    int w = 0, h = 0, channels = 0;
    unsigned char* pixels = stbi_load_from_memory( data, len, &w, &h, &channels, 4 );
    if ( !pixels )
        return 0;

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = (UINT)w;
    desc.Height = (UINT)h;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA data_desc{};
    data_desc.pSysMem = pixels;
    data_desc.SysMemPitch = (UINT)( w * 4 );

    ID3D11Texture2D* texture = nullptr;
    if ( FAILED( render::g_d3d.device->CreateTexture2D( &desc, &data_desc, &texture ) ) )
    {
        stbi_image_free( pixels );
        return 0;
    }

    D3D11_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = desc.Format;
    view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    view.Texture2D.MipLevels = 1;

    ID3D11ShaderResourceView* srv = nullptr;
    render::g_d3d.device->CreateShaderResourceView( texture, &view, &srv );
    texture->Release( );
    stbi_image_free( pixels );
    return (ImTextureID)(intptr_t)srv;
}

ImTextureID upload_rgba( const unsigned char* pixels, int w, int h )
{
    if ( !render::g_d3d.device || !pixels || w <= 0 || h <= 0 )
        return 0;

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = (UINT)w;
    desc.Height = (UINT)h;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA data_desc{};
    data_desc.pSysMem = pixels;
    data_desc.SysMemPitch = (UINT)( w * 4 );

    ID3D11Texture2D* texture = nullptr;
    if ( FAILED( render::g_d3d.device->CreateTexture2D( &desc, &data_desc, &texture ) ) )
        return 0;

    D3D11_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = desc.Format;
    view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    view.Texture2D.MipLevels = 1;

    ID3D11ShaderResourceView* srv = nullptr;
    render::g_d3d.device->CreateShaderResourceView( texture, &view, &srv );
    texture->Release( );
    return (ImTextureID)(intptr_t)srv;
}

struct thumb_entry
{
    int key;
    ImTextureID texture;
    unsigned long long used;
};

std::vector<thumb_entry> g_thumbs;
unsigned long long g_thumb_clock = 0;
constexpr std::size_t k_thumb_cache = 32;

ImTextureID cached_thumb( int key, const char* path )
{
    if ( !vsp::skins::vpk::ready( ) || !path || !*path )
        return 0;

    for ( auto& entry : g_thumbs )
    {
        if ( entry.key == key )
        {
            entry.used = ++g_thumb_clock;
            return entry.texture;
        }
    }

    std::vector<std::uint8_t> rgba;
    int width = 0, height = 0;
    if ( !vsp::skins::vpk::preview( path, rgba, width, height ) )
    {

        if ( g_thumbs.size( ) < k_thumb_cache )
            g_thumbs.push_back( thumb_entry{ key, 0, ++g_thumb_clock } );
        return 0;
    }

    const ImTextureID texture = upload_rgba( rgba.data( ), width, height );
    if ( !texture )
        return 0;

    if ( g_thumbs.size( ) >= k_thumb_cache )
    {
        std::size_t oldest = 0;
        for ( std::size_t i = 1; i < g_thumbs.size( ); ++i )
            if ( g_thumbs[ i ].used < g_thumbs[ oldest ].used )
                oldest = i;
        if ( g_thumbs[ oldest ].texture )
            reinterpret_cast<ID3D11ShaderResourceView*>( g_thumbs[ oldest ].texture )->Release( );
        g_thumbs[ oldest ] = thumb_entry{ key, texture, ++g_thumb_clock };
    }
    else
        g_thumbs.push_back( thumb_entry{ key, texture, ++g_thumb_clock } );
    return texture;
}

ImTextureID finish_thumb( int category, int item, int slot )
{
    return cached_thumb( category * 1000000 + item * 1000 + slot,
                         vsp::skins::econ::skin_image( category, item, slot ) );
}

ImTextureID agent_thumb( int index )
{
    char base[ 128 ] = {};
    const char* inventory = vsp::skins::econ::agent_image( index );
    if ( inventory && *inventory )
    {
        const char* slash = std::strrchr( inventory, '/' );
        std::snprintf( base, sizeof( base ), "%s", slash ? slash + 1 : inventory );
    }

    if ( *base )
    {
        char path[ 160 ];
        std::snprintf( path, sizeof( path ), "%s_png", base );
        if ( const ImTextureID portrait = cached_thumb( 3000000 + index, path ) )
            return portrait;
        std::snprintf( path, sizeof( path ), "%s_square_png", base );
        if ( const ImTextureID square = cached_thumb( 3400000 + index, path ) )
            return square;
    }

    const char* model = vsp::skins::econ::agent_model( index );
    if ( !model || !*model )
        return 0;
    const char* slash = std::strrchr( model, '/' );
    std::snprintf( base, sizeof( base ), "%s", slash ? slash + 1 : model );
    char* dot = std::strrchr( base, '.' );
    if ( dot )
        *dot = 0;
    char path[ 160 ];
    std::snprintf( path, sizeof( path ), "%s_png", base );
    return cached_thumb( 3800000 + index, path );
}

ImTextureID logo_texture( )
{
    static ImTextureID s_logo = 0;
    static bool s_tried = false;

    if ( !s_tried )
    {
        s_tried = true;
        s_logo = upload_png( LOGO_MONARCH_PNG, (int)LOGO_MONARCH_PNG_SIZE );
    }
    return s_logo;
}

ImTextureID weapon_photo_texture( int index )
{
    static ImTextureID cache[ 16 ]{};
    static bool tried[ 16 ]{};

    if ( index < 0 || index >= k_weapon_photo_count )
        return 0;
    if ( !tried[ index ] )
    {
        tried[ index ] = true;
        cache[ index ] = upload_png( k_weapon_photos[ index ].png, (int)k_weapon_photos[ index ].size );
    }
    return cache[ index ];
}

float RowCombo( ImDrawList* dl, float x, float y, float w, const char* label, int& value, const char* const* names,
                int count )
{
    if ( count < 1 )
        count = 1;
    value = std::clamp( value, 0, count - 1 );

    const ImVec2 f0( x + w - 122.f, y - 1.f );
    const ImVec2 f1( x + w - 12.f, y + 19.f );
    const bool open = g_combo.open && g_combo.key == &value;

    ImGui::SetCursorScreenPos( f0 );
    ImGui::PushID( label );
    ImGui::PushID( &value );
    const bool clicked = Hit( "##combo", ImVec2( f1.x - f0.x, f1.y - f0.y ) );
    const bool hot = ImGui::IsItemHovered( );
    ImGui::PopID( );
    ImGui::PopID( );

    if ( clicked )
    {
        const bool same = open;
        g_pick.open = false;
        g_combo.open = !same;
        g_combo.key = &value;
        g_combo.value = &value;
        g_combo.names = names;
        g_combo.count = count;
        g_combo.anchor = f0;
        g_combo.opened = ImGui::GetFrameCount( );
    }

    dl->AddText( g_uiFont, 14.f, ImVec2( x + 12.f, y ), hot ? Menu::kTextHi : Menu::kText, label );

    const char* current = ( names && value < count && names[ value ] ) ? names[ value ] : "-";
    dl->AddRectFilled( f0, f1, Menu::kField, 4.f );
    dl->AddRect( ImVec2( f0.x + 0.5f, f0.y + 0.5f ), ImVec2( f1.x - 0.5f, f1.y - 0.5f ),
                 open ? Menu::kPink : IM_COL32( 255, 255, 255, 55 ), 4.f );
    dl->AddText( g_uiFont, 12.f, ImVec2( f0.x + 8.f, f0.y + 5.f ), Menu::kText, current );
    if ( g_iconFont )
        dl->AddText( g_iconFont, 10.f, ImVec2( f1.x - 17.f, f0.y + 5.f ), Menu::kDim, ICON_FA_CHEVRON_DOWN );
    return y + k_row;
}

const void* g_capturing = nullptr;

bool draw_key_bind( ImDrawList* dl, ImVec2 a, ImVec2 b, const char* label, int& key, int& mode )
{
    ImGui::SetCursorScreenPos( a );
    ImGui::PushID( label );
    ImGui::PushID( &key );
    const bool clicked = Hit( "##key", ImVec2( b.x - a.x, b.y - a.y ) );
    const bool hot = ImGui::IsItemHovered( );
    ImGui::PopID( );
    ImGui::PopID( );

    if ( clicked )
        g_capturing = ( g_capturing == &key ) ? nullptr : &key;

    if ( hot && !g_capturing && ImGui::IsMouseClicked( 1 ) )
    {
        g_keymode.open = true;
        g_keymode.mode = &mode;
        g_keymode.anchor = a;
        g_keymode.opened = ImGui::GetFrameCount( );
    }

    if ( g_capturing == &key )
    {
        for ( int vk = 1; vk < 0xFF; ++vk )
        {
            if ( GetAsyncKeyState( vk ) & 0x8000 )
            {
                key = vk;
                g_capturing = nullptr;
                break;
            }
        }
    }

    char name[ 48 ] = "none";
    if ( key )
    {
        name[ 0 ] = '\0';
        const UINT scan = MapVirtualKeyA( static_cast< UINT >( key ), MAPVK_VK_TO_VSC );
        if ( !GetKeyNameTextA( static_cast< LONG >( scan << 16 ), name, sizeof( name ) - 1 ) || !name[ 0 ] )
            std::snprintf( name, sizeof( name ), "vk %d", key );
    }

    if ( g_capturing == &key )
        std::snprintf( name, sizeof( name ), "press a key" );

    char shown[ 64 ]{};
    std::snprintf( shown, sizeof( shown ), mode == 1 && key ? "%s ·t" : "%s", name );

    Menu::DrawKeycap( dl, a, b, shown, g_uiFont, 12.f, g_capturing == &key );
    if ( g_capturing == &key )
        dl->AddRect( a, b, Menu::kPink, 4.f );
    return hot;
}

float RowKey( ImDrawList* dl, float x, float y, float w, const char* label, int& key, int& mode )
{
    const ImVec2 keycap0( x + w - 108.f, y - 1.f ), keycap1( x + w - 12.f, y + 19.f );
    const bool hot = draw_key_bind( dl, keycap0, keycap1, label, key, mode );
    dl->AddText( g_uiFont, 14.f, ImVec2( x + 12.f, y ), hot ? Menu::kTextHi : Menu::kText, label );
    return y + k_row;
}

float RowToggleKey( ImDrawList* dl, float x, float y, float w, const char* label, bool& value, int& key,
                    int& mode )
{
    const ImVec2 keycap0( x + w - 146.f, y - 1.f ), keycap1( x + w - 54.f, y + 19.f );
    const bool key_hot = draw_key_bind( dl, keycap0, keycap1, label, key, mode );

    ImGui::SetCursorScreenPos( ImVec2( x, y ) );
    ImGui::PushID( label );
    ImGui::PushID( &value );
    const bool clicked = Hit( "##togglekey", ImVec2( w - 12.f, k_row ) );
    const bool hot = ImGui::IsItemHovered( );
    ImGui::PopID( );
    ImGui::PopID( );

    if ( clicked && !key_hot )
        value = !value;

    auto& map = anims( );
    auto found = map.find( &value );
    float& anim = found == map.end( ) ? map.emplace( &value, value ? 1.f : 0.f ).first->second : found->second;
    anim += ( ( value ? 1.f : 0.f ) - anim ) * std::min( 1.f, ImGui::GetIO( ).DeltaTime * 16.f );

    dl->AddText( g_uiFont, 14.f, ImVec2( x + 12.f, y ), hot ? Menu::kTextHi : Menu::kText, label );
    Menu::DrawSwitch( dl, ImVec2( x + w - 46.f, y + 1.f ), anim, hot, 34.f, 18.f );
    return y + k_row;
}

bool RowButton( ImDrawList* dl, float x, float& y, float w, const char* label )
{
    const ImVec2 b0( x + 12.f, y + 5.f ), b1( x + w - 16.f, y + 29.f );

    ImGui::SetCursorScreenPos( ImVec2( x, y ) );
    ImGui::PushID( label );
    const bool clicked = Hit( "##button", ImVec2( w - 12.f, k_row ) );
    const bool hot = ImGui::IsItemHovered( );
    ImGui::PopID( );

    dl->AddRectFilled( b0, b1, clicked ? Menu::kPink : ( hot ? Menu::kHover : Menu::kField ), 4.f );
    dl->AddRect( b0, b1, hot ? Menu::kPink : Menu::kLine, 4.f );

    const ImVec2 text = g_uiFont->CalcTextSizeA( 13.f, FLT_MAX, 0.f, label );
    dl->AddText( g_uiFont, 13.f, ImVec2( ( b0.x + b1.x - text.x ) * 0.5f, b0.y + 5.f ),
                 hot ? Menu::kTextHi : Menu::kText, label );
    y += k_row;
    return clicked;
}

void RowText( ImDrawList* dl, float x, float& y, float w, const char* label, char* buffer, int size )
{
    const ImVec2 f0( x + w - 190.f, y + 3.f );
    const float field_w = ( x + w - 12.f ) - f0.x;

    ImGui::SetCursorScreenPos( f0 );
    ImGui::PushID( label );
    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, ImVec2( 7.f, 4.f ) );
    ImGui::PushStyleVar( ImGuiStyleVar_FrameRounding, 4.f );
    ImGui::PushStyleColor( ImGuiCol_FrameBg, ImGui::ColorConvertU32ToFloat4( Menu::kField ) );
    ImGui::PushStyleColor( ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4( Menu::kText ) );
    ImGui::PushStyleColor( ImGuiCol_Border, ImGui::ColorConvertU32ToFloat4( Menu::kLine ) );
    ImGui::SetNextItemWidth( field_w );
    ImGui::InputText( "##text", buffer, static_cast<std::size_t>( size ) );
    ImGui::PopStyleColor( 3 );
    ImGui::PopStyleVar( 2 );
    ImGui::PopID( );

    dl->AddText( g_uiFont, 14.f, ImVec2( x + 12.f, y ), Menu::kText, label );
    y += k_row;
}

float RowToggleColor( ImDrawList* dl, float x, float y, float w, const char* label, bool& value,
                      ImU32& color, int key )
{
    const float sz = 20.f;
    const ImVec2 sw( x + w - 78.f, y - 1.f );
    const ImVec2 se( sw.x + sz, sw.y + sz );
    const bool open = g_pick.open && g_pick.key == &color;

    ImGui::SetCursorScreenPos( sw );
    ImGui::PushID( key );
    ImGui::PushID( &color );
    const bool clicked = Hit( "##swatch", ImVec2( sz, sz ) );
    const bool swatch_hot = ImGui::IsItemHovered( );
    ImGui::PopID( );
    ImGui::PopID( );

    ImGui::SetCursorScreenPos( ImVec2( x, y ) );
    ImGui::PushID( label );
    ImGui::PushID( &value );
    const bool toggle = Hit( "##toggleswatch", ImVec2( w - 12.f, k_row ) );
    const bool hot = ImGui::IsItemHovered( );
    ImGui::PopID( );
    ImGui::PopID( );

    if ( toggle && !clicked )
        value = !value;

    if ( clicked )
    {
        const bool same = open;
        g_combo.open = false;
        g_pick.open = !same;
        g_pick.key = &color;
        g_pick.color = &color;
        g_pick.anchor = sw;
        g_pick.opened = ImGui::GetFrameCount( );
        const ImVec4 c = ImGui::ColorConvertU32ToFloat4( color );
        ImGui::ColorConvertRGBtoHSV( c.x, c.y, c.z, g_pick.h, g_pick.s, g_pick.v );
        g_pick.a = c.w;
    }

    auto& map = anims( );
    auto found = map.find( &value );
    float& anim = found == map.end( ) ? map.emplace( &value, value ? 1.f : 0.f ).first->second : found->second;
    anim += ( ( value ? 1.f : 0.f ) - anim ) * std::min( 1.f, ImGui::GetIO( ).DeltaTime * 16.f );

    dl->AddText( g_uiFont, 14.f, ImVec2( x + 12.f, y ), hot ? Menu::kTextHi : Menu::kText, label );
    Menu::DrawSwitch( dl, ImVec2( x + w - 46.f, y + 1.f ), anim, hot, 34.f, 18.f );

    if ( ( ( color >> IM_COL32_A_SHIFT ) & 0xFF ) < 255 )
        Menu::DrawChecker( dl, sw, se );
    dl->AddRectFilled( sw, se, color, 4.f );
    if ( swatch_hot )
        dl->AddRectFilled( sw, se, IM_COL32( 255, 255, 255, 28 ), 4.f );
    dl->AddRect( sw, se, ( swatch_hot || open ) ? Menu::kPink : Menu::kLine, 4.f );
    return y + k_row;
}

float RowColor( ImDrawList* dl, float x, float y, float w, const char* label, ImU32& color )
{
    const ImVec2 sw( x + w - 32.f, y - 1.f );
    const float sz = 20.f;
    const ImVec2 se( sw.x + sz, sw.y + sz );
    const bool open = g_pick.open && g_pick.key == &color;

    ImGui::SetCursorScreenPos( sw );
    ImGui::PushID( label );
    ImGui::PushID( &color );
    const bool clicked = Hit( "##swatch", ImVec2( sz, sz ) );
    const bool hot = ImGui::IsItemHovered( );
    ImGui::PopID( );
    ImGui::PopID( );

    if ( clicked )
    {
        const bool same = open;
        g_combo.open = false;
        g_pick.open = !same;
        g_pick.key = &color;
        g_pick.color = &color;
        g_pick.anchor = sw;
        g_pick.opened = ImGui::GetFrameCount( );
        const ImVec4 c = ImGui::ColorConvertU32ToFloat4( color );
        ImGui::ColorConvertRGBtoHSV( c.x, c.y, c.z, g_pick.h, g_pick.s, g_pick.v );
        g_pick.a = c.w;
    }

    dl->AddText( g_uiFont, 14.f, ImVec2( x + 12.f, y ), hot ? Menu::kTextHi : Menu::kText, label );

    if ( ( ( color >> IM_COL32_A_SHIFT ) & 0xFF ) < 255 )
        Menu::DrawChecker( dl, sw, se );
    dl->AddRectFilled( sw, se, color, 4.f );
    if ( hot )
        dl->AddRectFilled( sw, se, IM_COL32( 255, 255, 255, 28 ), 4.f );
    dl->AddRect( sw, se, ( hot || open ) ? Menu::kPink : Menu::kLine, 4.f );
    return y + k_row;
}

void draw_popups( ImDrawList* dl, ImVec2 origin )
{
    depth_scope scope( -1 );
    ImGuiIO& io = ImGui::GetIO( );
    const ImVec2 win0 = origin;
    const ImVec2 win1( origin.x + k_width, origin.y + k_height );

    const float combo_pop = popup_pop( &g_combo, g_combo.open );
    if ( ( g_combo.open || combo_pop > 0.01f ) && g_combo.value && g_combo.names )
    {
        const int fade = fade_mark( dl );
        constexpr int k_max_rows = 9;
        const float row_h = 26.f;
        const float width = 166.f;
        const int rows = g_combo.count < k_max_rows ? g_combo.count : k_max_rows;
        const float height = 8.f + row_h * (float)rows;
        ImVec2 l0( g_combo.anchor.x - 56.f, g_combo.anchor.y + 24.f );

        if ( l0.y + height > win1.y - 6.f )
            l0.y = g_combo.anchor.y - 6.f - height;
        if ( l0.y < win0.y + 6.f )
            l0.y = win0.y + 6.f;
        if ( l0.x < win0.x + 6.f )
            l0.x = win0.x + 6.f;
        if ( l0.x + width > win1.x - 6.f )
            l0.x = win1.x - 6.f - width;

        const float open_h = 8.f + ( height - 8.f ) * ease_out( combo_pop );
        const ImVec2 l1( l0.x + width, l0.y + open_h );
        g_combo.rect0 = l0;
        g_combo.rect1 = l1;
        g_combo.drawn = ImGui::GetFrameCount( );
        const int max_scroll = g_combo.count - rows > 0 ? g_combo.count - rows : 0;

        g_combo.scroll = std::clamp( g_combo.scroll, 0, max_scroll );
        if ( ImGui::IsMouseHoveringRect( l0, l1 ) && io.MouseWheel != 0.f )
        {
            g_combo.scroll -= (int)io.MouseWheel;
            g_combo.scroll = std::clamp( g_combo.scroll, 0, max_scroll );
        }

        dl->AddRectFilled( l0, l1, Menu::kPanelBg, 5.f );
        dl->AddRect( ImVec2( l0.x + 0.5f, l0.y + 0.5f ), ImVec2( l1.x - 0.5f, l1.y - 0.5f ), Menu::kLine, 5.f );

        const bool was_closing = g_popup_closing;
        g_popup_closing = !g_combo.open;
        dl->PushClipRect( l0, l1, true );
        for ( int i = 0; i < rows; ++i )
        {
            const int k = g_combo.scroll + i;
            const ImVec2 r0( l0.x + 4.f, l0.y + 4.f + row_h * (float)i );
            const ImVec2 r1( l1.x - 4.f, r0.y + row_h - 2.f );
            if ( r1.y > l1.y - 1.f )
                break;

            ImGui::SetCursorScreenPos( r0 );
            ImGui::PushID( 2400 + i );
            const bool clicked = Hit( "##item", ImVec2( r1.x - r0.x, r1.y - r0.y ) );
            const bool hot = ImGui::IsItemHovered( );
            ImGui::PopID( );

            if ( hot )
            {
                dl->AddRectFilled( r0, r1, Menu::kHover, 3.f );
            }

            const bool selected = *g_combo.value == k;
            dl->AddText( g_uiFont, 13.f, ImVec2( r0.x + 10.f, r0.y + 4.f ), selected ? Menu::kPink : Menu::kText,
                         g_combo.names[ k ] ? g_combo.names[ k ] : "-" );
            if ( clicked )
            {
                *g_combo.value = k;
                g_combo.open = false;
            }
        }

        dl->PopClipRect( );
        g_popup_closing = was_closing;

        if ( g_combo.open && ImGui::IsMouseClicked( 0 ) && !ImGui::IsMouseHoveringRect( l0, l1 ) &&
             ImGui::GetFrameCount( ) != g_combo.opened )
            g_combo.open = false;

        fade_apply( dl, fade, 0.25f + 0.75f * ease_out( combo_pop ) );
    }

    const float pick_pop = popup_pop( &g_pick, g_pick.open );
    if ( ( g_pick.open || pick_pop > 0.01f ) && g_pick.color )
    {
        const int fade = fade_mark( dl );
        const bool was_closing = g_popup_closing;
        g_popup_closing = !g_pick.open;
        const float width = 170.f;
        const float height = 142.f;
        ImVec2 p0( g_pick.anchor.x - 150.f, g_pick.anchor.y + 26.f );

        if ( p0.y + height > win1.y - 6.f )
            p0.y = g_pick.anchor.y - 26.f - height;
        if ( p0.y < win0.y + 6.f )
            p0.y = win0.y + 6.f;
        if ( p0.x < win0.x + 6.f )
            p0.x = win0.x + 6.f;
        if ( p0.x + width > win1.x - 6.f )
            p0.x = win1.x - 6.f - width;

        p0.y += ( 1.f - ease_out( pick_pop ) ) * 8.f;

        ImVec2 p1( p0.x + width, p0.y + height );
        g_pick.rect0 = p0;
        g_pick.drawn = ImGui::GetFrameCount( );
        g_pick.rect1 = p1;
        const ImVec2 a( p0.x + 8.f, p0.y + 8.f ), b( p1.x - 8.f, p0.y + 94.f );
        const ImVec2 h0( a.x, p0.y + 102.f ), h1( b.x, p0.y + 114.f );
        const ImVec2 t0( a.x, p0.y + 122.f ), t1( b.x, p0.y + 134.f );

        ImGui::SetCursorScreenPos( a );
        ImGui::PushID( 2500 );
        Hit( "##sv", ImVec2( b.x - a.x, b.y - a.y ) );
        const bool sv_hot = ImGui::IsItemHovered( );
        if ( ImGui::IsItemActive( ) )
        {
            g_pick.s = std::clamp( ( io.MousePos.x - a.x ) / ( b.x - a.x ), 0.f, 1.f );
            g_pick.v = 1.f - std::clamp( ( io.MousePos.y - a.y ) / ( b.y - a.y ), 0.f, 1.f );
        }
        ImGui::PopID( );
        (void)sv_hot;

        ImGui::SetCursorScreenPos( h0 );
        ImGui::PushID( 2501 );
        Hit( "##hue", ImVec2( h1.x - h0.x, h1.y - h0.y ) );
        const bool hue_hot = ImGui::IsItemHovered( );
        if ( ImGui::IsItemActive( ) )
            g_pick.h = std::clamp( ( io.MousePos.x - h0.x ) / ( h1.x - h0.x ), 0.f, 1.f );
        ImGui::PopID( );
        (void)hue_hot;

        ImGui::SetCursorScreenPos( t0 );
        ImGui::PushID( 2502 );
        Hit( "##alpha", ImVec2( t1.x - t0.x, t1.y - t0.y ) );
        const bool alpha_hot = ImGui::IsItemHovered( );
        if ( ImGui::IsItemActive( ) )
            g_pick.a = std::clamp( ( io.MousePos.x - t0.x ) / ( t1.x - t0.x ), 0.f, 1.f );
        ImGui::PopID( );
        (void)alpha_hot;

        dl->AddRectFilled( p0, p1, Menu::kPanelBg, 6.f );
        dl->AddRect( p0, p1, Menu::kLine, 6.f );
        dl->AddRectFilledMultiColor( a, b, IM_COL32_WHITE, Menu::HueOf( g_pick.h ), IM_COL32_BLACK, IM_COL32_BLACK );
        Menu::DrawHue( dl, h0, h1 );
        Menu::DrawChecker( dl, t0, t1 );

        float rr = 0.f, gg = 0.f, bb = 0.f;
        ImGui::ColorConvertHSVtoRGB( g_pick.h, g_pick.s, g_pick.v, rr, gg, bb );
        const ImU32 solid = IM_COL32( (int)( rr * 255.f ), (int)( gg * 255.f ), (int)( bb * 255.f ), 255 );
        const ImU32 full = IM_COL32( (int)( rr * 255.f ), (int)( gg * 255.f ), (int)( bb * 255.f ), (int)( g_pick.a * 255.f ) );
        *g_pick.color = full;

        dl->AddRectFilledMultiColor( t0, t1, solid, IM_COL32( 0, 0, 0, 0 ), IM_COL32( 0, 0, 0, 0 ), solid );
        Menu::RoundCorners( dl, h0, h1, 3.f, IM_COL32( 20, 20, 22, 255 ) );
        Menu::RoundCorners( dl, t0, t1, 3.f, IM_COL32( 20, 20, 22, 255 ) );

        const ImVec2 sv( a.x + ( b.x - a.x ) * g_pick.s, a.y + ( b.y - a.y ) * ( 1.f - g_pick.v ) );
        dl->AddCircleFilled( sv, 6.f, solid );
        dl->AddCircle( sv, 6.f, IM_COL32( 255, 255, 255, 255 ), 0, 2.f );

        const ImVec2 hc( h0.x + ( h1.x - h0.x ) * g_pick.h, ( h0.y + h1.y ) * 0.5f );
        dl->AddCircleFilled( hc, 6.f, Menu::HueOf( g_pick.h ) );
        dl->AddCircle( hc, 6.f, IM_COL32( 255, 255, 255, 255 ), 0, 2.f );

        const ImVec2 ac( t0.x + ( t1.x - t0.x ) * g_pick.a, ( t0.y + t1.y ) * 0.5f );
        dl->AddCircleFilled( ac, 6.f, Menu::Fade( solid, g_pick.a ) );
        dl->AddCircle( ac, 6.f, IM_COL32( 255, 255, 255, 255 ), 0, 2.f );

        if ( ImGui::IsMouseClicked( 0 ) && !ImGui::IsMouseHoveringRect( p0, p1 ) &&
             ImGui::GetFrameCount( ) != g_pick.opened )
            g_pick.open = false;

        g_popup_closing = was_closing;
        fade_apply( dl, fade, 0.25f + 0.75f * ease_out( pick_pop ) );
    }

    if ( g_keymode.open && g_keymode.mode )
    {
        constexpr float row_h = 24.f;
        const float width = 104.f;
        const float height = 8.f + row_h * 2.f;
        ImVec2 k0( g_keymode.anchor.x + 8.f, g_keymode.anchor.y + 24.f );
        if ( k0.y + height > win1.y - 6.f )
            k0.y = g_keymode.anchor.y - 6.f - height;
        if ( k0.x + width > win1.x - 6.f )
            k0.x = win1.x - 6.f - width;
        if ( k0.x < win0.x + 6.f )
            k0.x = win0.x + 6.f;

        const ImVec2 k1( k0.x + width, k0.y + height );
        g_keymode.rect0 = k0;
        g_keymode.rect1 = k1;
        g_keymode.drawn = ImGui::GetFrameCount( );

        dl->AddRectFilled( k0, k1, Menu::kPanelBg, 5.f );
        dl->AddRect( ImVec2( k0.x + 0.5f, k0.y + 0.5f ), ImVec2( k1.x - 0.5f, k1.y - 0.5f ), Menu::kLine, 5.f );

        static const char* const mode_names[ 2 ] = { "hold", "toggle" };
        for ( int i = 0; i < 2; ++i )
        {
            const ImVec2 r0( k0.x + 4.f, k0.y + 4.f + row_h * (float)i );
            const ImVec2 r1( k1.x - 4.f, r0.y + row_h - 2.f );

            ImGui::SetCursorScreenPos( r0 );
            ImGui::PushID( 2600 + i );
            const bool picked = Hit( "##mode", ImVec2( r1.x - r0.x, r1.y - r0.y ) );
            const bool held = ImGui::IsItemHovered( );
            ImGui::PopID( );

            if ( held )
                dl->AddRectFilled( r0, r1, Menu::kHover, 3.f );

            const bool on = *g_keymode.mode == i;
            dl->AddText( g_uiFont, 13.f, ImVec2( r0.x + 8.f, r0.y + 3.f ), on ? Menu::kPink : Menu::kText,
                         mode_names[ i ] );

            if ( picked )
            {
                *g_keymode.mode = i;
                g_keymode.open = false;
            }
        }

        if ( g_keymode.open && !ImGui::IsMouseHoveringRect( k0, k1 ) &&
             ( ImGui::IsMouseClicked( 0 ) || ImGui::IsMouseClicked( 1 ) ) &&
             ImGui::GetFrameCount( ) != g_keymode.opened )
            g_keymode.open = false;
    }
}

float CardBox( ImDrawList* dl, float x, float y, float w, float h, const char* title )
{
    dl->AddRectFilled( ImVec2( x, y ), ImVec2( x + w, y + h ), Menu::kCardBg, 4.f );
    dl->AddRect( ImVec2( x + 0.5f, y + 0.5f ), ImVec2( x + w - 0.5f, y + h - 0.5f ), Menu::kLine, 4.f, 0, 1.f );
    dl->AddText( g_uiFont, 13.f, ImVec2( x + 10.f, y + 8.f ), IM_COL32( 236, 236, 242, 255 ), title );
    return y + 46.f;
}

struct column
{
    ImDrawList* dl;
    float x;
    float y;
    float w;

    void card( const char* title, float height )
    {
        y = CardBox( dl, x, y, w, height, title );
    }
    void sw( const char* label, bool& value ) { y = RowSwitch( dl, x, y, w, label, value ); }

    void label( const char* text )
    {
        dl->AddText( g_hdrFont, 10.f, ImVec2( x + 12.f, y + 11.f ), Menu::kDim, text );
        y += k_row;
    }

    void esp( const char* label, bool& value, int key, ImU32* color = nullptr )
    {
        y = RowEsp( dl, x, y, w, label, value, key, color );
    }
    void slider( const char* label, float& value, float lo, float hi, const char* fmt )
    {
        y = RowSlider( dl, x, y, w, label, value, lo, hi, fmt );
    }
    void islider( const char* label, int& value, int lo, int hi )
    {
        float v = static_cast< float >( value );
        y = RowSlider( dl, x, y, w, label, v, static_cast< float >( lo ), static_cast< float >( hi ), "%.0f" );
        value = static_cast< int >( v + 0.5f );
    }
    void combo( const char* label, int& value, const char* const* names, int count )
    {
        y = RowCombo( dl, x, y, w, label, value, names, count );
    }
    void key( const char* label, int& value, int& mode )
    {
        y = RowKey( dl, x, y, w, label, value, mode );
    }
    void togglekey( const char* label, bool& value, int& key, int& mode )
    {
        y = RowToggleKey( dl, x, y, w, label, value, key, mode );
    }
    void color( const char* label, ImU32& value ) { y = RowColor( dl, x, y, w, label, value ); }
    void swcolor( const char* label, bool& value, ImU32& color, int key )
    {
        y = RowToggleColor( dl, x, y, w, label, value, color, key );
    }
    bool button( const char* label ) { return RowButton( dl, x, y, w, label ); }
    void text( const char* label, char* buffer, int size ) { RowText( dl, x, y, w, label, buffer, size ); }
    void gap( float h ) { y += h; }
};

float card_height( int rows, int sliders )
{
    return 46.f + ( rows + sliders ) * k_row + 10.f;
}

void draw_page_tabs( ImDrawList* dl, ImVec2 origin, const char* const* names, int count, int& selected, int id_base );

enum cham_tab : int
{
    cham_tab_enemies = 0,
    cham_tab_allies,
    cham_tab_local,
    cham_tab_count,
};

const char* const k_cham_tab_names[ cham_tab_count ] = { "enemies", "allies", "local" };
int g_cham_tab = cham_tab_enemies;
int g_world_tab = 0;

void draw_layers( column& col, vsp::visuals::cham_target& target, const char* const* names, int materials )
{

    col.card( "layers", card_height( 8, 0 ) );

    col.label( "primary" );
    col.combo( "material", target.primary.material, names, materials );
    col.slider( "opacity", target.primary.opacity, 0.f, 100.f, "%.0f" );
    col.color( "color", target.primary.color );

    col.label( "secondary" );
    const int secondary_material = target.secondary.material;
    const float secondary_opacity = target.secondary.opacity;
    const ImU32 secondary_color = target.secondary.color;
    col.combo( "material", target.secondary.material, names, materials );
    col.slider( "opacity", target.secondary.opacity, 0.f, 100.f, "%.0f" );
    col.color( "color", target.secondary.color );

    if (target.secondary.material != secondary_material || target.secondary.opacity != secondary_opacity ||
        target.secondary.color != secondary_color)
        target.secondary.enabled = true;
}

void draw_chams_page( ImDrawList* dl, ImVec2 origin )
{
    vsp::visuals::settings& s = vsp::visuals::cfg( );

    draw_page_tabs( dl, origin, k_cham_tab_names, cham_tab_count, g_cham_tab, 4200 );

    column left{ dl, origin.x + k_content_x, origin.y + k_header + 42.f, k_col_w };
    column right{ dl, origin.x + k_content_x + k_col_w + k_col_gap, origin.y + k_header + 42.f, k_col_w };

    const int materials = static_cast<int>( vsp::materials::count );
    const char* const* names = vsp::materials::names( );

    if ( g_cham_tab == cham_tab_local )
    {
        left.card( "player", card_height( 3, 0 ) );
        left.sw( "enabled", s.cham_local.enabled );
        left.sw( "overlay", s.cham_local.overlay.enabled );
        left.sw( "glow", s.cham_local.glow );

        left.gap( 12.f );
        left.card( "weapon", card_height( 4, 0 ) );
        left.sw( "enabled", s.cham_weapon.enabled );
        left.combo( "material", s.cham_weapon.primary.material, names, materials );
        left.slider( "opacity", s.cham_weapon.primary.opacity, 0.f, 100.f, "%.0f" );
        left.color( "color", s.cham_weapon.primary.color );

        left.gap( 12.f );
        left.card( "arms", card_height( 4, 0 ) );
        left.sw( "enabled", s.cham_arms.enabled );
        left.combo( "material", s.cham_arms.primary.material, names, materials );
        left.slider( "opacity", s.cham_arms.primary.opacity, 0.f, 100.f, "%.0f" );
        left.color( "color", s.cham_arms.primary.color );

        draw_layers( right, s.cham_local, names, materials );
        return;
    }

    const bool enemies = g_cham_tab == cham_tab_enemies;
    vsp::visuals::cham_target& target = enemies ? s.cham_enemy : s.cham_ally;

    left.card( enemies ? "enemies" : "allies", card_height( enemies ? 6 : 5, 0 ) );
    if ( enemies )
        left.sw( "through walls", s.cham_through_walls );
    left.sw( "enabled", target.enabled );

    left.sw( "ragdolls", s.cham_ragdoll.enabled );
    left.sw( "overlay", target.overlay.enabled );
    left.sw( "glow", target.glow );
    left.sw( "health color", target.health_color );

    draw_layers( right, target, names, materials );
}

enum skin_tab : int
{
    skin_tab_knives = 0,
    skin_tab_guns,
    skin_tab_agents,
    skin_tab_gloves,
    skin_tab_count,
};

const char* const k_skin_tab_names[ skin_tab_count ] = { "knives", "guns", "agents", "gloves" };
int g_skin_tab = skin_tab_guns;

std::vector<const char*>& name_cache( )
{
    static std::vector<const char*> names;
    return names;
}

const char* const k_weapon_photo_labels[ ] = { "AK-47",   "AWP",   "DEAGLE", "FAMAS",  "GALIL",
                                              "GLOCK-18", "M4A1-S", "M4A4",  "SSG 08", "USP-S" };

int photo_index_for_weapon( int weapon )
{
    using namespace vsp::skins::econ;
    const char* cls = weapon_class( weapon );
    if ( !cls || !*cls )
        return -1;
    for ( int p = 0; p < k_weapon_photo_count; ++p )
        if ( std::strcmp( k_weapon_photos[ p ].token, cls ) == 0 )
            return p;
    return -1;
}

struct grid_tile
{
    ImVec2 min;
    ImVec2 max;
    bool clicked;
    bool hot;
};

grid_tile place_tile( float x, float y, float w, int index, int columns, float tile_h, int id )
{
    const float tile_w = ( w - 8.f * (float)( columns - 1 ) ) / (float)columns;
    const int col = index % columns;
    const int row = index / columns;

    grid_tile tile{};
    tile.min = ImVec2( x + (float)col * ( tile_w + 8.f ), y + (float)row * ( tile_h + 8.f ) );
    tile.max = ImVec2( tile.min.x + tile_w, tile.min.y + tile_h );

    ImGui::SetCursorScreenPos( tile.min );
    ImGui::PushID( id );
    tile.clicked = Hit( "##tile", ImVec2( tile_w, tile_h ) );
    tile.hot = ImGui::IsItemHovered( );
    ImGui::PopID( );
    return tile;
}

void draw_page_tabs( ImDrawList* dl, ImVec2 origin, const char* const* names, int count, int& selected, int id_base )
{
    float x = origin.x + k_content_x;
    const float y = origin.y + k_header + 8.f;

    for ( int i = 0; i < count; ++i )
    {
        const char* name = names[ i ];
        const float tab_w = g_uiFont->CalcTextSizeA( 14.f, FLT_MAX, 0.f, name ).x + 26.f;
        const ImVec2 b0( x, y ), b1( x + tab_w, y + 24.f );

        ImGui::SetCursorScreenPos( b0 );
        ImGui::PushID( id_base + i );
        const bool clicked = Hit( "##subtab", ImVec2( tab_w, 24.f ) );
        const bool hot = ImGui::IsItemHovered( );
        ImGui::PopID( );

        if ( clicked )
            selected = i;

        const bool on = selected == i;
        dl->AddRectFilled( b0, b1, on ? Menu::kPink : Menu::kField, 4.f );
        dl->AddRect( b0, b1, on ? Menu::kPink : Menu::kLine, 4.f );
        dl->AddText( g_uiFont, 14.f, ImVec2( b0.x + 13.f, b0.y + 4.f ),
                     on ? IM_COL32( 46, 12, 26, 255 ) : ( hot ? Menu::kTextHi : Menu::kText ), name );
        x += tab_w + 6.f;
    }
}

void draw_skin_tabs( ImDrawList* dl, ImVec2 origin )
{
    draw_page_tabs( dl, origin, k_skin_tab_names, skin_tab_count, g_skin_tab, 4000 );
}

float g_grid_scroll = 0.f;
float g_paint_scroll = 0.f;

float scroll_body( float& scroll, ImVec2 b0, float w, float h, int rows, int visible )
{
    if ( ImGui::IsMouseHoveringRect( b0, ImVec2( b0.x + w, b0.y + h ) ) )
    {
        const float wheel = ImGui::GetIO( ).MouseWheel;
        if ( wheel != 0.f )
            scroll -= wheel;
    }
    scroll = std::clamp( scroll, 0.f, std::max( 0.f, (float)( rows - visible ) ) );
    return scroll;
}

const char* cached_name( int index )
{
    const auto& cache = name_cache( );
    if ( index < 0 || index >= (int)cache.size( ) )
        return "-";
    return cache[ (std::size_t)index ];
}

void fill_names( int count, const char*( *get_name )( int ) )
{
    auto& cache = name_cache( );
    cache.clear( );
    for ( int i = 0; i < count; ++i )
        cache.push_back( get_name( i ) );
}

void draw_paint_list( ImDrawList* dl, column& col, int count, int selected, int* choice, int id_base )
{
    const float row_h = 26.f;
    const int visible = 7;
    const float body_h = (float)visible * row_h;
    col.card( "paints", body_h + 46.f + 8.f );
    const float top = col.y;

    const float offset =
        scroll_body( g_paint_scroll, ImVec2( col.x + 8.f, top ), col.w - 16.f, body_h, count, visible );
    const float shift = offset * row_h;

    dl->PushClipRect( ImVec2( col.x + 8.f, top - 2.f ), ImVec2( col.x + col.w - 8.f, top + body_h + 2.f ), true );
    for ( int i = 0; i < count; ++i )
    {
        if ( (float)i < offset - 1.f || (float)i > offset + (float)visible )
            continue;

        const float y = top + (float)i * row_h - shift;
        const ImVec2 b0( col.x + 10.f, y ), b1( col.x + col.w - 12.f, y + row_h - 2.f );

        ImGui::SetCursorScreenPos( b0 );
        ImGui::PushID( id_base + i );
        const bool clicked = Hit( "##paint", ImVec2( b1.x - b0.x, b1.y - b0.y ) );
        const bool hot = ImGui::IsItemHovered( );
        ImGui::PopID( );

        const bool on = i == selected;
        dl->AddRectFilled( b0, b1, on ? IM_COL32( 255, 139, 179, 38 ) : Menu::kField, 4.f );
        dl->AddRect( b0, b1, on ? Menu::kPink : ( hot ? IM_COL32( 255, 255, 255, 90 ) : Menu::kLine ), 4.f );
        dl->AddText( g_hdrFont, 11.f, ImVec2( b0.x + 8.f, b0.y + 6.f ), on ? Menu::kPink : Menu::kText,
                     cached_name( i ) );

        if ( clicked )
            *choice = i;
    }
    dl->PopClipRect( );

    if ( count == 0 )
        dl->AddText( g_hdrFont, 11.f, ImVec2( col.x + 12.f, top ), Menu::kDim, "no finishes" );

    if ( count > visible )
    {
        const float track_x = col.x + col.w - 7.f;
        const float track_h = body_h - 4.f;
        const float frac = (float)visible / (float)count;
        const float bar_h = std::max( 18.f, track_h * frac );
        const float bar_y = top + ( track_h - bar_h ) * ( offset / (float)( count - visible ) );
        dl->AddRectFilled( ImVec2( track_x, top ), ImVec2( track_x + 2.f, top + track_h ),
                           IM_COL32( 255, 255, 255, 18 ), 1.f );
        dl->AddRectFilled( ImVec2( track_x, bar_y ), ImVec2( track_x + 2.f, bar_y + bar_h ), Menu::kPink, 1.f );
    }

    col.y = top + body_h + 8.f;
}

void draw_weapon_grid( ImDrawList* dl, column& left, const std::vector<int>& weapons, int selected,
                       int* choice )
{
    const int columns = 3;
    const int visible = 5;
    const float tile_h = 82.f;
    const float pitch = tile_h + 8.f;
    const float body_h = (float)visible * pitch - 8.f;
    const int tiles = (int)weapons.size( );
    const int rows = ( tiles + columns - 1 ) / columns;

    left.card( "weapons", body_h + 46.f + 10.f );
    const float top = left.y;

    static float s_pop = 1.f;
    approach( s_pop, 1.f, 9.f );

    const float offset =
        scroll_body( g_grid_scroll, ImVec2( left.x + 8.f, top ), left.w - 16.f, body_h, rows, visible );
    const float shift = offset * pitch;

    dl->PushClipRect( ImVec2( left.x + 8.f, top - 2.f ), ImVec2( left.x + left.w - 8.f, top + body_h + 2.f ), true );
    for ( int i = 0; i < tiles; ++i )
    {
        const int row = i / columns;
        if ( (float)row < offset - 1.f || (float)row > offset + (float)visible )
            continue;

        const int weapon = weapons[ (std::size_t)i ];
        const int photo = weapon >= 0 ? photo_index_for_weapon( weapon ) : i;
        const grid_tile tile = place_tile( left.x + 12.f, top - shift, left.w - 24.f, i, columns, tile_h, 4100 + i );
        const bool on = weapon >= 0 && weapon == selected;

        dl->AddRectFilled( tile.min, tile.max, on ? IM_COL32( 255, 139, 179, 38 ) : Menu::kField, 4.f );
        {
            const float x0 = tile.min.x + 4.f, x1 = tile.max.x - 4.f;
            const ImVec2 t0( x0, tile.min.y + 4.f ), t1( x1, x0 == x1 ? 0.f : tile.min.y + 4.f + ( x1 - x0 ) * 0.75f );

            ImTextureID texture = 0;
            if ( photo >= 0 && photo < k_weapon_photo_count )
                texture = weapon_photo_texture( photo );
            if ( !texture && weapon >= 0 )
                texture = finish_thumb( 0, weapon, 0 );

            if ( texture )
                dl->AddImage( texture, t0, t1 );
        }
        dl->AddRect( tile.min, tile.max,
                     on ? Menu::kPink : ( tile.hot ? IM_COL32( 255, 255, 255, 90 ) : Menu::kLine ), 4.f );

        char label[ 28 ];
        if ( weapon >= 0 )
            std::snprintf( label, sizeof( label ), "%s", vsp::skins::econ::weapon_name( weapon ) );
        else
            std::snprintf( label, sizeof( label ), "%s", k_weapon_photo_labels[ photo ] );

        dl->PushClipRect( ImVec2( tile.min.x + 4.f, tile.min.y + 64.f ),
                          ImVec2( tile.max.x - 4.f, tile.max.y ), true );
        dl->AddText( g_hdrFont, 10.f, ImVec2( tile.min.x + 6.f, tile.min.y + 66.f ),
                     on ? Menu::kPink : Menu::kDim, label );
        dl->PopClipRect( );

        if ( on && s_pop < 0.999f )
        {
            const float grow = ease_out( s_pop ) * 6.f;
            dl->AddRect( ImVec2( tile.min.x - grow, tile.min.y - grow ),
                         ImVec2( tile.max.x + grow, tile.max.y + grow ),
                         with_alpha( Menu::kPink, 1.f - s_pop ), 4.f + grow, 0, 1.5f );
        }

        if ( tile.clicked && weapon >= 0 )
        {
            *choice = weapon;
            s_pop = 0.f;
        }
    }
    dl->PopClipRect( );

    left.y = top + body_h + 10.f;
}

void draw_name_grid( ImDrawList* dl, column& left, const char* title, int count, int selected, int* choice,
                     const char*( *get_name )( int ), int id_base, int category,
                     const std::vector<int>* map = nullptr )
{
    const int columns = 2;
    const int visible = 8;
    const float tile_h = 46.f;
    const float pitch = tile_h + 8.f;
    const float body_h = (float)visible * pitch - 8.f;
    const int rows = ( count + columns - 1 ) / columns;

    left.card( title, body_h + 46.f + 10.f );
    const float top = left.y;

    const float offset = scroll_body( g_grid_scroll, ImVec2( left.x + 8.f, top ), left.w - 16.f, body_h, rows,
                                      visible );
    const float shift = offset * pitch;

    dl->PushClipRect( ImVec2( left.x + 8.f, top - 2.f ), ImVec2( left.x + left.w - 8.f, top + body_h + 2.f ), true );
    for ( int i = 0; i < count; ++i )
    {
        const int row = i / columns;
        if ( (float)row < offset - 1.f || (float)row > offset + (float)visible )
            continue;

        const int entry = map ? ( *map )[ (std::size_t)i ] : i;

        const grid_tile tile = place_tile( left.x + 12.f, top - shift, left.w - 24.f, i, columns, tile_h, id_base + i );
        const bool on = selected == entry;

        dl->AddRectFilled( tile.min, tile.max, on ? IM_COL32( 255, 139, 179, 38 ) : Menu::kField, 4.f );

        float label_x = tile.min.x + 8.f;
        if ( category >= 0 )
        {
            const ImVec2 t0( tile.min.x + 4.f, tile.min.y + 4.f ), t1( t0.x + 50.f, tile.max.y - 4.f );
            const ImTextureID texture = category == 3 ? agent_thumb( entry ) : finish_thumb( category, entry, 0 );
            if ( texture )
                dl->AddImage( texture, t0, t1 );
            else
                dl->AddRectFilled( t0, t1, IM_COL32( 255, 255, 255, 10 ), 3.f );
            label_x = t1.x + 8.f;
        }

        dl->AddRect( tile.min, tile.max,
                     on ? Menu::kPink : ( tile.hot ? IM_COL32( 255, 255, 255, 90 ) : Menu::kLine ), 4.f );

        dl->PushClipRect( ImVec2( label_x - 2.f, tile.min.y ), ImVec2( tile.max.x - 4.f, tile.max.y ), true );
        dl->AddText( g_hdrFont, 11.f, ImVec2( label_x, tile.min.y + 15.f ),
                     on ? Menu::kTextHi : Menu::kText, get_name( entry ) );
        dl->PopClipRect( );

        if ( tile.clicked )
            *choice = entry;
    }
    dl->PopClipRect( );

    if ( count == 0 )
        dl->AddText( g_hdrFont, 11.f, ImVec2( left.x + 12.f, top ), Menu::kDim, "waiting for the item table" );

    left.y = top + body_h + 10.f;
}

int slot_for_kit( int category, int item, int count, int kit )
{
    if ( kit <= 0 )
        return 0;
    for ( int i = 0; i < count; ++i )
    {
        if ( vsp::skins::econ::skin_kit( category, item, i ) == kit )
            return i + 1;
    }
    return 0;
}

int draw_finish_grid( ImDrawList* dl, column& col, int category, int item, int count, int selected,
                      int id_base )
{
    const int columns = 2;
    const int visible = 3;
    const float tile_w = ( col.w - 24.f - 8.f ) / 2.f;
    const float image_h = tile_w * 0.75f;
    const float tile_h = image_h + 18.f;
    const float pitch = tile_h + 8.f;
    const float body_h = (float)visible * pitch - 8.f;
    const int rows = ( count + columns - 1 ) / columns;

    col.card( "paints", body_h + 46.f + 8.f );
    const float top = col.y;

    const float offset =
        scroll_body( g_paint_scroll, ImVec2( col.x + 8.f, top ), col.w - 16.f, body_h, rows, visible );
    const float shift = offset * pitch;

    int pick = selected;

    static float s_pop = 1.f;
    approach( s_pop, 1.f, 9.f );

    dl->PushClipRect( ImVec2( col.x + 8.f, top - 2.f ), ImVec2( col.x + col.w - 8.f, top + body_h + 2.f ), true );
    for ( int i = 0; i < count; ++i )
    {
        const int row = i / columns;
        if ( (float)row < offset - 1.f || (float)row > offset + (float)visible )
            continue;

        const int column_index = i % columns;
        const ImVec2 b0( col.x + 12.f + (float)column_index * ( tile_w + 8.f ), top + (float)row * pitch - shift );
        const ImVec2 b1( b0.x + tile_w, b0.y + tile_h );

        ImGui::SetCursorScreenPos( b0 );
        ImGui::PushID( id_base + i );
        const bool clicked = Hit( "##finish", ImVec2( tile_w, tile_h ) );
        const bool hot = ImGui::IsItemHovered( );
        ImGui::PopID( );

        const int slot = i - 1;
        const bool on = i == selected;
        dl->AddRectFilled( b0, b1, on ? IM_COL32( 255, 139, 179, 38 ) : Menu::kField, 4.f );

        const ImVec2 i0( b0.x + 3.f, b0.y + 3.f );
        const ImVec2 i1( b0.x + tile_w - 3.f, b0.y + 3.f + image_h - 6.f );
        if ( slot >= 0 )
        {
            if ( const ImTextureID texture = finish_thumb( category, item, slot ) )
                dl->AddImage( texture, i0, i1 );
            else
                dl->AddRectFilled( i0, i1, IM_COL32( 255, 255, 255, 10 ), 3.f );
        }
        else
        {
            dl->AddRectFilled( i0, i1, IM_COL32( 255, 255, 255, 6 ), 3.f );
            if ( g_hdrFont )
                dl->AddText( g_hdrFont, 10.f, ImVec2( i0.x + 6.f, ( i0.y + i1.y ) * 0.5f - 6.f ),
                             Menu::kDim, "base" );
        }

        dl->AddRect( b0, b1, on ? Menu::kPink : ( hot ? IM_COL32( 255, 255, 255, 90 ) : Menu::kLine ), 4.f );
        dl->AddText( g_hdrFont, 9.f, ImVec2( b0.x + 4.f, b1.y - 14.f ), on ? Menu::kPink : Menu::kDim,
                     slot < 0 ? "default" : vsp::skins::econ::skin_name( category, item, slot ) );

        if ( on && s_pop < 0.999f )
        {
            const float grow = ease_out( s_pop ) * 6.f;
            dl->AddRect( ImVec2( b0.x - grow, b0.y - grow ), ImVec2( b1.x + grow, b1.y + grow ),
                         with_alpha( Menu::kPink, 1.f - s_pop ), 4.f + grow, 0, 1.5f );
        }

        if ( clicked )
        {
            pick = i;
            s_pop = 0.f;
        }
    }
    dl->PopClipRect( );

    if ( count == 0 )
        dl->AddText( g_hdrFont, 11.f, ImVec2( col.x + 12.f, top ), Menu::kDim, "no finishes" );

    col.y = top + body_h + 8.f;
    return pick;
}

void draw_skins_page( ImDrawList* dl, ImVec2 origin )
{
    using namespace vsp::skins::econ;
    vsp::skins::settings& scfg = vsp::skins::cfg( );
    vsp::skins::loadout& skin = scfg.edit( );

    draw_skin_tabs( dl, origin );

    static const char* const k_side_names[ ] = { "terrorist", "counter-terrorist" };
    RowCombo( dl, origin.x + k_content_x + k_content_w - 268.f, origin.y + k_header + 12.f, 268.f, "loadout",
              scfg.side, k_side_names, 2 );

    const float left_w = 330.f;
    const float right_w = k_content_w - left_w - k_col_gap;

    column left{ dl, origin.x + k_content_x, origin.y + k_header + 42.f, left_w };
    column right{ dl, origin.x + k_content_x + left_w + k_col_gap, origin.y + k_header + 42.f, right_w };

    const int picked = g_skin_tab == skin_tab_knives   ? skin.knife
                       : g_skin_tab == skin_tab_gloves ? skin.glove
                       : g_skin_tab == skin_tab_agents ? skin.agent
                                                       : skin.weapon;
    static int last_pick = -1;
    const int pick_key = scfg.side * 10000000 + g_skin_tab * 100000 + picked;
    if ( pick_key != last_pick )
    {
        last_pick = pick_key;
        g_paint_scroll = 0.f;
        g_grid_scroll = 0.f;
    }

    if ( g_skin_tab == skin_tab_guns )
    {

        std::vector<int> guns;
        const int weapons = weapon_count( );
        if ( weapons > 0 )
        {
            guns.reserve( (std::size_t)weapons );
            for ( int i = 0; i < weapons; ++i )
                guns.push_back( i );
        }
        else
        {
            for ( int p = 0; p < k_weapon_photo_count; ++p )
                guns.push_back( -1 );
        }

        int pick = skin.weapon;
        draw_weapon_grid( dl, left, guns, skin.weapon, &pick );
        if ( pick >= 0 && pick < vsp::skins::k_item_slots )
            skin.weapon = pick;

        const int previews = vsp::skins::econ::skin_count( 0, skin.weapon );
        int kit = skin.weapon_kits[ skin.weapon ];
        int paint = kit > 0 && previews > 0 ? slot_for_kit( 0, skin.weapon, previews, kit ) : 0;

        if ( previews > 0 )
        {
            if ( paint < 0 || paint > previews )
                paint = 0;
            paint = draw_finish_grid( dl, right, 0, skin.weapon, previews + 1, paint, 4400 );
            kit = paint == 0 ? 0 : vsp::skins::econ::skin_kit( 0, skin.weapon, paint - 1 );
        }
        else
        {
            const int paints = paint_count( skin.weapon );
            auto& cache = name_cache( );
            cache.clear( );
            cache.push_back( "default" );
            for ( int i = 0; i < paints; ++i )
                cache.push_back( paint_name( skin.weapon, i ) );
            if ( kit > 0 )
            {
                paint = 0;
                for ( int i = 0; i < paints; ++i )
                {
                    if ( paint_id( skin.weapon, i ) == kit )
                    {
                        paint = i + 1;
                        break;
                    }
                }
            }
            if ( paint < 0 || paint > paints )
                paint = 0;
            draw_paint_list( dl, right, paints + 1, paint, &paint, 4400 );
            kit = paint == 0 ? 0 : paint_id( skin.weapon, paint - 1 );
        }

        skin.weapon_kits[ skin.weapon ] = kit;

        right.gap( 12.f );
        right.card( "options", card_height( 3, 0 ) );
        right.slider( "wear", skin.wear, 0.f, 1.f, "%.2f" );
        right.islider( "seed", skin.seed, 0, 1000 );
        right.islider( "stat trak", skin.stattrak, 0, 9999 );
        return;
    }

    if ( g_skin_tab == skin_tab_knives )
    {
        const int count = knife_count( );
        int pick = skin.knife;
        draw_name_grid( dl, left, "knives", count, skin.knife, &pick, &knife_name, 4300, 1 );
        if ( pick >= 0 && pick < vsp::skins::k_item_slots )
            skin.knife = pick;

        const int previews = vsp::skins::econ::skin_count( 1, skin.knife );
        int kit = skin.knife_kits[ skin.knife ];
        int paint = kit > 0 && previews > 0 ? slot_for_kit( 1, skin.knife, previews, kit ) : 0;

        if ( previews > 0 )
        {
            if ( paint < 0 || paint > previews )
                paint = 0;
            paint = draw_finish_grid( dl, right, 1, skin.knife, previews + 1, paint, 4500 );
            kit = paint == 0 ? 0 : vsp::skins::econ::skin_kit( 1, skin.knife, paint - 1 );
        }
        else
        {
            const int paints = knife_paint_count( skin.knife );
            auto& cache = name_cache( );
            cache.clear( );
            cache.push_back( "default" );
            for ( int i = 0; i < paints; ++i )
                cache.push_back( knife_paint_name( skin.knife, i ) );
            if ( kit > 0 )
            {
                paint = 0;
                for ( int i = 0; i < paints; ++i )
                {
                    if ( knife_paint_id( skin.knife, i ) == kit )
                    {
                        paint = i + 1;
                        break;
                    }
                }
            }
            if ( paint < 0 || paint > paints )
                paint = 0;
            draw_paint_list( dl, right, paints + 1, paint, &paint, 4500 );
            kit = paint == 0 ? 0 : knife_paint_id( skin.knife, paint - 1 );
        }

        skin.knife_kits[ skin.knife ] = kit;
        return;
    }

    if ( g_skin_tab == skin_tab_gloves )
    {
        const int count = glove_count( );
        int pick = skin.glove;
        draw_name_grid( dl, left, "gloves", count, skin.glove, &pick, &glove_name, 4700, 2 );
        if ( pick >= 0 && pick < vsp::skins::k_item_slots )
            skin.glove = pick;

        const int previews = vsp::skins::econ::skin_count( 2, skin.glove );
        int kit = skin.glove_kits[ skin.glove ];
        int paint = kit > 0 && previews > 0 ? slot_for_kit( 2, skin.glove, previews, kit ) : 0;

        if ( previews > 0 )
        {
            if ( paint < 0 || paint > previews )
                paint = 0;
            paint = draw_finish_grid( dl, right, 2, skin.glove, previews + 1, paint, 4900 );
            kit = paint == 0 ? 0 : vsp::skins::econ::skin_kit( 2, skin.glove, paint - 1 );
        }
        else
        {
            const int paints = glove_kit_count( skin.glove );
            auto& cache = name_cache( );
            cache.clear( );
            cache.push_back( "default" );
            for ( int i = 0; i < paints; ++i )
                cache.push_back( glove_kit_name( skin.glove, i ) );
            if ( kit > 0 )
            {
                paint = 0;
                for ( int i = 0; i < paints; ++i )
                {
                    if ( glove_kit_id( skin.glove, i ) == kit )
                    {
                        paint = i + 1;
                        break;
                    }
                }
            }
            if ( paint < 0 || paint > paints )
                paint = 0;
            draw_paint_list( dl, right, paints + 1, paint, &paint, 4900 );
            kit = paint == 0 ? 0 : glove_kit_id( skin.glove, paint - 1 );
        }

        skin.glove_kits[ skin.glove ] = kit;
        return;
    }

    static std::vector<int> side_agents;
    side_agents.clear( );
    const int agents = agent_count( );
    for ( int i = 0; i < agents; ++i )
    {
        const int team = agent_team( i );
        if ( team < 0 || team == scfg.side )
            side_agents.push_back( i );
    }
    if ( side_agents.empty( ) )
    {
        for ( int i = 0; i < agents; ++i )
            side_agents.push_back( i );
    }

    bool known = false;
    for ( const int i : side_agents )
    {
        if ( i == skin.agent )
        {
            known = true;
            break;
        }
    }
    if ( !known && !side_agents.empty( ) )
        skin.agent = side_agents.front( );

    int pick = skin.agent;
    draw_name_grid( dl, left, "agents", (int)side_agents.size( ), skin.agent, &pick, &agent_name, 6000, 3,
                    &side_agents );
    if ( pick != skin.agent )
    {
        skin.agent = pick;
        skin.agent_enabled = true;
    }
}

int esp_popup_rows( int key )
{
    switch ( key )
    {
    case 1: return 3;
    case 2: return 2;
    case 3: return 6;
    case 4: return 6;
    case 6: return 8;
    case 11: return 3;
    case 12: return 3;
    case 13: return 3;
    case 30: return 7;
    default: return 0;
    }
}

const char* esp_popup_title( int key )
{
    switch ( key )
    {
    case 1: return "box";
    case 2: return "skeleton";
    case 3: return "health";
    case 4: return "armor";
    case 5: return "name";
    case 6: return "flags";
    case 11: return "bomb chams";
    case 12: return "weapon chams";
    case 13: return "grenade chams";
    case 8: return "spectators";
    default: return "";
    }
}

void draw_esp_popup( ImDrawList* dl, ImVec2 origin )
{
    if ( g_esp.key == 0 )
        return;

    const float esp_pop = popup_pop( &g_esp, g_esp.open );
    if ( !g_esp.open && esp_pop <= 0.01f )
        return;

    const int fade = fade_mark( dl );

    if ( g_esp.opened == ImGui::GetFrameCount( ) )
    {
        g_combo.open = false;
        g_pick.open = false;
    }

    vsp::visuals::settings& s = vsp::visuals::cfg( );

    const ImVec2 win0 = origin;
    const ImVec2 win1( origin.x + k_width, origin.y + k_height );

    const float width = 220.f;
    const int rows = esp_popup_rows( g_esp.key );
    const float height = 38.f + (float)rows * k_row + 8.f;

    ImVec2 p0( g_esp.anchor.x + 12.f, g_esp.anchor.y + 22.f );

    p0.y += ( 1.f - ease_out( esp_pop ) ) * 8.f;
    p0.x += ( 1.f - ease_out( esp_pop ) ) * 6.f;
    if ( p0.x + width > win1.x - 6.f )
        p0.x = g_esp.anchor.x - width - 8.f;
    if ( p0.y + height > win1.y - 6.f )
        p0.y = g_esp.anchor.y - 16.f - height;
    if ( p0.y < win0.y + 6.f )
        p0.y = win0.y + 6.f;
    if ( p0.x < win0.x + 6.f )
        p0.x = win0.x + 6.f;

    const float esp_ease = ease_out( esp_pop );
    const ImVec2 p1( p0.x + width, p0.y + 8.f + ( height - 8.f ) * esp_ease );
    dl->AddRectFilled( p0, p1, Menu::kPanelBg, 5.f );
    dl->AddRect( ImVec2( p0.x + 0.5f, p0.y + 0.5f ), ImVec2( p1.x - 0.5f, p1.y - 0.5f ), Menu::kLine, 5.f );
    dl->AddText( g_uiFont, 13.f, ImVec2( p0.x + 12.f, p0.y + 9.f ), Menu::kTextHi, esp_popup_title( g_esp.key ) );
    dl->AddLine( ImVec2( p0.x + 8.f, p0.y + 30.f ), ImVec2( p1.x - 8.f, p0.y + 30.f ), Menu::kLine );

    g_esp.rect0 = p0;
    g_esp.rect1 = p1;
    g_esp.drawn = ImGui::GetFrameCount( );
    depth_scope scope( 0 );

    const bool esp_was_closing = g_popup_closing;
    g_popup_closing = !g_esp.open;
    dl->PushClipRect( p0, p1, true );

    column box{ dl, p0.x + 12.f, p0.y + 36.f, width - 24.f };
    static const char* const box_styles[ ] = { "bounding box", "cornered" };
    const int materials = static_cast<int>( vsp::materials::count );
    const char* const* material_names = vsp::materials::names( );

    switch ( g_esp.key )
    {
    case 1:
        box.sw( "outline", s.box_outline );
        box.slider( "thickness", s.box_thickness, 1.f, 4.f, "%.1f" );
        box.combo( "style", s.boxstyle, box_styles, 2 );
        break;
    case 2:
        box.sw( "joints", s.skeleton_joints );
        box.slider( "thickness", s.skeleton_thickness, 1.f, 4.f, "%.1f" );
        break;
    case 3:
        box.sw( "gradient", s.health_gradient );
        box.slider( "thickness", s.health_thickness, 1.f, 8.f, "%.0f" );
        box.sw( "text", s.health_text );
        box.sw( "smooth", s.health_smooth );
        box.color( "color", s.colorhealth );
        box.color( "color 2", s.colorhealth2 );
        break;
    case 4:
        box.sw( "gradient", s.armor_gradient );
        box.slider( "thickness", s.armor_thickness, 1.f, 8.f, "%.0f" );
        box.sw( "text", s.armor_text );
        box.sw( "smooth", s.armor_smooth );
        box.color( "color", s.colorarmor );
        box.color( "color 2", s.colorarmor2 );
        break;
    case 6:
        box.sw( "money", s.flag.money );
        box.sw( "c4", s.flag.c4 );
        box.sw( "c4 carrier", s.flag.c4holder );
        box.sw( "scoped", s.flag.scoped );
        box.sw( "flashed", s.flag.flashed );
        box.sw( "helmet", s.flag.helmet );
        box.sw( "defuse kit", s.flag.kit );
        box.sw( "defusing", s.flag.defusing );
        break;
    case 11:
    case 12:
    case 13:
    {
        vsp::visuals::cham_layer& layer =
            g_esp.key == 11 ? s.cham_c4 : ( g_esp.key == 12 ? s.cham_weapon_drop : s.cham_grenade );
        box.combo( "material", layer.material, material_names, materials );
        box.slider( "opacity", layer.opacity, 0.f, 100.f, "%.0f" );
        box.color( "color", layer.color );
        break;
    }
    default:
        break;
    }

    const ImVec2 trigger0 = g_esp.trigger1.x > g_esp.trigger0.x
                                ? g_esp.trigger0
                                : ImVec2( g_esp.anchor.x - 13.f, g_esp.anchor.y - 9.f );
    const ImVec2 trigger1 = g_esp.trigger1.x > g_esp.trigger0.x
                                ? g_esp.trigger1
                                : ImVec2( g_esp.anchor.x + 13.f, g_esp.anchor.y + 13.f );
    const ImVec2 mouse = ImGui::GetIO( ).MousePos;

    if ( ImGui::IsMouseClicked( 0 ) && !in_rect( mouse, trigger0, trigger1 ) &&
         !g_pick.open && !g_combo.open && !ImGui::IsMouseHoveringRect( p0, p1 ) &&
         ImGui::GetFrameCount( ) != g_esp.opened )
        g_esp.open = false;

    dl->PopClipRect( );
    g_popup_closing = esp_was_closing;
    fade_apply( dl, fade, 0.25f + 0.75f * esp_ease );
}

float g_config_scroll = 0.f;

void draw_config_page( ImDrawList* dl, ImVec2 origin )
{
    using namespace vsp::config;

    static std::vector<std::string> items;
    static bool refresh = true;
    static int selected = -1;
    static char name[ 48 ] = {};
    static std::string autoload_name;

    if ( refresh )
    {
        items = list( );
        autoload_name = autoload( );
        refresh = false;
        if ( selected >= (int)items.size( ) )
            selected = (int)items.size( ) - 1;
    }

    column left{ dl, origin.x + k_content_x, origin.y + k_header + 10.f, k_col_w };
    column right{ dl, origin.x + k_content_x + k_col_w + k_col_gap, origin.y + k_header + 10.f, k_col_w };

    const int visible = 9;
    const float row_h = 28.f;
    const float pitch = row_h + 6.f;
    const float body_h = (float)visible * pitch - 6.f;
    const int count = (int)items.size( );

    left.card( "configs", body_h + 46.f + 10.f );
    const float top = left.y;
    const float offset = scroll_body( g_config_scroll, ImVec2( left.x + 8.f, top ), left.w - 16.f, body_h,
                                      count, visible );
    const float shift = offset * pitch;

    dl->PushClipRect( ImVec2( left.x + 8.f, top - 2.f ), ImVec2( left.x + left.w - 8.f, top + body_h + 2.f ),
                      true );
    for ( int i = 0; i < count; ++i )
    {
        if ( (float)i < offset - 1.f || (float)i > offset + (float)visible )
            continue;

        const ImVec2 b0( left.x + 12.f, top + (float)i * pitch - shift );
        const ImVec2 b1( b0.x + left.w - 24.f, b0.y + row_h );
        const bool on = i == selected;

        ImGui::SetCursorScreenPos( b0 );
        ImGui::PushID( 8100 + i );
        const bool clicked = Hit( "##config", ImVec2( left.w - 24.f, row_h ) );
        const bool hot = ImGui::IsItemHovered( );
        ImGui::PopID( );

        dl->AddRectFilled( b0, b1, on ? IM_COL32( 255, 139, 179, 38 ) : Menu::kField, 4.f );
        dl->AddRect( b0, b1, on ? Menu::kPink : ( hot ? IM_COL32( 255, 255, 255, 90 ) : Menu::kLine ), 4.f );
        dl->AddText( g_uiFont, 13.f, ImVec2( b0.x + 8.f, b0.y + 6.f ), on ? Menu::kTextHi : Menu::kText,
                     items[ (std::size_t)i ].c_str( ) );
        if ( autoload_name == items[ (std::size_t)i ] )
            dl->AddCircleFilled( ImVec2( b1.x - 10.f, b0.y + row_h * 0.5f ), 3.f, Menu::kPink );

        if ( clicked )
        {
            selected = i;
            std::snprintf( name, sizeof( name ), "%s", items[ (std::size_t)i ].c_str( ) );
        }
    }
    dl->PopClipRect( );

    if ( count == 0 )
        dl->AddText( g_hdrFont, 11.f, ImVec2( left.x + 12.f, top ), Menu::kDim, "no configs saved yet" );

    left.y = top + body_h + 10.f;

    const std::string picked =
        selected >= 0 && selected < count ? items[ (std::size_t)selected ] : std::string( );

    right.card( "config", card_height( 6, 0 ) );
    right.text( "name", name, (int)sizeof( name ) );

    if ( right.button( "save" ) )
    {
        if ( save( name ) )
        {
            selected = -1;
            refresh = true;
        }
    }

    if ( right.button( "load" ) && !picked.empty( ) )
        load( picked );

    if ( right.button( "rename" ) && !picked.empty( ) )
    {
        if ( rename( picked, name ) )
        {
            selected = -1;
            refresh = true;
        }
    }

    if ( right.button( "delete" ) && !picked.empty( ) )
    {
        if ( erase( picked ) )
        {
            selected = -1;
            refresh = true;
        }
    }

    bool is_autoload = !picked.empty( ) && autoload_name == picked;
    const bool was_autoload = is_autoload;
    right.sw( "autoload", is_autoload );
    if ( is_autoload != was_autoload && !picked.empty( ) )
    {
        set_autoload( is_autoload ? picked : std::string( ) );
        refresh = true;
    }

    if ( !picked.empty( ) )
    {
        const std::string line = "selected: " + picked;
        dl->AddText( g_hdrFont, 10.f, ImVec2( right.x + 12.f, right.y + 6.f ), Menu::kDim, line.c_str( ) );
    }
}

void draw_page( ImDrawList* dl, ImVec2 origin )
{
    vsp::combat::settings& c = vsp::combat::cfg( );
    vsp::visuals::settings& s = vsp::visuals::cfg( );

    static const char* const box_styles[ ] = { "bounding box", "cornered" };
    static const char* const text_faces[ ] = { "inter", "actay wide", "minecraft" };
    const char* const* parts = vsp::combat::part_names( );
    const int part_count = vsp::combat::part_count( );

    const float top = origin.y + 70.f;
    column left{ dl, origin.x + k_content_x, top, k_col_w };
    column right{ dl, origin.x + k_content_x + k_col_w + k_col_gap, top, k_col_w };

    switch ( g_page )
    {
    case page_aimbot:
    {
        left.card( "aimbot", card_height( 4, 3 ) );
        left.sw( "enabled", c.aim.enabled );
        left.key( "aim key", c.aim.key, c.aim.mode );
        left.islider( "fov", c.aim.fov, 2, 200 );
        left.sw( "fov circle", c.aim.fov_circle );
        left.islider( "smoothness", c.aim.smooth, 1, 30 );
        left.sw( "delay", c.aim.usedelay );
        left.islider( "delay time", c.aim.delay, 0, 500 );

        right.card( "filters", card_height( 2, 0 ) );
        right.sw( "team check", c.teamcheck );
        right.sw( "visibility check", c.vischeck );
        break;
    }
    case page_trigger:
    {
        left.card( "triggerbot", card_height( 3, 1 ) );
        left.sw( "enabled", c.trigger.enabled );
        left.key( "trigger key", c.trigger.key, c.trigger.mode );
        left.islider( "delay", c.trigger.delay, 0, 500 );
        left.combo( "hit part", c.trigger.part, parts, part_count );

        right.card( "filters", card_height( 2, 0 ) );
        right.sw( "team check", c.teamcheck );
        right.sw( "visibility check", c.vischeck );

        right.gap( 12.f );
        break;
    }
    case page_movement:
    {
        vsp::movement::settings& mv = vsp::movement::cfg( );

        left.card( "movement", card_height( 2, 0 ) );
        left.sw( "bunnyhop", mv.bhop );
        left.key( "bhop key", mv.key, mv.mode );
        break;
    }
    case page_players:
    {

        left.card( "esp", card_height( 11, 0 ) );
        left.esp( "box", s.box, 1, &s.colorbox );
        left.esp( "skeleton", s.skeleton, 2, &s.colorskeleton );
        left.esp( "health", s.health, 3 );
        left.esp( "armor", s.armor, 4 );
        left.esp( "name", s.name, 0, &s.colorname );
        left.esp( "flags", s.flags, 6, &s.colorflags );
        left.sw( "sound esp", s.sound );
        left.esp( "spectators", s.spectators, 0, &s.colorspectator );
        left.swcolor( "head circle", s.head_circle, s.head_circle_color, 37 );
        left.slider( "head circle size", s.head_circle_thickness, 0.5f, 4.f, "%.1f" );
        left.sw( "avatar", s.avatar );

        right.card( "font", card_height( 3, 0 ) );
        right.combo( "text font", s.text_font, text_faces, 3 );
        right.slider( "text size", s.text_size, 6.f, 18.f, "%.0f" );
        right.sw( "text outline", s.text_outline );

        right.gap( 12.f );
        right.card( "filters", card_height( 1, 0 ) );
        right.sw( "team check", s.teamcheck );
        break;
    }
    case page_chams:
    {
        draw_chams_page( dl, origin );
        break;
    }
    case page_items:
    {
        left.card( "dropped items", card_height( 3, 0 ) );
        left.sw( "bomb", s.items_c4 );
        left.sw( "weapons", s.items_weapons );
        left.sw( "grenades", s.items_grenades );

        left.gap( 12.f );
        left.card( "grenade prediction", card_height( 7, 0 ) );
        left.sw( "enabled", vsp::grenades::cfg( ).predict );
        left.color( "line colour", vsp::grenades::cfg( ).predict_colour );
        left.slider( "line width", vsp::grenades::cfg( ).predict_thickness, 0.5f, 5.f, "%.1f" );
        left.sw( "bloom", vsp::grenades::cfg( ).predict_bloom );
        left.swcolor( "bounce dots", vsp::grenades::cfg( ).predict_bounces,
                      vsp::grenades::cfg( ).predict_bounce_colour, 38 );
        left.slider( "linger", vsp::grenades::cfg( ).linger, 0.f, 10.f, "%.1fs" );
        left.sw( "local only", vsp::grenades::cfg( ).local_only );

        right.card( "item chams", card_height( 3, 0 ) );
        right.esp( "bomb chams", s.cham_c4.enabled, 11, &s.cham_c4.color );
        right.esp( "weapon chams", s.cham_weapon_drop.enabled, 12, &s.cham_weapon_drop.color );
        right.esp( "grenade chams", s.cham_grenade.enabled, 13, &s.cham_grenade.color );

        right.gap( 12.f );
        right.card( "item boxes", card_height( 4, 0 ) );
        right.sw( "names", s.item_names );
        right.swcolor( "bomb box", s.box_c4.enabled, s.box_c4.color, 26 );
        right.swcolor( "weapon box", s.box_weapon.enabled, s.box_weapon.color, 27 );
        right.swcolor( "grenade box", s.box_grenade.enabled, s.box_grenade.color, 28 );
        break;
    }
    case page_world:
    {
        static const char* const k_world_tab_names[ 3 ] = { "world", "scene", "atmosphere" };
        draw_page_tabs( dl, origin, k_world_tab_names, 3, g_world_tab, 4300 );
        column wl{ dl, origin.x + k_content_x, origin.y + k_header + 42.f, k_col_w };
        column wr{ dl, origin.x + k_content_x + k_col_w + k_col_gap, origin.y + k_header + 42.f, k_col_w };

        if ( g_world_tab == 0 )
        {
            wl.card( "world", card_height( 5, 2 ) );
            wl.swcolor( "skybox", s.world.skybox, s.world.skybox_color, 21 );
            wl.swcolor( "world color", s.world.world_color, s.world.world_tint, 22 );
            wl.slider( "tint strength", s.world.world_tint_strength, 0.f, 1.f, "%.2f" );
            wl.slider( "brightness", s.world.world_brightness, 0.f, 2.f, "%.2f" );
            wl.swcolor( "prop tint", s.world.world_props, s.world.world_props_tint, 23 );
            wl.swcolor( "ambient color", s.world.ambient_color, s.world.ambient_tint, 24 );
            wl.swcolor( "sun color", s.world.sun_color, s.world.sun_tint, 25 );

            wr.card( "removals", card_height( 10, 0 ) );
            wr.sw( "flash", s.world.remove_flash );
            wr.sw( "smoke", s.world.remove_smoke );
            wr.sw( "legs", s.world.remove_legs );
            wr.sw( "scope overlay", s.world.remove_scope );
            wr.sw( "crosshair", s.world.remove_crosshair );
            wr.sw( "bullet holes", s.world.remove_bullet_holes );
            wr.sw( "blood", s.world.remove_blood );
            wr.sw( "sleeves", s.world.remove_sleeves );
            wr.sw( "remove recoil", s.camera.remove_recoil );
            wr.sw( "static hands", vsp::viewmodel::cfg( ).static_hands );
        }
        else if ( g_world_tab == 1 )
        {
            wl.card( "scene", card_height( 5, 0 ) );
            wl.swcolor( "nightmode", s.world.nightmode, s.world.nightmode_color, 34 );
            wl.slider( "night exposure", s.world.nightmode_exposure, 0.f, 1.f, "%.2f" );
            wl.swcolor( "fullbright", s.world.fullbright, s.world.fullbright_color, 35 );
            wl.slider( "fullbright intensity", s.world.fullbright_intensity, 1.f, 8.f, "%.1f" );
            wl.swcolor( "wall colour", s.world.wall_color, s.world.wall_color_value, 36 );
        }
        else
        {
            wl.card( "atmosphere", card_height( 2, 0 ) );
            wl.sw( "frost", s.world.frost );
            wl.slider( "frost intensity", s.world.frost_intensity, 0.f, 1.f, "%.2f" );
        }
        break;
    }
    case page_view:
    {
        left.card( "camera", card_height( 3, 3 ) );
        left.togglekey( "third person", s.camera.thirdperson, s.camera.key, s.camera.mode );
        left.slider( "distance", s.camera.distance, 30.f, 400.f, "%.0f" );
        left.sw( "custom fov", s.camera.change_fov );
        left.slider( "fov", s.camera.fov, 60.f, 140.f, "%.0f" );
        left.sw( "custom aspect", s.camera.change_aspect );
        left.slider( "aspect", s.camera.aspect_ratio, 1.f, 2.4f, "%.2f" );

        vsp::viewmodel::settings& viewmodel = vsp::viewmodel::cfg( );

        static const char* const knife_hand_names[] = { "right", "left" };

        right.card( "viewmodel & extras", card_height( 5, 4 ) );
        right.sw( "viewmodel", viewmodel.enabled );
        right.slider( "viewmodel fov", viewmodel.fov, 54.f, 90.f, "%.0f" );
        right.slider( "offset x", viewmodel.offset_x, -4.2f, 4.2f, "%.1f" );
        right.slider( "offset y", viewmodel.offset_y, -4.2f, 4.2f, "%.1f" );
        right.slider( "offset z", viewmodel.offset_z, -4.2f, 4.2f, "%.1f" );
        right.sw( "knife other hand", viewmodel.knife_other_hand );
        right.combo( "knife hand", viewmodel.knife_hand, knife_hand_names, 2 );
        right.sw( "hat", s.hat.enabled );
        right.sw( "trail", s.trail.enabled );
        break;
    }
    case page_effects:
    {
        left.card( "effects", card_height( 2, 2 ) );
        left.swcolor( "hit marker", s.effects.hitmarker, s.effects.hitmarker_color, 31 );
        left.sw( "bullet impacts", s.effects.impacts );
        left.slider( "impact time", s.effects.impact_duration, 0.1f, 5.f, "%.1f" );

        right.card( "death effect", card_height( 1, 2 ) );
        right.swcolor( "enabled", s.effects.death_effect, s.effects.death_color, 32 );
        right.slider( "duration", s.effects.death_duration, 0.1f, 5.f, "%.1f" );
        right.slider( "scale", s.effects.death_scale, 0.1f, 3.f, "%.2f" );

        right.gap( 12.f );
        right.card( "tracers", card_height( 4, 5 ) );
        right.swcolor( "bullet tracers", s.effects.tracers, s.effects.tracer_color, 33 );
        right.sw( "draw line", s.effects.tracer_line );
        right.sw( "draw cubes", s.effects.tracer_cubes );
        right.sw( "bloom", s.effects.tracer_bloom );
        right.slider( "duration", s.effects.tracer_duration, 0.1f, 8.f, "%.1f" );
        right.slider( "thickness", s.effects.tracer_thickness, 0.5f, 6.f, "%.1f" );
        right.islider( "max count", s.effects.tracer_max, 1, 64 );
        right.slider( "fade near", s.effects.tracer_fade_near, 0.f, 400.f, "%.0f" );
        right.slider( "fade far", s.effects.tracer_fade_far, 10.f, 1000.f, "%.0f" );
        break;
    }
    case page_hud:
    {
        vsp::hud::settings& h = vsp::hud::cfg( );

        left.card( "hud", card_height( 4, 2 ) );
        left.sw( "hit logs", h.hitlogs );
        left.slider( "log time", h.hitlog_duration, 0.5f, 15.f, "%.1f" );
        left.sw( "velocity graph", h.velocity );
        left.sw( "bomb overlay", h.bomb );
        left.sw( "bomb damage", h.bomb_damage );
        left.slider( "scale", h.scale, 0.5f, 2.f, "%.2f" );

        vsp::sounds::settings& snd = vsp::sounds::cfg( );
        right.card( "sounds", card_height( 4, 0 ) );
        right.sw( "hit sound", snd.hit );
        right.combo( "hit sound type", snd.hit_choice, vsp::sounds::hit_names( ), vsp::sounds::name_count( ) );
        right.sw( "kill sound", snd.kill );
        right.combo( "kill sound type", snd.kill_choice, vsp::sounds::kill_names( ), vsp::sounds::name_count( ) );
        break;
    }
    case page_skins:
    {
        draw_skins_page( dl, origin );
        break;
    }
    case page_configs:
    {
        draw_config_page( dl, origin );
        break;
    }
    }
}

void draw_page_animated( ImDrawList* dl, ImVec2 origin )
{
    static int s_page_seen = -1;
    static float s_page_in = 1.f;
    if ( s_page_seen != g_page )
    {
        s_page_seen = g_page;
        s_page_in = 0.f;
    }
    const float enter = ease_out( approach( s_page_in, 1.f, 9.f ) );

    const int fade = fade_mark( dl );
    draw_page( dl, ImVec2( origin.x + ( 1.f - enter ) * 24.f, origin.y + ( 1.f - enter ) * 10.f ) );
    fade_apply( dl, fade, 0.35f + 0.65f * enter );
}

void draw_sidebar( ImDrawList* dl, ImVec2 origin )
{
    if ( const ImTextureID logo = logo_texture( ) )
        dl->AddImage( logo, ImVec2( origin.x + 8.f, origin.y + 12.f ), ImVec2( origin.x + 182.f, origin.y + 70.f ) );
    else if ( g_uiFont )
        dl->AddText( g_uiFont, 19.f, ImVec2( origin.x + 14.f, origin.y + 26.f ), Menu::kPink, "monarch" );

    static float s_pill_y = -1.f;
    float pill_target = -1.f;
    {
        float probe = origin.y + 86.f;
        for ( int index = 0; index < k_tabs; ++index )
        {
            if ( k_nav[ index ].group )
                probe += 28.f;
            if ( index == g_page )
            {
                pill_target = probe;
                break;
            }
            probe += 34.f;
        }
    }
    if ( pill_target >= 0.f )
    {
        if ( s_pill_y < 0.f )
            s_pill_y = pill_target;
        approach( s_pill_y, pill_target, 15.f );
        dl->AddRectFilled( ImVec2( origin.x + 8.f, s_pill_y ), ImVec2( origin.x + 182.f, s_pill_y + 30.f ),
                           IM_COL32( 64, 64, 70, 255 ), 3.f );
    }

    float y = origin.y + 86.f;
    for ( int index = 0; index < k_tabs; ++index )
    {
        const nav_item& item = k_nav[ index ];
        if ( item.group )
        {
            if ( g_hdrFont )
                dl->AddText( g_hdrFont, 12.f, ImVec2( origin.x + 14.f, y + 6.f ), Menu::kDim, item.group );
            y += 28.f;
        }

        const ImVec2 r0( origin.x + 8.f, y ), r1( origin.x + 182.f, y + 30.f );
        const bool on = index == g_page;

        ImGui::SetCursorScreenPos( r0 );
        ImGui::PushID( 200 + index );
        const bool clicked = Hit( "##nav", ImVec2( 174.f, 30.f ) );
        const bool hot = ImGui::IsItemHovered( );
        ImGui::PopID( );

        if ( clicked )
            g_page = index;

        if ( hot && !on )
            dl->AddRectFilled( r0, r1, Menu::kHover, 3.f );

        if ( g_iconFont && item.icon )
            dl->AddText( g_iconFont, 15.f, ImVec2( r0.x + 9.f, y + 8.f ), Menu::kPink, item.icon );
        if ( g_uiFont )
            dl->AddText( g_uiFont, 15.f, ImVec2( r0.x + 32.f, y + 7.f ),
                         on ? IM_COL32( 255, 255, 255, 255 ) : IM_COL32( 226, 226, 233, 255 ), item.label );

        y += 34.f;
    }
}

void render( ImVec2 position )
{

    if ( !g_uiFont )
        return;

    ImGuiIO& io = ImGui::GetIO( );

    static ImVec2 s_pos( -1.f, -1.f ), s_target( -1.f, -1.f );
    if ( s_pos.x < 0.f )
    {
        s_pos = position;
        s_target = position;
    }
    s_target.x += g_drag.x;
    s_target.y += g_drag.y;
    g_drag = ImVec2( 0.f, 0.f );

    float dk = io.DeltaTime * 20.f;
    if ( dk > 1.f )
        dk = 1.f;
    s_pos.x += ( s_target.x - s_pos.x ) * dk;
    s_pos.y += ( s_target.y - s_pos.y ) * dk;

    const ImVec2 display = io.DisplaySize;
    const float max_x = display.x > k_width ? display.x - k_width : 0.f;
    const float max_y = display.y > k_height ? display.y - k_height : 0.f;
    s_pos.x = std::clamp( s_pos.x, 0.f, max_x );
    s_pos.y = std::clamp( s_pos.y, 0.f, max_y );
    s_target.x = std::clamp( s_target.x, 0.f, max_x );
    s_target.y = std::clamp( s_target.y, 0.f, max_y );

    ImGui::SetNextWindowPos( s_pos, ImGuiCond_Always );
    ImGui::SetNextWindowSize( ImVec2( k_width, k_height ), ImGuiCond_Always );
    if ( g_focus_request )
    {
        ImGui::SetNextWindowFocus( );
        g_focus_request = false;
    }

    ImGui::PushStyleVar( ImGuiStyleVar_WindowRounding, 2.f );
    ImGui::PushStyleVar( ImGuiStyleVar_WindowBorderSize, 0.f );
    ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 0.f, 0.f ) );
    ImGui::PushStyleColor( ImGuiCol_WindowBg, ImVec4( 45.f / 255.f, 45.f / 255.f, 45.f / 255.f, 1.f ) );
    ImGui::Begin( "##monarch_menu", nullptr,
                  ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar |
                      ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings );

    const ImVec2 origin = ImGui::GetWindowPos( );
    ImDrawList* dl = ImGui::GetWindowDrawList( );

    ImGui::SetCursorScreenPos( ImVec2( origin.x + k_sidebar, origin.y ) );
    ImGui::PushID( 1 );
    ImGui::InvisibleButton( "##drag", ImVec2( k_width - k_sidebar, k_header ) );
    if ( ImGui::IsItemActive( ) )
        g_drag.x += io.MouseDelta.x, g_drag.y += io.MouseDelta.y;
    ImGui::PopID( );

    dl->AddLine( ImVec2( origin.x + k_sidebar, origin.y ), ImVec2( origin.x + k_sidebar, origin.y + k_height ),
                 IM_COL32( 255, 255, 255, 20 ) );
    dl->AddLine( ImVec2( origin.x + k_sidebar, origin.y + k_header ), ImVec2( origin.x + k_width, origin.y + k_header ),
                 IM_COL32( 255, 255, 255, 20 ) );

    draw_sidebar( dl, origin );

    {
        const nav_item& item = k_nav[ g_page ];
        const float text_w = g_uiFont->CalcTextSizeA( 15.f, FLT_MAX, 0.f, item.label ).x;
        const ImVec2 s0( origin.x + 210.f, origin.y + 12.f );
        const ImVec2 s1( s0.x + 34.f + text_w + 16.f, s0.y + 32.f );
        dl->AddRectFilled( s0, s1, IM_COL32( 255, 255, 255, 8 ), 4.f );
        dl->AddRect( s0, s1, IM_COL32( 255, 255, 255, 34 ), 4.f );
        if ( g_iconFont )
            dl->AddText( g_iconFont, 14.f, ImVec2( s0.x + 12.f, s0.y + 9.f ), IM_COL32( 226, 226, 233, 255 ),
                         item.icon );
        dl->AddText( g_uiFont, 15.f, ImVec2( s0.x + 34.f, s0.y + 8.f ), IM_COL32( 226, 226, 233, 255 ), item.label );
    }

    {
        const int frame = ImGui::GetFrameCount( );
        if ( g_esp.open && frame - g_esp.drawn > 3 )
            g_esp.open = false;
        if ( g_combo.open && frame - g_combo.drawn > 3 )
            g_combo.open = false;
        if ( g_pick.open && frame - g_pick.drawn > 3 )
            g_pick.open = false;
        if ( g_keymode.open && frame - g_keymode.drawn > 3 )
            g_keymode.open = false;
    }

    dl->PushClipRect( ImVec2( origin.x + k_sidebar + 2.f, origin.y + k_header + 2.f ),
                      ImVec2( origin.x + k_width - 4.f, origin.y + k_height - 4.f ), true );
    draw_page_animated( dl, origin );
    dl->PopClipRect( );

    draw_esp_popup( dl, origin );
    draw_popups( dl, origin );

    ImGui::End( );
    ImGui::PopStyleColor( );
    ImGui::PopStyleVar( 3 );

    ui::preview::draw( s_pos, ImVec2( k_width, k_height ) );
}

}

void load_fonts( )
{
    MenuLoadFonts( );
}

void draw( )
{
    const ImVec2 display = ImGui::GetIO( ).DisplaySize;
    const ImVec2 centered{ ( display.x - k_width ) * 0.5f, ( display.y - k_height ) * 0.5f };
    render( ImVec2{ centered.x < 0.f ? 0.f : centered.x, centered.y < 0.f ? 0.f : centered.y } );
}

void draw( ImVec2 position, ImVec2 )
{
    render( position );
}

void request_focus( )
{
    g_focus_request = true;
}

int tab_count( )
{
    return k_tabs;
}

int subtab_count( int tab )
{
    if ( tab == page_world )
        return 3;
    if ( tab == page_chams )
        return cham_tab_count;
    if ( tab == page_skins )
        return skin_tab_count;
    return tab >= 0 && tab < k_tabs ? 1 : 0;
}

void set_preview( int tab, int sub )
{
    if ( tab < 0 || tab >= k_tabs ) return;
    g_page = tab;
    g_drag = ImVec2( 0.f, 0.f );
    if ( tab == page_world && sub >= 0 && sub < 3 )
        g_world_tab = sub;
    if ( tab == page_chams && sub >= 0 && sub < cham_tab_count )
        g_cham_tab = sub;
    if ( tab == page_skins && sub >= 0 && sub < skin_tab_count )
        g_skin_tab = sub;
}

ImVec2 size( )
{
    return ImVec2( k_width, k_height );
}

}
