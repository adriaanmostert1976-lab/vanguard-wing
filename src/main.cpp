#include "audio.h"
#include "font_hud.h"
#include "gl_loader.h"
#include "meshes.h"
#include "platform.h"
#include "renderer.h"
#include "sim.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace vw {
int runAutomatedTests();
}

static int runApp(int argc, char** argv) {
    bool runTests = false;
    std::string captureScene;
    std::string captureOut;
    bool windowed = false;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--run-tests") == 0) {
            runTests = true;
        } else if (std::strcmp(argv[i], "--windowed") == 0) {
            windowed = true;
        } else if (std::strcmp(argv[i], "--capture-scene") == 0 && i + 2 < argc) {
            captureScene = argv[++i];
            captureOut = argv[++i];
        }
    }

    if (runTests) {
        return vw::runAutomatedTests();
    }

    bool headless = !captureScene.empty();
    int initW = headless ? 1280 : 1600;
    int initH = headless ? 720  : 900;
    bool fullscreen = headless ? false : !windowed;

    vw::PlatformWindow window;
    if (!window.create("Vanguard Wing — Vega Sector Space Combat Simulator", initW, initH, fullscreen, headless)) {
        std::fprintf(stderr, "ERROR: Failed to initialize OpenGL window (%s)\n", window.getPlatformInfo().c_str());
        return 1;
    }

    std::string err;
    if (!vw::gl::loadGLFunctions(err)) {
        std::fprintf(stderr, "ERROR: %s\n", err.c_str());
        return 1;
    }

    vw::MeshLibrary meshes;
    meshes.buildAll();

    vw::Renderer renderer;
    renderer.resize(window.getWidth(), window.getHeight());
    if (!renderer.init(meshes, err)) {
        std::fprintf(stderr, "ERROR: Renderer init failed: %s\n", err.c_str());
        return 1;
    }
    renderer.resize(window.getWidth(), window.getHeight());

    std::printf("Vanguard Wing initialized\n");
    std::printf("  Platform: %s\n", window.getPlatformInfo().c_str());
    std::printf("  GPU:      %s\n", renderer.getGPUName().c_str());
    std::printf("  OpenGL:   %s\n", renderer.getGLVersionString().c_str());
    std::printf("  Size:     %dx%d\n", window.getWidth(), window.getHeight());

    vw::AudioEngine audio;
    audio.init(headless);

    vw::HUDRenderer hud;
    hud.init(renderer);

    vw::GameSim sim;
    sim.init(&meshes, &audio);

    vw::InputState input;

    // Deterministic headless screenshot capture path
    if (!captureScene.empty()) {
        sim.setupCaptureScene(captureScene, meshes);
        sim.fpsSmoothed = 240.0f;
        for (int f = 0; f < 3; ++f) {
            window.pollEvents(input);
            sim.buildRenderScene(renderer, meshes, sim.simTime + f * 0.016f);
            hud.buildAndDraw(sim, meshes, renderer, input, renderer.getWidth(), renderer.getHeight());
            window.swapBuffers();
        }
        GLenum glErr = glGetError();
        if (glErr != GL_NO_ERROR) {
            std::fprintf(stderr, "WARNING: GL error 0x%X during capture of %s\n", glErr, captureScene.c_str());
        }
        std::vector<uint8_t> rgba;
        if (!renderer.captureFramebufferRGBA(rgba) || !vw::savePNG(captureOut, renderer.getWidth(), renderer.getHeight(), rgba)) {
            std::fprintf(stderr, "ERROR: Failed to save screenshot to %s\n", captureOut.c_str());
            return 1;
        }
        std::printf("Captured scene '%s' -> %s (%dx%d)\n", captureScene.c_str(), captureOut.c_str(),
                    renderer.getWidth(), renderer.getHeight());
        audio.shutdown();
        renderer.shutdown();
        window.destroy();
        return 0;
    }

    // Main high-refresh game loop
    double lastTime = window.getTimeSeconds();
    while (!window.shouldClose()) {
        double now = window.getTimeSeconds();
        float dt = static_cast<float>(now - lastTime);
        lastTime = now;
        if (dt > 0.05f) dt = 0.05f;
        if (dt < 0.0005f) dt = 0.0005f;

        window.pollEvents(input);
        int w = window.getWidth();
        int h = window.getHeight();
        if (w <= 0 || h <= 0) {
            continue;
        }
        renderer.resize(w, h);

        sim.update(dt, input, window, renderer);
        sim.buildRenderScene(renderer, meshes, static_cast<float>(now));
        hud.buildAndDraw(sim, meshes, renderer, input, w, h);
        window.swapBuffers();
    }

    audio.shutdown();
    renderer.shutdown();
    window.destroy();
    return 0;
}

int main(int argc, char** argv) {
    return runApp(argc, argv);
}
