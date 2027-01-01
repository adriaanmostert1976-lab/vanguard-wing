#pragma once

#include "math3d.h"
#include <cstdint>
#include <vector>

namespace vw {

enum MeshId : int {
    MESH_SABER = 0,
    MESH_DART,
    MESH_BROADSWORD,
    MESH_CARRIER,
    MESH_FREIGHTER,
    MESH_VIPERA,
    MESH_TALON,
    MESH_GORGON,
    MESH_DESTROYER,
    MESH_DREADNOUGHT,
    MESH_TURRET,
    MESH_SHIELD_DOME,
    MESH_ASTEROID_A,
    MESH_ASTEROID_B,
    MESH_ASTEROID_C,
    MESH_COCKPIT,
    MESH_SHIELD_SPHERE,
    MESH_COUNT
};

struct Vertex {
    Vec3 pos;
    Vec3 normal;
    Vec2 uv;
    Vec3 color;
    // metallic, roughness, emissive, panelScale
    Vec4 material;
};

struct WireSegment {
    Vec3 a;
    Vec3 b;
};

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<WireSegment> wireframe;
    float boundRadius = 1.0f;
};

struct ShipGeometryInfo {
    std::vector<Vec3> muzzleOffsets;
    std::vector<Vec3> engineOffsets;
    std::vector<float> engineRadii;
    std::vector<Vec3> turretMounts;
    std::vector<Vec3> shieldDomeMounts;
};

class MeshLibrary {
public:
    void buildAll();
    const MeshData& get(MeshId id) const { return m_meshes[id]; }
    const ShipGeometryInfo& getInfo(MeshId id) const { return m_info[id]; }

private:
    MeshData m_meshes[MESH_COUNT];
    ShipGeometryInfo m_info[MESH_COUNT];
};

} // namespace vw
