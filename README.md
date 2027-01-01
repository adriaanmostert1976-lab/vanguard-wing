# Vanguard Wing

A bespoke **Wing Commander-inspired 3D space combat simulator** engineered from scratch in **C++20 + OpenGL 4.5/4.6 Core** (zero third-party library dependencies, zero external runtime DLLs), tuned specifically for **Windows 11 PCs with an NVIDIA RTX 5090 Mobile GPU**.

![In-Cockpit Dogfight](docs/screenshots/dogfight.png)

## Highlights & RTX 5090 Mobile Tuning
- **Automatic Discrete GPU Selection**: Exports `NvOptimusEnablement = 1` and `AmdPowerXpressRequestHighPerformance = 1` so hybrid-graphics laptops automatically route `VanguardWing.exe` to your **RTX 5090 Mobile**.
- **True Native 4K / QHD Scaling**: Per-Monitor DPI v2 aware with borderless native-resolution fullscreen (`F11` / `Alt+Enter` toggles windowed mode) and live GPU/FPS/Preset telemetry in the HUD.
- **Multi-Pass HDR Volumetric Pipeline (`ULTRA RTX` Preset)**:
  - **Raymarched 3D Volumetric Nebulae** with Henyey-Greenstein forward scattering across 5 unique sector color themes.
  - **Analytical Ray-Sphere Planets & Shadow-Casting Rings** with storm bands, atmospheric Rayleigh rim glow, and Cassini divisions.
  - **Cook-Torrance PBR Metallic Ships** with procedural hull paneling, edge wear, and animated **hexagonal energy shields**.
  - **Up to 24 Dynamic Combat Point Lights** (explosions, laser fire, missiles, and decoys illuminate hulls and cockpit struts).
  - **5-Level Dual-Kawase HDR Bloom + Anamorphic Horizontal Lens Flare + ACES Filmic Tone Mapping** with 4x MSAA.
- **Real-Time 48kHz Stereo Procedural Audio**: Zero external `.wav` files — synthesized lasers, tachyon cannons, missile locks, incoming klaxons, booming capital explosions, engine hum, and an adaptive heroic space score via Win32 `waveOut`.
- **Full Wing Commander Gameplay**:
  - **5-Mission Vega Sector Campaign**: Carrier briefing, animated catapult launch from *TCS Sovereign*, multi-waypoint nav jumps (`N`), AI wingmen (*Valkyrie* & *Anvil*) with `F1`–`F4` radio commands, Fore/Aft directional shields, `1`–`4` power allocation, destructible capital ship Shield Generators & turrets, Proton Torpedoes, and campaign medals.
  - **Instant Skirmish Mode**: Endless escalating waves across any sector with selectable fighter (*F-88 Saber*, *F-64 Dart*, *B-12 Broadsword*), boss capital warships every 4th wave, and saved local high scores.
  - **Controls**: Mouse-yoke + WASD/Keyboard + automatic **Xbox/XInput Gamepad** with rumble feedback.

## Screenshots

| Title Screen | Carrier Briefing |
| :---: | :---: |
| ![Title](docs/screenshots/title.png) | ![Briefing](docs/screenshots/briefing.png) |

| Capital Ship Assault (*KIS Warclaw*) | External Chase View (*Kestrel Belt*) |
| :---: | :---: |
| ![Capship](docs/screenshots/capship.png) | ![Chase](docs/screenshots/chase.png) |

## Quick Start (Windows 10/11)
1. Open the [**Releases**](https://github.com/adriaanmostert1976-lab/vanguard-wing/releases) page and download **`VanguardWing-Windows-x64.zip`**.
2. Extract the zip to any folder.
3. Double-click **`VanguardWing.exe`** — no installer, redistributables, or extra DLLs needed!
   - Launch with `--windowed` for a `1600x900` window.
   - Launch with `--run-tests` to execute the automated simulation test suite.

## Campaign Missions
1. **OP-01: FIRST WATCH** (*Vega Frontier* — Crimson & Gold Nebula): Launch from *TCS Sovereign* with *Valkyrie*, clear *Vipera* scouts and *Talon* interceptors.
2. **OP-02: IRON CONVOY** (*Kestrel Belt* — Emerald Nebula & Asteroid Field): Escort *SS Meridian* and *SS Orion* against *Gorgon* torpedo bombers.
3. **OP-03: GHOST SIGNAL** (*Helios Rift* — Indigo & Magenta Supernova): Duel Krellian Ace *Bloodfang*.
4. **OP-04: BROKEN LANCE** (*Obsidian Gate* — Fiery Orange Accretion Nebula): Destroy the 2 Shield Generators on Destroyer *KIS Warclaw*, then sink it with Proton Torpedoes!
5. **OP-05: AEGIS STAND** (*Draconis Core* — Violet & Solar-Gold Nebula): Protect *TCS Sovereign* and defeat the colossal Dreadnought *KIS Sovereign's Bane*.

## Building from Source
### Windows (Visual Studio 2022)
```powershell
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
.\build\Release\VanguardWing.exe
```

### Linux (GCC / OpenGL 4.5)
```bash
cmake -B build-linux -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux -j$(nproc)
./build-linux/VanguardWing
```

See [CONTROLS.txt](CONTROLS.txt) for full flight, weapons, wingman, and gamepad mappings.
