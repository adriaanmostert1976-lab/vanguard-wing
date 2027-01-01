#pragma once

#include "meshes.h"
#include "renderer.h"
#include "sim.h"
#include <cstdint>
#include <string>
#include <vector>

namespace vw {

enum MenuActionId : int {
    ACT_START_CAMPAIGN = 100,
    ACT_OPEN_SKIRMISH,
    ACT_QUIT,
    ACT_LAUNCH_MISSION,
    ACT_BACK_TO_TITLE,
    ACT_RESUME,
    ACT_RESTART,
    ACT_CYCLE_PRESET,
    ACT_TOGGLE_VSYNC,
    ACT_TOGGLE_INVERT_Y,
    ACT_TOGGLE_CAMERA,
    ACT_TOGGLE_MUSIC,
    ACT_VOL_DOWN,
    ACT_VOL_UP,
    ACT_NEXT_MISSION,
    ACT_SKIRMISH_START,
    ACT_SKIRMISH_SECTOR,
    ACT_SKIRMISH_SHIP,
    ACT_SKIRMISH_DIFF,
    ACT_SELECT_MISSION_0 = 200,
    ACT_SELECT_MISSION_1,
    ACT_SELECT_MISSION_2,
    ACT_SELECT_MISSION_3,
    ACT_SELECT_MISSION_4
};

class HUDRenderer {
public:
    void init(Renderer& renderer);
    void buildAndDraw(GameSim& sim, const MeshLibrary& meshes, Renderer& renderer,
                      const InputState& input, int width, int height);

    uint32_t getFontTexture() const { return m_fontTex; }

private:
    void buildFontTexture(Renderer& renderer);
    void addRect(float x, float y, float w, float h, const Vec4& col);
    void addRectOutline(float x, float y, float w, float h, float t, const Vec4& col);
    void addLine(float x0, float y0, float x1, float y1, float thick, const Vec4& col);
    void addCircleOutline(float cx, float cy, float r, float thick, int segs, const Vec4& col,
                          float startAngle = 0.0f, float endAngle = TWO_PI);
    void addCircleFilled(float cx, float cy, float r, int segs, const Vec4& col);
    void addTriangle(float x0, float y0, float x1, float y1, float x2, float y2, const Vec4& col);
    void addText(float x, float y, const std::string& text, float scale, const Vec4& col, bool shadow = true);
    void addTextCentered(float cx, float y, const std::string& text, float scale, const Vec4& col, bool shadow = true);
    float measureTextWidth(const std::string& text, float scale) const;
    bool addButton(GameSim& sim, const InputState& input, float x, float y, float w, float h,
                   const std::string& label, int actionId, float uiScale, bool highlight = false);

    void drawFlightHUD(GameSim& sim, const MeshLibrary& meshes, Renderer& renderer, float w, float h, float s);
    void drawTitleScreen(GameSim& sim, const InputState& input, float w, float h, float s);
    void drawBriefingScreen(GameSim& sim, const InputState& input, float w, float h, float s);
    void drawDebriefScreen(GameSim& sim, const InputState& input, float w, float h, float s);
    void drawSkirmishScreen(GameSim& sim, const InputState& input, float w, float h, float s);
    void drawPauseOverlay(GameSim& sim, const InputState& input, Renderer& renderer, float w, float h, float s);

    uint32_t m_fontTex = 0;
    std::vector<UIVertex> m_verts;
    static constexpr int FONT_CW = 8;
    static constexpr int FONT_CH = 8;
    static constexpr int ATLAS_COLS = 16;
    static constexpr int ATLAS_ROWS = 6;
};

} // namespace vw
