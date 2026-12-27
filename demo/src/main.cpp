#include <pa/engine.h>
#include <pa/core/log.h>
#include <filesystem>
#include <string>
#include <iostream>

static std::string resolvePath(const std::string& rel) {
    namespace fs = std::filesystem;
    if (fs::exists(rel)) return fs::absolute(rel).string();
    fs::path fromSrc = fs::path(PA_SOURCE_ROOT) / rel;
    if (fs::exists(fromSrc)) return fs::absolute(fromSrc).string();
    return rel;
}

static void printUsage() {
    std::cout << "PixelArad Engine & Sunlit Magitech Demo (C++20 + Native D3D12)\n"
              << "Usage: PixelAradDemo.exe [options]\n"
              << "  --headless                 Run without displaying a desktop window\n"
              << "  --script <path.json>       Execute deterministic AI-Agent JSON batch script & exit\n"
              << "  --agent-stdio              Run interactive line-delimited JSONL Agent control over stdin/stdout\n"
              << "  --agent-port <port>        Localhost HTTP JSON control port (default: 17777, 0 to disable)\n"
              << "  --scene <path.json>        Load custom scene JSON\n"
              << "  --width <px> --height <px> Initial window resolution (default: 1280x720)\n"
              << "  --d3d12-debug              Enable D3D12 Debug Layer\n"
              << "  --no-audio                 Mute procedural audio synthesizer\n"
              << "\nHuman Controls:\n"
              << "  WASD / Arrows : 360 Move (8-Dir Discrete Snap)   Shift : Dash\n"
              << "  J / LMB       : 3-Hit Sweep / Midair Juggle      K / RMB : Uppercut Launcher / Dive Slam\n"
              << "  Space         : Jump                             L : Draw Sword Slash\n"
              << "  1 / 2 / 3     : Hot-swap 9-Slot Gear Loadouts    4 : Cycle Armor Dye LUT\n"
              << "  T             : Auto-Combo Showcase              R : Reset Arena\n"
              << "  F1            : Toggle ImGui Editor              F2 : Toggle Hitboxes\n"
              << "  F5            : Hot-Reload Shaders               F12 : Capture PNG Screenshot\n"
              << "  Alt+Enter     : Toggle Fullscreen                H : Toggle Pixel HUD\n";
}

int main(int argc, char** argv) {
    pa::EngineConfig cfg{};
    cfg.shaderDir    = resolvePath("engine/shaders");
    cfg.assetDir     = resolvePath("demo/assets");
    cfg.dataDir      = resolvePath("demo/data");
    cfg.initialScene = resolvePath("demo/data/scenes/sunlit_ruins.json");

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--help" || a == "-h") {
            printUsage();
            return 0;
        } else if (a == "--headless") {
            cfg.headless = true;
        } else if (a == "--agent-stdio") {
            cfg.agentStdio = true;
        } else if (a == "--d3d12-debug") {
            cfg.enableD3D12Debug = true;
        } else if (a == "--no-audio") {
            cfg.enableAudio = false;
        } else if (a == "--script" && i + 1 < argc) {
            cfg.agentScriptPath = argv[++i];
        } else if (a == "--scene" && i + 1 < argc) {
            cfg.initialScene = argv[++i];
        } else if (a == "--agent-port" && i + 1 < argc) {
            cfg.agentHttpPort = static_cast<uint16_t>(std::stoi(argv[++i]));
        } else if (a == "--width" && i + 1 < argc) {
            cfg.windowWidth = static_cast<uint32_t>(std::stoi(argv[++i]));
        } else if (a == "--height" && i + 1 < argc) {
            cfg.windowHeight = static_cast<uint32_t>(std::stoi(argv[++i]));
        }
    }

    pa::Engine engine;
    if (!engine.init(cfg)) {
        pa::logError("PixelArad Engine failed to initialize.");
        return 1;
    }

    int exitCode = engine.run();
    engine.shutdown();
    return exitCode;
}
