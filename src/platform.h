#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace vw {

// Platform-independent key codes (matching Win32 VK codes for simple mapping)
enum KeyCode : int {
    KEY_NONE = 0,
    KEY_BACK = 0x08,
    KEY_TAB = 0x09,
    KEY_ENTER = 0x0D,
    KEY_SHIFT = 0x10,
    KEY_CTRL = 0x11,
    KEY_ALT = 0x12,
    KEY_ESCAPE = 0x1B,
    KEY_SPACE = 0x20,
    KEY_LEFT = 0x25,
    KEY_UP = 0x26,
    KEY_RIGHT = 0x27,
    KEY_DOWN = 0x28,
    KEY_0 = '0', KEY_1 = '1', KEY_2 = '2', KEY_3 = '3', KEY_4 = '4',
    KEY_5 = '5', KEY_6 = '6', KEY_7 = '7', KEY_8 = '8', KEY_9 = '9',
    KEY_A = 'A', KEY_B = 'B', KEY_C = 'C', KEY_D = 'D', KEY_E = 'E',
    KEY_F = 'F', KEY_G = 'G', KEY_H = 'H', KEY_I = 'I', KEY_J = 'J',
    KEY_K = 'K', KEY_L = 'L', KEY_M = 'M', KEY_N = 'N', KEY_O = 'O',
    KEY_P = 'P', KEY_Q = 'Q', KEY_R = 'R', KEY_S = 'S', KEY_T = 'T',
    KEY_U = 'U', KEY_V = 'V', KEY_W = 'W', KEY_X = 'X', KEY_Y = 'Y', KEY_Z = 'Z',
    KEY_F1 = 0x70, KEY_F2 = 0x71, KEY_F3 = 0x72, KEY_F4 = 0x73,
    KEY_F5 = 0x74, KEY_F6 = 0x75, KEY_F7 = 0x76, KEY_F8 = 0x77,
    KEY_F9 = 0x78, KEY_F10 = 0x79, KEY_F11 = 0x7A, KEY_F12 = 0x7B,
    KEY_PLUS = 0xBB,
    KEY_MINUS = 0xBD,
    KEY_BACKSLASH = 0xDC,
    KEY_LBRACKET = 0xDB,
    KEY_RBRACKET = 0xDD
};

struct InputState {
    bool keysDown[256] = {};
    bool keysPressed[256] = {};

    // Screen-space cursor for menus
    float mouseX = 0.0f;
    float mouseY = 0.0f;
    float mouseDeltaX = 0.0f;
    float mouseDeltaY = 0.0f;
    float mouseYokeX = 0.0f; // [-1, 1] virtual flight stick
    float mouseYokeY = 0.0f;
    bool mouseLeft = false;
    bool mouseRight = false;
    bool mouseLeftPressed = false;
    bool mouseRightPressed = false;
    float scrollDelta = 0.0f;

    // XInput / Gamepad normalized state
    bool gpConnected = false;
    float gpLeftX = 0.0f;
    float gpLeftY = 0.0f;
    float gpRightX = 0.0f;
    float gpRightY = 0.0f;
    float gpLT = 0.0f;
    float gpRT = 0.0f;
    bool gpA = false, gpAPressed = false;
    bool gpB = false, gpBPressed = false;
    bool gpX = false, gpXPressed = false;
    bool gpY = false, gpYPressed = false;
    bool gpLB = false, gpLBPressed = false;
    bool gpRB = false, gpRBPressed = false;
    bool gpStart = false, gpStartPressed = false;
    bool gpBack = false, gpBackPressed = false;
    bool gpDpadUp = false, gpDpadUpPressed = false;
    bool gpDpadDown = false, gpDpadDownPressed = false;
    bool gpDpadLeft = false, gpDpadLeftPressed = false;
    bool gpDpadRight = false, gpDpadRightPressed = false;

    void clearPerFrame() {
        for (int i = 0; i < 256; ++i) keysPressed[i] = false;
        mouseDeltaX = 0.0f;
        mouseDeltaY = 0.0f;
        mouseLeftPressed = false;
        mouseRightPressed = false;
        scrollDelta = 0.0f;
        gpAPressed = gpBPressed = gpXPressed = gpYPressed = false;
        gpLBPressed = gpRBPressed = gpStartPressed = gpBackPressed = false;
        gpDpadUpPressed = gpDpadDownPressed = gpDpadLeftPressed = gpDpadRightPressed = false;
    }

    bool key(int k) const { return (k >= 0 && k < 256) ? keysDown[k] : false; }
    bool keyPress(int k) const { return (k >= 0 && k < 256) ? keysPressed[k] : false; }
};

class PlatformWindow {
public:
    PlatformWindow();
    ~PlatformWindow();

    bool create(const char* title, int width, int height, bool fullscreen, bool headless);
    void destroy();

    void pollEvents(InputState& input);
    void swapBuffers();
    void setVSync(int interval);
    void setFullscreen(bool fullscreen);
    bool isFullscreen() const { return m_fullscreen; }
    void setCursorLocked(bool locked);
    void setGamepadRumble(float lowFreq, float highFreq);
    void resetMouseYoke(InputState& input);

    double getTimeSeconds() const;
    int getWidth() const { return m_width; }
    int getHeight() const { return m_height; }
    bool shouldClose() const { return m_shouldClose; }
    void requestClose() { m_shouldClose = true; }
    bool isFocused() const { return m_focused; }
    std::string getPlatformInfo() const { return m_platformInfo; }

    void onResize(int w, int h) { m_width = w; m_height = h; }
    void onFocusChange(bool focused) { m_focused = focused; }

    struct Impl;
    static void* getGLProcAddress(const char* name);

private:
    Impl* m_impl = nullptr;
    int m_width = 1280;
    int m_height = 720;
    bool m_fullscreen = false;
    bool m_headless = false;
    bool m_cursorLocked = false;
    bool m_focused = true;
    bool m_shouldClose = false;
    std::string m_platformInfo;
};

// Zero-dependency BMP and valid stored-DEFLATE PNG writers
bool saveBMP(const std::string& path, int width, int height, const std::vector<uint8_t>& rgbaPixels);
bool savePNG(const std::string& path, int width, int height, const std::vector<uint8_t>& rgbaPixels);

} // namespace vw
