#pragma once
#include <pa/core/types.h>

namespace pa {

struct CameraParams {
    float pitchDeg = 18.0f;       // Golden DNF/Open-World range: 15°..22°
    float fovDeg = 42.0f;         // Vertical FOV
    float distance = 11.2f;       // Distance from focus point to eye
    float focusHeight = 1.25f;    // Vertical offset above hero ground height
    float lookAheadX = 1.15f;     // Horizontal combat look-ahead
    float followStiffness = 6.5f;
    bool texelSnap = true;        // Suppresses 3D pixel shimmering!
    bool overrideFree = false;    // For AI-agent beauty shots / free inspection
    Vec3 freeFocus{0.0f, 1.2f, 0.0f};
};

class Camera {
public:
    CameraParams params{};

    void snapTo(const Vec3& focus);
    void update(float dt, const Vec3& playerPos, float groundY, float facingDirX);
    void addShake(float strength);

    // Computes View, Proj, ViewProj, horizon UV, and subpixel Texel-Snap compensation
    void buildMatrices(uint32_t logicW, uint32_t logicH,
                       Mat4& outView, Mat4& outProj, Mat4& outViewProj,
                       Vec3& outEye, float& outHorizonUV,
                       Vec2& outSubpixelUV) const;

    const Vec3& focus() const { return m_focus; }

private:
    Vec3 m_focus{0.0f, 1.2f, 0.0f};
    float m_shake = 0.0f;
    float m_shakePhase = 0.0f;
};

} // namespace pa
