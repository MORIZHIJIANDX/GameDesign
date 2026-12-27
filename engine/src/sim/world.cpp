#include <pa/sim/world.h>
#include <pa/core/log.h>
#include <fstream>
#include <filesystem>
#include <cmath>
#include <algorithm>

namespace pa {

static Vec3 readVec3(const nlohmann::json& j, const Vec3& def = {0, 0, 0}) {
    if (!j.is_array() || j.size() < 3) return def;
    return {j[0].get<float>(), j[1].get<float>(), j[2].get<float>()};
}
static Vec4 readVec4(const nlohmann::json& j, const Vec4& def = {1, 1, 1, 1}) {
    if (!j.is_array() || j.size() < 3) return def;
    return {j[0].get<float>(), j[1].get<float>(), j[2].get<float>(), (j.size() >= 4) ? j[3].get<float>() : 1.0f};
}

bool World::init(D3D12Context& ctx, const std::string& assetRoot, const std::string& dataRoot) {
    m_ctx = &ctx;
    m_assetRoot = assetRoot;
    m_dataRoot = dataRoot;
    m_skillsPath = dataRoot + "/skills.json";
    m_loadoutsPath = dataRoot + "/loadouts.json";

    if (!m_skills.loadFromJSON(m_skillsPath)) {
        m_skills.loadDefaults();
    }
    loadLoadoutsJSON(m_loadoutsPath);
    return true;
}

void World::shutdown() {
    if (!m_ctx) return;
    m_ctx->waitForGPU();
    for (auto& [k, m] : m_meshes) m.release();
    for (auto& [k, t] : m_textures) t.release();
    m_meshes.clear();
    m_textures.clear();
    m_ctx = nullptr;
}

const Mesh3D* World::getMesh(const std::string& key) {
    if (key.empty()) return nullptr;
    auto it = m_meshes.find(key);
    if (it != m_meshes.end()) return it->second.valid() ? &it->second : nullptr;

    std::string path = m_assetRoot + "/meshes/" + key + ".glb";
    if (!std::filesystem::exists(path)) {
        logWarn("Mesh not found: " + path);
        m_meshes[key] = Mesh3D{};
        return nullptr;
    }
    Mesh3D m = MeshLoader::loadGLB(*m_ctx, path);
    auto [ins, _] = m_meshes.emplace(key, std::move(m));
    return ins->second.valid() ? &ins->second : nullptr;
}

uint32_t World::getTexSrv(const std::string& key) {
    if (key.empty()) return INVALID_TEX_IDX;
    auto it = m_textures.find(key);
    if (it != m_textures.end()) return it->second.srvIndex;

    std::string path = m_assetRoot + "/textures/" + key + ".png";
    if (!std::filesystem::exists(path)) {
        logWarn("Texture not found: " + path);
        return INVALID_TEX_IDX;
    }
    GpuTexture t = m_ctx->loadTextureFromPNG(path);
    uint32_t srv = t.srvIndex;
    m_textures.emplace(key, std::move(t));
    return srv;
}

bool World::reloadAssetFile(const std::string& changedPath) {
    namespace fs = std::filesystem;
    fs::path p(changedPath);
    std::string ext = p.extension().string();
    std::string stem = p.stem().string();
    std::string fname = p.filename().string();

    if (ext == ".png") {
        auto it = m_textures.find(stem);
        if (it != m_textures.end()) {
            uint32_t srv = it->second.srvIndex;
            m_ctx->waitForGPU();
            it->second.release();
            it->second = m_ctx->loadTextureFromPNG(changedPath, srv);
            logInfo("Hot-reloaded texture: " + stem);
            return true;
        }
    } else if (ext == ".glb") {
        auto it = m_meshes.find(stem);
        if (it != m_meshes.end()) {
            m_ctx->waitForGPU();
            it->second.release();
            it->second = MeshLoader::loadGLB(*m_ctx, changedPath);
            logInfo("Hot-reloaded mesh: " + stem);
            return true;
        }
    } else if (fname == "skills.json") {
        return m_skills.loadFromJSON(changedPath);
    } else if (fname == "loadouts.json") {
        return loadLoadoutsJSON(changedPath);
    }
    return false;
}

bool World::loadLoadoutsJSON(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) {
        logWarn("loadouts.json missing, creating built-in defaults.");
        CharacterLoadout def{};
        def.id = "rune_knight"; def.displayName = "RUNE KNIGHT";
        def.body = {"hero_body", "char_knight", {1,1,1,1}, 0.0f, false, 0};
        def.weapon = {"wep_greatsword", "tex_metal_rune", {1,1,1,1}, 0.65f, false, 0};
        m_loadouts[def.id] = def;
        return false;
    }
    try {
        nlohmann::json j;
        f >> j;
        m_loadouts.clear();
        auto parseSlot = [](const nlohmann::json& obj, const std::string& key) -> GearSlotItem {
            GearSlotItem g{};
            if (!obj.contains(key)) return g;
            const auto& s = obj[key];
            g.meshKey = s.value("mesh", "");
            g.texKey = s.value("tex", "");
            if (s.contains("tint")) g.tint = readVec4(s["tint"]);
            g.emissive = s.value("emissive", 0.0f);
            g.useDye = s.value("useDye", true);
            g.hideBodyMask = s.value("hideBodyMask", 0u);
            return g;
        };
        for (const auto& item : j.at("loadouts")) {
            CharacterLoadout lo{};
            lo.id = item.at("id").get<std::string>();
            lo.displayName = item.value("displayName", lo.id);
            lo.dyePalette = item.value("dyePalette", 0u);
            if (item.contains("weaponLightColor")) lo.weaponLightColor = readVec3(item["weaponLightColor"], {0.25f, 0.92f, 1.0f});
            if (item.contains("slashColor")) lo.slashColor = readVec4(item["slashColor"], {0.25f, 0.92f, 1.0f, 1.0f});
            lo.body      = parseSlot(item, "body");
            lo.legs      = parseSlot(item, "legs");
            lo.torso     = parseSlot(item, "torso");
            lo.pauldrons = parseSlot(item, "pauldrons");
            lo.cape      = parseSlot(item, "cape");
            lo.head      = parseSlot(item, "head");
            lo.belt      = parseSlot(item, "belt");
            lo.weapon    = parseSlot(item, "weapon");
            lo.drone     = parseSlot(item, "drone");
            m_loadouts[lo.id] = lo;
        }
        logInfo("Loaded " + std::to_string(m_loadouts.size()) + " character loadouts.");
        return true;
    } catch (const std::exception& e) {
        logError(std::string("loadouts.json parse error: ") + e.what());
        return false;
    }
}

