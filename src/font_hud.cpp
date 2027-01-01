#include "font_hud.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace vw {

namespace {

// Classic crisp 8x8 bitmap font (ASCII 32..126, 95 glyphs, MSB=leftmost pixel)
static const uint8_t FONT8X8[95][8] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, // ' '
    {0x18,0x3C,0x3C,0x18,0x18,0x00,0x18,0x00}, // '!'
    {0x66,0x66,0x24,0x00,0x00,0x00,0x00,0x00}, // '"'
    {0x6C,0x6C,0xFE,0x6C,0xFE,0x6C,0x6C,0x00}, // '#'
    {0x18,0x3E,0x60,0x3C,0x06,0x7C,0x18,0x00}, // '$'
    {0x00,0xC6,0xCC,0x18,0x30,0x66,0xC6,0x00}, // '%'
    {0x38,0x6C,0x38,0x76,0xDC,0xCC,0x76,0x00}, // '&'
    {0x18,0x18,0x30,0x00,0x00,0x00,0x00,0x00}, // '\''
    {0x0C,0x18,0x30,0x30,0x30,0x18,0x0C,0x00}, // '('
    {0x30,0x18,0x0C,0x0C,0x0C,0x18,0x30,0x00}, // ')'
    {0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00}, // '*'
    {0x00,0x18,0x18,0x7E,0x18,0x18,0x00,0x00}, // '+'
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x30}, // ','
    {0x00,0x00,0x00,0x7E,0x00,0x00,0x00,0x00}, // '-'
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00}, // '.'
    {0x06,0x0C,0x18,0x30,0x60,0xC0,0x80,0x00}, // '/'
    {0x3C,0x66,0x6E,0x76,0x66,0x66,0x3C,0x00}, // '0'
    {0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0x00}, // '1'
    {0x3C,0x66,0x06,0x1C,0x30,0x66,0x7E,0x00}, // '2'
    {0x3C,0x66,0x06,0x1C,0x06,0x66,0x3C,0x00}, // '3'
    {0x0E,0x1E,0x36,0x66,0x7F,0x06,0x0F,0x00}, // '4'
    {0x7E,0x60,0x7C,0x06,0x06,0x66,0x3C,0x00}, // '5'
    {0x1C,0x30,0x60,0x7C,0x66,0x66,0x3C,0x00}, // '6'
    {0x7E,0x66,0x06,0x0C,0x18,0x18,0x18,0x00}, // '7'
    {0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0x00}, // '8'
    {0x3C,0x66,0x66,0x3E,0x06,0x0C,0x38,0x00}, // '9'
    {0x00,0x18,0x18,0x00,0x00,0x18,0x18,0x00}, // ':'
    {0x00,0x18,0x18,0x00,0x00,0x18,0x18,0x30}, // ';'
    {0x06,0x0C,0x18,0x30,0x18,0x0C,0x06,0x00}, // '<'
    {0x00,0x00,0x7E,0x00,0x7E,0x00,0x00,0x00}, // '='
    {0x60,0x30,0x18,0x0C,0x18,0x30,0x60,0x00}, // '>'
    {0x3C,0x66,0x0C,0x18,0x18,0x00,0x18,0x00}, // '?'
    {0x3C,0x66,0x6E,0x6E,0x60,0x62,0x3C,0x00}, // '@'
    {0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0x00}, // 'A'
    {0x7C,0x66,0x66,0x7C,0x66,0x66,0x7C,0x00}, // 'B'
    {0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0x00}, // 'C'
    {0x78,0x6C,0x66,0x66,0x66,0x6C,0x78,0x00}, // 'D'
    {0x7E,0x60,0x60,0x7C,0x60,0x60,0x7E,0x00}, // 'E'
    {0x7E,0x60,0x60,0x7C,0x60,0x60,0x60,0x00}, // 'F'
    {0x3C,0x66,0x60,0x6E,0x66,0x66,0x3E,0x00}, // 'G'
    {0x66,0x66,0x66,0x7E,0x66,0x66,0x66,0x00}, // 'H'
    {0x3C,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}, // 'I'
    {0x1E,0x0C,0x0C,0x0C,0x6C,0x6C,0x38,0x00}, // 'J'
    {0x66,0x6C,0x78,0x70,0x78,0x6C,0x66,0x00}, // 'K'
    {0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0x00}, // 'L'
    {0xC6,0xEE,0xFE,0xD6,0xC6,0xC6,0xC6,0x00}, // 'M'
    {0x66,0x76,0x7E,0x7E,0x6E,0x66,0x66,0x00}, // 'N'
    {0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}, // 'O'
    {0x7C,0x66,0x66,0x7C,0x60,0x60,0x60,0x00}, // 'P'
    {0x3C,0x66,0x66,0x66,0x6E,0x3C,0x0E,0x00}, // 'Q'
    {0x7C,0x66,0x66,0x7C,0x6C,0x66,0x66,0x00}, // 'R'
    {0x3C,0x66,0x30,0x18,0x0C,0x66,0x3C,0x00}, // 'S'
    {0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0x00}, // 'T'
    {0x66,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}, // 'U'
    {0x66,0x66,0x66,0x66,0x66,0x3C,0x18,0x00}, // 'V'
    {0xC6,0xC6,0xC6,0xD6,0xFE,0xEE,0xC6,0x00}, // 'W'
    {0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0x00}, // 'X'
    {0x66,0x66,0x66,0x3C,0x18,0x18,0x18,0x00}, // 'Y'
    {0x7E,0x06,0x0C,0x18,0x30,0x60,0x7E,0x00}, // 'Z'
    {0x3C,0x30,0x30,0x30,0x30,0x30,0x3C,0x00}, // '['
    {0xC0,0x60,0x30,0x18,0x0C,0x06,0x02,0x00}, // '\\'
    {0x3C,0x0C,0x0C,0x0C,0x0C,0x0C,0x3C,0x00}, // ']'
    {0x18,0x3C,0x66,0x00,0x00,0x00,0x00,0x00}, // '^'
    {0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0x00}, // '_'
    {0x30,0x18,0x0C,0x00,0x00,0x00,0x00,0x00}, // '`'
    {0x00,0x00,0x3C,0x06,0x3E,0x66,0x3E,0x00}, // 'a'
    {0x60,0x60,0x7C,0x66,0x66,0x66,0x7C,0x00}, // 'b'
    {0x00,0x00,0x3C,0x60,0x60,0x60,0x3C,0x00}, // 'c'
    {0x06,0x06,0x3E,0x66,0x66,0x66,0x3E,0x00}, // 'd'
    {0x00,0x00,0x3C,0x66,0x7E,0x60,0x3C,0x00}, // 'e'
    {0x1C,0x30,0x7C,0x30,0x30,0x30,0x30,0x00}, // 'f'
    {0x00,0x00,0x3E,0x66,0x66,0x3E,0x06,0x3C}, // 'g'
    {0x60,0x60,0x7C,0x66,0x66,0x66,0x66,0x00}, // 'h'
    {0x18,0x00,0x38,0x18,0x18,0x18,0x3C,0x00}, // 'i'
    {0x0C,0x00,0x1C,0x0C,0x0C,0x6C,0x38,0x00}, // 'j'
    {0x60,0x60,0x66,0x6C,0x78,0x6C,0x66,0x00}, // 'k'
    {0x38,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}, // 'l'
    {0x00,0x00,0xEC,0xFE,0xD6,0xC6,0xC6,0x00}, // 'm'
    {0x00,0x00,0x7C,0x66,0x66,0x66,0x66,0x00}, // 'n'
    {0x00,0x00,0x3C,0x66,0x66,0x66,0x3C,0x00}, // 'o'
    {0x00,0x00,0x7C,0x66,0x66,0x7C,0x60,0x60}, // 'p'
    {0x00,0x00,0x3E,0x66,0x66,0x3E,0x06,0x06}, // 'q'
    {0x00,0x00,0x7C,0x66,0x60,0x60,0x60,0x00}, // 'r'
    {0x00,0x00,0x3E,0x60,0x3C,0x06,0x7C,0x00}, // 's'
    {0x30,0x30,0x7C,0x30,0x30,0x30,0x1C,0x00}, // 't'
    {0x00,0x00,0x66,0x66,0x66,0x66,0x3E,0x00}, // 'u'
    {0x00,0x00,0x66,0x66,0x66,0x3C,0x18,0x00}, // 'v'
    {0x00,0x00,0xC6,0xC6,0xD6,0xFE,0x6C,0x00}, // 'w'
    {0x00,0x00,0x66,0x3C,0x18,0x3C,0x66,0x00}, // 'x'
    {0x00,0x00,0x66,0x66,0x66,0x3E,0x06,0x3C}, // 'y'
    {0x00,0x00,0x7E,0x0C,0x18,0x30,0x7E,0x00}, // 'z'
    {0x0E,0x18,0x18,0x70,0x18,0x18,0x0E,0x00}, // '{'
    {0x18,0x18,0x18,0x00,0x18,0x18,0x18,0x00}, // '|'
    {0x70,0x18,0x18,0x0E,0x18,0x18,0x70,0x00}, // '}'
    {0x76,0xDC,0x00,0x00,0x00,0x00,0x00,0x00}, // '~'
};

