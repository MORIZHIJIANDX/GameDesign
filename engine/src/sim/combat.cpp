#include <pa/sim/combat.h>
#include <pa/core/log.h>
#include <json.hpp>
#include <fstream>

namespace pa {

static AnimPoseType parsePose(const std::string& s) {
    if (s == "Swing1") return AnimPoseType::Swing1;
    if (s == "Swing2") return AnimPoseType::Swing2;
    if (s == "Swing3") return AnimPoseType::Swing3;
    if (s == "Uppercut") return AnimPoseType::Uppercut;
    if (s == "AirSlash") return AnimPoseType::AirSlash;
    if (s == "DiveSlam") return AnimPoseType::DiveSlam;
    if (s == "DrawSlash") return AnimPoseType::DrawSlash;
    return AnimPoseType::Swing1;
}

static std::string poseToString(AnimPoseType p) {
    switch (p) {
        case AnimPoseType::Swing1: return "Swing1";
        case AnimPoseType::Swing2: return "Swing2";
        case AnimPoseType::Swing3: return "Swing3";
        case AnimPoseType::Uppercut: return "Uppercut";
        case AnimPoseType::AirSlash: return "AirSlash";
        case AnimPoseType::DiveSlam: return "DiveSlam";
        case AnimPoseType::DrawSlash: return "DrawSlash";
        default: return "Swing1";
    }
}

void SkillLibrary::loadDefaults() {
    m_skills.clear();

    SkillFrameData s1{};
    s1.id = "sweep_1"; s1.animPose = AnimPoseType::Swing1;
    s1.totalTicks = 16; s1.cancelableFromTick = 9; s1.activeStartTick = 4; s1.activeEndTick = 8;
    s1.hitstopTicks = 2; s1.selfVelX = 2.6f;
    s1.hitboxOffsetX = 1.35f; s1.hitboxHalfX = 1.30f; s1.hitboxHalfZ = 1.65f;
    s1.damage = 42.0f; s1.launchVy = 0.6f; s1.knockbackX = 1.1f; s1.zMagnetPull = 0.55f;
    s1.hitstunTicks = 24; s1.whiteFlashTicks = 2; s1.cameraShake = 1.2f; s1.slashSize = 2.5f;
    m_skills[s1.id] = s1;

    SkillFrameData s2 = s1;
    s2.id = "sweep_2"; s2.animPose = AnimPoseType::Swing2;
    s2.totalTicks = 17; s2.cancelableFromTick = 10; s2.damage = 52.0f;
    s2.selfVelX = 3.0f; s2.zMagnetPull = 0.65f; s2.slashSize = 2.7f;
    m_skills[s2.id] = s2;

    SkillFrameData s3 = s1;
    s3.id = "sweep_3"; s3.animPose = AnimPoseType::Swing3;
    s3.totalTicks = 22; s3.cancelableFromTick = 14; s3.activeStartTick = 6; s3.activeEndTick = 11;
    s3.hitstopTicks = 4; s3.selfVelX = 4.4f; s3.hitboxOffsetX = 1.55f; s3.hitboxHalfX = 1.55f; s3.hitboxHalfZ = 1.85f;
    s3.damage = 85.0f; s3.launchVy = 3.1f; s3.knockbackX = 3.4f; s3.zMagnetPull = 0.55f;
    s3.hitstunTicks = 32; s3.cameraShake = 2.6f; s3.slashSize = 3.3f;
    m_skills[s3.id] = s3;

    SkillFrameData up{};
    up.id = "uppercut"; up.animPose = AnimPoseType::Uppercut;
    up.totalTicks = 19; up.cancelableFromTick = 11; up.activeStartTick = 4; up.activeEndTick = 9;
    up.hitstopTicks = 4; up.selfVelX = 2.8f;
    up.hitboxOffsetX = 1.35f; up.hitboxHalfX = 1.35f; up.hitboxHalfZ = 1.75f; up.hitboxYMax = 2.8f;
    up.damage = 70.0f; up.launchVy = 8.4f; up.knockbackX = 1.3f; up.zMagnetPull = 0.72f;
    up.hitstunTicks = 42; up.whiteFlashTicks = 3; up.cameraShake = 2.9f; up.slashSize = 2.9f;
    m_skills[up.id] = up;

    SkillFrameData air{};
    air.id = "air_slash"; air.animPose = AnimPoseType::AirSlash;
    air.totalTicks = 14; air.cancelableFromTick = 8; air.activeStartTick = 3; air.activeEndTick = 7;
    air.hitstopTicks = 3; air.selfVelX = 2.4f; air.selfVelY = 2.8f;
    air.hitboxOffsetX = 1.35f; air.hitboxHalfX = 1.35f; air.hitboxHalfZ = 1.65f; air.hitboxYMin = -1.4f; air.hitboxYMax = 1.8f;
    air.damage = 48.0f; air.launchVy = 4.9f; air.knockbackX = 1.4f; air.zMagnetPull = 0.50f;
    air.hitstunTicks = 30; air.whiteFlashTicks = 2; air.cameraShake = 1.8f; air.slashSize = 2.6f; air.airOnly = true;
    m_skills[air.id] = air;

    SkillFrameData slam{};
    slam.id = "dive_slam"; slam.animPose = AnimPoseType::DiveSlam;
    slam.totalTicks = 40; slam.cancelableFromTick = 36; slam.activeStartTick = 2; slam.activeEndTick = 38;
    slam.hitstopTicks = 5; slam.selfVelX = 2.0f; slam.selfVelY = -14.5f;
    slam.hitboxOffsetX = 0.0f; slam.hitboxHalfX = 3.2f; slam.hitboxHalfZ = 2.3f; slam.hitboxYMin = -0.6f; slam.hitboxYMax = 2.4f;
    slam.damage = 115.0f; slam.launchVy = 5.8f; slam.knockbackX = 1.8f; slam.zMagnetPull = 0.45f;
    slam.hitstunTicks = 38; slam.whiteFlashTicks = 3; slam.cameraShake = 4.5f; slam.slashSize = 4.2f;
    slam.airOnly = true; slam.isDiveSlam = true;
    m_skills[slam.id] = slam;

    SkillFrameData draw{};
    draw.id = "draw_slash"; draw.animPose = AnimPoseType::DrawSlash;
    draw.totalTicks = 26; draw.cancelableFromTick = 18; draw.activeStartTick = 6; draw.activeEndTick = 12;
    draw.hitstopTicks = 6; draw.selfVelX = 5.8f;
    draw.hitboxOffsetX = 2.25f; draw.hitboxHalfX = 2.65f; draw.hitboxHalfZ = 2.45f; draw.hitboxYMax = 3.0f;
    draw.damage = 165.0f; draw.launchVy = 5.4f; draw.knockbackX = 6.0f; draw.zMagnetPull = 0.45f;
    draw.hitstunTicks = 46; draw.whiteFlashTicks = 4; draw.cameraShake = 4.8f; draw.slashSize = 5.2f;
    m_skills[draw.id] = draw;
}

bool SkillLibrary::loadFromJSON(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) {
        loadDefaults();
        return false;
    }
    try {
        nlohmann::json j;
        f >> j;
        m_skills.clear();
        for (const auto& item : j.at("skills")) {
            SkillFrameData s{};
            s.id = item.at("id").get<std::string>();
            s.animPose = parsePose(item.value("animPose", "Swing1"));
            s.totalTicks = item.value("totalTicks", 16);
            s.cancelableFromTick = item.value("cancelableFromTick", 10);
            s.activeStartTick = item.value("activeStartTick", 4);
            s.activeEndTick = item.value("activeEndTick", 9);
            s.hitstopTicks = item.value("hitstopTicks", 3);
            s.selfVelX = item.value("selfVelX", 2.0f);
            s.selfVelY = item.value("selfVelY", 0.0f);
            s.hitboxOffsetX = item.value("hitboxOffsetX", 1.25f);
            s.hitboxHalfX = item.value("hitboxHalfX", 1.2f);
            s.hitboxHalfZ = item.value("hitboxHalfZ", 1.55f);
            s.hitboxYMin = item.value("hitboxYMin", -0.4f);
            s.hitboxYMax = item.value("hitboxYMax", 2.2f);
            s.damage = item.value("damage", 45.0f);
            s.launchVy = item.value("launchVy", 0.5f);
            s.knockbackX = item.value("knockbackX", 1.0f);
            s.zMagnetPull = item.value("zMagnetPull", 0.55f);
            s.hitstunTicks = item.value("hitstunTicks", 24);
            s.whiteFlashTicks = item.value("whiteFlashTicks", 2);
            s.cameraShake = item.value("cameraShake", 1.6f);
            s.slashSize = item.value("slashSize", 2.5f);
            s.airOnly = item.value("airOnly", false);
            s.isDiveSlam = item.value("isDiveSlam", false);
            m_skills[s.id] = s;
        }
        logInfo("Loaded " + std::to_string(m_skills.size()) + " skills from " + path);
        return true;
    } catch (const std::exception& e) {
        logError(std::string("Skill JSON parse error: ") + e.what());
        loadDefaults();
        return false;
    }
}