bool World::loadSceneJSON(const std::string& scenePath) {
    std::ifstream f(scenePath);
    if (!f.is_open()) {
        logError("Failed to open scene JSON: " + scenePath);
        return false;
    }
    try {
        nlohmann::json j;
        f >> j;
        m_scenePath = scenePath;
        m_skyTexKey = j.value("skyTexture", "sky_vista");
        m_props.clear();
        m_lights.clear();
        m_actors.clear();
        m_terrain.clear();
        m_slashes.clear();
        m_sparks.clear();
        m_shockwaves.clear();
        m_popups.clear();
        m_afterimages.clear();

        if (j.contains("bounds")) {
            auto& b = j["bounds"];
            m_terrain.worldMinX = b.value("minX", -16.0f);
            m_terrain.worldMaxX = b.value("maxX",  16.0f);
            m_terrain.worldMinZ = b.value("minZ",  -7.0f);
            m_terrain.worldMaxZ = b.value("maxZ",  12.0f);
        }

        if (j.contains("surfaces")) {
            for (const auto& sj : j["surfaces"]) {
                WalkableSurface s{};
                s.name = sj.value("name", "surface");
                std::string k = sj.value("kind", "flat");
                if (k == "slopeZ") s.kind = SurfaceKind::SlopeZ;
                else if (k == "bridgeArchX") s.kind = SurfaceKind::BridgeArchX;
                else s.kind = SurfaceKind::Flat;
                s.minX = sj.value("minX", -10.0f); s.maxX = sj.value("maxX", 10.0f);
                s.minZ = sj.value("minZ", -10.0f); s.maxZ = sj.value("maxZ", 10.0f);
                s.y0 = sj.value("y0", 0.0f); s.y1 = sj.value("y1", s.y0);
                m_terrain.surfaces.push_back(s);
            }
        }

        if (j.contains("walls")) {
            for (const auto& wj : j["walls"]) {
                WallBox2D w{};
                w.name = wj.value("name", "wall");
                w.minX = wj.value("minX", 0.0f); w.maxX = wj.value("maxX", 0.0f);
                w.minZ = wj.value("minZ", 0.0f); w.maxZ = wj.value("maxZ", 0.0f);
                w.minY = wj.value("minY", -5.0f); w.maxY = wj.value("maxY", 10.0f);
                m_terrain.walls.push_back(w);
            }
        }

        if (j.contains("props")) {
            for (const auto& pj : j["props"]) {
                StaticProp p{};
                p.name = pj.value("name", "prop");
                p.meshKey = pj.value("mesh", "");
                p.texKey = pj.value("tex", "");
                if (pj.contains("pos")) p.pos = readVec3(pj["pos"]);
                if (pj.contains("rotDeg")) p.rotDeg = readVec3(pj["rotDeg"]);
                if (pj.contains("scale")) p.scale = readVec3(pj["scale"], {1, 1, 1});
                if (pj.contains("uvScale") && pj["uvScale"].is_array() && pj["uvScale"].size() >= 2) {
                    p.uvScale = {pj["uvScale"][0].get<float>(), pj["uvScale"][1].get<float>()};
                }
                if (pj.contains("tint")) p.tint = readVec4(pj["tint"]);
                p.actorId = pj.value("actorId", 0u);
                p.emissive = pj.value("emissive", 0.0f);
                p.flags = pj.value("flags", 0u);
                p.spinZSpeed = pj.value("spinZSpeed", 0.0f);
                p.spinYSpeed = pj.value("spinYSpeed", 0.0f);
                p.bobAmp = pj.value("bobAmp", 0.0f);
                m_props.push_back(p);
            }
        }

        if (j.contains("lights")) {
            for (const auto& lj : j["lights"]) {
                ScenePointLight l{};
                l.name = lj.value("name", "light");
                if (lj.contains("pos")) l.pos = readVec3(lj["pos"]);
                l.radius = lj.value("radius", 6.0f);
                if (lj.contains("color")) l.color = readVec3(lj["color"], {1, 0.6f, 0.2f});
                l.intensity = lj.value("intensity", 1.2f);
                l.flickerAmp = lj.value("flickerAmp", 0.0f);
                l.flickerSpeed = lj.value("flickerSpeed", 12.0f);
                m_lights.push_back(l);
            }
        }

        uint32_t idCounter = 3;
        if (j.contains("actors")) {
            for (const auto& aj : j["actors"]) {
                CombatActor a{};
                a.kind = aj.value("kind", "goblin");
                a.name = aj.value("name", a.kind);
                a.isPlayer = (a.kind == "hero");
                a.id = a.isPlayer ? 1u : idCounter++;
                if (aj.contains("pos")) a.pos = readVec3(aj["pos"]);
                float gy = 0.0f;
                if (m_terrain.queryGroundY(a.pos.x, a.pos.z, a.pos.y + 1.0f, gy)) {
                    a.pos.y = gy;
                    a.groundY = gy;
                }
                a.homePos = a.pos;
                a.rawYaw = aj.value("yawDeg", a.isPlayer ? 90.0f : -90.0f) * DEG2RAD;
                a.facingX = (std::sin(a.rawYaw) >= 0.0f) ? 1.0f : -1.0f;
                a.loadoutId = aj.value("loadout", "rune_knight");
                a.dyePalette = aj.value("dyePalette", 0u);
                a.maxHp = aj.value("hp", a.isPlayer ? 1000.0f : (a.kind == "sentinel" ? 420.0f : 260.0f));
                a.hp = a.maxHp;
                a.height = (a.kind == "goblin") ? 1.25f : (a.kind == "sentinel" ? 2.15f : 1.78f);
                m_actors.push_back(a);
            }
        }
        m_nextActorId = std::max(10u, idCounter + 1);
        m_initialActors = m_actors;
        m_comboCount = 0;
        m_comboDecayTicks = 0;

        // Prewarm sky & VFX textures cleanly
        getTexSrv(m_skyTexKey);
        getTexSrv("vfx_slash_arc");
        getTexSrv("vfx_hit_star");
        getTexSrv("vfx_shockwave");
        logInfo("Loaded scene: " + scenePath + " (props=" + std::to_string(m_props.size()) + ", actors=" + std::to_string(m_actors.size()) + ")");
        return true;
    } catch (const std::exception& e) {
        logError(std::string("Scene JSON parse error: ") + e.what());
        return false;
    }
}

bool World::saveSceneJSON(const std::string& scenePath) const {
    nlohmann::json j;
    j["skyTexture"] = m_skyTexKey;
    j["bounds"] = {
        {"minX", m_terrain.worldMinX}, {"maxX", m_terrain.worldMaxX},
        {"minZ", m_terrain.worldMinZ}, {"maxZ", m_terrain.worldMaxZ}
    };
    j["surfaces"] = nlohmann::json::array();
    for (const auto& s : m_terrain.surfaces) {
        const char* k = (s.kind == SurfaceKind::SlopeZ) ? "slopeZ" : (s.kind == SurfaceKind::BridgeArchX ? "bridgeArchX" : "flat");
        j["surfaces"].push_back({
            {"name", s.name}, {"kind", k},
            {"minX", s.minX}, {"maxX", s.maxX}, {"minZ", s.minZ}, {"maxZ", s.maxZ},
            {"y0", s.y0}, {"y1", s.y1}
        });
    }
    j["walls"] = nlohmann::json::array();
    for (const auto& w : m_terrain.walls) {
        j["walls"].push_back({{"name", w.name}, {"minX", w.minX}, {"maxX", w.maxX}, {"minZ", w.minZ}, {"maxZ", w.maxZ}, {"minY", w.minY}, {"maxY", w.maxY}});
    }
    j["props"] = nlohmann::json::array();
    for (const auto& p : m_props) {
        j["props"].push_back({
            {"name", p.name}, {"mesh", p.meshKey}, {"tex", p.texKey},
            {"pos", {p.pos.x, p.pos.y, p.pos.z}},
            {"rotDeg", {p.rotDeg.x, p.rotDeg.y, p.rotDeg.z}},
            {"scale", {p.scale.x, p.scale.y, p.scale.z}},
            {"uvScale", {p.uvScale.x, p.uvScale.y}},
            {"tint", {p.tint.x, p.tint.y, p.tint.z, p.tint.w}},
            {"actorId", p.actorId}, {"emissive", p.emissive}, {"flags", p.flags},
            {"spinZSpeed", p.spinZSpeed}, {"spinYSpeed", p.spinYSpeed}, {"bobAmp", p.bobAmp}
        });
    }
    j["lights"] = nlohmann::json::array();
    for (const auto& l : m_lights) {
        j["lights"].push_back({
            {"name", l.name}, {"pos", {l.pos.x, l.pos.y, l.pos.z}},
            {"radius", l.radius}, {"color", {l.color.x, l.color.y, l.color.z}},
            {"intensity", l.intensity}, {"flickerAmp", l.flickerAmp}, {"flickerSpeed", l.flickerSpeed}
        });
    }
    j["actors"] = nlohmann::json::array();
    for (const auto& a : m_actors) {
        j["actors"].push_back({
            {"name", a.name}, {"kind", a.kind}, {"pos", {a.pos.x, a.pos.y, a.pos.z}},
            {"yawDeg", a.rawYaw * RAD2DEG}, {"loadout", a.loadoutId}, {"dyePalette", a.dyePalette}, {"hp", a.maxHp}
        });
    }
    std::ofstream out(scenePath);
    if (!out.is_open()) return false;
    out << j.dump(2);
    logInfo("Saved scene JSON: " + scenePath);
    return true;
}

