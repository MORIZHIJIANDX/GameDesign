#include "common.hlsli"

struct VSIn {
    float3 pos   : POSITION;
    float4 color : COLOR0;
};

struct VSOut {
    float4 pos   : SV_Position;
    float4 color : COLOR0;
};

VSOut VSMain(VSIn i) {
    VSOut o;
    o.pos = mul(float4(i.pos, 1.0), gViewProj);
    o.color = i.color;
    return o;
}

float4 PSMain(VSOut i) : SV_Target0 {
    return i.color;
}