bool SkillLibrary::saveToJSON(const std::string& path) const {
    nlohmann::json root;
    root["skills"] = nlohmann::json::array();
    for (const auto& [id, s] : m_skills) {
        root["skills"].push_back({
            {"id", s.id}, {"animPose", poseToString(s.animPose)},
            {"totalTicks", s.totalTicks}, {"cancelableFromTick", s.cancelableFromTick},
            {"activeStartTick", s.activeStartTick}, {"activeEndTick", s.activeEndTick},
            {"hitstopTicks", s.hitstopTicks}, {"selfVelX", s.selfVelX}, {"selfVelY", s.selfVelY},
            {"hitboxOffsetX", s.hitboxOffsetX}, {"hitboxHalfX", s.hitboxHalfX},
            {"hitboxHalfZ", s.hitboxHalfZ}, {"hitboxYMin", s.hitboxYMin}, {"hitboxYMax", s.hitboxYMax},
            {"damage", s.damage}, {"launchVy", s.launchVy}, {"knockbackX", s.knockbackX},
            {"zMagnetPull", s.zMagnetPull}, {"hitstunTicks", s.hitstunTicks},
            {"whiteFlashTicks", s.whiteFlashTicks}, {"cameraShake", s.cameraShake},
            {"slashSize", s.slashSize}, {"airOnly", s.airOnly}, {"isDiveSlam", s.isDiveSlam}
        });
    }
    std::ofstream out(path);
    if (!out.is_open()) return false;
    out << root.dump(2);
    return true;
}

const SkillFrameData* SkillLibrary::find(const std::string& id) const {
    auto it = m_skills.find(id);
    return (it == m_skills.end()) ? nullptr : &it->second;
}

} // namespace pa