void World::resetArena() {
    m_actors = m_initialActors;
    m_slashes.clear();
    m_sparks.clear();
    m_shockwaves.clear();
    m_popups.clear();
    m_afterimages.clear();
    m_comboCount = 0;
    m_comboDecayTicks = 0;
    m_autoComboActive = false;
    m_lastSkillBanner = "ARENA RESET";
}

CombatActor* World::player() {
    for (auto& a : m_actors) if (a.isPlayer) return &a;
    return nullptr;
}
const CombatActor* World::player() const {
    for (const auto& a : m_actors) if (a.isPlayer) return &a;
    return nullptr;
}

uint32_t World::spawnActor(const std::string& kind, const Vec3& pos, const std::string& name) {
    CombatActor a{};
    a.id = m_nextActorId++;
    a.kind = kind;
    a.name = name.empty() ? (kind + "_" + std::to_string(a.id)) : name;
    a.isPlayer = false;
    a.pos = pos;
    float gy = pos.y;
    if (m_terrain.queryGroundY(pos.x, pos.z, pos.y + 2.0f, gy)) {
        a.pos.y = gy;
        a.groundY = gy;
    }
    a.homePos = a.pos;
    a.rawYaw = -PI * 0.5f;
    a.facingX = -1.0f;
    a.maxHp = (kind == "sentinel") ? 420.0f : (kind == "npc" ? 9999.0f : 260.0f);
    a.hp = a.maxHp;
    a.height = (kind == "goblin") ? 1.25f : (kind == "sentinel" ? 2.15f : 1.75f);
    m_actors.push_back(a);
    return a.id;
}

bool World::despawnActor(uint32_t actorId) {
    for (auto it = m_actors.begin(); it != m_actors.end(); ++it) {
        if (it->id == actorId && !it->isPlayer) {
            m_actors.erase(it);
            return true;
        }
    }
    return false;
}

bool World::equipPlayerLoadout(const std::string& loadoutId, uint32_t dyePalette) {
    auto* p = player();
    if (!p) return false;
    if (!loadoutId.empty()) {
        if (m_loadouts.find(loadoutId) == m_loadouts.end()) return false;
        p->loadoutId = loadoutId;
    }
    if (dyePalette != 0xFFFFFFFFu) {
        p->dyePalette = dyePalette % 6u;
    }
    m_lastSkillBanner = "EQUIP: " + m_loadouts[p->loadoutId].displayName;
    return true;
}

void World::triggerAutoComboShowcase() {
    resetArena();
    auto* p = player();
    if (p) {
        p->pos = {-2.2f, 0.0f, 0.0f};
        p->rawYaw = PI * 0.5f;
        p->facingX = 1.0f;
    }
    // Place 3 staggered monsters at different Z depths (-0.95, 0.05, +1.05) to prove Z-Magnetism!
    for (auto it = m_actors.begin(); it != m_actors.end();) {
        if (!it->isPlayer && it->kind != "npc") it = m_actors.erase(it);
        else ++it;
    }
    spawnActor("goblin",   {0.6f, 0.0f, -0.95f}, "Goblin_North");
    spawnActor("goblin",   {1.3f, 0.0f,  0.05f}, "Goblin_Mid");
    spawnActor("sentinel", {2.0f, 0.0f,  1.05f}, "Arcane_Sentinel");
    m_autoComboActive = true;
    m_autoComboTick = 0;
}

void World::updateAutoComboChoreography(VirtualInput& in) {
    if (!m_autoComboActive) return;
    int t = m_autoComboTick++;
    if (t >= 10 && t < 30) { in.moveX = 1.0f; in.dashDown = true; }
    if (t == 32) in.attackPressed = true;      // Sweep 1 (Z-magnet pulls staggered foes!)
    if (t == 46) in.attackPressed = true;      // Sweep 2
    if (t == 62) in.launchPressed = true;      // Uppercut Launcher!
    if (t == 76) { in.jumpPressed = true; in.moveX = 0.85f; }
    if (t >= 76 && t < 96) in.moveX = 0.7f;
    if (t == 90) in.attackPressed = true;      // Midair Juggle 1!
    if (t == 104) in.attackPressed = true;     // Midair Juggle 2!
    if (t == 120) in.launchPressed = true;     // Dive Slam (银光落刃)!
    if (t == 156) in.drawSlashPressed = true;  // Draw Slash (拔刀斩)!
    if (t >= 230) m_autoComboActive = false;
}

void World::spawnSparks(const Vec3& pos, int count, const Vec4& c1, const Vec4& c2) {
    for (int i = 0; i < count; ++i) {
        float a = rand01() * 2.0f * PI;
        float spd = 2.4f + rand01() * 5.2f;
        SparkVfx sp{};
        sp.pos = pos;
        sp.vel = {std::cos(a) * spd, 1.5f + rand01() * 4.5f, std::sin(a) * spd * 0.55f};
        sp.color = (i % 2 == 0) ? c1 : c2;
        sp.size = (i % 3 == 0) ? 0.30f : 0.18f;
        sp.ticksLeft = sp.maxTicks = 10 + static_cast<int>(rand01() * 10);
        m_sparks.push_back(sp);
    }
}

void World::startSkill(CombatActor& actor, const std::string& skillId, AudioSystem* audio) {
    const auto* sk = m_skills.find(skillId);
    if (!sk) return;

    actor.currentSkillId = skillId;
    actor.skillTick = 0;
    actor.hitTargetsThisSwing.clear();

    // Soft attack start Z-align toward nearest enemy in front fan!
    if (actor.isPlayer && zMagnetEnabled) {
        CombatActor* nearest = nullptr;
        float bestDist = 4.2f;
        for (auto& other : m_actors) {
            if (other.isPlayer || !other.alive || other.kind == "npc") continue;
            float dx = other.pos.x - actor.pos.x;
            float dz = other.pos.z - actor.pos.z;
            float d = std::sqrt(dx * dx + dz * dz);
            if (d < bestDist && std::abs(dz) < 2.2f) {
                bestDist = d;
                nearest = &other;
            }
        }
        if (nearest) {
            if (std::abs(nearest->pos.x - actor.pos.x) > 0.25f) {
                actor.facingX = (nearest->pos.x >= actor.pos.x) ? 1.0f : -1.0f;
            }
            actor.pos.z = lerpf(actor.pos.z, nearest->pos.z, 0.24f);
        }
    }

    actor.rawYaw = (actor.facingX >= 0.0f) ? (PI * 0.5f) : (-PI * 0.5f);
    actor.vel.x = actor.facingX * sk->selfVelX;
    if (sk->selfVelY != 0.0f) {
        actor.vel.y = sk->isDiveSlam ? sk->selfVelY : std::max(actor.vel.y, sk->selfVelY);
    }

    // Spawn crisp 2D stepped-pixel slash VFX!
    Vec4 slashCol{0.24f, 0.93f, 1.0f, 1.0f};
    auto lit = m_loadouts.find(actor.loadoutId);
    if (lit != m_loadouts.end()) slashCol = lit->second.slashColor;
    if (skillId == "uppercut") slashCol = {1.0f, 0.88f, 0.30f, 1.0f};

    if (!sk->isDiveSlam) {
        SlashVfx sv{};
        sv.pos = {actor.pos.x + actor.facingX * (sk->hitboxOffsetX * 0.85f), actor.pos.y + 1.05f, actor.pos.z};
        sv.dir = actor.facingX;
        sv.size = sk->slashSize;
        sv.rotation = (skillId == "uppercut") ? (actor.facingX * -0.55f) : ((skillId == "sweep_2") ? 0.30f : 0.0f);
        sv.color = slashCol;
        sv.ticksLeft = sv.maxTicks = (skillId == "draw_slash") ? 15 : 10;
        m_slashes.push_back(sv);
    }

    // Spawn cyan pixel afterimage on heavy moves
    if (skillId == "sweep_3" || skillId == "uppercut" || skillId == "draw_slash" || skillId == "dive_slam") {
        AfterimageVfx ai{};
        ai.pos = actor.pos;
        ai.yaw = actor.rawYaw;
        ai.pose = sk->animPose;
        ai.poseTime = 0.0f;
        ai.color = slashCol;
        ai.color.w = 0.55f;
        ai.ticksLeft = ai.maxTicks = 12;
        m_afterimages.push_back(ai);
    }

    if (audio) {
        if (skillId == "uppercut") audio->play(SfxType::Uppercut);
        else if (skillId == "draw_slash" || skillId == "sweep_3") audio->play(SfxType::SlashHeavy);
        else audio->play(SfxType::SlashLight);
    }

    if (skillId == "sweep_1") m_lastSkillBanner = "SWEEP 1";
    else if (skillId == "sweep_2") m_lastSkillBanner = "SWEEP 2";
    else if (skillId == "sweep_3") m_lastSkillBanner = "HEAVY CLEAVE";
    else if (skillId == "uppercut") m_lastSkillBanner = "UPPERCUT LAUNCHER";
    else if (skillId == "air_slash") m_lastSkillBanner = "AIR JUGGLE";
    else if (skillId == "dive_slam") m_lastSkillBanner = "SILVER DIVE SLAM";
    else if (skillId == "draw_slash") m_lastSkillBanner = "DRAW SWORD SLASH";
}

