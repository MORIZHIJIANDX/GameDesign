#include "common.hlsli"

struct VSOut {
    float4 pos : SV_Position;
    float2 uv  : TEXCOORD0;
};

VSOut VSMain(uint vid : SV_VertexID) {
    VSOut o;
    float2 uv = float2((vid << 1) & 2, vid & 2);
    o.uv = uv;
    o.pos = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
    return o;
}

// Nearest-neighbor crisp pixel upscale + optional Texel-Snapping subpixel offset compensation!
float4 PSMain(VSOut i) : SV_Target0 {
    uint finalTexIdx = gAux0;
    float2 uv = i.uv + gSubpixelInfo.xy;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
        return float4(0.05, 0.07, 0.11, 1.0);
    }
    // Crisp exact nearest-neighbor Point sampling!
    return gTex2D[finalTexIdx].Sample(gPointClamp, uv);
}
