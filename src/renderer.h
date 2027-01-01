#pragma once

#include "math3d.h"
#include "meshes.h"
#include <cstdint>
#include <string>
#include <vector>

namespace vw {

enum GraphicsPreset : int {
    PRESET_ULTRA_RTX = 0,
    PRESET_HIGH = 1,
    PRESET_BALANCED = 2,
    PRESET_COUNT = 3
};

inline const char* presetName(GraphicsPreset p) {
    switch (p) {
        case PRESET_ULTRA_RTX: return "ULTRA RTX";
        case PRESET_HIGH:      return "HIGH";
        case PRESET_BALANCED:  return "BALANCED";
        default:               return "HIGH";
    }
}

struct SectorVisuals {
    const char* name = "Vega Frontier";
    Vec3 sunDir = Vec3(0.55f, 0.35f, -0.75f);
    Vec3 sunColor = Vec3(1.0f, 0.90f, 0.72f);
    float sunIntensity = 3.2f;
    Vec3 nebulaPrimary = Vec3(0.75f, 0.16f, 0.12f);
    Vec3 nebulaSecondary = Vec3(0.10f, 0.12f, 0.32f);
    Vec3 nebulaAccent = Vec3(1.0f, 0.56f, 0.18f);
    Vec3 ambientSky = Vec3(0.22f, 0.14f, 0.24f);
    Vec3 ambientGround = Vec3(0.08f, 0.06f, 0.10f);
    Vec3 planetDir = Vec3(-0.35f, 0.08f, -0.93f);
    float planetAngularRadius = 0.25f;
    Vec3 planetColorA = Vec3(0.76f, 0.44f, 0.24f);
    Vec3 planetColorB = Vec3(0.42f, 0.22f, 0.14f);
    Vec3 planetAtmoColor = Vec3(0.96f, 0.54f, 0.26f);
    bool planetHasRings = true;
    float asteroidDensity = 0.6f;
};

struct RenderPointLight {
    Vec3 pos;
    float radius = 60.0f;
    Vec3 color = Vec3(1.0f, 1.0f, 1.0f);
    float intensity = 2.0f;
};

struct RenderMeshInstance {
    MeshId mesh = MESH_SABER;
    Mat4 model;
    Vec3 hitFlash = Vec3(0, 0, 0);
    Vec3 teamTint = Vec3(0, 0, 0);
    float teamTintAmt = 0.0f;
};

struct RenderShieldInstance {
    Mat4 model;
    Vec3 impactDir = Vec3(0, 0, -1);
    Vec3 color = Vec3(0.25f, 0.78f, 1.0f);
    float strength = 0.0f;
};

struct FXQuad {
    Vec3 p0, p1, p2, p3;
    Vec4 color; // rgb * intensity, a = opacity
    float mode = 0.0f; // 0=soft glow, 1=laser beam, 2=shockwave ring
};

struct UIVertex {
    float x, y;
    float u, v;
    float r, g, b, a;
    float useFont;
};

class Renderer {
public:
    Renderer() = default;
    ~Renderer();

    bool init(const MeshLibrary& meshes, std::string& outError);
    void shutdown();

    void resize(int width, int height);
    void setPreset(GraphicsPreset preset);
    GraphicsPreset getPreset() const { return m_preset; }

    std::string getGPUName() const { return m_gpuName; }
    std::string getGLVersionString() const { return m_glVersion; }
    int getWidth() const { return m_width; }
    int getHeight() const { return m_height; }

    // Begin 3D HDR frame
    void beginScene(const Mat4& view, const Mat4& proj, const Vec3& camPos,
                    const SectorVisuals& sector, const std::vector<RenderPointLight>& lights,
                    float timeSec);
    void drawMesh(const RenderMeshInstance& inst);
    void drawShield(const RenderShieldInstance& shield);
    void drawFXQuads(const std::vector<FXQuad>& quads);
    void drawCockpit(const Mat4& cockpitModel, const SectorVisuals& sector,
                     const std::vector<RenderPointLight>& lights,
                     const Vec3& sunDir, float alertPulse, float damageFlash);

    // Resolve MSAA -> HDR Bloom -> Anamorphic Flare -> ACES Tone Map -> Default Backbuffer
    void endSceneAndPostProcess(float exposure, float chromaticAberr);

    // 2D batched UI pass (rendered crisp on top of tone-mapped backbuffer)
    void renderUI(const std::vector<UIVertex>& uiVerts, uint32_t fontTexId);

    // Utility to create R8 font texture
    uint32_t createFontTexture(int w, int h, const uint8_t* pixels);

    bool captureFramebufferRGBA(std::vector<uint8_t>& outFlippedRGBA);

private:
    struct GPUMesh {
        uint32_t vao = 0;
        uint32_t vbo = 0;
        uint32_t ebo = 0;
        int indexCount = 0;
    };

    bool createFramebuffers();
    void destroyFramebuffers();
    uint32_t compileShader(uint32_t type, const char* src, std::string& outErr);
    uint32_t linkProgram(const char* vsSrc, const char* fsSrc, std::string& outErr);

    int m_width = 1280;
    int m_height = 720;
    GraphicsPreset m_preset = PRESET_ULTRA_RTX;
    int m_msaaSamples = 4;
    int m_maxSamplesSupported = 4;

    std::string m_gpuName = "Unknown GPU";
    std::string m_glVersion = "OpenGL";

    uint32_t m_emptyVao = 0;
    uint32_t m_lightUBO = 0;
    uint32_t m_fxVao = 0, m_fxVbo = 0;
    uint32_t m_uiVao = 0, m_uiVbo = 0;

    uint32_t m_progNebula = 0;
    uint32_t m_progPBR = 0;
    uint32_t m_progShield = 0;
    uint32_t m_progFX = 0;
    uint32_t m_progCanopy = 0;
    uint32_t m_progPrefilter = 0;
    uint32_t m_progDown = 0;
    uint32_t m_progUp = 0;
    uint32_t m_progComposite = 0;
    uint32_t m_progUI = 0;

    GPUMesh m_gpuMeshes[MESH_COUNT];

    // MSAA HDR scene FBO
    uint32_t m_msaaFbo = 0;
    uint32_t m_msaaColorRbo = 0;
    uint32_t m_msaaDepthRbo = 0;

    // Resolved HDR scene FBO
    uint32_t m_sceneFbo = 0;
    uint32_t m_sceneColorTex = 0;
    uint32_t m_sceneDepthRbo = 0;

    // 5-level Dual-Kawase bloom pyramid
    static constexpr int BLOOM_LEVELS = 5;
    uint32_t m_bloomFbo[BLOOM_LEVELS] = {};
    uint32_t m_bloomTex[BLOOM_LEVELS] = {};
    int m_bloomW[BLOOM_LEVELS] = {};
    int m_bloomH[BLOOM_LEVELS] = {};

    Mat4 m_view;
    Mat4 m_proj;
    Mat4 m_viewProj;
    Vec3 m_camPos;
    float m_timeSec = 0.0f;
};

} // namespace vw
