// Shared HLSL SM 6.0 definitions for PixelArad D3D12 Engine
#ifndef PA_COMMON_HLSLI
#define PA_COMMON_HLSLI
#pragma pack_matrix(row_major)

struct PointLightGPU {
    float3 pos;
    float  radius;
    float3 color;
    float  intensity;
};

cbuffer DrawConstants : register(b0, space0) {
    uint  gInstanceIndex;
    uint  gAux0;
    uint  gAux1;
    uint  gAux2;
    uint  gAux3;
    uint  gAux4;
    float gParam0;
    float gParam1;
};

cbuffer FrameCB : register(b1, space0) {
    float4x4 gViewProj;
    float4x4 gView;
    float4x4 gProj;
    float4   gCameraPos;    // xyz = eye, w = pitchRad
    float4   gSunDir;       // xyz = normalized sun dir, w = sunIntensity
    float4   gSkyHorizon;   // x = horizonY_uv, y = camX_parallax, z = time, w = stepped12Time
    float4   gScreenInfo;   // x = logicW, y = logicH, z = 1/logicW, w = 1/logicH
    float4   gSubpixelInfo; // x = subOffX_uv, y = subOffY_uv, z = outlineOn, w = xrayOn
    float4   gRenderFlags;  // x = toonSteps, y = ambientCool, z = pointLightCount, w = skyTexIdx
    PointLightGPU gPointLights[8];
};

struct DrawInstanceGPU {
    float4x4 world;
    float4   baseColor;
    float4   uvTransform;
    uint     albedoTexIdx;
    uint     paletteLutIdx;
    uint     boneOffset;
    uint     actorId;
    float    flashWhite;
    float    emissive;
    float    hueShiftStrength;
    uint     flags;
};

struct VfxQuadGPU {
    float4 posSize;
    float4 color;
    float4 uvRect;
    float2 sizeXY;
    float  rotation;
    uint   texIdx;
    uint   flags;
    float3 pad;
};

struct BoneMatGPU {
    row_major float4x4 m;
};

StructuredBuffer<DrawInstanceGPU> gDraws : register(t0, space0);
StructuredBuffer<VfxQuadGPU>      gVfx   : register(t1, space0);
StructuredBuffer<BoneMatGPU>      gBones : register(t2, space0);

// Bindless Descriptor Tables (SM 6.0 / Root Signature 1.1)
Texture2D<float4> gTex2D[]   : register(t0, space1);
Texture2D<uint>   gTexUInt[] : register(t0, space2);

SamplerState gPointClamp  : register(s0, space0);
SamplerState gPointWrap   : register(s1, space0);
SamplerState gLinearClamp : register(s2, space0);

// 3-to-4 Step Hue-Shifted Pixel Art Toon Lighting (60/70 DNF sunlit craft!)
float3 ApplyPixelHueShiftedLighting(float3 albedo, float3 worldNormal, float3 worldPos, float emissive, float hueShift) {
    if (emissive > 0.95) {
        return albedo;
    }

    float3 N = normalize(worldNormal);
    float3 L = normalize(gSunDir.xyz);
    float ndl = dot(N, L);

    // Hard stepped directional ramp + Hue Shifting (warm sun highlights, crisp cool-blue shadows!)
    float3 lit = albedo;
    if (ndl > 0.48) {
        // Bright Sunlit Highlight (crisp warm golden shift without blowing out whites)
        lit = albedo * 1.08 + float3(0.032, 0.022, -0.008) * hueShift;
    } else if (ndl > 0.08) {
        // Clean Midtone
        lit = albedo * 0.98;
    } else if (ndl > -0.25) {
        // Soft Cool Shadow
        lit = albedo * float3(0.72, 0.76, 0.85) + float3(-0.020, -0.008, 0.030) * hueShift;
    } else {
        // Deep Cool Shadow (rich indigo-blue shift, never muddy gray!)
        lit = albedo * float3(0.54, 0.59, 0.74) + float3(-0.030, -0.012, 0.048) * hueShift;
    }

    // Dynamic Point Lights (Forge fire, glowing blue crystals, hero weapon glow)
    // Tasteful 2-step pixel light bands that preserve stone/grass texture detail!
    uint lightCount = min((uint)gRenderFlags.z, 8u);
    for (uint i = 0; i < lightCount; ++i) {
        float3 toL = gPointLights[i].pos - worldPos;
        float distSq = dot(toL, toL) + 0.35;
        float radius = max(0.5, gPointLights[i].radius);
        float dist = sqrt(distSq);
        if (dist < radius) {
            float3 lDir = toL / dist;
            float nDotL = saturate(dot(N, lDir) * 0.80 + 0.20);
            float falloff = saturate(1.0 - dist / radius);
            float att = falloff * falloff * nDotL * gPointLights[i].intensity;
            float band = (att > 0.42) ? 0.28 : ((att > 0.16) ? 0.13 : 0.0);
            lit += gPointLights[i].color * band * lerp(float3(0.45, 0.45, 0.45), albedo, 0.55);
        }
    }

    return saturate(lerp(lit, albedo * 1.15, emissive));
}

// Optional Dye Palette Remap (0=none, 1=RoyalBlue, 2=Crimson, 3=Emerald, 4=GoldBrass, 5=VoidViolet)
float3 ApplyDyePalette(float3 col, uint paletteIdx) {
    if (paletteIdx == 0) return col;
    float lum = dot(col, float3(0.299, 0.587, 0.114));
    // Only tint saturated / non-skin cloth/armor accents smoothly
    float maxC = max(col.r, max(col.g, col.b));
    float minC = min(col.r, min(col.g, col.b));
    float sat = (maxC > 1e-4) ? ((maxC - minC) / maxC) : 0.0;
    if (sat < 0.12) return col;
    float3 target = col;
    if (paletteIdx == 1)      target = lerp(float3(0.10, 0.24, 0.58), float3(0.32, 0.74, 0.98), lum);
    else if (paletteIdx == 2) target = lerp(float3(0.45, 0.08, 0.12), float3(0.95, 0.30, 0.24), lum);
    else if (paletteIdx == 3) target = lerp(float3(0.08, 0.36, 0.20), float3(0.34, 0.88, 0.46), lum);
    else if (paletteIdx == 4) target = lerp(float3(0.46, 0.30, 0.08), float3(0.98, 0.82, 0.32), lum);
    else if (paletteIdx == 5) target = lerp(float3(0.24, 0.10, 0.48), float3(0.76, 0.42, 0.98), lum);
    return lerp(col, target, 0.65);
}

#endif
