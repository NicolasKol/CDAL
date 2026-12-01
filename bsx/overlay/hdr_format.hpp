// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <cstring>
#include <string>

namespace bsx::overlay {

enum class SwapChainMode : unsigned {
    Unsupported = 0,
    Sdr8Direct = 1,
    Sdr10Composite = 2,
    HdrScRgbComposite = 3,
    Hdr10PqComposite = 4,
};

inline const char* swap_chain_mode_name(SwapChainMode mode) noexcept {
    switch (mode) {
    case SwapChainMode::Sdr8Direct: return "SDR";
    case SwapChainMode::Sdr10Composite: return "10-bit SDR";
    case SwapChainMode::HdrScRgbComposite: return "HDR scRGB";
    case SwapChainMode::Hdr10PqComposite: return "HDR10 PQ";
    default: return "unsupported";
    }
}

inline SwapChainMode classify_swap_chain_mode(DXGI_FORMAT format, DXGI_COLOR_SPACE_TYPE color_space,
                                             bool has_color_space) noexcept {
    switch (format) {
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
        return SwapChainMode::Sdr8Direct;
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
        return SwapChainMode::HdrScRgbComposite;
    case DXGI_FORMAT_R10G10B10A2_UNORM:
        if (has_color_space && color_space == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020) {
            return SwapChainMode::Hdr10PqComposite;
        }
        return SwapChainMode::Sdr10Composite;
    default:
        return SwapChainMode::Unsupported;
    }
}

inline constexpr char kHdrCompositeHlsl[] = R"hlsl(
cbuffer Params : register(b0) {
    float paper_white_nits;
    uint mode;
    float2 pad;
};

Texture2D<float4> ui_tex : register(t0);
Texture2D<float4> bg_tex : register(t1);
SamplerState linear_samp : register(s0);

struct VsOut {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

VsOut vs_main(uint vid : SV_VertexID) {
    VsOut o;
    o.uv = float2((vid << 1) & 2, vid & 2);
    o.pos = float4(o.uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    return o;
}

float3 srgb_to_linear(float3 c) {
    float3 lo = c / 12.92;
    float3 hi = pow(max((c + 0.055) / 1.055, 0.0), 2.4);
    return lerp(lo, hi, step(0.04045, c));
}

float3 bt709_to_bt2020(float3 c) {
    return float3(
        0.6274040 * c.r + 0.3292820 * c.g + 0.0433136 * c.b,
        0.0690970 * c.r + 0.9195400 * c.g + 0.0113612 * c.b,
        0.0163916 * c.r + 0.0880132 * c.g + 0.8955950 * c.b
    );
}

float3 pq_to_linear(float3 n) {
    const float m1 = 0.1593017578125;
    const float m2 = 78.84375;
    const float c1 = 0.8359375;
    const float c2 = 18.8515625;
    const float c3 = 18.6875;
    float3 np = pow(saturate(n), 1.0 / m2);
    float3 num = max(np - c1, 0.0);
    float3 den = max(c2 - c3 * np, 1e-6);
    return pow(num / den, 1.0 / m1);
}

float3 linear_to_pq(float3 l) {
    const float m1 = 0.1593017578125;
    const float m2 = 78.84375;
    const float c1 = 0.8359375;
    const float c2 = 18.8515625;
    const float c3 = 18.6875;
    float3 lp = pow(max(l, 0.0), m1);
    return pow((c1 + c2 * lp) / (1.0 + c3 * lp), m2);
}

float4 ps_main(VsOut inp) : SV_TARGET {
    int3 px = int3(inp.pos.xy, 0);
    float4 ui = ui_tex.Load(px);
    float a = saturate(ui.a);
    float3 c_srgb = (a > 1e-5) ? saturate(ui.rgb / a) : float3(0.0, 0.0, 0.0);

    // mode 3 == HdrScRgbComposite: premultiplied linear scRGB (1.0 == 80 nits)
    if (mode == 3u) {
        if (a <= 1e-5) return float4(0.0, 0.0, 0.0, 0.0);
        float3 c_lin = srgb_to_linear(c_srgb) * (paper_white_nits / 80.0);
        return float4(c_lin * a, a);
    }

    // mode 4 == Hdr10PqComposite: linear BT.2020 blend over backbuffer copy -> ST.2084 PQ
    if (mode == 4u) {
        float4 bg = bg_tex.Load(px);
        if (a <= 1e-5) return bg;
        float3 bg_lin = pq_to_linear(bg.rgb);
        float3 ui_lin = bt709_to_bt2020(srgb_to_linear(c_srgb)) * (paper_white_nits / 10000.0);
        float3 blended = lerp(bg_lin, ui_lin, a);
        return float4(linear_to_pq(blended), bg.a);
    }

    // mode 2 == Sdr10Composite: premultiplied sRGB blend onto 10-bit SDR backbuffer
    return float4(ui.rgb, a);
}
)hlsl";

inline bool compile_hdr_composite_shaders(Microsoft::WRL::ComPtr<ID3DBlob>& vs_out,
                                          Microsoft::WRL::ComPtr<ID3DBlob>& ps_out,
                                          std::string& error_out) {
    Microsoft::WRL::ComPtr<ID3DBlob> err;
    const size_t len = std::strlen(kHdrCompositeHlsl);
    HRESULT hr = ::D3DCompile(kHdrCompositeHlsl, len, "bsx_hdr_composite.hlsl", nullptr, nullptr,
                              "vs_main", "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &vs_out, &err);
    if (FAILED(hr)) {
        error_out = err ? std::string(static_cast<const char*>(err->GetBufferPointer()), err->GetBufferSize())
                        : "HDR composite VS compilation failed";
        return false;
    }
    err.Reset();
    hr = ::D3DCompile(kHdrCompositeHlsl, len, "bsx_hdr_composite.hlsl", nullptr, nullptr,
                      "ps_main", "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &ps_out, &err);
    if (FAILED(hr)) {
        error_out = err ? std::string(static_cast<const char*>(err->GetBufferPointer()), err->GetBufferSize())
                        : "HDR composite PS compilation failed";
        return false;
    }
    return true;
}

}  // namespace bsx::overlay
