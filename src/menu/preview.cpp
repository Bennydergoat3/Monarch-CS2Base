#include "menu/preview.h"
#include "overlay/scale.h"

#include "features/preview/model.h"
#include "features/visuals/visuals.h"
#include "features/visuals/chams.h"
#include "features/visuals/materials.h"
#include "overlay/device.h"

#include <d3d11.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace ui::preview
{

namespace
{

constexpr float k_panel = 380.f;
constexpr float k_gap = 10.f;
constexpr float k_header = 44.f;
constexpr float k_pad = 12.f;
constexpr float k_footer = 22.f;
constexpr int k_tex_width = 340;
constexpr int k_preview_health = 74;

vsp::preview::scene g_scene;
vsp::preview::scene::frame g_frame;
bool g_scene_loaded = false;

ID3D11Texture2D* g_texture = nullptr;
ID3D11ShaderResourceView* g_texture_view = nullptr;
int g_tex_w = 0;
int g_tex_h = 0;
float g_yaw = 0.55f;
float g_uploaded_yaw = 1.0e9f;
std::uint64_t g_uploaded_style = 0;
std::vector<std::uint32_t> g_pixels;

float g_crop[ 4 ]{};
bool g_crop_ready = false;

struct drag_target
{
    enum kind : int
    {
        none = 0,
        health,
        armor,
        name,
        flag,
        indicator,
    };

    int type = none;
    int index = 0;
};

drag_target g_drag;

ImVec4 g_rect_health{};
ImVec4 g_rect_armor{};
ImVec4 g_rect_name{};
ImVec4 g_rect_flag[ 8 ]{};
bool g_flag_shown[ 8 ]{};
ImVec4 g_rect_indicator[ 3 ]{};
bool g_indicator_shown[ 3 ]{};

bool inside( const ImVec4& r, ImVec2 p, float pad = 0.f )
{
    return p.x >= r.x - pad && p.x <= r.z + pad && p.y >= r.y - pad && p.y <= r.w + pad;
}

bool inside_model( ImVec2 a0, ImVec2 a1, ImVec2 p )
{
    return p.x >= a0.x && p.x <= a1.x && p.y >= a0.y && p.y <= a1.y;
}

void release_texture( )
{
    if ( g_texture_view )
    {
        g_texture_view->Release( );
        g_texture_view = nullptr;
    }
    if ( g_texture )
    {
        g_texture->Release( );
        g_texture = nullptr;
    }
    g_tex_w = 0;
    g_tex_h = 0;
    g_uploaded_yaw = 1.0e9f;
    g_crop_ready = false;
}

bool ensure_texture( int width, int height )
{
    if ( g_texture_view && g_tex_w == width && g_tex_h == height )
        return true;

    release_texture( );

    if ( !render::g_d3d.device || width <= 0 || height <= 0 )
        return false;

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast< UINT >( width );
    desc.Height = static_cast< UINT >( height );
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

    if ( FAILED( render::g_d3d.device->CreateTexture2D( &desc, nullptr, &g_texture ) ) )
    {
        g_texture = nullptr;
        return false;
    }

    D3D11_SHADER_RESOURCE_VIEW_DESC view_desc{};
    view_desc.Format = desc.Format;
    view_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    view_desc.Texture2D.MipLevels = 1;

    if ( FAILED( render::g_d3d.device->CreateShaderResourceView( g_texture, &view_desc, &g_texture_view ) ) )
    {
        release_texture( );
        return false;
    }

    g_tex_w = width;
    g_tex_h = height;
    return true;
}

bool upload( int width, int height )
{
    if ( !g_texture || !render::g_d3d.device )
        return false;

    ID3D11DeviceContext* ctx = nullptr;
    render::g_d3d.device->GetImmediateContext( &ctx );
    if ( !ctx )
        return false;

    bool ok = false;
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if ( SUCCEEDED( ctx->Map( g_texture, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped ) ) )
    {
        const auto* src = reinterpret_cast< const unsigned char* >( g_pixels.data( ) );
        auto* dst = static_cast< unsigned char* >( mapped.pData );
        const std::size_t row = static_cast< std::size_t >( width ) * 4u;
        for ( int y = 0; y < height; ++y )
            std::memcpy( dst + static_cast< std::size_t >( y ) * mapped.RowPitch,
                         src + static_cast< std::size_t >( y ) * row, row );
        ctx->Unmap( g_texture, 0 );
        ok = true;
    }

    if ( ctx )
        ctx->Release( );
    return ok;
}

void place_element( const drag_target& target, ImVec2 mouse, const vsp::visuals::player& p )
{
    const ImVec2 mn = vsp::visuals::box_min( p );
    const ImVec2 mx = vsp::visuals::box_max( p );
    const float half_w = std::max( 1.f, ( mx.x - mn.x ) * 0.5f );
    const float half_h = std::max( 1.f, ( mx.y - mn.y ) * 0.5f );
    const float centre_x = ( mn.x + mx.x ) * 0.5f;
    const float centre_y = ( mn.y + mx.y ) * 0.5f;

    const float nx = ( mouse.x - centre_x ) / half_w;
    const float ny = ( mouse.y - centre_y ) / half_h;

    int side = vsp::visuals::esp_side_left;
    if ( std::fabs( nx ) >= std::fabs( ny ) )
        side = nx < 0.f ? vsp::visuals::esp_side_left : vsp::visuals::esp_side_right;
    else
        side = ny < 0.f ? vsp::visuals::esp_side_top : vsp::visuals::esp_side_bottom;

    const bool vertical = side == vsp::visuals::esp_side_left || side == vsp::visuals::esp_side_right;
    const float along = vertical ? ( mouse.y - mn.y ) / ( half_h * 2.f )
                                 : ( mouse.x - mn.x ) / ( half_w * 2.f );
    const int lane = along < 1.f / 3.f ? 0 : ( along < 2.f / 3.f ? 1 : 2 );

    vsp::visuals::settings& s = vsp::visuals::cfg( );
    switch ( target.type )
    {
    case drag_target::health:
        s.health_side = side;
        break;
    case drag_target::armor:
        s.armor_side = side;
        break;
    case drag_target::name:
        s.name_side = side;
        s.name_lane = lane;
        break;
    case drag_target::flag:

        if ( target.index >= 0 && target.index < 8 )
        {
            s.flag_side[ target.index ] = side;
            s.flag_lane[ target.index ] = lane;
        }
        break;
    case drag_target::indicator:
        if ( target.index >= 0 && target.index < 3 )
        {
            s.indicator_side[ target.index ] = side;
            s.indicator_lane[ target.index ] = lane;
        }
        break;
    default:
        break;
    }
}

drag_target element_at( ImVec2 mouse )
{
    drag_target hit;

    constexpr float k_touch = 4.f;

    if ( g_rect_name.z > g_rect_name.x && inside( g_rect_name, mouse, k_touch ) )
    {
        hit.type = drag_target::name;
        return hit;
    }
    if ( g_rect_health.z > g_rect_health.x && inside( g_rect_health, mouse, k_touch ) )
    {
        hit.type = drag_target::health;
        return hit;
    }
    if ( g_rect_armor.z > g_rect_armor.x && inside( g_rect_armor, mouse, k_touch ) )
    {
        hit.type = drag_target::armor;
        return hit;
    }
    for ( int i = 0; i < 8; ++i )
        if ( g_flag_shown[ i ] && inside( g_rect_flag[ i ], mouse, k_touch ) )
        {
            hit.type = drag_target::flag;
            hit.index = i;
            return hit;
        }
    for ( int i = 0; i < 3; ++i )
        if ( g_indicator_shown[ i ] && inside( g_rect_indicator[ i ], mouse, k_touch ) )
        {
            hit.type = drag_target::indicator;
            hit.index = i;
            return hit;
        }
    return hit;
}

bool rect_for( const drag_target& target, ImVec4& out )
{
    const auto valid = []( const ImVec4& r ) { return r.z > r.x && r.w > r.y; };

    switch ( target.type )
    {
    case drag_target::name:
        out = g_rect_name;
        return valid( out );
    case drag_target::health:
        out = g_rect_health;
        return valid( out );
    case drag_target::armor:
        out = g_rect_armor;
        return valid( out );
    case drag_target::flag:
        if ( target.index >= 0 && target.index < 8 && g_flag_shown[ target.index ] )
        {
            out = g_rect_flag[ target.index ];
            return valid( out );
        }
        return false;
    case drag_target::indicator:
        if ( target.index >= 0 && target.index < 3 && g_indicator_shown[ target.index ] )
        {
            out = g_rect_indicator[ target.index ];
            return valid( out );
        }
        return false;
    default:
        return false;
    }
}

void build_crop( )
{
    if ( g_crop_ready || !g_tex_w || !g_tex_h )
        return;
    if ( !( g_frame.max_x > g_frame.min_x ) || !( g_frame.max_y > g_frame.min_y ) )
        return;

    const float w = g_frame.max_x - g_frame.min_x;
    const float h = g_frame.max_y - g_frame.min_y;
    const float pad_x = w * 0.10f;
    const float pad_y = h * 0.04f;

    g_crop[ 0 ] = std::clamp( g_frame.min_x - pad_x, 0.f, static_cast< float >( g_tex_w ) );
    g_crop[ 1 ] = std::clamp( g_frame.min_y - pad_y, 0.f, static_cast< float >( g_tex_h ) );
    g_crop[ 2 ] = std::clamp( g_frame.max_x + pad_x, 0.f, static_cast< float >( g_tex_w ) );
    g_crop[ 3 ] = std::clamp( g_frame.max_y + pad_y, 0.f, static_cast< float >( g_tex_h ) );
    g_crop_ready = true;
}

bool fit_rect( ImVec2 a0, ImVec2 a1, ImVec2& out0, ImVec2& out1 )
{
    const float crop_w = g_crop[ 2 ] - g_crop[ 0 ];
    const float crop_h = g_crop[ 3 ] - g_crop[ 1 ];
    if ( crop_w <= 1.f || crop_h <= 1.f )
        return false;

    const float avail_w = a1.x - a0.x;
    const float avail_h = a1.y - a0.y;

    float w = avail_w;
    float h = w * crop_h / crop_w;
    if ( h > avail_h )
    {
        h = avail_h;
        w = h * crop_w / crop_h;
    }

    const float x = a0.x + ( avail_w - w ) * 0.5f;
    const float y = a0.y + ( avail_h - h ) * 0.5f;
    out0 = ImVec2( x, y );
    out1 = ImVec2( x + w, y + h );
    return true;
}

vsp::preview::cham_style preview_style( )
{
    const vsp::visuals::settings& s = vsp::visuals::cfg( );

    const vsp::visuals::cham_layer* layer = nullptr;
    if ( s.cham_enemy.overlay.enabled )
        layer = &s.cham_enemy.overlay;
    else if ( s.cham_enemy.primary.enabled )
        layer = &s.cham_enemy.primary;
    else if ( s.cham_enemy.secondary.enabled )
        layer = &s.cham_enemy.secondary;

    const vsp::materials::shading shading =
        layer ? vsp::materials::shading_of( layer->material ) : vsp::materials::shaded_unlit;

    vsp::preview::cham_style style{};
    style.enabled = s.cham_enemy.enabled && layer != nullptr;
    style.lit = layer && shading == vsp::materials::shaded_lit;
    if ( layer )
        style.colour = s.cham_enemy.health_color
                           ? vsp::chams::health_colour( k_preview_health )
                           : layer->color;

    const vsp::visuals::cham_layer* glow_layer = nullptr;
    if ( s.cham_enemy.primary.enabled )
        glow_layer = &s.cham_enemy.primary;
    else if ( s.cham_enemy.secondary.enabled )
        glow_layer = &s.cham_enemy.secondary;
    else if ( s.cham_enemy.overlay.enabled )
        glow_layer = &s.cham_enemy.overlay;

    if ( style.enabled && ( s.cham_enemy.glow || shading == vsp::materials::shaded_additive ) )
    {
        style.halo = true;
        style.halo_colour = style.colour;
        if ( glow_layer )
        {
            const float opacity = std::clamp( glow_layer->opacity / 100.0f, 0.0f, 1.0f );
            const ImU32 base = glow_layer->color;
            const ImU32 a = static_cast< ImU32 >(
                static_cast< float >( ( base >> IM_COL32_A_SHIFT ) & 0xFF ) * opacity );
            style.halo_colour = ( base & 0x00FFFFFFu ) | ( a << IM_COL32_A_SHIFT );
        }
    }
    return style;
}

void draw_model( ImDrawList* dl, ImVec2 a0, ImVec2 a1, vsp::visuals::player& p )
{
    const int rect_w = static_cast< int >( a1.x - a0.x );
    const int rect_h = static_cast< int >( a1.y - a0.y );
    if ( rect_w <= 8 || rect_h <= 8 )
        return;

    if ( !g_scene_loaded )
    {
        g_scene_loaded = true;
        vsp::preview::load( g_scene );
    }

    if ( !g_scene.ready )
    {
        dl->AddText( ImGui::GetFont( ), 13.f, ImVec2( a0.x + 8.f, a0.y + 8.f ),
                     IM_COL32( 190, 190, 200, 140 ), "model unavailable" );
        return;
    }

    const int tex_w = std::min( k_tex_width, rect_w );
    const int tex_h = (int)( tex_w * 1.45f );

    if ( !ensure_texture( tex_w, tex_h ) )
        return;

    const vsp::preview::cham_style style = preview_style( );
    const std::uint64_t key = ( style.enabled ? 1u : 0u ) | ( style.lit ? 2u : 0u );

    if ( std::fabs( g_yaw - g_uploaded_yaw ) > 0.0015f || key != g_uploaded_style )
    {
        g_frame = vsp::preview::scene::frame{};
        vsp::preview::render( g_scene, g_yaw, tex_w, tex_h, g_pixels, &g_frame, &style );
        if ( !upload( tex_w, tex_h ) )
            return;
        g_uploaded_yaw = g_yaw;
        g_uploaded_style = key;
        build_crop( );
    }

    if ( !g_crop_ready )
        return;

    ImVec2 dest_min, dest_max;
    if ( !fit_rect( a0, a1, dest_min, dest_max ) )
        return;

    const float inv_w = 1.f / static_cast< float >( g_tex_w );
    const float inv_h = 1.f / static_cast< float >( g_tex_h );
    const ImVec2 uv0( g_crop[ 0 ] * inv_w, g_crop[ 1 ] * inv_h );
    const ImVec2 uv1( g_crop[ 2 ] * inv_w, g_crop[ 3 ] * inv_h );

    if ( style.halo )
    {
        const float centre_x = ( dest_min.x + dest_max.x ) * 0.5f;
        const float centre_y = ( dest_min.y + dest_max.y ) * 0.5f;
        const float half_w = ( dest_max.x - dest_min.x ) * 0.5f;
        const float half_h = ( dest_max.y - dest_min.y ) * 0.5f;
        static const float k_scale[ 4 ] = { 1.18f, 1.12f, 1.07f, 1.03f };
        static const float k_alpha[ 4 ] = { 16.f, 26.f, 40.f, 62.f };

        const ImU32 base = style.halo_colour;
        const float a = static_cast< float >( ( base >> IM_COL32_A_SHIFT ) & 0xFF ) / 255.f;
        for ( int i = 0; i < 4; ++i )
        {
            const ImVec2 h0( centre_x - half_w * k_scale[ i ], centre_y - half_h * k_scale[ i ] );
            const ImVec2 h1( centre_x + half_w * k_scale[ i ], centre_y + half_h * k_scale[ i ] );
            const ImU32 colour = ( base & 0x00FFFFFFu ) |
                                 ( static_cast< ImU32 >( a * k_alpha[ i ] ) << IM_COL32_A_SHIFT );
            dl->AddImage( static_cast< ImTextureID >( reinterpret_cast< std::uintptr_t >( g_texture_view ) ),
                          h0, h1, uv0, uv1, colour );
        }
    }

    dl->AddImage( static_cast< ImTextureID >( reinterpret_cast< std::uintptr_t >( g_texture_view ) ),
                  dest_min, dest_max, uv0, uv1,
                  style.enabled ? style.colour : IM_COL32_WHITE );

    const float scale = ( dest_max.x - dest_min.x ) / ( g_crop[ 2 ] - g_crop[ 0 ] );
    const auto to_screen = [ & ]( float tx, float ty )
    {
        return ImVec2( dest_min.x + ( tx - g_crop[ 0 ] ) * scale,
                       dest_min.y + ( ty - g_crop[ 1 ] ) * scale );
    };

    ImVec2 points[ vsp::visuals::bone_count ]{};
    bool valid[ vsp::visuals::bone_count ]{};
    float min_x = 1.0e9f, min_y = 1.0e9f, max_x = -1.0e9f, max_y = -1.0e9f;

    for ( int b = 0; b < vsp::visuals::bone_count; ++b )
    {
        if ( !g_frame.bone_valid[ b ] )
            continue;
        points[ b ] = to_screen( g_frame.bone_x[ b ], g_frame.bone_y[ b ] );
        valid[ b ] = true;
        min_x = std::min( min_x, points[ b ].x );
        min_y = std::min( min_y, points[ b ].y );
        max_x = std::max( max_x, points[ b ].x );
        max_y = std::max( max_y, points[ b ].y );
    }

    if ( min_y >= max_y )
        return;

    const float body_h = max_y - min_y;
    const float centre_x = ( min_x + max_x ) * 0.5f;
    p.preview = true;

    vsp::visuals::esp_set_text_scale(1.0f);
    p.index = 1;
    p.health = k_preview_health;
    p.armor = 58;
    p.team = 2;
    p.hasname = true;
    std::snprintf( p.name, sizeof( p.name ), "%s", "enemy" );
    p.top = ImVec2( centre_x, min_y - body_h * 0.12f );
    p.feet = ImVec2( centre_x, max_y + body_h * 0.02f );
    p.width = body_h * 0.46f;
    p.height = p.feet.y - p.top.y;
    p.onscreen = true;

    vsp::visuals::settings& s = vsp::visuals::cfg( );
    vsp::visuals::esp_set_preview( true );
    vsp::visuals::esp_reset_text_slots( );
    const vsp::scale::ui_scope scope;
    if ( s.box )
        vsp::visuals::draw_box( p, dl );
    if ( s.skeleton )
        vsp::visuals::draw_skeleton_screen( points, valid, dl );

    g_rect_health = vsp::visuals::draw_health( p, dl );
    g_rect_armor = vsp::visuals::draw_armor( p, dl );
    g_rect_name = vsp::visuals::draw_name( p, dl );

    const vsp::visuals::esp_flags_layout flags = vsp::visuals::draw_flags( p, dl );
    for ( int i = 0; i < 8; ++i )
    {
        g_rect_flag[ i ] = flags.rect[ i ];
        g_flag_shown[ i ] = flags.shown[ i ];
    }

    const vsp::visuals::esp_indicators_layout indicators = vsp::visuals::draw_indicators( p, dl );
    for ( int i = 0; i < 3; ++i )
    {
        g_rect_indicator[ i ] = indicators.rect[ i ];
        g_indicator_shown[ i ] = indicators.shown[ i ];
    }

    vsp::visuals::esp_set_preview( false );
}

}

float panel_width( )
{
    return k_gap + k_panel;
}

void draw( ImVec2 menu_origin, ImVec2 menu_size )
{
    const ImVec2 display = ImGui::GetIO( ).DisplaySize;
    const float height = menu_size.y > k_header + 60.f ? menu_size.y : 480.f;

    ImVec2 pos( menu_origin.x + menu_size.x + k_gap, menu_origin.y );
    if ( display.x > k_panel && pos.x + k_panel > display.x )
        pos.x = std::max( 0.f, display.x - k_panel );

    ImGui::SetNextWindowPos( pos, ImGuiCond_Always );
    ImGui::SetNextWindowSize( ImVec2( k_panel, height ), ImGuiCond_Always );

    ImGui::PushStyleVar( ImGuiStyleVar_WindowRounding, 2.f );
    ImGui::PushStyleVar( ImGuiStyleVar_WindowBorderSize, 1.f );
    ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, ImVec2( 0.f, 0.f ) );
    ImGui::PushStyleColor( ImGuiCol_WindowBg, ImVec4( 45.f / 255.f, 45.f / 255.f, 45.f / 255.f, 1.f ) );
    ImGui::PushStyleColor( ImGuiCol_Border, ImVec4( 1.f, 1.f, 1.f, 0.10f ) );
    ImGui::Begin( "##esp_preview", nullptr,
                  ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar |
                      ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                      ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus );

    ImDrawList* dl = ImGui::GetWindowDrawList( );
    const ImVec2 origin = ImGui::GetWindowPos( );
    const ImVec2 size = ImGui::GetWindowSize( );

    dl->AddLine( ImVec2( origin.x, origin.y + k_header ),
                 ImVec2( origin.x + size.x, origin.y + k_header ), IM_COL32( 255, 255, 255, 20 ) );
    dl->AddText( ImGui::GetFont( ), 15.f, ImVec2( origin.x + 14.f, origin.y + 15.f ),
                 IM_COL32( 226, 226, 233, 255 ), "esp preview" );

    const ImVec2 model_min( origin.x + k_pad, origin.y + k_header + k_pad );
    const ImVec2 model_max( origin.x + size.x - k_pad, origin.y + size.y - k_footer );

    ImGui::SetCursorScreenPos( model_min );
    ImGui::InvisibleButton( "##spin", ImVec2( model_max.x - model_min.x, model_max.y - model_min.y ) );

    const ImVec2 mouse = ImGui::GetIO( ).MousePos;
    const bool hovered = inside_model( model_min, model_max, mouse );
    const drag_target under =
        g_drag.type == drag_target::none ? element_at( mouse ) : drag_target{};

    if ( ImGui::IsItemActive( ) && g_drag.type == drag_target::none &&
         under.type == drag_target::none )
        g_yaw += ImGui::GetIO( ).MouseDelta.x * 0.012f;

    vsp::visuals::player p;
    draw_model( dl, model_min, model_max, p );

    if ( g_drag.type == drag_target::none && hovered && ImGui::IsMouseClicked( 0 ) )
    {
        g_drag = element_at( mouse );
    }

    if ( g_drag.type != drag_target::none )
    {
        place_element( g_drag, mouse, p );
        if ( !ImGui::IsMouseDown( 0 ) )
            g_drag = drag_target{};
    }

    if ( hovered && g_drag.type == drag_target::none && under.type != drag_target::none )
        ImGui::SetMouseCursor( ImGuiMouseCursor_Hand );

    if ( g_drag.type != drag_target::none )
    {
        ImVec4 outline{};
        if ( rect_for( g_drag, outline ) )
            dl->AddRect( ImVec2( outline.x - 4.f, outline.y - 4.f ),
                         ImVec2( outline.z + 4.f, outline.w + 4.f ),
                         IM_COL32( 255, 255, 255, 150 ), 3.f, 0, 1.f );
    }

    dl->AddText( ImGui::GetFont( ), 11.f, ImVec2( origin.x + k_pad, origin.y + size.y - k_footer + 2.f ),
                 IM_COL32( 150, 150, 160, 200 ), "drag to spin, drag a label to move it" );

    ImGui::End( );
    ImGui::PopStyleColor( 2 );
    ImGui::PopStyleVar( 3 );
}

}
