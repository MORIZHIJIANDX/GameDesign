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
    float4 pos : SV_Position;
};

VSOut VSMain(VSIn i) {
    DrawInstanceGPU d = gDraws[gInstanceIndex];
    float4 lp = float4(i.pos, 1.0);
    if (d.boneOffset != 0xFFFFFFFFu) {
        row_major float4x4 skinM =
            gBones[d.boneOffset + i.joints.x].m * i.weights.x +
            gBones[d.boneOffset + i.joints.y].m * i.weights.y +
            gBones[d.boneOffset + i.joints.z].m * i.weights.z +
            gBones[d.boneOffset + i.joints.w].m * i.weights.w;
        lp = float4(mul(lp, skinM).xyz, 1.0);
    }
    float4 wp = mul(lp, d.world);
    VSOut o;
    o.pos = mul(wp, gViewProj);
    return o;
}

// Rendered with DepthFunc = GREATER, DepthWrite = ZERO -> ONLY draws when Hero is occluded behind OTHER 3D world geometry!
float4 PSMain(VSOut i) : SV_Target0 {
    if (gSubpixelInfo.w < 0.5) discard;
    int2 px = int2(i.pos.xy);
    uint frontActorId = gTexUInt[gAux3].Load(int3(px, 0)).r;
    // Never draw X-Ray over the hero's own body/equipment!
    if (frontActorId == 1u) discard;
    // Crisp 2x2 Bayer pixel checkerboard cyan X-Ray silhouette!
    if (((px.x + px.y) & 1) != 0) discard;
    return float4(0.22, 0.92, 1.0, 0.92);
}
