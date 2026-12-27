#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include <array>

namespace pa {

struct InputState {
    std::array<bool, 256> keysDown{};
    std::array<bool, 256> keysPressed{};
    bool mouseLeftDown = false;
    bool mouseLeftPressed = false;
    bool mouseRightDown = false;
    bool mouseRightPressed = false;
    int mouseX = 0;
    int mouseY = 0;
    float padMoveX = 0.0f;
    float padMoveZ = 0.0f;
    bool padAttackPressed = false;
    bool padLaunchPressed = false;
    bool padJumpPressed = false;
    bool padDrawSlashPressed = false;
    bool padDashDown = false;

    bool keyDown(int vk) const { return (vk >= 0 && vk < 256) ? keysDown[vk] : false; }
    bool keyPressed(int vk) const { return (vk >= 0 && vk < 256) ? keysPressed[vk] : false; }
};

class Window {
public:
    ~Window();

    bool create(const std::string& title, uint32_t width, uint32_t height, bool headlessHidden = false);
    void destroy();

    // Returns false when quit requested
    bool pumpEvents();
    void beginFrameInput();
    void toggleFullscreen();

    HWND hwnd() const { return m_hwnd; }
    uint32_t width() const { return m_width; }
    uint32_t height() const { return m_height; }
    bool resized() const { return m_resized; }
    void clearResized() { m_resized = false; }
    bool isHeadless() const { return m_headless; }
    const InputState& input() const { return m_input; }

private:
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    void pollGamepad();

    HWND m_hwnd = nullptr;
    uint32_t m_width = 1280;
    uint32_t m_height = 720;
    bool m_resized = false;
    bool m_shouldClose = false;
    bool m_headless = false;
    bool m_fullscreen = false;
    WINDOWPLACEMENT m_prevPlacement{sizeof(WINDOWPLACEMENT)};
    InputState m_input{};
    uint16_t m_prevPadButtons = 0;
};

} // namespace pa
