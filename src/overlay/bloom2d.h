#pragma once

#include <d3d11.h>

namespace vsp::bloom2d {

void initialize(ID3D11Device* device, ID3D11DeviceContext* context);
void begin_frame(bool enabled);
void add_segment(float x0, float y0, float x1, float y1, float thickness, float radius,
                 unsigned colour);
void render(ID3D11RenderTargetView* backbuffer, unsigned width, unsigned height);
void shutdown();

}
