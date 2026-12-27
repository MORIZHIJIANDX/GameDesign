#pragma once
#include <pa/core/types.h>
#include <array>
#include <string>
#include <vector>

namespace pa {

// Standardized 14-bone 5-head humanoid skeleton shared across all 9-slot modular gear & animations!
enum BoneId : uint32_t {
    BONE_ROOT = 0,
    BONE_PELVIS = 1,
    BONE_TORSO = 2,
    BONE_HEAD = 3,
    BONE_ARM_L = 4,
    BONE_FOREARM_L = 5,
    BONE_ARM_R = 6,
    BONE_FOREARM_R = 7,
    BONE_WEAPON_R = 8,
    BONE_LEG_L = 9,
    BONE_SHIN_L = 10,
    BONE_LEG_R = 11,
    BONE_SHIN_R = 12,
    BONE_CAPE_1 = 13,
    BONE_CAPE_2 = 14,
    BONE_COUNT = 15
};

enum class AnimPoseType {
    Idle,
    Run,
    Dash,
    Jump,
    Swing1,
    Swing2,
    Swing3,
    Uppercut,
    AirSlash,
    DiveSlam,
    DrawSlash,
    Hitstun,
    AirborneTumble
};

struct SkeletonPose {
    std::array<Mat4, BONE_COUNT> skinMatrices{};
    std::array<Mat4, BONE_COUNT> worldBones{};
};

// Procedural + Stepped-12fps skeletal evaluator (zero smooth 3D plastic feel when stepped12fps == true!)
class HumanoidSkeleton {
public:
    static SkeletonPose evaluate(AnimPoseType pose, float poseTimeSec, float globalTimeSec, bool stepped12fps, float facingSign = 1.0f);
    // Quantizes exploration yaw to 8 discrete angles (every 45°), or returns raw yaw
    static float resolveRenderYaw(float rawYawRad, bool inCombatAction, float combatFacingX, bool snap8Dir);
};

// 9-Slot Modular Equipment Loadout (loaded from JSON, hot-swappable at runtime!)
struct GearSlotItem {
    std::string meshKey;
    std::string texKey;
    Vec4 tint{1, 1, 1, 1};
    float emissive = 0.0f;
    bool useDye = true;
    uint32_t hideBodyMask = 0;
};

struct CharacterLoadout {
    std::string id;
    std::string displayName;
    uint32_t dyePalette = 0; // 0=Default, 1..5=Dye LUT
    Vec3 weaponLightColor{0.25f, 0.92f, 1.0f};
    std::string slashColorHex = "#38e8ff";
    Vec4 slashColor{0.24f, 0.93f, 1.0f, 1.0f};
    GearSlotItem body;       // Slot 0
    GearSlotItem legs;       // Slot 1
    GearSlotItem torso;      // Slot 2
    GearSlotItem pauldrons;  // Slot 3
    GearSlotItem cape;       // Slot 4
    GearSlotItem head;       // Slot 5
    GearSlotItem belt;       // Slot 6
    GearSlotItem weapon;     // Slot 7
    GearSlotItem drone;      // Slot 8 (independent hovering magitech companion)
};

} // namespace pa