static const Vec4 C_CYAN   (0.24f, 0.88f, 1.00f, 1.00f);
static const Vec4 C_AMBER  (1.00f, 0.72f, 0.18f, 1.00f);
static const Vec4 C_RED    (1.00f, 0.24f, 0.20f, 1.00f);
static const Vec4 C_GREEN  (0.26f, 1.00f, 0.48f, 1.00f);
static const Vec4 C_WHITE  (0.94f, 0.97f, 1.00f, 1.00f);
static const Vec4 C_DIM    (0.58f, 0.70f, 0.80f, 0.85f);
static const Vec4 C_PANEL  (0.02f, 0.06f, 0.12f, 0.74f);
static const Vec4 C_BORDER (0.20f, 0.72f, 0.92f, 0.62f);

static const char* missileShortName(MissileType t) {
    switch (t) {
        case MSL_HEATSEEK: return "HEATSEEKER";
        case MSL_IMAGEREC: return "IMAGE-REC";
        case MSL_TORPEDO:  return "PROTON TORP";
        default:           return "MISSILE";
    }
}

static std::string toUpper(const std::string& s) {
    std::string out = s;
    for (char& ch : out) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return out;
}

static std::vector<std::string> wrapText(const std::string& text, size_t maxChars) {
    std::vector<std::string> lines;
    std::string cur;
    size_t i = 0;
    while (i < text.size()) {
        if (text[i] == '\n') {
            lines.push_back(cur);
            cur.clear();
            ++i;
            continue;
        }
        size_t sp = text.find(' ', i);
        if (sp == std::string::npos) sp = text.size();
        std::string word = text.substr(i, sp - i);
        if (cur.empty()) cur = word;
        else if (cur.size() + 1 + word.size() <= maxChars) cur += " " + word;
        else { lines.push_back(cur); cur = word; }
        i = (sp < text.size()) ? sp + 1 : sp;
    }
    if (!cur.empty()) lines.push_back(cur);
    return lines;
}

} // namespace

void HUDRenderer::init(Renderer& renderer) {
    buildFontTexture(renderer);
}

void HUDRenderer::buildFontTexture(Renderer& renderer) {
    const int atlasW = ATLAS_COLS * FONT_CW;
    const int atlasH = ATLAS_ROWS * FONT_CH;
    std::vector<uint8_t> pixels(static_cast<size_t>(atlasW * atlasH), 0);

    for (int g = 0; g < 95; ++g) {
        int gx = (g % ATLAS_COLS) * FONT_CW;
        int gy = (g / ATLAS_COLS) * FONT_CH;
        for (int r = 0; r < FONT_CH; ++r) {
            uint8_t rowBits = FONT8X8[g][r];
            for (int c = 0; c < FONT_CW; ++c) {
                bool on = (rowBits & (0x80u >> c)) != 0;
                pixels[static_cast<size_t>((gy + r) * atlasW + (gx + c))] = on ? 255u : 0u;
            }
        }
    }
    m_fontTex = renderer.createFontTexture(atlasW, atlasH, pixels.data());
}

void HUDRenderer::addRect(float x, float y, float w, float h, const Vec4& col) {
    float x1 = x + w, y1 = y + h;
    m_verts.push_back({x,  y,  0, 0, col.x, col.y, col.z, col.w, 0.0f});
    m_verts.push_back({x1, y,  0, 0, col.x, col.y, col.z, col.w, 0.0f});
    m_verts.push_back({x1, y1, 0, 0, col.x, col.y, col.z, col.w, 0.0f});
    m_verts.push_back({x,  y,  0, 0, col.x, col.y, col.z, col.w, 0.0f});
    m_verts.push_back({x1, y1, 0, 0, col.x, col.y, col.z, col.w, 0.0f});
    m_verts.push_back({x,  y1, 0, 0, col.x, col.y, col.z, col.w, 0.0f});
}

void HUDRenderer::addRectOutline(float x, float y, float w, float h, float t, const Vec4& col) {
    addRect(x, y, w, t, col);
    addRect(x, y + h - t, w, t, col);
    addRect(x, y, t, h, col);
    addRect(x + w - t, y, t, h, col);
}

void HUDRenderer::addLine(float x0, float y0, float x1, float y1, float thick, const Vec4& col) {
    float dx = x1 - x0, dy = y1 - y0;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.01f) return;
    float nx = -dy / len * thick * 0.5f;
    float ny =  dx / len * thick * 0.5f;
    m_verts.push_back({x0 + nx, y0 + ny, 0, 0, col.x, col.y, col.z, col.w, 0.0f});
    m_verts.push_back({x1 + nx, y1 + ny, 0, 0, col.x, col.y, col.z, col.w, 0.0f});
    m_verts.push_back({x1 - nx, y1 - ny, 0, 0, col.x, col.y, col.z, col.w, 0.0f});
    m_verts.push_back({x0 + nx, y0 + ny, 0, 0, col.x, col.y, col.z, col.w, 0.0f});
    m_verts.push_back({x1 - nx, y1 - ny, 0, 0, col.x, col.y, col.z, col.w, 0.0f});
    m_verts.push_back({x0 - nx, y0 - ny, 0, 0, col.x, col.y, col.z, col.w, 0.0f});
}

void HUDRenderer::addCircleOutline(float cx, float cy, float r, float thick, int segs,
                                   const Vec4& col, float startAngle, float endAngle) {
    for (int i = 0; i < segs; ++i) {
        float a0 = lerpf(startAngle, endAngle, static_cast<float>(i) / segs);
        float a1 = lerpf(startAngle, endAngle, static_cast<float>(i + 1) / segs);
        addLine(cx + std::cos(a0) * r, cy + std::sin(a0) * r,
                cx + std::cos(a1) * r, cy + std::sin(a1) * r, thick, col);
    }
}

void HUDRenderer::addCircleFilled(float cx, float cy, float r, int segs, const Vec4& col) {
    for (int i = 0; i < segs; ++i) {
        float a0 = static_cast<float>(i) / segs * TWO_PI;
        float a1 = static_cast<float>(i + 1) / segs * TWO_PI;
        addTriangle(cx, cy, cx + std::cos(a0) * r, cy + std::sin(a0) * r,
                    cx + std::cos(a1) * r, cy + std::sin(a1) * r, col);
    }
}

void HUDRenderer::addTriangle(float x0, float y0, float x1, float y1, float x2, float y2, const Vec4& col) {
    m_verts.push_back({x0, y0, 0, 0, col.x, col.y, col.z, col.w, 0.0f});
    m_verts.push_back({x1, y1, 0, 0, col.x, col.y, col.z, col.w, 0.0f});
    m_verts.push_back({x2, y2, 0, 0, col.x, col.y, col.z, col.w, 0.0f});
}

static float snapFontScale(float scale) {
    if (scale < 1.45f) return 1.0f;
    return std::round(scale);
}

float HUDRenderer::measureTextWidth(const std::string& text, float scale) const {
    float sc = snapFontScale(scale);
    return static_cast<float>(text.size()) * (FONT_CW * sc);
}

