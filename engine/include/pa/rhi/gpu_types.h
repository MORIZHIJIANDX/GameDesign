#pragma once
#include <pa/core/types.h>
#include <cstdint>

namespace pa {

// Unified 72-byte vertex layout for ALL static & skinned 3D pixel meshes
struct Vertex3D {
    float pos[3];
    float normal[3];
    float uv[2];
    float color[4];
    uint16_t joints[4];
    float weights[4];
};
static_assert(sizeof(Vertex3D) == 72, "Vertex3D must be 72 bytes");

struct PointLightGPU {
    float pos[3];
    float radius;
    float color[3];
    float intensity;
};
static_assert(sizeof(PointLightGPU) == 32, "PointLightGPU must be 32 bytes");

struct alignas(256) FrameCB {
    Mat4 viewProj;
    Mat4 view;
    Mat4 proj;
    float cameraPos[4];      // xyz = eye, w = pitchRad
    float sunDir[4];         // xyz = dir to sun, w = sunIntensity
    float skyHorizon[4];     // x = horizonY_uv, y = camX_parallax, z = time, w = stepped12Time
    float screenInfo[4];     // x = logicW, y = logicH, z = 1/logicW, w = 1/logicH
    float subpixelInfo[4];   // x = subOffX_uv, y = subOffY_uv, z = outlineOn, w = xrayOn
    float renderFlags[4];    // x = toonSteps, y = ambientCool, z = pointLightCount, w = skyTexIdx (as float/uint)
    PointLightGPU pointLights[8];
};

// 8 DWORD Root Constants (b0, space0)
struct DrawRootConstants {
    uint32_t instanceIndex = 0;
    uint32_t aux0 = 0;
    uint32_t aux1 = 0;
    uint32_t aux2 = 0;
    uint32_t aux3 = 0;
    uint32_t aux4 = 0;
    float param0 = 0.0f;
    float param1 = 0.0f;
};
static_assert(sizeof(DrawRootConstants) == 32, "DrawRootConstants must be 32 bytes");

// Per-draw structured buffer element (t0, space0)
struct DrawInstanceGPU {
    Mat4 world;
    float baseColor[4];
    float uvTransform[4];    // xy = scale, zw = offset
    uint32_t albedoTexIdx;   // 0xFFFFFFFF = untextured vertex color only
    uint32_t paletteLutIdx;  // 0 = none, >0 = dye LUT tint index
    uint32_t boneOffset;     // 0xFFFFFFFF = static mesh, else bone start in gBones
    uint32_t actorId;        // 0 = static world, 1 = hero, 2 = occluder pillar, 3..254 = monsters/NPCs
    float flashWhite;        // 0..1 hit flash
    float emissive;          // 0..1 bypasses shadow darkening
    float hueShiftStrength;  // 0..1
    uint32_t flags;          // bit0=water, bit1=foliageSway, bit2=groundShadow, bit3=useDyeTint
};
static_assert(sizeof(DrawInstanceGPU) == 128, "DrawInstanceGPU must be 128 bytes");

// 2D Stepped-Pixel VFX / HUD / Wireframe Quad instance (t1, space0)
struct VfxQuadGPU {
    float posSize[4];        // xyz = world pos (or screen px xy, z=0), w = scale
    float color[4];          // rgba
    float uvRect[4];         // u0, v0, u1, v1
    float sizeXY[2];         // width, height (world meters or screen logic pixels)
    float rotation;          // radians
    uint32_t texIdx;         // 0xFFFFFFFF = solid colored pixel quad
    uint32_t flags;          // bit0=screenSpacePx, bit1=flipX, bit2=depthTest, bit3=groundFlatXZ
    float pad[3];
};
static_assert(sizeof(VfxQuadGPU) == 80, "VfxQuadGPU must be 80 bytes");

constexpr uint32_t INVALID_TEX_IDX = 0xFFFFFFFFu;
constexpr uint32_t STATIC_BONE_OFFSET = 0xFFFFFFFFu;

} // namespace pa
