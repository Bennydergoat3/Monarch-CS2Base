#include "features/misc/movement.h"

#include "features/visuals/grenades.h"

#include "core/detour.h"
#include "core/log.h"
#include "core/pattern.h"
#include "features/visuals/visuals.h"
#include "sdk/offsets.h"

#include <windows.h>

#include <cstdint>

namespace vsp::movement {

namespace {

constexpr std::uintptr_t k_flags = 0x3F4;
constexpr std::uintptr_t k_actual_move_type = 0x526;
constexpr int k_jump_down = 65537;
constexpr int k_jump_up = 0;

constexpr char k_create_move[] = "85 D2 0F 85 ? ? ? ? 48 8B C4 44 88 40 18";

using create_move_fn = double( __fastcall* )( void*, int, char );

settings g_settings;
bool g_pressed = false;
create_move_fn g_create_move = nullptr;
int g_hook_state = 0;

bool key_down( int vk )
{
    return vk != 0 && ( GetAsyncKeyState( vk ) & 0x8000 ) != 0;
}

void write_jump( std::uintptr_t client, bool down )
{
    if ( !client ) return;
    const int state = down ? k_jump_down : k_jump_up;
    visuals::write_bytes( client + off::buttons::jump, &state, sizeof( state ) );
}

void release( std::uintptr_t client )
{
    if ( !g_pressed ) return;
    write_jump( client, false );
    g_pressed = false;
}

void prepare( )
{
    settings& s = g_settings;
    const std::uintptr_t client = visuals::state( ).client;
    if ( !client ) return;

    if ( !s.bhop )
    {
        release( client );
        return;
    }

    const std::uintptr_t local = visuals::rd<std::uintptr_t>( client + off::client::playerpawn );
    if ( !local )
    {
        release( client );
        return;
    }

    const std::uint32_t flags = visuals::rd<std::uint32_t>( local + k_flags );
    const bool grounded = ( flags & 1u ) != 0u;
    const std::uint8_t move_type = visuals::rd<std::uint8_t>( local + k_actual_move_type );
    const bool special_move = move_type == 7 || move_type == 8 || move_type == 9;

    const bool jump = grounded && !special_move && ( s.key == 0 || key_down( s.key ) );

    write_jump( client, jump );
    g_pressed = jump;
}

double __fastcall create_move_hook( void* input, int slot, char final_tick )
{
    if ( slot == 0 )
    {
        prepare( );
        vsp::grenades::on_create_move( );
    }
    if ( !g_create_move ) return 0.0;

    return g_create_move( input, slot, final_tick );
}

}

settings& cfg( )
{
    return g_settings;
}

bool install( )
{
    if ( g_hook_state == 1 ) return true;
    if ( g_hook_state == 2 ) return false;
    if ( !pattern::module_base( "client.dll" ) ) return false;

    g_hook_state = 2;

    const std::uintptr_t target = pattern::find( "client.dll", k_create_move );
    if ( !target )
    {
        log::write( "bhop: create move signature not found" );
        return false;
    }

    void* original = nullptr;
    if ( !detour::install( reinterpret_cast<void*>( target ),
                           reinterpret_cast<void*>( &create_move_hook ), &original ) )
    {
        log::write( "bhop: create move detour refused" );
        return false;
    }

    g_create_move = reinterpret_cast<create_move_fn>( original );
    g_hook_state = 1;
    log::write( "bhop: create move hooked at %p", reinterpret_cast<void*>( target ) );
    return true;
}

void tick( bool menuopen )
{
    settings& s = cfg( );
    const std::uintptr_t client = visuals::state( ).client;

    if ( menuopen || !s.bhop )
    {
        release( client );
        return;
    }

}

}