void World::evaluateActiveHitbox(CombatActor& attacker, const SkillFrameData& sk, AudioSystem* audio, Camera* camera) {
    float cx = attacker.pos.x + attacker.facingX * sk.hitboxOffsetX;
    float halfZ = zMagnetEnabled ? sk.hitboxHalfZ : 0.45f;
    int landed = 0;

    for (auto& target : m_actors) {
        if (target.id == attacker.id || !target.alive || target.kind == "npc") continue;
        if (target.isPlayer == attacker.isPlayer) continue;
        if (std::find(attacker.hitTargetsThisSwing.begin(), attacker.hitTargetsThisSwing.end(), target.id) != attacker.hitTargetsThisSwing.end()) {
            continue;
        }

        float dx = std::abs(target.pos.x - cx);
        float dz = std::abs(target.pos.z - attacker.pos.z);
        float dy = target.pos.y - attacker.pos.y;

        if (dx <= sk.hitboxHalfX + target.radius &&
            dz <= halfZ + target.radius &&
            dy >= sk.hitboxYMin - target.height &&
            dy <= sk.hitboxYMax) {

            attacker.hitTargetsThisSwing.push_back(target.id);
            landed++;

            target.hp = std::max(0.0f, target.hp - sk.damage);
            if (target.hp <= 0.0f) {
                // Respawn cleanly or mark defeated — keep combo fun by reviving with full HP after landing in demo!
                target.hp = target.maxHp;
            }
            target.flashWhiteTicks = sk.whiteFlashTicks;
            target.hitstunTicks = sk.hitstunTicks;
            target.hitstopTicks = sk.hitstopTicks;

            // DNF Gravity Scaling: slightly reduces launch lift at high juggle counts!
            float gravScale = std::max(0.55f, 1.0f - target.juggleHits * 0.06f);
            if (sk.launchVy > 0.0f) {
                target.vel.y = std::max(target.vel.y * 0.25f, sk.launchVy * gravScale);
                if (target.pos.y > target.groundY + 0.12f || sk.launchVy >= 4.0f) {
                    target.juggleHits++;
                    target.onGround = false;
                }
            }
            target.vel.x = attacker.facingX * sk.knockbackX;

            // Z-Axis Hit Magnetism: pulls staggered enemies cleanly onto the attacker's Z plane!
            if (zMagnetEnabled && sk.zMagnetPull > 0.0f) {
                target.pos.z = lerpf(target.pos.z, attacker.pos.z, sk.zMagnetPull);
            }

            // Starburst hit sparks + damage number!
            Vec3 hitPos{target.pos.x, target.pos.y + target.height * 0.55f, target.pos.z};
            spawnSparks(hitPos, 8, {1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, 0.88f, 0.25f, 1.0f});

            SlashVfx star{};
            star.pos = hitPos;
            star.size = 1.15f;
            star.texKey = "vfx_hit_star";
            star.color = {1.0f, 0.96f, 0.65f, 1.0f};
            star.ticksLeft = star.maxTicks = 7;
            m_slashes.push_back(star);

            DamagePopup pop{};
            pop.pos = {target.pos.x, target.pos.y + target.height + 0.35f, target.pos.z};
            pop.text = std::to_string(static_cast<int>(sk.damage));
            pop.color = (sk.damage >= 100.0f) ? Vec4{1.0f, 0.42f, 0.22f, 1.0f} : Vec4{1.0f, 0.94f, 0.32f, 1.0f};
            m_popups.push_back(pop);
        }
    }

    if (landed > 0) {
        attacker.hitstopTicks = std::max(attacker.hitstopTicks, sk.hitstopTicks);
        if (camera) camera->addShake(sk.cameraShake);
        if (audio) audio->play(SfxType::HitImpact);
        if (attacker.isPlayer) {
            m_comboCount += landed;
            m_comboDecayTicks = 150; // 2.5 seconds
        }
    }
}

void World::updateEnemyAI(CombatActor& e, const CombatActor& hero) {
    if (!aiEnemiesActive || e.hitstunTicks > 0 || !e.onGround) return;
    if (e.aiCooldown > 0.0f) e.aiCooldown -= 1.0f / 60.0f;

    float dx = hero.pos.x - e.pos.x;
    float dz = hero.pos.z - e.pos.z;
    float dist = std::sqrt(dx * dx + dz * dz);

    // Gentle engagement within 7.5m, stay near patrol home otherwise
    if (dist < 7.5f && dist > 1.75f) {
        float spd = (e.kind == "sentinel") ? 1.55f : 2.1f;
        float mx = dx / dist, mz = dz / dist;
        e.pos = m_terrain.resolveHorizontalMove(e.pos, mx * spd / 60.0f, mz * spd / 60.0f, e.radius);
        e.rawYaw = std::atan2(mx, mz);
        e.facingX = (mx >= 0.0f) ? 1.0f : -1.0f;
        e.walkTime += 1.0f / 60.0f;
    } else if (dist >= 7.5f) {
        float hx = e.homePos.x - e.pos.x, hz = e.homePos.z - e.pos.z;
        float hd = std::sqrt(hx * hx + hz * hz);
        if (hd > 0.4f) {
            float spd = 1.4f;
            e.pos = m_terrain.resolveHorizontalMove(e.pos, (hx / hd) * spd / 60.0f, (hz / hd) * spd / 60.0f, e.radius);
            e.rawYaw = std::atan2(hx, hz);
            e.walkTime += 1.0f / 60.0f;
        }
    }
}

