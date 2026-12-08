#pragma once

#include <windows.h>

#include <d3d11.h>

namespace render
{

struct d3d_context
{
    ID3D11Device* device = nullptr;
    IDXGISwapChain* swap = nullptr;
    HWND window = nullptr;
};

inline d3d_context g_d3d;

}
