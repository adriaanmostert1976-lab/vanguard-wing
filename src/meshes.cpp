#include "meshes.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace vw {

namespace {

struct MatProp {
    Vec3 color;
    float metallic = 0.6f;
    float roughness = 0.35f;
    float emissive = 0.0f;
    float panelScale = 1.0f;
};

struct MeshBuilder {
    MeshData& mesh;

    void addTri(const Vec3& a, const Vec3& b, const Vec3& c, const MatProp& mp,
                const Vec2& ua = {0, 0}, const Vec2& ub = {1, 0}, const Vec2& uc = {0, 1}) {
        Vec3 n = cross(b - a, c - a).normalized(Vec3(0, 1, 0));
        uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
        Vec4 mat(mp.metallic, mp.roughness, mp.emissive, mp.panelScale);
        mesh.vertices.push_back({a, n, ua, mp.color, mat});
        mesh.vertices.push_back({b, n, ub, mp.color, mat});
        mesh.vertices.push_back({c, n, uc, mp.color, mat});
        mesh.indices.push_back(base + 0);
        mesh.indices.push_back(base + 1);
        mesh.indices.push_back(base + 2);
    }

    void addTriSmooth(const Vec3& a, const Vec3& b, const Vec3& c,
                      const Vec3& na, const Vec3& nb, const Vec3& nc,
                      const MatProp& mp) {
        uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
        Vec4 mat(mp.metallic, mp.roughness, mp.emissive, mp.panelScale);
        mesh.vertices.push_back({a, na.normalized(), {0, 0}, mp.color, mat});
        mesh.vertices.push_back({b, nb.normalized(), {1, 0}, mp.color, mat});
        mesh.vertices.push_back({c, nc.normalized(), {0, 1}, mp.color, mat});
        mesh.indices.push_back(base + 0);
        mesh.indices.push_back(base + 1);
        mesh.indices.push_back(base + 2);
    }

    void addQuad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, const MatProp& mp) {
        addTri(a, b, c, mp, {0, 0}, {1, 0}, {1, 1});
        addTri(a, c, d, mp, {0, 0}, {1, 1}, {0, 1});
    }

    void addWire(const Vec3& a, const Vec3& b) {
        mesh.wireframe.push_back({a, b});
    }

    void addBox(const Vec3& center, const Vec3& half, const MatProp& mp, bool wire = true) {
        Vec3 p[8] = {
            center + Vec3(-half.x, -half.y, -half.z),
            center + Vec3( half.x, -half.y, -half.z),
            center + Vec3( half.x,  half.y, -half.z),
            center + Vec3(-half.x,  half.y, -half.z),
            center + Vec3(-half.x, -half.y,  half.z),
            center + Vec3( half.x, -half.y,  half.z),
            center + Vec3( half.x,  half.y,  half.z),
            center + Vec3(-half.x,  half.y,  half.z),
        };
        addQuad(p[4], p[5], p[6], p[7], mp); // +Z back
        addQuad(p[1], p[0], p[3], p[2], mp); // -Z front
        addQuad(p[0], p[4], p[7], p[3], mp); // -X left
        addQuad(p[5], p[1], p[2], p[6], mp); // +X right
        addQuad(p[3], p[7], p[6], p[2], mp); // +Y top
        addQuad(p[0], p[1], p[5], p[4], mp); // -Y bottom
        if (wire) {
            int edges[12][2] = {{0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},{0,4},{1,5},{2,6},{3,7}};
            for (auto& e : edges) addWire(p[e[0]], p[e[1]]);
        }
    }

    // Lofted polygonal section hull along Z (each ring has same number of vertices)
    void addLoft(const std::vector<std::vector<Vec3>>& rings, const MatProp& mp,
                 const MatProp& frontCap, const MatProp& backCap, bool capFront = true, bool capBack = true,
                 bool wire = true) {
        if (rings.size() < 2) return;
        size_t n = rings[0].size();
        for (size_t r = 0; r + 1 < rings.size(); ++r) {
            for (size_t i = 0; i < n; ++i) {
                size_t j = (i + 1) % n;
                // Winding ensures outward normals for CW rings around +Z
                addQuad(rings[r][i], rings[r + 1][i], rings[r + 1][j], rings[r][j], mp);
                if (wire && (i % 2 == 0 || n <= 6)) {
                    addWire(rings[r][i], rings[r + 1][i]);
                }
            }
            if (wire) {
                for (size_t i = 0; i < n; ++i) {
                    addWire(rings[r][i], rings[r][(i + 1) % n]);
                }
            }
        }
        if (capFront) {
            Vec3 c(0, 0, 0);
            for (const auto& v : rings.front()) c += v;
            c = c * (1.0f / static_cast<float>(n));
            for (size_t i = 0; i < n; ++i) {
                size_t j = (i + 1) % n;
                // Front cap (-Z outward normal)
                addTri(c, rings.front()[i], rings.front()[j], frontCap);
            }
        }
        if (capBack) {
            Vec3 c(0, 0, 0);
            for (const auto& v : rings.back()) c += v;
            c = c * (1.0f / static_cast<float>(n));
            for (size_t i = 0; i < n; ++i) {
                size_t j = (i + 1) % n;
                // Back cap (+Z outward normal)
                addTri(c, rings.back()[j], rings.back()[i], backCap);
            }
        }
    }

    static std::vector<Vec3> makeOctRing(float z, float cx, float cy, float rx, float ry, float chamfer = 0.58f) {
        return {
            {cx + rx * chamfer, cy + ry, z},
            {cx + rx,           cy + ry * chamfer, z},
            {cx + rx,           cy - ry * chamfer, z},
            {cx + rx * chamfer, cy - ry, z},
            {cx - rx * chamfer, cy - ry, z},
            {cx - rx,           cy - ry * chamfer, z},
            {cx - rx,           cy + ry * chamfer, z},
            {cx - rx * chamfer, cy + ry, z}
        };
    }

    static std::vector<Vec3> makeCircleRing(float z, float cx, float cy, float rx, float ry, int segs) {
        std::vector<Vec3> ring;
        ring.reserve(segs);
        for (int i = 0; i < segs; ++i) {
            float a = -static_cast<float>(i) / static_cast<float>(segs) * TWO_PI + PI * 0.5f;
            ring.push_back({cx + std::cos(a) * rx, cy + std::sin(a) * ry, z});
        }
        return ring;
    }

