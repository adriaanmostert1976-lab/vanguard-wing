#include "audio.h"
#include "math3d.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <thread>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <mmsystem.h>
#endif

namespace vw {

namespace {
constexpr int SAMPLE_RATE = 48000;
constexpr int BUF_FRAMES = 1024;
constexpr int NUM_BUFFERS = 3;

static float fastNoise(uint32_t& state) {
    uint32_t x = state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    state = x;
    return (static_cast<float>(x & 0xFFFFu) / 32767.5f) - 1.0f;
}
} // namespace

struct AudioEngine::PlatformAudio {
    std::atomic<bool> running{false};
    std::thread worker;
#if defined(_WIN32)
    HWAVEOUT hWaveOut = nullptr;
    HANDLE hEvent = nullptr;
    WAVEHDR headers[NUM_BUFFERS] = {};
    int16_t pcm[NUM_BUFFERS][BUF_FRAMES * 2] = {};
#endif
};

AudioEngine::AudioEngine() {
    m_voices.resize(32);
}

AudioEngine::~AudioEngine() {
    shutdown();
}

bool AudioEngine::init(bool silentHeadless) {
    if (m_initialized) return true;
    m_initialized = true;
    if (silentHeadless) return true;

#if defined(_WIN32)
    m_plat = new PlatformAudio();
    WAVEFORMATEX wfx = {};
    wfx.wFormatTag = WAVE_FORMAT_PCM;
    wfx.nChannels = 2;
    wfx.nSamplesPerSec = SAMPLE_RATE;
    wfx.wBitsPerSample = 16;
    wfx.nBlockAlign = 4;
    wfx.nAvgBytesPerSec = SAMPLE_RATE * 4;

    m_plat->hEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (waveOutOpen(&m_plat->hWaveOut, WAVE_MAPPER, &wfx,
                    reinterpret_cast<DWORD_PTR>(m_plat->hEvent), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        CloseHandle(m_plat->hEvent);
        delete m_plat;
        m_plat = nullptr;
        return false;
    }

    for (int i = 0; i < NUM_BUFFERS; ++i) {
        m_plat->headers[i].lpData = reinterpret_cast<LPSTR>(m_plat->pcm[i]);
        m_plat->headers[i].dwBufferLength = BUF_FRAMES * 2 * sizeof(int16_t);
        waveOutPrepareHeader(m_plat->hWaveOut, &m_plat->headers[i], sizeof(WAVEHDR));
        waveOutWrite(m_plat->hWaveOut, &m_plat->headers[i], sizeof(WAVEHDR));
    }

    m_plat->running.store(true);
    m_plat->worker = std::thread([this]() {
        float mix[BUF_FRAMES * 2];
        while (m_plat->running.load()) {
            bool queuedAny = false;
            for (int i = 0; i < NUM_BUFFERS; ++i) {
                if (m_plat->headers[i].dwFlags & WHDR_DONE) {
                    std::memset(mix, 0, sizeof(mix));
                    mixBlock(mix, BUF_FRAMES);
                    for (int s = 0; s < BUF_FRAMES * 2; ++s) {
                        float v = clampf(mix[s], -1.0f, 1.0f);
                        m_plat->pcm[i][s] = static_cast<int16_t>(v * 32000.0f);
                    }
                    m_plat->headers[i].dwFlags &= ~WHDR_DONE;
                    waveOutWrite(m_plat->hWaveOut, &m_plat->headers[i], sizeof(WAVEHDR));
                    queuedAny = true;
                }
            }
            if (!queuedAny) {
                WaitForSingleObject(m_plat->hEvent, 25);
            }
        }
    });
#endif
    return true;
}

void AudioEngine::shutdown() {
    if (m_plat) {
        m_plat->running.store(false);
#if defined(_WIN32)
        if (m_plat->hEvent) SetEvent(m_plat->hEvent);
#endif
        if (m_plat->worker.joinable()) m_plat->worker.join();
#if defined(_WIN32)
        if (m_plat->hWaveOut) {
            waveOutReset(m_plat->hWaveOut);
            for (int i = 0; i < NUM_BUFFERS; ++i) {
                waveOutUnprepareHeader(m_plat->hWaveOut, &m_plat->headers[i], sizeof(WAVEHDR));
            }
            waveOutClose(m_plat->hWaveOut);
        }
        if (m_plat->hEvent) CloseHandle(m_plat->hEvent);
#endif
        delete m_plat;
        m_plat = nullptr;
    }
    m_initialized = false;
}

void AudioEngine::playSFX(SoundId id, float volume, float pan, float pitch) {
    std::lock_guard<std::mutex> lk(m_mutex);
    for (auto& v : m_voices) {
        if (!v.active) {
            v.active = true;
            v.id = id;
            v.pos = 0.0f;
            v.volume = clampf(volume, 0.0f, 1.2f);
            v.pan = clampf(pan, -1.0f, 1.0f);
            v.pitch = clampf(pitch, 0.4f, 2.2f);
            v.rng = (m_noiseState = m_noiseState * 1664525u + 1013904223u);
            switch (id) {
                case SFX_LASER_PLAYER:      v.duration = 0.16f; break;
                case SFX_TACHYON:           v.duration = 0.22f; break;
                case SFX_LASER_ENEMY:       v.duration = 0.15f; break;
                case SFX_MISSILE_LAUNCH:    v.duration = 0.55f; break;
                case SFX_LOCK_CHIRP:        v.duration = 0.06f; break;
                case SFX_LOCK_SOLID:        v.duration = 0.18f; break;
                case SFX_INCOMING_ALERT:    v.duration = 0.24f; break;
                case SFX_SHIELD_HIT:        v.duration = 0.24f; break;
                case SFX_HULL_HIT:          v.duration = 0.18f; break;
                case SFX_HIT_CONFIRM:       v.duration = 0.05f; break;
                case SFX_EXPLOSION_SMALL:   v.duration = 0.90f; break;
                case SFX_EXPLOSION_CAPITAL: v.duration = 2.60f; break;
                case SFX_RADIO_BEEP:        v.duration = 0.12f; break;
                case SFX_UI_CLICK:          v.duration = 0.05f; break;
                case SFX_AFTERBURNER:       v.duration = 0.60f; break;
                case SFX_WARP_JUMP:         v.duration = 1.60f; break;
                case SFX_DECOY_FLARE:       v.duration = 0.35f; break;
                default:                    v.duration = 0.20f; break;
            }
            return;
        }
    }
}

void AudioEngine::setEngineState(float throttle01, bool afterburner, float combatIntensity01, bool inFlight) {
    std::lock_guard<std::mutex> lk(m_mutex);
    m_throttle = clampf(throttle01, 0.0f, 1.0f);
    m_afterburner = afterburner;
    m_combatIntensity = clampf(combatIntensity01, 0.0f, 1.0f);
    m_inFlight = inFlight;
}

void AudioEngine::setMasterVolume(float vol01) {
    std::lock_guard<std::mutex> lk(m_mutex);
    m_masterVolume = clampf(vol01, 0.0f, 1.0f);
}

float AudioEngine::synthesizeSample(Voice& v, float dt) {
    float t = v.pos;
    float u = t / std::max(0.001f, v.duration);
    v.pos += dt;
    if (v.pos >= v.duration) {
        v.active = false;
        return 0.0f;
    }
    float p = v.pitch;
    float n = fastNoise(v.rng);
    float s = 0.0f;

    switch (v.id) {
        case SFX_LASER_PLAYER: {
            float freq = lerpf(1080.0f, 180.0f, u) * p;
            float env = (1.0f - u) * (1.0f - u);
            s = (std::sin(t * freq * TWO_PI) * 0.7f + std::sin(t * freq * 2.0f * TWO_PI) * 0.3f) * env * 0.45f;
            break;
        }
        case SFX_TACHYON: {
            float freq = lerpf(720.0f, 95.0f, std::sqrt(u)) * p;
            float env = std::pow(1.0f - u, 1.5f);
            s = (std::sin(t * freq * TWO_PI) + n * 0.16f) * env * 0.46f;
            break;
        }
        case SFX_LASER_ENEMY: {
            float freq = lerpf(620.0f, 160.0f, u) * p;
            s = std::sin(t * freq * TWO_PI) * (1.0f - u) * 0.32f;
            break;
        }
        case SFX_MISSILE_LAUNCH: {
            float env = smoothstep(0.0f, 0.06f, u) * (1.0f - u);
            s = (n * 0.65f + std::sin(t * lerpf(240.0f, 80.0f, u) * TWO_PI) * 0.35f) * env * 0.62f;
            break;
        }
        case SFX_LOCK_CHIRP: {
            s = std::sin(t * 1480.0f * p * TWO_PI) * (1.0f - u) * 0.25f;
            break;
        }
        case SFX_LOCK_SOLID: {
            float tone = (std::fmod(t, 0.06f) < 0.035f) ? 1.0f : 0.35f;
            s = std::sin(t * 1920.0f * TWO_PI) * tone * (1.0f - u * 0.4f) * 0.30f;
            break;
        }
        case SFX_INCOMING_ALERT: {
            float freq = (std::fmod(t, 0.12f) < 0.06f) ? 980.0f : 690.0f;
            s = std::sin(t * freq * TWO_PI) * 0.28f;
            break;
        }
        case SFX_SHIELD_HIT: {
            float fm = std::sin(t * 36.0f * TWO_PI) * 140.0f;
            float env = std::pow(1.0f - u, 1.8f);
            s = (std::sin((t * 320.0f + fm) * TWO_PI) * 0.5f + n * 0.35f) * env * 0.52f;
            break;
        }
        case SFX_HULL_HIT: {
            float env = std::pow(1.0f - u, 2.2f);
            s = (n * 0.72f + std::sin(t * 115.0f * TWO_PI) * 0.55f) * env * 0.65f;
            break;
        }
        case SFX_HIT_CONFIRM: {
            s = std::sin(t * 2150.0f * TWO_PI) * (1.0f - u) * 0.20f;
            break;
        }
        case SFX_EXPLOSION_SMALL: {
            float env = std::pow(1.0f - u, 2.0f);
            float boom = std::sin(t * lerpf(110.0f, 34.0f, u) * TWO_PI) * env;
            float crack = n * env * 0.85f;
            s = (boom * 0.65f + crack * 0.55f) * 0.75f;
            break;
        }
        case SFX_EXPLOSION_CAPITAL: {
            float env = std::pow(1.0f - u, 1.45f);
            float sub = std::sin(t * lerpf(85.0f, 22.0f, u) * TWO_PI) * 0.8f;
            float rumble = n * (0.65f + 0.35f * std::sin(t * 12.0f * TWO_PI));
            s = (sub + rumble * 0.7f) * env * 0.90f;
            break;
        }
        case SFX_RADIO_BEEP: {
            float f = (u < 0.5f) ? 1120.0f : 1560.0f;
            s = std::sin(t * f * TWO_PI) * 0.20f * (1.0f - u * 0.3f);
            break;
        }
        case SFX_UI_CLICK: {
            s = std::sin(t * 880.0f * TWO_PI) * (1.0f - u) * 0.16f;
            break;
        }
        case SFX_AFTERBURNER: {
            float env = smoothstep(0.0f, 0.12f, u) * (1.0f - u);
            s = (n * 0.55f + std::sin(t * lerpf(70.0f, 150.0f, u) * TWO_PI) * 0.45f) * env * 0.48f;
            break;
        }
        case SFX_WARP_JUMP: {
            float env = smoothstep(0.0f, 0.15f, u) * smoothstep(1.0f, 0.6f, u);
            float sweep = lerpf(90.0f, 520.0f, u * u);
            s = (std::sin(t * sweep * TWO_PI) * 0.55f + n * 0.25f) * env * 0.50f;
            break;
        }
        case SFX_DECOY_FLARE: {
            float env = 1.0f - u;
            s = (n * 0.5f + std::sin(t * lerpf(1600.0f, 600.0f, u) * TWO_PI) * 0.3f) * env * 0.40f;
            break;
        }
        default:
            break;
    }
    return s * v.volume;
}

void AudioEngine::mixBlock(float* interleavedStereo, int frames) {
    const float dt = 1.0f / static_cast<float>(SAMPLE_RATE);
    std::lock_guard<std::mutex> lk(m_mutex);

    // D minor heroic chord progression (Wing Commander inspired)
    static const float BASS_ROOTS[4] = {73.42f, 58.27f, 65.41f, 55.00f}; // D2, Bb1, C2, A1
    static const float ARP_NOTES[4][4] = {
        {293.66f, 349.23f, 440.00f, 587.33f}, // Dm
        {233.08f, 293.66f, 349.23f, 466.16f}, // Bb
        {261.63f, 329.63f, 392.00f, 523.25f}, // C
        {220.00f, 277.18f, 329.63f, 440.00f}  // A
    };

    for (int i = 0; i < frames; ++i) {
        float L = 0.0f, R = 0.0f;

        // 1. Active SFX voices with stereo panning
        for (auto& v : m_voices) {
            if (!v.active) continue;
            float smp = synthesizeSample(v, dt);
            float gL = std::sqrt(0.5f * (1.0f - v.pan));
            float gR = std::sqrt(0.5f * (1.0f + v.pan));
            L += smp * gL;
            R += smp * gR;
        }

        // 2. Subtle cockpit engine hum + afterburner roar
        if (m_inFlight) {
            float engFreq = 46.0f + m_throttle * 58.0f + (m_afterburner ? 26.0f : 0.0f);
            m_enginePhase += engFreq * dt;
            if (m_enginePhase >= 1.0f) m_enginePhase -= 1.0f;
            float eng = std::sin(m_enginePhase * TWO_PI) * 0.055f +
                        std::sin(m_enginePhase * 2.0f * TWO_PI) * 0.025f;
            if (m_afterburner) {
                eng += fastNoise(m_noiseState) * 0.085f;
            }
            L += eng;
            R += eng;
        }

        // 3. Adaptive orchestral-synth space score
        if (m_musicEnabled) {
            double mt = m_musicTime;
            m_musicTime += dt;
            int bar = static_cast<int>(mt / 3.2) % 4;
            double barPos = std::fmod(mt, 3.2);
            float root = BASS_ROOTS[bar];

            // Warm synth pad chord
            float pad = std::sin(mt * root * 2.0 * TWO_PI) * 0.032f +
                        std::sin(mt * ARP_NOTES[bar][1] * 0.5 * TWO_PI) * 0.020f +
                        std::sin(mt * ARP_NOTES[bar][2] * 0.5 * TWO_PI) * 0.018f;
            float padEnv = smoothstep(0.0f, 0.4f, static_cast<float>(barPos)) *
                           smoothstep(3.2f, 2.7f, static_cast<float>(barPos));

            // Combat bass pulse + heroic arpeggio scales with combat intensity
            float beatRate = lerpf(2.5f, 5.0f, m_combatIntensity);
            double beatPos = std::fmod(mt * beatRate, 1.0);
            float bassEnv = std::pow(1.0f - static_cast<float>(beatPos), 3.0f);
            float bass = std::sin(mt * root * TWO_PI) * bassEnv * lerpf(0.025f, 0.085f, m_combatIntensity);

            int step = static_cast<int>(mt * beatRate) % 4;
            float arpFreq = ARP_NOTES[bar][step];
            float arpEnv = std::pow(1.0f - static_cast<float>(beatPos), 2.4f);
            float arp = std::sin(mt * arpFreq * TWO_PI) * arpEnv * lerpf(0.015f, 0.048f, m_combatIntensity);

            float musL = (pad * padEnv + bass + arp * 0.85f);
            float musR = (pad * padEnv + bass + arp * 1.00f);
            L += musL;
            R += musR;
        }

        // Soft clip & master gain
        L = std::tanh(L * m_masterVolume);
        R = std::tanh(R * m_masterVolume);
        interleavedStereo[i * 2 + 0] = L;
        interleavedStereo[i * 2 + 1] = R;
    }
}

} // namespace vw
