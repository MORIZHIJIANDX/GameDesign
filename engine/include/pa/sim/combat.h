#pragma once
#include <pa/core/types.h>
#include <pa/anim/skeleton.h>
#include <string>
#include <vector>
#include <unordered_map>

namespace pa {

struct SkillFrameData {
    std::string id;
    AnimPoseType animPose = AnimPoseType::Swing1;
    int totalTicks = 16;
    int cancelableFromTick = 10;
    int activeStartTick = 4;
    int activeEndTick = 9;
    int hitstopTicks = 3;
    float selfVelX = 2.0f;
    float selfVelY = 0.0f;
    float hitboxOffsetX = 1.25f;
    float hitboxHalfX = 1.20f;
    float hitboxHalfZ = 1.55f;
    float hitboxYMin = -0.4f;
    float hitboxYMax = 2.2f;
    float damage = 45.0f;
    float launchVy = 0.5f;
    float knockbackX = 1.0f;
    float zMagnetPull = 0.55f;
    int hitstunTicks = 24;
    int whiteFlashTicks = 2;
    float cameraShake = 1.6f;
    float slashSize = 2.4f;
    bool airOnly = false;
    bool isDiveSlam = false;
};

struct VirtualInput {
    float moveX = 0.0f;
    float moveZ = 0.0f;
    bool attackPressed = false;
    bool launchPressed = false;
    bool jumpPressed = false;
    bool drawSlashPressed = false;
    bool dashDown = false;
};

struct InputBuffer {
    int attackTicks = 0;
    int launchTicks = 0;
    int jumpTicks = 0;
    int drawSlashTicks = 0;

    void feed(const VirtualInput& in, int bufferLen = 7) {
        if (in.attackPressed)    attackTicks = bufferLen;
        if (in.launchPressed)    launchTicks = bufferLen;
        if (in.jumpPressed)      jumpTicks = bufferLen;
        if (in.drawSlashPressed) drawSlashTicks = bufferLen;
    }
    void tickDecay() {
        if (attackTicks > 0) --attackTicks;
        if (launchTicks > 0) --launchTicks;
        if (jumpTicks > 0) --jumpTicks;
        if (drawSlashTicks > 0) --drawSlashTicks;
    }
};

struct CombatActor {
    uint32_t id = 1;
    std::string name;
    std::string kind = "hero"; // "hero", "goblin", "sentinel", "npc"
    bool isPlayer = false;
    bool alive = true;

    Vec3 pos{0, 0, 0};
    Vec3 vel{0, 0, 0};
    float groundY = 0.0f;
    bool onGround = true;
    float radius = 0.42f;
    float height = 1.75f;

    float rawYaw = PI * 0.5f;
    float facingX = 1.0f; // +1 right, -1 left
    float walkTime = 0.0f;
    bool isMoving = false;

    float hp = 1000.0f;
    float maxHp = 1000.0f;
    float mp = 100.0f;
    float maxMp = 100.0f;

    // 60Hz Frame-Data State Machine
    std::string currentSkillId;
    int skillTick = 0;
    int comboChainStage = 0; // 0, 1, 2 for 3-hit sweep
    int comboWindowTicks = 0;
    int airSlashesLeft = 3;
    int dashTicks = 0;

    int hitstopTicks = 0;
    int hitstunTicks = 0;
    int flashWhiteTicks = 0;
    int juggleHits = 0;
    int knockdownTicks = 0;
    float aiCooldown = 0.0f;
    Vec3 homePos{0, 0, 0};

    std::vector<uint32_t> hitTargetsThisSwing;
    std::string loadoutId = "rune_knight";
    uint32_t dyePalette = 0;

    bool inSkill() const { return !currentSkillId.empty(); }
};

class SkillLibrary {
public:
    bool loadFromJSON(const std::string& path);
    void loadDefaults();
    const SkillFrameData* find(const std::string& id) const;
    std::unordered_map<std::string, SkillFrameData>& all() { return m_skills; }
    const std::unordered_map<std::string, SkillFrameData>& all() const { return m_skills; }
    bool saveToJSON(const std::string& path) const;

private:
    std::unordered_map<std::string, SkillFrameData> m_skills;
};

} // namespace pa
