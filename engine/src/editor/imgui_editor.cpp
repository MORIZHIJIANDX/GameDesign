#include <pa/editor/imgui_editor.h>
#include <pa/core/log.h>
#include <imgui.h>

namespace pa {

EditorActions ImGuiEditor::draw(World& world, Camera& camera, PixelRenderer& renderer,
                                const std::string& gpuName, float fps, uint16_t agentPort, bool agentRunning) {
    EditorActions act{};
    if (!visible) return act;

    ImGui::SetNextWindowPos(ImVec2(14, 14), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(360, 620), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("PixelArad Engine Editor (F1)", &visible)) {
        ImGui::Text("GPU: %s", gpuName.c_str());
        ImGui::Text("FPS: %.1f | Tick: %llu | Actors: %zu", fps, world.tickCount(), world.actors().size());
        if (agentRunning) {
            ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.65f, 1.0f), "AI-Agent API: http://127.0.0.1:%u", agentPort);
        }
        ImGui::Separator();

        if (ImGui::CollapsingHeader("1. Camera & Pixelation Pipeline", ImGuiTreeNodeFlags_DefaultOpen)) {
            auto& rf = renderer.flags();
            ImGui::SliderFloat("Pitch (15-22 Golden)", &camera.params.pitchDeg, 12.0f, 45.0f, "%.1f deg");
            ImGui::SliderFloat("FOV", &camera.params.fovDeg, 28.0f, 65.0f, "%.1f deg");
            ImGui::SliderFloat("Distance", &camera.params.distance, 6.0f, 20.0f, "%.1f m");
            ImGui::SliderFloat("Look-Ahead X", &camera.params.lookAheadX, 0.0f, 3.0f, "%.2f m");
            ImGui::Checkbox("Texel Snapping (Anti-Shimmer)", &camera.params.texelSnap);
            ImGui::Checkbox("Stepped 12fps Animation", &rf.stepped12fps);
            ImGui::Checkbox("8-Dir Exploration Snap", &rf.snap8Dir);
            ImGui::Checkbox("Depth-Aware 1px Outline", &rf.outlineEnabled);
            ImGui::Checkbox("Occluded Bayer 2x2 X-Ray", &rf.xrayEnabled);
            ImGui::Checkbox("Show Hitboxes (F2)", &rf.showHitboxes);
            ImGui::Checkbox("Show Pixel HUD", &rf.showPixelHud);

            ImGui::Text("Logic Pixel Canvas:");
            if (ImGui::Button("480x270 (Chunky)")) renderer.resizeLogicBuffer(480, 270);
            ImGui::SameLine();
            if (ImGui::Button("640x360 (Crisp)")) renderer.resizeLogicBuffer(640, 360);

            ImGui::SliderFloat("Sun Yaw", &rf.sunYawDeg, -180.0f, 180.0f, "%.0f");
            ImGui::SliderFloat("Sun Pitch", &rf.sunPitchDeg, 15.0f, 80.0f, "%.0f");

            if (ImGui::Button("Hot-Reload Shaders (F5)")) act.requestShaderReload = true;
            ImGui::SameLine();
            if (ImGui::Button("Capture PNG (F12)")) act.requestCapturePixelPng = true;
            if (!renderer.lastShaderError().empty()) {
                ImGui::TextColored(ImVec4(1, 0.35f, 0.35f, 1), "Shader Err: %s", renderer.lastShaderError().c_str());
            }
        }

