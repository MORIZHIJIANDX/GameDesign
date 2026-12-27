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

float4 PSMain(VSOut i) : SV_Target0 {
    uint colorIdx  = gAux0;
    uint depthIdx  = gAux1;
    uint normalIdx = gAux2;
    uint actorIdx  = gAux3;

    int2 px = int2(i.pos.xy);
    int2 maxPx = int2(gScreenInfo.xy) - int2(1, 1);
    float4 col = gTex2D[colorIdx].Load(int3(px, 0));

    if (gSubpixelInfo.z < 0.5) {
        return col;
    }

    uint idC = gTexUInt[actorIdx].Load(int3(px, 0)).r;
    float dC = gTex2D[depthIdx].Load(int3(px, 0)).r;
    float3 nC = gTex2D[normalIdx].Load(int3(px, 0)).xyz * 2.0 - 1.0;

    int2 nCoords[4] = {
        clamp(px + int2(-1, 0), int2(0, 0), maxPx),
        clamp(px + int2( 1, 0), int2(0, 0), maxPx),
        clamp(px + int2( 0,-1), int2(0, 0), maxPx),
        clamp(px + int2( 0, 1), int2(0, 0), maxPx)
    };

    // Characters & monsters have actorId >= 1 and != 2 (2 is foreground stone pillar occluder)
    bool isCharC = (idC >= 1u && idC != 2u);

    if (!isCharC) {
        // Depth-aware 1px outer silhouette: ONLY outline if neighboring character is in FRONT of this background pixel!
        // Prevents hero black outline from bleeding onto the front of an occluding stone pillar!
        [unroll]
        for (int k = 0; k < 4; ++k) {
            uint idN = gTexUInt[actorIdx].Load(int3(nCoords[k], 0)).r;
            if (idN >= 1u && idN != 2u) {
                float dN = gTex2D[depthIdx].Load(int3(nCoords[k], 0)).r;
                if (dN < dC + 0.0008) {
                    return float4(0.085, 0.085, 0.145, 1.0); // Crisp 60/70 DNF 1px dark outline!
                }
            }
        }
        return col;
    } else {
        // Inside character: subtle depth/normal crease line (arms/sword crossing chest, different actors overlapping)
        float maxDepthDiff = 0.0;
        float minNormalDot = 1.0;
        bool diffActorCloser = false;
        [unroll]
        for (int k = 0; k < 4; ++k) {
            uint idN = gTexUInt[actorIdx].Load(int3(nCoords[k], 0)).r;
            float dN = gTex2D[depthIdx].Load(int3(nCoords[k], 0)).r;
            if (idN != idC && idN >= 1u && idN != 2u && dN < dC) {
                diffActorCloser = true;
            }
            if (idN == idC) {
                maxDepthDiff = max(maxDepthDiff, dC - dN);
                float3 nN = gTex2D[normalIdx].Load(int3(nCoords[k], 0)).xyz * 2.0 - 1.0;
                minNormalDot = min(minNormalDot, dot(nC, nN));
            }
        }
        if (diffActorCloser) {
            return float4(0.085, 0.085, 0.145, 1.0);
        }
        if (maxDepthDiff > 0.0022 || minNormalDot < 0.25) {
            return float4(col.rgb * 0.56, 1.0); // Subtle crisp internal pixel crease!
        }
        return col;
    }
}