void HUDRenderer::addText(float x, float y, const std::string& text, float scale, const Vec4& col, bool shadow) {
    const float sc = snapFontScale(scale);
    const float px = std::floor(x);
    const float py = std::floor(y);
    const float atlasW = static_cast<float>(ATLAS_COLS * FONT_CW);
    const float atlasH = static_cast<float>(ATLAS_ROWS * FONT_CH);
    const float adv = FONT_CW * sc;
    const float gh = FONT_CH * sc;

    auto emitPass = [&](float ox, float oy, const Vec4& c) {
        float cx = px + std::floor(ox);
        for (char ch : text) {
            int idx = static_cast<int>(ch) - 32;
            if (idx >= 0 && idx < 95 && ch != ' ') {
                float u0 = static_cast<float>((idx % ATLAS_COLS) * FONT_CW) / atlasW;
                float v0 = static_cast<float>((idx / ATLAS_COLS) * FONT_CH) / atlasH;
                float u1 = u0 + static_cast<float>(FONT_CW) / atlasW;
                float v1 = v0 + static_cast<float>(FONT_CH) / atlasH;
                float x0 = cx, y0 = py + std::floor(oy), x1 = cx + adv, y1 = y0 + gh;
                m_verts.push_back({x0, y0, u0, v0, c.x, c.y, c.z, c.w, 1.0f});
                m_verts.push_back({x1, y0, u1, v0, c.x, c.y, c.z, c.w, 1.0f});
                m_verts.push_back({x1, y1, u1, v1, c.x, c.y, c.z, c.w, 1.0f});
                m_verts.push_back({x0, y0, u0, v0, c.x, c.y, c.z, c.w, 1.0f});
                m_verts.push_back({x1, y1, u1, v1, c.x, c.y, c.z, c.w, 1.0f});
                m_verts.push_back({x0, y1, u0, v1, c.x, c.y, c.z, c.w, 1.0f});
            }
            cx += adv;
        }
    };
    if (shadow) emitPass(std::max(1.0f, scale * 0.6f), std::max(1.0f, scale * 0.6f), Vec4(0, 0, 0, col.w * 0.78f));
    emitPass(0.0f, 0.0f, col);
}

void HUDRenderer::addTextCentered(float cx, float y, const std::string& text, float scale, const Vec4& col, bool shadow) {
    addText(cx - measureTextWidth(text, scale) * 0.5f, y, text, scale, col, shadow);
}

bool HUDRenderer::addButton(GameSim& sim, const InputState& input, float x, float y, float w, float h,
                            const std::string& label, int actionId, float uiScale, bool highlight) {
    sim.activeButtons.push_back({x, y, w, h, label, actionId});
    bool hovered = (input.mouseX >= x && input.mouseX <= x + w &&
                    input.mouseY >= y && input.mouseY <= y + h);
    Vec4 bg = hovered ? Vec4(0.10f, 0.42f, 0.62f, 0.90f)
            : (highlight ? Vec4(0.08f, 0.30f, 0.48f, 0.86f) : Vec4(0.03f, 0.10f, 0.18f, 0.80f));
    Vec4 bd = hovered ? C_AMBER : (highlight ? C_CYAN : C_BORDER);
    addRect(x, y, w, h, bg);
    addRect(x, y, 4.0f * uiScale, h, bd);
    addRectOutline(x, y, w, h, 1.5f * uiScale, bd);
    float ts = 1.65f * uiScale;
    addTextCentered(x + w * 0.5f, y + (h - FONT_CH * ts) * 0.5f, label, ts, hovered ? C_WHITE : (highlight ? C_CYAN : C_WHITE));
    return hovered && input.mouseLeftPressed;
}

void HUDRenderer::buildAndDraw(GameSim& sim, const MeshLibrary& meshes, Renderer& renderer,
                               const InputState& input, int width, int height) {
    m_verts.clear();
    m_verts.reserve(16384);
    sim.activeButtons.clear();

    float w = static_cast<float>(width);
    float h = static_cast<float>(height);
    float s = clampf(h / 900.0f, 0.80f, 2.40f);

    switch (sim.mode) {
        case MODE_TITLE:
            drawTitleScreen(sim, input, w, h, s);
            break;
        case MODE_BRIEFING:
            drawBriefingScreen(sim, input, w, h, s);
            break;
        case MODE_PLAYING:
            drawFlightHUD(sim, meshes, renderer, w, h, s);
            break;
        case MODE_PAUSED:
            drawFlightHUD(sim, meshes, renderer, w, h, s);
            drawPauseOverlay(sim, input, renderer, w, h, s);
            break;
        case MODE_DEBRIEF:
            drawDebriefScreen(sim, input, w, h, s);
            break;
        case MODE_SKIRMISH_SETUP:
            drawSkirmishScreen(sim, input, w, h, s);
            break;
        default:
            break;
    }

    renderer.renderUI(m_verts, m_fontTex);
}

