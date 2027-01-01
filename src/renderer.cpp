#include "renderer.h"
#include "gl_loader.h"
#include "shaders.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace vw {

namespace {

struct alignas(16) GPUPointLight {
    float posRadius[4];
    float colorIntensity[4];
};

struct alignas(16) GPULightBlock {
    float sunDirInt[4];
    float sunColor[4];
    float ambSky[4];
    float ambGround[4];
    float camPosNumLights[4];
    float fogColorDens[4];
    GPUPointLight lights[24];
};

struct FXVertex {
    float x, y, z;
    float u, v;
    float r, g, b, a;
    float mode;
};

static int rayStepsForPreset(GraphicsPreset p) {
    switch (p) {
        case PRESET_ULTRA_RTX: return 44;
        case PRESET_HIGH:      return 24;
        case PRESET_BALANCED:  return 12;
        default:               return 24;
    }
}

static int maxLightsForPreset(GraphicsPreset p) {
    switch (p) {
        case PRESET_ULTRA_RTX: return 24;
        case PRESET_HIGH:      return 16;
        case PRESET_BALANCED:  return 12;
        default:               return 16;
    }
}

static int samplesForPreset(GraphicsPreset p, int maxSupp) {
    int want = (p == PRESET_ULTRA_RTX) ? 4 : (p == PRESET_HIGH ? 2 : 1);
    return std::min(want, std::max(1, maxSupp));
}

} // namespace

Renderer::~Renderer() {
    shutdown();
}

uint32_t Renderer::compileShader(uint32_t type, const char* src, std::string& outErr) {
    GLuint sh = gl::CreateShader(type);
    gl::ShaderSource(sh, 1, &src, nullptr);
    gl::CompileShader(sh);
    GLint ok = 0;
    gl::GetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        gl::GetShaderiv(sh, GL_INFO_LOG_LENGTH, &len);
        std::string log(static_cast<size_t>(std::max(1, len)), '\0');
        gl::GetShaderInfoLog(sh, len, nullptr, log.data());
        outErr = log;
        gl::DeleteShader(sh);
        return 0;
    }
    return sh;
}

uint32_t Renderer::linkProgram(const char* vsSrc, const char* fsSrc, std::string& outErr) {
    std::string err;
    GLuint vs = compileShader(GL_VERTEX_SHADER, vsSrc, err);
    if (!vs) { outErr = "VS compile error: " + err; return 0; }
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, fsSrc, err);
    if (!fs) { gl::DeleteShader(vs); outErr = "FS compile error: " + err; return 0; }
    GLuint prog = gl::CreateProgram();
    gl::AttachShader(prog, vs);
    gl::AttachShader(prog, fs);
    gl::LinkProgram(prog);
    gl::DeleteShader(vs);
    gl::DeleteShader(fs);
    GLint ok = 0;
    gl::GetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        gl::GetProgramiv(prog, GL_INFO_LOG_LENGTH, &len);
        std::string log(static_cast<size_t>(std::max(1, len)), '\0');
        gl::GetProgramInfoLog(prog, len, nullptr, log.data());
        outErr = "Program link error: " + log;
        gl::DeleteProgram(prog);
        return 0;
    }
    return prog;
}

