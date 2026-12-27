#pragma once
#include <pa/renderer/pixel_renderer.h>
#include <pa/renderer/camera.h>
#include <pa/sim/world.h>
#include <string>

namespace pa {

struct EditorActions {
    bool requestShaderReload = false;
    bool requestCapturePixelPng = false;
    bool requestCaptureSwapPng = false;
    bool requestResetArena = false;
    bool requestAutoCombo = false;
    bool requestSaveScene = false;
    bool requestSaveSkills = false;
    std::string equipLoadoutId;
    int equipDyePalette = -1;
};

class ImGuiEditor {
public:
    bool visible = false;

    EditorActions draw(World& world, Camera& camera, PixelRenderer& renderer,
                       const std::string& gpuName, float fps, uint16_t agentPort, bool agentRunning);

private:
    std::string m_selectedSkill = "uppercut";
    int m_selectedProp = 0;
};

} // namespace pa
