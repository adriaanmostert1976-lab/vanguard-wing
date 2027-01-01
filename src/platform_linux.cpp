#if !defined(_WIN32)

#include "platform.h"
#include "math3d.h"

#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <GL/glx.h>
#include <chrono>
#include <cstring>

typedef GLXContext (*PFNGLXCREATECONTEXTATTRIBSARBPROC)(Display*, GLXFBConfig, GLXContext, Bool, const int*);
typedef void (*PFNGLXSWAPINTERVALEXTPROC)(Display*, GLXDrawable, int);

#ifndef GLX_CONTEXT_MAJOR_VERSION_ARB
#define GLX_CONTEXT_MAJOR_VERSION_ARB 0x2091
#define GLX_CONTEXT_MINOR_VERSION_ARB 0x2092
#define GLX_CONTEXT_PROFILE_MASK_ARB  0x9126
#define GLX_CONTEXT_CORE_PROFILE_BIT_ARB 0x00000001
#endif

namespace vw {

struct PlatformWindow::Impl {
    Display* display = nullptr;
    Window window = 0;
    Colormap colormap = 0;
    GLXContext context = nullptr;
    Atom wmDelete = 0;
    std::chrono::steady_clock::time_point startTime;
    int lastMouseX = 0;
    int lastMouseY = 0;
    bool hasLastMouse = false;
};

static int mapKeySym(KeySym ks) {
    if (ks >= XK_a && ks <= XK_z) return 'A' + static_cast<int>(ks - XK_a);
    if (ks >= XK_A && ks <= XK_Z) return 'A' + static_cast<int>(ks - XK_A);
    if (ks >= XK_0 && ks <= XK_9) return '0' + static_cast<int>(ks - XK_0);
    switch (ks) {
        case XK_Escape: return KEY_ESCAPE;
        case XK_Return: return KEY_ENTER;
        case XK_Tab: return KEY_TAB;
        case XK_space: return KEY_SPACE;
        case XK_BackSpace: return KEY_BACK;
        case XK_Shift_L: case XK_Shift_R: return KEY_SHIFT;
        case XK_Control_L: case XK_Control_R: return KEY_CTRL;
        case XK_Alt_L: case XK_Alt_R: return KEY_ALT;
        case XK_Left: return KEY_LEFT;
        case XK_Right: return KEY_RIGHT;
        case XK_Up: return KEY_UP;
        case XK_Down: return KEY_DOWN;
        case XK_F1: return KEY_F1;
        case XK_F2: return KEY_F2;
        case XK_F3: return KEY_F3;
        case XK_F4: return KEY_F4;
        case XK_F5: return KEY_F5;
        case XK_F6: return KEY_F6;
        case XK_F7: return KEY_F7;
        case XK_F8: return KEY_F8;
        case XK_F9: return KEY_F9;
        case XK_F10: return KEY_F10;
        case XK_F11: return KEY_F11;
        case XK_F12: return KEY_F12;
        case XK_plus: case XK_equal: return KEY_PLUS;
        case XK_minus: return KEY_MINUS;
        case XK_backslash: return KEY_BACKSLASH;
        case XK_bracketleft: return KEY_LBRACKET;
        case XK_bracketright: return KEY_RBRACKET;
        default: return KEY_NONE;
    }
}

PlatformWindow::PlatformWindow() : m_impl(new Impl()) {
    m_impl->startTime = std::chrono::steady_clock::now();
}

PlatformWindow::~PlatformWindow() {
    destroy();
    delete m_impl;
    m_impl = nullptr;
}

void* PlatformWindow::getGLProcAddress(const char* name) {
    return reinterpret_cast<void*>(
        glXGetProcAddressARB(reinterpret_cast<const GLubyte*>(name))
    );
}

bool PlatformWindow::create(const char* title, int width, int height, bool fullscreen, bool headless) {
    m_headless = headless;
    m_fullscreen = false;
    m_width = width;
    m_height = height;
    (void)fullscreen;

    m_impl->display = XOpenDisplay(nullptr);
    if (!m_impl->display) return false;

    int screen = DefaultScreen(m_impl->display);
    const int visualAttribs[] = {
        GLX_X_RENDERABLE, True,
        GLX_DRAWABLE_TYPE, GLX_WINDOW_BIT,
        GLX_RENDER_TYPE, GLX_RGBA_BIT,
        GLX_X_VISUAL_TYPE, GLX_TRUE_COLOR,
        GLX_RED_SIZE, 8,
        GLX_GREEN_SIZE, 8,
        GLX_BLUE_SIZE, 8,
        GLX_ALPHA_SIZE, 8,
        GLX_DEPTH_SIZE, 24,
        GLX_STENCIL_SIZE, 8,
        GLX_DOUBLEBUFFER, True,
        None
    };

    int fbCount = 0;
    GLXFBConfig* fbc = glXChooseFBConfig(m_impl->display, screen, visualAttribs, &fbCount);
    if (!fbc || fbCount <= 0) return false;
    GLXFBConfig bestConfig = fbc[0];
    XFree(fbc);

    XVisualInfo* vi = glXGetVisualFromFBConfig(m_impl->display, bestConfig);
    if (!vi) return false;

    Window root = RootWindow(m_impl->display, vi->screen);
    m_impl->colormap = XCreateColormap(m_impl->display, root, vi->visual, AllocNone);

    XSetWindowAttributes swa = {};
    swa.colormap = m_impl->colormap;
    swa.event_mask = ExposureMask | KeyPressMask | KeyReleaseMask |
                     ButtonPressMask | ButtonReleaseMask | PointerMotionMask |
                     StructureNotifyMask | FocusChangeMask;

    m_impl->window = XCreateWindow(
        m_impl->display, root, 0, 0,
        static_cast<unsigned int>(width), static_cast<unsigned int>(height),
        0, vi->depth, InputOutput, vi->visual,
        CWColormap | CWEventMask, &swa
    );
    XFree(vi);
    if (!m_impl->window) return false;

    XStoreName(m_impl->display, m_impl->window, title);
    m_impl->wmDelete = XInternAtom(m_impl->display, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(m_impl->display, m_impl->window, &m_impl->wmDelete, 1);

    if (!m_headless) {
        XMapWindow(m_impl->display, m_impl->window);
    } else {
        // Still map briefly under Xvfb so GLX swap/framebuffer sizing is guaranteed valid
        XMapWindow(m_impl->display, m_impl->window);
    }
    XFlush(m_impl->display);

    auto glXCreateContextAttribsARB = reinterpret_cast<PFNGLXCREATECONTEXTATTRIBSARBPROC>(
        glXGetProcAddressARB(reinterpret_cast<const GLubyte*>("glXCreateContextAttribsARB")));
    if (glXCreateContextAttribsARB) {
        auto prevHandler = XSetErrorHandler([](Display*, XErrorEvent*) -> int { return 0; });
        const int versions[][2] = {{4, 6}, {4, 5}, {4, 3}, {3, 3}};
        for (const auto& v : versions) {
            const int ctxAttribs[] = {
                GLX_CONTEXT_MAJOR_VERSION_ARB, v[0],
                GLX_CONTEXT_MINOR_VERSION_ARB, v[1],
                GLX_CONTEXT_PROFILE_MASK_ARB, GLX_CONTEXT_CORE_PROFILE_BIT_ARB,
                None
            };
            m_impl->context = glXCreateContextAttribsARB(m_impl->display, bestConfig, nullptr, True, ctxAttribs);
            XSync(m_impl->display, False);
            if (m_impl->context) break;
        }
        XSetErrorHandler(prevHandler);
    }
    if (!m_impl->context) {
        m_impl->context = glXCreateNewContext(m_impl->display, bestConfig, GLX_RGBA_TYPE, nullptr, True);
    }
    if (!m_impl->context || !glXMakeCurrent(m_impl->display, m_impl->window, m_impl->context)) {
        return false;
    }

    m_platformInfo = "Linux / X11 / GLX";
    return true;
}

void PlatformWindow::destroy() {
    if (!m_impl || !m_impl->display) return;
    if (m_impl->context) {
        glXMakeCurrent(m_impl->display, None, nullptr);
        glXDestroyContext(m_impl->display, m_impl->context);
        m_impl->context = nullptr;
    }
    if (m_impl->window) {
        XDestroyWindow(m_impl->display, m_impl->window);
        m_impl->window = 0;
    }
    if (m_impl->colormap) {
        XFreeColormap(m_impl->display, m_impl->colormap);
        m_impl->colormap = 0;
    }
    XCloseDisplay(m_impl->display);
    m_impl->display = nullptr;
}

void PlatformWindow::pollEvents(InputState& input) {
    input.clearPerFrame();
    if (!m_impl || !m_impl->display) return;

    while (XPending(m_impl->display) > 0) {
        XEvent ev;
        XNextEvent(m_impl->display, &ev);
        switch (ev.type) {
            case ClientMessage:
                if (static_cast<Atom>(ev.xclient.data.l[0]) == m_impl->wmDelete) {
                    m_shouldClose = true;
                }
                break;
            case ConfigureNotify:
                m_width = ev.xconfigure.width;
                m_height = ev.xconfigure.height;
                break;
            case FocusIn:
                m_focused = true;
                break;
            case FocusOut:
                m_focused = false;
                break;
            case KeyPress: {
                KeySym ks = XLookupKeysym(&ev.xkey, 0);
                int k = mapKeySym(ks);
                if (k > 0 && k < 256) {
                    if (!input.keysDown[k]) input.keysPressed[k] = true;
                    input.keysDown[k] = true;
                }
                break;
            }
            case KeyRelease: {
                KeySym ks = XLookupKeysym(&ev.xkey, 0);
                int k = mapKeySym(ks);
                if (k > 0 && k < 256) {
                    input.keysDown[k] = false;
                }
                break;
            }
            case ButtonPress:
                if (ev.xbutton.button == Button1) {
                    if (!input.mouseLeft) input.mouseLeftPressed = true;
                    input.mouseLeft = true;
                } else if (ev.xbutton.button == Button3) {
                    if (!input.mouseRight) input.mouseRightPressed = true;
                    input.mouseRight = true;
                } else if (ev.xbutton.button == Button4) {
                    input.scrollDelta += 1.0f;
                } else if (ev.xbutton.button == Button5) {
                    input.scrollDelta -= 1.0f;
                }
                break;
            case ButtonRelease:
                if (ev.xbutton.button == Button1) input.mouseLeft = false;
                else if (ev.xbutton.button == Button3) input.mouseRight = false;
                break;
            case MotionNotify:
                input.mouseX = static_cast<float>(ev.xmotion.x);
                input.mouseY = static_cast<float>(ev.xmotion.y);
                if (m_impl->hasLastMouse) {
                    input.mouseDeltaX += static_cast<float>(ev.xmotion.x - m_impl->lastMouseX);
                    input.mouseDeltaY += static_cast<float>(ev.xmotion.y - m_impl->lastMouseY);
                }
                m_impl->lastMouseX = ev.xmotion.x;
                m_impl->lastMouseY = ev.xmotion.y;
                m_impl->hasLastMouse = true;
                break;
            default:
                break;
        }
    }
    if (m_cursorLocked && m_focused) {
        input.mouseYokeX = clampf(input.mouseYokeX + input.mouseDeltaX * 0.003f, -1.0f, 1.0f);
        input.mouseYokeY = clampf(input.mouseYokeY + input.mouseDeltaY * 0.003f, -1.0f, 1.0f);
    }
}

void PlatformWindow::swapBuffers() {
    if (m_impl && m_impl->display && m_impl->window) {
        glXSwapBuffers(m_impl->display, m_impl->window);
    }
}

void PlatformWindow::setVSync(int interval) {
    (void)interval;
}

void PlatformWindow::setFullscreen(bool fullscreen) {
    m_fullscreen = fullscreen;
}

void PlatformWindow::setCursorLocked(bool locked) {
    m_cursorLocked = locked;
}

void PlatformWindow::setGamepadRumble(float lowFreq, float highFreq) {
    (void)lowFreq; (void)highFreq;
}

void PlatformWindow::resetMouseYoke(InputState& input) {
    input.mouseYokeX = 0.0f;
    input.mouseYokeY = 0.0f;
}

double PlatformWindow::getTimeSeconds() const {
    auto now = std::chrono::steady_clock::now();
    std::chrono::duration<double> diff = now - m_impl->startTime;
    return diff.count();
}

} // namespace vw

#endif // !_WIN32