bool Renderer::init(const MeshLibrary& meshes, std::string& outError) {
    const GLubyte* vend = glGetString(GL_VENDOR);
    const GLubyte* rend = glGetString(GL_RENDERER);
    const GLubyte* ver  = glGetString(GL_VERSION);
    m_gpuName = rend ? reinterpret_cast<const char*>(rend) : "Unknown GPU";
    m_glVersion = ver ? reinterpret_cast<const char*>(ver) : "OpenGL";
    (void)vend;

    glGetIntegerv(GL_MAX_SAMPLES, &m_maxSamplesSupported);
    if (m_maxSamplesSupported < 1) m_maxSamplesSupported = 1;
    m_msaaSamples = samplesForPreset(m_preset, m_maxSamplesSupported);

    gl::GenVertexArrays(1, &m_emptyVao);

    // Compile all shaders
    if (!(m_progNebula    = linkProgram(shaders::FULLSCREEN_VS, shaders::NEBULA_FS, outError))) return false;
    if (!(m_progPBR       = linkProgram(shaders::PBR_VS, shaders::PBR_FS, outError))) return false;
    if (!(m_progShield    = linkProgram(shaders::SHIELD_VS, shaders::SHIELD_FS, outError))) return false;
    if (!(m_progFX        = linkProgram(shaders::FX_VS, shaders::FX_FS, outError))) return false;
    if (!(m_progCanopy    = linkProgram(shaders::CANOPY_VS, shaders::CANOPY_FS, outError))) return false;
    if (!(m_progPrefilter = linkProgram(shaders::FULLSCREEN_VS, shaders::BLOOM_PREFILTER_FS, outError))) return false;
    if (!(m_progDown      = linkProgram(shaders::FULLSCREEN_VS, shaders::BLOOM_DOWN_FS, outError))) return false;
    if (!(m_progUp        = linkProgram(shaders::FULLSCREEN_VS, shaders::BLOOM_UP_FS, outError))) return false;
    if (!(m_progComposite = linkProgram(shaders::FULLSCREEN_VS, shaders::COMPOSITE_FS, outError))) return false;
    if (!(m_progUI        = linkProgram(shaders::UI_VS, shaders::UI_FS, outError))) return false;

    // Bind PBR LightBlock UBO to slot 0
    GLuint blkIdx = gl::GetUniformBlockIndex(m_progPBR, "LightBlock");
    if (blkIdx != GL_INVALID_INDEX) {
        gl::UniformBlockBinding(m_progPBR, blkIdx, 0);
    }

    gl::GenBuffers(1, &m_lightUBO);
    gl::BindBuffer(GL_UNIFORM_BUFFER, m_lightUBO);
    gl::BufferData(GL_UNIFORM_BUFFER, sizeof(GPULightBlock), nullptr, GL_DYNAMIC_DRAW);
    gl::BindBufferBase(GL_UNIFORM_BUFFER, 0, m_lightUBO);

    // Upload all procedural meshes
    for (int i = 0; i < MESH_COUNT; ++i) {
        const MeshData& md = meshes.get(static_cast<MeshId>(i));
        GPUMesh& gm = m_gpuMeshes[i];
        gm.indexCount = static_cast<int>(md.indices.size());
        gl::GenVertexArrays(1, &gm.vao);
        gl::GenBuffers(1, &gm.vbo);
        gl::GenBuffers(1, &gm.ebo);
        gl::BindVertexArray(gm.vao);
        gl::BindBuffer(GL_ARRAY_BUFFER, gm.vbo);
        gl::BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(md.vertices.size() * sizeof(Vertex)), md.vertices.data(), GL_STATIC_DRAW);
        gl::BindBuffer(GL_ELEMENT_ARRAY_BUFFER, gm.ebo);
        gl::BufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(md.indices.size() * sizeof(uint32_t)), md.indices.data(), GL_STATIC_DRAW);

        // layout: pos(0), normal(1), uv(2), color(3), material(4)
        gl::EnableVertexAttribArray(0);
        gl::VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, pos)));
        gl::EnableVertexAttribArray(1);
        gl::VertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, normal)));
        gl::EnableVertexAttribArray(2);
        gl::VertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, uv)));
        gl::EnableVertexAttribArray(3);
        gl::VertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, color)));
        gl::EnableVertexAttribArray(4);
        gl::VertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, material)));
    }
    gl::BindVertexArray(0);

    // Dynamic FX quad buffer
    gl::GenVertexArrays(1, &m_fxVao);
    gl::GenBuffers(1, &m_fxVbo);
    gl::BindVertexArray(m_fxVao);
    gl::BindBuffer(GL_ARRAY_BUFFER, m_fxVbo);
    gl::BufferData(GL_ARRAY_BUFFER, 0, nullptr, GL_DYNAMIC_DRAW);
    gl::EnableVertexAttribArray(0);
    gl::VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(FXVertex), reinterpret_cast<void*>(offsetof(FXVertex, x)));
    gl::EnableVertexAttribArray(1);
    gl::VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(FXVertex), reinterpret_cast<void*>(offsetof(FXVertex, u)));
    gl::EnableVertexAttribArray(2);
    gl::VertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(FXVertex), reinterpret_cast<void*>(offsetof(FXVertex, r)));
    gl::EnableVertexAttribArray(3);
    gl::VertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(FXVertex), reinterpret_cast<void*>(offsetof(FXVertex, mode)));

    // Dynamic 2D UI buffer
    gl::GenVertexArrays(1, &m_uiVao);
    gl::GenBuffers(1, &m_uiVbo);
    gl::BindVertexArray(m_uiVao);
    gl::BindBuffer(GL_ARRAY_BUFFER, m_uiVbo);
    gl::BufferData(GL_ARRAY_BUFFER, 0, nullptr, GL_DYNAMIC_DRAW);
    gl::EnableVertexAttribArray(0);
    gl::VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(UIVertex), reinterpret_cast<void*>(offsetof(UIVertex, x)));
    gl::EnableVertexAttribArray(1);
    gl::VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(UIVertex), reinterpret_cast<void*>(offsetof(UIVertex, u)));
    gl::EnableVertexAttribArray(2);
    gl::VertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(UIVertex), reinterpret_cast<void*>(offsetof(UIVertex, r)));
    gl::EnableVertexAttribArray(3);
    gl::VertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(UIVertex), reinterpret_cast<void*>(offsetof(UIVertex, useFont)));
    gl::BindVertexArray(0);

    if (!createFramebuffers()) {
        outError = "Failed to create HDR render framebuffers";
        return false;
    }

    glEnable(GL_MULTISAMPLE);
    return true;
}

