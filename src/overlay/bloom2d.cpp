#include "overlay/bloom2d.h"
#include "core/log.h"

#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#pragma comment(lib, "d3dcompiler.lib")

namespace vsp::bloom2d {
namespace {

constexpr const char* k_hlsl = R"HLSL(
			Texture2D<float4> g_Source : register(t0);
			Texture2D<float4> g_Original : register(t1);
			Texture2D<float4> g_Inner : register(t2);
			SamplerState g_Linear : register(s0);
			cbuffer CBBloom : register(b0)
			{
				float2 g_Texel;
				float2 g_Direction;
				float g_Strength;
				float2 g_TargetSize;
				float g_Padding;
			};
			struct FullscreenOut { float4 position : SV_POSITION; float2 uv : TEXCOORD0; };
			FullscreenOut VS_Bloom(uint id : SV_VertexID)
			{
				FullscreenOut output;
				float2 position = float2(id == 2 ? 3.0f : -1.0f,
					id == 1 ? 3.0f : -1.0f);
				output.position = float4(position, 0.0f, 1.0f);
				output.uv = float2(position.x * 0.5f + 0.5f,
					0.5f - position.y * 0.5f);
				return output;
			}
				float4 PS_Blur(FullscreenOut input) : SV_TARGET
				{
					float radius = clamp(max(abs(g_Direction.x), abs(g_Direction.y)), 1.0f, 16.0f);
					float2 axis = abs(g_Direction.x) >= abs(g_Direction.y)
						? float2(1.0f, 0.0f) : float2(0.0f, 1.0f);
					int kernelRadius = (int)ceil(radius);
					float sigma = max(radius * 0.50f, 0.75f);
					float inverseTwoSigmaSquared = 0.5f / (sigma * sigma);
					float4 color = 0.0f;
					float totalWeight = 0.0f;
					[unroll]
					for (int offset = -16; offset <= 16; ++offset)
					{
						if (abs(offset) > kernelRadius) continue;
						float distance = (float)offset;
						float weight = exp(-distance * distance * inverseTwoSigmaSquared);
						color += g_Source.Sample(g_Linear,
							input.uv + axis * g_Texel * distance) * weight;
						totalWeight += weight;
					}
					return color / max(totalWeight, 0.0001f);
				}
				float4 PS_Composite(FullscreenOut input) : SV_TARGET
				{
					float4 outer = g_Source.Sample(g_Linear, input.uv);
					float4 inner = g_Inner.Sample(g_Linear, input.uv);
					float sourceCoverage = g_Original.Sample(g_Linear, input.uv).a;
					if (g_Padding > 0.5f)
					{
						float originalSoft = sourceCoverage * 0.40f;
						originalSoft += g_Original.Sample(g_Linear,
							input.uv + float2(g_Texel.x * 0.5f, 0.0f)).a * 0.15f;
						originalSoft += g_Original.Sample(g_Linear,
							input.uv - float2(g_Texel.x * 0.5f, 0.0f)).a * 0.15f;
						originalSoft += g_Original.Sample(g_Linear,
							input.uv + float2(0.0f, g_Texel.y * 0.5f)).a * 0.15f;
						originalSoft += g_Original.Sample(g_Linear,
							input.uv - float2(0.0f, g_Texel.y * 0.5f)).a * 0.15f;
						float expandedSoft = inner.a;
						float shell = max(inner.a - originalSoft, 0.0f);
						float falloff = outer.a * (1.0f
							- smoothstep(0.12f, 0.82f, expandedSoft));
						float halo = shell * 0.90f + falloff * 1.20f;
						float coverage = smoothstep(0.003f, 0.72f, halo)
							* saturate(g_Strength * 1.45f);
						float colorWeight = inner.a + outer.a;
						float3 modelChroma = colorWeight > 0.0005f
							? (inner.rgb + outer.rgb) / colorWeight : 0.0f;
						return float4(saturate(modelChroma), coverage);
					}
					float blurCoverage = inner.a * 0.75f + outer.a * 0.55f;
				float3 weighted = inner.rgb * 0.75f + outer.rgb * 0.55f;
				float3 chroma = blurCoverage > 0.0005f
					? weighted / blurCoverage : float3(0.0f, 0.0f, 0.0f);
					float sourceSoft = sourceCoverage * 0.40f;
					sourceSoft += g_Original.Sample(g_Linear,
						input.uv + float2(g_Texel.x * 0.5f, 0.0f)).a * 0.15f;
					sourceSoft += g_Original.Sample(g_Linear,
						input.uv - float2(g_Texel.x * 0.5f, 0.0f)).a * 0.15f;
					sourceSoft += g_Original.Sample(g_Linear,
						input.uv + float2(0.0f, g_Texel.y * 0.5f)).a * 0.15f;
					sourceSoft += g_Original.Sample(g_Linear,
						input.uv - float2(0.0f, g_Texel.y * 0.5f)).a * 0.15f;
					float softInterior = smoothstep(0.18f, 0.78f,
						max(inner.a, sourceSoft * 0.82f));
					float tightHalo = inner.a * (1.0f - softInterior);
					float wideHalo = outer.a * (1.0f - softInterior);
					float halo = tightHalo * 1.25f + wideHalo * 0.85f;
					float compactHalo = smoothstep(0.004f, 0.22f, max(halo, 0.0f));
					float emissiveCore = sourceCoverage * 0.62f;
					float glow = max(compactHalo, emissiveCore)
						* saturate(g_Strength * 1.45f);
					return float4(saturate(chroma), glow);
			}
			struct Bloom2DIn { float2 position : POSITION; float4 color : COLOR0; };
			struct Bloom2DOut { float4 position : SV_POSITION; float4 color : COLOR0; };
			Bloom2DOut VS_Bloom2D(Bloom2DIn input)
			{
				Bloom2DOut output;
				output.position = float4(input.position.x / g_TargetSize.x * 2.0f - 1.0f,
					1.0f - input.position.y / g_TargetSize.y * 2.0f, 0.0f, 1.0f);
				output.color = input.color;
				return output;
			}
			float4 PS_Bloom2D(Bloom2DOut input) : SV_TARGET
			{
				return float4(input.color.rgb * input.color.a, input.color.a);
			}
		)HLSL";

struct vertex {
    float position[2]{};
    float color[4]{};
};

struct cb_bloom {
    float texel[2]{};
    float direction[2]{};
    float strength{};
    float target_size[2]{};
    float padding{};
};

ID3D11Device* g_device = nullptr;
ID3D11DeviceContext* g_context = nullptr;

ID3D11VertexShader* g_bloom_vs = nullptr;
ID3D11VertexShader* g_vertex_vs = nullptr;
ID3D11PixelShader* g_blur_ps = nullptr;
ID3D11PixelShader* g_composite_ps = nullptr;
ID3D11PixelShader* g_vertex_ps = nullptr;
ID3D11InputLayout* g_layout = nullptr;
ID3D11Buffer* g_constants = nullptr;
ID3D11SamplerState* g_sampler = nullptr;
ID3D11BlendState* g_blend_add = nullptr;
ID3D11BlendState* g_blend_off = nullptr;
ID3D11RasterizerState* g_rasterizer = nullptr;

ID3D11Texture2D* g_source = nullptr;
ID3D11RenderTargetView* g_source_rtv = nullptr;
ID3D11ShaderResourceView* g_source_srv = nullptr;
ID3D11Texture2D* g_a = nullptr;
ID3D11RenderTargetView* g_a_rtv = nullptr;
ID3D11ShaderResourceView* g_a_srv = nullptr;
ID3D11Texture2D* g_b = nullptr;
ID3D11RenderTargetView* g_b_rtv = nullptr;
ID3D11ShaderResourceView* g_b_srv = nullptr;
ID3D11Texture2D* g_inner = nullptr;
ID3D11RenderTargetView* g_inner_rtv = nullptr;
ID3D11ShaderResourceView* g_inner_srv = nullptr;

ID3D11Buffer* g_vertices = nullptr;
std::size_t g_capacity = 0;
std::vector<vertex> g_pending;
float g_radius = 0.0f;
unsigned g_width = 0;
unsigned g_height = 0;
bool g_ready = false;

template <typename T>
void release(T*& object) {
    if (object) {
        object->Release();
        object = nullptr;
    }
}

void release_targets() {
    release(g_source);
    release(g_source_rtv);
    release(g_source_srv);
    release(g_a);
    release(g_a_rtv);
    release(g_a_srv);
    release(g_b);
    release(g_b_rtv);
    release(g_b_srv);
    release(g_inner);
    release(g_inner_rtv);
    release(g_inner_srv);
}

bool create_target(ID3D11Texture2D** texture, ID3D11RenderTargetView** rtv,
                   ID3D11ShaderResourceView** srv) {
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = g_width ? g_width : 1;
    desc.Height = g_height ? g_height : 1;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(g_device->CreateTexture2D(&desc, nullptr, texture))) return false;
    if (FAILED(g_device->CreateRenderTargetView(*texture, nullptr, rtv))) return false;
    return SUCCEEDED(g_device->CreateShaderResourceView(*texture, nullptr, srv));
}

