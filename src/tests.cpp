#include "audio.h"
#include "campaign.h"
#include "math3d.h"
#include "meshes.h"
#include "platform.h"
#include "sim.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace vw {

static int g_passed = 0;
static int g_failed = 0;

#define CHECK(cond, msg) do { \
    if (cond) { ++g_passed; } \
    else { ++g_failed; std::printf("FAIL: %s\n", msg); } \
} while (0)

int runAutomatedTests() {
    g_passed = 0;
    g_failed = 0;
    std::printf("=== Vanguard Wing Automated Test Suite ===\n");

    // 1. Math & Quaternion tests
    {
        Quat q = Quat::fromAxisAngle(Vec3(0, 1, 0), PI * 0.5f);
        Vec3 fwd = q.forward();
        CHECK(std::fabs(fwd.x - (-1.0f)) < 1e-3f && std::fabs(fwd.z) < 1e-3f, "Quaternion +90deg yaw maps -Z to -X");
        Mat4 m = q.toMat4();
        Mat4 inv = Mat4::inverse(m);
        Mat4 id = m * inv;
        CHECK(std::fabs(id.m[0] - 1.0f) < 1e-3f && std::fabs(id.m[5] - 1.0f) < 1e-3f && std::fabs(id.m[10] - 1.0f) < 1e-3f,
              "Mat4 inverse restores identity");

        // Ballistic lead intercept accuracy on moving target
        Vec3 sPos(0, 0, 0), sVel(0, 0, 0);
        Vec3 tPos(100, 0, -500), tVel(80, 0, 0);
        float pSpd = 1000.0f;
        bool ok = false;
        Vec3 lead = computeLeadPoint(sPos, sVel, tPos, tVel, pSpd, &ok);
        CHECK(ok, "Lead intercept returns valid solution");
        float tHit = dist(sPos, lead) / pSpd;
        Vec3 tAtHit = tPos + tVel * tHit;
        CHECK(dist(lead, tAtHit) < 0.25f, "Lead intercept matches target future position accurately");
    }

    // 2. Procedural Mesh Integrity
    MeshLibrary meshes;
    meshes.buildAll();
    for (int i = 0; i < MESH_COUNT; ++i) {
        const MeshData& md = meshes.get(static_cast<MeshId>(i));
        CHECK(!md.vertices.empty() && !md.indices.empty() && (md.indices.size() % 3 == 0),
              "Mesh has valid non-empty triangle indices");
        bool validIdx = true;
        for (uint32_t idx : md.indices) {
            if (idx >= md.vertices.size()) { validIdx = false; break; }
        }
        CHECK(validIdx, "All mesh indices in bounds");
        CHECK(md.boundRadius > 0.1f, "Mesh bounding radius positive");
    }
    {
        MeshId checkOutward[] = {MESH_SABER, MESH_CARRIER, MESH_DESTROYER};
        for (MeshId id : checkOutward) {
            const MeshData& md = meshes.get(id);
            float sumDot = 0.0f;
            for (const auto& v : md.vertices) {
                sumDot += dot(v.pos, v.normal);
            }
            float meanDot = md.vertices.empty() ? 0.0f : (sumDot / static_cast<float>(md.vertices.size()));
            CHECK(meanDot > 0.0f, "Mesh normals point outward (mean dot(pos, normal) > 0)");
        }
    }

    // 3. Campaign missions & Ship stats
    const auto& missions = getCampaignMissions();
    CHECK(missions.size() == 5, "Exactly 5 campaign missions defined");
    for (const auto& m : missions) {
        CHECK(!m.title.empty() && !m.navPoints.empty(), "Mission has title and nav waypoints");
    }

    // 4. Simulation: Directional Fore/Aft shields, Capital Shield Generators, Wingman orders
    {
        AudioEngine audio;
        audio.init(true);
        GameSim sim;
        sim.init(&meshes, &audio);
        sim.startCampaignMission(0, true);
        ShipEntity* player = sim.getPlayer();
        CHECK(player != nullptr, "Player spawned in Mission 1");

        if (player) {
            float foreBefore = player->shieldFore;
            float aftBefore = player->shieldAft;
            sim.applyDamageToShip(*player, 35.0f, player->pos + player->rot.forward() * 100.0f);
            CHECK(player->shieldFore < foreBefore && std::fabs(player->shieldAft - aftBefore) < 0.01f,
                  "Frontal hit drains only Fore shield");

            foreBefore = player->shieldFore;
            sim.applyDamageToShip(*player, 25.0f, player->pos - player->rot.forward() * 100.0f);
            CHECK(player->shieldAft < aftBefore && std::fabs(player->shieldFore - foreBefore) < 0.01f,
                  "Rear hit drains only Aft shield");

            // Overflow spills into hull
            float hullBefore = player->hull;
            sim.applyDamageToShip(*player, 200.0f, player->pos + player->rot.forward() * 100.0f);
            CHECK(player->shieldFore == 0.0f && player->hull < hullBefore,
                  "Shield overflow damages hull");

            // Wingman radio order transition
            sim.issueWingmanOrder(ORDER_ATTACK_MY_TARGET);
            CHECK(sim.squadOrder == ORDER_ATTACK_MY_TARGET, "Wingman order updates squadOrder");
            sim.setPowerPreset(PWR_WEAPONS);
            CHECK(sim.powerPreset == PWR_WEAPONS, "Power preset updates to WEAPONS");
        }

        // Mission 4 Capital ship shield generator protection check
        sim.startCampaignMission(3, true);
        ShipEntity* warclaw = nullptr;
        for (auto& s : sim.ships) {
            if (s.shipClass == CLASS_DESTROYER) { warclaw = &s; break; }
        }
        CHECK(warclaw != nullptr && sim.countAliveShieldGens(*warclaw) == 2,
              "Mission 4 KIS Warclaw spawns with 2 Shield Generators");
        if (warclaw) {
            float shBefore = warclaw->shieldFore;
            sim.applyDamageToShip(*warclaw, 100.0f, warclaw->pos + warclaw->rot.forward() * 200.0f);
            CHECK(shBefore - warclaw->shieldFore < 25.0f,
                  "Active Shield Generators drastically reduce capital ship damage");
        }

        // Skirmish initialization
        sim.startSkirmish(1, CLASS_DART, 2);
        CHECK(sim.isSkirmish && sim.countActiveHostiles() > 0 && sim.getPlayer() && sim.getPlayer()->shipClass == CLASS_DART,
              "Skirmish launches with selected ship and enemy wave");
    }

    // 5. Procedural 48kHz Audio Synthesizer stability test
    {
        AudioEngine audio;
        audio.init(true);
        for (int s = 0; s < SFX_COUNT; ++s) {
            audio.playSFX(static_cast<SoundId>(s), 0.5f, 0.0f, 1.0f);
        }
        audio.setEngineState(0.8f, true, 0.9f, true);
        std::vector<float> buf(2048 * 2, 0.0f);
        audio.mixBlock(buf.data(), 2048);
        bool finiteOk = true;
        float peak = 0.0f;
        for (float sample : buf) {
            if (!std::isfinite(sample) || std::fabs(sample) > 1.05f) finiteOk = false;
            if (std::fabs(sample) > peak) peak = std::fabs(sample);
        }
        CHECK(finiteOk && peak > 0.05f, "Procedural audio produces bounded, non-silent stereo signal");
    }

    std::printf("Tests passed: %d, failed: %d\n", g_passed, g_failed);
    return (g_failed == 0) ? 0 : 1;
}

} // namespace vw