void HUDRenderer::drawFlightHUD(GameSim& sim, const MeshLibrary& meshes, Renderer& renderer,
                                float w, float h, float s) {
    const ShipEntity* player = sim.getPlayer();
    if (!player) return;

    float cx = w * 0.5f;
    float cy = h * 0.5f;

    // 1. Center Boresight Crosshair & Virtual Mouse-Yoke Pip
    addLine(cx - 20*s, cy, cx - 7*s, cy, 1.6f*s, C_CYAN);
    addLine(cx + 7*s,  cy, cx + 20*s, cy, 1.6f*s, C_CYAN);
    addLine(cx, cy - 16*s, cx, cy - 6*s, 1.6f*s, C_CYAN);
    addLine(cx, cy + 6*s,  cx, cy + 16*s, 1.6f*s, C_CYAN);
    addCircleOutline(cx, cy, 3.0f*s, 1.4f*s, 10, C_WHITE);

    // Horizon / bank ladder ticks subtly flanking crosshair
    Vec3 pUp = player->rot.up();
    float rollAng = std::atan2(pUp.x, pUp.y);
    float rx = std::cos(rollAng), ry = std::sin(rollAng);
    addLine(cx + rx * 95*s, cy + ry * 95*s, cx + rx * 115*s, cy + ry * 115*s, 1.4f*s, Vec4(0.24f, 0.88f, 1.0f, 0.35f));
    addLine(cx - rx * 95*s, cy - ry * 95*s, cx - rx * 115*s, cy - ry * 115*s, 1.4f*s, Vec4(0.24f, 0.88f, 1.0f, 0.35f));

    // Hit confirmation X marker
    if (sim.hitMarkerTimer > 0.0f) {
        Vec4 hc(1.0f, 0.86f, 0.20f, clampf(sim.hitMarkerTimer * 4.5f, 0.0f, 1.0f));
        float d0 = 9*s, d1 = 22*s;
        addLine(cx - d1, cy - d1, cx - d0, cy - d0, 2.2f*s, hc);
        addLine(cx + d1, cy - d1, cx + d0, cy - d0, 2.2f*s, hc);
        addLine(cx - d1, cy + d1, cx - d0, cy + d0, 2.2f*s, hc);
        addLine(cx + d1, cy + d1, cx + d0, cy + d0, 2.2f*s, hc);
    }

    // 2. Target Bracket + Predictive Lead Indicator + Missile Lock Diamond
    const ShipEntity* target = sim.findShip(sim.lockedTargetId);
    if (target && target->alive) {
        bool inFront = false;
        Vec3 ndc = projectToCameraSpace(target->pos, sim.lastView, sim.lastProj, inFront);
        float sx = (ndc.x * 0.5f + 0.5f) * w;
        float sy = (1.0f - (ndc.y * 0.5f + 0.5f)) * h;
        Vec4 tCol = (target->faction == FACTION_KRELL) ? C_RED : C_CYAN;
        float tDist = dist(player->pos, target->pos);

        if (inFront && sx >= 16 && sx <= w - 16 && sy >= 16 && sy <= h - 16) {
            float br = clampf((getShipStats(target->shipClass).collisionRadius * 620.0f) / std::max(tDist, 40.0f), 18.0f, 78.0f) * s;
            float corner = br * 0.36f;
            float tk = 2.0f * s;
            // Corner brackets
            addLine(sx - br, sy - br, sx - br + corner, sy - br, tk, tCol);
            addLine(sx - br, sy - br, sx - br, sy - br + corner, tk, tCol);
            addLine(sx + br, sy - br, sx + br - corner, sy - br, tk, tCol);
            addLine(sx + br, sy - br, sx + br, sy - br + corner, tk, tCol);
            addLine(sx - br, sy + br, sx - br + corner, sy + br, tk, tCol);
            addLine(sx - br, sy + br, sx - br, sy + br - corner, tk, tCol);
            addLine(sx + br, sy + br, sx + br - corner, sy + br, tk, tCol);
            addLine(sx + br, sy + br, sx + br, sy + br - corner, tk, tCol);

            char distBuf[64];
            std::snprintf(distBuf, sizeof(distBuf), "%s %dm", target->callsign.c_str(), static_cast<int>(tDist));
            addTextCentered(sx, sy + br + 5*s, distBuf, 1.05f*s, tCol);

            // Mini target hull bar above bracket
            float barW = br * 1.6f;
            float hFrac = clampf(target->hull / std::max(1.0f, target->maxHull), 0.0f, 1.0f);
            addRect(sx - barW * 0.5f, sy - br - 9*s, barW, 4*s, Vec4(0, 0, 0, 0.55f));
            addRect(sx - barW * 0.5f, sy - br - 9*s, barW * hFrac, 4*s, tCol);

            // Shield generator markers on capital ships
            if (getShipStats(target->shipClass).isCapital) {
                for (const auto& ss : target->subsystems) {
                    if (!ss.alive || !ss.isShieldGen) continue;
                    Vec3 wp = target->pos + target->rot.rotate(ss.localOffset);
                    bool sIn = false;
                    Vec3 sNdc = projectToCameraSpace(wp, sim.lastView, sim.lastProj, sIn);
                    if (sIn) {
                        float gx = (sNdc.x * 0.5f + 0.5f) * w;
                        float gy = (1.0f - (sNdc.y * 0.5f + 0.5f)) * h;
                        addCircleOutline(gx, gy, 8*s, 1.6f*s, 6, C_CYAN);
                        addTextCentered(gx, gy - 16*s, "SHD", 0.85f*s, C_CYAN);
                    }
                }
            }

            // Missile lock diamond
            if (target->faction == FACTION_KRELL && sim.lockProgress > 0.05f) {
                float lr = lerpf(br * 2.2f, br * 1.15f, sim.lockProgress);
                Vec4 lCol = sim.missileLocked ? C_RED : C_AMBER;
                if (!sim.missileLocked || std::fmod(sim.simTime * 8.0f, 1.0f) > 0.3f) {
                    addLine(sx, sy - lr, sx + lr, sy, 2.0f*s, lCol);
                    addLine(sx + lr, sy, sx, sy + lr, 2.0f*s, lCol);
                    addLine(sx, sy + lr, sx - lr, sy, 2.0f*s, lCol);
                    addLine(sx - lr, sy, sx, sy - lr, 2.0f*s, lCol);
                    if (sim.missileLocked) {
                        addTextCentered(sx, sy - lr - 14*s, "LOCK!", 1.25f*s, C_RED);
                    }
                }
            }
        } else {
            // Off-screen edge directional arrow
            float dx = sx - cx, dy = sy - cy;
            if (!inFront) { dx = -dx; dy = -dy; }
            float ang = std::atan2(dy, dx);
            float er = std::min(w, h) * 0.38f;
            float ax = cx + std::cos(ang) * er;
            float ay = cy + std::sin(ang) * er;
            float cA = std::cos(ang), sA = std::sin(ang);
            addTriangle(ax + cA*14*s, ay + sA*14*s,
                        ax - cA*8*s - sA*9*s, ay - sA*8*s + cA*9*s,
                        ax - cA*8*s + sA*9*s, ay - sA*8*s - cA*9*s, tCol);
        }

        // Predictive Lead Pip (for hostile targets in range)
        if (target->faction == FACTION_KRELL && tDist < 2600.0f) {
            bool valid = false;
            float pSpd = getShipStats(player->shipClass).gunSpeed;
            Vec3 leadW = computeLeadPoint(player->pos, player->vel, target->pos, target->vel, pSpd, &valid);
            if (valid) {
                bool lIn = false;
                Vec3 lNdc = projectToCameraSpace(leadW, sim.lastView, sim.lastProj, lIn);
                if (lIn) {
                    float lx = (lNdc.x * 0.5f + 0.5f) * w;
                    float ly = (1.0f - (lNdc.y * 0.5f + 0.5f)) * h;
                    bool onTarget = (std::hypot(lx - cx, ly - cy) < 28.0f * s);
                    Vec4 pCol = onTarget ? C_GREEN : Vec4(0.95f, 0.90f, 0.25f, 0.92f);
                    if (inFront) addLine(sx, sy, lx, ly, 1.0f*s, Vec4(pCol.x, pCol.y, pCol.z, 0.35f));
                    addCircleOutline(lx, ly, 11*s, 1.8f*s, 12, pCol);
                    addCircleOutline(lx, ly, 2.5f*s, 1.4f*s, 6, pCol);
                    if (onTarget) addTextCentered(lx, ly + 15*s, "FIRE", 0.95f*s, C_GREEN);
                }
            }
        }
    }

    // 3. Top-Left Mission Objective Panel
    float pad = 16.0f * s;
    float objW = std::max(310.0f * s, 284.0f), objH = 66.0f * s;
    addRect(pad, pad, objW, objH, C_PANEL);
    addRectOutline(pad, pad, objW, objH, 1.3f*s, C_BORDER);
    addRect(pad, pad, 4*s, objH, C_CYAN);
    if (sim.isSkirmish) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "SKIRMISH WAVE %d", sim.skirmishWave);
        addText(pad + 12*s, pad + 8*s, buf, 1.35f*s, C_AMBER);
        std::snprintf(buf, sizeof(buf), "HOSTILES: %d   SCORE: %d", sim.countActiveHostiles(), sim.skirmishScore);
        addText(pad + 12*s, pad + 29*s, buf, 1.15f*s, C_WHITE);
        addText(pad + 12*s, pad + 47*s, sim.activeSector.name, 1.0f*s, C_DIM);
    } else {
        char navBuf[96];
        std::snprintf(navBuf, sizeof(navBuf), "%s  [NAV %d/%d]",
                      sim.activeMission.title.c_str(), sim.currentNavIdx + 1,
                      static_cast<int>(sim.activeMission.navPoints.size()));
        addText(pad + 12*s, pad + 8*s, navBuf, 1.25f*s, C_AMBER);
        std::string objText = (sim.currentNavIdx < static_cast<int>(sim.activeMission.navPoints.size()))
            ? sim.activeMission.navPoints[sim.currentNavIdx].objectiveText : sim.activeMission.primaryObjective;
        if (objText.size() > 32) objText = objText.substr(0, 32);
        addText(pad + 12*s, pad + 28*s, toUpper(objText), 1.02f*s, C_WHITE);
        char hBuf[64];
        std::snprintf(hBuf, sizeof(hBuf), "HOSTILES: %d   ORDER: %s", sim.countActiveHostiles(), wingmanOrderLabel(sim.squadOrder));
        addText(pad + 12*s, pad + 46*s, hBuf, 0.96f*s, C_CYAN);
    }

    // 4. Top-Right Wingmen & GPU/FPS Telemetry Panel
    float trW = std::max(310.0f * s, 284.0f), trH = 66.0f * s;
    float trX = w - pad - trW;
    addRect(trX, pad, trW, trH, C_PANEL);
    addRectOutline(trX, pad, trW, trH, 1.3f*s, C_BORDER);
    std::string gpuShort = renderer.getGPUName();
    if (gpuShort.size() > 26) gpuShort = gpuShort.substr(0, 26);
    addText(trX + 10*s, pad + 8*s, gpuShort, 0.95f*s, C_CYAN);
    char fpsBuf[64];
    std::snprintf(fpsBuf, sizeof(fpsBuf), "%d FPS  |  %s  [F5]", static_cast<int>(sim.fpsSmoothed + 0.5f),
                  presetName(renderer.getPreset()));
    addText(trX + 10*s, pad + 25*s, fpsBuf, 1.02f*s, C_AMBER);
    // Wingman readout
    int wy = 0;
    for (const auto& sh : sim.ships) {
        if (!sh.isWingman) continue;
        float hpPct = sh.alive ? (sh.hull / std::max(1.0f, sh.maxHull) * 100.0f) : 0.0f;
        char wBuf[64];
        if (sh.alive) std::snprintf(wBuf, sizeof(wBuf), "%s %d%%", sh.callsign.c_str(), static_cast<int>(hpPct));
        else std::snprintf(wBuf, sizeof(wBuf), "%s LOST", sh.callsign.c_str());
        addText(trX + 10*s + wy * 136.0f * s, pad + 44*s, wBuf, 0.96f*s, sh.alive ? C_GREEN : C_RED);
        wy++;
        if (wy >= 2) break;
    }
    if (wy == 0) addText(trX + 10*s, pad + 44*s, "SOLO FLIGHT  [TAB] AB  [N] NAV", 0.92f*s, C_DIM);

    // 5. Top-Center Active Radio Comms Box
    if (!sim.radioQueue.empty()) {
        const auto& rm = sim.radioQueue.front();
        float rw = std::max(490.0f * s, 476.0f), rh = 64.0f * s;
        float rx = cx - rw * 0.5f, ry = pad;
        addRect(rx, ry, rw, rh, Vec4(0.02f, 0.05f, 0.11f, 0.86f));
        Vec4 rc(rm.color.x, rm.color.y, rm.color.z, 1.0f);
        addRectOutline(rx, ry, rw, rh, 1.5f*s, rc);
        addRect(rx, ry, 5*s, rh, rc);
        for (int i = 0; i < 6; ++i) {
            float bh = (4.0f + 10.0f * std::fabs(std::sin(sim.simTime * 15.0f + i * 1.1f))) * s;
            addRect(rx + 14*s + i * 5*s, ry + 11*s + (14*s - bh) * 0.5f, 3*s, bh, rc);
        }
        addText(rx + 50*s, ry + 9*s, rm.speaker, 1.22f*s, rc);
        auto wrapped = wrapText(rm.text, 54);
        for (size_t i = 0; i < wrapped.size() && i < 2; ++i) {
            addText(rx + 16*s, ry + 28*s + static_cast<float>(i) * 15*s, wrapped[i], 0.96f*s, C_WHITE);
        }
    }

    // 6. Center Warning Banners
    float warnY = h * 0.16f;
    if (sim.incomingMissileAlert && std::fmod(sim.simTime * 5.0f, 1.0f) > 0.25f) {
        addRect(cx - 180*s, warnY, 360*s, 26*s, Vec4(0.65f, 0.05f, 0.05f, 0.85f));
        addRectOutline(cx - 180*s, warnY, 360*s, 26*s, 1.5f*s, C_RED);
        addTextCentered(cx, warnY + 7*s, "INCOMING MISSILE! PRESS [C] DECOY", 1.2f*s, C_WHITE);
        warnY += 32*s;
    }
    if (sim.launchSequenceTimer > 0.0f) {
        addRect(cx - 170*s, warnY, 340*s, 24*s, Vec4(0.05f, 0.22f, 0.34f, 0.82f));
        addTextCentered(cx, warnY + 6*s, "CATAPULT LAUNCH - TCS SOVEREIGN", 1.15f*s, C_CYAN);
    } else if (sim.warpTimer > 0.0f) {
        addRect(cx - 160*s, warnY, 320*s, 24*s, Vec4(0.05f, 0.26f, 0.38f, 0.85f));
        addTextCentered(cx, warnY + 6*s, "AUTO-NAV JUMP ENGAGED", 1.2f*s, C_CYAN);
    } else if (!sim.isSkirmish && sim.checkCurrentNavCleared() &&
               sim.currentNavIdx + 1 < static_cast<int>(sim.activeMission.navPoints.size())) {
        addRect(cx - 190*s, warnY, 380*s, 26*s, Vec4(0.06f, 0.26f, 0.16f, 0.86f));
        addRectOutline(cx - 190*s, warnY, 380*s, 26*s, 1.5f*s, C_GREEN);
        addTextCentered(cx, warnY + 7*s, "NAV CLEAR - PRESS [N] TO JUMP", 1.22f*s, C_GREEN);
    }

    // 7. Bottom-Left MFD: SHIP STATUS
    float mfdH = std::max(166.0f * s, 154.0f);
    float mfdY = h - pad - mfdH;
    float blW = std::max(286.0f * s, 286.0f);
    float blX = pad;
    addRect(blX, mfdY, blW, mfdH, C_PANEL);
    addRectOutline(blX, mfdY, blW, mfdH, 1.5f*s, C_BORDER);
    addRect(blX, mfdY, blW, 20*s, Vec4(0.05f, 0.18f, 0.28f, 0.90f));
    addText(blX + 10*s, mfdY + 5*s, "SHIP STATUS  //  " + std::string(getShipStats(player->shipClass).shortCode), 1.05f*s, C_CYAN);

    // Fore & Aft Shield arcs
    float shCX = blX + 52.0f, shCY = mfdY + mfdH * 0.45f, shR = std::max(30.0f * s, 28.0f);
    float forePct = clampf(player->shieldFore / std::max(1.0f, player->maxShieldFore), 0.0f, 1.0f);
    float aftPct  = clampf(player->shieldAft  / std::max(1.0f, player->maxShieldAft), 0.0f, 1.0f);
    Vec4 foreCol = (forePct > 0.5f) ? C_CYAN : ((forePct > 0.25f) ? C_AMBER : C_RED);
    Vec4 aftCol  = (aftPct  > 0.5f) ? C_CYAN : ((aftPct  > 0.25f) ? C_AMBER : C_RED);
    addCircleOutline(shCX, shCY, shR, 5.5f*s, 14, foreCol, -PI * 0.85f, -PI * 0.15f);
    addCircleOutline(shCX, shCY, shR, 5.5f*s, 14, aftCol,   PI * 0.15f,  PI * 0.85f);
    addTriangle(shCX, shCY - 12*s, shCX - 9*s, shCY + 10*s, shCX + 9*s, shCY + 10*s, Vec4(0.4f, 0.88f, 1.0f, 0.85f));
    char fb[16], ab[16];
    std::snprintf(fb, sizeof(fb), "F:%d", static_cast<int>(forePct * 100));
    std::snprintf(ab, sizeof(ab), "A:%d", static_cast<int>(aftPct * 100));
    addTextCentered(shCX, shCY - shR - 12.0f, fb, 0.90f*s, foreCol);
    addTextCentered(shCX, shCY + shR + 3.0f, ab, 0.90f*s, aftCol);

    // Status bars
    float lblGap = std::max(44.0f * s, 40.0f);
    auto drawBar = [&](float bx, float by, float bw, float frac, const char* lbl, const Vec4& col) {
        addText(bx, by, lbl, 0.92f*s, C_DIM);
        addRect(bx + lblGap, by, bw, 10*s, Vec4(0.08f, 0.12f, 0.18f, 0.90f));
        addRect(bx + lblGap, by, bw * clampf(frac, 0.0f, 1.0f), 10*s, col);
        addRectOutline(bx + lblGap, by, bw, 10*s, 1.0f*s, Vec4(0.3f, 0.6f, 0.7f, 0.45f));
    };
    float hullPct = player->hull / std::max(1.0f, player->maxHull);
    float engPct  = player->weaponEnergy / std::max(1.0f, getShipStats(player->shipClass).weaponEnergyMax);
    float abPct   = player->afterburnerFuel / std::max(1.0f, getShipStats(player->shipClass).afterburnerMax);
    float spdNow  = player->vel.length();
    float barBaseX = blX + 104.0f;
    float barLen = blW - (barBaseX - blX) - lblGap - 12.0f;
    drawBar(barBaseX, mfdY + 28.0f, barLen, hullPct, "HULL", (hullPct > 0.35f) ? C_GREEN : C_RED);
    drawBar(barBaseX, mfdY + 44.0f, barLen, engPct,  "WPN ", C_AMBER);
    drawBar(barBaseX, mfdY + 60.0f, barLen, abPct,   "BURN", C_CYAN);
    drawBar(barBaseX, mfdY + 76.0f, barLen, player->throttle, "THR ", player->afterburner ? C_AMBER : C_WHITE);

    char spBuf[64];
    std::snprintf(spBuf, sizeof(spBuf), "SPD %3d m/s  DEC:%d", static_cast<int>(spdNow), sim.decoyAmmo);
    addText(barBaseX, mfdY + 95.0f, spBuf, 0.94f*s, C_WHITE);
    char wBuf[64];
    std::snprintf(wBuf, sizeof(wBuf), "%s  %s:%d",
                  player->quadGuns ? "QUAD" : "DUAL",
                  missileShortName(sim.selectedMissile), sim.missileAmmo[sim.selectedMissile]);
    addText(blX + 10.0f, mfdY + mfdH - 41.0f, wBuf, 0.96f*s, C_AMBER);

    // Power preset pills
    const char* pLabels[4] = {"1:WPN", "2:SHD", "3:ENG", "4:BAL"};
    PowerPreset pOrder[4] = {PWR_WEAPONS, PWR_SHIELDS, PWR_ENGINES, PWR_BALANCED};
    float pillW = (blW - 20.0f - 15.0f) * 0.25f;
    for (int i = 0; i < 4; ++i) {
        bool act = (sim.powerPreset == pOrder[i]);
        float px = blX + 10.0f + i * (pillW + 5.0f);
        float py = mfdY + mfdH - 25.0f;
        addRect(px, py, pillW, 18.0f, act ? Vec4(0.14f, 0.48f, 0.65f, 0.92f) : Vec4(0.05f, 0.08f, 0.14f, 0.85f));
        addRectOutline(px, py, pillW, 18.0f, 1.0f, act ? C_CYAN : Vec4(0.3f, 0.5f, 0.6f, 0.4f));
        addTextCentered(px + pillW * 0.5f, py + 5.0f, pLabels[i], 0.88f*s, act ? C_WHITE : C_DIM);
    }

    // 8. Bottom-Center Holographic 3D Radar Scope (elevated above bottom key hint strip!)
    float radR = 66.0f * s;
    float radX = cx;
    float radY = h - pad - radR - 22.0f;
    addCircleFilled(radX, radY, radR, 32, Vec4(0.01f, 0.05f, 0.09f, 0.82f));
    addCircleOutline(radX, radY, radR, 1.8f*s, 36, C_BORDER);
    addCircleOutline(radX, radY, radR * 0.55f, 1.0f*s, 28, Vec4(0.18f, 0.60f, 0.78f, 0.32f));
    addLine(radX - radR, radY, radX + radR, radY, 1.0f*s, Vec4(0.18f, 0.60f, 0.78f, 0.25f));
    addLine(radX, radY - radR, radX, radY + radR, 1.0f*s, Vec4(0.18f, 0.60f, 0.78f, 0.25f));
    addTextCentered(radX, radY - radR - 14.0f, "3D RADAR [3.5 KM]", 0.90f*s, C_CYAN);

    Quat invP = player->rot.conjugate();
    const float radarRange = 3500.0f;
    for (const auto& sh : sim.ships) {
        if (!sh.alive || sh.isPlayer) continue;
        Vec3 rel = invP.rotate(sh.pos - player->pos);
        float rx = clampf(rel.x / radarRange, -0.92f, 0.92f);
        float rz = clampf(rel.z / radarRange, -0.92f, 0.92f);
        float ry = clampf(rel.y / radarRange, -0.35f, 0.35f);
        float mag = std::hypot(rx, rz);
        if (mag > 0.90f) { rx *= 0.90f / mag; rz *= 0.90f / mag; }
        float bx = radX + rx * radR;
        float by = radY + rz * radR * 0.72f;
        float stalkY = by - ry * radR * 0.65f;
        Vec4 col = (sh.faction == FACTION_KRELL) ? C_RED : (sh.isWingman ? C_GREEN : C_CYAN);
        float dotR = getShipStats(sh.shipClass).isCapital ? 5.0f * s : 3.0f * s;
        addLine(bx, by, bx, stalkY, 1.1f*s, Vec4(col.x, col.y, col.z, 0.65f));
        addCircleFilled(bx, stalkY, dotR, 8, col);
        if (sh.id == sim.lockedTargetId) {
            addRectOutline(bx - 6.5f*s, stalkY - 6.5f*s, 13*s, 13*s, 1.3f*s, C_WHITE);
        }
    }
    for (const auto& pr : sim.projectiles) {
        if (!pr.isMissile || pr.faction != FACTION_KRELL) continue;
        Vec3 rel = invP.rotate(pr.pos - player->pos);
        float bx = radX + clampf(rel.x / radarRange, -0.9f, 0.9f) * radR;
        float by = radY + clampf(rel.z / radarRange, -0.9f, 0.9f) * radR * 0.72f;
        addCircleFilled(bx, by, 2.5f*s, 6, C_AMBER);
    }

    // 9. Bottom-Right MFD: TARGET TELEMETRY with live rotating 3D wireframe hologram!
    float brW = std::max(286.0f * s, 286.0f);
    float brX = w - pad - brW;
    addRect(brX, mfdY, brW, mfdH, C_PANEL);
    addRectOutline(brX, mfdY, brW, mfdH, 1.5f*s, C_BORDER);
    addRect(brX, mfdY, brW, 20*s, Vec4(0.05f, 0.18f, 0.28f, 0.90f));
    addText(brX + 10*s, mfdY + 5*s, "TARGET TELEMETRY  [T]", 1.05f*s, C_CYAN);

    if (target && target->alive) {
        const ShipStats& st = getShipStats(target->shipClass);
        Vec4 tCol = (target->faction == FACTION_KRELL) ? C_RED : C_CYAN;
        const MeshData& md = meshes.get(st.mesh);
        float holoCX = brX + 58.0f, holoCY = mfdY + mfdH * 0.55f, holoScale = 44.0f * s / std::max(1.0f, md.boundRadius);
        Quat holoRot = Quat::fromAxisAngle(Vec3(0.18f, 1.0f, 0.0f), sim.simTime * 0.75f) *
                       Quat::fromAxisAngle(Vec3(1.0f, 0.0f, 0.0f), 0.35f);
        Vec4 wireCol(tCol.x, tCol.y, tCol.z, 0.88f);
        int step = (md.wireframe.size() > 140) ? static_cast<int>(md.wireframe.size() / 120) : 1;
        for (size_t i = 0; i < md.wireframe.size(); i += static_cast<size_t>(step)) {
            Vec3 a = holoRot.rotate(md.wireframe[i].a) * holoScale;
            Vec3 b = holoRot.rotate(md.wireframe[i].b) * holoScale;
            addLine(holoCX + a.x, holoCY - a.y, holoCX + b.x, holoCY - b.y, 1.0f*s, wireCol);
        }

        float tx = brX + 114.0f;
        addText(tx, mfdY + 28.0f, target->callsign, 1.12f*s, tCol);
        addText(tx, mfdY + 42.0f, st.name, 0.88f*s, C_DIM);
        char buf[64];
        std::snprintf(buf, sizeof(buf), "DST: %d m", static_cast<int>(dist(player->pos, target->pos)));
        addText(tx, mfdY + 60.0f, buf, 0.96f*s, C_WHITE);
        std::snprintf(buf, sizeof(buf), "SPD: %d m/s", static_cast<int>(target->vel.length()));
        addText(tx, mfdY + 75.0f, buf, 0.96f*s, C_WHITE);

        float tSH = (target->shieldFore + target->shieldAft) / std::max(1.0f, target->maxShieldFore + target->maxShieldAft);
        float tHL = target->hull / std::max(1.0f, target->maxHull);
        float tBarLen = brW - (tx - brX) - lblGap - 12.0f;
        drawBar(tx, mfdY + 95.0f, tBarLen, tSH, "SHD", C_CYAN);
        drawBar(tx, mfdY + 111.0f, tBarLen, tHL, "HUL", tCol);
        if (st.isCapital) {
            std::snprintf(buf, sizeof(buf), "SHIELD GENS: %d", sim.countAliveShieldGens(*target));
            addText(tx, mfdY + 130.0f, buf, 0.92f*s, C_AMBER);
        } else {
            addText(tx, mfdY + 130.0f, target->isAce ? "ACE PILOT" : (target->faction == FACTION_KRELL ? "HOSTILE" : "FRIENDLY"), 0.92f*s, tCol);
        }
    } else {
        addTextCentered(brX + brW * 0.5f, mfdY + 80*s, "NO TARGET LOCK", 1.1f*s, C_DIM);
        addTextCentered(brX + brW * 0.5f, mfdY + 102*s, "PRESS [T] OR [R]", 0.95f*s, C_CYAN);
    }

    // Clean bottom-edge key hint strip well below the circular radar scope!
    float hintW = std::max(648.0f, 650.0f * s);
    addRect(cx - hintW * 0.5f, h - 22.0f, hintW, 18.0f, Vec4(0.01f, 0.04f, 0.08f, 0.78f));
    addTextCentered(cx, h - 17.0f,
                    "[LMB] FIRE  [RMB] MSL  [TAB] AB  [G] QUAD  [C] DECOY  [F1-F4] WING  [ESC] PAUSE",
                    0.82f*s, Vec4(0.78f, 0.88f, 0.96f, 0.92f), true);
}

