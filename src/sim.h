#pragma once

#include "audio.h"
#include "campaign.h"
#include "math3d.h"
#include "meshes.h"
#include "platform.h"
#include "renderer.h"
#include <string>
#include <vector>

namespace vw {

enum GameMode : int {
    MODE_TITLE = 0,
    MODE_BRIEFING,
    MODE_PLAYING,
    MODE_PAUSED,
    MODE_DEBRIEF,
    MODE_SKIRMISH_SETUP
};

enum PowerPreset : int {
    PWR_BALANCED = 0,
    PWR_WEAPONS,
    PWR_SHIELDS,
    PWR_ENGINES
};

enum MissileType : int {
    MSL_HEATSEEK = 0,
    MSL_IMAGEREC,
    MSL_TORPEDO,
    MSL_COUNT
};

enum WingmanOrder : int {
    ORDER_FORM_ON_ME = 0,
    ORDER_ATTACK_MY_TARGET,
    ORDER_BREAK_AND_ATTACK,
    ORDER_RETURN_BASE
};

inline const char* wingmanOrderLabel(WingmanOrder o) {
    switch (o) {
        case ORDER_FORM_ON_ME:       return "FORM ON ME";
        case ORDER_ATTACK_MY_TARGET: return "ATTACK MY TARGET";
        case ORDER_BREAK_AND_ATTACK: return "BREAK & ATTACK";
        case ORDER_RETURN_BASE:      return "RTB CARRIER";
        default:                     return "FORM ON ME";
    }
}

struct SubSystem {
    int id = 0;
    bool isShieldGen = false;
    Vec3 localOffset;
    float hp = 120.0f;
    float maxHp = 120.0f;
    bool alive = true;
    float fireTimer = 0.0f;
    Quat turretRot = Quat::identity();
    float hitFlash = 0.0f;
};

struct ShipEntity {
    int id = 0;
    ShipClass shipClass = CLASS_VIPERA;
    Faction faction = FACTION_KRELL;
    std::string callsign;
    bool alive = true;
    bool isPlayer = false;
    bool isWingman = false;
    bool isAce = false;
    bool isObjective = false;

    Vec3 pos;
    Vec3 vel;
    Quat rot = Quat::identity();
    Vec3 angVel; // local pitch, yaw, roll rates

    float throttle = 0.5f;
    bool afterburner = false;
    float shieldFore = 100.0f;
    float shieldAft = 100.0f;
    float maxShieldFore = 100.0f;
    float maxShieldAft = 100.0f;
    float hull = 100.0f;
    float maxHull = 100.0f;
    float weaponEnergy = 100.0f;
    float afterburnerFuel = 100.0f;
    float gunCooldown = 0.0f;
    float missileCooldown = 0.0f;
    int gunBarrelToggle = 0;
    bool quadGuns = false;

    float shieldFlashTimer = 0.0f;
    Vec3 shieldImpactDir = Vec3(0, 0, -1);
    float hullHitFlash = 0.0f;

    // AI state
    WingmanOrder order = ORDER_BREAK_AND_ATTACK;
    int aiTargetId = -1;
    float aiStateTimer = 0.0f;
    float aiEvadeTimer = 0.0f;
    Vec3 aiGoalOffset;
    float aiMissileTimer = 6.0f;

    // Capital ship subsystems
    std::vector<SubSystem> subsystems;
    float dyingTimer = 0.0f; // cascading explosions before removal
    bool exploding = false;
};

struct Projectile {
    int id = 0;
    int ownerId = -1;
    Faction faction = FACTION_CONFED;
    bool isMissile = false;
    MissileType missileType = MSL_HEATSEEK;
    bool isTurretShot = false;
    int targetId = -1;
    Vec3 pos;
    Vec3 prevPos;
    Vec3 vel;
    Vec3 color;
    float damage = 14.0f;
    float radius = 1.6f;
    float life = 3.0f;
    float maxLife = 3.0f;
    float turnRate = 1.8f;
};

struct DecoyFlare {
    Vec3 pos;
    Vec3 vel;
    float life = 4.0f;
};

struct Asteroid {
    Vec3 pos;
    Quat rot;
    Vec3 spinAxis;
    float spinSpeed = 0.1f;
    float radius = 25.0f;
    MeshId mesh = MESH_ASTEROID_A;
};

struct Particle {
    Vec3 pos;
    Vec3 vel;
    Vec3 color;
    float size = 1.0f;
    float endSize = 4.0f;
    float alpha = 1.0f;
    float life = 0.5f;
    float maxLife = 0.5f;
    float mode = 0.0f; // 0=glow/ember, 2=ring
};

struct RadioMessage {
    std::string speaker;
    std::string text;
    Vec3 color = Vec3(0.32f, 0.85f, 1.0f);
    float timer = 0.0f;
    float maxTimer = 5.0f;
};

struct Settings {
    bool invertY = false;
    bool vsync = true;
    bool chaseCamera = false;
    bool mouseRelative = false;
    float mouseSensitivity = 1.0f;
    int difficulty = 1; // 0=Rookie, 1=Veteran, 2=Ace
    int skirmishSector = 0;
    int skirmishShip = CLASS_SABER;
};

struct ProfileStats {
    int bestSkirmishScore = 0;
    int bestSkirmishWave = 0;
    int missionsCompleted = 0;
    int totalKills = 0;
};

struct MissionStats {
    bool victory = false;
    int kills = 0;
    int shotsFired = 0;
    int shotsHit = 0;
    int missilesFired = 0;
    int damageTaken = 0;
    int wingmenAlive = 0;
    int wingmenTotal = 0;
    float elapsedSec = 0.0f;
    std::string medal = "NONE";
    std::string summary;
};

struct HUDButton {
    float x, y, w, h;
    std::string label;
    int actionId;
};

class GameSim {
public:
    GameSim();

