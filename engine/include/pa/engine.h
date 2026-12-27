#pragma once
#include <pa/core/file_watcher.h>
#include <pa/platform/window.h>
#include <pa/platform/audio.h>
#include <pa/rhi/d3d12_context.h>
#include <pa/renderer/camera.h>
#include <pa/renderer/pixel_renderer.h>
#include <pa/sim/world.h>
#include <pa/agent/agent_server.h>
#include <pa/editor/imgui_editor.h>
#include <json.hpp>
#include <string>

namespace pa {

struct EngineConfig {
    std::string title = "PixelArad Engine - Sunlit Magitech Demo";
    uint32_t windowWidth = 1280;
    uint32_t windowHeight = 720;
    std::string shaderDir;
    std::string assetDir;
    std::string dataDir;
    std::string initialScene;
    bool headless = false;
    bool enableD3D12Debug = false;
    bool enableAudio = true;
    uint16_t agentHttpPort = 17777; // 0 to disable HTTP server
    bool agentStdio = false;
    std::string agentScriptPath;
};

class Engine {
public:
    bool init(const EngineConfig& cfg);
    void shutdown();

    // Main loop (handles Interactive Window, --script batch, --agent-stdio, and live HTTP Agent API!)
    int run();

    // Direct programmatic AI-Agent command execution
    nlohmann::json executeAgentCommand(const nlohmann::json& cmdObj);
    nlohmann::json getCommandSchema() const;

    // Renders one frame cleanly (used both interactively and synchronously before GPU screenshots!)
    void renderSingleFrame(bool vsync);

    World& world() { return m_world; }
    Camera& camera() { return m_camera; }
    PixelRenderer& renderer() { return m_renderer; }

private:
    int runAgentScriptFile(const std::string& path);
    int runAgentStdioLoop();
    void pollHotReload();
    VirtualInput gatherHumanInput();

    EngineConfig m_cfg{};
    Window m_window;
    AudioSystem m_audio;
    D3D12Context m_d3d;
    PixelRenderer m_renderer;
    Camera m_camera;
    World m_world;
    FileWatcher m_watcher;
    AgentHttpServer m_httpServer;
    ImGuiEditor m_editor;

    bool m_running = false;
    bool m_quitRequested = false;
    float m_fps = 60.0f;
    int m_screenshotCounter = 1;
    // Queued virtual input injected by AI Agent for N deterministic 60Hz ticks
    VirtualInput m_agentHeldInput{};
    int m_agentHeldTicks = 0;
};

} // namespace pa
