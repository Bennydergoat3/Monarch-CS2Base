#pragma once

#include <windows.h>

#include <d3d11.h>

namespace lazyui
{
    struct app_state
    {
        ID3D11Device* device = nullptr;
        IDXGISwapChain* swap_chain = nullptr;
        HWND window = nullptr;
    };

    inline app_state app;

    inline void close_window( )
    {
        if ( app.window )
            ::PostMessageW( app.window, WM_CLOSE, 0, 0 );
    }

    inline void minimize_window( )
    {
        if ( app.window )
            ::ShowWindow( app.window, SW_MINIMIZE );
    }
}
