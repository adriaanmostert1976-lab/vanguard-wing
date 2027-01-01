#include "campaign.h"

namespace vw {

const ShipStats& getShipStats(ShipClass cls) {
    static const ShipStats TABLE[CLASS_COUNT] = {
        // name, code, mesh, spd, abSpd, accel, turn, shdF, shdA, regen, hull, wMax, wReg, abMax, rad, dmg, pSpd, cd, isCap, score
        {"F-88 Saber",       "SABER",     MESH_SABER,       240, 480, 145, 2.05f, 140, 120, 6.5f, 180, 100, 17, 100, 7.2f,  15, 1180, 0.14f, false, 100},
        {"F-64 Dart",        "DART",      MESH_DART,        300, 560, 190, 2.55f, 100,  85, 7.5f, 130, 100, 19, 120, 6.4f,  13, 1260, 0.11f, false, 110},
        {"B-12 Broadsword",  "BROADSWRD", MESH_BROADSWORD,  195, 380, 105, 1.45f, 220, 200, 5.5f, 300, 120, 16,  90, 9.2f,  21, 1060, 0.18f, false, 160},
        {"TCS Sovereign",    "CARRIER",   MESH_CARRIER,      28,  28,   6, 0.04f, 950, 950, 6.0f, 3200,100, 10,   0, 160.0f, 24,  760, 0.90f, true,  1500},
        {"SS Cargo Hauler",  "FREIGHTER", MESH_FREIGHTER,    42,  42,  10, 0.08f, 260, 260, 3.0f, 800,  60,  6,   0, 52.0f,   0,  600, 2.00f, true,   500},
        {"Krellian Vipera",  "VIPERA",    MESH_VIPERA,      215, 390, 135, 1.90f,  50,  40, 2.5f,  72,  80, 12,  70, 5.8f,   8,  880, 0.34f, false,  150},
        {"Krellian Talon",   "TALON",     MESH_TALON,       238, 430, 150, 2.15f,  95,  80, 4.0f, 125,  90, 14,  85, 7.6f,  11,  940, 0.28f, false,  300},
        {"Krellian Gorgon",  "GORGON",    MESH_GORGON,      175, 310,  95, 1.25f, 130, 110, 3.5f, 210, 100, 12,  70, 9.0f,  16,  820, 0.38f, false,  400},
        {"KIS Destroyer",    "DESTROYER", MESH_DESTROYER,    24,  24,   6, 0.05f, 550, 550, 4.0f, 1800,100, 10,   0, 135.0f, 18,  720, 0.72f, true,  2000},
        {"KIS Dreadnought",  "DREADNGHT", MESH_DREADNOUGHT,  18,  18,   4, 0.03f, 950, 950, 5.0f, 3400,100, 10,   0, 210.0f, 22,  740, 0.58f, true,  5000}
    };
    int idx = clampi(static_cast<int>(cls), 0, CLASS_COUNT - 1);
    return TABLE[idx];
}

SectorVisuals getSectorVisuals(int sectorIdx) {
    static const SectorVisuals SECTORS[5] = {
        // 0: Vega Frontier — Crimson & Gold Nebula, Ringed Amber Gas Giant
        {
            "Vega Frontier",
            Vec3(0.58f, 0.36f, -0.73f), Vec3(1.00f, 0.88f, 0.68f), 2.8f,
            Vec3(0.72f, 0.13f, 0.10f), Vec3(0.06f, 0.09f, 0.24f), Vec3(0.96f, 0.48f, 0.12f),
            Vec3(0.20f, 0.11f, 0.15f), Vec3(0.06f, 0.04f, 0.07f),
            Vec3(-0.30f, 0.04f, -0.95f), 0.18f,
            Vec3(0.80f, 0.44f, 0.22f), Vec3(0.36f, 0.16f, 0.10f), Vec3(0.98f, 0.58f, 0.28f),
            true, 0.45f
        },
        // 1: Kestrel Belt — Emerald & Cyan Nebula, Dense Asteroid Field
        {
            "Kestrel Belt",
            Vec3(-0.56f, 0.38f, -0.73f), Vec3(0.88f, 0.98f, 0.96f), 2.7f,
            Vec3(0.07f, 0.48f, 0.36f), Vec3(0.03f, 0.10f, 0.22f), Vec3(0.24f, 0.86f, 0.68f),
            Vec3(0.09f, 0.19f, 0.21f), Vec3(0.03f, 0.07f, 0.08f),
            Vec3(0.32f, 0.06f, -0.94f), 0.18f,
            Vec3(0.20f, 0.58f, 0.56f), Vec3(0.09f, 0.24f, 0.32f), Vec3(0.36f, 0.95f, 0.85f),
            true, 1.00f
        },
        // 2: Helios Rift — Indigo & Magenta Supernova, Pulsar Star
        {
            "Helios Rift",
            Vec3(0.22f, 0.48f, -0.85f), Vec3(0.84f, 0.76f, 1.00f), 2.9f,
            Vec3(0.42f, 0.10f, 0.62f), Vec3(0.06f, 0.05f, 0.20f), Vec3(0.92f, 0.24f, 0.62f),
            Vec3(0.18f, 0.09f, 0.24f), Vec3(0.06f, 0.03f, 0.10f),
            Vec3(-0.36f, 0.12f, -0.92f), 0.17f,
            Vec3(0.44f, 0.22f, 0.68f), Vec3(0.18f, 0.10f, 0.36f), Vec3(0.90f, 0.38f, 0.96f),
            true, 0.55f
        },
        // 3: Obsidian Gate — Fiery Orange Accretion Nebula, Ringed Ice World
        {
            "Obsidian Gate",
            Vec3(0.68f, 0.26f, -0.68f), Vec3(1.00f, 0.74f, 0.46f), 3.0f,
            Vec3(0.76f, 0.22f, 0.05f), Vec3(0.12f, 0.06f, 0.06f), Vec3(0.96f, 0.58f, 0.16f),
            Vec3(0.24f, 0.12f, 0.09f), Vec3(0.08f, 0.04f, 0.03f),
            Vec3(-0.26f, 0.08f, -0.96f), 0.19f,
            Vec3(0.62f, 0.76f, 0.92f), Vec3(0.24f, 0.36f, 0.52f), Vec3(0.48f, 0.80f, 1.00f),
            true, 0.60f
        },
        // 4: Draconis Core — Violet & Solar-Gold Warzone Nebula, Shattered Giant
        {
            "Draconis Core",
            Vec3(-0.35f, 0.38f, -0.86f), Vec3(1.00f, 0.92f, 0.70f), 3.1f,
            Vec3(0.48f, 0.14f, 0.52f), Vec3(0.10f, 0.06f, 0.18f), Vec3(0.96f, 0.66f, 0.18f),
            Vec3(0.22f, 0.14f, 0.20f), Vec3(0.07f, 0.05f, 0.08f),
            Vec3(0.32f, 0.10f, -0.94f), 0.20f,
            Vec3(0.82f, 0.34f, 0.28f), Vec3(0.26f, 0.12f, 0.24f), Vec3(1.00f, 0.58f, 0.34f),
            true, 0.70f
        }
    };
    return SECTORS[clampi(sectorIdx, 0, 4)];
}

const std::vector<MissionDef>& getCampaignMissions() {
    static const std::vector<MissionDef> MISSIONS = {
        // Mission 1: FIRST WATCH
        {
            0, "OP-01", "FIRST WATCH", "Vega Frontier",
            "Krellian recon flights have crossed the Vega Frontier perimeter. Launch from TCS Sovereign with Lt. Elena 'Valkyrie' Vos and clear both patrol beacons before their main strike wing arrives.",
            "Destroy all Krellian patrol scouts at NAV 1 and NAV 2.",
            "Keep wingman Valkyrie alive through extraction.",
            "Lt. 'Valkyrie' Vos (F-64 Dart)",
            getSectorVisuals(0), CLASS_SABER, 2, 1, {"VALKYRIE"},
            {
                {
                    "NAV 1: PERIMETER", "Eliminate Krellian Vipera scouts", Vec3(0, 0, 0),
                    {
                        {CLASS_VIPERA, FACTION_KRELL, "VIPERA-1", { -90,  20, -680}, false, true},
                        {CLASS_VIPERA, FACTION_KRELL, "VIPERA-2", {  95, -15, -720}, false, true},
                        {CLASS_VIPERA, FACTION_KRELL, "VIPERA-3", {   0,  55, -820}, false, true}
                    },
                    "CAG VANCE", "Launch clear! Krellian Vipera scouts dead ahead at 700m. Clear them and press N for NAV 2.", true
                },
                {
                    "NAV 2: AMBUSH", "Defeat Krellian Talon intercept flight", Vec3(1400, 0, -2400),
                    {
                        {CLASS_TALON,  FACTION_KRELL, "TALON-1",  {-120,  25, -620}, false, true},
                        {CLASS_VIPERA, FACTION_KRELL, "VIPERA-4", {  90,  40, -680}, false, true},
                        {CLASS_VIPERA, FACTION_KRELL, "VIPERA-5", { -40, -30, -760}, false, true}
                    },
                    "VALKYRIE", "Tally Talon flight! Heavy fighters closing fast -- watch your lead pip!", false
                }
            },
            false, false
        },
        // Mission 2: IRON CONVOY
        {
            1, "OP-02", "IRON CONVOY", "Kestrel Belt",
            "Two Confederation freighters hauling reactor cores are transiting the dense Kestrel asteroid belt. Escort SS Meridian and SS Orion past Krellian Gorgon torpedo bombers.",
            "Protect the convoy and destroy all attacking raiders.",
            "Both freighters survive with >50% hull.",
            "Lt. 'Valkyrie' Vos & Capt. 'Anvil' Reyes",
            getSectorVisuals(1), CLASS_SABER, 2, 2, {"VALKYRIE", "ANVIL"},
            {
                {
                    "NAV 1: CONVOY", "Escort SS Meridian & SS Orion", Vec3(0, 0, 0),
                    {
                        {CLASS_FREIGHTER, FACTION_CONFED, "SS MERIDIAN", { -140, -20, -260}, false, false},
                        {CLASS_FREIGHTER, FACTION_CONFED, "SS ORION",    {  140,  15, -340}, false, false},
                        {CLASS_VIPERA,    FACTION_KRELL,  "RAIDER-1",    { -180,  45, -820}, false, true},
                        {CLASS_GORGON,    FACTION_KRELL,  "GORGON-1",    {  120,  10, -880}, false, true},
                        {CLASS_VIPERA,    FACTION_KRELL,  "RAIDER-2",    {   20, -30, -940}, false, true}
                    },
                    "SS MERIDIAN", "Vanguard flight, we are under attack by Gorgon bombers! Keep them off our cargo pods!", false
                },
                {
                    "NAV 2: BELT EXIT", "Defeat final raider wing", Vec3(-1200, 100, -2600),
                    {
                        {CLASS_GORGON, FACTION_KRELL, "GORGON-2", {-110,  20, -760}, false, true},
                        {CLASS_GORGON, FACTION_KRELL, "GORGON-3", { 120, -10, -800}, false, true},
                        {CLASS_TALON,  FACTION_KRELL, "ESCORT-1", {   0,  55, -720}, false, true}
                    },
                    "ANVIL", "More bombers exiting the asteroid shadow! Focus Gorgons before they drop torpedoes!", false
                }
            },
            false, true
        },
        // Mission 3: GHOST SIGNAL
        {
            2, "OP-03", "GHOST SIGNAL", "Helios Rift",
            "Long-range sensors caught a distress beacon inside the magenta storms of Helios Rift. Intelligence warns Krellian Ace 'Bloodfang' is hunting Federation pilots in this sector.",
            "Destroy the picket squad and defeat Ace 'Bloodfang'.",
            "Use wingman radio commands [F1-F4] to coordinate.",
            "Lt. 'Valkyrie' Vos & Capt. 'Anvil' Reyes",
            getSectorVisuals(2), CLASS_SABER, 3, 2, {"VALKYRIE", "ANVIL"},
            {
                {
                    "NAV 1: RIFT PICKET", "Sweep forward Krellian picket", Vec3(0, 0, 0),
                    {
                        {CLASS_TALON,  FACTION_KRELL, "SHADOW-1", {-120,  35, -690}, false, true},
                        {CLASS_TALON,  FACTION_KRELL, "SHADOW-2", { 130, -20, -720}, false, true},
                        {CLASS_VIPERA, FACTION_KRELL, "VIPERA-X", {   0,  60, -840}, false, true}
                    },
                    "VALKYRIE", "Sensors are lighting up in the nebula! Picket Talons inbound!", true
                },
                {
                    "NAV 2: BLOODFANG", "Defeat Krellian Ace BLOODFANG", Vec3(1800, -120, -2200),
                    {
                        {CLASS_TALON,  FACTION_KRELL, "BLOODFANG", {   0,  30, -680}, true,  true},
                        {CLASS_TALON,  FACTION_KRELL, "FANG-2",    {-140, -10, -740}, false, true},
                        {CLASS_GORGON, FACTION_KRELL, "FANG-3",    { 150,  25, -800}, false, true}
                    },
                    "BLOODFANG", "Federation fools... your bones will drift forever in the Helios Rift!", false
                }
            },
            false, false
        },
        // Mission 4: BROKEN LANCE
        {
            3, "OP-04", "BROKEN LANCE", "Obsidian Gate",
            "A Krellian destroyer, KIS Warclaw, has anchored at Obsidian Gate to stage an invasion. Load Proton Torpedoes, knock out its 2 Shield Generators first, then sink the warship!",
            "Destroy KIS Warclaw and its escort flight.",
            "Destroy both Shield Generator domes before torpedoing.",
            "Lt. 'Valkyrie' Vos & Capt. 'Anvil' Reyes",
            getSectorVisuals(3), CLASS_SABER, 4, 2, {"VALKYRIE", "ANVIL"},
            {
                {
                    "NAV 1: WARCLAW", "Knock out Shield Gens & sink KIS Warclaw", Vec3(0, 0, 0),
                    {
                        {CLASS_DESTROYER, FACTION_KRELL, "KIS WARCLAW", {   0,   0, -880}, false, true},
                        {CLASS_TALON,     FACTION_KRELL, "GUARD-1",     {-220,  60, -620}, false, true},
                        {CLASS_VIPERA,    FACTION_KRELL, "GUARD-2",     { 220, -35, -660}, false, true},
                        {CLASS_GORGON,    FACTION_KRELL, "GUARD-3",     {  80,  90, -960}, false, true}
                    },
                    "CAG VANCE", "There she is -- KIS Warclaw! Destroy her glowing Shield Generators first, then switch [M] to Proton Torpedoes!", true
                }
            },
            false, false
        },
        // Mission 5: AEGIS STAND
        {
            4, "OP-05", "AEGIS STAND", "Draconis Core",
            "Final showdown at Draconis Core! The colossal Krellian Dreadnought KIS Sovereign's Bane is moving to break TCS Sovereign. Protect our carrier, neutralize all 4 Shield Generators, and end the war!",
            "Destroy KIS Sovereign's Bane while protecting TCS Sovereign.",
            "Achieve Vega Sector Victory.",
            "TCS Sovereign + Valkyrie & Anvil",
            getSectorVisuals(4), CLASS_SABER, 6, 2, {"VALKYRIE", "ANVIL"},
            {
                {
                    "NAV 1: CORE BATTLE", "Destroy KIS Sovereign's Bane", Vec3(0, 0, 0),
                    {
                        {CLASS_DREADNOUGHT, FACTION_KRELL, "SOVEREIGNS BANE", {   0,  10, -1080}, false, true},
                        {CLASS_TALON,       FACTION_KRELL, "ELITE-1",         {-260,  70, -760},  true,  true},
                        {CLASS_TALON,       FACTION_KRELL, "ELITE-2",         { 260,  55, -780},  false, true},
                        {CLASS_GORGON,      FACTION_KRELL, "SIEGE-1",         {-140, -55, -920},  false, true},
                        {CLASS_VIPERA,      FACTION_KRELL, "SWARM-1",         { 180, -30, -840},  false, true}
                    },
                    "CAG VANCE", "All hands, battle stations! Protect TCS Sovereign and take down Sovereign's Bane! Good hunting, Vanguard!", true
                }
            },
            true, false
        }
    };
    return MISSIONS;
}

} // namespace vw
