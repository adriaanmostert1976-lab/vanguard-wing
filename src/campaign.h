#pragma once

#include "math3d.h"
#include "meshes.h"
#include "renderer.h"
#include <string>
#include <vector>

namespace vw {

enum Faction : int {
    FACTION_CONFED = 0,
    FACTION_KRELL = 1,
    FACTION_NEUTRAL = 2
};

enum ShipClass : int {
    CLASS_SABER = 0,
    CLASS_DART,
    CLASS_BROADSWORD,
    CLASS_CARRIER,
    CLASS_FREIGHTER,
    CLASS_VIPERA,
    CLASS_TALON,
    CLASS_GORGON,
    CLASS_DESTROYER,
    CLASS_DREADNOUGHT,
    CLASS_COUNT
};

struct ShipStats {
    const char* name;
    const char* shortCode;
    MeshId mesh;
    float maxSpeed;
    float afterburnerSpeed;
    float accel;
    float turnRate;       // rad/s
    float maxShieldFore;
    float maxShieldAft;
    float shieldRegen;    // per second
    float maxHull;
    float weaponEnergyMax;
    float weaponRegen;
    float afterburnerMax;
    float collisionRadius;
    float gunDamage;
    float gunSpeed;
    float gunCooldown;
    bool isCapital;
    int scoreValue;
};

const ShipStats& getShipStats(ShipClass cls);

struct SpawnEntry {
    ShipClass shipClass = CLASS_VIPERA;
    Faction faction = FACTION_KRELL;
    std::string callsign;
    Vec3 localOffset;
    bool isAce = false;
    bool isObjective = false;
};

struct NavPointDef {
    std::string label;
    std::string objectiveText;
    Vec3 position;
    std::vector<SpawnEntry> spawns;
    std::string entrySpeaker;
    std::string entryRadio;
    bool hasCarrier = false;
};

struct MissionDef {
    int index = 0; // 0..4
    std::string code;
    std::string title;
    std::string sectorName;
    std::string briefingSummary;
    std::string primaryObjective;
    std::string secondaryObjective;
    std::string wingmenNames;
    SectorVisuals visuals;
    ShipClass playerShip = CLASS_SABER;
    int playerTorpedoes = 2;
    int wingmanCount = 1;
    std::vector<std::string> wingmanCallsigns;
    std::vector<NavPointDef> navPoints;
    bool protectCarrier = false;
    bool protectFreighters = false;
};

const std::vector<MissionDef>& getCampaignMissions();
SectorVisuals getSectorVisuals(int sectorIdx);

} // namespace vw
