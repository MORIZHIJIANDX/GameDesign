#include "common.hlsli"

struct VSOut {
    float4 pos : SV_Position;
    float2 uv  : TEXCOORD0;
};

VSOut VSMain(uint vid : SV_VertexID) {
    VSOut o;
    float2 uv = float2((vid << 1) & 2, vid & 2);
    o.uv = uv;
    o.pos = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.9999, 1.0);
    return o;
}

float4 PSMain(VSOut i) : SV_Target0 {
    uint skyTexIdx = gAux0;
    float horizonY = gSkyHorizon.x;
    float parallaxX = gSkyHorizon.y;
    float stepT = gSkyHorizon.w;

    // Sample procedural pixel-art parallax vista texture if bound (clamp V so top blue sky never wraps to horizon!)
    if (skyTexIdx != 0xFFFFFFFFu && i.uv.y <= horizonY + 0.18) {
        float v = clamp(i.uv.y / max(0.05, horizonY + 0.16), 0.004, 0.994);
        // Layered horizontal parallax: upper sky/clouds slower, aqueduct slightly faster
        float layerSpeed = (v < 0.42) ? 0.004 : 0.011;
        float u = frac(i.uv.x + parallaxX * layerSpeed + (v < 0.36 ? stepT * 0.0025 : 0.0));
        float4 vista = gTex2D[skyTexIdx].Sample(gPointClamp, float2(u, v));
        // Crisp animated cyan waterfall sparkle on aqueduct!
        if (vista.b > 0.82 && vista.g > 0.72 && vista.r < 0.55) {
            float shimmer = frac(i.uv.y * 28.0 - stepT * 2.4);
            if (shimmer < 0.22) vista.rgb = float3(0.88, 0.98, 1.0);
        }
        return float4(vista.rgb, 1.0);
    }

    // Crisp fallback sunlit sky bands + emerald distant valley
    if (i.uv.y < horizonY + 0.06) {
        float t = saturate(i.uv.y / max(0.05, horizonY + 0.06));
        if (t < 0.25) return float4(0.19, 0.48, 0.91, 1.0);
        if (t < 0.52) return float4(0.32, 0.62, 0.96, 1.0);
        if (t < 0.78) return float4(0.54, 0.79, 0.99, 1.0);
        return float4(0.76, 0.90, 1.00, 1.0);
    }
    return float4(0.31, 0.62, 0.25, 1.0);
}
