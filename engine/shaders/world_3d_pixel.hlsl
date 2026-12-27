#include "common.hlsli"

struct VSIn {
    float3 pos     : POSITION;
    float3 normal  : NORMAL;
    float2 uv      : TEXCOORD0;
    float4 color   : COLOR0;
    uint4  joints  : BLENDINDICES0;
    float4 weights : BLENDWEIGHT0;
};

struct VSOut {
    float4 pos      : SV_Position;
    float3 worldPos : TEXCOORD0;
    float3 worldN   : TEXCOORD1;
    float2 uv       : TEXCOORD2;
    float4 color    : COLOR0;
    nointerpolation uint drawIdx : TEXCOORD3;
};

struct PSOut {
    float4 color   : SV_Target0;
    float4 normal  : SV_Target1;
    uint   actorId : SV_Target2;
};

VSOut VSMain(VSIn i) {
    DrawInstanceGPU d = gDraws[gInstanceIndex];
    float3 localPos = i.pos;
    float3 localN = i.normal;

    // Gentle stepped 12fps foliage wind sway for stylized trees!
    if ((d.flags & 2u) != 0 && localPos.y > 0.9) {
        float sway = sin(gSkyHorizon.w * 2.8 + d.world._41 * 0.7 + localPos.y) * 0.06;
        localPos.x += sway;
    }

    float4 wp = mul(float4(localPos, 1.0), d.world);
    float3 wn = normalize(mul(localN, (float3x3)d.world));

    VSOut o;
    o.pos = mul(wp, gViewProj);
    o.worldPos = wp.xyz;
    o.worldN = wn;
    o.uv = i.uv * d.uvTransform.xy + d.uvTransform.zw;
    o.color = i.color * d.baseColor;
    o.drawIdx = gInstanceIndex;
    return o;
}

PSOut PSMain(VSOut i) {
    DrawInstanceGPU d = gDraws[i.drawIdx];
    float2 uv = i.uv;

    // Animated stepped pixel water scroll!
    if ((d.flags & 1u) != 0) {
        uv.y += floor(gSkyHorizon.w * 6.0) / 16.0;
    }

    float4 texCol = float4(1.0, 1.0, 1.0, 1.0);
    if (d.albedoTexIdx != 0xFFFFFFFFu) {
        texCol = gTex2D[d.albedoTexIdx].Sample(gPointWrap, uv);
        if (texCol.a < 0.45) discard;
    }

    float3 albedo = texCol.rgb * i.color.rgb;
    float3 shaded = ApplyPixelHueShiftedLighting(albedo, i.worldN, i.worldPos, d.emissive, d.hueShiftStrength);

    PSOut o;
    o.color = float4(shaded, 1.0);
    o.normal = float4(normalize(i.worldN) * 0.5 + 0.5, 1.0);
    o.actorId = d.actorId;
    return o;
}
