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
    float4 lp = float4(i.pos, 1.0);
    float3 ln = i.normal;

    if (d.boneOffset != 0xFFFFFFFFu) {
        row_major float4x4 skinM =
            gBones[d.boneOffset + i.joints.x].m * i.weights.x +
            gBones[d.boneOffset + i.joints.y].m * i.weights.y +
            gBones[d.boneOffset + i.joints.z].m * i.weights.z +
            gBones[d.boneOffset + i.joints.w].m * i.weights.w;
        lp = float4(mul(lp, skinM).xyz, 1.0);
        ln = normalize(mul(ln, (float3x3)skinM));
    }

    float4 wp = mul(lp, d.world);
    float3 wn = normalize(mul(ln, (float3x3)d.world));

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
    float4 texCol = float4(1.0, 1.0, 1.0, 1.0);
    if (d.albedoTexIdx != 0xFFFFFFFFu) {
        texCol = gTex2D[d.albedoTexIdx].Sample(gPointClamp, i.uv);
        if (texCol.a < 0.45) discard;
    }

    float3 albedo = texCol.rgb * i.color.rgb;
    if ((d.flags & 8u) != 0 && d.paletteLutIdx > 0) {
        albedo = ApplyDyePalette(albedo, d.paletteLutIdx);
    }

    float3 shaded = ApplyPixelHueShiftedLighting(albedo, i.worldN, i.worldPos, d.emissive, d.hueShiftStrength);
    if (d.flashWhite > 0.01) {
        shaded = lerp(shaded, float3(1.0, 1.0, 1.0), saturate(d.flashWhite));
    }

    PSOut o;
    o.color = float4(shaded, 1.0);
    o.normal = float4(normalize(i.worldN) * 0.5 + 0.5, 1.0);
    o.actorId = d.actorId;
    return o;
}
