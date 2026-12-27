#include <pa/engine.h>
#include <pa/core/log.h>
#include <imgui.h>
#include <chrono>
#include <fstream>
#include <iostream>
#include <filesystem>

namespace pa {

bool Engine::init(const EngineConfig& cfg) {
    m_cfg = cfg;
    if (!m_window.create(cfg.title, cfg.windowWidth, cfg.windowHeight, cfg.headless)) {
        return false;
    }
    if (!m_d3d.init(m_window.hwnd(), cfg.windowWidth, cfg.windowHeight, cfg.enableD3D12Debug)) {
        return false;
    }
    if (!cfg.headless) {
        m_d3d.initImGui(m_window.hwnd());
    }
    if (!m_renderer.init(m_d3d, cfg.shaderDir)) {
        logError("PixelRenderer initialization failed: " + m_renderer.lastShaderError());
        return false;
    }
    m_audio.init(cfg.enableAudio && !cfg.headless);
    if (!m_world.init(m_d3d, cfg.assetDir, cfg.dataDir)) {
        return false;
    }
    if (!cfg.initialScene.empty()) {
        m_world.loadSceneJSON(cfg.initialScene);
        if (auto* p = m_world.player()) {
            m_camera.snapTo({p->pos.x + 1.0f, p->groundY + m_camera.params.focusHeight, p->pos.z + 0.35f});
        }
    }

    m_watcher.addDirectory(cfg.shaderDir);
    m_watcher.addDirectory(cfg.assetDir);
    m_watcher.addDirectory(cfg.dataDir);

    if (cfg.agentHttpPort > 0 && cfg.agentScriptPath.empty() && !cfg.agentStdio) {
        m_httpServer.start(cfg.agentHttpPort);
    }

    m_running = true;
    return true;
}

void Engine::shutdown() {
    if (!m_running) return;
    m_httpServer.stop();
    m_world.shutdown();
    m_renderer.shutdown();
    m_audio.shutdown();
    m_d3d.shutdown();
    m_window.destroy();
    m_running = false;
}

nlohmann::json Engine::getCommandSchema() const {
    return {
        {"engine", "PixelArad"},
        {"version", "1.1"},
        {"commands", {
            {{"cmd", "get_state"}, {"args", nlohmann::json::object()}, {"desc", "Returns full telemetry JSON (camera, render flags, player & enemy states, combo, VFX counts)"}},
            {{"cmd", "set_camera"}, {"args", {{"pitchDeg", "float"}, {"fovDeg", "float"}, {"distance", "float"}, {"lookAheadX", "float"}, {"texelSnap", "bool"}, {"overrideFree", "bool"}, {"freeFocus", "[x,y,z]"}}}, {"desc", "Adjust camera parameters or set free inspection focus"}},
            {{"cmd", "set_render_flags"}, {"args", {{"logicWidth", "uint"}, {"logicHeight", "uint"}, {"stepped12fps", "bool"}, {"snap8Dir", "bool"}, {"outlineEnabled", "bool"}, {"xrayEnabled", "bool"}, {"showHitboxes", "bool"}, {"showPixelHud", "bool"}, {"sunYawDeg", "float"}, {"sunPitchDeg", "float"}}}, {"desc", "Toggle pixelation, 12fps stepped animation, outline, Bayer X-Ray, HUD, sun angle"}},
            {{"cmd", "set_input"}, {"args", {{"moveX", "float"}, {"moveZ", "float"}, {"attack", "bool"}, {"launch", "bool"}, {"jump", "bool"}, {"drawSlash", "bool"}, {"dash", "bool"}, {"ticks", "int"}}}, {"desc", "Inject virtual controller input held for N 60Hz ticks"}},
            {{"cmd", "step_ticks"}, {"args", {{"ticks", "int"}}}, {"desc", "Deterministically advance simulation by N fixed 60Hz ticks"}},
            {{"cmd", "equip_loadout"}, {"args", {{"loadout", "rune_knight|steam_gunner|arcane_mage"}, {"dyePalette", "0..5"}}}, {"desc", "Hot-swap 9-slot 3D equipment loadout and dye LUT"}},
            {{"cmd", "teleport_player"}, {"args", {{"pos", "[x,y,z]"}, {"yawDeg", "float"}}}, {"desc", "Move player immediately to world coordinates"}},
            {{"cmd", "spawn_entity"}, {"args", {{"kind", "goblin|sentinel|npc"}, {"pos", "[x,y,z]"}, {"name", "string"}}}, {"desc", "Spawn an enemy or NPC"}},
            {{"cmd", "despawn_entity"}, {"args", {{"id", "uint"}}}, {"desc", "Remove an entity by actorId"}},
            {{"cmd", "trigger_auto_combo"}, {"args", nlohmann::json::object()}, {"desc", "Reset arena with 3 Z-staggered monsters and play full DNF juggle combo"}},
            {{"cmd", "set_combat_flags"}, {"args", {{"zMagnetEnabled", "bool"}, {"aiEnemiesActive", "bool"}}}, {"desc", "Toggle Z-axis magnetism or enemy AI"}},
            {{"cmd", "reset_arena"}, {"args", nlohmann::json::object()}, {"desc", "Restore initial scene actors and reset combo"}},
            {{"cmd", "load_scene"}, {"args", {{"path", "string"}}}, {"desc", "Load a JSON scene file"}},
            {{"cmd", "save_scene"}, {"args", {{"path", "string"}}}, {"desc", "Save current scene JSON"}},
            {{"cmd", "reload_assets"}, {"args", nlohmann::json::object()}, {"desc", "Hot-reload HLSL shaders, skills.json, and loadouts.json"}},
            {{"cmd", "capture_screenshot"}, {"args", {{"path", "string"}, {"mode", "pixel|swapchain"}}}, {"desc", "Render current frame on D3D12 GPU and read back crisp PNG screenshot"}},
            {{"cmd", "quit"}, {"args", nlohmann::json::object()}, {"desc", "Cleanly shut down the engine"}}
        }}
    };
}

nlohmann::json Engine::executeAgentCommand(const nlohmann::json& cmdObj) {
    std::string cmd = cmdObj.value("cmd", "");
    nlohmann::json args = cmdObj.contains("args") ? cmdObj["args"] : cmdObj;
    nlohmann::json res = {{"ok", true}, {"cmd", cmd}};

    try {
        if (cmd == "get_schema" || cmd == "list_commands") {
            res["schema"] = getCommandSchema();
        } else if (cmd == "get_state") {
            res["state"] = m_world.toStateJSON(m_camera, m_renderer);
        } else if (cmd == "set_camera") {
            auto& cp = m_camera.params;
            if (args.contains("pitchDeg")) cp.pitchDeg = args["pitchDeg"].get<float>();
            if (args.contains("fovDeg")) cp.fovDeg = args["fovDeg"].get<float>();
            if (args.contains("distance")) cp.distance = args["distance"].get<float>();
            if (args.contains("focusHeight")) cp.focusHeight = args["focusHeight"].get<float>();
            if (args.contains("lookAheadX")) cp.lookAheadX = args["lookAheadX"].get<float>();
            if (args.contains("texelSnap")) cp.texelSnap = args["texelSnap"].get<bool>();
            if (args.contains("overrideFree")) cp.overrideFree = args["overrideFree"].get<bool>();
            if (args.contains("freeFocus") && args["freeFocus"].is_array() && args["freeFocus"].size() >= 3) {
                cp.freeFocus = {args["freeFocus"][0].get<float>(), args["freeFocus"][1].get<float>(), args["freeFocus"][2].get<float>()};
                m_camera.snapTo(cp.freeFocus);
            }
            if (args.value("snapNow", false)) {
                if (auto* p = m_world.player()) {
                    m_camera.snapTo({p->pos.x + p->facingX * cp.lookAheadX, p->groundY + cp.focusHeight, p->pos.z + 0.35f});
                }
            }
        } else if (cmd == "set_render_flags") {
            auto& rf = m_renderer.flags();
            if (args.contains("logicWidth") && args.contains("logicHeight")) {
                m_renderer.resizeLogicBuffer(args["logicWidth"].get<uint32_t>(), args["logicHeight"].get<uint32_t>());
            }
            if (args.contains("stepped12fps")) rf.stepped12fps = args["stepped12fps"].get<bool>();
            if (args.contains("snap8Dir")) rf.snap8Dir = args["snap8Dir"].get<bool>();
            if (args.contains("outlineEnabled")) rf.outlineEnabled = args["outlineEnabled"].get<bool>();
            if (args.contains("xrayEnabled")) rf.xrayEnabled = args["xrayEnabled"].get<bool>();
            if (args.contains("showHitboxes")) rf.showHitboxes = args["showHitboxes"].get<bool>();
            if (args.contains("showPixelHud")) rf.showPixelHud = args["showPixelHud"].get<bool>();
            if (args.contains("sunYawDeg")) rf.sunYawDeg = args["sunYawDeg"].get<float>();
            if (args.contains("sunPitchDeg")) rf.sunPitchDeg = args["sunPitchDeg"].get<float>();
        } else if (cmd == "set_combat_flags") {
            if (args.contains("zMagnetEnabled")) m_world.zMagnetEnabled = args["zMagnetEnabled"].get<bool>();
            if (args.contains("aiEnemiesActive")) m_world.aiEnemiesActive = args["aiEnemiesActive"].get<bool>();
        } else if (cmd == "set_input") {
            VirtualInput vi{};
            vi.moveX = args.value("moveX", 0.0f);
            vi.moveZ = args.value("moveZ", 0.0f);
            vi.attackPressed = args.value("attack", false);
            vi.launchPressed = args.value("launch", false);
            vi.jumpPressed = args.value("jump", false);
            vi.drawSlashPressed = args.value("drawSlash", false);
            vi.dashDown = args.value("dash", false);
            int ticks = std::max(1, args.value("ticks", 1));
            bool stepNow = args.value("stepImmediately", true);
            if (stepNow) {
                for (int i = 0; i < ticks; ++i) {
                    VirtualInput tickIn = vi;
                    if (i > 0) {
                        tickIn.attackPressed = tickIn.launchPressed = tickIn.jumpPressed = tickIn.drawSlashPressed = false;
                    }
                    m_world.stepTick(tickIn, nullptr, &m_camera);
                    if (auto* p = m_world.player()) m_camera.update(1.0f / 60.0f, p->pos, p->groundY, p->facingX);
                }
            } else {
                m_agentHeldInput = vi;
                m_agentHeldTicks = ticks;
            }
        } else if (cmd == "step_ticks") {
            int ticks = std::max(1, args.value("ticks", 1));
            for (int i = 0; i < ticks; ++i) {
                VirtualInput empty{};
                m_world.stepTick(empty, nullptr, &m_camera);
                if (auto* p = m_world.player()) m_camera.update(1.0f / 60.0f, p->pos, p->groundY, p->facingX);
            }
            res["tick"] = m_world.tickCount();
        } else if (cmd == "equip_loadout") {
            std::string lo = args.value("loadout", "");
            uint32_t dye = args.contains("dyePalette") ? args["dyePalette"].get<uint32_t>() : 0xFFFFFFFFu;
            res["ok"] = m_world.equipPlayerLoadout(lo, dye);
        } else if (cmd == "teleport_player") {
            if (auto* p = m_world.player()) {
                if (args.contains("pos") && args["pos"].is_array() && args["pos"].size() >= 3) {
                    p->pos = {args["pos"][0].get<float>(), args["pos"][1].get<float>(), args["pos"][2].get<float>()};
                    float gy = p->pos.y;
                    if (m_world.terrain().queryGroundY(p->pos.x, p->pos.z, p->pos.y + 2.0f, gy)) {
                        p->groundY = gy;
                        if (args.value("snapToGround", true)) p->pos.y = gy;
                    }
                    p->vel = {0, 0, 0};
                    p->onGround = true;
                }
                if (args.contains("yawDeg")) {
                    p->rawYaw = args["yawDeg"].get<float>() * DEG2RAD;
                    p->facingX = (std::sin(p->rawYaw) >= 0.0f) ? 1.0f : -1.0f;
                }
                if (args.value("snapCamera", true)) {
                    m_camera.snapTo({p->pos.x + p->facingX * m_camera.params.lookAheadX, p->groundY + m_camera.params.focusHeight, p->pos.z + 0.35f});
                }
            }
        } else if (cmd == "spawn_entity") {
            std::string kind = args.value("kind", "goblin");
            Vec3 pos{0, 0, 0};
            if (args.contains("pos") && args["pos"].is_array() && args["pos"].size() >= 3) {
                pos = {args["pos"][0].get<float>(), args["pos"][1].get<float>(), args["pos"][2].get<float>()};
            }
            uint32_t id = m_world.spawnActor(kind, pos, args.value("name", ""));
            res["id"] = id;
        } else if (cmd == "despawn_entity") {
            res["ok"] = m_world.despawnActor(args.value("id", 0u));
        } else if (cmd == "trigger_auto_combo") {
            m_world.triggerAutoComboShowcase();
            if (auto* p = m_world.player()) {
                m_camera.snapTo({p->pos.x + 1.1f, p->groundY + m_camera.params.focusHeight, p->pos.z + 0.35f});
            }
        } else if (cmd == "reset_arena") {
            m_world.resetArena();
        } else if (cmd == "load_scene") {
            res["ok"] = m_world.loadSceneJSON(args.value("path", m_cfg.initialScene));
        } else if (cmd == "save_scene") {
            res["ok"] = m_world.saveSceneJSON(args.value("path", m_world.currentScenePath()));
        } else if (cmd == "reload_assets") {
            std::string err;
            bool ok = m_renderer.reloadShaders(&err);
            m_world.skills().loadFromJSON(m_world.skillsPath());
            m_world.loadLoadoutsJSON(m_cfg.dataDir + "/loadouts.json");
            res["ok"] = ok;
            if (!err.empty()) res["error"] = err;
        } else if (cmd == "capture_screenshot") {
            std::string outPath = args.value("path", "captures/frame.png");
            std::string mode = args.value("mode", "swapchain");
            // Render a fresh frame synchronously before GPU readback so screenshot reflects latest state!
            renderSingleFrame(false);
            m_d3d.waitForGPU();
            bool ok = (mode == "pixel") ? m_renderer.capturePixelArtPNG(outPath) : m_renderer.captureSwapchainPNG(outPath);
            res["ok"] = ok;
            res["path"] = outPath;
            res["mode"] = mode;
        } else if (cmd == "quit") {
            m_quitRequested = true;
        } else {
            res["ok"] = false;
            res["error"] = "Unknown command: " + cmd;
        }
    } catch (const std::exception& e) {
        res["ok"] = false;
        res["error"] = e.what();
    }
    return res;
}

void Engine::renderSingleFrame(bool vsync) {
    m_world.submitToRenderer(m_renderer, m_camera);

    EditorActions edAct{};
    auto buildImGui = [&]() {
        if (m_editor.visible) {
            edAct = m_editor.draw(m_world, m_camera, m_renderer, m_d3d.adapterName(), m_fps, m_httpServer.port(), m_httpServer.isRunning());
        }
    };

    m_renderer.renderAndPresent(vsync, m_editor.visible ? std::function<void()>(buildImGui) : nullptr);

    if (edAct.requestShaderReload) m_renderer.reloadShaders();
    if (edAct.requestResetArena) m_world.resetArena();
    if (edAct.requestAutoCombo) m_world.triggerAutoComboShowcase();
    if (edAct.requestSaveScene) m_world.saveSceneJSON(m_world.currentScenePath());
    if (edAct.requestSaveSkills) m_world.skills().saveToJSON(m_world.skillsPath());
    if (!edAct.equipLoadoutId.empty()) {
        m_world.equipPlayerLoadout(edAct.equipLoadoutId);
        m_audio.play(SfxType::EquipSwap);
    }
    if (edAct.equipDyePalette >= 0) {
        m_world.equipPlayerLoadout("", static_cast<uint32_t>(edAct.equipDyePalette));
        m_audio.play(SfxType::EquipSwap);
    }
    if (edAct.requestCapturePixelPng) {
        std::string p = "captures/shot_" + std::to_string(m_screenshotCounter++) + ".png";
        m_renderer.captureSwapchainPNG(p);
    }
}

void Engine::pollHotReload() {
    auto changed = m_watcher.pollChanges();
    bool shaderChanged = false;
    for (const auto& p : changed) {
        std::filesystem::path fp(p);
        std::string ext = fp.extension().string();
        if (ext == ".hlsl" || ext == ".hlsli") {
            shaderChanged = true;
        } else {
            m_world.reloadAssetFile(p);
        }
    }
    if (shaderChanged) {
        m_renderer.reloadShaders();
    }
}

VirtualInput Engine::gatherHumanInput() {
    VirtualInput in{};
    const auto& wi = m_window.input();
    bool uiWantsKB = m_d3d.imguiReady() && m_editor.visible && ImGui::GetIO().WantCaptureKeyboard;
    bool uiWantsMouse = m_d3d.imguiReady() && m_editor.visible && ImGui::GetIO().WantCaptureMouse;

    if (!uiWantsKB) {
        if (wi.keyDown('A') || wi.keyDown(VK_LEFT))  in.moveX -= 1.0f;
        if (wi.keyDown('D') || wi.keyDown(VK_RIGHT)) in.moveX += 1.0f;
        if (wi.keyDown('W') || wi.keyDown(VK_UP))    in.moveZ += 1.0f;
        if (wi.keyDown('S') || wi.keyDown(VK_DOWN))  in.moveZ -= 1.0f;
        in.attackPressed    = wi.keyPressed('J') || (!uiWantsMouse && wi.mouseLeftPressed);
        in.launchPressed    = wi.keyPressed('K') || (!uiWantsMouse && wi.mouseRightPressed);
        in.jumpPressed      = wi.keyPressed(VK_SPACE);
        in.drawSlashPressed = wi.keyPressed('L');
        in.dashDown         = wi.keyDown(VK_SHIFT);
    }

    // Merge Gamepad (XInput)
    if (std::abs(wi.padMoveX) > 0.1f) in.moveX = wi.padMoveX;
    if (std::abs(wi.padMoveZ) > 0.1f) in.moveZ = wi.padMoveZ;
    in.attackPressed    = in.attackPressed || wi.padAttackPressed;
    in.launchPressed    = in.launchPressed || wi.padLaunchPressed;
    in.jumpPressed      = in.jumpPressed || wi.padJumpPressed;
    in.drawSlashPressed = in.drawSlashPressed || wi.padDrawSlashPressed;
    in.dashDown         = in.dashDown || wi.padDashDown;

    // Hotkeys (always responsive)
    if (wi.keyPressed(VK_F1)) m_editor.visible = !m_editor.visible;
    if (wi.keyPressed(VK_F2)) m_renderer.flags().showHitboxes = !m_renderer.flags().showHitboxes;
    if (wi.keyPressed(VK_F5)) m_renderer.reloadShaders();
    if (wi.keyPressed(VK_F12)) {
        std::string p = "captures/shot_" + std::to_string(m_screenshotCounter++) + ".png";
        m_renderer.captureSwapchainPNG(p);
    }
    if (!uiWantsKB) {
        if (wi.keyPressed('1')) { m_world.equipPlayerLoadout("rune_knight"); m_audio.play(SfxType::EquipSwap); }
        if (wi.keyPressed('2')) { m_world.equipPlayerLoadout("steam_gunner"); m_audio.play(SfxType::EquipSwap); }
        if (wi.keyPressed('3')) { m_world.equipPlayerLoadout("arcane_mage"); m_audio.play(SfxType::EquipSwap); }
        if (wi.keyPressed('4')) {
            if (auto* p = m_world.player()) {
                m_world.equipPlayerLoadout("", (p->dyePalette + 1) % 6u);
                m_audio.play(SfxType::EquipSwap);
            }
        }
        if (wi.keyPressed('H')) m_renderer.flags().showPixelHud = !m_renderer.flags().showPixelHud;
        if (wi.keyPressed('R')) m_world.resetArena();
        if (wi.keyPressed('T')) m_world.triggerAutoComboShowcase();
    }

    // Merge live AI-Agent injected input if active
    if (m_agentHeldTicks > 0) {
        in = m_agentHeldInput;
        m_agentHeldInput.attackPressed = m_agentHeldInput.launchPressed = m_agentHeldInput.jumpPressed = m_agentHeldInput.drawSlashPressed = false;
        m_agentHeldTicks--;
    }

    return in;
}

int Engine::runAgentScriptFile(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) {
        logError("Failed to open agent script: " + path);
        return 1;
    }
    nlohmann::json script;
    try {
        f >> script;
    } catch (const std::exception& e) {
        logError(std::string("Agent script JSON error: ") + e.what());
        return 1;
    }