    void addCylinderZ(const Vec3& center, float zFront, float zBack, float rFront, float rBack,
                      int segs, const MatProp& body, const MatProp& frontCap, const MatProp& backCap,
                      bool wire = false) {
        auto r0 = makeCircleRing(zFront, center.x, center.y, rFront, rFront, segs);
        auto r1 = makeCircleRing(zBack, center.x, center.y, rBack, rBack, segs);
        addLoft({r0, r1}, body, frontCap, backCap, true, true, wire);
    }

    void addWing(const Vec3& rootF, const Vec3& rootB, const Vec3& tipF, const Vec3& tipB,
                 float rootThick, float tipThick, const MatProp& topMp, const MatProp& edgeMp,
                 bool mirrorX = true, bool wire = true) {
        auto emitOne = [&](float s) {
            Vec3 rf(rootF.x * s, rootF.y, rootF.z);
            Vec3 rb(rootB.x * s, rootB.y, rootB.z);
            Vec3 tf(tipF.x * s,  tipF.y,  tipF.z);
            Vec3 tb(tipB.x * s,  tipB.y,  tipB.z);

            Vec3 rft = rf + Vec3(0,  rootThick * 0.5f, 0);
            Vec3 rbt = rb + Vec3(0,  rootThick * 0.5f, 0);
            Vec3 tft = tf + Vec3(0,  tipThick * 0.5f, 0);
            Vec3 tbt = tb + Vec3(0,  tipThick * 0.5f, 0);

            Vec3 rfb = rf + Vec3(0, -rootThick * 0.5f, 0);
            Vec3 rbb = rb + Vec3(0, -rootThick * 0.5f, 0);
            Vec3 tfb = tf + Vec3(0, -tipThick * 0.5f, 0);
            Vec3 tbb = tb + Vec3(0, -tipThick * 0.5f, 0);

            if (s > 0.0f) {
                addQuad(rft, rbt, tbt, tft, topMp);
                addQuad(rfb, tfb, tbb, rbb, topMp);
                addQuad(rft, tft, tfb, rfb, edgeMp); // leading
                addQuad(rbt, rbb, tbb, tbt, edgeMp); // trailing
                addQuad(tft, tbt, tbb, tfb, edgeMp); // tip
                addQuad(rft, rfb, rbb, rbt, edgeMp); // root
            } else {
                addQuad(rft, tft, tbt, rbt, topMp);
                addQuad(rfb, rbb, tbb, tfb, topMp);
                addQuad(rft, rfb, tfb, tft, edgeMp);
                addQuad(rbt, tbt, tbb, rbb, edgeMp);
                addQuad(tft, tfb, tbb, tbt, edgeMp);
                addQuad(rft, rbt, rbb, rfb, edgeMp);
            }
            if (wire) {
                addWire(rf, tf);
                addWire(tf, tb);
                addWire(tb, rb);
                addWire(rb, rf);
            }
        };
        emitOne(1.0f);
        if (mirrorX) emitOne(-1.0f);
    }

    void addDome(const Vec3& center, float radius, float heightScale, int latSegs, int lonSegs, const MatProp& mp) {
        for (int i = 0; i < latSegs; ++i) {
            float t0 = (static_cast<float>(i) / latSegs) * (PI * 0.5f);
            float t1 = (static_cast<float>(i + 1) / latSegs) * (PI * 0.5f);
            float y0 = std::sin(t0) * radius * heightScale;
            float r0 = std::cos(t0) * radius;
            float y1 = std::sin(t1) * radius * heightScale;
            float r1 = std::cos(t1) * radius;
            for (int j = 0; j < lonSegs; ++j) {
                float p0 = (static_cast<float>(j) / lonSegs) * TWO_PI;
                float p1 = (static_cast<float>(j + 1) / lonSegs) * TWO_PI;
                Vec3 a = center + Vec3(std::cos(p0) * r0, y0, std::sin(p0) * r0);
                Vec3 b = center + Vec3(std::cos(p1) * r0, y0, std::sin(p1) * r0);
                Vec3 c = center + Vec3(std::cos(p1) * r1, y1, std::sin(p1) * r1);
                Vec3 d = center + Vec3(std::cos(p0) * r1, y1, std::sin(p0) * r1);
                addTriSmooth(a, c, b, a - center, c - center, b - center, mp);
                addTriSmooth(a, d, c, a - center, d - center, c - center, mp);
            }
        }
    }

    void addBeam(const Vec3& a, const Vec3& b, float radius, const MatProp& mp) {
        Vec3 dir = (b - a);
        float len = dir.length();
        if (len < 1e-4f) return;
        dir = dir / len;
        Vec3 ref = (std::fabs(dir.y) < 0.9f) ? Vec3(0, 1, 0) : Vec3(1, 0, 0);
        Vec3 u = cross(dir, ref).normalized() * radius;
        Vec3 v = cross(dir, u).normalized() * radius;
        Vec3 qa[4] = {a + u, a + v, a - u, a - v};
        Vec3 qb[4] = {b + u, b + v, b - u, b - v};
        for (int i = 0; i < 4; ++i) {
            int j = (i + 1) % 4;
            addQuad(qa[i], qa[j], qb[j], qb[i], mp);
        }
    }

    void finalize() {
        float maxR = 0.1f;
        for (const auto& v : mesh.vertices) {
            float l = v.pos.length();
            if (l > maxR) maxR = l;
        }
        mesh.boundRadius = maxR;
    }
};