void World::stepTick(const VirtualInput& rawInput, AudioSystem* audio, Camera* camera) {
    constexpr float dt = 1.0f / 60.0f;
    m_tickCount++;

    VirtualInput in = rawInput;
    if (m_autoComboActive) {
        if (std::abs(rawInput.moveX) > 0.1f || std::abs(rawInput.moveZ) > 0.1f ||
            rawInput.attackPressed || rawInput.launchPressed || rawInput.jumpPressed || rawInput.drawSlashPressed) {
            m_autoComboActive = false;
        } else {
            updateAutoComboChoreography(in);
        }
    }

    m_inputBuf.feed(in);

    if (m_comboDecayTicks > 0) {
        if (--m_comboDecayTicks == 0) m_comboCount = 0;
    }

    auto* hero = player();
    if (hero) {
        if (hero->flashWhiteTicks > 0) hero->flashWhiteTicks--;
        if (hero->comboWindowTicks > 0) hero->comboWindowTicks--;

        // Per-Actor Hitstop freezes ONLY the hit actor, NOT camera shake / sparks / world!
        if (hero->hitstopTicks > 0) {
            hero->hitstopTicks--;
        } else {
            bool canCancel = !hero->inSkill();
            if (hero->inSkill()) {
                const auto* curSk = m_skills.find(hero->currentSkillId);
                if (curSk && hero->skillTick >= curSk->cancelableFromTick) {
                    canCancel = true;
                }
            }

            // Consume buffered combat commands!
            if (canCancel) {
                if (m_inputBuf.drawSlashTicks > 0 && hero->onGround) {
                    m_inputBuf.drawSlashTicks = 0;
                    startSkill(*hero, "draw_slash", audio);
                } else if (m_inputBuf.launchTicks > 0) {
                    m_inputBuf.launchTicks = 0;
                    startSkill(*hero, hero->onGround ? "uppercut" : "dive_slam", audio);
                } else if (m_inputBuf.jumpTicks > 0 && hero->onGround) {
                    m_inputBuf.jumpTicks = 0;
                    hero->currentSkillId.clear();
                    hero->vel.y = 7.9f;
                    hero->onGround = false;
                    hero->airSlashesLeft = 3;
                    if (audio) audio->play(SfxType::Jump);
                    AfterimageVfx ai{};
                    ai.pos = hero->pos; ai.yaw = hero->rawYaw; ai.pose = AnimPoseType::Jump;
                    ai.color = {0.5f, 0.85f, 1.0f, 0.5f}; ai.ticksLeft = ai.maxTicks = 10;
                    m_afterimages.push_back(ai);
                } else if (m_inputBuf.attackTicks > 0) {
                    m_inputBuf.attackTicks = 0;
                    if (!hero->onGround) {
                        if (hero->airSlashesLeft > 0) {
                            hero->airSlashesLeft--;
                            startSkill(*hero, "air_slash", audio);
                        }
                    } else {
                        hero->comboChainStage = (hero->comboWindowTicks > 0) ? ((hero->comboChainStage % 3) + 1) : 1;
                        hero->comboWindowTicks = 34;
                        startSkill(*hero, "sweep_" + std::to_string(hero->comboChainStage), audio);
                    }
                }
            }

            // Advance active skill frames & evaluate hitbox
            if (hero->inSkill()) {
                const auto* sk = m_skills.find(hero->currentSkillId);
                if (sk) {
                    hero->skillTick++;
                    if (!sk->isDiveSlam && hero->skillTick >= sk->activeStartTick && hero->skillTick <= sk->activeEndTick) {
                        evaluateActiveHitbox(*hero, *sk, audio, camera);
                    }
                    if (sk->isDiveSlam && (hero->skillTick % 2 == 0)) {
                        AfterimageVfx ai{};
                        ai.pos = hero->pos; ai.yaw = hero->rawYaw; ai.pose = AnimPoseType::DiveSlam;
                        ai.color = {1.0f, 0.90f, 0.35f, 0.55f}; ai.ticksLeft = ai.maxTicks = 10;
                        m_afterimages.push_back(ai);
                    }
                    if (!sk->isDiveSlam && hero->skillTick >= sk->totalTicks) {
                        hero->currentSkillId.clear();
                    }
                } else {
                    hero->currentSkillId.clear();
                }
            }

            // 360° Free Open-World Movement (with Dash!)
            float mx = in.moveX, mz = in.moveZ;
            float mLen = std::sqrt(mx * mx + mz * mz);
            hero->isMoving = (mLen > 0.05f && !hero->inSkill());
            if (mLen > 0.05f) {
                mx /= std::max(1.0f, mLen);
                mz /= std::max(1.0f, mLen);
                float baseSpd = in.dashDown ? 7.4f : 4.8f;
                if (hero->inSkill()) baseSpd *= 0.28f;
                hero->pos = m_terrain.resolveHorizontalMove(hero->pos, mx * baseSpd * dt, mz * baseSpd * dt, hero->radius);
                if (!hero->inSkill()) {
                    hero->rawYaw = std::atan2(mx, mz);
                    if (std::abs(mx) > 0.12f) hero->facingX = (mx > 0.0f) ? 1.0f : -1.0f;
                    hero->walkTime += dt * (in.dashDown ? 1.45f : 1.0f);
                    if (in.dashDown && (m_tickCount % 4 == 0)) {
                        AfterimageVfx ai{};
                        ai.pos = hero->pos; ai.yaw = hero->rawYaw; ai.pose = AnimPoseType::Dash;
                        ai.color = {0.25f, 0.90f, 1.0f, 0.45f}; ai.ticksLeft = ai.maxTicks = 9;
                        m_afterimages.push_back(ai);
                    }
                }
            }

            // Impulse velocity & air/ground damping
            if (std::abs(hero->vel.x) > 0.01f || std::abs(hero->vel.z) > 0.01f) {
                hero->pos = m_terrain.resolveHorizontalMove(hero->pos, hero->vel.x * dt, hero->vel.z * dt, hero->radius);
                float damp = std::exp((hero->onGround ? -9.5f : -3.5f) * dt);
                hero->vel.x *= damp;
                hero->vel.z *= damp;
            }

            // Vertical terrain & jump physics (supports cliff jumps + Dive Slam shockwave!)
            float gy = hero->groundY;
            m_terrain.queryGroundY(hero->pos.x, hero->pos.z, hero->pos.y, gy);
            hero->groundY = gy;

            bool isSlam = (hero->currentSkillId == "dive_slam");
            if (!hero->onGround || hero->pos.y > gy + 0.06f) {
                hero->onGround = false;
                hero->vel.y -= (isSlam ? 30.0f : 18.5f) * dt;
                hero->pos.y += hero->vel.y * dt;
                if (hero->pos.y <= gy) {
                    hero->pos.y = gy;
                    if (isSlam) {
                        const auto* slamSk = m_skills.find("dive_slam");
                        if (slamSk) evaluateActiveHitbox(*hero, *slamSk, audio, camera);
                        ShockwaveVfx sw{};
                        sw.pos = {hero->pos.x, gy + 0.05f, hero->pos.z};
                        sw.maxRadius = 4.2f;
                        sw.color = {1.0f, 0.90f, 0.35f, 0.95f};
                        m_shockwaves.push_back(sw);
                        spawnSparks({hero->pos.x, gy + 0.25f, hero->pos.z}, 14, {1,1,1,1}, {1.0f, 0.85f, 0.25f, 1.0f});
                        if (audio) audio->play(SfxType::SlamShockwave);
                        hero->currentSkillId.clear();
                    }
                    hero->vel.y = 0.0f;
                    hero->onGround = true;
                    hero->airSlashesLeft = 3;
                }
            } else {
                hero->pos.y = lerpf(hero->pos.y, gy, 0.38f);
                hero->onGround = true;
            }
        }
    }

    // Update all non-player actors (DNF juggle physics + floor bounce + cliff fall bonus!)
    for (auto& a : m_actors) {
        if (a.isPlayer || !a.alive) continue;
        if (a.flashWhiteTicks > 0) a.flashWhiteTicks--;
        if (a.hitstopTicks > 0) {
            a.hitstopTicks--;
            continue;
        }
        if (a.hitstunTicks > 0) a.hitstunTicks--;

        if (a.kind != "npc" && hero) {
            updateEnemyAI(a, *hero);
        }

        if (std::abs(a.vel.x) > 0.01f || std::abs(a.vel.z) > 0.01f) {
            a.pos = m_terrain.resolveHorizontalMove(a.pos, a.vel.x * dt, a.vel.z * dt, a.radius);
            float damp = std::exp((a.onGround ? -8.5f : -2.2f) * dt);
            a.vel.x *= damp;
            a.vel.z *= damp;
        }

        float gy = a.groundY;
        m_terrain.queryGroundY(a.pos.x, a.pos.z, a.pos.y, gy);
        a.groundY = gy;

        if (!a.onGround || a.pos.y > gy + 0.05f || a.vel.y > 0.0f) {
            a.onGround = false;
            // DNF Apex Hang-Time: lighter gravity near peak of juggle!
            bool nearApex = std::abs(a.vel.y) < 1.9f;
            float g = nearApex ? 10.5f : 18.0f;
            a.vel.y -= g * dt;
            a.pos.y += a.vel.y * dt;
            if (a.pos.y <= gy) {
                a.pos.y = gy;
                if (std::abs(a.vel.y) > 4.4f && a.juggleHits > 0) {
                    a.vel.y = std::abs(a.vel.y) * 0.35f; // Crisp DNF floor bounce!
                    spawnSparks({a.pos.x, gy + 0.12f, a.pos.z}, 5, {0.9f, 0.95f, 1.0f, 1.0f}, {0.6f, 0.92f, 0.45f, 1.0f});
                } else {
                    a.vel.y = 0.0f;
                    a.onGround = true;
                    a.juggleHits = 0;
                }
            }
        } else {
            a.pos.y = lerpf(a.pos.y, gy, 0.35f);
            a.onGround = true;
        }
    }

    // Update VFX particles
    for (auto it = m_slashes.begin(); it != m_slashes.end();) {
        if (--it->ticksLeft <= 0) it = m_slashes.erase(it); else ++it;
    }
    for (auto it = m_sparks.begin(); it != m_sparks.end();) {
        it->vel.y -= 15.0f * dt;
        it->pos = it->pos + it->vel * dt;
        if (--it->ticksLeft <= 0) it = m_sparks.erase(it); else ++it;
    }
    for (auto it = m_shockwaves.begin(); it != m_shockwaves.end();) {
        it->ticksLeft--;
        float u = 1.0f - static_cast<float>(it->ticksLeft) / static_cast<float>(it->maxTicks);
        it->radius = lerpf(0.5f, it->maxRadius, u);
        if (it->ticksLeft <= 0) it = m_shockwaves.erase(it); else ++it;
    }
    for (auto it = m_popups.begin(); it != m_popups.end();) {
        it->pos.y += 1.4f * dt;
        if (--it->ticksLeft <= 0) it = m_popups.erase(it); else ++it;
    }
    for (auto it = m_afterimages.begin(); it != m_afterimages.end();) {
        if (--it->ticksLeft <= 0) it = m_afterimages.erase(it); else ++it;
    }

    m_inputBuf.tickDecay();
}