void Renderer::shutdown() {
    destroyFramebuffers();
    for (int i = 0; i < MESH_COUNT; ++i) {
        if (m_gpuMeshes[i].vao) gl::DeleteVertexArrays(1, &m_gpuMeshes[i].vao);
        if (m_gpuMeshes[i].vbo) gl::DeleteBuffers(1, &m_gpuMeshes[i].vbo);
        if (m_gpuMeshes[i].ebo) gl::DeleteBuffers(1, &m_gpuMeshes[i].ebo);
        m_gpuMeshes[i] = {};
    }
    if (m_emptyVao) { gl::DeleteVertexArrays(1, &m_emptyVao); m_emptyVao = 0; }
    if (m_lightUBO) { gl::DeleteBuffers(1, &m_lightUBO); m_lightUBO = 0; }
    if (m_fxVao) { gl::DeleteVertexArrays(1, &m_fxVao); m_fxVao = 0; }
    if (m_fxVbo) { gl::DeleteBuffers(1, &m_fxVbo); m_fxVbo = 0; }
    if (m_uiVao) { gl::DeleteVertexArrays(1, &m_uiVao); m_uiVao = 0; }
    if (m_uiVbo) { gl::DeleteBuffers(1, &m_uiVbo); m_uiVbo = 0; }
    auto delProg = [](uint32_t& p) { if (p) { gl::DeleteProgram(p); p = 0; } };
    delProg(m_progNebula); delProg(m_progPBR); delProg(m_progShield);
    delProg(m_progFX); delProg(m_progCanopy); delProg(m_progPrefilter);
    delProg(m_progDown); delProg(m_progUp); delProg(m_progComposite); delProg(m_progUI);
}

void Renderer::destroyFramebuffers() {
    if (m_msaaFbo) { gl::DeleteFramebuffers(1, &m_msaaFbo); m_msaaFbo = 0; }
    if (m_msaaColorRbo) { gl::DeleteRenderbuffers(1, &m_msaaColorRbo); m_msaaColorRbo = 0; }
    if (m_msaaDepthRbo) { gl::DeleteRenderbuffers(1, &m_msaaDepthRbo); m_msaaDepthRbo = 0; }
    if (m_sceneFbo) { gl::DeleteFramebuffers(1, &m_sceneFbo); m_sceneFbo = 0; }
    if (m_sceneColorTex) { glDeleteTextures(1, &m_sceneColorTex); m_sceneColorTex = 0; }
    if (m_sceneDepthRbo) { gl::DeleteRenderbuffers(1, &m_sceneDepthRbo); m_sceneDepthRbo = 0; }
    for (int i = 0; i < BLOOM_LEVELS; ++i) {
        if (m_bloomFbo[i]) { gl::DeleteFramebuffers(1, &m_bloomFbo[i]); m_bloomFbo[i] = 0; }
        if (m_bloomTex[i]) { glDeleteTextures(1, &m_bloomTex[i]); m_bloomTex[i] = 0; }
    }
}