void HUDRenderer::drawTitleScreen(GameSim& sim, const InputState& input, float w, float h, float s) {
    float cx = w * 0.5f;
    // Left-anchored sleek military-glass title overlay leaving live 3D carrier flyby wide open!
    float px = 64.0f * s, py = h * 0.17f, pw = 420.0f * s;
    addRect(px - 18*s, py - 24*s, pw + 36*s, 455.0f * s, Vec4(0.01f, 0.04f, 0.09f, 0.72f));
    addRect(px - 18*s, py - 24*s, 5*s, 455.0f * s, C_AMBER);
    addRectOutline(px - 18*s, py - 24*s, pw + 36*s, 455.0f * s, 1.4f*s, C_BORDER);

    addText(px, py, "CONFEDERATION FLEET COMMAND", 1.12f*s, C_CYAN);
    addText(px, py + 24*s, "VANGUARD", 4.6f*s, C_WHITE);
    addText(px, py + 68*s, "WING", 4.6f*s, C_AMBER);
    addRect(px, py + 114*s, pw, 2.5f*s, C_CYAN);
    addText(px, py + 126*s, "VEGA SECTOR SPACE COMBAT SIMULATOR", 1.12f*s, C_DIM);
    addText(px, py + 146*s, "BESPOKE C++20 / OPENGL 4.6 RTX EDITION", 0.95f*s, C_CYAN);

    float by = py + 190*s, bh = 46*s, gap = 14*s;
    if (addButton(sim, input, px, by, pw, bh, "LAUNCH CAMPAIGN (5 MISSIONS)", ACT_START_CAMPAIGN, s, true)) {}
    by += bh + gap;
    if (addButton(sim, input, px, by, pw, bh, "INSTANT SKIRMISH", ACT_OPEN_SKIRMISH, s)) {}
    by += bh + gap;
    if (addButton(sim, input, px, by, pw, bh, "QUIT TO DESKTOP", ACT_QUIT, s)) {}

    by += bh + 22*s;
    addText(px, by, "MOUSE-YOKE + WASD + XBOX GAMEPAD READY", 0.92f*s, C_DIM);
    char profBuf[96];
    std::snprintf(profBuf, sizeof(profBuf), "BEST SKIRMISH: %d (WAVE %d)   KILLS: %d",
                  sim.profile.bestSkirmishScore, sim.profile.bestSkirmishWave, sim.profile.totalKills);
    addText(px, by + 20*s, profBuf, 0.95f*s, C_AMBER);
    (void)cx;
}