bool ensure_targets(unsigned width, unsigned height) {
    if (!width || !height) return false;
    if (g_source && g_a && g_b && g_inner && g_width == width && g_height == height) return true;
    release_targets();
    g_width = width;
    g_height = height;
    if (!create_target(&g_source, &g_source_rtv, &g_source_srv) ||
        !create_target(&g_a, &g_a_rtv, &g_a_srv) ||
        !create_target(&g_b, &g_b_rtv, &g_b_srv) ||
        !create_target(&g_inner, &g_inner_rtv, &g_inner_srv)) {
        release_targets();
        return false;
    }
    return true;
}

}

void initialize(ID3D11Device* device, ID3D11DeviceContext* context) {
    if (g_ready || !device || !context) return;
    g_device = device;
    g_context = context;

    ID3DBlob* code = nullptr;
    ID3DBlob* errors = nullptr;
    const auto compile = [&](const char* entry, const char* target) {
        if (code) {
            code->Release();
            code = nullptr;
        }
        if (errors) {
            errors->Release();
            errors = nullptr;
        }
        return SUCCEEDED(D3DCompile(k_hlsl, std::strlen(k_hlsl), nullptr, nullptr, nullptr, entry,
                                    target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors));
    };

    if (compile("VS_Bloom", "vs_5_0"))
        g_device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                                     &g_bloom_vs);
    else
        log::write("bloom2d: VS_Bloom failed");

    if (compile("VS_Bloom2D", "vs_5_0")) {
        const D3D11_INPUT_ELEMENT_DESC layout[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        };
        g_device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                                     &g_vertex_vs);
        g_device->CreateInputLayout(layout, 2, code->GetBufferPointer(), code->GetBufferSize(),
                                    &g_layout);
    } else {
        log::write("bloom2d: VS_Bloom2D failed");
    }

    if (compile("PS_Blur", "ps_5_0"))
        g_device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                                    &g_blur_ps);
    else
        log::write("bloom2d: PS_Blur failed");

    if (compile("PS_Composite", "ps_5_0"))
        g_device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                                    &g_composite_ps);
    else
        log::write("bloom2d: PS_Composite failed");

    if (compile("PS_Bloom2D", "ps_5_0"))
        g_device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                                    &g_vertex_ps);
    else
        log::write("bloom2d: PS_Bloom2D failed");

    if (code) code->Release();
    if (errors) errors->Release();

    D3D11_BUFFER_DESC buffer{};
    buffer.ByteWidth = sizeof(cb_bloom);
    buffer.Usage = D3D11_USAGE_DYNAMIC;
    buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    buffer.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    g_device->CreateBuffer(&buffer, nullptr, &g_constants);

    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    g_device->CreateSamplerState(&sampler, &g_sampler);

    D3D11_BLEND_DESC additive{};
    additive.RenderTarget[0].BlendEnable = TRUE;
    additive.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    additive.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
    additive.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    additive.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    additive.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
    additive.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    additive.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    g_device->CreateBlendState(&additive, &g_blend_add);

    D3D11_BLEND_DESC disabled{};
    disabled.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    g_device->CreateBlendState(&disabled, &g_blend_off);

    D3D11_RASTERIZER_DESC rasterizer{};
    rasterizer.FillMode = D3D11_FILL_SOLID;
    rasterizer.CullMode = D3D11_CULL_NONE;
    rasterizer.DepthClipEnable = TRUE;
    g_device->CreateRasterizerState(&rasterizer, &g_rasterizer);

    g_ready = g_bloom_vs && g_vertex_vs && g_blur_ps && g_composite_ps && g_vertex_ps && g_layout &&
              g_constants && g_sampler && g_blend_add && g_blend_off && g_rasterizer;
    log::write("bloom2d: %s", g_ready ? "ready" : "not ready");
}