        if (ImGui::CollapsingHeader("2. Hero 9-Slot Loadout & DNF Combat", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (ImGui::Button("1: Rune Knight")) act.equipLoadoutId = "rune_knight";
            ImGui::SameLine();
            if (ImGui::Button("2: Steam Gunner")) act.equipLoadoutId = "steam_gunner";
            ImGui::SameLine();
            if (ImGui::Button("3: Arcane Mage")) act.equipLoadoutId = "arcane_mage";

            static const char* kDyeNames[] = {"Default", "Royal Blue", "Crimson", "Emerald", "Gold Brass", "Void Violet"};
            auto* p = world.player();
            int curDye = p ? static_cast<int>(p->dyePalette) : 0;
            if (ImGui::Combo("Armor Dye LUT", &curDye, kDyeNames, 6)) {
                act.equipDyePalette = curDye;
            }

            ImGui::Checkbox("Z-Axis Hit Magnetism", &world.zMagnetEnabled);
            ImGui::Checkbox("Enemy AI Patrol/Chase", &world.aiEnemiesActive);
            if (ImGui::Button("Play Auto-Combo Showcase")) act.requestAutoCombo = true;
            ImGui::SameLine();
            if (ImGui::Button("Reset Arena")) act.requestResetArena = true;

            if (ImGui::Button("+ Spawn Goblin")) {
                Vec3 sp = p ? Vec3{p->pos.x + 2.5f, p->pos.y, p->pos.z} : Vec3{2, 0, 0};
                world.spawnActor("goblin", sp);
            }
            ImGui::SameLine();
            if (ImGui::Button("+ Spawn Sentinel")) {
                Vec3 sp = p ? Vec3{p->pos.x + 3.0f, p->pos.y, p->pos.z + 0.5f} : Vec3{3, 0, 0};
                world.spawnActor("sentinel", sp);
            }
        }

        if (ImGui::CollapsingHeader("3. Skill Frame-Data & Hitbox Editor")) {
            auto& skills = world.skills().all();
            if (ImGui::BeginCombo("Skill", m_selectedSkill.c_str())) {
                for (const auto& [id, _] : skills) {
                    bool sel = (id == m_selectedSkill);
                    if (ImGui::Selectable(id.c_str(), sel)) m_selectedSkill = id;
                }
                ImGui::EndCombo();
            }
            auto it = skills.find(m_selectedSkill);
            if (it != skills.end()) {
                auto& s = it->second;
                ImGui::SliderInt("Total Ticks", &s.totalTicks, 8, 45);
                ImGui::SliderInt("Active Start", &s.activeStartTick, 1, s.totalTicks);
                ImGui::SliderInt("Active End", &s.activeEndTick, s.activeStartTick, s.totalTicks);
                ImGui::SliderInt("Hitstop Ticks", &s.hitstopTicks, 0, 12);
                ImGui::SliderFloat("Hitbox Half-Z", &s.hitboxHalfZ, 0.3f, 3.5f, "%.2f m");
                ImGui::SliderFloat("Z-Magnet Pull", &s.zMagnetPull, 0.0f, 1.0f, "%.2f");
                ImGui::SliderFloat("Launch Vy", &s.launchVy, 0.0f, 12.0f, "%.2f");
                ImGui::SliderFloat("Damage", &s.damage, 10.0f, 300.0f, "%.0f");
                if (ImGui::Button("Save skills.json")) act.requestSaveSkills = true;
            }
        }

        if (ImGui::CollapsingHeader("4. Scene Props & Lights")) {
            auto& props = world.props();
            if (!props.empty()) {
                m_selectedProp = std::clamp(m_selectedProp, 0, static_cast<int>(props.size()) - 1);
                if (ImGui::BeginCombo("Prop", props[m_selectedProp].name.c_str())) {
                    for (int i = 0; i < static_cast<int>(props.size()); ++i) {
                        if (ImGui::Selectable(props[i].name.c_str(), i == m_selectedProp)) m_selectedProp = i;
                    }
                    ImGui::EndCombo();
                }
                auto& pr = props[m_selectedProp];
                ImGui::DragFloat3("Pos", &pr.pos.x, 0.05f);
                ImGui::DragFloat3("Rot Deg", &pr.rotDeg.x, 1.0f);
                ImGui::DragFloat3("Scale", &pr.scale.x, 0.05f);
                if (ImGui::Button("Save Scene JSON")) act.requestSaveScene = true;
            }
        }

        if (ImGui::CollapsingHeader("5. Engine & AI-Agent Log")) {
            auto logs = Logger::instance().snapshot();
            ImGui::BeginChild("LogScroll", ImVec2(0, 120), true);
            for (const auto& l : logs) {
                ImVec4 c = (l.level == LogLevel::Error) ? ImVec4(1, 0.4f, 0.4f, 1)
                         : (l.level == LogLevel::Warn ? ImVec4(1, 0.85f, 0.35f, 1) : ImVec4(0.82f, 0.9f, 0.95f, 1));
                ImGui::TextColored(c, "%s", l.message.c_str());
            }
            if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) ImGui::SetScrollHereY(1.0f);
            ImGui::EndChild();
        }
    }
    ImGui::End();
    return act;
}

} // namespace pa
