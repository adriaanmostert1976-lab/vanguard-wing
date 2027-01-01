#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <GL/gl.h>

#include "platform.h"
#include "math3d.h"

#include <cmath>
#include <cstring>
#include <sstream>

// Force NVIDIA Optimus / RTX 5090 Mobile discrete GPU & AMD high-performance GPU selection
extern "C" {
    __declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

// WGL extension constants
#ifndef WGL_DRAW_TO_WINDOW_ARB
#define WGL_DRAW_TO_WINDOW_ARB 0x2001
#define WGL_SUPPORT_OPENGL_ARB 0x2010
#define WGL_DOUBLE_BUFFER_ARB  0x2011
#define WGL_PIXEL_TYPE_ARB     0x2013
#define WGL_COLOR_BITS_ARB     0x2014
#define WGL_DEPTH_BITS_ARB     0x2022
#define WGL_STENCIL_BITS_ARB   0x2023
#define WGL_TYPE_RGBA_ARB      0x202B
#define WGL_ACCELERATION_ARB   0x2003
#define WGL_FULL_ACCELERATION_ARB 0x2027
#define WGL_CONTEXT_MAJOR_VERSION_ARB 0x2091
#define WGL_CONTEXT_MINOR_VERSION_ARB 0x2092
#define WGL_CONTEXT_PROFILE_MASK_ARB  0x9126
#define WGL_CONTEXT_CORE_PROFILE_BIT_ARB 0x00000001
#endif

typedef BOOL (WINAPI *PFNWGLCHOOSEPIXELFORMATARBPROC)(HDC, const int*, const FLOAT*, UINT, int*, UINT*);
typedef HGLRC (WINAPI *PFNWGLCREATECONTEXTATTRIBSARBPROC)(HDC, HGLRC, const int*);
typedef BOOL (WINAPI *PFNWGLSWAPINTERVALEXTPROC)(int);

// Dynamic XInput structures (zero dependency on xinput.lib)
struct VW_XINPUT_GAMEPAD {
    WORD  wButtons;
    BYTE  bLeftTrigger;
    BYTE  bRightTrigger;
    SHORT sThumbLX;
    SHORT sThumbLY;
    SHORT sThumbRX;
    SHORT sThumbRY;
};
struct VW_XINPUT_STATE {
    DWORD dwPacketNumber;
    VW_XINPUT_GAMEPAD Gamepad;
};
struct VW_XINPUT_VIBRATION {
    WORD wLeftMotorSpeed;
    WORD wRightMotorSpeed;
};
typedef DWORD (WINAPI *PFN_XInputGetState)(DWORD, VW_XINPUT_STATE*);
typedef DWORD (WINAPI *PFN_XInputSetState)(DWORD, VW_XINPUT_VIBRATION*);

namespace vw {

static HMODULE g_opengl32 = nullptr;

struct PlatformWindow::Impl {
    HWND hwnd = nullptr;
    HDC hdc = nullptr;
    HGLRC hglrc = nullptr;
    PFNWGLSWAPINTERVALEXTPROC swapInterval = nullptr;
    LARGE_INTEGER freq = {};
    LARGE_INTEGER startCount = {};
    RECT windowedRect = {100, 100, 1700, 1000};
    DWORD windowedStyle = WS_OVERLAPPEDWINDOW;
    bool cursorHidden = false;
    InputState* activeInput = nullptr;
    PlatformWindow* owner = nullptr;

    // XInput dynamic loader
    HMODULE xinputLib = nullptr;
    PFN_XInputGetState xinputGetState = nullptr;
    PFN_XInputSetState xinputSetState = nullptr;
    bool prevGpButtons[16] = {};
};

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

static void enablePerMonitorDpiV2() {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (!user32) return;
    typedef BOOL (WINAPI *PFN_SetCtx)(HANDLE);
    auto setCtx = reinterpret_cast<PFN_SetCtx>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
    if (setCtx) {
        // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 = -4
        if (setCtx(reinterpret_cast<HANDLE>(static_cast<intptr_t>(-4)))) {
            return;
        }
    }
    typedef BOOL (WINAPI *PFN_SetAware)(void);
    auto setAware = reinterpret_cast<PFN_SetAware>(GetProcAddress(user32, "SetProcessDPIAware"));
    if (setAware) setAware();
}

static float applyRadialDeadzone(SHORT x, SHORT y, float deadzone, float& outX, float& outY) {
    float fx = static_cast<float>(x) / 32767.0f;
    float fy = static_cast<float>(y) / 32767.0f;
    float mag = std::sqrt(fx * fx + fy * fy);
    if (mag < deadzone) {
        outX = 0.0f;
        outY = 0.0f;
        return 0.0f;
    }
    float normMag = (mag - deadzone) / (1.0f - deadzone);
    if (normMag > 1.0f) normMag = 1.0f;
    // Slight cubic curve for precision aiming near center
    float curved = 0.55f * normMag + 0.45f * normMag * normMag * normMag;
    outX = (fx / mag) * curved;
    outY = (fy / mag) * curved;
    return curved;
}

PlatformWindow::PlatformWindow() : m_impl(new Impl()) {
    m_impl->owner = this;
}

PlatformWindow::~PlatformWindow() {
    destroy();
    delete m_impl;
    m_impl = nullptr;
}

void* PlatformWindow::getGLProcAddress(const char* name) {
    void* p = reinterpret_cast<void*>(wglGetProcAddress(name));
    if (p == nullptr || p == reinterpret_cast<void*>(1) ||
        p == reinterpret_cast<void*>(2) || p == reinterpret_cast<void*>(3) ||
        p == reinterpret_cast<void*>(-1)) {
        if (!g_opengl32) {
            g_opengl32 = LoadLibraryW(L"opengl32.dll");
        }
        if (g_opengl32) {
            p = reinterpret_cast<void*>(GetProcAddress(g_opengl32, name));
        }
    }
    return p;
}

bool PlatformWindow::create(const char* title, int width, int height, bool fullscreen, bool headless) {
    m_headless = headless;
    m_fullscreen = headless ? false : fullscreen;
    enablePerMonitorDpiV2();

    QueryPerformanceFrequency(&m_impl->freq);
    QueryPerformanceCounter(&m_impl->startCount);

    if (!g_opengl32) {
        g_opengl32 = LoadLibraryW(L"opengl32.dll");
    }

    HINSTANCE hInst = GetModuleHandleW(nullptr);
    WNDCLASSW wc = {};
    wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"VanguardWingWindowClass";
    RegisterClassW(&wc);

    // Create dummy window & context to load WGL extensions
    HWND dummyHwnd = CreateWindowW(
        wc.lpszClassName, L"VW_Dummy", WS_OVERLAPPEDWINDOW,
        0, 0, 64, 64, nullptr, nullptr, hInst, nullptr
    );
    if (!dummyHwnd) return false;
    HDC dummyDC = GetDC(dummyHwnd);
    PIXELFORMATDESCRIPTOR dummyPfd = {};
    dummyPfd.nSize = sizeof(dummyPfd);
    dummyPfd.nVersion = 1;
    dummyPfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    dummyPfd.iPixelType = PFD_TYPE_RGBA;
    dummyPfd.cColorBits = 32;
    dummyPfd.cDepthBits = 24;
    dummyPfd.cStencilBits = 8;
    int dummyPF = ChoosePixelFormat(dummyDC, &dummyPfd);
    SetPixelFormat(dummyDC, dummyPF, &dummyPfd);
    HGLRC dummyRC = wglCreateContext(dummyDC);
    wglMakeCurrent(dummyDC, dummyRC);

    auto wglChoosePixelFormatARB = reinterpret_cast<PFNWGLCHOOSEPIXELFORMATARBPROC>(
        wglGetProcAddress("wglChoosePixelFormatARB"));
    auto wglCreateContextAttribsARB = reinterpret_cast<PFNWGLCREATECONTEXTATTRIBSARBPROC>(
        wglGetProcAddress("wglCreateContextAttribsARB"));
    m_impl->swapInterval = reinterpret_cast<PFNWGLSWAPINTERVALEXTPROC>(
        wglGetProcAddress("wglSwapIntervalEXT"));

    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(dummyRC);
    ReleaseDC(dummyHwnd, dummyDC);
    DestroyWindow(dummyHwnd);

    // Determine target window dimensions
    int winX = CW_USEDEFAULT, winY = CW_USEDEFAULT;
    int winW = width, winH = height;
    DWORD style = WS_OVERLAPPEDWINDOW;
    if (m_fullscreen) {
        HMONITOR mon = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi = {};
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(mon, &mi);
        winX = mi.rcMonitor.left;
        winY = mi.rcMonitor.top;
        winW = mi.rcMonitor.right - mi.rcMonitor.left;
        winH = mi.rcMonitor.bottom - mi.rcMonitor.top;
        style = WS_POPUP;
    } else {
        RECT r = {0, 0, width, height};
        AdjustWindowRect(&r, style, FALSE);
        winW = r.right - r.left;
        winH = r.bottom - r.top;
    }

    int wlen = MultiByteToWideChar(CP_UTF8, 0, title, -1, nullptr, 0);
    std::wstring wtitle(static_cast<size_t>(wlen), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, title, -1, wtitle.data(), wlen);

    m_impl->hwnd = CreateWindowW(
        wc.lpszClassName, wtitle.c_str(), style,
        winX, winY, winW, winH,
        nullptr, nullptr, hInst, m_impl
    );
    if (!m_impl->hwnd) return false;
    SetWindowLongPtrW(m_impl->hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(m_impl));

    m_impl->hdc = GetDC(m_impl->hwnd);
    if (wglChoosePixelFormatARB) {
        const int attribs[] = {
            WGL_DRAW_TO_WINDOW_ARB, GL_TRUE,
            WGL_SUPPORT_OPENGL_ARB, GL_TRUE,
            WGL_DOUBLE_BUFFER_ARB, GL_TRUE,
            WGL_ACCELERATION_ARB, WGL_FULL_ACCELERATION_ARB,
            WGL_PIXEL_TYPE_ARB, WGL_TYPE_RGBA_ARB,
            WGL_COLOR_BITS_ARB, 32,
            WGL_DEPTH_BITS_ARB, 24,
            WGL_STENCIL_BITS_ARB, 8,
            0
        };
        int pf = 0;
        UINT numFormats = 0;
        if (wglChoosePixelFormatARB(m_impl->hdc, attribs, nullptr, 1, &pf, &numFormats) && numFormats > 0) {
            PIXELFORMATDESCRIPTOR pfd = {};
            DescribePixelFormat(m_impl->hdc, pf, sizeof(pfd), &pfd);
            SetPixelFormat(m_impl->hdc, pf, &pfd);
        } else {
            int fallbackPF = ChoosePixelFormat(m_impl->hdc, &dummyPfd);
            SetPixelFormat(m_impl->hdc, fallbackPF, &dummyPfd);
        }
    } else {
        int fallbackPF = ChoosePixelFormat(m_impl->hdc, &dummyPfd);
        SetPixelFormat(m_impl->hdc, fallbackPF, &dummyPfd);
    }

    // Request OpenGL 4.6 Core (fallback 4.5 -> 4.3 -> 3.3 Core)
    if (wglCreateContextAttribsARB) {
        const int versions[][2] = {{4, 6}, {4, 5}, {4, 3}, {3, 3}};
        for (const auto& v : versions) {
            const int ctxAttribs[] = {
                WGL_CONTEXT_MAJOR_VERSION_ARB, v[0],
                WGL_CONTEXT_MINOR_VERSION_ARB, v[1],
                WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
                0
            };
            m_impl->hglrc = wglCreateContextAttribsARB(m_impl->hdc, nullptr, ctxAttribs);
            if (m_impl->hglrc) break;
        }
    }
    if (!m_impl->hglrc) {
        m_impl->hglrc = wglCreateContext(m_impl->hdc);
    }
    if (!m_impl->hglrc || !wglMakeCurrent(m_impl->hdc, m_impl->hglrc)) {
        return false;
    }

    if (m_impl->swapInterval) {
        m_impl->swapInterval(1);
    }

    if (!m_headless) {
        ShowWindow(m_impl->hwnd, SW_SHOW);
        UpdateWindow(m_impl->hwnd);
    }

    RECT cr = {};
    GetClientRect(m_impl->hwnd, &cr);
    m_width = cr.right - cr.left;
    m_height = cr.bottom - cr.top;

    // Register raw mouse input for silky mouse-yoke control
    RAWINPUTDEVICE rid = {};
    rid.usUsagePage = 0x01; // Generic Desktop
    rid.usUsage = 0x02;     // Mouse
    rid.dwFlags = 0;
    rid.hwndTarget = m_impl->hwnd;
    RegisterRawInputDevices(&rid, 1, sizeof(rid));

    // Load XInput dynamically
    const wchar_t* xinputNames[] = {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"};
    for (const wchar_t* name : xinputNames) {
        m_impl->xinputLib = LoadLibraryW(name);
        if (m_impl->xinputLib) {
            m_impl->xinputGetState = reinterpret_cast<PFN_XInputGetState>(GetProcAddress(m_impl->xinputLib, "XInputGetState"));
            m_impl->xinputSetState = reinterpret_cast<PFN_XInputSetState>(GetProcAddress(m_impl->xinputLib, "XInputSetState"));
            if (m_impl->xinputGetState) break;
        }
    }

    m_platformInfo = "Win32 / WGL / XInput";
    return true;
}

void PlatformWindow::destroy() {
    if (!m_impl) return;
    setCursorLocked(false);
    setGamepadRumble(0.0f, 0.0f);
    if (m_impl->hglrc) {
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(m_impl->hglrc);
        m_impl->hglrc = nullptr;
    }
    if (m_impl->hdc && m_impl->hwnd) {
        ReleaseDC(m_impl->hwnd, m_impl->hdc);
        m_impl->hdc = nullptr;
    }
    if (m_impl->hwnd) {
        DestroyWindow(m_impl->hwnd);
        m_impl->hwnd = nullptr;
    }
    if (m_impl->xinputLib) {
        FreeLibrary(m_impl->xinputLib);
        m_impl->xinputLib = nullptr;
    }
}

void PlatformWindow::pollEvents(InputState& input) {
    input.clearPerFrame();
    m_impl->activeInput = &input;

    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    // Update virtual mouse-yoke when cursor is locked in flight
    if (m_cursorLocked && m_focused) {
        const float sens = 0.0028f;
        input.mouseYokeX = clampf(input.mouseYokeX + input.mouseDeltaX * sens, -1.0f, 1.0f);
        input.mouseYokeY = clampf(input.mouseYokeY + input.mouseDeltaY * sens, -1.0f, 1.0f);
    }

    // Poll XInput controller 0
    if (m_impl->xinputGetState) {
        VW_XINPUT_STATE st = {};
        if (m_impl->xinputGetState(0, &st) == 0) {
            input.gpConnected = true;
            const auto& g = st.Gamepad;
            applyRadialDeadzone(g.sThumbLX, g.sThumbLY, 0.14f, input.gpLeftX, input.gpLeftY);
            applyRadialDeadzone(g.sThumbRX, g.sThumbRY, 0.14f, input.gpRightX, input.gpRightY);
            input.gpLT = static_cast<float>(g.bLeftTrigger) / 255.0f;
            input.gpRT = static_cast<float>(g.bRightTrigger) / 255.0f;

            auto btn = [&](int idx, WORD mask, bool& down, bool& pressed) {
                bool now = (g.wButtons & mask) != 0;
                down = now;
                pressed = now && !m_impl->prevGpButtons[idx];
                m_impl->prevGpButtons[idx] = now;
            };
            btn(0, 0x1000, input.gpA, input.gpAPressed);
            btn(1, 0x2000, input.gpB, input.gpBPressed);
            btn(2, 0x4000, input.gpX, input.gpXPressed);
            btn(3, 0x8000, input.gpY, input.gpYPressed);
            btn(4, 0x0100, input.gpLB, input.gpLBPressed);
            btn(5, 0x0200, input.gpRB, input.gpRBPressed);
            btn(6, 0x0010, input.gpStart, input.gpStartPressed);
            btn(7, 0x0020, input.gpBack, input.gpBackPressed);
            btn(8, 0x0001, input.gpDpadUp, input.gpDpadUpPressed);
            btn(9, 0x0002, input.gpDpadDown, input.gpDpadDownPressed);
            btn(10, 0x0004, input.gpDpadLeft, input.gpDpadLeftPressed);
            btn(11, 0x0008, input.gpDpadRight, input.gpDpadRightPressed);
        } else {
            input.gpConnected = false;
        }
    }

    m_impl->activeInput = nullptr;
}

void PlatformWindow::swapBuffers() {
    if (m_impl && m_impl->hdc) {
        SwapBuffers(m_impl->hdc);
    }
}

void PlatformWindow::setVSync(int interval) {
    if (m_impl && m_impl->swapInterval) {
        m_impl->swapInterval(interval);
    }
}

void PlatformWindow::setFullscreen(bool fullscreen) {
    if (!m_impl || !m_impl->hwnd || m_fullscreen == fullscreen) return;
    if (fullscreen) {
        GetWindowRect(m_impl->hwnd, &m_impl->windowedRect);
        m_impl->windowedStyle = static_cast<DWORD>(GetWindowLongPtrW(m_impl->hwnd, GWL_STYLE));
        HMONITOR mon = MonitorFromWindow(m_impl->hwnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi = {};
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(mon, &mi);
        SetWindowLongPtrW(m_impl->hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(m_impl->hwnd, HWND_TOP,
            mi.rcMonitor.left, mi.rcMonitor.top,
            mi.rcMonitor.right - mi.rcMonitor.left,
            mi.rcMonitor.bottom - mi.rcMonitor.top,
            SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    } else {
        SetWindowLongPtrW(m_impl->hwnd, GWL_STYLE, m_impl->windowedStyle | WS_VISIBLE);
        SetWindowPos(m_impl->hwnd, HWND_TOP,
            m_impl->windowedRect.left, m_impl->windowedRect.top,
            m_impl->windowedRect.right - m_impl->windowedRect.left,
            m_impl->windowedRect.bottom - m_impl->windowedRect.top,
            SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    }
    m_fullscreen = fullscreen;
}

void PlatformWindow::setCursorLocked(bool locked) {
    if (!m_impl || !m_impl->hwnd) return;
    m_cursorLocked = locked;
    if (locked && m_focused && !m_headless) {
        RECT cr = {};
        GetClientRect(m_impl->hwnd, &cr);
        POINT tl = {cr.left, cr.top};
        POINT br = {cr.right, cr.bottom};
        ClientToScreen(m_impl->hwnd, &tl);
        ClientToScreen(m_impl->hwnd, &br);
        RECT clip = {tl.x, tl.y, br.x, br.y};
        ClipCursor(&clip);
        if (!m_impl->cursorHidden) {
            while (ShowCursor(FALSE) >= 0) {}
            m_impl->cursorHidden = true;
        }
    } else {
        ClipCursor(nullptr);
        if (m_impl->cursorHidden) {
            while (ShowCursor(TRUE) < 0) {}
            m_impl->cursorHidden = false;
        }
    }
}

void PlatformWindow::setGamepadRumble(float lowFreq, float highFreq) {
    if (!m_impl || !m_impl->xinputSetState) return;
    VW_XINPUT_VIBRATION vib = {};
    vib.wLeftMotorSpeed = static_cast<WORD>(clampf(lowFreq, 0.0f, 1.0f) * 65535.0f);
    vib.wRightMotorSpeed = static_cast<WORD>(clampf(highFreq, 0.0f, 1.0f) * 65535.0f);
    m_impl->xinputSetState(0, &vib);
}

void PlatformWindow::resetMouseYoke(InputState& input) {
    input.mouseYokeX = 0.0f;
    input.mouseYokeY = 0.0f;
}

double PlatformWindow::getTimeSeconds() const {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart - m_impl->startCount.QuadPart) /
           static_cast<double>(m_impl->freq.QuadPart);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* impl = reinterpret_cast<PlatformWindow::Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CLOSE:
            if (impl && impl->owner) impl->owner->requestClose();
            return 0;
        case WM_SIZE:
            if (impl && impl->owner) {
                RECT cr = {};
                GetClientRect(hwnd, &cr);
                impl->owner->onResize(cr.right - cr.left, cr.bottom - cr.top);
            }
            return 0;
        case WM_SETFOCUS:
            if (impl && impl->owner) {
                impl->owner->onFocusChange(true);
            }
            return 0;
        case WM_KILLFOCUS:
            if (impl && impl->owner) {
                impl->owner->onFocusChange(false);
            }
            ClipCursor(nullptr);
            if (impl && impl->cursorHidden) {
                while (ShowCursor(TRUE) < 0) {}
                impl->cursorHidden = false;
            }
            if (impl && impl->activeInput) {
                for (int i = 0; i < 256; ++i) impl->activeInput->keysDown[i] = false;
                impl->activeInput->mouseLeft = false;
                impl->activeInput->mouseRight = false;
            }
            return 0;
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN: {
            if (impl && impl->activeInput && wParam < 256) {
                if (!impl->activeInput->keysDown[wParam]) {
                    impl->activeInput->keysPressed[wParam] = true;
                }
                impl->activeInput->keysDown[wParam] = true;
            }
            // Suppress Alt+F4 menu beep while allowing Alt+Enter toggle
            if (msg == WM_SYSKEYDOWN && wParam == VK_F4) {
                return DefWindowProcW(hwnd, msg, wParam, lParam);
            }
            return 0;
        }
        case WM_KEYUP:
        case WM_SYSKEYUP: {
            if (impl && impl->activeInput && wParam < 256) {
                impl->activeInput->keysDown[wParam] = false;
            }
            return 0;
        }
        case WM_MOUSEMOVE:
            if (impl && impl->activeInput) {
                impl->activeInput->mouseX = static_cast<float>(GET_X_LPARAM(lParam));
                impl->activeInput->mouseY = static_cast<float>(GET_Y_LPARAM(lParam));
            }
            return 0;
        case WM_INPUT: {
            if (impl && impl->activeInput) {
                UINT size = 0;
                GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER));
                if (size > 0 && size <= 128) {
                    BYTE buf[128];
                    if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, buf, &size, sizeof(RAWINPUTHEADER)) == size) {
                        auto* raw = reinterpret_cast<RAWINPUT*>(buf);
                        if (raw->header.dwType == RIM_TYPEMOUSE) {
                            impl->activeInput->mouseDeltaX += static_cast<float>(raw->data.mouse.lLastX);
                            impl->activeInput->mouseDeltaY += static_cast<float>(raw->data.mouse.lLastY);
                        }
                    }
                }
            }
            return 0;
        }
        case WM_LBUTTONDOWN:
            if (impl && impl->activeInput) {
                if (!impl->activeInput->mouseLeft) impl->activeInput->mouseLeftPressed = true;
                impl->activeInput->mouseLeft = true;
            }
            return 0;
        case WM_LBUTTONUP:
            if (impl && impl->activeInput) impl->activeInput->mouseLeft = false;
            return 0;
        case WM_RBUTTONDOWN:
            if (impl && impl->activeInput) {
                if (!impl->activeInput->mouseRight) impl->activeInput->mouseRightPressed = true;
                impl->activeInput->mouseRight = true;
            }
            return 0;
        case WM_RBUTTONUP:
            if (impl && impl->activeInput) impl->activeInput->mouseRight = false;
            return 0;
        case WM_MOUSEWHEEL:
            if (impl && impl->activeInput) {
                impl->activeInput->scrollDelta += static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / 120.0f;
            }
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace vw

#endif // _WIN32