void HUDRenderer::drawBriefingScreen(GameSim& sim, const InputState& input, float w, float h, float s) {
    float cx = w * 0.5f;
    float pad = 42.0f * s;
    addRect(pad, pad, w - pad * 2.0f, h - pad * 2.0f, Vec4(0.01f, 0.04f, 0.09f, 0.84f));
    addRectOutline(pad, pad, w - pad * 2.0f, h - pad * 2.0f, 1.8f*s, C_CYAN);
    addRect(pad, pad, w - pad * 2.0f, 44*s, Vec4(0.04f, 0.16f, 0.26f, 0.92f));

    addText(pad + 20*s, pad + 13*s, "TCS SOVEREIGN  //  READY ROOM MISSION BRIEFING", 1.55f*s, C_AMBER);
    addText(w - pad - 220*s, pad + 15*s, "PILOT: LT. VANGUARD", 1.15f*s, C_CYAN);

    // Mission selector tabs
    const auto& missions = getCampaignMissions();
    float tabY = pad + 60*s;
    float tabW = (w - pad * 2.0f - 40*s - 4 * 10*s) / 5.0f;
    for (int i = 0; i < 5; ++i) {
        char tb[32];
        std::snprintf(tb, sizeof(tb), "M%d: %s", i + 1, missions[i].title.c_str());
        addButton(sim, input, pad + 20*s + i * (tabW + 10*s), tabY, tabW, 34*s,
                  tb, ACT_SELECT_MISSION_0 + i, s * 0.86f, (i == sim.currentMissionIdx));
    }

    // Left Intel Column
    float ix = pad + 28*s, iy = tabY + 56*s, iw = (w - pad * 2.0f) * 0.50f;
    addText(ix, iy, sim.activeMission.code + " : " + sim.activeMission.title, 2.25f*s, C_WHITE);
    addText(ix, iy + 28*s, "SECTOR: " + toUpper(sim.activeMission.sectorName), 1.25f*s, C_CYAN);
    addRect(ix, iy + 48*s, iw, 2*s, C_BORDER);

    auto lines = wrapText(sim.activeMission.briefingSummary, 52);
    float ty = iy + 64*s;
    for (const auto& ln : lines) {
        addText(ix, ty, ln, 1.15f*s, C_WHITE);
        ty += 18*s;
    }

    ty += 18*s;
    addText(ix, ty, "PRIMARY OBJECTIVE:", 1.18f*s, C_AMBER);
    addText(ix, ty + 18*s, sim.activeMission.primaryObjective, 1.10f*s, C_GREEN);
    addText(ix, ty + 48*s, "SECONDARY OBJECTIVE:", 1.12f*s, C_DIM);
    addText(ix, ty + 66*s, sim.activeMission.secondaryObjective, 1.05f*s, C_WHITE);

    ty += 108*s;
    addText(ix, ty, "WINGMEN: " + sim.activeMission.wingmenNames, 1.12f*s, C_CYAN);
    char loadBuf[96];
    std::snprintf(loadBuf, sizeof(loadBuf), "CRAFT: %s   TORPEDOES: %d   DECOYS: 8",
                  getShipStats(sim.activeMission.playerShip).name, sim.activeMission.playerTorpedoes);
    addText(ix, ty + 22*s, loadBuf, 1.05f*s, C_AMBER);

    // Right Animated Tactical Sector Map
    float mx = ix + iw + 32*s, mw = w - pad - 28*s - mx, mh = h - pad - 150*s - iy;
    addRect(mx, iy, mw, mh, Vec4(0.01f, 0.06f, 0.09f, 0.92f));
    addRectOutline(mx, iy, mw, mh, 1.5f*s, C_BORDER);
    // Tactical grid
    for (int i = 1; i < 6; ++i) {
        float gx = mx + mw * i / 6.0f;
        float gy = iy + mh * i / 6.0f;
        addLine(gx, iy, gx, iy + mh, 1.0f*s, Vec4(0.12f, 0.42f, 0.55f, 0.25f));
        addLine(mx, gy, mx + mw, gy, 1.0f*s, Vec4(0.12f, 0.42f, 0.55f, 0.25f));
    }
    addText(mx + 14*s, iy + 12*s, "TACTICAL NAV-MAP", 1.15f*s, C_CYAN);

    // Plot nav waypoints connected with dashed vector lines
    int nNav = static_cast<int>(sim.activeMission.navPoints.size());
    float prevX = 0, prevY = 0;
    for (int i = 0; i < nNav; ++i) {
        float nx = mx + mw * (0.20f + 0.60f * (nNav > 1 ? static_cast<float>(i) / (nNav - 1) : 0.5f));
        float ny = iy + mh * (0.68f - 0.36f * std::sin(static_cast<float>(i + 1) * 1.1f));
        if (i > 0) addLine(prevX, prevY, nx, ny, 2.0f*s, C_AMBER);
        float pulse = 1.0f + 0.16f * std::sin(sim.simTime * 4.0f + i);
        addCircleOutline(nx, ny, 14*s * pulse, 2.0f*s, 16, (i == 0) ? C_GREEN : C_RED);
        addCircleFilled(nx, ny, 5*s, 8, (i == 0) ? C_GREEN : C_RED);
        addTextCentered(nx, ny + 18*s, sim.activeMission.navPoints[i].label, 0.98f*s, C_WHITE);
        prevX = nx; prevY = ny;
    }

    // Bottom action bar
    float btnY = h - pad - 68*s;
    addButton(sim, input, pad + 28*s, btnY, 220*s, 44*s, "BACK TO MENU", ACT_BACK_TO_TITLE, s);
    addButton(sim, input, w - pad - 310*s, btnY, 282*s, 44*s, "LAUNCH FROM CARRIER", ACT_LAUNCH_MISSION, s, true);
    (void)cx;
}