void begin_frame(bool enabled) {
    g_pending.clear();
    g_radius = 0.0f;
    (void)enabled;
}

void add_segment(float x0, float y0, float x1, float y1, float thickness, float radius,
                 unsigned colour) {
    const float alpha = static_cast<float>((colour >> 24) & 0xFF) / 255.0f;
    if (!g_ready || alpha <= 0.0f || radius <= 0.0f) return;
    const float dx = x1 - x0;
    const float dy = y1 - y0;
    const float length = std::sqrtf(dx * dx + dy * dy);
    if (!std::isfinite(length) || length < 0.001f) return;
    const float ux = dx / length;
    const float uy = dy / length;
    const float half = std::max(thickness, 0.5f) * 0.5f;
    const float nx = -uy * half;
    const float ny = ux * half;

    const float red = static_cast<float>(colour & 0xFF) / 255.0f;
    const float green = static_cast<float>((colour >> 8) & 0xFF) / 255.0f;
    const float blue = static_cast<float>((colour >> 16) & 0xFF) / 255.0f;

    const float corners[4][2] = {
        { x0 + nx, y0 + ny }, { x1 + nx, y1 + ny }, { x1 - nx, y1 - ny }, { x0 - nx, y0 - ny },
    };
    const int order[6] = { 0, 1, 2, 0, 2, 3 };
    for (int step = 0; step < 6; ++step) {
        const int index = order[step];
        vertex point{};
        point.position[0] = corners[index][0];
        point.position[1] = corners[index][1];
        point.color[0] = red;
        point.color[1] = green;
        point.color[2] = blue;
        point.color[3] = alpha;
        g_pending.push_back(point);
    }
    g_radius = std::max(g_radius, radius);
}