void World::submitActorSkinned(PixelRenderer& renderer, const CombatActor& actor, float simTime, float steppedTime) {
    bool stepped = renderer.flags().stepped12fps;

    // Ground Shadow Anchor locked strictly to real GroundY(X, Z)!
    float airH = std::max(0.0f, actor.pos.y - actor.groundY);
    float shadowShrink = std::max(0.45f, 1.0f - airH * 0.14f);
    float baseShadowR = (actor.kind == "goblin") ? 0.45f : (actor.kind == "sentinel" ? 0.68f : 0.56f);
    renderer.submitGroundShadow({actor.pos.x, actor.groundY, actor.pos.z}, baseShadowR * shadowShrink, baseShadowR * 0.78f * shadowShrink, 0.52f);

    if (actor.kind == "goblin" || actor.kind == "sentinel") {
        // Procedural sculpted 3D monster meshes!
        const Mesh3D* m = getMesh(actor.kind == "goblin" ? "monster_goblin" : "monster_sentinel");
        if (!m) return;
        float t = stepped ? steppedTime : simTime;
        float bob = (actor.kind == "sentinel") ? (0.28f + std::sin(t * 4.2f + actor.id) * 0.14f) : (actor.onGround ? std::abs(std::sin(actor.walkTime * 9.0f)) * 0.06f : 0.0f);
        float yaw = HumanoidSkeleton::resolveRenderYaw(actor.rawYaw, false, actor.facingX, renderer.flags().snap8Dir);
        float tumbleX = (!actor.onGround && actor.juggleHits > 0) ? (t * 8.5f) : (actor.hitstunTicks > 0 ? -0.25f : 0.0f);

        WorldDrawCmd cmd{};
        cmd.mesh = m;
        cmd.isCharacter = true;
        cmd.instance.world = Mat4::TRS({actor.pos.x, actor.pos.y + bob, actor.pos.z}, {tumbleX, yaw, 0.0f}, {1, 1, 1});
        cmd.instance.baseColor[0] = cmd.instance.baseColor[1] = cmd.instance.baseColor[2] = cmd.instance.baseColor[3] = 1.0f;
        cmd.instance.uvTransform[0] = cmd.instance.uvTransform[1] = 1.0f;
        cmd.instance.albedoTexIdx = getTexSrv(actor.kind == "goblin" ? "tex_goblin" : "tex_sentinel");
        cmd.instance.boneOffset = STATIC_BONE_OFFSET;
        cmd.instance.actorId = actor.id;
        cmd.instance.flashWhite = (actor.flashWhiteTicks > 0) ? 1.0f : 0.0f;
        cmd.instance.hueShiftStrength = 1.0f;
        renderer.submitWorldMesh(cmd);
        return;
    }

    // 5-Head-Tall Humanoid (Hero & Town NPCs) with Stepped 12fps Skeleton + 9-Slot Modular Gear!
    AnimPoseType pose = AnimPoseType::Idle;
    float poseTime = simTime;
    if (actor.inSkill()) {
        const auto* sk = m_skills.find(actor.currentSkillId);
        pose = sk ? sk->animPose : AnimPoseType::Swing1;
        poseTime = static_cast<float>(actor.skillTick) / 60.0f;
    } else if (!actor.onGround) {
        pose = AnimPoseType::Jump;
    } else if (actor.isMoving) {
        pose = AnimPoseType::Run;
        poseTime = actor.walkTime;
    }

    SkeletonPose skPose = HumanoidSkeleton::evaluate(pose, poseTime, simTime, stepped, actor.facingX);
    uint32_t boneOff = renderer.pushBoneMatrices(skPose.skinMatrices.data(), BONE_COUNT);

    float renderYaw = HumanoidSkeleton::resolveRenderYaw(actor.rawYaw, actor.inSkill(), actor.facingX, renderer.flags().snap8Dir);
    Mat4 actorWorld = Mat4::TRS(actor.pos, {0.0f, renderYaw, 0.0f}, {1.0f, 1.0f, 1.0f});

    auto lit = m_loadouts.find(actor.loadoutId);
    const CharacterLoadout* lo = (lit != m_loadouts.end()) ? &lit->second : (m_loadouts.empty() ? nullptr : &m_loadouts.begin()->second);
    if (!lo) return;

    // Hero weapon casts subtle tasteful dynamic point light onto surrounding armor & stones!
    if (actor.isPlayer) {
        Vec3 wepTip = transformPoint(skPose.worldBones[BONE_WEAPON_R] * actorWorld, {0.0f, 0.0f, 0.85f});
        renderer.addPointLight(wepTip, 2.6f, lo->weaponLightColor, 0.65f);
    }

    uint32_t bodyHideMask = lo->torso.hideBodyMask | lo->legs.hideBodyMask;

    auto drawSlot = [&](const GearSlotItem& item, uint32_t hideMask = 0) {
        if (item.meshKey.empty()) return;
        const Mesh3D* m = getMesh(item.meshKey);
        if (!m) return;
        WorldDrawCmd cmd{};
        cmd.mesh = m;
        cmd.isCharacter = true;
        cmd.drawXRayWhenOccluded = actor.isPlayer;
        cmd.hideSubmeshMask = hideMask;
        cmd.instance.world = actorWorld;
        cmd.instance.baseColor[0] = item.tint.x;
        cmd.instance.baseColor[1] = item.tint.y;
        cmd.instance.baseColor[2] = item.tint.z;
        cmd.instance.baseColor[3] = item.tint.w;
        cmd.instance.uvTransform[0] = cmd.instance.uvTransform[1] = 1.0f;
        cmd.instance.albedoTexIdx = getTexSrv(item.texKey);
        cmd.instance.paletteLutIdx = actor.dyePalette;
        cmd.instance.boneOffset = boneOff;
        cmd.instance.actorId = actor.id;
        cmd.instance.flashWhite = (actor.flashWhiteTicks > 0) ? 1.0f : 0.0f;
        cmd.instance.emissive = item.emissive;
        cmd.instance.hueShiftStrength = 1.0f;
        cmd.instance.flags = item.useDye ? 8u : 0u;
        renderer.submitWorldMesh(cmd);
    };

    drawSlot(lo->body, bodyHideMask);
    drawSlot(lo->legs);
    drawSlot(lo->torso);
    drawSlot(lo->pauldrons);
    drawSlot(lo->cape);
    drawSlot(lo->head);
    drawSlot(lo->belt);
    drawSlot(lo->weapon);

    // Slot 8: Hovering Brass Propeller Gun-Drone beside shoulder!
    if (!lo->drone.meshKey.empty() && actor.isPlayer) {
        const Mesh3D* dm = getMesh(lo->drone.meshKey);
        if (dm) {
            float t = stepped ? steppedTime : simTime;
            float sideOff = -actor.facingX * 0.92f;
            Vec3 dronePos{
                actor.pos.x + sideOff,
                actor.pos.y + 1.62f + std::sin(t * 4.8f) * 0.14f,
                actor.pos.z + 0.15f
            };
            WorldDrawCmd cmd{};
            cmd.mesh = dm;
            cmd.isCharacter = true;
            cmd.drawXRayWhenOccluded = true;
            cmd.instance.world = Mat4::TRS(dronePos, {0.0f, renderYaw, 0.0f}, {1, 1, 1});
            cmd.instance.baseColor[0] = cmd.instance.baseColor[1] = cmd.instance.baseColor[2] = cmd.instance.baseColor[3] = 1.0f;
            cmd.instance.uvTransform[0] = cmd.instance.uvTransform[1] = 1.0f;
            cmd.instance.albedoTexIdx = getTexSrv(lo->drone.texKey);
            cmd.instance.boneOffset = STATIC_BONE_OFFSET;
            cmd.instance.actorId = actor.id;
            cmd.instance.emissive = lo->drone.emissive;
            cmd.instance.hueShiftStrength = 1.0f;
            renderer.submitWorldMesh(cmd);
        }
    }
}