void HUDRenderer::drawDebriefScreen(GameSim& sim, const InputState& input, float w, float h, float s) {
    float cx = w * 0.5f;
    float pw = 560*s, ph = 420*s;
    float px = cx - pw * 0.5f, py = h * 0.5f - ph * 0.5f;
    addRect(px, py, pw, ph, Vec4(0.01f, 0.04f, 0.09f, 0.88f));
    Vec4 acc = sim.lastStats.victory ? C_GREEN : C_RED;
    addRectOutline(px, py, pw, ph, 2.0f*s, acc);
    addRect(px, py, pw, 48*s, sim.lastStats.victory ? Vec4(0.04f, 0.24f, 0.14f, 0.92f) : Vec4(0.28f, 0.05f, 0.05f, 0.92f));
    addTextCentered(cx, py + 14*s, sim.lastStats.victory ? "MISSION ACCOMPLISHED" : "MISSION FAILED", 2.2f*s, acc);

    float y = py + 74*s;
    addTextCentered(cx, y, sim.lastStats.summary, 1.15f*s, C_WHITE);
    y += 38*s;
    auto row = [&](const char* k, const std::string& v, const Vec4& vc) {
        addText(px + 54*s, y, k, 1.2f*s, C_DIM);
        addText(px + pw - 200*s, y, v, 1.2f*s, vc);
        y += 28*s;
    };
    int accPct = (sim.lastStats.shotsFired > 0) ? (sim.lastStats.shotsHit * 100 / sim.lastStats.shotsFired) : 0;
    row("HOSTILES DESTROYED", std::to_string(sim.lastStats.kills), C_AMBER);
    row("GUNNERY ACCURACY", std::to_string(accPct) + "%", C_CYAN);
    row("MISSILES LAUNCHED", std::to_string(sim.lastStats.missilesFired), C_WHITE);
    row("WINGMEN SURVIVING", std::to_string(sim.lastStats.wingmenAlive) + " / " + std::to_string(sim.lastStats.wingmenTotal), C_GREEN);
    row("DECORATION AWARDED", sim.lastStats.medal, C_AMBER);

    float by = py + ph - 66*s;
    if (sim.lastStats.victory && !sim.isSkirmish && sim.currentMissionIdx < 4) {
        addButton(sim, input, px + 36*s, by, 160*s, 42*s, "RETRY", ACT_RESTART, s);
        addButton(sim, input, px + 214*s, by, 160*s, 42*s, "MAIN MENU", ACT_BACK_TO_TITLE, s);
        addButton(sim, input, px + 392*s, by, 134*s, 42*s, "NEXT", ACT_NEXT_MISSION, s, true);
    } else {
        addButton(sim, input, px + 44*s, by, 216*s, 42*s, "RETRY MISSION", ACT_RESTART, s, true);
        addButton(sim, input, px + 300*s, by, 216*s, 42*s, "MAIN MENU", ACT_BACK_TO_TITLE, s);
    }
}