void render(ID3D11RenderTargetView* backbuffer, unsigned width, unsigned height) {
    if (!g_ready || !backbuffer || g_pending.empty() || !ensure_targets(width, height)) return;

    const auto required = static_cast<UINT>(g_pending.size());
    if (!g_vertices || required > g_capacity) {
        release(g_vertices);
        g_capacity = std::max<std::size_t>(256, required);
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = static_cast<UINT>(g_capacity * sizeof(vertex));
        desc.Usage = D3D11_USAGE_DYNAMIC;
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(g_device->CreateBuffer(&desc, nullptr, &g_vertices))) return;
    }

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(g_context->Map(g_vertices, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
    std::memcpy(mapped.pData, g_pending.data(), required * sizeof(vertex));
    g_context->Unmap(g_vertices, 0);

    const auto set_constants = [&](float x, float y, float strength) {
        D3D11_MAPPED_SUBRESOURCE constants{};
        if (FAILED(g_context->Map(g_constants, 0, D3D11_MAP_WRITE_DISCARD, 0, &constants))) return;
        auto* value = static_cast<cb_bloom*>(constants.pData);
        value->texel[0] = 1.0f / static_cast<float>(g_width);
        value->texel[1] = 1.0f / static_cast<float>(g_height);
        value->direction[0] = x;
        value->direction[1] = y;
        value->strength = strength;
        value->target_size[0] = static_cast<float>(g_width);
        value->target_size[1] = static_cast<float>(g_height);
        value->padding = 0.0f;
        g_context->Unmap(g_constants, 0);
    };

    const float transparent[4]{};
    D3D11_VIEWPORT viewport{ 0.0f, 0.0f, static_cast<float>(g_width),
                             static_cast<float>(g_height), 0.0f, 1.0f };
    const float blend_factor[4]{};

    g_context->ClearRenderTargetView(g_source_rtv, transparent);
    g_context->RSSetViewports(1, &viewport);
    g_context->OMSetRenderTargets(1, &g_source_rtv, nullptr);
    g_context->OMSetBlendState(g_blend_off, blend_factor, 0xffffffff);
    g_context->RSSetState(g_rasterizer);
    g_context->IASetInputLayout(g_layout);
    g_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    const UINT stride = sizeof(vertex);
    const UINT offset = 0;
    g_context->IASetVertexBuffers(0, 1, &g_vertices, &stride, &offset);
    g_context->VSSetShader(g_vertex_vs, nullptr, 0);
    g_context->VSSetConstantBuffers(0, 1, &g_constants);
    g_context->GSSetShader(nullptr, nullptr, 0);
    g_context->PSSetShader(g_vertex_ps, nullptr, 0);
    set_constants(0.0f, 0.0f, 1.0f);
    g_context->Draw(required, 0);

    g_context->IASetInputLayout(nullptr);
    g_context->VSSetShader(g_bloom_vs, nullptr, 0);
    g_context->PSSetShader(g_blur_ps, nullptr, 0);
    g_context->PSSetConstantBuffers(0, 1, &g_constants);
    g_context->PSSetSamplers(0, 1, &g_sampler);
    ID3D11ShaderResourceView* null_srv = nullptr;

    const auto blur_lobe = [&](float spread) {
        set_constants(spread, 0.0f, 1.0f);
        g_context->OMSetRenderTargets(1, &g_b_rtv, nullptr);
        g_context->PSSetShaderResources(0, 1, &g_source_srv);
        g_context->Draw(3, 0);
        g_context->PSSetShaderResources(0, 1, &null_srv);
        set_constants(0.0f, spread, 1.0f);
        g_context->OMSetRenderTargets(1, &g_a_rtv, nullptr);
        g_context->PSSetShaderResources(0, 1, &g_b_srv);
        g_context->Draw(3, 0);
        g_context->PSSetShaderResources(0, 1, &null_srv);
    };

    blur_lobe(std::max(0.65f, g_radius * 0.28f));
    g_context->OMSetRenderTargets(0, nullptr, nullptr);
    g_context->CopyResource(g_inner, g_a);
    blur_lobe(std::max(1.4f, g_radius * 0.96f));

    D3D11_VIEWPORT full{ 0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), 0.0f,
                         1.0f };
    g_context->RSSetViewports(1, &full);
    g_context->OMSetRenderTargets(1, &backbuffer, nullptr);
    g_context->PSSetShader(g_composite_ps, nullptr, 0);
    set_constants(0.0f, 0.0f, 1.0f);
    ID3D11ShaderResourceView* resources[] = { g_a_srv, g_source_srv, g_inner_srv };
    g_context->PSSetShaderResources(0, 3, resources);
    g_context->OMSetBlendState(g_blend_add, blend_factor, 0xffffffff);
    g_context->Draw(3, 0);
    ID3D11ShaderResourceView* null_resources[3] = { nullptr, nullptr, nullptr };
    g_context->PSSetShaderResources(0, 3, null_resources);
    g_context->OMSetBlendState(nullptr, blend_factor, 0xffffffff);
    g_context->RSSetState(nullptr);
}

void shutdown() {
    release(g_bloom_vs);
    release(g_vertex_vs);
    release(g_blur_ps);
    release(g_composite_ps);
    release(g_vertex_ps);
    release(g_layout);
    release(g_constants);
    release(g_sampler);
    release(g_blend_add);
    release(g_blend_off);
    release(g_rasterizer);
    release(g_vertices);
    release_targets();
    g_ready = false;
}

}
