#pragma once
#include <pa/core/types.h>
#include <pa/renderer/pixel_renderer.h>
#include <pa/renderer/camera.h>
#include <pa/renderer/mesh.h>
#include <pa/anim/skeleton.h>
#include <pa/sim/terrain.h>
#include <pa/sim/combat.h>
#include <pa/platform/audio.h>
#include <json.hpp>
#include <unordered_map>
#include <vector>
#include <string>

namespace pa {

struct StaticProp {
    std::string name;
    std::string meshKey;
    std::string texKey;
    Vec3 pos{0, 0, 0};
    Vec3 rotDeg{0, 0, 0};
    Vec3 scale{1, 1, 1};
    Vec2 uvScale{1, 1};
    Vec4 tint{1, 1, 1, 1};
    uint32_t actorId = 0; // 0 = regular world, 2 = foreground occluder pillar
    float emissive = 0.0f;
    uint32_t flags = 0;   // bit0=water, bit1=foliageSway
    float spinZSpeed = 0.0f; // stepped 12fps gear rotation!
    float spinYSpeed = 0.0f; // floating crystal rotation!
    float bobAmp = 0.0f;
};

struct ScenePointLight {
    std::string name;
    Vec3 pos{0, 1, 0};
    float radius = 5.0f;
    Vec3 color{1.0f, 0.5f, 0.1f};
    float intensity = 1.2f;
    float flickerAmp = 0.0f;
    float flickerSpeed = 12.0f;
};

struct SlashVfx {
    Vec3 pos;
    float dir = 1.0f;
    float size = 2.6f;
    float rotation = 0.0f;
    Vec4 color{0.25f, 0.93f, 1.0f, 1.0f};
    std::string texKey = "vfx_slash_arc";
    int ticksLeft = 10;
    int maxTicks = 10;
};

struct SparkVfx {
    Vec3 pos;
    Vec3 vel;
    Vec4 color{1, 1, 1, 1};
    float size = 0.22f;
    int ticksLeft = 14;
    int maxTicks = 14;
};

struct ShockwaveVfx {
    Vec3 pos;
    float radius = 0.5f;
    float maxRadius = 3.8f;
    Vec4 color{0.4f, 0.95f, 1.0f, 0.9f};
    int ticksLeft = 18;
    int maxTicks = 18;
};

struct DamagePopup {
    Vec3 pos;
    std::string text;
    Vec4 color{1.0f, 0.92f, 0.3f, 1.0f};
    int ticksLeft = 36;
};

struct AfterimageVfx {
    Vec3 pos;
    float yaw = 0.0f;
    AnimPoseType pose = AnimPoseType::Dash;
    float poseTime = 0.0f;
    Vec4 color{0.25f, 0.90f, 1.0f, 0.55f};
    int ticksLeft = 10;
    int maxTicks = 10;
};

class World {
public:
    bool init(D3D12Context& ctx, const std::string& assetRoot, const std::string& dataRoot);
    void shutdown();

    bool loadSceneJSON(const std::string& scenePath);
    bool saveSceneJSON(const std::string& scenePath) const;
    bool loadLoadoutsJSON(const std::string& path);
    bool reloadAssetFile(const std::string& changedPath);

    // Deterministic 60Hz simulation tick
    void stepTick(const VirtualInput& input, AudioSystem* audio, Camera* camera);
    void resetArena();

    // Entity / Equipment manipulation (shared by Human UI & AI Agent API!)
    uint32_t spawnActor(const std::string& kind, const Vec3& pos, const std::string& name = "");
    bool despawnActor(uint32_t actorId);
    bool equipPlayerLoadout(const std::string& loadoutId, uint32_t dyePalette = 0xFFFFFFFFu);
    void triggerAutoComboShowcase();
    void stopAutoComboShowcase() { m_autoComboActive = false; }

    // Submits all 3D props, lights, stepped-12fps skinned characters, 2D pixel VFX, wireframes & HUD
    void submitToRenderer(PixelRenderer& renderer, const Camera& camera);

    // Full JSON telemetry snapshot for AI Agents
    nlohmann::json toStateJSON(const Camera& camera, const PixelRenderer& renderer) const;

    // Accessors
    CombatActor* player();
    const CombatActor* player() const;
    std::vector<CombatActor>& actors() { return m_actors; }
    std::vector<StaticProp>& props() { return m_props; }
    std::vector<ScenePointLight>& lights() { return m_lights; }
    SkillLibrary& skills() { return m_skills; }
    TerrainCollider& terrain() { return m_terrain; }
    const std::unordered_map<std::string, CharacterLoadout>& loadouts() const { return m_loadouts; }

    uint64_t tickCount() const { return m_tickCount; }
    float simTimeSec() const { return static_cast<float>(m_tickCount) / 60.0f; }
    int comboCount() const { return m_comboCount; }
    bool zMagnetEnabled = true;
    bool aiEnemiesActive = true;
    bool autoComboActive() const { return m_autoComboActive; }
    const std::string& currentScenePath() const { return m_scenePath; }
    const std::string& skillsPath() const { return m_skillsPath; }
    const std::string& lastSkillBanner() const { return m_lastSkillBanner; }

    // Asset cache helpers
    const Mesh3D* getMesh(const std::string& key);
    uint32_t getTexSrv(const std::string& key);

private:
    void startSkill(CombatActor& actor, const std::string& skillId, AudioSystem* audio);
    void evaluateActiveHitbox(CombatActor& attacker, const SkillFrameData& sk, AudioSystem* audio, Camera* camera);
    void updateEnemyAI(CombatActor& enemy, const CombatActor& hero);
    void updateAutoComboChoreography(VirtualInput& ioInput);
    void submitActorSkinned(PixelRenderer& renderer, const CombatActor& actor, float simTime, float steppedTime);
    void spawnSparks(const Vec3& pos, int count, const Vec4& c1, const Vec4& c2);

    D3D12Context* m_ctx = nullptr;
    std::string m_assetRoot;
    std::string m_dataRoot;
    std::string m_scenePath;
    std::string m_skillsPath;
    std::string m_loadoutsPath;
    std::string m_skyTexKey = "sky_vista";

    std::unordered_map<std::string, Mesh3D> m_meshes;
    std::unordered_map<std::string, GpuTexture> m_textures;
    std::unordered_map<std::string, CharacterLoadout> m_loadouts;

    TerrainCollider m_terrain;
    SkillLibrary m_skills;
    std::vector<StaticProp> m_props;
    std::vector<ScenePointLight> m_lights;
    std::vector<CombatActor> m_actors;
    std::vector<CombatActor> m_initialActors;

    InputBuffer m_inputBuf;
    std::vector<SlashVfx> m_slashes;
    std::vector<SparkVfx> m_sparks;
    std::vector<ShockwaveVfx> m_shockwaves;
    std::vector<DamagePopup> m_popups;
    std::vector<AfterimageVfx> m_afterimages;

    uint64_t m_tickCount = 0;
    uint32_t m_nextActorId = 10;
    int m_comboCount = 0;
    int m_comboDecayTicks = 0;
    std::string m_lastSkillBanner;

    bool m_autoComboActive = false;
    int m_autoComboTick = 0;
    uint32_t m_rng = 0x51A7F00Du;

    float rand01() {
        m_rng = m_rng * 1664525u + 1013904223u;
        return static_cast<float>((m_rng >> 8) & 0xFFFFFFu) / static_cast<float>(0x1000000u);
    }
};

} // namespace pa