void HUDRenderer::drawSkirmishScreen(GameSim& sim, const InputState& input, float w, float h, float s) {
    float cx = w * 0.5f;
    float pw = 540*s, ph = 390*s;
    float px = cx - pw * 0.5f, py = h * 0.5f - ph * 0.5f;
    addRect(px, py, pw, ph, Vec4(0.01f, 0.04f, 0.09f, 0.88f));
    addRectOutline(px, py, pw, ph, 1.8f*s, C_CYAN);
    addTextCentered(cx, py + 24*s, "INSTANT SKIRMISH CONFIGURATION", 1.85f*s, C_AMBER);

    static const char* diffNames[3] = {"ROOKIE", "VETERAN", "ACE"};
    float by = py + 84*s;
    addButton(sim, input, px + 44*s, by, pw - 88*s, 42*s,
              "SECTOR: " + toUpper(getSectorVisuals(sim.settings.skirmishSector).name), ACT_SKIRMISH_SECTOR, s);
    by += 58*s;
    addButton(sim, input, px + 44*s, by, pw - 88*s, 42*s,
              "FIGHTER: " + std::string(getShipStats(static_cast<ShipClass>(sim.settings.skirmishShip)).name), ACT_SKIRMISH_SHIP, s);
    by += 58*s;
    addButton(sim, input, px + 44*s, by, pw - 88*s, 42*s,
              "DIFFICULTY: " + std::string(diffNames[clampi(sim.settings.difficulty, 0, 2)]), ACT_SKIRMISH_DIFF, s);
    by += 78*s;
    addButton(sim, input, px + 44*s, by, 210*s, 46*s, "BACK", ACT_BACK_TO_TITLE, s);
    addButton(sim, input, px + pw - 254*s, by, 210*s, 46*s, "ENGAGE!", ACT_SKIRMISH_START, s, true);
}

void HUDRenderer::drawPauseOverlay(GameSim& sim, const InputState& input, Renderer& renderer,
                                   float w, float h, float s) {
    addRect(0, 0, w, h, Vec4(0.0f, 0.02f, 0.05f, 0.58f));
    float cx = w * 0.5f;
    float pw = 460*s, ph = 460*s;
    float px = cx - pw * 0.5f, py = h * 0.5f - ph * 0.5f;
    addRect(px, py, pw, ph, Vec4(0.01f, 0.05f, 0.11f, 0.92f));
    addRectOutline(px, py, pw, ph, 1.8f*s, C_CYAN);
    addTextCentered(cx, py + 20*s, "FLIGHT PAUSED / SETTINGS", 1.65f*s, C_AMBER);

    float by = py + 62*s, bh = 38*s, gap = 10*s;
    addButton(sim, input, px + 36*s, by, pw - 72*s, bh, "RESUME FLIGHT", ACT_RESUME, s, true);
    by += bh + gap;
    addButton(sim, input, px + 36*s, by, pw - 72*s, bh,
              "GRAPHICS: " + std::string(presetName(renderer.getPreset())) + "  [F5]", ACT_CYCLE_PRESET, s);
    by += bh + gap;
    addButton(sim, input, px + 36*s, by, pw - 72*s, bh,
              sim.settings.vsync ? "VSYNC: ON" : "VSYNC: OFF", ACT_TOGGLE_VSYNC, s);
    by += bh + gap;
    addButton(sim, input, px + 36*s, by, pw - 72*s, bh,
              sim.settings.invertY ? "INVERT PITCH: ON" : "INVERT PITCH: OFF", ACT_TOGGLE_INVERT_Y, s);
    by += bh + gap;
    addButton(sim, input, px + 36*s, by, pw - 72*s, bh,
              sim.settings.chaseCamera ? "CAMERA: CHASE [V]" : "CAMERA: COCKPIT [V]", ACT_TOGGLE_CAMERA, s);
    by += bh + gap;
    addButton(sim, input, px + 36*s, by, pw - 72*s, bh, "RESTART MISSION", ACT_RESTART, s);
    by += bh + gap;
    addButton(sim, input, px + 36*s, by, pw - 72*s, bh, "QUIT TO TITLE", ACT_BACK_TO_TITLE, s);

    addTextCentered(cx, py + ph - 32*s, "W/S THROTTLE  A/D ROLL  MOUSE AIM  [F1-F4] WINGMEN", 0.88f*s, C_DIM);
}

} // namespace vw
