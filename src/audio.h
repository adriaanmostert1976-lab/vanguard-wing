#pragma once

#include <cstdint>
#include <mutex>
#include <vector>

namespace vw {

enum SoundId : int {
    SFX_LASER_PLAYER = 0,
    SFX_TACHYON,
    SFX_LASER_ENEMY,
    SFX_MISSILE_LAUNCH,
    SFX_LOCK_CHIRP,
    SFX_LOCK_SOLID,
    SFX_INCOMING_ALERT,
    SFX_SHIELD_HIT,
    SFX_HULL_HIT,
    SFX_HIT_CONFIRM,
    SFX_EXPLOSION_SMALL,
    SFX_EXPLOSION_CAPITAL,
    SFX_RADIO_BEEP,
    SFX_UI_CLICK,
    SFX_AFTERBURNER,
    SFX_WARP_JUMP,
    SFX_DECOY_FLARE,
    SFX_COUNT
};

class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();

    bool init(bool silentHeadless);
    void shutdown();

    void playSFX(SoundId id, float volume = 0.7f, float pan = 0.0f, float pitch = 1.0f);
    void setEngineState(float throttle01, bool afterburner, float combatIntensity01, bool inFlight);
    void setMasterVolume(float vol01);
    float getMasterVolume() const { return m_masterVolume; }
    void setMusicEnabled(bool on) { m_musicEnabled = on; }
    bool isMusicEnabled() const { return m_musicEnabled; }

    // Exposed for automated unit test verification
    void mixBlock(float* interleavedStereo, int frames);

private:
    struct Voice {
        bool active = false;
        SoundId id = SFX_LASER_PLAYER;
        float pos = 0.0f;
        float duration = 0.2f;
        float volume = 0.5f;
        float pan = 0.0f;
        float pitch = 1.0f;
        uint32_t rng = 12345u;
    };

    float synthesizeSample(Voice& v, float dt);

    struct PlatformAudio;
    PlatformAudio* m_plat = nullptr;

    std::mutex m_mutex;
    std::vector<Voice> m_voices;
    float m_masterVolume = 0.75f;
    bool m_musicEnabled = true;
    bool m_inFlight = false;
    float m_throttle = 0.0f;
    bool m_afterburner = false;
    float m_combatIntensity = 0.0f;
    double m_musicTime = 0.0;
    float m_enginePhase = 0.0f;
    uint32_t m_noiseState = 0x51A7F321u;
    bool m_initialized = false;
};

} // namespace vw
