#include "common.hlsli"

struct VSOut {
    float4 pos   : SV_Position;
    float2 uv    : TEXCOORD0;
    float4 color : COLOR0;
    nointerpolation uint texIdx : TEXCOORD1;
};

static const float2 kQuadPos[6] = {
    float2(-0.5, -0.5), float2( 0.5, -0.5), float2( 0.5,  0.5),
    float2(-0.5, -0.5), float2( 0.5,  0.5), float2(-0.5,  0.5)
};
static const float2 kQuadUV[6] = {
    float2(0.0, 1.0), float2(1.0, 1.0), float2(1.0, 0.0),
    float2(0.0, 1.0), float2(1.0, 0.0), float2(0.0, 0.0)
};

VSOut VSMain(uint vid : SV_VertexID, uint iid : SV_InstanceID) {
    VfxQuadGPU q = gVfx[gInstanceIndex + iid];
    float2 corner = kQuadPos[vid];
    float2 uv01 = kQuadUV[vid];
    if ((q.flags & 2u) != 0) uv01.x = 1.0 - uv01.x; // flipX

    VSOut o;
    o.uv = lerp(q.uvRect.xy, q.uvRect.zw, uv01);
    o.color = q.color;
    o.texIdx = q.texIdx;

    if ((q.flags & 1u) != 0) {
        // Screen-space pixel coordinates (0..logicW, 0..logicH) for crisp upright pixel HUD!
        uv01.y = 1.0 - uv01.y;
        o.uv = lerp(q.uvRect.xy, q.uvRect.zw, uv01);
        float2 pxPos = q.posSize.xy + (corner + float2(0.5, 0.5)) * q.sizeXY;
        float2 ndc = float2(
            (pxPos.x * gScreenInfo.z) * 2.0 - 1.0,
            1.0 - (pxPos.y * gScreenInfo.w) * 2.0
        );
        o.pos = float4(ndc, 0.0, 1.0);
    } else if ((q.flags & 8u) != 0) {
        // Ground-flat XZ quad (shockwaves, ground rings, ground shadows!)
        float c = cos(q.rotation), s = sin(q.rotation);
        float2 sz = corner * q.sizeXY * q.posSize.w;
        float2 rotXZ = float2(sz.x * c - sz.y * s, sz.x * s + sz.y * c);
        float3 wp = q.posSize.xyz + float3(rotXZ.x, 0.0, rotXZ.y);
        o.pos = mul(float4(wp, 1.0), gViewProj);
    } else {
        // World-space camera-facing billboard pixel VFX (slash arcs, hit sparks, floating numbers!)
        float c = cos(q.rotation), s = sin(q.rotation);
        float2 sz = corner * q.sizeXY * q.posSize.w;
        float2 r = float2(sz.x * c - sz.y * s, sz.x * s + sz.y * c);
        float3 camRight = float3(gView._11, gView._21, gView._31);
        float3 camUp    = float3(gView._12, gView._22, gView._32);
        float3 wp = q.posSize.xyz + camRight * r.x + camUp * r.y;
        o.pos = mul(float4(wp, 1.0), gViewProj);
    }
    return o;
}

float4 PSMain(VSOut i) : SV_Target0 {
    float4 col = i.color;
    if (i.texIdx != 0xFFFFFFFFu) {
        float4 t = gTex2D[i.texIdx].Sample(gPointClamp, i.uv);
        col *= t;
    }
    if (col.a < 0.05) discard;
    return col;
}
