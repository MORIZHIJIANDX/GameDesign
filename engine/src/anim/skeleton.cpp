#include <pa/anim/skeleton.h>
#include <cmath>

namespace pa {

// Bind-pose bone rest positions (matching our procedural 5-head .glb modular rig!)
static const Vec3 kRestPos[BONE_COUNT] = {
    { 0.00f, 0.00f,  0.00f}, // ROOT
    { 0.00f, 0.72f,  0.00f}, // PELVIS
    { 0.00f, 0.84f,  0.00f}, // TORSO
    { 0.00f, 1.38f,  0.02f}, // HEAD
    {-0.33f, 1.26f,  0.00f}, // ARM_L
    {-0.35f, 1.00f,  0.00f}, // FOREARM_L
    { 0.33f, 1.26f,  0.00f}, // ARM_R
    { 0.35f, 1.00f,  0.00f}, // FOREARM_R
    { 0.35f, 0.78f,  0.10f}, // WEAPON_R
    {-0.14f, 0.70f,  0.00f}, // LEG_L
    {-0.14f, 0.36f,  0.00f}, // SHIN_L
    { 0.14f, 0.70f,  0.00f}, // LEG_R
    { 0.14f, 0.36f,  0.00f}, // SHIN_R
    { 0.00f, 1.28f, -0.16f}, // CAPE_1
    { 0.00f, 0.88f, -0.22f}  // CAPE_2
};

static const int kParent[BONE_COUNT] = {
    -1, // ROOT
     0, // PELVIS
     1, // TORSO
     2, // HEAD
     2, // ARM_L
     4, // FOREARM_L
     2, // ARM_R
     6, // FOREARM_R
     7, // WEAPON_R
     1, // LEG_L
     9, // SHIN_L
     1, // LEG_R
    11, // SHIN_R
     2, // CAPE_1
    13  // CAPE_2
};

SkeletonPose HumanoidSkeleton::evaluate(AnimPoseType pose, float poseTimeSec, float globalTimeSec, bool stepped12fps, float /*facingSign*/) {
    // Hard 12fps keyframe quantization eliminates smooth 3D plastic feel!
    float t = stepped12fps ? (std::floor(poseTimeSec * 12.0f) / 12.0f) : poseTimeSec;
    float gt = stepped12fps ? (std::floor(globalTimeSec * 12.0f) / 12.0f) : globalTimeSec;

    std::array<Vec3, BONE_COUNT> localRot{}; // Euler pitch(x), yaw(y), roll(z)
    std::array<Vec3, BONE_COUNT> localOff{};

    // Baseline cape flutter
    float capeBase = 0.24f + std::sin(gt * 7.5f) * 0.16f;
    localRot[BONE_CAPE_1].x = capeBase;
    localRot[BONE_CAPE_2].x = 0.22f + std::sin(gt * 7.5f - 1.1f) * 0.22f;

    switch (pose) {
        case AnimPoseType::Idle: {
            float breath = std::sin(gt * 3.8f);
            localOff[BONE_PELVIS].y = breath * 0.03f;
            localRot[BONE_TORSO].x = 0.05f + breath * 0.03f;
            localRot[BONE_ARM_L] = {0.18f, 0.0f, -0.18f};
            localRot[BONE_FOREARM_L].x = -0.35f;
            localRot[BONE_ARM_R] = {0.22f, 0.0f, 0.16f};
            localRot[BONE_FOREARM_R].x = -0.45f;
            localRot[BONE_WEAPON_R] = {0.20f, 0.0f, 0.08f};
            break;
        }
        case AnimPoseType::Run: {
            float s = std::sin(t * 11.0f);
            float c = std::cos(t * 11.0f);
            localOff[BONE_PELVIS].y = std::abs(s) * 0.09f - 0.03f;
            localRot[BONE_TORSO] = {0.24f, s * 0.18f, 0.0f};
            localRot[BONE_HEAD].y = -s * 0.14f;
            localRot[BONE_LEG_L].x = s * 0.78f;
            localRot[BONE_SHIN_L].x = std::max(0.0f, -c) * 0.65f;
            localRot[BONE_LEG_R].x = -s * 0.78f;
            localRot[BONE_SHIN_R].x = std::max(0.0f, c) * 0.65f;
            localRot[BONE_ARM_L] = {-s * 0.70f, 0.0f, -0.15f};
            localRot[BONE_FOREARM_L].x = -0.55f;
            localRot[BONE_ARM_R] = {s * 0.55f + 0.25f, 0.0f, 0.20f};
            localRot[BONE_FOREARM_R].x = -0.45f;
            localRot[BONE_CAPE_1].x = 0.68f + std::sin(gt * 11.0f) * 0.20f;
            localRot[BONE_CAPE_2].x = 0.35f + std::sin(gt * 11.0f - 0.9f) * 0.25f;
            break;
        }
        case AnimPoseType::Dash: {
            localOff[BONE_PELVIS].y = -0.10f;
            localRot[BONE_TORSO] = {0.48f, 0.12f, 0.0f};
            localRot[BONE_HEAD].x = -0.35f;
            localRot[BONE_LEG_L].x = -0.75f;
            localRot[BONE_LEG_R].x = 0.72f;
            localRot[BONE_SHIN_R].x = 0.65f;
            localRot[BONE_ARM_L] = {0.75f, 0.0f, -0.25f};
            localRot[BONE_ARM_R] = {0.85f, 0.0f, 0.28f};
            localRot[BONE_CAPE_1].x = 1.15f;
            localRot[BONE_CAPE_2].x = 0.25f;
            break;
        }
        case AnimPoseType::Jump: {
            localRot[BONE_TORSO].x = 0.14f;
            localRot[BONE_LEG_L].x = -0.55f;
            localRot[BONE_SHIN_L].x = 0.85f;
            localRot[BONE_LEG_R].x = 0.28f;
            localRot[BONE_SHIN_R].x = 0.45f;
            localRot[BONE_ARM_L] = {-0.65f, 0.0f, -0.45f};
            localRot[BONE_ARM_R] = {-0.45f, 0.0f, 0.40f};
            localRot[BONE_CAPE_1].x = 0.85f;
            break;
        }
        case AnimPoseType::Swing1: {
            float u = clampf(t / 0.22f, 0.0f, 1.0f);
            float sw = -1.25f + u * 2.45f;
            localOff[BONE_PELVIS].y = -0.06f;
            localRot[BONE_TORSO] = {0.22f, sw * 0.75f, 0.0f};
            localRot[BONE_HEAD].y = -sw * 0.45f;
            localRot[BONE_ARM_R] = {-0.85f + u * 1.95f, sw * 0.45f, 0.55f};
            localRot[BONE_FOREARM_R].x = -0.25f;
            localRot[BONE_WEAPON_R] = {0.55f, 0.0f, 0.25f};
            localRot[BONE_ARM_L] = {0.45f, 0.0f, -0.45f};
            localRot[BONE_LEG_L].x = -0.45f;
            localRot[BONE_LEG_R].x = 0.45f;
            localRot[BONE_CAPE_1].x = 0.85f;
            break;
        }
        case AnimPoseType::Swing2: {
            float u = clampf(t / 0.22f, 0.0f, 1.0f);
            float sw = 1.20f - u * 2.40f;
            localOff[BONE_PELVIS].y = -0.05f;
            localRot[BONE_TORSO] = {0.18f, sw * 0.75f, 0.0f};
            localRot[BONE_ARM_R] = {0.95f - u * 2.15f, sw * 0.40f, 0.45f};
            localRot[BONE_WEAPON_R] = {0.45f, 0.0f, -0.20f};
            localRot[BONE_ARM_L] = {-0.35f, 0.0f, -0.50f};
            localRot[BONE_LEG_L].x = 0.40f;
            localRot[BONE_LEG_R].x = -0.45f;
            localRot[BONE_CAPE_1].x = 0.90f;
            break;
        }
        case AnimPoseType::Swing3:
        case AnimPoseType::DrawSlash: {
            float dur = (pose == AnimPoseType::DrawSlash) ? 0.34f : 0.28f;
            float u = clampf(t / dur, 0.0f, 1.0f);
            float snap = (u < 0.22f) ? 0.0f : clampf((u - 0.22f) / 0.35f, 0.0f, 1.0f);
            localOff[BONE_PELVIS].y = -0.14f;
            localRot[BONE_TORSO] = {0.36f, -1.25f + snap * 2.65f, 0.0f};
            localRot[BONE_HEAD].y = -(-1.25f + snap * 2.65f) * 0.55f;
            localRot[BONE_ARM_R] = {-0.25f + snap * 0.65f, -0.95f + snap * 2.25f, 1.15f};
            localRot[BONE_WEAPON_R] = {0.85f, 0.0f, 0.45f};
            localRot[BONE_ARM_L] = {0.55f, 0.0f, -0.60f};
            localRot[BONE_LEG_L].x = -0.62f;
            localRot[BONE_LEG_R].x = 0.55f;
            localRot[BONE_CAPE_1].x = 1.25f;
            break;
        }
        case AnimPoseType::Uppercut: {
            float u = clampf(t / 0.26f, 0.0f, 1.0f);
            localOff[BONE_PELVIS].y = u * 0.14f - 0.06f;
            localRot[BONE_TORSO] = {-0.22f * u + 0.18f * (1.0f - u), -0.55f + u * 1.15f, 0.0f};
            localRot[BONE_ARM_R] = {0.85f - u * 2.85f, 0.0f, 0.25f};
            localRot[BONE_WEAPON_R].x = 0.25f - u * 0.85f;
            localRot[BONE_ARM_L] = {0.45f, 0.0f, -0.45f};
            localRot[BONE_LEG_L].x = -0.35f;
            localRot[BONE_LEG_R].x = 0.42f;
            localRot[BONE_CAPE_1].x = 0.75f;
            break;
        }
        case AnimPoseType::AirSlash: {
            float u = clampf(t / 0.20f, 0.0f, 1.0f);
            localRot[BONE_TORSO] = {0.15f, -1.10f + u * 2.20f, 0.0f};
            localRot[BONE_ARM_R] = {-1.15f + u * 2.40f, 0.0f, 0.65f};
            localRot[BONE_LEG_L].x = -0.50f;
            localRot[BONE_SHIN_L].x = 0.80f;
            localRot[BONE_LEG_R].x = 0.35f;
            localRot[BONE_CAPE_1].x = 1.10f;
            break;
        }
        case AnimPoseType::DiveSlam: {
            localRot[BONE_TORSO] = {0.55f, 0.0f, 0.0f};
            localRot[BONE_ARM_R] = {-0.25f, 0.0f, 0.15f};
            localRot[BONE_ARM_L] = {-0.45f, 0.0f, -0.35f};
            localRot[BONE_WEAPON_R] = {1.35f, 0.0f, 0.0f}; // Sword pointed straight downward!
            localRot[BONE_LEG_L].x = -0.45f;
            localRot[BONE_LEG_R].x = 0.45f;
            localRot[BONE_CAPE_1].x = 1.50f;
            break;
        }
        case AnimPoseType::Hitstun: {
            localRot[BONE_TORSO] = {-0.38f, 0.20f, 0.15f};
            localRot[BONE_HEAD].x = -0.25f;
            localRot[BONE_ARM_L] = {-0.80f, 0.0f, -0.75f};
            localRot[BONE_ARM_R] = {-0.75f, 0.0f, 0.75f};
            break;
        }
        case AnimPoseType::AirborneTumble: {
            float spin = t * 9.5f;
            localRot[BONE_PELVIS] = {spin, 0.0f, 0.25f};
            localRot[BONE_ARM_L] = {-1.1f, 0.0f, -0.9f};
            localRot[BONE_ARM_R] = {-1.1f, 0.0f, 0.9f};
            localRot[BONE_LEG_L].x = -0.6f;
            localRot[BONE_LEG_R].x = 0.5f;
            break;
        }
    }

    SkeletonPose out{};
    for (uint32_t i = 0; i < BONE_COUNT; ++i) {
        Vec3 relPos = kRestPos[i];
        if (kParent[i] >= 0) {
            relPos = relPos - kRestPos[kParent[i]];
        }
        relPos = relPos + localOff[i];

        Mat4 localM = Mat4::TRS(relPos, localRot[i], {1.0f, 1.0f, 1.0f});
        if (kParent[i] >= 0) {
            out.worldBones[i] = localM * out.worldBones[kParent[i]];
        } else {
            out.worldBones[i] = localM;
        }
        // Skin matrix = InverseBindPose (translation by -restPos) * WorldBone
        Mat4 invBind = Mat4::translation({-kRestPos[i].x, -kRestPos[i].y, -kRestPos[i].z});
        out.skinMatrices[i] = invBind * out.worldBones[i];
    }
    return out;
}

float HumanoidSkeleton::resolveRenderYaw(float rawYawRad, bool inCombatAction, float combatFacingX, bool snap8Dir) {
    if (inCombatAction) {
        // Combat locks cleanly to Left (-90°) or Right (+90°) DNF sweeping axis!
        return (combatFacingX >= 0.0f) ? (PI * 0.5f) : (-PI * 0.5f);
    }
    if (snap8Dir) {
        constexpr float step = PI * 0.25f; // 45 degrees (8 discrete directions!)
        return std::round(rawYawRad / step) * step;
    }
    return rawYawRad;
}

} // namespace pa