// Build an icosphere displaced with multi-octave trigonometric rock noise
static void buildAsteroid(MeshData& m, uint32_t seed, float baseRadius) {
    struct Tri { uint32_t a, b, c; };
    const float t = (1.0f + std::sqrt(5.0f)) * 0.5f;
    std::vector<Vec3> verts = {
        Vec3(-1,  t,  0).normalized(), Vec3( 1,  t,  0).normalized(),
        Vec3(-1, -t,  0).normalized(), Vec3( 1, -t,  0).normalized(),
        Vec3( 0, -1,  t).normalized(), Vec3( 0,  1,  t).normalized(),
        Vec3( 0, -1, -t).normalized(), Vec3( 0,  1, -t).normalized(),
        Vec3( t,  0, -1).normalized(), Vec3( t,  0,  1).normalized(),
        Vec3(-t,  0, -1).normalized(), Vec3(-t,  0,  1).normalized(),
    };
    std::vector<Tri> tris = {
        {0,11,5},{0,5,1},{0,1,7},{0,7,10},{0,10,11},
        {1,5,9},{5,11,4},{11,10,2},{10,7,6},{7,1,8},
        {3,9,4},{3,4,2},{3,2,6},{3,6,8},{3,8,9},
        {4,9,5},{2,4,11},{6,2,10},{8,6,7},{9,8,1}
    };

    auto subdivide = [&]() {
        std::unordered_map<uint64_t, uint32_t> cache;
        auto mid = [&](uint32_t i, uint32_t j) -> uint32_t {
            uint64_t key = (static_cast<uint64_t>(std::min(i, j)) << 32) | std::max(i, j);
            auto it = cache.find(key);
            if (it != cache.end()) return it->second;
            Vec3 p = (verts[i] + verts[j]).normalized();
            uint32_t idx = static_cast<uint32_t>(verts.size());
            verts.push_back(p);
            cache[key] = idx;
            return idx;
        };
        std::vector<Tri> next;
        next.reserve(tris.size() * 4);
        for (const auto& f : tris) {
            uint32_t ab = mid(f.a, f.b);
            uint32_t bc = mid(f.b, f.c);
            uint32_t ca = mid(f.c, f.a);
            next.push_back({f.a, ab, ca});
            next.push_back({f.b, bc, ab});
            next.push_back({f.c, ca, bc});
            next.push_back({ab, bc, ca});
        }
        tris.swap(next);
    };
    subdivide();
    subdivide();

    Rng rng(seed);
    Vec3 craters[6];
    float craterR[6];
    for (int i = 0; i < 6; ++i) {
        craters[i] = rng.unitVec();
        craterR[i] = rng.range(0.32f, 0.62f);
    }
    float sx = rng.range(0.82f, 1.25f);
    float sy = rng.range(0.68f, 1.12f);
    float sz = rng.range(0.82f, 1.28f);
    float ph = rng.range(0.0f, TWO_PI);

    std::vector<Vec3> displaced(verts.size());
    for (size_t i = 0; i < verts.size(); ++i) {
        Vec3 p = verts[i];
        float n = 0.0f;
        n += 0.14f * std::sin(p.x * 3.1f + ph) * std::cos(p.y * 2.8f - ph * 0.5f);
        n += 0.09f * std::sin(p.z * 5.2f - ph) * std::sin(p.x * 4.4f + 1.2f);
        n += 0.05f * std::cos(p.y * 9.0f + p.z * 7.3f);
        for (int c = 0; c < 6; ++c) {
            float d = (p - craters[c]).length();
            if (d < craterR[c]) {
                float u = d / craterR[c];
                n -= (1.0f - u * u) * 0.14f;
                if (u > 0.72f) n += (1.0f - std::fabs(u - 0.86f) / 0.14f) * 0.04f;
            }
        }
        float r = baseRadius * (1.0f + n);
        displaced[i] = Vec3(p.x * r * sx, p.y * r * sy, p.z * r * sz);
    }

    MeshBuilder b{m};
    for (const auto& f : tris) {
        Vec3 pa = displaced[f.a], pb = displaced[f.b], pc = displaced[f.c];
        if (dot(cross(pb - pa, pc - pa), pa) < 0.0f) std::swap(pb, pc);
        Vec3 cen = (pa + pb + pc) * (1.0f / 3.0f);
        float shade = clampf((cen.length() / baseRadius - 0.75f) * 1.15f, 0.0f, 1.0f);
        Vec3 col = lerp(Vec3(0.24f, 0.21f, 0.19f), Vec3(0.49f, 0.43f, 0.37f), shade);
        MatProp mp{col, 0.08f, 0.88f, 0.0f, 0.35f};
        b.addTri(pa, pb, pc, mp);
    }
    // Simple wireframe subset
    for (size_t i = 0; i < tris.size(); i += 6) {
        b.addWire(displaced[tris[i].a], displaced[tris[i].b]);
        b.addWire(displaced[tris[i].b], displaced[tris[i].c]);
    }
    b.finalize();
}

static void buildGeodesicSphere(MeshData& m, float radius) {
    struct Tri { uint32_t a, b, c; };
    const float t = (1.0f + std::sqrt(5.0f)) * 0.5f;
    std::vector<Vec3> verts = {
        Vec3(-1,  t,  0).normalized(), Vec3( 1,  t,  0).normalized(),
        Vec3(-1, -t,  0).normalized(), Vec3( 1, -t,  0).normalized(),
        Vec3( 0, -1,  t).normalized(), Vec3( 0,  1,  t).normalized(),
        Vec3( 0, -1, -t).normalized(), Vec3( 0,  1, -t).normalized(),
        Vec3( t,  0, -1).normalized(), Vec3( t,  0,  1).normalized(),
        Vec3(-t,  0, -1).normalized(), Vec3(-t,  0,  1).normalized(),
    };
    std::vector<Tri> tris = {
        {0,11,5},{0,5,1},{0,1,7},{0,7,10},{0,10,11},
        {1,5,9},{5,11,4},{11,10,2},{10,7,6},{7,1,8},
        {3,9,4},{3,4,2},{3,2,6},{3,6,8},{3,8,9},
        {4,9,5},{2,4,11},{6,2,10},{8,6,7},{9,8,1}
    };
    auto subdivide = [&]() {
        std::unordered_map<uint64_t, uint32_t> cache;
        auto mid = [&](uint32_t i, uint32_t j) -> uint32_t {
            uint64_t key = (static_cast<uint64_t>(std::min(i, j)) << 32) | std::max(i, j);
            auto it = cache.find(key);
            if (it != cache.end()) return it->second;
            Vec3 p = (verts[i] + verts[j]).normalized();
            uint32_t idx = static_cast<uint32_t>(verts.size());
            verts.push_back(p);
            cache[key] = idx;
            return idx;
        };
        std::vector<Tri> next;
        for (const auto& f : tris) {
            uint32_t ab = mid(f.a, f.b);
            uint32_t bc = mid(f.b, f.c);
            uint32_t ca = mid(f.c, f.a);
            next.push_back({f.a, ab, ca});
            next.push_back({f.b, bc, ab});
            next.push_back({f.c, ca, bc});
            next.push_back({ab, bc, ca});
        }
        tris.swap(next);
    };
    subdivide();
    subdivide();

    MeshBuilder b{m};
    MatProp mp{Vec3(0.3f, 0.8f, 1.0f), 0.0f, 0.2f, 1.0f, 1.0f};
    for (const auto& f : tris) {
        Vec3 na = verts[f.a], nb = verts[f.b], nc = verts[f.c];
        if (dot(cross(nb - na, nc - na), na) < 0.0f) std::swap(nb, nc);
        b.addTriSmooth(na * radius, nb * radius, nc * radius, na, nb, nc, mp);
    }
    b.finalize();
}

} // namespace

