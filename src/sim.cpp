#include "sim.h"
#include "font_hud.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>

namespace vw {

namespace {

static constexpr float MAX_PARTICLES_ULTRA = 7000;
static constexpr float MAX_PARTICLES_HIGH  = 3500;
static constexpr float MAX_PARTICLES_BAL   = 1800;

static void addBillboardQuad(std::vector<FXQuad>& out, const Vec3& pos, const Vec3& camRight,
                             const Vec3& camUp, float halfSize, const Vec4& color, float mode) {
    Vec3 r = camRight * halfSize;
    Vec3 u = camUp * halfSize;
    out.push_back({pos - r - u, pos + r - u, pos + r + u, pos - r + u, color, mode});
}

static void addBeamQuad(std::vector<FXQuad>& out, const Vec3& tail, const Vec3& head,
                        const Vec3& camPos, float halfWidth, const Vec4& color, float mode = 1.0f) {
    Vec3 dir = head - tail;
    if (dir.lengthSq() < 1e-4f) return;
    Vec3 mid = (tail + head) * 0.5f;
    Vec3 toCam = (camPos - mid).normalized(Vec3(0, 1, 0));
    Vec3 side = cross(dir.normalized(), toCam).normalized(Vec3(1, 0, 0)) * halfWidth;
    out.push_back({tail - side, head - side, head + side, tail + side, color, mode});
}

} // namespace

GameSim::GameSim() {
    activeMission = getCampaignMissions()[0];
    activeSector = activeMission.visuals;
}

void GameSim::init(const MeshLibrary* meshes, AudioEngine* audio) {
    m_meshes = meshes;
    m_audio = audio;
    loadProfile();
    enterTitleMode();
}

void GameSim::loadProfile() {
    std::ifstream f("vanguard_profile.cfg");
    if (!f) return;
    f >> profile.bestSkirmishScore >> profile.bestSkirmishWave
      >> profile.missionsCompleted >> profile.totalKills;
}

void GameSim::saveProfile() const {
    std::ofstream f("vanguard_profile.cfg");
    if (!f) return;
    f << profile.bestSkirmishScore << ' ' << profile.bestSkirmishWave << ' '
      << profile.missionsCompleted << ' ' << profile.totalKills << '\n';
}

ShipEntity* GameSim::getPlayer() { return findShip(playerId); }
const ShipEntity* GameSim::getPlayer() const { return findShip(playerId); }

ShipEntity* GameSim::findShip(int id) {
    for (auto& s : ships) {
        if (s.id == id) return &s;
    }
    return nullptr;
}

const ShipEntity* GameSim::findShip(int id) const {
    for (const auto& s : ships) {
        if (s.id == id) return &s;
    }
    return nullptr;
}

int GameSim::countActiveHostiles() const {
    int c = 0;
    for (const auto& s : ships) {
        if (s.alive && s.faction == FACTION_KRELL) ++c;
    }
    return c;
}

int GameSim::countAliveShieldGens(const ShipEntity& cap) const {
    int c = 0;
    for (const auto& ss : cap.subsystems) {
        if (ss.alive && ss.isShieldGen) ++c;
    }
    return c;
}

bool GameSim::checkCurrentNavCleared() const {
    if (isSkirmish) return countActiveHostiles() == 0;
    for (const auto& s : ships) {
        if (s.alive && s.faction == FACTION_KRELL && s.isObjective) return false;
    }
    return countActiveHostiles() == 0;
}

void GameSim::pushRadio(const std::string& speaker, const std::string& text, const Vec3& color, float duration) {
    if (radioQueue.size() >= 4) radioQueue.erase(radioQueue.begin());
    radioQueue.push_back({speaker, text, color, duration, duration});
    if (m_audio) m_audio->playSFX(SFX_RADIO_BEEP, 0.45f);
}

void GameSim::setPowerPreset(PowerPreset p) {
    powerPreset = p;
    if (m_audio) m_audio->playSFX(SFX_UI_CLICK, 0.4f, 0.0f, 1.15f);
}

void GameSim::issueWingmanOrder(WingmanOrder order) {
    squadOrder = order;
    int aliveCount = 0;
    std::string responder = "VALKYRIE";
    for (auto& s : ships) {
        if (s.alive && s.isWingman) {
            s.order = order;
            if (order == ORDER_ATTACK_MY_TARGET && lockedTargetId != -1) {
                s.aiTargetId = lockedTargetId;
            }
            responder = s.callsign;
            ++aliveCount;
        }
    }
    if (aliveCount > 0) {
        switch (order) {
            case ORDER_ATTACK_MY_TARGET: pushRadio(responder, "Roger! Engaging your target!", Vec3(0.32f, 0.92f, 0.55f), 4.0f); break;
            case ORDER_FORM_ON_ME:       pushRadio(responder, "Copy that, forming on your wing.", Vec3(0.32f, 0.92f, 0.55f), 4.0f); break;
            case ORDER_BREAK_AND_ATTACK: pushRadio(responder, "Breaking free! Weapons hot!", Vec3(0.32f, 0.92f, 0.55f), 4.0f); break;
            case ORDER_RETURN_BASE:      pushRadio(responder, "Acknowledged, returning to TCS Sovereign.", Vec3(0.32f, 0.92f, 0.55f), 4.0f); break;
        }
    } else {
        pushRadio("COMMS", "No active wingmen in range.", Vec3(0.95f, 0.72f, 0.25f), 3.0f);
    }
}

ShipEntity& GameSim::spawnShip(ShipClass cls, Faction faction, const std::string& callsign,
                               const Vec3& pos, const Quat& rot, bool isAce, bool isObjective) {
    const ShipStats& st = getShipStats(cls);
    ShipEntity e;
    e.id = m_nextEntityId++;
    e.shipClass = cls;
    e.faction = faction;
    e.callsign = callsign;
    e.pos = pos;
    e.rot = rot.normalized();
    e.isAce = isAce;
    e.isObjective = isObjective;

    float aceMult = isAce ? 1.45f : 1.0f;
    float diffMult = (faction == FACTION_KRELL && !isSkirmish) ? 1.0f
                   : (faction == FACTION_KRELL ? (0.85f + 0.20f * settings.difficulty) : 1.0f);
    e.maxShieldFore = st.maxShieldFore * aceMult * diffMult;
    e.maxShieldAft = st.maxShieldAft * aceMult * diffMult;
    e.shieldFore = e.maxShieldFore;
    e.shieldAft = e.maxShieldAft;
    e.maxHull = st.maxHull * aceMult * diffMult;
    e.hull = e.maxHull;
    e.weaponEnergy = st.weaponEnergyMax;
    e.afterburnerFuel = st.afterburnerMax;
    e.throttle = st.isCapital ? 0.25f : 0.65f;
    e.vel = e.rot.forward() * (st.maxSpeed * e.throttle);
    e.aiGoalOffset = m_rng.unitVec() * 85.0f;

    if (m_meshes) {
        const auto& info = m_meshes->getInfo(st.mesh);
        int subId = 1;
        for (const auto& off : info.shieldDomeMounts) {
            SubSystem ss;
            ss.id = subId++;
            ss.isShieldGen = true;
            ss.localOffset = off;
            ss.maxHp = (cls == CLASS_DREADNOUGHT) ? 220.0f : 170.0f;
            ss.hp = ss.maxHp;
            e.subsystems.push_back(ss);
        }
        for (const auto& off : info.turretMounts) {
            SubSystem ss;
            ss.id = subId++;
            ss.isShieldGen = false;
            ss.localOffset = off;
            ss.maxHp = 95.0f;
            ss.hp = ss.maxHp;
            ss.fireTimer = m_rng.range(0.5f, 2.2f);
            e.subsystems.push_back(ss);
        }
    }

    ships.push_back(e);
    return ships.back();
}

void GameSim::spawnAsteroids(float density, const Vec3& center, uint32_t seed) {
    asteroids.clear();
    if (density <= 0.01f) return;
    Rng r(seed);
    int count = static_cast<int>(18.0f + density * 38.0f);
    for (int i = 0; i < count; ++i) {
        Asteroid a;
        Vec3 dir = r.unitVec();
        float distR = r.range(360.0f, 2200.0f);
        a.pos = center + dir * distR;
        // Keep central launch lane clear
        if (std::fabs(a.pos.x - center.x) < 150.0f && std::fabs(a.pos.y - center.y) < 150.0f &&
            a.pos.z < center.z + 250.0f && a.pos.z > center.z - 950.0f) {
            a.pos.x += (a.pos.x >= center.x ? 260.0f : -260.0f);
        }
        a.rot = Quat::fromAxisAngle(r.unitVec(), r.range(0.0f, TWO_PI));
        a.spinAxis = r.unitVec();
        a.spinSpeed = r.range(0.04f, 0.24f);
        a.radius = r.range(18.0f, 68.0f);
        a.mesh = static_cast<MeshId>(MESH_ASTEROID_A + (i % 3));
        asteroids.push_back(a);
    }
}

void GameSim::enterTitleMode() {
    mode = MODE_TITLE;
    isSkirmish = false;
    m_useCaptureCam = false;
    ships.clear();
    projectiles.clear();
    decoys.clear();
    particles.clear();
    radioQueue.clear();
    activeSector = getSectorVisuals(0);
    spawnAsteroids(0.45f, Vec3(0, 0, -400), 77u);

    ShipEntity& carrier = spawnShip(CLASS_CARRIER, FACTION_CONFED, "TCS SOVEREIGN",
                                    Vec3(0, -30, -320), Quat::fromAxisAngle(Vec3(0, 1, 0), 0.55f));
    carrier.throttle = 0.08f;
    carrier.vel = carrier.rot.forward() * 4.0f;

    ShipEntity& f1 = spawnShip(CLASS_SABER, FACTION_CONFED, "VANGUARD-1", Vec3(145, 38, -220),
                               Quat::fromAxisAngle(Vec3(0, 1, 0), 0.55f));
    f1.throttle = 0.35f;
    ShipEntity& f2 = spawnShip(CLASS_DART, FACTION_CONFED, "VALKYRIE", Vec3(188, 26, -180),
                               Quat::fromAxisAngle(Vec3(0, 1, 0), 0.55f));
    f2.throttle = 0.35f;
    playerId = -1;
}

void GameSim::startCampaignMission(int missionIdx, bool skipBriefing) {
    const auto& missions = getCampaignMissions();
    currentMissionIdx = clampi(missionIdx, 0, static_cast<int>(missions.size()) - 1);
    activeMission = missions[currentMissionIdx];
    activeSector = activeMission.visuals;
    isSkirmish = false;
    m_useCaptureCam = false;
    if (skipBriefing) {
        launchCurrentMission();
    } else {
        mode = MODE_BRIEFING;
    }
}

void GameSim::launchCurrentMission() {
    mode = MODE_PLAYING;
    isSkirmish = false;
    m_useCaptureCam = false;
    currentNavIdx = 0;
    m_missionElapsed = 0.0f;
    m_endCheckTimer = 0.0f;
    navClearAnnounced = false;
    shieldGenWarned = false;
    lastStats = MissionStats{};
    lockedTargetId = -1;
    lockProgress = 0.0f;
    missileLocked = false;
    incomingMissileAlert = false;
    powerPreset = PWR_BALANCED;
    squadOrder = ORDER_BREAK_AND_ATTACK;
    selectedMissile = (activeMission.playerTorpedoes >= 4) ? MSL_TORPEDO : MSL_HEATSEEK;
    missileAmmo[MSL_HEATSEEK] = 6;
    missileAmmo[MSL_IMAGEREC] = 4;
    missileAmmo[MSL_TORPEDO] = activeMission.playerTorpedoes;
    decoyAmmo = 8;

    ships.clear();
    projectiles.clear();
    decoys.clear();
    particles.clear();
    radioQueue.clear();

    const NavPointDef& nav = activeMission.navPoints[0];
    ShipEntity& p = spawnShip(activeMission.playerShip, FACTION_CONFED, "VANGUARD-1",
                              nav.position + Vec3(0, 14, 160), Quat::identity());
    p.isPlayer = true;
    p.throttle = 0.65f;
    playerId = p.id;
    lastStats.wingmenTotal = activeMission.wingmanCount;

    spawnNavWave(nav, true);
    spawnAsteroids(activeSector.asteroidDensity, nav.position, 1000u + static_cast<uint32_t>(currentMissionIdx * 71));
    launchSequenceTimer = nav.hasCarrier ? 3.0f : 0.0f;
    if (nav.hasCarrier && m_audio) m_audio->playSFX(SFX_AFTERBURNER, 0.7f);
    cycleTarget(true);
}

void GameSim::spawnNavWave(const NavPointDef& nav, bool placePlayerInCarrier) {
    ShipEntity* p = getPlayer();
    if (!p) return;

    if (nav.hasCarrier) {
        ShipEntity& carrier = spawnShip(CLASS_CARRIER, FACTION_CONFED, "TCS SOVEREIGN",
                                        nav.position + Vec3(0, 0, 290), Quat::identity());
        carrier.throttle = 0.12f;
        carrier.vel = carrier.rot.forward() * 5.0f;
        if (placePlayerInCarrier) {
            p->pos = carrier.pos + Vec3(0, 15.0f, -80.0f);
            p->vel = carrier.rot.forward() * 340.0f;
            p->afterburner = true;
        }
    }

    // Spawn wingmen at mission start (on subsequent nav jumps keep surviving wingmen!)
    if (placePlayerInCarrier) {
        for (int i = 0; i < activeMission.wingmanCount; ++i) {
            ShipClass wc = (i == 0) ? CLASS_DART : CLASS_SABER;
            std::string name = (i < static_cast<int>(activeMission.wingmanCallsigns.size()))
                ? activeMission.wingmanCallsigns[i] : "WING-" + std::to_string(i + 1);
            Vec3 off((i == 0 ? -48.0f : 48.0f), 8.0f, 35.0f);
            ShipEntity& wm = spawnShip(wc, FACTION_CONFED, name, p->pos + off, Quat::identity());
            wm.isWingman = true;
            wm.order = squadOrder;
        }
    }

    for (const auto& sp : nav.spawns) {
        Quat rot = (sp.faction == FACTION_KRELL)
            ? Quat::lookRotation(Vec3(0, 0, 1), Vec3(0, 1, 0))
            : Quat::identity();
        spawnShip(sp.shipClass, sp.faction, sp.callsign, nav.position + sp.localOffset, rot, sp.isAce, sp.isObjective);
    }

    if (!nav.entryRadio.empty()) {
        Vec3 rc = (nav.entrySpeaker == "BLOODFANG") ? Vec3(1.0f, 0.28f, 0.22f) : Vec3(0.32f, 0.88f, 1.0f);
        pushRadio(nav.entrySpeaker, nav.entryRadio, rc, 6.5f);
    }
}

void GameSim::startSkirmish(int sectorIdx, ShipClass playerShip, int difficulty) {
    mode = MODE_PLAYING;
    isSkirmish = true;
    m_useCaptureCam = false;
    settings.skirmishSector = clampi(sectorIdx, 0, 4);
    settings.skirmishShip = clampi(static_cast<int>(playerShip), CLASS_SABER, CLASS_BROADSWORD);
    settings.difficulty = clampi(difficulty, 0, 2);
    activeSector = getSectorVisuals(settings.skirmishSector);
    skirmishWave = 1;
    skirmishScore = 0;
    m_missionElapsed = 0.0f;
    m_waveClearDelay = 0.0f;
    lastStats = MissionStats{};
    lockedTargetId = -1;
    missileAmmo[MSL_HEATSEEK] = 8;
    missileAmmo[MSL_IMAGEREC] = 6;
    missileAmmo[MSL_TORPEDO] = (playerShip == CLASS_BROADSWORD) ? 8 : 4;
    decoyAmmo = 10;

    ships.clear();
    projectiles.clear();
    decoys.clear();
    particles.clear();
    radioQueue.clear();

    ShipEntity& p = spawnShip(playerShip, FACTION_CONFED, "VANGUARD-1", Vec3(0, 0, 0), Quat::identity());
    p.isPlayer = true;
    playerId = p.id;
    ShipEntity& wm = spawnShip(CLASS_DART, FACTION_CONFED, "VALKYRIE", Vec3(-52, 8, 40), Quat::identity());
    wm.isWingman = true;
    lastStats.wingmenTotal = 1;

    spawnAsteroids(activeSector.asteroidDensity, Vec3(0, 0, 0), 4242u + static_cast<uint32_t>(sectorIdx * 31));
    spawnSkirmishWave(1);
    cycleTarget(true);
}

void GameSim::spawnSkirmishWave(int wave) {
    ShipEntity* p = getPlayer();
    Vec3 center = p ? p->pos : Vec3(0, 0, 0);
    int fighters = 2 + std::min(wave, 6);
    for (int i = 0; i < fighters; ++i) {
        ShipClass cls = (i % 3 == 0 && wave >= 2) ? CLASS_TALON : ((i % 4 == 0 && wave >= 3) ? CLASS_GORGON : CLASS_VIPERA);
        Vec3 off(m_rng.range(-480, 480), m_rng.range(-120, 140), m_rng.range(-1150, -680));
        spawnShip(cls, FACTION_KRELL, "KRELL-" + std::to_string(wave) + "-" + std::to_string(i + 1),
                  center + off, Quat::lookRotation(Vec3(0, 0, 1)), (wave >= 3 && i == 0), true);
    }
    if (wave % 4 == 0) {
        ShipClass boss = (wave >= 8) ? CLASS_DREADNOUGHT : CLASS_DESTROYER;
        std::string bName = (boss == CLASS_DREADNOUGHT) ? "KIS DREADNOUGHT" : "KIS DESTROYER";
        spawnShip(boss, FACTION_KRELL, bName, center + Vec3(0, 20, -1050),
                  Quat::lookRotation(Vec3(0, 0, 1)), false, true);
        pushRadio("CAG VANCE", "Warning! Capital warship dropped out of warp!", Vec3(1.0f, 0.35f, 0.25f), 5.5f);
    } else {
        pushRadio("TAC-NET", "Skirmish Wave " + std::to_string(wave) + " incoming!", Vec3(0.32f, 0.88f, 1.0f), 4.0f);
    }
}

void GameSim::triggerNavJump() {
    if (isSkirmish || warpTimer > 0.0f) return;
    if (currentNavIdx + 1 >= static_cast<int>(activeMission.navPoints.size())) return;
    warpTimer = 2.2f;
    navClearAnnounced = false;
    if (m_audio) m_audio->playSFX(SFX_WARP_JUMP, 0.8f);
    pushRadio("AUTOPILOT", "Engaging jump drive to " + activeMission.navPoints[currentNavIdx + 1].label + "...",
              Vec3(0.32f, 0.88f, 1.0f), 3.0f);
}

void GameSim::applyDamageToShip(ShipEntity& target, float amount, const Vec3& hitFromWorldPos,
                                bool isTorpedo, int attackerId) {
    if (!target.alive || target.exploding || amount <= 0.0f) return;

    const ShipStats& st = getShipStats(target.shipClass);
    float dmg = amount;

    // Capital ships heavily reduce hull damage while Shield Generators remain online
    if (st.isCapital) {
        int aliveGens = countAliveShieldGens(target);
        if (aliveGens > 0) {
            dmg *= 0.15f;
            if (attackerId == playerId && !shieldGenWarned) {
                shieldGenWarned = true;
                pushRadio("CAG VANCE", "Shields are holding! Target the glowing Shield Generator domes first!",
                          Vec3(1.0f, 0.72f, 0.20f), 6.0f);
            }
        } else if (isTorpedo) {
            dmg *= 3.0f;
        }
    }

    // Directional Fore / Aft shield routing
    Vec3 toHit = (hitFromWorldPos - target.pos).normalized(Vec3(0, 0, -1));
    bool isFore = (dot(toHit, target.rot.forward()) >= 0.0f);
    float& sh = isFore ? target.shieldFore : target.shieldAft;
    bool hitShield = (sh > 0.0f);

    if (hitShield) {
        target.shieldFlashTimer = 0.60f;
        target.shieldImpactDir = target.rot.conjugate().rotate(toHit).normalized();
        float absorbed = std::min(sh, dmg);
        sh -= absorbed;
        dmg -= absorbed;
        if (target.isPlayer && m_audio) {
            m_audio->playSFX(SFX_SHIELD_HIT, 0.65f);
            damageFlashTimer = std::max(damageFlashTimer, 0.28f);
            uiRumbleLow = std::max(uiRumbleLow, 0.45f);
            screenShake = std::max(screenShake, 0.25f);
        }
    }

    if (dmg > 0.0f) {
        target.hull -= dmg;
        target.hullHitFlash = 0.22f;
        if (target.isPlayer) {
            lastStats.damageTaken += static_cast<int>(dmg);
            damageFlashTimer = std::max(damageFlashTimer, 0.45f);
            screenShake = std::max(screenShake, 0.45f);
            uiRumbleLow = std::max(uiRumbleLow, 0.75f);
            if (m_audio) m_audio->playSFX(SFX_HULL_HIT, 0.75f);
        }
    }

    if (attackerId == playerId) {
        hitMarkerTimer = 0.18f;
        if (m_audio) m_audio->playSFX(SFX_HIT_CONFIRM, 0.35f);
    }

    if (target.hull <= 0.0f) {
        target.hull = 0.0f;
        if (st.isCapital) {
            target.exploding = true;
            target.dyingTimer = 2.6f;
            spawnExplosion(target.pos, 95.0f, true);
            if (m_audio) m_audio->playSFX(SFX_EXPLOSION_CAPITAL, 1.0f);
            pushRadio("TAC-NET", target.callsign + " reactor breach! Stand clear!", Vec3(1.0f, 0.72f, 0.20f), 4.5f);
        } else {
            target.alive = false;
            spawnExplosion(target.pos, st.collisionRadius * 2.4f, false);
            if (m_audio) {
                float pan = 0.0f;
                if (const ShipEntity* p = getPlayer()) {
                    pan = clampf(dot((target.pos - p->pos).normalized(), p->rot.right()), -1.0f, 1.0f);
                }
                m_audio->playSFX(SFX_EXPLOSION_SMALL, 0.85f, pan);
            }
        }
        if (target.faction == FACTION_KRELL) {
            lastStats.kills++;
            profile.totalKills++;
            if (isSkirmish) {
                skirmishScore += st.scoreValue * (target.isAce ? 2 : 1);
            }
            if (target.id == lockedTargetId) {
                lockedTargetId = -1;
                cycleTarget(true);
            }
            if (attackerId == playerId) uiRumbleHigh = std::max(uiRumbleHigh, 0.6f);
        } else if (target.isWingman) {
            pushRadio("CAG VANCE", "We lost " + target.callsign + "! Stay sharp, Vanguard!", Vec3(1.0f, 0.28f, 0.22f), 5.0f);
        }
    }
}

void GameSim::spawnExplosion(const Vec3& pos, float scale, bool isCapital) {
    // Expanding shockwave ring
    Particle ring;
    ring.pos = pos;
    ring.color = isCapital ? Vec3(1.0f, 0.68f, 0.28f) : Vec3(1.0f, 0.56f, 0.20f);
    ring.size = scale * 0.4f;
    ring.endSize = scale * 4.4f;
    ring.alpha = 1.4f;
    ring.life = isCapital ? 1.4f : 0.65f;
    ring.maxLife = ring.life;
    ring.mode = 2.0f;
    particles.push_back(ring);

    // Core incandescent fireball clouds
    int fireCount = isCapital ? 42 : 16;
    for (int i = 0; i < fireCount; ++i) {
        Particle p;
        p.pos = pos + m_rng.unitVec() * (scale * 0.35f);
        p.vel = m_rng.unitVec() * m_rng.range(8.0f, scale * 1.4f);
        float t = m_rng.nextFloat();
        p.color = lerp(Vec3(1.0f, 0.92f, 0.62f), Vec3(1.0f, 0.28f, 0.06f), t);
        p.size = scale * m_rng.range(0.45f, 1.15f);
        p.endSize = scale * m_rng.range(1.6f, 3.2f);
        p.alpha = isCapital ? 1.8f : 1.5f;
        p.life = m_rng.range(0.45f, isCapital ? 2.2f : 1.0f);
        p.maxLife = p.life;
        p.mode = 0.0f;
        particles.push_back(p);
    }

    // High-velocity glowing sparks
    int sparkCount = isCapital ? 110 : 48;
    for (int i = 0; i < sparkCount; ++i) {
        Particle p;
        p.pos = pos;
        p.vel = m_rng.unitVec() * m_rng.range(scale * 1.8f, scale * 5.8f);
        p.color = Vec3(1.0f, m_rng.range(0.55f, 0.92f), 0.25f);
        p.size = scale * m_rng.range(0.06f, 0.16f);
        p.endSize = 0.2f;
        p.alpha = 2.2f;
        p.life = m_rng.range(0.4f, isCapital ? 2.1f : 1.1f);
        p.maxLife = p.life;
        p.mode = 0.0f;
        particles.push_back(p);
    }
}

void GameSim::fireWeapon(ShipEntity& s, bool secondary) {
    const ShipStats& st = getShipStats(s.shipClass);
    if (!secondary) {
        if (s.gunCooldown > 0.0f) return;
        float eCost = s.quadGuns ? 7.0f : 3.8f;
        if (s.weaponEnergy < eCost) return;
        s.weaponEnergy -= eCost;
        s.gunCooldown = st.gunCooldown * (s.quadGuns ? 1.25f : 1.0f);

        std::vector<Vec3> muzzles;
        if (m_meshes) muzzles = m_meshes->getInfo(st.mesh).muzzleOffsets;
        if (muzzles.empty()) muzzles = {{-2.5f, 0, -3.0f}, {2.5f, 0, -3.0f}};

        std::vector<Vec3> useMuzzles;
        if (s.quadGuns && muzzles.size() >= 4) {
            useMuzzles = muzzles;
        } else {
            int i0 = s.gunBarrelToggle % static_cast<int>(muzzles.size());
            int i1 = (s.gunBarrelToggle + 1) % static_cast<int>(muzzles.size());
            useMuzzles.push_back(muzzles[i0]);
            if (muzzles.size() > 1 && i1 != i0) useMuzzles.push_back(muzzles[i1]);
            s.gunBarrelToggle = (s.gunBarrelToggle + 2) % std::max(1, static_cast<int>(muzzles.size()));
        }

        // Slight convergence toward locked target or boresight 750m out
        Vec3 aimPoint = s.pos + s.rot.forward() * 750.0f;
        if (s.isPlayer && lockedTargetId != -1) {
            if (const ShipEntity* tgt = findShip(lockedTargetId)) {
                if (tgt->alive && dot((tgt->pos - s.pos).normalized(), s.rot.forward()) > 0.85f) {
                    aimPoint = tgt->pos;
                }
            }
        } else if (!s.isPlayer && s.aiTargetId != -1) {
            if (const ShipEntity* tgt = findShip(s.aiTargetId)) {
                if (tgt->alive) {
                    aimPoint = computeLeadPoint(s.pos, s.vel, tgt->pos, tgt->vel, st.gunSpeed);
                }
            }
        }

        for (const auto& off : useMuzzles) {
            Vec3 wp = s.pos + s.rot.rotate(off);
            Vec3 dir = (aimPoint - wp).normalized(s.rot.forward());
            Projectile pr;
            pr.id = m_nextProjId++;
            pr.ownerId = s.id;
            pr.faction = s.faction;
            pr.pos = wp;
            pr.prevPos = wp;
            pr.vel = s.vel * 0.35f + dir * st.gunSpeed;
            pr.damage = st.gunDamage;
            pr.radius = 2.6f;
            pr.life = 2.2f;
            pr.maxLife = pr.life;
            pr.color = (s.faction == FACTION_CONFED)
                ? (s.quadGuns ? Vec3(0.32f, 0.90f, 1.0f) : Vec3(0.28f, 0.72f, 1.0f))
                : Vec3(1.0f, 0.24f, 0.16f);
            if (s.shipClass == CLASS_TALON && s.isAce) pr.color = Vec3(0.26f, 1.0f, 0.45f);
            projectiles.push_back(pr);
            if (s.isPlayer) lastStats.shotsFired++;
        }

        if (m_audio) {
            if (s.isPlayer) {
                m_audio->playSFX(s.quadGuns ? SFX_TACHYON : SFX_LASER_PLAYER, 0.55f);
                uiRumbleHigh = std::max(uiRumbleHigh, s.quadGuns ? 0.28f : 0.14f);
            } else if (const ShipEntity* p = getPlayer()) {
                float d = dist(s.pos, p->pos);
                if (d < 1200.0f) {
                    float vol = (1.0f - d / 1200.0f) * 0.28f;
                    float pan = clampf(dot((s.pos - p->pos).normalized(), p->rot.right()), -1.0f, 1.0f);
                    m_audio->playSFX(SFX_LASER_ENEMY, vol, pan);
                }
            }
        }
    } else {
        // Missile / Torpedo launch
        if (s.missileCooldown > 0.0f) return;
        if (s.isPlayer && missileAmmo[selectedMissile] <= 0) return;

        Projectile m;
        m.id = m_nextProjId++;
        m.ownerId = s.id;
        m.faction = s.faction;
        m.isMissile = true;
        m.missileType = s.isPlayer ? selectedMissile : MSL_HEATSEEK;
        m.targetId = s.isPlayer ? (missileLocked ? lockedTargetId : -1) : s.aiTargetId;
        m.pos = s.pos + s.rot.rotate(Vec3(0, -1.6f, -4.0f));
        m.prevPos = m.pos;
        float spd = (m.missileType == MSL_TORPEDO) ? 390.0f : 560.0f;
        m.vel = s.vel * 0.5f + s.rot.forward() * spd;
        m.damage = (m.missileType == MSL_TORPEDO) ? 260.0f : (m.missileType == MSL_IMAGEREC ? 110.0f : 80.0f);
        m.radius = (m.missileType == MSL_TORPEDO) ? 6.5f : 4.2f;
        m.life = (m.missileType == MSL_TORPEDO) ? 10.0f : 6.5f;
        m.maxLife = m.life;
        m.turnRate = (m.missileType == MSL_TORPEDO) ? 1.1f : (m.missileType == MSL_IMAGEREC ? 3.2f : 2.5f);
        m.color = (m.missileType == MSL_TORPEDO) ? Vec3(0.32f, 0.96f, 1.0f)
                : ((s.faction == FACTION_CONFED) ? Vec3(1.0f, 0.80f, 0.25f) : Vec3(1.0f, 0.22f, 0.16f));
        projectiles.push_back(m);

        s.missileCooldown = 1.1f;
        if (s.isPlayer) {
            missileAmmo[selectedMissile]--;
            lastStats.missilesFired++;
            lockProgress = 0.0f;
            missileLocked = false;
            uiRumbleLow = std::max(uiRumbleLow, 0.45f);
        }
        if (m_audio) m_audio->playSFX(SFX_MISSILE_LAUNCH, s.isPlayer ? 0.78f : 0.40f);
    }
}

void GameSim::fireTurret(ShipEntity& cap, SubSystem& ss, ShipEntity& target) {
    Vec3 wp = cap.pos + cap.rot.rotate(ss.localOffset) + Vec3(0, 4.0f, 0);
    Vec3 lead = computeLeadPoint(wp, cap.vel, target.pos, target.vel, 720.0f);
    Vec3 dir = (lead - wp).normalized();
    Projectile pr;
    pr.id = m_nextProjId++;
    pr.ownerId = cap.id;
    pr.faction = cap.faction;
    pr.isTurretShot = true;
    pr.pos = wp;
    pr.prevPos = wp;
    pr.vel = dir * 720.0f;
    pr.damage = (cap.faction == FACTION_CONFED) ? 18.0f : 14.0f;
    pr.radius = 3.6f;
    pr.life = 3.2f;
    pr.maxLife = 3.2f;
    pr.color = (cap.faction == FACTION_CONFED) ? Vec3(0.30f, 0.86f, 1.0f) : Vec3(0.30f, 1.0f, 0.42f);
    projectiles.push_back(pr);
}

void GameSim::cycleTarget(bool hostileOnly) {
    const ShipEntity* p = getPlayer();
    if (!p) return;
    std::vector<int> cands;
    for (const auto& s : ships) {
        if (!s.alive || s.isPlayer) continue;
        if (hostileOnly && s.faction != FACTION_KRELL) continue;
        cands.push_back(s.id);
    }
    if (cands.empty()) {
        lockedTargetId = -1;
        return;
    }
    auto it = std::find(cands.begin(), cands.end(), lockedTargetId);
    if (it == cands.end()) lockedTargetId = cands[0];
    else lockedTargetId = cands[(static_cast<size_t>(it - cands.begin()) + 1) % cands.size()];
    lockProgress = 0.0f;
    missileLocked = false;
}

void GameSim::updateShipPhysics(ShipEntity& s, float dt) {
    const ShipStats& st = getShipStats(s.shipClass);
    s.gunCooldown = std::max(0.0f, s.gunCooldown - dt);
    s.missileCooldown = std::max(0.0f, s.missileCooldown - dt);
    s.shieldFlashTimer = std::max(0.0f, s.shieldFlashTimer - dt);
    s.hullHitFlash = std::max(0.0f, s.hullHitFlash - dt);

    // Power allocation multipliers for player
    float wpnRegMult = 1.0f, shdRegMult = 1.0f, spdMult = 1.0f;
    if (s.isPlayer) {
        if (powerPreset == PWR_WEAPONS) { wpnRegMult = 1.65f; shdRegMult = 0.65f; spdMult = 0.90f; }
        else if (powerPreset == PWR_SHIELDS) { wpnRegMult = 0.70f; shdRegMult = 1.75f; spdMult = 0.90f; }
        else if (powerPreset == PWR_ENGINES) { wpnRegMult = 0.75f; shdRegMult = 0.70f; spdMult = 1.22f; }
    }

    s.weaponEnergy = std::min(st.weaponEnergyMax, s.weaponEnergy + st.weaponRegen * wpnRegMult * dt);
    s.shieldFore = std::min(s.maxShieldFore, s.shieldFore + st.shieldRegen * shdRegMult * dt);
    s.shieldAft  = std::min(s.maxShieldAft,  s.shieldAft  + st.shieldRegen * shdRegMult * dt);

    if (s.afterburner && s.afterburnerFuel > 0.5f) {
        s.afterburnerFuel = std::max(0.0f, s.afterburnerFuel - 24.0f * dt);
    } else {
        s.afterburner = false;
        s.afterburnerFuel = std::min(st.afterburnerMax, s.afterburnerFuel + 12.0f * spdMult * dt);
    }

    // Rotate quaternion from local angular velocities (pitch=X, yaw=Y, roll=Z)
    Quat dP = Quat::fromAxisAngle(Vec3(1, 0, 0), s.angVel.x * dt);
    Quat dY = Quat::fromAxisAngle(Vec3(0, 1, 0), s.angVel.y * dt);
    Quat dR = Quat::fromAxisAngle(Vec3(0, 0, 1), s.angVel.z * dt);
    s.rot = (s.rot * dY * dP * dR).normalized();

    float targetSpd = (s.afterburner ? st.afterburnerSpeed : st.maxSpeed * s.throttle) * spdMult;
    Vec3 targetVel = s.rot.forward() * targetSpd;
    float grip = st.isCapital ? 0.5f : 3.4f;
    s.vel = lerp(s.vel, targetVel, clampf(grip * dt, 0.0f, 1.0f));
    s.pos += s.vel * dt;

    // Capital ship dying sequence
    if (s.exploding) {
        s.dyingTimer -= dt;
        if (m_rng.nextFloat() < dt * 8.0f) {
            spawnExplosion(s.pos + m_rng.unitVec() * (st.collisionRadius * 0.65f), m_rng.range(24.0f, 52.0f), false);
            if (m_audio) m_audio->playSFX(SFX_EXPLOSION_SMALL, 0.7f);
        }
        if (s.dyingTimer <= 0.0f) {
            spawnExplosion(s.pos, st.collisionRadius * 1.15f, true);
            s.alive = false;
            s.exploding = false;
        }
    }

    // Capital ship turrets fire at nearest enemy fighter
    if (st.isCapital && s.alive && !s.exploding) {
        for (auto& ss : s.subsystems) {
            ss.hitFlash = std::max(0.0f, ss.hitFlash - dt);
            if (!ss.alive || ss.isShieldGen) continue;
            ss.fireTimer -= dt;
            if (ss.fireTimer <= 0.0f) {
                Vec3 wp = s.pos + s.rot.rotate(ss.localOffset);
                ShipEntity* best = nullptr;
                float bestD = 1650.0f;
                for (auto& cand : ships) {
                    if (!cand.alive || cand.faction == s.faction || getShipStats(cand.shipClass).isCapital) continue;
                    float d = dist(wp, cand.pos);
                    if (d < bestD) { bestD = d; best = &cand; }
                }
                if (best) {
                    fireTurret(s, ss, *best);
                    ss.fireTimer = m_rng.range(1.1f, 2.2f);
                } else {
                    ss.fireTimer = 0.6f;
                }
            }
        }
    }

    // Asteroid collision bounce
    for (const auto& ast : asteroids) {
        float minD = ast.radius + st.collisionRadius;
        Vec3 diff = s.pos - ast.pos;
        float d2 = diff.lengthSq();
        if (d2 < minD * minD && d2 > 1e-4f) {
            float d = std::sqrt(d2);
            Vec3 n = diff / d;
            s.pos = ast.pos + n * (minD + 2.0f);
            s.vel = n * 95.0f;
            if (!st.isCapital) applyDamageToShip(s, 18.0f, ast.pos);
        }
    }
}

void GameSim::updateAI(ShipEntity& s, float dt) {
    const ShipStats& st = getShipStats(s.shipClass);
    if (st.isCapital) {
        s.angVel = Vec3(0, 0, 0);
        return;
    }

    ShipEntity* player = getPlayer();
    s.aiStateTimer -= dt;
    s.aiEvadeTimer -= dt;
    s.aiMissileTimer -= dt;

    // Select target
    ShipEntity* tgt = findShip(s.aiTargetId);
    if (!tgt || !tgt->alive || tgt->faction == s.faction) {
        s.aiTargetId = -1;
        float bestScore = 1e9f;
        for (const auto& cand : ships) {
            if (!cand.alive || cand.faction == s.faction || cand.faction == FACTION_NEUTRAL) continue;
            float d = dist(s.pos, cand.pos);
            if (cand.isPlayer) d *= 0.85f;
            if (d < bestScore) { bestScore = d; s.aiTargetId = cand.id; }
        }
        tgt = findShip(s.aiTargetId);
    }

    // Wingman orders override
    Vec3 desiredDir = s.rot.forward();
    bool wantFire = false;
    bool wantMissile = false;
    s.throttle = 0.78f;

    if (s.isWingman && player && (s.order == ORDER_FORM_ON_ME || !tgt)) {
        Vec3 formPos = player->pos + player->rot.rotate(Vec3(-48.0f, 10.0f, 38.0f));
        desiredDir = (formPos - s.pos).normalized(player->rot.forward());
        s.throttle = (dist(s.pos, formPos) > 120.0f) ? 1.0f : player->throttle;
    } else if (s.isWingman && s.order == ORDER_RETURN_BASE) {
        desiredDir = (Vec3(0, 0, 290) - s.pos).normalized();
        s.throttle = 0.85f;
    } else if (tgt) {
        Vec3 toT = tgt->pos - s.pos;
        float d = toT.length();
        Vec3 lead = computeLeadPoint(s.pos, s.vel, tgt->pos, tgt->vel, st.gunSpeed);
        if (s.shieldFlashTimer > 0.25f && s.aiEvadeTimer <= 0.0f) {
            s.aiEvadeTimer = 1.6f;
            s.aiGoalOffset = m_rng.unitVec();
        }
        if (s.aiEvadeTimer > 0.0f) {
            desiredDir = (toT.normalized() * -0.4f + s.aiGoalOffset).normalized();
            s.afterburner = (s.afterburnerFuel > 35.0f && d < 500.0f);
        } else if (d < (getShipStats(tgt->shipClass).isCapital ? 260.0f : 115.0f)) {
            desiredDir = cross(toT.normalized(), Vec3(0, 1, 0)).normalized();
        } else {
            desiredDir = (lead - s.pos).normalized();
            s.afterburner = (d > 1100.0f && s.afterburnerFuel > 45.0f);
        }
        float align = dot(s.rot.forward(), (lead - s.pos).normalized());
        if (align > 0.94f && d < 1250.0f && s.aiEvadeTimer <= 0.0f) {
            wantFire = true;
            if (align > 0.97f && d > 360.0f && d < 1100.0f && s.aiMissileTimer <= 0.0f && s.faction == FACTION_KRELL) {
                if (settings.difficulty >= 1 || m_rng.nextFloat() < 0.45f) {
                    wantMissile = true;
                }
                s.aiMissileTimer = m_rng.range(9.0f, 16.0f);
            }
        }
    }

    // Simple obstacle avoidance against nearby asteroids
    for (const auto& ast : asteroids) {
        Vec3 toA = ast.pos - s.pos;
        float safeR = ast.radius + st.collisionRadius + 65.0f;
        if (toA.lengthSq() < safeR * safeR) {
            desiredDir = (desiredDir - toA.normalized() * 1.6f).normalized();
        }
    }

    // Convert desired world direction to local pitch/yaw rates
    Vec3 localDir = s.rot.conjugate().rotate(desiredDir);
    float yawCmd = clampf(-localDir.x * 2.2f, -1.0f, 1.0f);
    float pitchCmd = clampf(localDir.y * 2.2f, -1.0f, 1.0f);
    float rollCmd = clampf(localDir.x * -1.4f, -1.0f, 1.0f);
    float rateScale = s.isAce ? 1.18f : (s.faction == FACTION_KRELL ? 0.85f : 0.95f);
    s.angVel = Vec3(pitchCmd * st.turnRate * rateScale,
                    yawCmd   * st.turnRate * rateScale,
                    rollCmd  * st.turnRate * 0.85f);

    if (wantFire) fireWeapon(s, false);
    if (wantMissile) fireWeapon(s, true);
}

void GameSim::updateProjectiles(float dt) {
    incomingMissileAlert = false;
    ShipEntity* player = getPlayer();

    for (size_t i = 0; i < projectiles.size(); ) {
        Projectile& pr = projectiles[i];
        pr.life -= dt;
        pr.prevPos = pr.pos;

        if (pr.isMissile) {
            // Check decoy flare distraction against enemy missiles targeting player
            Vec3 seekPos = pr.pos + pr.vel;
            bool hasTarget = false;
            if (pr.targetId != -1) {
                if (const ShipEntity* t = findShip(pr.targetId)) {
                    if (t->alive) { seekPos = t->pos; hasTarget = true; }
                }
            }
            if (pr.faction == FACTION_KRELL && player && pr.targetId == player->id) {
                incomingMissileAlert = true;
                for (const auto& dec : decoys) {
                    if (dist(pr.pos, dec.pos) < 550.0f) {
                        seekPos = dec.pos;
                        hasTarget = true;
                        break;
                    }
                }
            }
            if (hasTarget) {
                float spd = pr.vel.length();
                Vec3 desired = (seekPos - pr.pos).normalized();
                Vec3 cur = pr.vel.normalized();
                Vec3 next = lerp(cur, desired, clampf(pr.turnRate * dt, 0.0f, 1.0f)).normalized();
                pr.vel = next * spd;
            }
            // Missile exhaust spark trail
            if (m_rng.nextFloat() < 0.85f) {
                Particle sm;
                sm.pos = pr.pos;
                sm.vel = m_rng.unitVec() * 6.0f;
                sm.color = pr.color;
                sm.size = 1.8f;
                sm.endSize = 5.5f;
                sm.alpha = 0.85f;
                sm.life = 0.35f;
                sm.maxLife = 0.35f;
                particles.push_back(sm);
            }
        }

        pr.pos += pr.vel * dt;

        bool hit = false;
        // Ship & subsystem collision
        for (auto& sh : ships) {
            if (!sh.alive || sh.exploding || sh.faction == pr.faction) continue;
            const ShipStats& st = getShipStats(sh.shipClass);

            // Check capital ship shield generator domes first!
            if (st.isCapital) {
                for (auto& ss : sh.subsystems) {
                    if (!ss.alive || !ss.isShieldGen) continue;
                    Vec3 wp = sh.pos + sh.rot.rotate(ss.localOffset);
                    if (segmentSphereHit(pr.prevPos, pr.pos, wp, 16.0f + pr.radius)) {
                        ss.hp -= pr.damage * (pr.missileType == MSL_TORPEDO ? 2.5f : 1.0f);
                        ss.hitFlash = 0.25f;
                        if (pr.ownerId == playerId) hitMarkerTimer = 0.18f;
                        if (ss.hp <= 0.0f) {
                            ss.alive = false;
                            spawnExplosion(wp, 26.0f, false);
                            if (m_audio) m_audio->playSFX(SFX_EXPLOSION_SMALL, 0.9f);
                            int rem = countAliveShieldGens(sh);
                            if (rem > 0) pushRadio("CAG VANCE", "Shield Generator down! " + std::to_string(rem) + " remaining!", Vec3(0.32f, 0.92f, 0.55f), 4.0f);
                            else pushRadio("CAG VANCE", "All Shield Generators destroyed! Fire Proton Torpedoes at the hull!", Vec3(0.32f, 1.0f, 0.45f), 5.5f);
                        }
                        hit = true;
                        break;
                    }
                }
            }
            if (hit) break;

            if (segmentSphereHit(pr.prevPos, pr.pos, sh.pos, st.collisionRadius + pr.radius)) {
                if (pr.ownerId == playerId) lastStats.shotsHit++;
                applyDamageToShip(sh, pr.damage, pr.prevPos, pr.isMissile && pr.missileType == MSL_TORPEDO, pr.ownerId);
                if (pr.isMissile) {
                    spawnExplosion(pr.pos, (pr.missileType == MSL_TORPEDO) ? 26.0f : 10.0f, false);
                } else {
                    for (int k = 0; k < 5; ++k) {
                        Particle sp;
                        sp.pos = pr.pos;
                        sp.vel = m_rng.unitVec() * m_rng.range(18.0f, 65.0f);
                        sp.color = pr.color;
                        sp.size = 1.6f;
                        sp.endSize = 0.2f;
                        sp.alpha = 1.5f;
                        sp.life = 0.28f;
                        sp.maxLife = 0.28f;
                        particles.push_back(sp);
                    }
                }
                hit = true;
                break;
            }
        }

        // Asteroid hit
        if (!hit) {
            for (const auto& ast : asteroids) {
                if (segmentSphereHit(pr.prevPos, pr.pos, ast.pos, ast.radius + pr.radius)) {
                    hit = true;
                    break;
                }
            }
        }

        if (hit || pr.life <= 0.0f) {
            projectiles[i] = projectiles.back();
            projectiles.pop_back();
        } else {
            ++i;
        }
    }

    // Update decoy flares
    for (size_t i = 0; i < decoys.size(); ) {
        decoys[i].pos += decoys[i].vel * dt;
        decoys[i].life -= dt;
        Particle sp;
        sp.pos = decoys[i].pos;
        sp.vel = m_rng.unitVec() * 14.0f;
        sp.color = Vec3(1.0f, 0.90f, 0.45f);
        sp.size = 2.6f;
        sp.endSize = 0.4f;
        sp.alpha = 1.8f;
        sp.life = 0.35f;
        sp.maxLife = 0.35f;
        particles.push_back(sp);
        if (decoys[i].life <= 0.0f) {
            decoys[i] = decoys.back();
            decoys.pop_back();
        } else {
            ++i;
        }
    }
}

void GameSim::updateParticles(float dt) {
    for (size_t i = 0; i < particles.size(); ) {
        particles[i].pos += particles[i].vel * dt;
        particles[i].life -= dt;
        if (particles[i].life <= 0.0f) {
            particles[i] = particles.back();
            particles.pop_back();
        } else {
            ++i;
        }
    }
    const size_t maxP = static_cast<size_t>(MAX_PARTICLES_ULTRA);
    if (particles.size() > maxP) particles.resize(maxP);
}

void GameSim::updateTitleFlyby(float dt) {
    simTime += dt;
    for (auto& a : asteroids) {
        a.rot = (a.rot * Quat::fromAxisAngle(a.spinAxis, a.spinSpeed * dt)).normalized();
    }
    // Gentle orbital patrol motion for title screen fighters
    for (auto& s : ships) {
        if (s.shipClass == CLASS_SABER || s.shipClass == CLASS_DART) {
            float off = (s.shipClass == CLASS_DART) ? 0.35f : 0.0f;
            float ang = simTime * 0.22f + off;
            s.pos = Vec3(std::cos(ang) * 280.0f, 40.0f + std::sin(ang * 2.0f) * 22.0f, -320.0f + std::sin(ang) * 280.0f);
            Vec3 tan(-std::sin(ang), 0.0f, std::cos(ang));
            s.rot = Quat::lookRotation(tan, Vec3(0, 1, 0)) * Quat::fromAxisAngle(Vec3(0, 0, 1), -0.35f);
        }
    }
}

void GameSim::finishMission(bool victory, const std::string& summary) {
    mode = MODE_DEBRIEF;
    lastStats.victory = victory;
    lastStats.summary = summary;
    lastStats.elapsedSec = m_missionElapsed;
    int aliveWm = 0;
    for (const auto& s : ships) if (s.isWingman && s.alive) ++aliveWm;
    lastStats.wingmenAlive = aliveWm;
    if (victory) {
        if (!isSkirmish) {
            profile.missionsCompleted = std::max(profile.missionsCompleted, currentMissionIdx + 1);
            if (currentMissionIdx == 4) lastStats.medal = "VEGA STAR CROSS";
            else if (lastStats.kills >= 4) lastStats.medal = "SILVER FALCON";
            else lastStats.medal = "CONFED COMMENDATION";
        } else {
            lastStats.medal = "SKIRMISH ACE";
        }
    } else {
        lastStats.medal = "NONE";
    }
    if (isSkirmish) {
        profile.bestSkirmishScore = std::max(profile.bestSkirmishScore, skirmishScore);
        profile.bestSkirmishWave = std::max(profile.bestSkirmishWave, skirmishWave);
    }
    saveProfile();
}

void GameSim::handleMenuAction(int actionId, PlatformWindow& win, Renderer& renderer) {
    if (m_audio) m_audio->playSFX(SFX_UI_CLICK, 0.55f);
    switch (actionId) {
        case ACT_START_CAMPAIGN:  startCampaignMission(0, false); break;
        case ACT_OPEN_SKIRMISH:   mode = MODE_SKIRMISH_SETUP; break;
        case ACT_QUIT:            win.requestClose(); break;
        case ACT_LAUNCH_MISSION:  launchCurrentMission(); break;
        case ACT_BACK_TO_TITLE:   enterTitleMode(); break;
        case ACT_RESUME:          mode = MODE_PLAYING; break;
        case ACT_RESTART:
            if (isSkirmish) startSkirmish(settings.skirmishSector, static_cast<ShipClass>(settings.skirmishShip), settings.difficulty);
            else launchCurrentMission();
            break;
        case ACT_CYCLE_PRESET:
            renderer.setPreset(static_cast<GraphicsPreset>((static_cast<int>(renderer.getPreset()) + 1) % PRESET_COUNT));
            break;
        case ACT_TOGGLE_VSYNC:
            settings.vsync = !settings.vsync;
            win.setVSync(settings.vsync ? 1 : 0);
            break;
        case ACT_TOGGLE_INVERT_Y: settings.invertY = !settings.invertY; break;
        case ACT_TOGGLE_CAMERA:   settings.chaseCamera = !settings.chaseCamera; break;
        case ACT_NEXT_MISSION:    startCampaignMission(std::min(4, currentMissionIdx + 1), false); break;
        case ACT_SKIRMISH_START:
            startSkirmish(settings.skirmishSector, static_cast<ShipClass>(settings.skirmishShip), settings.difficulty);
            break;
        case ACT_SKIRMISH_SECTOR: settings.skirmishSector = (settings.skirmishSector + 1) % 5; break;
        case ACT_SKIRMISH_SHIP:   settings.skirmishShip = (settings.skirmishShip + 1) % 3; break;
        case ACT_SKIRMISH_DIFF:   settings.difficulty = (settings.difficulty + 1) % 3; break;
        default:
            if (actionId >= ACT_SELECT_MISSION_0 && actionId <= ACT_SELECT_MISSION_4) {
                startCampaignMission(actionId - ACT_SELECT_MISSION_0, false);
            }
            break;
    }
}

void GameSim::update(float dt, const InputState& input, PlatformWindow& win, Renderer& renderer) {
    dt = clampf(dt, 0.001f, 0.05f);
    if (dt > 0.0f) fpsSmoothed = damp(fpsSmoothed, 1.0f / dt, 4.0f, dt);

    // Global hotkeys
    if (input.keyPress(KEY_F5)) {
        renderer.setPreset(static_cast<GraphicsPreset>((static_cast<int>(renderer.getPreset()) + 1) % PRESET_COUNT));
    }
    if (input.keyPress(KEY_F11) || (input.key(KEY_ALT) && input.keyPress(KEY_ENTER))) {
        win.setFullscreen(!win.isFullscreen());
    }

    // Handle clickable menu buttons in non-playing states
    if (mode != MODE_PLAYING && input.mouseLeftPressed) {
        for (const auto& btn : activeButtons) {
            if (input.mouseX >= btn.x && input.mouseX <= btn.x + btn.w &&
                input.mouseY >= btn.y && input.mouseY <= btn.y + btn.h) {
                handleMenuAction(btn.actionId, win, renderer);
                return;
            }
        }
    }

    // Cursor lock management
    win.setCursorLocked(mode == MODE_PLAYING && !win.shouldClose());

    if (mode == MODE_TITLE) {
        updateTitleFlyby(dt);
        if (input.keyPress(KEY_ENTER) || input.gpStartPressed) startCampaignMission(0, false);
        if (m_audio) m_audio->setEngineState(0.0f, false, 0.1f, false);
        win.setGamepadRumble(0, 0);
        return;
    }
    if (mode == MODE_BRIEFING) {
        simTime += dt;
        if (input.keyPress(KEY_ENTER) || input.keyPress(KEY_SPACE) || input.gpAPressed) launchCurrentMission();
        if (input.keyPress(KEY_ESCAPE)) enterTitleMode();
        if (m_audio) m_audio->setEngineState(0.0f, false, 0.15f, false);
        return;
    }
    if (mode == MODE_DEBRIEF) {
        simTime += dt;
        if (input.keyPress(KEY_ENTER) || input.gpAPressed) {
            if (lastStats.victory && !isSkirmish && currentMissionIdx < 4) startCampaignMission(currentMissionIdx + 1, false);
            else handleMenuAction(ACT_RESTART, win, renderer);
        }
        if (input.keyPress(KEY_ESCAPE)) enterTitleMode();
        if (m_audio) m_audio->setEngineState(0.0f, false, 0.1f, false);
        return;
    }
    if (mode == MODE_SKIRMISH_SETUP) {
        simTime += dt;
        if (input.keyPress(KEY_ESCAPE)) enterTitleMode();
        if (input.keyPress(KEY_ENTER)) handleMenuAction(ACT_SKIRMISH_START, win, renderer);
        return;
    }
    if (mode == MODE_PAUSED) {
        if (input.keyPress(KEY_ESCAPE) || input.gpStartPressed) mode = MODE_PLAYING;
        if (m_audio) m_audio->setEngineState(0.0f, false, 0.05f, false);
        win.setGamepadRumble(0, 0);
        return;
    }

    // MODE_PLAYING
    if (input.keyPress(KEY_ESCAPE) || input.gpStartPressed) {
        mode = MODE_PAUSED;
        win.resetMouseYoke(const_cast<InputState&>(input));
        return;
    }

    simTime += dt;
    m_missionElapsed += dt;
    hitMarkerTimer = std::max(0.0f, hitMarkerTimer - dt);
    damageFlashTimer = std::max(0.0f, damageFlashTimer - dt);
    screenShake = std::max(0.0f, screenShake - dt * 1.4f);
    uiRumbleLow = std::max(0.0f, uiRumbleLow - dt * 2.5f);
    uiRumbleHigh = std::max(0.0f, uiRumbleHigh - dt * 3.2f);

    // Radio queue timer
    if (!radioQueue.empty()) {
        radioQueue.front().timer -= dt;
        if (radioQueue.front().timer <= 0.0f) radioQueue.erase(radioQueue.begin());
    }

    ShipEntity* player = getPlayer();
    if (!player || !player->alive) {
        m_endCheckTimer += dt;
        if (m_endCheckTimer > 1.8f) {
            finishMission(false, "Your fighter was destroyed in action.");
        }
        updateParticles(dt);
        return;
    }

    // Handle active catapult launch or warp jump sequences
    if (launchSequenceTimer > 0.0f) {
        launchSequenceTimer -= dt;
        if (input.keyPress(KEY_SPACE)) launchSequenceTimer = 0.0f;
        player->afterburner = true;
        player->angVel = Vec3(0, 0, 0);
    } else if (warpTimer > 0.0f) {
        warpTimer -= dt;
        player->afterburner = true;
        player->angVel = Vec3(0, 0, 0);
        if (warpTimer <= 0.0f) {
            currentNavIdx++;
            if (currentNavIdx < static_cast<int>(activeMission.navPoints.size())) {
                const NavPointDef& nextNav = activeMission.navPoints[currentNavIdx];
                player->pos = nextNav.position + Vec3(0, 0, 140);
                player->rot = Quat::identity();
                player->vel = Vec3(0, 0, -240);
                // Bring surviving wingmen along
                int wi = 0;
                for (auto& sh : ships) {
                    if (sh.alive && sh.isWingman) {
                        sh.pos = player->pos + Vec3((wi == 0 ? -48.0f : 48.0f), 10.0f, 35.0f);
                        sh.rot = Quat::identity();
                        ++wi;
                    }
                }
                spawnNavWave(nextNav, false);
                spawnAsteroids(activeSector.asteroidDensity, nextNav.position, 2000u + static_cast<uint32_t>(currentNavIdx * 99));
                cycleTarget(true);
            }
        }
    } else {
        // Player flight controls: Mouse-yoke + Keyboard + XInput Gamepad
        const ShipStats& st = getShipStats(player->shipClass);
        float pitchIn = input.mouseYokeY + input.gpLeftY;
        float yawIn   = -input.mouseYokeX - input.gpLeftX;
        if (input.key(KEY_UP))    pitchIn -= 0.85f;
        if (input.key(KEY_DOWN))  pitchIn += 0.85f;
        if (input.key(KEY_LEFT))  yawIn   += 0.85f;
        if (input.key(KEY_RIGHT)) yawIn   -= 0.85f;
        if (settings.invertY) pitchIn = -pitchIn;

        float rollIn = 0.0f;
        if (input.key(KEY_A)) rollIn += 1.0f;
        if (input.key(KEY_D)) rollIn -= 1.0f;
        rollIn -= input.gpRightX * 0.95f;
        if (input.gpLB) rollIn += 1.0f;
        if (input.gpRB) rollIn -= 1.0f;

        // Throttle control
        if (input.key(KEY_W) || input.key(KEY_PLUS))  player->throttle = clampf(player->throttle + 0.65f * dt, 0.0f, 1.0f);
        if (input.key(KEY_S) || input.key(KEY_MINUS)) player->throttle = clampf(player->throttle - 0.65f * dt, 0.0f, 1.0f);
        if (std::fabs(input.scrollDelta) > 0.01f) player->throttle = clampf(player->throttle + input.scrollDelta * 0.08f, 0.0f, 1.0f);
        if (input.keyPress(KEY_BACKSLASH)) {
            if (const ShipEntity* t = findShip(lockedTargetId)) {
                player->throttle = clampf(t->vel.length() / std::max(1.0f, st.maxSpeed), 0.0f, 1.0f);
            }
        }

        // Afterburner
        bool abNow = input.key(KEY_TAB) || input.key(KEY_SHIFT) || (input.gpLT > 0.35f);
        if (abNow && !player->afterburner && player->afterburnerFuel > 10.0f && m_audio) {
            m_audio->playSFX(SFX_AFTERBURNER, 0.62f);
        }
        player->afterburner = abNow;

        // Apply crisp pitch/yaw/roll with gentle damping
        float turnP = clampf(pitchIn, -1.0f, 1.0f);
        float turnY = clampf(yawIn, -1.0f, 1.0f);
        float turnR = clampf(rollIn, -1.0f, 1.0f);
        player->angVel.x = damp(player->angVel.x, -turnP * st.turnRate, 11.0f, dt);
        player->angVel.y = damp(player->angVel.y,  turnY * st.turnRate, 11.0f, dt);
        player->angVel.z = damp(player->angVel.z,  turnR * st.turnRate * 1.15f, 10.0f, dt);

        // Combat triggers
        if (input.mouseLeft || input.key(KEY_SPACE) || input.gpRT > 0.25f) fireWeapon(*player, false);
        if (input.mouseRightPressed || input.keyPress(KEY_E) || input.gpBPressed) fireWeapon(*player, true);
        if (input.keyPress(KEY_G)) player->quadGuns = !player->quadGuns;
        if (input.keyPress(KEY_M) || input.gpXPressed) {
            selectedMissile = static_cast<MissileType>((static_cast<int>(selectedMissile) + 1) % MSL_COUNT);
            if (m_audio) m_audio->playSFX(SFX_UI_CLICK, 0.45f);
        }
        if (input.keyPress(KEY_C) && decoyAmmo > 0) {
            decoyAmmo--;
            DecoyFlare fl;
            fl.pos = player->pos - player->rot.up() * 3.0f;
            fl.vel = player->vel * 0.4f - player->rot.up() * 45.0f;
            fl.life = 4.5f;
            decoys.push_back(fl);
            if (m_audio) m_audio->playSFX(SFX_DECOY_FLARE, 0.65f);
        }
        if (input.keyPress(KEY_T) || input.gpYPressed) cycleTarget(false);
        if (input.keyPress(KEY_R)) cycleTarget(true);
        if (input.keyPress(KEY_V)) settings.chaseCamera = !settings.chaseCamera;
        if (input.keyPress(KEY_1) || input.gpDpadLeftPressed)  setPowerPreset(PWR_WEAPONS);
        if (input.keyPress(KEY_2) || input.gpDpadUpPressed)    setPowerPreset(PWR_SHIELDS);
        if (input.keyPress(KEY_3) || input.gpDpadRightPressed) setPowerPreset(PWR_ENGINES);
        if (input.keyPress(KEY_4) || input.gpDpadDownPressed)  setPowerPreset(PWR_BALANCED);
        if (input.keyPress(KEY_F1)) issueWingmanOrder(ORDER_ATTACK_MY_TARGET);
        if (input.keyPress(KEY_F2)) issueWingmanOrder(ORDER_FORM_ON_ME);
        if (input.keyPress(KEY_F3)) issueWingmanOrder(ORDER_BREAK_AND_ATTACK);
        if (input.keyPress(KEY_F4)) issueWingmanOrder(ORDER_RETURN_BASE);
        if (input.keyPress(KEY_N) && checkCurrentNavCleared()) triggerNavJump();
    }

    // Missile lock-on progression
    ShipEntity* tgt = findShip(lockedTargetId);
    if (tgt && tgt->alive && tgt->faction == FACTION_KRELL) {
        Vec3 toT = tgt->pos - player->pos;
        float d = toT.length();
        float align = dot(player->rot.forward(), toT.normalized());
        if (d < 2200.0f && align > 0.88f && missileAmmo[selectedMissile] > 0) {
            bool wasLocked = missileLocked;
            lockProgress = clampf(lockProgress + dt * 0.72f, 0.0f, 1.0f);
            missileLocked = (lockProgress >= 1.0f);
            m_lockSfxTimer -= dt;
            if (missileLocked && !wasLocked && m_audio) {
                m_audio->playSFX(SFX_LOCK_SOLID, 0.55f);
            } else if (!missileLocked && m_lockSfxTimer <= 0.0f && m_audio) {
                m_audio->playSFX(SFX_LOCK_CHIRP, 0.30f, 0.0f, 0.8f + lockProgress * 0.6f);
                m_lockSfxTimer = 0.25f;
            }
        } else {
            lockProgress = std::max(0.0f, lockProgress - dt * 0.9f);
            missileLocked = false;
        }
    } else {
        lockProgress = 0.0f;
        missileLocked = false;
    }

    // Update all ships
    for (auto& s : ships) {
        if (!s.alive) continue;
        if (!s.isPlayer) updateAI(s, dt);
        updateShipPhysics(s, dt);
    }

    // Spin asteroids gently
    for (auto& a : asteroids) {
        a.rot = (a.rot * Quat::fromAxisAngle(a.spinAxis, a.spinSpeed * dt)).normalized();
    }

    updateProjectiles(dt);
    updateParticles(dt);

    // Incoming missile warning sound
    if (incomingMissileAlert) {
        m_alertSfxTimer -= dt;
        if (m_alertSfxTimer <= 0.0f && m_audio) {
            m_audio->playSFX(SFX_INCOMING_ALERT, 0.42f);
            m_alertSfxTimer = 0.55f;
        }
    }

    // Dynamic music intensity & engine audio
    float nearestHostile = 4000.0f;
    for (const auto& s : ships) {
        if (s.alive && s.faction == FACTION_KRELL) {
            nearestHostile = std::min(nearestHostile, dist(player->pos, s.pos));
        }
    }
    float intensity = clampf(1.0f - (nearestHostile - 400.0f) / 1800.0f, 0.0f, 1.0f);
    if (m_audio) m_audio->setEngineState(player->throttle, player->afterburner, intensity, true);
    win.setGamepadRumble(uiRumbleLow, uiRumbleHigh);

    // Mission / Skirmish win-loss progression
    if (isSkirmish) {
        if (countActiveHostiles() == 0) {
            m_waveClearDelay += dt;
            if (m_waveClearDelay > 2.0f) {
                m_waveClearDelay = 0.0f;
                skirmishWave++;
                missileAmmo[MSL_HEATSEEK] = std::min(10, missileAmmo[MSL_HEATSEEK] + 2);
                spawnSkirmishWave(skirmishWave);
                cycleTarget(true);
            }
        }
    } else {
        if (activeMission.protectCarrier) {
            bool carrierAlive = false;
            for (const auto& s : ships) if (s.shipClass == CLASS_CARRIER && s.alive) carrierAlive = true;
            if (!carrierAlive) { finishMission(false, "TCS Sovereign was destroyed."); return; }
        }
        if (activeMission.protectFreighters) {
            bool anyFr = false;
            for (const auto& s : ships) if (s.shipClass == CLASS_FREIGHTER && s.alive) anyFr = true;
            if (!anyFr) { finishMission(false, "All convoy freighters were lost."); return; }
        }
        if (checkCurrentNavCleared()) {
            if (currentNavIdx + 1 < static_cast<int>(activeMission.navPoints.size())) {
                if (!navClearAnnounced) {
                    navClearAnnounced = true;
                    pushRadio("CAG VANCE", "Nav point clear! Press [N] to jump to next waypoint.", Vec3(0.32f, 1.0f, 0.45f), 6.0f);
                }
            } else {
                m_endCheckTimer += dt;
                if (m_endCheckTimer > 2.2f) {
                    finishMission(true, "All objectives in " + activeMission.sectorName + " neutralized!");
                }
            }
        }
    }
}

void GameSim::setupCaptureScene(const std::string& sceneName, const MeshLibrary& meshes) {
    m_meshes = &meshes;
    simTime = 12.4f;
    forceCaptureCockpit = false;
    forceCaptureChase = false;
    ships.clear();
    projectiles.clear();
    decoys.clear();
    particles.clear();
    radioQueue.clear();

    if (sceneName == "title") {
        enterTitleMode();
        // Frame dramatic sunlit front-3/4 view of TCS Sovereign & escort fighters on the right side!
        m_captureCamPos = Vec3(330.0f, 82.0f, -490.0f);
        m_captureCamRot = Quat::lookRotation((Vec3(-65, -8, -320) - m_captureCamPos).normalized(), Vec3(0, 1, 0));
        for (auto& s : ships) {
            if (s.shipClass == CLASS_SABER) {
                s.pos = Vec3(175.0f, 22.0f, -430.0f);
                s.rot = Quat::lookRotation(Vec3(-0.75f, 0.05f, 0.65f)) * Quat::fromAxisAngle(Vec3(0, 0, 1), -0.28f);
                s.afterburner = false;
            } else if (s.shipClass == CLASS_DART) {
                s.pos = Vec3(205.0f, 36.0f, -455.0f);
                s.rot = Quat::lookRotation(Vec3(-0.75f, 0.05f, 0.65f)) * Quat::fromAxisAngle(Vec3(0, 0, 1), -0.35f);
                s.afterburner = false;
            }
        }
        m_useCaptureCam = true;
        return;
    }
    if (sceneName == "briefing") {
        startCampaignMission(0, false);
        m_captureCamPos = Vec3(320.0f, 75.0f, -490.0f);
        m_captureCamRot = Quat::lookRotation((Vec3(-40, 0, -340) - m_captureCamPos).normalized(), Vec3(0, 1, 0));
        m_useCaptureCam = true;
        return;
    }
    if (sceneName == "dogfight") {
        startCampaignMission(0, true);
        launchSequenceTimer = 0.0f;
        forceCaptureCockpit = true;
        ShipEntity* p = getPlayer();
        p->pos = Vec3(0, 0, 0);
        p->rot = Quat::identity();
        p->vel = Vec3(0, 0, -240);
        p->shieldFore = 112.0f;
        p->weaponEnergy = 78.0f;
        p->afterburner = true;

        ships.erase(std::remove_if(ships.begin(), ships.end(), [](const ShipEntity& s) {
            return !s.isPlayer && s.shipClass != CLASS_CARRIER;
        }), ships.end());

        ShipEntity& wm = spawnShip(CLASS_DART, FACTION_CONFED, "VALKYRIE", Vec3(-62, 14, -145),
                                   Quat::lookRotation(Vec3(0.18f, -0.05f, -1.0f)));
        wm.isWingman = true;

        ShipEntity& talon = spawnShip(CLASS_TALON, FACTION_KRELL, "TALON-1", Vec3(28, 12, -210),
                                      Quat::lookRotation(Vec3(-0.75f, 0.12f, 0.65f)), true, true);
        talon.shieldFlashTimer = 0.45f;
        talon.shieldImpactDir = Vec3(0.3f, 0.2f, 0.9f);
        talon.hull = 82.0f;
        talon.shieldFore = 40.0f;

        spawnShip(CLASS_VIPERA, FACTION_KRELL, "VIPERA-2", Vec3(-95, -24, -270),
                  Quat::lookRotation(Vec3(0.55f, 0.2f, 0.8f)), false, true);

        lockedTargetId = talon.id;
        lockProgress = 1.0f;
        missileLocked = true;
        hitMarkerTimer = 0.14f;

        for (int i = 0; i < 4; ++i) {
            float sx = (i % 2 == 0) ? -6.5f : 6.5f;
            float zOff = (i < 2) ? -42.0f : -120.0f;
            Projectile pr;
            pr.faction = FACTION_CONFED;
            pr.pos = Vec3(sx * (1.0f - std::fabs(zOff) / 260.0f) + (i >= 2 ? 12.0f : 0.0f), -2.5f + (i >= 2 ? 6.0f : 0.0f), zOff);
            pr.prevPos = pr.pos + Vec3(-1.5f, -0.4f, 22.0f);
            pr.vel = Vec3(140, 40, -1100);
            pr.color = Vec3(0.28f, 0.85f, 1.0f);
            pr.life = 1.2f;
            projectiles.push_back(pr);
        }
        spawnExplosion(Vec3(-92, 22, -295), 18.0f, false);
        radioQueue.clear();
        pushRadio("VALKYRIE", "Tally Talon-1 dead ahead! Take the shot!", Vec3(0.32f, 0.92f, 0.55f), 8.0f);
        m_captureCamPos = p->pos;
        m_captureCamRot = p->rot;
        m_useCaptureCam = true;
        return;
    }
    if (sceneName == "capship") {
        startCampaignMission(3, true);
        launchSequenceTimer = 0.0f;
        forceCaptureCockpit = true;
        ShipEntity* p = getPlayer();
        p->pos = Vec3(-110, 48, 0);
        p->rot = Quat::lookRotation((Vec3(10, 5, -490) - p->pos).normalized(), Vec3(0, 1, 0));
        p->vel = p->rot.forward() * 220.0f;
        selectedMissile = MSL_TORPEDO;
        lockedTargetId = -1;
        for (auto& s : ships) {
            if (s.shipClass == CLASS_DESTROYER) {
                s.pos = Vec3(20, -10, -490);
                s.rot = Quat::fromAxisAngle(Vec3(0, 1, 0), 0.72f);
                s.shieldFlashTimer = 0.42f;
                s.shieldImpactDir = Vec3(-0.6f, 0.35f, 0.7f);
                s.hull = 1320.0f;
                lockedTargetId = s.id;
                spawnExplosion(s.pos + Vec3(-45, 28, 85), 22.0f, false);
            }
        }
        lockProgress = 1.0f;
        missileLocked = true;
        for (int i = 0; i < 3; ++i) {
            Projectile pr;
            pr.faction = FACTION_CONFED;
            pr.pos = lerp(p->pos, Vec3(10, 15, -460), 0.25f + i * 0.24f) + Vec3(i == 1 ? -6.0f : 6.0f, -2.0f, 0);
            pr.prevPos = pr.pos - p->rot.forward() * 34.0f;
            pr.vel = p->rot.forward() * 1100.0f;
            pr.color = Vec3(0.28f, 0.92f, 1.0f);
            projectiles.push_back(pr);
        }
        Projectile ep;
        ep.faction = FACTION_KRELL;
        ep.pos = Vec3(-35, 34, -240);
        ep.prevPos = Vec3(5, 22, -310);
        ep.vel = Vec3(-350, 90, 620);
        ep.color = Vec3(0.26f, 1.0f, 0.45f);
        projectiles.push_back(ep);
        radioQueue.clear();
        pushRadio("CAG VANCE", "Knock out Shield Generators, then launch Torpedoes!", Vec3(1.0f, 0.72f, 0.20f), 8.0f);
        m_captureCamPos = p->pos;
        m_captureCamRot = p->rot;
        m_useCaptureCam = true;
        return;
    }
    // External chase view in emerald Kestrel Belt asteroid field
    startCampaignMission(1, true);
    launchSequenceTimer = 0.0f;
    forceCaptureChase = true;
    ShipEntity* p = getPlayer();
    p->pos = Vec3(0, 0, 0);
    p->rot = Quat::fromAxisAngle(Vec3(0, 0, 1), -0.22f);
    p->afterburner = true;
    spawnExplosion(Vec3(55, 22, -195), 16.0f, false);
    for (int i = 0; i < 4; ++i) {
        Projectile pr;
        pr.faction = FACTION_CONFED;
        float sx = (i % 2 == 0) ? -6.3f : 6.3f;
        pr.pos = p->pos + p->rot.rotate(Vec3(sx, -0.3f, -26.0f - (i / 2) * 52.0f));
        pr.prevPos = pr.pos + p->rot.forward() * -24.0f;
        pr.vel = p->rot.forward() * 1100.0f;
        pr.color = Vec3(0.28f, 0.88f, 1.0f);
        projectiles.push_back(pr);
    }
    m_captureCamPos = Vec3(-9.5f, 4.8f, 17.5f);
    m_captureCamRot = Quat::lookRotation((Vec3(2.0f, 0.5f, -15.0f) - m_captureCamPos).normalized(), Vec3(0, 1, 0));
    m_useCaptureCam = true;
}

void GameSim::buildRenderScene(Renderer& renderer, const MeshLibrary& meshes, float timeSec) {
    const ShipEntity* player = getPlayer();
    bool showCockpit = false;
    Vec3 camPos;
    Quat camRot;

    if (m_useCaptureCam) {
        camPos = m_captureCamPos;
        camRot = m_captureCamRot;
        showCockpit = forceCaptureCockpit && !forceCaptureChase;
    } else if (mode == MODE_TITLE || mode == MODE_BRIEFING || mode == MODE_SKIRMISH_SETUP) {
        float ang = simTime * 0.08f;
        camPos = Vec3(std::sin(ang) * 320.0f, 76.0f + std::sin(simTime * 0.25f) * 14.0f, -320.0f + std::cos(ang) * 320.0f);
        camRot = Quat::lookRotation((Vec3(0, -10, -320) - camPos).normalized(), Vec3(0, 1, 0));
    } else if (player) {
        if (settings.chaseCamera) {
            camPos = player->pos - player->rot.forward() * 24.0f + player->rot.up() * 6.5f;
            camRot = player->rot;
        } else {
            camPos = player->pos + player->rot.up() * 0.5f;
            camRot = player->rot;
            showCockpit = true;
        }
        if (screenShake > 0.01f) {
            camPos += Vec3(m_rng.range(-1, 1), m_rng.range(-1, 1), m_rng.range(-1, 1)) * (screenShake * 0.8f);
        }
    } else {
        camPos = Vec3(0, 40, 120);
        camRot = Quat::identity();
    }

    float aspect = static_cast<float>(renderer.getWidth()) / std::max(1.0f, static_cast<float>(renderer.getHeight()));
    float fovDeg = (player && player->afterburner && mode == MODE_PLAYING) ? 74.0f : 65.0f;
    if (warpTimer > 0.0f) fovDeg = 88.0f;
    Mat4 proj = Mat4::perspective(fovDeg * DEG2RAD, aspect, 1.0f, 18000.0f);
    Mat4 view = Mat4::lookAt(camPos, camPos + camRot.forward() * 100.0f, camRot.up());

    lastView = view;
    lastProj = proj;
    lastCamPos = camPos;
    lastCamRot = camRot;

    // Gather dynamic combat point lights (nearest explosions, bolts, flares, engine drives)
    std::vector<RenderPointLight> lights;
    lights.reserve(32);
    for (const auto& pt : particles) {
        if (lights.size() >= 14) break;
        if (pt.alpha > 1.2f && pt.size > 4.0f) {
            lights.push_back({pt.pos, pt.size * 16.0f, pt.color, pt.alpha * 1.9f});
        }
    }
    for (const auto& pr : projectiles) {
        if (lights.size() >= 22) break;
        lights.push_back({pr.pos, pr.isMissile ? 80.0f : 48.0f, pr.color, pr.isMissile ? 3.2f : 1.8f});
    }
    for (const auto& dec : decoys) {
        if (lights.size() >= 24) break;
        lights.push_back({dec.pos, 110.0f, Vec3(1.0f, 0.90f, 0.45f), 4.0f});
    }

    renderer.beginScene(view, proj, camPos, activeSector, lights, timeSec);

    // Draw Asteroids
    for (const auto& a : asteroids) {
        RenderMeshInstance mi;
        mi.mesh = a.mesh;
        mi.model = Mat4::translation(a.pos) * a.rot.toMat4() * Mat4::scale(a.radius);
        renderer.drawMesh(mi);
    }

    // Draw Ships & Capital Subsystems
    std::vector<FXQuad> fxQuads;
    fxQuads.reserve(particles.size() + projectiles.size() + 128);
    Vec3 camRight = camRot.right();
    Vec3 camUp = camRot.up();

    for (const auto& s : ships) {
        if (!s.alive) continue;
        const ShipStats& st = getShipStats(s.shipClass);
        Mat4 model = Mat4::translation(s.pos) * s.rot.toMat4();

        if (!(showCockpit && s.isPlayer)) {
            RenderMeshInstance mi;
            mi.mesh = st.mesh;
            mi.model = model;
            mi.hitFlash = Vec3(s.hullHitFlash * 2.2f, s.hullHitFlash * 1.1f, s.hullHitFlash * 0.6f);
            if (s.isAce) {
                mi.teamTint = Vec3(0.95f, 0.14f, 0.10f);
                mi.teamTintAmt = 0.35f;
            }
            renderer.drawMesh(mi);
        }

        // Subsystems (Shield generator domes & turrets on capital ships)
        for (const auto& ss : s.subsystems) {
            if (!ss.alive) continue;
            Mat4 sm = Mat4::translation(s.pos + s.rot.rotate(ss.localOffset)) * s.rot.toMat4();
            RenderMeshInstance smi;
            smi.mesh = ss.isShieldGen ? MESH_SHIELD_DOME : MESH_TURRET;
            smi.model = sm;
            smi.hitFlash = Vec3(ss.hitFlash * 2.5f, ss.hitFlash * 2.5f, ss.hitFlash * 2.5f);
            renderer.drawMesh(smi);
        }

        // Engine plasma plumes (balanced glow without blinding bloom!)
        if (!(showCockpit && s.isPlayer)) {
            const auto& info = meshes.getInfo(st.mesh);
            Vec3 plumeCol = (s.faction == FACTION_CONFED) ? Vec3(0.24f, 0.72f, 1.0f) : Vec3(0.28f, 0.96f, 0.44f);
            float plumeMult = s.afterburner ? 2.1f : (0.65f + 0.60f * s.throttle);
            for (size_t i = 0; i < info.engineOffsets.size(); ++i) {
                Vec3 ep = s.pos + s.rot.rotate(info.engineOffsets[i]);
                float rad = info.engineRadii[i];
                addBillboardQuad(fxQuads, ep, camRight, camUp, rad * 1.45f * (s.afterburner ? 1.25f : 1.0f),
                                 Vec4(plumeCol * 1.05f, 0.72f), 0.0f);
                Vec3 tail = ep - s.rot.forward() * (rad * 4.6f * plumeMult);
                addBeamQuad(fxQuads, tail, ep, camPos, rad * 0.78f, Vec4(plumeCol * 0.95f, 0.65f), 1.0f);
            }
        }
    }

    // Draw Hex Energy Shield impact flashes (transparent pass)
    for (const auto& s : ships) {
        if (!s.alive || s.shieldFlashTimer <= 0.0f || (showCockpit && s.isPlayer)) continue;
        const ShipStats& st = getShipStats(s.shipClass);
        RenderShieldInstance rsi;
        rsi.model = Mat4::translation(s.pos) * s.rot.toMat4() * Mat4::scale(st.collisionRadius * 1.25f);
        rsi.impactDir = s.shieldImpactDir;
        rsi.color = (s.faction == FACTION_CONFED) ? Vec3(0.26f, 0.82f, 1.0f) : Vec3(1.0f, 0.45f, 0.22f);
        rsi.strength = clampf(s.shieldFlashTimer / 0.60f, 0.0f, 1.0f);
        renderer.drawShield(rsi);
    }

    // Projectiles (velocity-stretched crisp HDR laser bolts & glowing missiles)
    for (const auto& pr : projectiles) {
        Vec3 dir = pr.vel.normalized(Vec3(0, 0, -1));
        float len = pr.isMissile ? 12.0f : 26.0f;
        float w = pr.isMissile ? 1.8f : (pr.isTurretShot ? 1.6f : 1.15f);
        addBeamQuad(fxQuads, pr.pos - dir * len, pr.pos + dir * (len * 0.25f),
                    camPos, w, Vec4(pr.color * 1.25f, 0.95f), 1.0f);
    }

    // Particles (explosions, smoke, sparks, shockwaves)
    for (const auto& pt : particles) {
        float u = 1.0f - clampf(pt.life / std::max(0.01f, pt.maxLife), 0.0f, 1.0f);
        float sz = lerpf(pt.size, pt.endSize, u);
        float op = clampf(pt.alpha * (1.0f - u), 0.0f, 0.95f);
        addBillboardQuad(fxQuads, pt.pos, camRight, camUp, sz, Vec4(pt.color * 0.88f, op), pt.mode);
    }

    // Afterburner / Warp speed streaks rushing past canopy
    if ((player && player->afterburner && mode == MODE_PLAYING) || warpTimer > 0.0f) {
        int streaks = (warpTimer > 0.0f) ? 65 : 26;
        Vec3 fwd = camRot.forward();
        Rng sr(1337u);
        for (int i = 0; i < streaks; ++i) {
            float rx = sr.range(-65.0f, 65.0f);
            float ry = sr.range(-42.0f, 42.0f);
            if (std::hypot(rx, ry) < 11.0f) rx += 18.0f;
            float zCycle = std::fmod(sr.range(0.0f, 220.0f) + simTime * (warpTimer > 0.0f ? 420.0f : 170.0f), 220.0f);
            Vec3 head = camPos + camRight * rx + camUp * ry + fwd * (220.0f - zCycle);
            Vec3 tail = head + fwd * (warpTimer > 0.0f ? 52.0f : 16.0f);
            Vec3 c = (warpTimer > 0.0f) ? Vec3(0.42f, 0.86f, 1.4f) : Vec3(0.85f, 0.92f, 1.1f);
            addBeamQuad(fxQuads, tail, head, camPos, (warpTimer > 0.0f ? 0.42f : 0.14f), Vec4(c, 0.65f), 1.0f);
        }
    }

    renderer.drawFXQuads(fxQuads);

    // 3D Cockpit pass
    if (showCockpit) {
        Mat4 cModel = Mat4::translation(camPos) * camRot.toMat4();
        float alert = (incomingMissileAlert || (player && player->hull < player->maxHull * 0.35f))
            ? (0.45f + 0.45f * std::sin(simTime * 10.0f)) : 0.0f;
        renderer.drawCockpit(cModel, activeSector, lights, activeSector.sunDir, alert, damageFlashTimer);
    }

    float chrom = (warpTimer > 0.0f) ? 0.008f : ((player && player->afterburner && mode == MODE_PLAYING) ? 0.0028f : 0.0f);
    chrom += damageFlashTimer * 0.009f;
    renderer.endSceneAndPostProcess(1.08f, chrom);
}

} // namespace vw