bool Renderer::createFramebuffers() {
    destroyFramebuffers();
    if (m_width <= 0 || m_height <= 0) return false;

    m_msaaSamples = samplesForPreset(m_preset, m_maxSamplesSupported);

    // 1. Resolved HDR scene texture FBO
    gl::GenFramebuffers(1, &m_sceneFbo);
    gl::BindFramebuffer(GL_FRAMEBUFFER, m_sceneFbo);

    glGenTextures(1, &m_sceneColorTex);
    glBindTexture(GL_TEXTURE_2D, m_sceneColorTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, m_width, m_height, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_sceneColorTex, 0);

    gl::GenRenderbuffers(1, &m_sceneDepthRbo);
    gl::BindRenderbuffer(GL_RENDERBUFFER, m_sceneDepthRbo);
    gl::RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, m_width, m_height);
    gl::FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_sceneDepthRbo);

    if (gl::CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        gl::BindFramebuffer(GL_FRAMEBUFFER, 0);
        return false;
    }

    // 2. Optional MSAA HDR FBO
    if (m_msaaSamples > 1) {
        gl::GenFramebuffers(1, &m_msaaFbo);
        gl::BindFramebuffer(GL_FRAMEBUFFER, m_msaaFbo);

        gl::GenRenderbuffers(1, &m_msaaColorRbo);
        gl::BindRenderbuffer(GL_RENDERBUFFER, m_msaaColorRbo);
        gl::RenderbufferStorageMultisample(GL_RENDERBUFFER, m_msaaSamples, GL_RGBA16F, m_width, m_height);
        gl::FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, m_msaaColorRbo);

        gl::GenRenderbuffers(1, &m_msaaDepthRbo);
        gl::BindRenderbuffer(GL_RENDERBUFFER, m_msaaDepthRbo);
        gl::RenderbufferStorageMultisample(GL_RENDERBUFFER, m_msaaSamples, GL_DEPTH_COMPONENT24, m_width, m_height);
        gl::FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_msaaDepthRbo);

        if (gl::CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            // Gracefully fall back to 1x if driver rejects MSAA RGBA16F
            gl::DeleteFramebuffers(1, &m_msaaFbo); m_msaaFbo = 0;
            gl::DeleteRenderbuffers(1, &m_msaaColorRbo); m_msaaColorRbo = 0;
            gl::DeleteRenderbuffers(1, &m_msaaDepthRbo); m_msaaDepthRbo = 0;
            m_msaaSamples = 1;
        }
    }

    // 3. 5-level HDR Bloom pyramid
    int bw = (m_preset == PRESET_ULTRA_RTX) ? std::max(2, m_width / 2) : std::max(2, m_width / 2);
    int bh = (m_preset == PRESET_ULTRA_RTX) ? std::max(2, m_height / 2) : std::max(2, m_height / 2);
    for (int i = 0; i < BLOOM_LEVELS; ++i) {
        m_bloomW[i] = bw;
        m_bloomH[i] = bh;
        gl::GenFramebuffers(1, &m_bloomFbo[i]);
        gl::BindFramebuffer(GL_FRAMEBUFFER, m_bloomFbo[i]);
        glGenTextures(1, &m_bloomTex[i]);
        glBindTexture(GL_TEXTURE_2D, m_bloomTex[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, bw, bh, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_bloomTex[i], 0);
        if (gl::CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            gl::BindFramebuffer(GL_FRAMEBUFFER, 0);
            return false;
        }
        bw = std::max(2, bw / 2);
        bh = std::max(2, bh / 2);
    }

    gl::BindFramebuffer(GL_FRAMEBUFFER, 0);
    return true;
}

void Renderer::resize(int width, int height) {
    if (width <= 0 || height <= 0) return;
    if (width == m_width && height == m_height) return;
    m_width = width;
    m_height = height;
    createFramebuffers();
}

void Renderer::setPreset(GraphicsPreset preset) {
    if (preset == m_preset) return;
    m_preset = preset;
    if (m_width > 0 && m_height > 0) {
        createFramebuffers();
    }
}

