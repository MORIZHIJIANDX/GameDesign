#include <pa/platform/window.h>
#include <pa/core/log.h>
#include <xinput.h>
#include <imgui.h>
#include <imgui_impl_win32.h>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace pa {

Window::~Window() {
    destroy();
}

bool Window::create(const std::string& title, uint32_t width, uint32_t height, bool headlessHidden) {
    m_width = width;
    m_height = height;
    m_headless = headlessHidden;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"PixelAradEngineWindowClass";
    RegisterClassExW(&wc);

    RECT rc{0, 0, (LONG)width, (LONG)height};
    DWORD style = WS_OVERLAPPEDWINDOW;
    AdjustWindowRect(&rc, style, FALSE);

    std::wstring wtitle(title.begin(), title.end());
    m_hwnd = CreateWindowExW(
        0,
        wc.lpszClassName,
        wtitle.c_str(),
        style,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left,
        rc.bottom - rc.top,
        nullptr, nullptr, wc.hInstance, this
    );

    if (!m_hwnd) {
        logError("Failed to create Win32 window.");
        return false;
    }

    if (!headlessHidden) {
        ShowWindow(m_hwnd, SW_SHOW);
        UpdateWindow(m_hwnd);
    }
    return true;
}

void Window::destroy() {
    if (m_hwnd) {
        DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
    }
}

void Window::beginFrameInput() {
    m_input.keysPressed.fill(false);
    m_input.mouseLeftPressed = false;
    m_input.mouseRightPressed = false;
    m_input.padAttackPressed = false;
    m_input.padLaunchPressed = false;
    m_input.padJumpPressed = false;
    m_input.padDrawSlashPressed = false;
}

bool Window::pumpEvents() {
    MSG msg{};
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            m_shouldClose = true;
            return false;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (!m_headless) {
        pollGamepad();
    }
    return !m_shouldClose;
}

void Window::toggleFullscreen() {
    if (!m_hwnd || m_headless) return;
    DWORD style = GetWindowLongW(m_hwnd, GWL_STYLE);
    if (!m_fullscreen) {
        MONITORINFO mi{sizeof(MONITORINFO)};
        if (GetWindowPlacement(m_hwnd, &m_prevPlacement) &&
            GetMonitorInfoW(MonitorFromWindow(m_hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            SetWindowLongW(m_hwnd, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
            SetWindowPos(m_hwnd, HWND_TOP,
                mi.rcMonitor.left, mi.rcMonitor.top,
                mi.rcMonitor.right - mi.rcMonitor.left,
                mi.rcMonitor.bottom - mi.rcMonitor.top,
                SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            m_fullscreen = true;
        }
    } else {
        SetWindowLongW(m_hwnd, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(m_hwnd, &m_prevPlacement);
        SetWindowPos(m_hwnd, nullptr, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        m_fullscreen = false;
    }
}

void Window::pollGamepad() {
    XINPUT_STATE xs{};
    if (XInputGetState(0, &xs) == ERROR_SUCCESS) {
        auto deadzone = [](SHORT v) -> float {
            float f = v / 32767.0f;
            return (std::abs(f) < 0.22f) ? 0.0f : f;
        };
        m_input.padMoveX = deadzone(xs.Gamepad.sThumbLX);
        m_input.padMoveZ = deadzone(xs.Gamepad.sThumbLY);
        uint16_t cur = xs.Gamepad.wButtons;
        uint16_t newly = static_cast<uint16_t>(cur & ~m_prevPadButtons);
        m_input.padAttackPressed = (newly & XINPUT_GAMEPAD_X) != 0;
        m_input.padLaunchPressed = (newly & XINPUT_GAMEPAD_Y) != 0;
        m_input.padJumpPressed = (newly & XINPUT_GAMEPAD_A) != 0;
        m_input.padDrawSlashPressed = (newly & XINPUT_GAMEPAD_B) != 0;
        m_input.padDashDown = (cur & XINPUT_GAMEPAD_RIGHT_SHOULDER) != 0;
        m_prevPadButtons = cur;
    } else {
        m_input.padMoveX = 0.0f;
        m_input.padMoveZ = 0.0f;
        m_input.padDashDown = false;
        m_prevPadButtons = 0;
    }
}

LRESULT CALLBACK Window::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui::GetCurrentContext() && ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam)) {
        // Still allow tracking key releases so keys never stick when hovering ImGui
        if (msg != WM_KEYUP && msg != WM_SYSKEYUP && msg != WM_LBUTTONUP && msg != WM_RBUTTONUP && msg != WM_SIZE) {
            return TRUE;
        }
    }

    Window* self = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<Window*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        return TRUE;
    }

    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
        case WM_CLOSE:
            self->m_shouldClose = true;
            PostQuitMessage(0);
            return 0;
        case WM_SIZE: {
            uint32_t nw = LOWORD(lParam);
            uint32_t nh = HIWORD(lParam);
            if (nw > 0 && nh > 0 && (nw != self->m_width || nh != self->m_height)) {
                self->m_width = nw;
                self->m_height = nh;
                self->m_resized = true;
            }
            return 0;
        }
        case WM_SYSKEYDOWN:
            if (wParam == VK_RETURN && (lParam & (1 << 29))) {
                self->toggleFullscreen();
                return 0;
            }
            [[fallthrough]];
        case WM_KEYDOWN:
            if (wParam < 256) {
                if (!self->m_input.keysDown[wParam]) {
                    self->m_input.keysPressed[wParam] = true;
                }
                self->m_input.keysDown[wParam] = true;
            }
            return 0;
        case WM_SYSKEYUP:
        case WM_KEYUP:
            if (wParam < 256) {
                self->m_input.keysDown[wParam] = false;
            }
            return 0;
        case WM_LBUTTONDOWN:
            if (!self->m_input.mouseLeftDown) self->m_input.mouseLeftPressed = true;
            self->m_input.mouseLeftDown = true;
            return 0;
        case WM_LBUTTONUP:
            self->m_input.mouseLeftDown = false;
            return 0;
        case WM_RBUTTONDOWN:
            if (!self->m_input.mouseRightDown) self->m_input.mouseRightPressed = true;
            self->m_input.mouseRightDown = true;
            return 0;
        case WM_RBUTTONUP:
            self->m_input.mouseRightDown = false;
            return 0;
        case WM_MOUSEMOVE:
            self->m_input.mouseX = LOWORD(lParam);
            self->m_input.mouseY = HIWORD(lParam);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace pa
