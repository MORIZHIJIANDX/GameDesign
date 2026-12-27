#include <pa/renderer/camera.h>
#include <cmath>

namespace pa {

void Camera::snapTo(const Vec3& focus) {
    m_focus = focus;
}

void Camera::addShake(float strength) {
    m_shake = std::max(m_shake, strength);
}

void Camera::update(float dt, const Vec3& playerPos, float groundY, float facingDirX) {
    if (m_shake > 0.001f) {
        m_shake = std::max(0.0f, m_shake - dt * 18.0f);
        m_shakePhase += dt * 75.0f;
    }

    if (params.overrideFree) {
        m_focus = params.freeFocus;
        return;
    }

    // Smoothly track hero ground height + only 22% of jump offset so jumps feel crisp without camera sickness!
    float jumpDelta = std::max(0.0f, playerPos.y - groundY);
    Vec3 target{
        playerPos.x + facingDirX * params.lookAheadX,
        groundY + params.focusHeight + jumpDelta * 0.22f,
        playerPos.z + 0.35f
    };

    float alpha = 1.0f - std::exp(-params.followStiffness * dt);
    m_focus.x = lerpf(m_focus.x, target.x, alpha);
    m_focus.y = lerpf(m_focus.y, target.y, alpha);
    m_focus.z = lerpf(m_focus.z, target.z, alpha);
}

void Camera::buildMatrices(uint32_t logicW, uint32_t logicH,
                           Mat4& outView, Mat4& outProj, Mat4& outViewProj,
                           Vec3& outEye, float& outHorizonUV,
                           Vec2& outSubpixelUV) const {
    using namespace DirectX;

    float pitch = clampf(params.pitchDeg, 8.0f, 55.0f) * DEG2RAD;
    float fov = clampf(params.fovDeg, 25.0f, 75.0f) * DEG2RAD;
    float aspect = static_cast<float>(logicW) / static_cast<float>(std::max(1u, logicH));

    Vec3 focus = m_focus;
    if (m_shake > 0.01f) {
        focus.x += std::sin(m_shakePhase) * m_shake * 0.055f;
        focus.y += std::cos(m_shakePhase * 1.37f) * m_shake * 0.045f;
    }

    // World units per logic pixel at hero plane (distance = params.distance)
    float halfHWorld = std::tan(fov * 0.5f) * params.distance;
    float worldPerPx = (2.0f * halfHWorld) / static_cast<float>(std::max(1u, logicH));

    outSubpixelUV = {0.0f, 0.0f};
    if (params.texelSnap && worldPerPx > 1e-5f) {
        // Snap camera focus along camera X and camera-up axis for zero shimmering!
        float snappedX = std::round(focus.x / worldPerPx) * worldPerPx;
        float remX = focus.x - snappedX;

        // Camera vertical movement projects onto screen Y via cos(pitch) & sin(pitch)
        float camAxisY = focus.y * std::cos(pitch) + focus.z * std::sin(pitch);
        float snappedAxisY = std::round(camAxisY / worldPerPx) * worldPerPx;
        float remAxisY = camAxisY - snappedAxisY;

        focus.x = snappedX;
        focus.y -= remAxisY * std::cos(pitch);
        focus.z -= remAxisY * std::sin(pitch);

        // Compensate the truncated subpixel remainder cleanly during Pass 6 Blit!
        outSubpixelUV.x = (remX / worldPerPx) / static_cast<float>(logicW);
        outSubpixelUV.y = -(remAxisY / worldPerPx) / static_cast<float>(logicH);
    }

    // Left-handed DirectX world: +X East, +Y Up, +Z North (into screen)
    outEye = {
        focus.x,
        focus.y + std::sin(pitch) * params.distance,
        focus.z - std::cos(pitch) * params.distance
    };

    XMVECTOR eyeV = XMVectorSet(outEye.x, outEye.y, outEye.z, 1.0f);
    XMVECTOR atV  = XMVectorSet(focus.x, focus.y, focus.z, 1.0f);
    XMVECTOR upV  = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);

    XMMATRIX viewXM = XMMatrixLookAtLH(eyeV, atV, upV);
    XMMATRIX projXM = XMMatrixPerspectiveFovLH(fov, aspect, 0.4f, 180.0f);
    XMMATRIX vpXM = XMMatrixMultiply(viewXM, projXM);

    outView = Mat4::fromXM(viewXM);
    outProj = Mat4::fromXM(projXM);
    outViewProj = Mat4::fromXM(vpXM);

    // Horizon screen UV Y (0=top, 1=bottom): infinite horizontal ray at pitch below eye
    float tanPitch = std::tan(pitch);
    float tanHalfFov = std::tan(fov * 0.5f);
    float ndcHorizonY = tanPitch / tanHalfFov; // +Y in NDC
    outHorizonUV = 0.5f - ndcHorizonY * 0.5f;
}

} // namespace pa