void Renderer::beginScene(const Mat4& view, const Mat4& proj, const Vec3& camPos,
                          const SectorVisuals& sector, const std::vector<RenderPointLight>& lights,
                          float timeSec) {
    m_view = view;
    m_proj = proj;
    m_viewProj = proj * view;
    m_camPos = camPos;
    m_timeSec = timeSec;

    uint32_t targetFbo = (m_msaaFbo != 0) ? m_msaaFbo : m_sceneFbo;
    gl::BindFramebuffer(GL_FRAMEBUFFER, targetFbo);
    glViewport(0, 0, m_width, m_height);
    glDepthMask(GL_TRUE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // 1. Raymarched volumetric nebula + stars + analytical planet & shadow-casting rings
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);

    Mat4 viewNoTrans = view;
    viewNoTrans.m[12] = 0.0f;
    viewNoTrans.m[13] = 0.0f;
    viewNoTrans.m[14] = 0.0f;
    Mat4 invVP = Mat4::inverse(proj * viewNoTrans);

    gl::UseProgram(m_progNebula);
    gl::UniformMatrix4fv(gl::GetUniformLocation(m_progNebula, "uInvViewProj"), 1, GL_FALSE, invVP.data());
    Vec3 sDir = sector.sunDir.normalized();
    gl::Uniform3f(gl::GetUniformLocation(m_progNebula, "uSunDir"), sDir.x, sDir.y, sDir.z);
    gl::Uniform3f(gl::GetUniformLocation(m_progNebula, "uSunColor"), sector.sunColor.x, sector.sunColor.y, sector.sunColor.z);
    gl::Uniform3f(gl::GetUniformLocation(m_progNebula, "uNebulaPrimary"), sector.nebulaPrimary.x, sector.nebulaPrimary.y, sector.nebulaPrimary.z);
    gl::Uniform3f(gl::GetUniformLocation(m_progNebula, "uNebulaSecondary"), sector.nebulaSecondary.x, sector.nebulaSecondary.y, sector.nebulaSecondary.z);
    gl::Uniform3f(gl::GetUniformLocation(m_progNebula, "uNebulaAccent"), sector.nebulaAccent.x, sector.nebulaAccent.y, sector.nebulaAccent.z);
    Vec3 pDir = sector.planetDir.normalized();
    gl::Uniform3f(gl::GetUniformLocation(m_progNebula, "uPlanetDir"), pDir.x, pDir.y, pDir.z);
    gl::Uniform1f(gl::GetUniformLocation(m_progNebula, "uPlanetAngularRadius"), sector.planetAngularRadius);
    gl::Uniform3f(gl::GetUniformLocation(m_progNebula, "uPlanetColorA"), sector.planetColorA.x, sector.planetColorA.y, sector.planetColorA.z);
    gl::Uniform3f(gl::GetUniformLocation(m_progNebula, "uPlanetColorB"), sector.planetColorB.x, sector.planetColorB.y, sector.planetColorB.z);
    gl::Uniform3f(gl::GetUniformLocation(m_progNebula, "uPlanetAtmoColor"), sector.planetAtmoColor.x, sector.planetAtmoColor.y, sector.planetAtmoColor.z);
    gl::Uniform1i(gl::GetUniformLocation(m_progNebula, "uPlanetHasRings"), sector.planetHasRings ? 1 : 0);
    gl::Uniform1i(gl::GetUniformLocation(m_progNebula, "uRaySteps"), rayStepsForPreset(m_preset));
    gl::Uniform1f(gl::GetUniformLocation(m_progNebula, "uTime"), timeSec);

    gl::BindVertexArray(m_emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // 2. Upload Lighting UBO (Sun + Ambient + up to 24 Dynamic Combat Point Lights)
    GPULightBlock ubo = {};
    ubo.sunDirInt[0] = sDir.x; ubo.sunDirInt[1] = sDir.y; ubo.sunDirInt[2] = sDir.z; ubo.sunDirInt[3] = sector.sunIntensity;
    ubo.sunColor[0] = sector.sunColor.x; ubo.sunColor[1] = sector.sunColor.y; ubo.sunColor[2] = sector.sunColor.z; ubo.sunColor[3] = 1.0f;
    ubo.ambSky[0] = sector.ambientSky.x; ubo.ambSky[1] = sector.ambientSky.y; ubo.ambSky[2] = sector.ambientSky.z; ubo.ambSky[3] = 1.0f;
    ubo.ambGround[0] = sector.ambientGround.x; ubo.ambGround[1] = sector.ambientGround.y; ubo.ambGround[2] = sector.ambientGround.z; ubo.ambGround[3] = 1.0f;

    int limit = maxLightsForPreset(m_preset);
    int count = std::min(static_cast<int>(lights.size()), limit);
    ubo.camPosNumLights[0] = camPos.x; ubo.camPosNumLights[1] = camPos.y; ubo.camPosNumLights[2] = camPos.z;
    ubo.camPosNumLights[3] = static_cast<float>(count);
    ubo.fogColorDens[0] = sector.nebulaPrimary.x * 0.25f;
    ubo.fogColorDens[1] = sector.nebulaPrimary.y * 0.25f;
    ubo.fogColorDens[2] = sector.nebulaPrimary.z * 0.25f;
    ubo.fogColorDens[3] = 0.00009f;

    for (int i = 0; i < count; ++i) {
        ubo.lights[i].posRadius[0] = lights[i].pos.x;
        ubo.lights[i].posRadius[1] = lights[i].pos.y;
        ubo.lights[i].posRadius[2] = lights[i].pos.z;
        ubo.lights[i].posRadius[3] = lights[i].radius;
        ubo.lights[i].colorIntensity[0] = lights[i].color.x;
        ubo.lights[i].colorIntensity[1] = lights[i].color.y;
        ubo.lights[i].colorIntensity[2] = lights[i].color.z;
        ubo.lights[i].colorIntensity[3] = lights[i].intensity;
    }

    gl::BindBuffer(GL_UNIFORM_BUFFER, m_lightUBO);
    gl::BufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(GPULightBlock), &ubo);

    // Prepare state for PBR meshes
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    gl::UseProgram(m_progPBR);
    gl::UniformMatrix4fv(gl::GetUniformLocation(m_progPBR, "uViewProj"), 1, GL_FALSE, m_viewProj.data());
}