    void init(const MeshLibrary* meshes, AudioEngine* audio);
    void update(float dt, const InputState& input, PlatformWindow& win, Renderer& renderer);

    // Campaign / Skirmish control
    void startCampaignMission(int missionIdx, bool skipBriefing = false);
    void startSkirmish(int sectorIdx, ShipClass playerShip, int difficulty);
    void launchCurrentMission();
    void enterTitleMode();
    void setMode(GameMode m) { mode = m; }

    // Combat & order helpers (public for automated unit testing!)
    void applyDamageToShip(ShipEntity& target, float amount, const Vec3& hitFromWorldPos, bool isTorpedo = false, int attackerId = -1);
    void issueWingmanOrder(WingmanOrder order);
    void setPowerPreset(PowerPreset p);
    void pushRadio(const std::string& speaker, const std::string& text, const Vec3& color, float duration = 5.5f);
    bool checkCurrentNavCleared() const;
    int countActiveHostiles() const;
    int countAliveShieldGens(const ShipEntity& cap) const;
    ShipEntity* getPlayer();
    const ShipEntity* getPlayer() const;
    ShipEntity* findShip(int id);
    const ShipEntity* findShip(int id) const;

    // Render gathering
    void buildRenderScene(Renderer& renderer, const MeshLibrary& meshes, float timeSec);

    // Deterministic showcase scenes for visual verification (--capture-scene)
    void setupCaptureScene(const std::string& sceneName, const MeshLibrary& meshes);

    // Profile persistence
    void loadProfile();
    void saveProfile() const;

    // Public game state for HUD & tests
    GameMode mode = MODE_TITLE;
    bool isSkirmish = false;
    int currentMissionIdx = 0;
    int currentNavIdx = 0;
    int skirmishWave = 1;
    int skirmishScore = 0;
    MissionDef activeMission;
    SectorVisuals activeSector;
    MissionStats lastStats;
    Settings settings;
    ProfileStats profile;

    int playerId = -1;
    int lockedTargetId = -1;
    MissileType selectedMissile = MSL_HEATSEEK;
    int missileAmmo[MSL_COUNT] = {6, 4, 2};
    int decoyAmmo = 8;
    PowerPreset powerPreset = PWR_BALANCED;
    WingmanOrder squadOrder = ORDER_FORM_ON_ME;

    float lockProgress = 0.0f;
    bool missileLocked = false;
    bool incomingMissileAlert = false;
    float hitMarkerTimer = 0.0f;
    float damageFlashTimer = 0.0f;
    float launchSequenceTimer = 0.0f;
    float warpTimer = 0.0f;
    float screenShake = 0.0f;
    float simTime = 0.0f;
    float fpsSmoothed = 60.0f;
    float uiRumbleLow = 0.0f;
    float uiRumbleHigh = 0.0f;
    bool navClearAnnounced = false;
    bool shieldGenWarned = false;
    bool forceCaptureCockpit = false;
    bool forceCaptureChase = false;

    std::vector<ShipEntity> ships;
    std::vector<Projectile> projectiles;
    std::vector<DecoyFlare> decoys;
    std::vector<Asteroid> asteroids;
    std::vector<Particle> particles;
    std::vector<RadioMessage> radioQueue;

    // Menu state & clickable buttons populated by HUD
    int menuCursor = 0;
    std::vector<HUDButton> activeButtons;
    void handleMenuAction(int actionId, PlatformWindow& win, Renderer& renderer);

    // Cached camera matrices for HUD projection
    Mat4 lastView;
    Mat4 lastProj;
    Vec3 lastCamPos;
    Quat lastCamRot = Quat::identity();

private:
    ShipEntity& spawnShip(ShipClass cls, Faction faction, const std::string& callsign,
                          const Vec3& pos, const Quat& rot, bool isAce = false, bool isObjective = false);
    void spawnNavWave(const NavPointDef& nav, bool placePlayerInCarrier);
    void spawnSkirmishWave(int wave);
    void spawnAsteroids(float density, const Vec3& center, uint32_t seed);
    void spawnExplosion(const Vec3& pos, float scale, bool isCapital);
    void fireWeapon(ShipEntity& s, bool secondary);
    void fireTurret(ShipEntity& cap, SubSystem& ss, ShipEntity& target);
    void updateShipPhysics(ShipEntity& s, float dt);
    void updateAI(ShipEntity& s, float dt);
    void updateProjectiles(float dt);
    void updateParticles(float dt);
    void updateTitleFlyby(float dt);
    void cycleTarget(bool hostileOnly);
    void triggerNavJump();
    void finishMission(bool victory, const std::string& summary);

    const MeshLibrary* m_meshes = nullptr;
    AudioEngine* m_audio = nullptr;
    Rng m_rng{0xC0FFEE42u};
    int m_nextEntityId = 1;
    int m_nextProjId = 1;
    float m_missionElapsed = 0.0f;
    float m_endCheckTimer = 0.0f;
    float m_alertSfxTimer = 0.0f;
    float m_lockSfxTimer = 0.0f;
    float m_waveClearDelay = 0.0f;
    Vec3 m_captureCamPos;
    Quat m_captureCamRot = Quat::identity();
    bool m_useCaptureCam = false;
};

} // namespace vw