void MeshLibrary::buildAll() {
    const MatProp confArmor   {Vec3(0.68f, 0.72f, 0.76f), 0.72f, 0.34f, 0.0f, 2.0f};
    const MatProp confDark    {Vec3(0.24f, 0.27f, 0.31f), 0.80f, 0.38f, 0.0f, 2.2f};
    const MatProp confAccent  {Vec3(0.16f, 0.44f, 0.88f), 0.55f, 0.32f, 0.0f, 1.6f};
    const MatProp confGold    {Vec3(0.92f, 0.68f, 0.16f), 0.75f, 0.28f, 0.0f, 1.2f};
    const MatProp canopyGlass {Vec3(0.08f, 0.22f, 0.32f), 0.90f, 0.08f, 0.12f, 0.2f};
    const MatProp glowBlue    {Vec3(0.24f, 0.74f, 1.00f), 0.0f,  0.18f, 2.1f,  0.2f};
    const MatProp glowAmber   {Vec3(1.00f, 0.66f, 0.18f), 0.0f,  0.18f, 1.8f,  0.2f};
    const MatProp glowGreen   {Vec3(0.22f, 0.96f, 0.44f), 0.0f,  0.18f, 2.0f,  0.2f};
    const MatProp glowRed     {Vec3(1.00f, 0.24f, 0.16f), 0.0f,  0.18f, 1.9f,  0.2f};

    const MatProp krelBronze  {Vec3(0.42f, 0.28f, 0.22f), 0.76f, 0.35f, 0.0f, 2.4f};
    const MatProp krelDark    {Vec3(0.18f, 0.14f, 0.14f), 0.82f, 0.42f, 0.0f, 2.0f};
    const MatProp krelCrimson {Vec3(0.76f, 0.14f, 0.12f), 0.62f, 0.30f, 0.0f, 1.6f};
    const MatProp krelCanopy  {Vec3(0.26f, 0.05f, 0.06f), 0.88f, 0.10f, 0.20f, 0.2f};

    // 1. F-88 SABER (Player Confederation superiority fighter)
    {
        MeshBuilder b{m_meshes[MESH_SABER]};
        b.addLoft({
            MeshBuilder::makeOctRing(-7.2f, 0, -0.15f, 0.24f, 0.18f),
            MeshBuilder::makeOctRing(-4.6f, 0, -0.05f, 0.88f, 0.56f),
            MeshBuilder::makeOctRing(-1.6f, 0,  0.00f, 1.38f, 0.78f),
            MeshBuilder::makeOctRing( 2.6f, 0,  0.05f, 1.56f, 0.86f),
            MeshBuilder::makeOctRing( 5.4f, 0,  0.00f, 1.28f, 0.72f)
        }, confArmor, confDark, confDark);
        // Blue squadron nose stripe
        b.addBox({0, 0.42f, -3.5f}, {0.36f, 0.12f, 1.3f}, confAccent, false);
        // Cockpit canopy dome
        b.addLoft({
            MeshBuilder::makeOctRing(-2.9f, 0, 0.62f, 0.52f, 0.24f),
            MeshBuilder::makeOctRing(-1.5f, 0, 0.88f, 0.64f, 0.44f),
            MeshBuilder::makeOctRing( 0.6f, 0, 0.84f, 0.56f, 0.36f),
            MeshBuilder::makeOctRing( 2.2f, 0, 0.62f, 0.38f, 0.18f)
        }, canopyGlass, confDark, confDark, true, true, false);
        // Swept main wings
        b.addWing({1.1f, -0.08f, -1.6f}, {1.2f, -0.08f, 4.2f},
                  {6.4f, -0.35f,  2.8f}, {6.4f, -0.35f, 5.2f}, 0.34f, 0.16f, confArmor, confAccent);
        // Twin angled tail fins
        b.addBox({ 1.45f, 1.15f, 3.9f}, {0.10f, 1.05f, 1.35f}, confAccent, true);
        b.addBox({-1.45f, 1.15f, 3.9f}, {0.10f, 1.05f, 1.35f}, confAccent, true);
        // Twin plasma nacelles
        for (float s : {-1.0f, 1.0f}) {
            b.addCylinderZ({s * 1.18f, 0.0f, 0.0f}, 1.4f, 6.2f, 0.62f, 0.52f, 10, confDark, confArmor, glowBlue, true);
            b.addCylinderZ({s * 1.18f, 0.0f, 0.0f}, 5.9f, 6.32f, 0.46f, 0.42f, 10, glowBlue, glowBlue, glowBlue, false);
            // Wingtip laser pods
            b.addCylinderZ({s * 6.35f, -0.35f, 0.0f}, 0.5f, 5.2f, 0.22f, 0.22f, 8, confDark, glowBlue, confDark, false);
            b.addCylinderZ({s * 3.10f, -0.30f, 0.0f}, -0.8f, 3.2f, 0.16f, 0.16f, 8, confDark, glowBlue, confDark, false);
            m_info[MESH_SABER].engineOffsets.push_back({s * 1.18f, 0.0f, 6.4f});
            m_info[MESH_SABER].engineRadii.push_back(0.58f);
        }
        m_info[MESH_SABER].muzzleOffsets = {
            {-6.35f, -0.35f, 0.4f}, { 6.35f, -0.35f, 0.4f},
            {-3.10f, -0.30f, -0.9f}, { 3.10f, -0.30f, -0.9f}
        };
        b.finalize();
    }

    // 2. F-64 DART (Forward-swept high-speed interceptor)
    {
        MeshBuilder b{m_meshes[MESH_DART]};
        b.addLoft({
            MeshBuilder::makeOctRing(-7.8f, 0, -0.10f, 0.16f, 0.14f),
            MeshBuilder::makeOctRing(-4.2f, 0,  0.00f, 0.68f, 0.44f),
            MeshBuilder::makeOctRing( 0.8f, 0,  0.05f, 1.12f, 0.62f),
            MeshBuilder::makeOctRing( 4.8f, 0,  0.00f, 0.92f, 0.55f)
        }, confArmor, confDark, confDark);
        b.addLoft({
            MeshBuilder::makeOctRing(-2.4f, 0, 0.48f, 0.40f, 0.18f),
            MeshBuilder::makeOctRing(-0.2f, 0, 0.72f, 0.48f, 0.34f),
            MeshBuilder::makeOctRing( 1.9f, 0, 0.48f, 0.34f, 0.16f)
        }, canopyGlass, confDark, confDark, true, true, false);
        // Forward-swept dart wings!
        b.addWing({0.95f, 0.0f, 1.0f}, {0.95f, 0.0f, 4.4f},
                  {5.8f, -0.25f, -3.2f}, {5.4f, -0.25f, 0.2f}, 0.28f, 0.12f, confArmor, confGold);
        b.addBox({0, 1.05f, 3.3f}, {0.08f, 0.92f, 1.25f}, confGold, true);
        b.addCylinderZ({0.0f, 0.0f, 0.0f}, 3.6f, 5.8f, 0.62f, 0.52f, 10, confDark, confDark, glowBlue, false);
        b.addCylinderZ({0.0f, 0.0f, 0.0f}, 5.5f, 5.95f, 0.48f, 0.42f, 10, glowBlue, glowBlue, glowBlue, false);
        m_info[MESH_DART].engineOffsets = {{0.0f, 0.0f, 6.0f}};
        m_info[MESH_DART].engineRadii = {0.62f};
        m_info[MESH_DART].muzzleOffsets = {{-5.4f, -0.25f, -3.2f}, {5.4f, -0.25f, -3.2f}};
        b.finalize();
    }

    // 3. B-12 BROADSWORD (Heavy twin-hull assault bomber)
    {
        MeshBuilder b{m_meshes[MESH_BROADSWORD]};
        b.addBox({0, 0.0f, 0.2f}, {2.6f, 0.95f, 4.6f}, confArmor, true);
        for (float s : {-1.0f, 1.0f}) {
            b.addLoft({
                MeshBuilder::makeOctRing(-6.6f, s * 2.5f, 0.0f, 0.55f, 0.52f),
                MeshBuilder::makeOctRing(-3.0f, s * 2.5f, 0.0f, 1.15f, 0.95f),
                MeshBuilder::makeOctRing( 5.4f, s * 2.5f, 0.0f, 1.15f, 0.95f)
            }, confArmor, confDark, glowBlue);
            b.addCylinderZ({s * 2.5f, 0.0f, 0.0f}, 5.0f, 6.4f, 0.88f, 0.78f, 10, confDark, confDark, glowBlue, false);
            b.addCylinderZ({s * 2.5f, 0.0f, 0.0f}, 6.1f, 6.55f, 0.72f, 0.65f, 10, glowBlue, glowBlue, glowBlue, false);
            b.addBox({s * 4.5f, -0.35f, 1.4f}, {0.95f, 0.42f, 2.2f}, confGold, true);
            m_info[MESH_BROADSWORD].engineOffsets.push_back({s * 2.5f, 0.0f, 6.7f});
            m_info[MESH_BROADSWORD].engineRadii.push_back(0.88f);
        }
        b.addDome({0, 0.95f, -1.6f}, 1.05f, 0.85f, 6, 10, canopyGlass);
        b.addWing({3.4f, 0.0f, -0.8f}, {3.4f, 0.0f, 3.8f},
                  {7.2f, -0.2f, 1.8f}, {7.2f, -0.2f, 4.6f}, 0.42f, 0.22f, confDark, confGold);
        m_info[MESH_BROADSWORD].muzzleOffsets = {
            {-2.5f, 0.0f, -6.7f}, {2.5f, 0.0f, -6.7f},
            {-4.5f, -0.35f, -0.8f}, {4.5f, -0.35f, -0.8f}
        };
        b.finalize();
    }

    // 4. TCS SOVEREIGN (650m Confederation Carrier)
    {
        MeshBuilder b{m_meshes[MESH_CARRIER]};
        // Lower armored keel & main hull
        b.addLoft({
            MeshBuilder::makeOctRing(-195.0f, 0, -4.0f, 24.0f, 14.0f),
            MeshBuilder::makeOctRing(-120.0f, 0, -2.0f, 48.0f, 24.0f),
            MeshBuilder::makeOctRing(  60.0f, 0, -2.0f, 54.0f, 28.0f),
            MeshBuilder::makeOctRing( 185.0f, 0,  0.0f, 46.0f, 26.0f)
        }, confArmor, confDark, confDark);
        // Extended flight deck slabs flanking glowing launch bay
        b.addBox({-34.0f, 18.0f, -10.0f}, {18.0f, 8.0f, 145.0f}, confDark, true);
        b.addBox({ 34.0f, 18.0f, -10.0f}, {18.0f, 8.0f, 145.0f}, confDark, true);
        // Roof over launch bay
        b.addBox({0.0f, 27.0f, 30.0f}, {52.0f, 4.5f, 92.0f}, confArmor, true);
        // Illuminated hangar deck runway floor & beacons
        b.addBox({0.0f, 10.5f, -35.0f}, {16.0f, 1.2f, 130.0f}, glowBlue, false);
        for (int i = -5; i <= 3; ++i) {
            b.addBox({-15.5f, 13.0f, static_cast<float>(i) * 24.0f}, {1.2f, 1.2f, 4.0f}, glowAmber, false);
            b.addBox({ 15.5f, 13.0f, static_cast<float>(i) * 24.0f}, {1.2f, 1.2f, 4.0f}, glowAmber, false);
        }
        // Starboard command island superstructure
        b.addBox({38.0f, 46.0f, 32.0f}, {14.0f, 20.0f, 44.0f}, confArmor, true);
        b.addBox({38.0f, 66.0f, 18.0f}, {11.0f, 7.0f, 18.0f}, confAccent, true);
        b.addBox({38.0f, 66.5f,  2.0f}, { 9.0f, 3.0f,  2.5f}, glowBlue, false); // Bridge windows
        // Comms mast
        b.addBeam({38.0f, 72.0f, 28.0f}, {38.0f, 104.0f, 38.0f}, 1.8f, confDark);
        b.addBox({38.0f, 104.0f, 38.0f}, {2.4f, 2.4f, 2.4f}, glowRed, false);
        // Squadron stripe along hull flanks
        b.addBox({-53.0f, 2.0f, -20.0f}, {1.2f, 3.5f, 110.0f}, confAccent, false);
        b.addBox({ 53.0f, 2.0f, -20.0f}, {1.2f, 3.5f, 110.0f}, confAccent, false);
        // 4 massive rear plasma drives
        Vec3 drives[4] = {{-28, -4, 185}, {-10, 4, 185}, {10, 4, 185}, {28, -4, 185}};
        for (const auto& d : drives) {
            b.addCylinderZ(d, 175.0f, 208.0f, 12.5f, 10.5f, 12, confDark, confDark, glowBlue, true);
            b.addCylinderZ(d, 205.0f, 210.0f,  9.2f,  8.5f, 12, glowBlue, glowBlue, glowBlue, false);
            m_info[MESH_CARRIER].engineOffsets.push_back({d.x, d.y, 212.0f});
            m_info[MESH_CARRIER].engineRadii.push_back(13.0f);
        }
        m_info[MESH_CARRIER].turretMounts = {
            {-34, 27, -110}, {34, 27, -110}, {-34, 27, 90}, {34, 27, 90}
        };
        b.finalize();
    }

    // 5. CONFEDERATION CARGO FREIGHTER
    {
        MeshBuilder b{m_meshes[MESH_FREIGHTER]};
        b.addBox({0, 0, 0}, {5.5f, 5.5f, 58.0f}, confDark, true);
        // Forward bridge
        b.addBox({0, 4.0f, -62.0f}, {10.5f, 7.5f, 12.0f}, confArmor, true);
        b.addBox({0, 6.2f, -74.2f}, { 7.2f, 1.8f,  0.8f}, glowBlue, false);
        // 6 modular armored cargo containers
        for (int i = 0; i < 3; ++i) {
            float z = -34.0f + i * 28.0f;
            b.addBox({ 10.5f, 0.0f, z}, {6.8f, 8.0f, 10.5f}, (i == 1) ? confGold : confArmor, true);
            b.addBox({-10.5f, 0.0f, z}, {6.8f, 8.0f, 10.5f}, (i == 1) ? confGold : confArmor, true);
        }
        for (float s : {-1.0f, 1.0f}) {
            b.addCylinderZ({s * 8.0f, 0, 0}, 52.0f, 68.0f, 4.8f, 4.2f, 10, confDark, confDark, glowBlue, false);
            m_info[MESH_FREIGHTER].engineOffsets.push_back({s * 8.0f, 0, 69.0f});
            m_info[MESH_FREIGHTER].engineRadii.push_back(5.0f);
        }
        b.finalize();
    }

    // 6. KRELLIAN VIPERA (Aggressive swept pincer scout)
    {
        MeshBuilder b{m_meshes[MESH_VIPERA]};
        b.addLoft({
            MeshBuilder::makeOctRing(-5.4f, 0, 0.0f, 0.35f, 0.22f),
            MeshBuilder::makeOctRing(-2.2f, 0, 0.1f, 1.15f, 0.62f),
            MeshBuilder::makeOctRing( 2.8f, 0, 0.0f, 1.32f, 0.58f),
            MeshBuilder::makeOctRing( 4.6f, 0, 0.0f, 0.72f, 0.42f)
        }, krelBronze, krelCrimson, krelDark);
        b.addDome({0, 0.52f, -1.0f}, 0.58f, 0.65f, 5, 8, krelCanopy);
        // Swept crimson pincer wings forward
        b.addWing({0.9f, 0.0f, -1.0f}, {1.1f, 0.0f, 2.8f},
                  {4.6f, -0.25f, -5.8f}, {4.9f, -0.25f, 0.8f}, 0.26f, 0.10f, krelCrimson, krelDark);
        b.addCylinderZ({0, 0, 0}, 3.6f, 5.2f, 0.58f, 0.46f, 8, krelDark, krelDark, glowGreen, false);
        b.addCylinderZ({0, 0, 0}, 5.0f, 5.35f, 0.44f, 0.38f, 8, glowGreen, glowGreen, glowGreen, false);
        m_info[MESH_VIPERA].engineOffsets = {{0, 0, 5.5f}};
        m_info[MESH_VIPERA].engineRadii = {0.60f};
        m_info[MESH_VIPERA].muzzleOffsets = {{-4.6f, -0.25f, -5.8f}, {4.6f, -0.25f, -5.8f}};
        b.finalize();
    }

    // 7. KRELLIAN TALON (Predatory twin-boom heavy striker)
    {
        MeshBuilder b{m_meshes[MESH_TALON]};
        b.addLoft({
            MeshBuilder::makeOctRing(-6.8f, 0, 0.0f, 0.45f, 0.32f),
            MeshBuilder::makeOctRing(-2.8f, 0, 0.0f, 1.50f, 0.72f),
            MeshBuilder::makeOctRing( 2.8f, 0, 0.0f, 1.75f, 0.82f),
            MeshBuilder::makeOctRing( 5.5f, 0, 0.0f, 1.15f, 0.56f)
        }, krelBronze, krelCrimson, krelDark);
        b.addDome({0, 0.70f, -0.6f}, 0.76f, 0.68f, 5, 8, krelCanopy);
        // Twin curved mandible wing booms
        for (float s : {-1.0f, 1.0f}) {
            b.addBox({s * 3.8f, -0.15f, -1.6f}, {0.65f, 0.48f, 5.8f}, krelDark, true);
            b.addBox({s * 3.8f, 0.38f, -2.5f}, {0.42f, 0.16f, 4.2f}, krelCrimson, false);
            b.addCylinderZ({s * 3.8f, -0.15f, 0.0f}, 3.6f, 5.6f, 0.52f, 0.44f, 8, krelDark, krelDark, glowGreen, false);
            m_info[MESH_TALON].engineOffsets.push_back({s * 3.8f, -0.15f, 5.8f});
            m_info[MESH_TALON].engineRadii.push_back(0.55f);
        }
        b.addWing({1.4f, 0.0f, -0.8f}, {1.6f, 0.0f, 3.8f},
                  {7.6f, -0.6f, -2.4f}, {6.8f, -0.6f, 4.2f}, 0.36f, 0.14f, krelBronze, krelCrimson);
        m_info[MESH_TALON].muzzleOffsets = {
            {-3.8f, -0.15f, -7.5f}, {3.8f, -0.15f, -7.5f},
            {-7.0f, -0.6f, -2.0f}, {7.0f, -0.6f, -2.0f}
        };
        b.finalize();
    }

    // 8. KRELLIAN GORGON (Armored torpedo bomber)
    {
        MeshBuilder b{m_meshes[MESH_GORGON]};
        b.addLoft({
            MeshBuilder::makeOctRing(-6.5f, 0, 0.0f, 1.4f, 0.85f),
            MeshBuilder::makeOctRing(-1.5f, 0, 0.2f, 2.8f, 1.45f),
            MeshBuilder::makeOctRing( 5.0f, 0, 0.0f, 2.6f, 1.35f)
        }, krelBronze, krelDark, krelDark);
        b.addDome({0, 1.35f, -2.2f}, 0.92f, 0.62f, 5, 8, krelCanopy);
        b.addBox({0, -1.55f, 0.5f}, {1.6f, 0.65f, 3.4f}, krelCrimson, true); // Torpedo bay
        b.addWing({2.4f, 0.1f, -2.2f}, {2.4f, 0.1f, 3.8f},
                  {8.4f, -0.4f, 0.8f}, {7.8f, -0.4f, 4.8f}, 0.55f, 0.25f, krelDark, krelCrimson);
        for (float s : {-1.0f, 1.0f}) {
            b.addCylinderZ({s * 2.1f, 0.1f, 0}, 4.5f, 6.4f, 0.85f, 0.72f, 10, krelDark, krelDark, glowGreen, false);
            m_info[MESH_GORGON].engineOffsets.push_back({s * 2.1f, 0.1f, 6.6f});
            m_info[MESH_GORGON].engineRadii.push_back(0.86f);
        }
        m_info[MESH_GORGON].muzzleOffsets = {{-2.2f, -0.6f, -5.0f}, {2.2f, -0.6f, -5.0f}};
        b.finalize();
    }

    // 9. KIS WARCLAW (500m Krellian Destroyer)
    {
        MeshBuilder b{m_meshes[MESH_DESTROYER]};
        // Hammerhead predatory prow + ribbed hull
        b.addLoft({
            MeshBuilder::makeOctRing(-170.0f, 0, 0.0f, 14.0f, 9.0f),
            MeshBuilder::makeOctRing(-115.0f, 0, 2.0f, 46.0f, 18.0f),
            MeshBuilder::makeOctRing( -30.0f, 0, 0.0f, 34.0f, 22.0f),
            MeshBuilder::makeOctRing(  90.0f, 0, 0.0f, 42.0f, 24.0f),
            MeshBuilder::makeOctRing( 165.0f, 0, 0.0f, 36.0f, 20.0f)
        }, krelBronze, krelCrimson, krelDark);
        // Armor ribs & dorsal bridge tower
        for (int i = -2; i <= 2; ++i) {
            b.addBox({0, 1.5f, static_cast<float>(i) * 42.0f}, {44.0f, 7.5f, 11.0f}, krelDark, true);
        }
        b.addBox({0, 32.0f, 52.0f}, {16.0f, 16.0f, 28.0f}, krelBronze, true);
        b.addBox({0, 34.0f, 23.5f}, {12.0f, 2.8f, 1.6f}, glowGreen, false);
        b.addBox({-34.0f, 0.0f, -120.0f}, {24.0f, 10.0f, 22.0f}, krelCrimson, true);
        b.addBox({ 34.0f, 0.0f, -120.0f}, {24.0f, 10.0f, 22.0f}, krelCrimson, true);
        Vec3 drives[4] = {{-24, 0, 165}, {-8, 8, 165}, {8, 8, 165}, {24, 0, 165}};
        for (const auto& d : drives) {
            b.addCylinderZ(d, 155.0f, 186.0f, 10.5f, 8.8f, 10, krelDark, krelDark, glowGreen, false);
            m_info[MESH_DESTROYER].engineOffsets.push_back({d.x, d.y, 189.0f});
            m_info[MESH_DESTROYER].engineRadii.push_back(11.0f);
        }
        m_info[MESH_DESTROYER].shieldDomeMounts = {{-28, 22, -45}, {28, 22, -45}};
        m_info[MESH_DESTROYER].turretMounts = {{-32, 22, -110}, {32, 22, -110}, {-28, 24, 25}, {28, 24, 25}};
        b.finalize();
    }

    // 10. KIS SOVEREIGN'S BANE (900m Final Boss Krellian Dreadnought)
    {
        MeshBuilder b{m_meshes[MESH_DREADNOUGHT]};
        // Colossal central core
        b.addLoft({
            MeshBuilder::makeOctRing(-190.0f, 0, 0.0f, 52.0f, 34.0f),
            MeshBuilder::makeOctRing(  10.0f, 0, 0.0f, 76.0f, 44.0f),
            MeshBuilder::makeOctRing( 210.0f, 0, 0.0f, 68.0f, 38.0f),
            MeshBuilder::makeOctRing( 290.0f, 0, 0.0f, 50.0f, 30.0f)
        }, krelBronze, krelDark, krelDark);
        // Dual massive forward siege prongs flanking glowing reactor cavity
        for (float s : {-1.0f, 1.0f}) {
            b.addBox({s * 54.0f, 0.0f, -205.0f}, {22.0f, 22.0f, 145.0f}, krelBronze, true);
            b.addBox({s * 54.0f, 12.0f, -245.0f}, {16.0f, 8.0f, 95.0f}, krelCrimson, true);
            b.addWing({s * 68.0f, 0.0f, -80.0f}, {s * 68.0f, 0.0f, 160.0f},
                      {s * 140.0f, -8.0f, 40.0f}, {s * 130.0f, -8.0f, 200.0f}, 18.0f, 6.0f, krelDark, krelCrimson, false);
        }
        // Central glowing reactor orb/core inside the jaws
        b.addDome({0, -14.0f, -155.0f}, 24.0f, 1.15f, 6, 10, glowGreen);
        b.addDome({0,  14.0f, -155.0f}, 24.0f, -1.15f, 6, 10, glowGreen);
        // Towering bridge citadel
        b.addBox({0, 64.0f, 110.0f}, {28.0f, 32.0f, 48.0f}, krelBronze, true);
        b.addBox({0, 96.0f, 125.0f}, {14.0f, 16.0f, 22.0f}, krelCrimson, true);
        b.addBox({0, 74.0f,  61.5f}, {22.0f,  4.0f,  2.2f}, glowGreen, false);
        // 6 rear drives
        for (int i = -1; i <= 1; ++i) {
            for (int j = -1; j <= 1; j += 2) {
                Vec3 d(static_cast<float>(i) * 26.0f, static_cast<float>(j) * 14.0f, 290.0f);
                b.addCylinderZ(d, 275.0f, 315.0f, 12.5f, 10.5f, 10, krelDark, krelDark, glowGreen, false);
                m_info[MESH_DREADNOUGHT].engineOffsets.push_back({d.x, d.y, 319.0f});
                m_info[MESH_DREADNOUGHT].engineRadii.push_back(14.5f);
            }
        }
        m_info[MESH_DREADNOUGHT].shieldDomeMounts = {
            {-54, 24, -180}, {54, 24, -180}, {-52, 42, 40}, {52, 42, 40}
        };
        m_info[MESH_DREADNOUGHT].turretMounts = {
            {-54, 24, -270}, {54, 24, -270}, {-42, 44, -60}, {42, 44, -60}, {-45, 40, 160}, {45, 40, 160}
        };
        b.finalize();
    }

    // 11. TURRET & SHIELD DOME
    {
        MeshBuilder b{m_meshes[MESH_TURRET]};
        b.addBox({0, 2.0f, 0}, {4.5f, 2.2f, 4.5f}, krelDark, true);
        b.addDome({0, 4.2f, 0}, 3.6f, 0.85f, 5, 8, krelBronze);
        b.addCylinderZ({-1.6f, 5.2f, 0}, -9.5f, 0.5f, 0.7f, 0.8f, 6, krelDark, glowGreen, krelDark, false);
        b.addCylinderZ({ 1.6f, 5.2f, 0}, -9.5f, 0.5f, 0.7f, 0.8f, 6, krelDark, glowGreen, krelDark, false);
        b.finalize();
    }
    {
        MeshBuilder b{m_meshes[MESH_SHIELD_DOME]};
        b.addBox({0, 2.0f, 0}, {9.0f, 2.5f, 9.0f}, krelDark, true);
        b.addDome({0, 4.2f, 0}, 8.2f, 1.0f, 6, 12, glowBlue);
        b.finalize();
    }

    // 12. 3 Sculpted Asteroids
    buildAsteroid(m_meshes[MESH_ASTEROID_A], 101u, 1.0f);
    buildAsteroid(m_meshes[MESH_ASTEROID_B], 207u, 1.0f);
    buildAsteroid(m_meshes[MESH_ASTEROID_C], 331u, 1.0f);

    // 13. First-Person F-88 Saber 3D Cockpit Frame
    // Designed cleanly so >75% center viewport stays open and crisp!
    {
        MeshBuilder b{m_meshes[MESH_COCKPIT]};
        const MatProp cockMat{Vec3(0.06f, 0.08f, 0.10f), 0.18f, 0.82f, 0.0f, 3.0f};
        const MatProp cockTrim{Vec3(0.14f, 0.17f, 0.21f), 0.35f, 0.65f, 0.0f, 2.0f};
        const MatProp cockGlow{Vec3(0.14f, 0.68f, 0.92f), 0.0f, 0.3f, 0.82f, 1.0f};
        const MatProp cockAmber{Vec3(0.95f, 0.56f, 0.16f), 0.0f, 0.3f, 0.72f, 1.0f};

        // Lower curved dash glare-shield (leaves huge open view up to MFDs)
        b.addBox({0.0f, -0.56f, -1.18f}, {1.35f, 0.14f, 0.42f}, cockMat, false);
        b.addBox({0.0f, -0.43f, -1.02f}, {1.25f, 0.025f, 0.06f}, cockTrim, false);
        // Subtle recessed glowing accent strips on dashboard rim
        b.addBox({-0.52f, -0.425f, -0.96f}, {0.22f, 0.010f, 0.015f}, cockGlow, false);
        b.addBox({ 0.52f, -0.425f, -0.96f}, {0.22f, 0.010f, 0.015f}, cockGlow, false);

        // Angled side canopy frame struts framing outer edges of screen
        b.addBeam({-0.96f, -0.48f, -1.02f}, {-0.82f,  0.56f, -1.08f}, 0.038f, cockMat);
        b.addBeam({ 0.96f, -0.48f, -1.02f}, { 0.82f,  0.56f, -1.08f}, 0.038f, cockMat);
        b.addBeam({-0.82f,  0.56f, -1.08f}, {-0.52f,  0.68f, -1.12f}, 0.030f, cockTrim);
        b.addBeam({ 0.82f,  0.56f, -1.08f}, { 0.52f,  0.68f, -1.12f}, 0.030f, cockTrim);
        b.addBeam({-0.52f,  0.68f, -1.12f}, { 0.52f,  0.68f, -1.12f}, 0.026f, cockMat);

        // Side cockpit walls extending slightly backward
        b.addBeam({-1.08f, -0.35f, -0.60f}, {-0.96f, -0.48f, -1.02f}, 0.065f, cockMat);
        b.addBeam({ 1.08f, -0.35f, -0.60f}, { 0.96f, -0.48f, -1.02f}, 0.065f, cockMat);
        b.addBeam({-0.92f,  0.48f, -0.45f}, {-0.82f,  0.56f, -1.08f}, 0.034f, cockMat);
        b.addBeam({ 0.92f,  0.48f, -0.45f}, { 0.82f,  0.56f, -1.08f}, 0.034f, cockMat);

        // Faint amber canopy warning indicator lights on upper corner pillars
        b.addBox({-0.78f, 0.50f, -1.04f}, {0.030f, 0.014f, 0.015f}, cockAmber, false);
        b.addBox({ 0.78f, 0.50f, -1.04f}, {0.030f, 0.014f, 0.015f}, cockAmber, false);

        // Nose cowling peeking right above bottom dash (gives exhilarating Wing Commander cockpit presence!)
        b.addLoft({
            MeshBuilder::makeOctRing(-2.90f, 0.0f, -0.62f, 0.30f, 0.14f),
            MeshBuilder::makeOctRing(-1.45f, 0.0f, -0.50f, 0.62f, 0.22f)
        }, confArmor, confDark, confDark, true, false, false);
        b.addBox({0.0f, -0.39f, -2.05f}, {0.14f, 0.025f, 0.45f}, confAccent, false);

        b.finalize();
    }

    // 14. Shield geodesic sphere (unit radius, scaled per ship)
    buildGeodesicSphere(m_meshes[MESH_SHIELD_SPHERE], 1.0f);
}

} // namespace vw