void Renderer::drawMesh(const RenderMeshInstance& inst) {
    if (inst.mesh < 0 || inst.mesh >= MESH_COUNT) return;
    const GPUMesh& gm = m_gpuMeshes[inst.mesh];
    if (gm.indexCount <= 0) return;

    gl::UniformMatrix4fv(gl::GetUniformLocation(m_progPBR, "uModel"), 1, GL_FALSE, inst.model.data());
    gl::Uniform3f(gl::GetUniformLocation(m_progPBR, "uHitFlash"), inst.hitFlash.x, inst.hitFlash.y, inst.hitFlash.z);
    gl::Uniform3f(gl::GetUniformLocation(m_progPBR, "uTeamTint"), inst.teamTint.x, inst.teamTint.y, inst.teamTint.z);
    gl::Uniform1f(gl::GetUniformLocation(m_progPBR, "uTeamTintAmt"), inst.teamTintAmt);

    gl::BindVertexArray(gm.vao);
    glDrawElements(GL_TRIANGLES, gm.indexCount, GL_UNSIGNED_INT, nullptr);
}

void Renderer::drawShield(const RenderShieldInstance& shield) {
    if (shield.strength <= 0.01f) return;
    const GPUMesh& gm = m_gpuMeshes[MESH_SHIELD_SPHERE];
    glEnable(GL_BLEND);
    gl::BlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);

    gl::UseProgram(m_progShield);
    gl::UniformMatrix4fv(gl::GetUniformLocation(m_progShield, "uModel"), 1, GL_FALSE, shield.model.data());
    gl::UniformMatrix4fv(gl::GetUniformLocation(m_progShield, "uViewProj"), 1, GL_FALSE, m_viewProj.data());
    gl::Uniform3f(gl::GetUniformLocation(m_progShield, "uCamPos"), m_camPos.x, m_camPos.y, m_camPos.z);
    Vec3 imp = shield.impactDir.normalized();
    gl::Uniform3f(gl::GetUniformLocation(m_progShield, "uImpactDir"), imp.x, imp.y, imp.z);
    gl::Uniform3f(gl::GetUniformLocation(m_progShield, "uShieldColor"), shield.color.x, shield.color.y, shield.color.z);
    gl::Uniform1f(gl::GetUniformLocation(m_progShield, "uStrength"), shield.strength);
    gl::Uniform1f(gl::GetUniformLocation(m_progShield, "uTime"), m_timeSec);

    gl::BindVertexArray(gm.vao);
    glDrawElements(GL_TRIANGLES, gm.indexCount, GL_UNSIGNED_INT, nullptr);

    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
}

void Renderer::drawFXQuads(const std::vector<FXQuad>& quads) {
    if (quads.empty()) return;

    std::vector<FXVertex> verts;
    verts.reserve(quads.size() * 6);
    for (const auto& q : quads) {
        FXVertex v0{q.p0.x, q.p0.y, q.p0.z, 0.0f, 0.0f, q.color.x, q.color.y, q.color.z, q.color.w, q.mode};
        FXVertex v1{q.p1.x, q.p1.y, q.p1.z, 1.0f, 0.0f, q.color.x, q.color.y, q.color.z, q.color.w, q.mode};
        FXVertex v2{q.p2.x, q.p2.y, q.p2.z, 1.0f, 1.0f, q.color.x, q.color.y, q.color.z, q.color.w, q.mode};
        FXVertex v3{q.p3.x, q.p3.y, q.p3.z, 0.0f, 1.0f, q.color.x, q.color.y, q.color.z, q.color.w, q.mode};
        verts.push_back(v0); verts.push_back(v1); verts.push_back(v2);
        verts.push_back(v0); verts.push_back(v2); verts.push_back(v3);
    }

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    gl::BlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE); // Additive HDR volumetric glow

    gl::UseProgram(m_progFX);
    gl::UniformMatrix4fv(gl::GetUniformLocation(m_progFX, "uViewProj"), 1, GL_FALSE, m_viewProj.data());

    gl::BindVertexArray(m_fxVao);
    gl::BindBuffer(GL_ARRAY_BUFFER, m_fxVbo);
    gl::BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(FXVertex)), verts.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(verts.size()));

    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
}