void World::submitToRenderer(PixelRenderer& renderer, const Camera& camera) {
    float simT = simTimeSec();
    float stepT = std::floor(simT * 12.0f) / 12.0f;
    float animT = renderer.flags().stepped12fps ? stepT : simT;

    renderer.beginScene(camera, simT, stepT, getTexSrv(m_skyTexKey));

    // 1. Dynamic Scene Point Lights (Warm flickering forge hearth, cool blue crystals, mana lanterns!)
    for (const auto& l : m_lights) {
        float flick = 1.0f;
        if (l.flickerAmp > 0.0f) {
            flick = 1.0f + std::sin(animT * l.flickerSpeed) * l.flickerAmp;
        }
        renderer.addPointLight(l.pos, l.radius, l.color, l.intensity * flick);
    }

    // 2. Static & Animated 3D Pixel World Props
    for (const auto& p : m_props) {
        const Mesh3D* m = getMesh(p.meshKey);
        if (!m) continue;
        Vec3 pos = p.pos;
        if (p.bobAmp > 0.0f) pos.y += std::sin(animT * 3.5f + p.pos.x) * p.bobAmp;
        Vec3 rot{
            p.rotDeg.x * DEG2RAD,
            p.rotDeg.y * DEG2RAD + p.spinYSpeed * animT,
            p.rotDeg.z * DEG2RAD + p.spinZSpeed * animT
        };

        WorldDrawCmd cmd{};
        cmd.mesh = m;
        cmd.isCharacter = false;
        cmd.instance.world = Mat4::TRS(pos, rot, p.scale);
        cmd.instance.baseColor[0] = p.tint.x;
        cmd.instance.baseColor[1] = p.tint.y;
        cmd.instance.baseColor[2] = p.tint.z;
        cmd.instance.baseColor[3] = p.tint.w;
        cmd.instance.uvTransform[0] = p.uvScale.x;
        cmd.instance.uvTransform[1] = p.uvScale.y;
        cmd.instance.albedoTexIdx = getTexSrv(p.texKey);
        cmd.instance.boneOffset = STATIC_BONE_OFFSET;
        cmd.instance.actorId = p.actorId;
        cmd.instance.emissive = p.emissive;
        cmd.instance.hueShiftStrength = 1.0f;
        cmd.instance.flags = p.flags;
        renderer.submitWorldMesh(cmd);
    }

    // 3. Stepped-12fps 3D Characters (Hero, Monsters, NPCs)
    for (const auto& a : m_actors) {
        if (!a.alive) continue;
        submitActorSkinned(renderer, a, simT, stepT);
    }

    // 4. Pure 2D Stepped-Pixel VFX (Slash Arcs, Starbursts, Sparks, Shockwaves!)
    for (const auto& sv : m_slashes) {
        float u = static_cast<float>(sv.ticksLeft) / static_cast<float>(sv.maxTicks);
        VfxQuadGPU q{};
        q.posSize[0] = sv.pos.x; q.posSize[1] = sv.pos.y; q.posSize[2] = sv.pos.z; q.posSize[3] = 1.0f;
        q.color[0] = sv.color.x; q.color[1] = sv.color.y; q.color[2] = sv.color.z; q.color[3] = std::min(1.0f, u * 1.4f);
        q.uvRect[0] = 0; q.uvRect[1] = 0; q.uvRect[2] = 1; q.uvRect[3] = 1;
        q.sizeXY[0] = sv.size; q.sizeXY[1] = sv.size;
        q.rotation = sv.rotation;
        q.texIdx = getTexSrv(sv.texKey);
        q.flags = (sv.dir < 0.0f) ? 2u : 0u;
        renderer.submitVfxQuad(q, true);
    }

    for (const auto& sp : m_sparks) {
        VfxQuadGPU q{};
        q.posSize[0] = sp.pos.x; q.posSize[1] = sp.pos.y; q.posSize[2] = sp.pos.z; q.posSize[3] = 1.0f;
        q.color[0] = sp.color.x; q.color[1] = sp.color.y; q.color[2] = sp.color.z; q.color[3] = 1.0f;
        q.uvRect[0] = 0; q.uvRect[1] = 0; q.uvRect[2] = 1; q.uvRect[3] = 1;
        q.sizeXY[0] = sp.size; q.sizeXY[1] = sp.size;
        q.texIdx = INVALID_TEX_IDX;
        renderer.submitVfxQuad(q, true);
    }

    for (const auto& sw : m_shockwaves) {
        float u = static_cast<float>(sw.ticksLeft) / static_cast<float>(sw.maxTicks);
        VfxQuadGPU q{};
        q.posSize[0] = sw.pos.x; q.posSize[1] = sw.pos.y; q.posSize[2] = sw.pos.z; q.posSize[3] = 1.0f;
        q.color[0] = sw.color.x; q.color[1] = sw.color.y; q.color[2] = sw.color.z; q.color[3] = u;
        q.uvRect[0] = 0; q.uvRect[1] = 0; q.uvRect[2] = 1; q.uvRect[3] = 1;
        q.sizeXY[0] = sw.radius * 2.0f; q.sizeXY[1] = sw.radius * 2.0f;
        q.texIdx = getTexSrv("vfx_shockwave");
        q.flags = 8u; // groundFlatXZ
        renderer.submitVfxQuad(q, true);
    }

    // 5. Optional F2 Hitbox / Hurtbox / Z-Magnetism Wireframe Debug Overlay!
    if (renderer.flags().showHitboxes) {
        for (const auto& a : m_actors) {
            if (!a.alive) continue;
            Vec4 col = a.isPlayer ? Vec4{0.2f, 1.0f, 0.35f, 0.9f} : Vec4{1.0f, 0.8f, 0.2f, 0.9f};
            renderer.submitDebugBox({a.pos.x, a.pos.y + a.height * 0.5f, a.pos.z}, {a.radius, a.height * 0.5f, a.radius}, col);
            if (a.isPlayer && a.inSkill()) {
                const auto* sk = m_skills.find(a.currentSkillId);
                if (sk && a.skillTick >= sk->activeStartTick && a.skillTick <= sk->activeEndTick) {
                    float cx = a.pos.x + a.facingX * sk->hitboxOffsetX;
                    float cy = a.pos.y + (sk->hitboxYMin + sk->hitboxYMax) * 0.5f;
                    float hy = (sk->hitboxYMax - sk->hitboxYMin) * 0.5f;
                    renderer.submitDebugBox({cx, cy, a.pos.z}, {sk->hitboxHalfX, hy, zMagnetEnabled ? sk->hitboxHalfZ : 0.45f}, {1.0f, 0.18f, 0.22f, 1.0f});
                }
            }
        }
    }

    // 6. Crisp Retro Arcade Pixel HUD & Floating Damage Popups (rendered directly inside 640x360 pixel buffer!)
    if (renderer.flags().showPixelHud) {
        // Project 3D damage popups cleanly into logic pixel space!
        Mat4 vm, pm, vpm; Vec3 eye; float hor; Vec2 sp;
        camera.buildMatrices(renderer.flags().logicWidth, renderer.flags().logicHeight, vm, pm, vpm, eye, hor, sp);
        for (const auto& pop : m_popups) {
            using namespace DirectX;
            XMVECTOR wp = XMVectorSet(pop.pos.x, pop.pos.y, pop.pos.z, 1.0f);
            XMVECTOR clip = XMVector4Transform(wp, vpm.toXM());
            XMFLOAT4 c; XMStoreFloat4(&c, clip);
            if (c.w > 0.1f) {
                float sx = (c.x / c.w * 0.5f + 0.5f) * static_cast<float>(renderer.flags().logicWidth);
                float sy = (0.5f - c.y / c.w * 0.5f) * static_cast<float>(renderer.flags().logicHeight);
                renderer.drawPixelText(sx - 8.0f, sy, pop.text, pop.color, 1.0f);
            }
        }
        const auto* h = player();
        if (h) {
            // Top-left hero status bar
            renderer.drawPixelRect(10, 10, 148, 30, {0.06f, 0.08f, 0.14f, 0.78f});
            renderer.drawPixelRect(10, 10, 148, 1,  {0.35f, 0.78f, 0.98f, 0.9f});
            auto lit = m_loadouts.find(h->loadoutId);
            std::string clsName = (lit != m_loadouts.end()) ? lit->second.displayName : "ADVENTURER";
            renderer.drawPixelText(16, 14, clsName, {0.95f, 0.98f, 1.0f, 1.0f}, 1.0f);

            // HP bar
            renderer.drawPixelRect(16, 25, 134, 5, {0.18f, 0.08f, 0.10f, 1.0f});
            renderer.drawPixelRect(16, 25, 134.0f * clampf(h->hp / h->maxHp, 0.0f, 1.0f), 5, {0.90f, 0.22f, 0.26f, 1.0f});
            // MP bar
            renderer.drawPixelRect(16, 32, 134, 4, {0.08f, 0.14f, 0.24f, 1.0f});
            renderer.drawPixelRect(16, 32, 134.0f * clampf(h->mp / h->maxMp, 0.0f, 1.0f), 4, {0.20f, 0.76f, 1.0f, 1.0f});

            // Top-right Combo Counter!
            if (m_comboCount > 0) {
                float lx = static_cast<float>(renderer.flags().logicWidth) - 115.0f;
                renderer.drawPixelText(lx, 14, std::to_string(m_comboCount) + " HIT!", {0.35f, 0.96f, 1.0f, 1.0f}, 2.0f);
                if (!m_lastSkillBanner.empty()) {
                    renderer.drawPixelText(lx, 32, m_lastSkillBanner, {1.0f, 0.92f, 0.45f, 1.0f}, 1.0f);
                }
            }

            // Bottom subtle compact controls bar
            float ly = static_cast<float>(renderer.flags().logicHeight) - 14.0f;
            renderer.drawPixelRect(0, ly - 3, static_cast<float>(renderer.flags().logicWidth), 17, {0.05f, 0.07f, 0.12f, 0.62f});
            renderer.drawPixelText(10, ly, "WASD:MOVE  SHIFT:DASH  J:SWEEP  K:LAUNCH/SLAM  SPACE:JUMP  L:DRAW  1-3:GEAR  4:DYE  F1:EDITOR", {0.86f, 0.91f, 0.98f, 0.95f}, 1.0f);
        }
    }
}