    nlohmann::json results = nlohmann::json::array();
    const auto& steps = script.is_array() ? script : script.at("steps");
    for (const auto& step : steps) {
        m_window.pumpEvents();
        nlohmann::json r = executeAgentCommand(step);
        results.push_back(r);
        if (!r.value("ok", true)) {
            logWarn("Agent step reported error: " + r.dump());
        }
        if (m_quitRequested) break;
    }
    std::cout << results.dump(2) << std::endl;
    return 0;
}

int Engine::runAgentStdioLoop() {
    std::cout << nlohmann::json{{"ready", true}, {"engine", "PixelArad"}, {"version", "1.1"}}.dump() << std::endl;
    std::string line;
    while (!m_quitRequested && std::getline(std::cin, line)) {
        if (line.empty()) continue;
        m_window.pumpEvents();
        nlohmann::json resp;
        try {
            auto req = nlohmann::json::parse(line);
            resp = executeAgentCommand(req);
        } catch (const std::exception& e) {
            resp = {{"ok", false}, {"error", e.what()}};
        }
        std::cout << resp.dump() << std::endl;
    }
    return 0;
}

int Engine::run() {
    if (!m_cfg.agentScriptPath.empty()) {
        return runAgentScriptFile(m_cfg.agentScriptPath);
    }
    if (m_cfg.agentStdio) {
        return runAgentStdioLoop();
    }

    constexpr double FIXED_DT = 1.0 / 60.0;
    double accumulator = 0.0;
    double hotReloadTimer = 0.0;
    double fpsTimer = 0.0;
    int fpsFrames = 0;

    auto prevClock = std::chrono::high_resolution_clock::now();

    while (!m_quitRequested) {
        m_window.beginFrameInput();
        if (!m_window.pumpEvents()) break;

        if (m_window.resized()) {
            m_d3d.resizeSwapchain(m_window.width(), m_window.height());
            m_window.clearResized();
        }

        // Poll Live HTTP AI-Agent commands cleanly on main thread
        m_httpServer.poll([&](const std::string& method, const std::string& path, const nlohmann::json& body) -> nlohmann::json {
            if (method == "GET" && path == "/health") {
                return {{"status", "ok"}, {"engine", "PixelArad"}, {"version", "1.1"}, {"gpu", m_d3d.adapterName()}};
            }
            if (method == "GET" && path == "/schema") {
                return getCommandSchema();
            }
            if (method == "GET" && path == "/state") {
                return m_world.toStateJSON(m_camera, m_renderer);
            }
            if (method == "POST" && path == "/cmd") {
                return executeAgentCommand(body);
            }
            return {{"ok", false}, {"error", "Unknown route: " + method + " " + path}};
        });

        auto now = std::chrono::high_resolution_clock::now();
        double dt = std::chrono::duration<double>(now - prevClock).count();
        prevClock = now;
        dt = std::min(dt, 0.1);
        accumulator += dt;
        hotReloadTimer += dt;
        fpsTimer += dt;
        fpsFrames++;
        if (fpsTimer >= 0.5) {
            m_fps = static_cast<float>(fpsFrames / fpsTimer);
            fpsTimer = 0.0;
            fpsFrames = 0;
        }
        if (hotReloadTimer >= 0.6) {
            pollHotReload();
            hotReloadTimer = 0.0;
        }

        VirtualInput humanIn = gatherHumanInput();
        bool consumedOneShot = false;
        while (accumulator >= FIXED_DT) {
            VirtualInput tickIn = humanIn;
            if (consumedOneShot) {
                tickIn.attackPressed = tickIn.launchPressed = tickIn.jumpPressed = tickIn.drawSlashPressed = false;
            }
            m_world.stepTick(tickIn, &m_audio, &m_camera);
            if (auto* p = m_world.player()) {
                m_camera.update(static_cast<float>(FIXED_DT), p->pos, p->groundY, p->facingX);
            }
            consumedOneShot = true;
            accumulator -= FIXED_DT;
        }

        renderSingleFrame(true);
    }

    return 0;
}

} // namespace pa