void Renderer::drawCockpit(const Mat4& cockpitModel, const SectorVisuals& sector,
                           const std::vector<RenderPointLight>& lights,
                           const Vec3& sunDir, float alertPulse, float damageFlash) {
    (void)sector; (void)lights;
    // Clear depth buffer so cockpit frame never clips asteroids or hulls
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE);

    Mat4 cProj = Mat4::perspective(68.0f * DEG2RAD, static_cast<float>(m_width) / std::max(1.0f, static_cast<float>(m_height)), 0.08f, 30.0f);
    Mat4 cVP = cProj * m_view;

    gl::UseProgram(m_progPBR);
    gl::UniformMatrix4fv(gl::GetUniformLocation(m_progPBR, "uViewProj"), 1, GL_FALSE, cVP.data());
    Vec3 alertTint(alertPulse * 0.22f + damageFlash * 0.45f, damageFlash * 0.14f, 0.0f);
    RenderMeshInstance cm;
    cm.mesh = MESH_COCKPIT;
    cm.model = cockpitModel;
    cm.hitFlash = alertTint;
    drawMesh(cm);

    // Subtle canopy glare / alert edge glow
    bool sunInFront = false;
    Vec3 sunWorld = m_camPos + sunDir.normalized() * 1000.0f;
    Vec3 sunNdc = projectToCameraSpace(sunWorld, m_view, m_proj, sunInFront);
    float sunVis = (sunInFront && std::fabs(sunNdc.x) < 1.3f && std::fabs(sunNdc.y) < 1.3f) ? 1.0f : 0.0f;

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl::UseProgram(m_progCanopy);
    gl::Uniform2f(gl::GetUniformLocation(m_progCanopy, "uSunScreen"), sunNdc.x * 0.5f + 0.5f, sunNdc.y * 0.5f + 0.5f);
    gl::Uniform1f(gl::GetUniformLocation(m_progCanopy, "uSunVisible"), sunVis);
    gl::Uniform1f(gl::GetUniformLocation(m_progCanopy, "uAlertPulse"), alertPulse);
    gl::Uniform1f(gl::GetUniformLocation(m_progCanopy, "uDamageFlash"), damageFlash);
    gl::BindVertexArray(m_emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
}