nlohmann::json World::toStateJSON(const Camera& camera, const PixelRenderer& renderer) const {
    nlohmann::json j;
    j["tick"] = m_tickCount;
    j["simTime"] = simTimeSec();
    j["comboCount"] = m_comboCount;
    j["lastSkill"] = m_lastSkillBanner;
    j["zMagnetEnabled"] = zMagnetEnabled;
    j["scenePath"] = m_scenePath;

    j["camera"] = {
        {"pitchDeg", camera.params.pitchDeg},
        {"fovDeg", camera.params.fovDeg},
        {"distance", camera.params.distance},
        {"lookAheadX", camera.params.lookAheadX},
        {"texelSnap", camera.params.texelSnap},
        {"overrideFree", camera.params.overrideFree},
        {"focus", {camera.focus().x, camera.focus().y, camera.focus().z}}
    };

    const auto& rf = renderer.flags();
    j["render"] = {
        {"logicWidth", rf.logicWidth},
        {"logicHeight", rf.logicHeight},
        {"stepped12fps", rf.stepped12fps},
        {"snap8Dir", rf.snap8Dir},
        {"outlineEnabled", rf.outlineEnabled},
        {"xrayEnabled", rf.xrayEnabled},
        {"showHitboxes", rf.showHitboxes},
        {"showPixelHud", rf.showPixelHud},
        {"sunYawDeg", rf.sunYawDeg},
        {"sunPitchDeg", rf.sunPitchDeg}
    };

    j["actors"] = nlohmann::json::array();
    for (const auto& a : m_actors) {
        j["actors"].push_back({
            {"id", a.id}, {"name", a.name}, {"kind", a.kind}, {"isPlayer", a.isPlayer},
            {"pos", {a.pos.x, a.pos.y, a.pos.z}}, {"vel", {a.vel.x, a.vel.y, a.vel.z}},
            {"groundY", a.groundY}, {"onGround", a.onGround},
            {"yawDeg", a.rawYaw * RAD2DEG}, {"facingX", a.facingX},
            {"hp", a.hp}, {"maxHp", a.maxHp},
            {"skill", a.currentSkillId}, {"skillTick", a.skillTick},
            {"juggleHits", a.juggleHits}, {"hitstopTicks", a.hitstopTicks},
            {"loadout", a.loadoutId}, {"dyePalette", a.dyePalette}
        });
    }

    j["counts"] = {
        {"props", m_props.size()},
        {"lights", m_lights.size()},
        {"slashes", m_slashes.size()},
        {"sparks", m_sparks.size()},
        {"shockwaves", m_shockwaves.size()}
    };
    return j;
}

} // namespace pa