void Renderer::endSceneAndPostProcess(float exposure, float chromaticAberr) {
    // 1. Resolve MSAA FBO into single-sample HDR scene texture
    if (m_msaaFbo != 0) {
        gl::BindFramebuffer(GL_READ_FRAMEBUFFER, m_msaaFbo);
        gl::BindFramebuffer(GL_DRAW_FRAMEBUFFER, m_sceneFbo);
        gl::BlitFramebuffer(0, 0, m_width, m_height, 0, 0, m_width, m_height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    }

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    gl::BindVertexArray(m_emptyVao);

    // 2. Bloom Prefilter -> level 0
    gl::BindFramebuffer(GL_FRAMEBUFFER, m_bloomFbo[0]);
    glViewport(0, 0, m_bloomW[0], m_bloomH[0]);
    gl::UseProgram(m_progPrefilter);
    gl::ActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_sceneColorTex);
    gl::Uniform1i(gl::GetUniformLocation(m_progPrefilter, "uTex"), 0);
    gl::Uniform1f(gl::GetUniformLocation(m_progPrefilter, "uThreshold"), 1.85f);
    gl::Uniform1f(gl::GetUniformLocation(m_progPrefilter, "uKnee"), 0.35f);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // 3. Dual-Kawase Downsample pyramid
    gl::UseProgram(m_progDown);
    gl::Uniform1i(gl::GetUniformLocation(m_progDown, "uTex"), 0);
    for (int i = 1; i < BLOOM_LEVELS; ++i) {
        gl::BindFramebuffer(GL_FRAMEBUFFER, m_bloomFbo[i]);
        glViewport(0, 0, m_bloomW[i], m_bloomH[i]);
        glBindTexture(GL_TEXTURE_2D, m_bloomTex[i - 1]);
        gl::Uniform2f(gl::GetUniformLocation(m_progDown, "uTexelSize"),
                      1.0f / static_cast<float>(m_bloomW[i - 1]),
                      1.0f / static_cast<float>(m_bloomH[i - 1]));
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    // 4. Dual-Kawase Additive Upsample pyramid
    glEnable(GL_BLEND);
    gl::BlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE);
    gl::UseProgram(m_progUp);
    gl::Uniform1i(gl::GetUniformLocation(m_progUp, "uTex"), 0);
    for (int i = BLOOM_LEVELS - 1; i >= 1; --i) {
        gl::BindFramebuffer(GL_FRAMEBUFFER, m_bloomFbo[i - 1]);
        glViewport(0, 0, m_bloomW[i - 1], m_bloomH[i - 1]);
        glBindTexture(GL_TEXTURE_2D, m_bloomTex[i]);
        gl::Uniform2f(gl::GetUniformLocation(m_progUp, "uTexelSize"),
                      1.0f / static_cast<float>(m_bloomW[i]),
                      1.0f / static_cast<float>(m_bloomH[i]));
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glDisable(GL_BLEND);

    // 5. Final ACES Filmic Composite + Anamorphic Lens Flare -> Default Backbuffer
    gl::BindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, m_width, m_height);
    gl::UseProgram(m_progComposite);
    gl::ActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_sceneColorTex);
    gl::Uniform1i(gl::GetUniformLocation(m_progComposite, "uSceneTex"), 0);
    gl::ActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_bloomTex[0]);
    gl::Uniform1i(gl::GetUniformLocation(m_progComposite, "uBloomTex"), 1);
    gl::Uniform1f(gl::GetUniformLocation(m_progComposite, "uExposure"), exposure);
    gl::Uniform1f(gl::GetUniformLocation(m_progComposite, "uBloomStrength"), (m_preset == PRESET_ULTRA_RTX) ? 0.13f : 0.09f);
    gl::Uniform1f(gl::GetUniformLocation(m_progComposite, "uFlareStrength"), (m_preset == PRESET_ULTRA_RTX) ? 0.09f : 0.04f);
    gl::Uniform1f(gl::GetUniformLocation(m_progComposite, "uChromaticAberr"), chromaticAberr);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    gl::ActiveTexture(GL_TEXTURE0);
    glDepthMask(GL_TRUE);
}

void Renderer::renderUI(const std::vector<UIVertex>& uiVerts, uint32_t fontTexId) {
    if (uiVerts.empty()) return;
    gl::BindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, m_width, m_height);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    gl::BlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    gl::UseProgram(m_progUI);
    gl::Uniform2f(gl::GetUniformLocation(m_progUI, "uScreenSize"),
                  static_cast<float>(m_width), static_cast<float>(m_height));
    gl::ActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, fontTexId);
    gl::Uniform1i(gl::GetUniformLocation(m_progUI, "uFontTex"), 0);

    gl::BindVertexArray(m_uiVao);
    gl::BindBuffer(GL_ARRAY_BUFFER, m_uiVbo);
    gl::BufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(uiVerts.size() * sizeof(UIVertex)), uiVerts.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(uiVerts.size()));

    glDisable(GL_BLEND);
}

uint32_t Renderer::createFontTexture(int w, int h, const uint8_t* pixels) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return tex;
}

bool Renderer::captureFramebufferRGBA(std::vector<uint8_t>& outFlippedRGBA) {
    if (m_width <= 0 || m_height <= 0) return false;
    gl::BindFramebuffer(GL_FRAMEBUFFER, 0);
    glFinish();
    size_t rowBytes = static_cast<size_t>(m_width) * 4u;
    std::vector<uint8_t> raw(rowBytes * static_cast<size_t>(m_height));
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, m_width, m_height, GL_RGBA, GL_UNSIGNED_BYTE, raw.data());

    outFlippedRGBA.resize(raw.size());
    for (int y = 0; y < m_height; ++y) {
        const uint8_t* src = raw.data() + static_cast<size_t>(m_height - 1 - y) * rowBytes;
        uint8_t* dst = outFlippedRGBA.data() + static_cast<size_t>(y) * rowBytes;
        std::memcpy(dst, src, rowBytes);
    }
    return true;
}

} // namespace vw
