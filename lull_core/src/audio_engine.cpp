#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#include "miniaudio.h"

#define TSF_IMPLEMENTATION
#include "music_composer.hpp"

#include "lull/audio_engine.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

#if defined(__linux__)
#include <dlfcn.h>
#include <pthread.h>
#if __has_include(<pulse/simple.h>)
#include <pulse/error.h>
#include <pulse/simple.h>
#define LULL_HAS_PULSE_HEADERS 1
#else
#define LULL_HAS_PULSE_HEADERS 0
#endif
#endif

namespace lull {

namespace {

constexpr int kSampleRate = 48000;
constexpr float kSampleRateF = 48000.0f;
constexpr float kInvSampleRate = 1.0f / kSampleRateF;
constexpr int kFftSize = 256;
constexpr int kCaptureBlock = 512;
constexpr int kPlaybackHistSize = 8192;
constexpr double kTau = 6.28318530717958647692;
constexpr float kTauF = 6.28318530717958647692f;

enum class PresetId : int {
    None = 0,
    VinylJazz,
    WindowRain,
    Glasshouse,
    ZenInk,
    SnowTemple,
    Horology,
    OrbitalRings,
    DeepSwell,
    AbyssalTide,
    ReefFlow,
    OrchardDusk,
    Courtyard,
    HearthAlcove,
    AuroraChoir,
    StratosAir,
    Porcelain,
    CrystalBowl,
    MagneticLab,
    OpticalAtelier,
    LoomPress,
};

std::string canonicalPresetName(const std::string &raw) {
    if (raw == "coffeehouse" || raw == "lofi_jazz") return "vinyl_jazz";
    if (raw == "felt_piano" || raw == "rain") return "window_rain";
    if (raw == "koto") return "zen_ink";
    if (raw == "music_box") return "horology";
    if (raw == "ocean_surf" || raw == "cello") return "deep_swell";
    if (raw == "kalimba") return "reef_flow";
    if (raw == "forest_wind" || raw == "nylon_guitar" || raw == "guitar") return "orchard_dusk";
    if (raw == "night_crickets") return "courtyard";
    if (raw == "hearth_fire" || raw == "folk_guitar") return "hearth_alcove";
    if (raw == "harp") return "stratos_air";
    if (raw == "quiet_room") return "crystal_bowl";
    if (raw == "vibraphone") return "magnetic_lab";
    if (raw == "dulcimer") return "optical_atelier";
    if (raw == "marimba") return "loom_press";
    return raw;
}

PresetId parsePreset(const std::string &raw) {
    const std::string s = canonicalPresetName(raw);
    if (s == "vinyl_jazz") return PresetId::VinylJazz;
    if (s == "window_rain") return PresetId::WindowRain;
    if (s == "glasshouse") return PresetId::Glasshouse;
    if (s == "zen_ink") return PresetId::ZenInk;
    if (s == "snow_temple") return PresetId::SnowTemple;
    if (s == "horology") return PresetId::Horology;
    if (s == "orbital_rings") return PresetId::OrbitalRings;
    if (s == "deep_swell") return PresetId::DeepSwell;
    if (s == "abyssal_tide") return PresetId::AbyssalTide;
    if (s == "reef_flow") return PresetId::ReefFlow;
    if (s == "orchard_dusk") return PresetId::OrchardDusk;
    if (s == "courtyard") return PresetId::Courtyard;
    if (s == "hearth_alcove") return PresetId::HearthAlcove;
    if (s == "aurora_choir") return PresetId::AuroraChoir;
    if (s == "stratos_air") return PresetId::StratosAir;
    if (s == "porcelain") return PresetId::Porcelain;
    if (s == "crystal_bowl") return PresetId::CrystalBowl;
    if (s == "magnetic_lab") return PresetId::MagneticLab;
    if (s == "optical_atelier") return PresetId::OpticalAtelier;
    if (s == "loom_press") return PresetId::LoomPress;
    return PresetId::None;
}

music::BedKind layer2BedForPreset(PresetId p) {
    switch (p) {
        case PresetId::WindowRain:
        case PresetId::Glasshouse:
            return music::BedKind::SoftRain;
        case PresetId::DeepSwell:
        case PresetId::AbyssalTide:
        case PresetId::ReefFlow:
            return music::BedKind::SoftOcean;
        case PresetId::HearthAlcove:
            return music::BedKind::WarmHearth;
        case PresetId::VinylJazz:
            return music::BedKind::VinylWarmth;
        case PresetId::None:
            return music::BedKind::None;
        default:
            return music::BedKind::SoftWind;
    }
}

/* ── Fast Real-Time Safe DSP Primitives (Zero Allocations) ─────────────────── */

struct Rng {
    uint32_t s = 0x243F6A88u;
    explicit Rng(uint32_t seed = 0x243F6A88u) : s(seed ? seed : 0x12345678u) {}
    float nextSigned() {
        uint32_t x = s;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        s = x;
        return static_cast<float>(static_cast<int32_t>(x)) * (1.0f / 2147483648.0f);
    }
    float nextUnit() {
        return 0.5f * (nextSigned() + 1.0f);
    }
};

/* Paul Kellet 1/f Pink Noise + 1/f^2 Brown Noise */
struct ColoredNoise {
    float b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
    float brown = 0;

    float nextPink(float white) {
        b0 = 0.99886f * b0 + white * 0.0555179f;
        b1 = 0.99332f * b1 + white * 0.0750759f;
        b2 = 0.96900f * b2 + white * 0.1538520f;
        b3 = 0.86650f * b3 + white * 0.3104856f;
        b4 = 0.55000f * b4 + white * 0.5329522f;
        b5 = -0.7616f * b5 - white * 0.0168980f;
        const float pink = (b0 + b1 + b2 + b3 + b4 + b5 + b6 + white * 0.5362f) * 0.11f;
        b6 = white * 0.115926f;
        return pink;
    }

    float nextBrown(float white) {
        brown = std::clamp(brown * 0.994f + white * 0.035f, -1.0f, 1.0f);
        return brown * 2.2f;
    }
};

/* Chamberlin State-Variable Filter (LP / BP / HP, stable up to ~8kHz at 48kHz) */
struct Svf {
    float lp = 0.0f;
    float bp = 0.0f;
    float hp = 0.0f;

    void process(float in, float cutoffHz, float q) {
        const float f = std::clamp(2.0f * std::sin(3.14159265f * std::clamp(cutoffHz, 25.0f, 9500.0f) * kInvSampleRate),
                                   0.003f, 0.72f);
        const float damp = std::clamp(1.0f / std::max(0.5f, q), 0.06f, 2.0f);
        lp += f * bp;
        hp = in - lp - damp * bp;
        bp += f * hp;
        // Flush denormals
        if (std::abs(lp) < 1e-20f) lp = 0.0f;
        if (std::abs(bp) < 1e-20f) bp = 0.0f;
    }
};

/* Polyphonic Modal Impact / Droplet / Bell / Wood-Pop / Escapement Voice */
struct ModalVoice {
    enum class Kind : uint8_t { Off = 0, BubbleChirp, WoodPop, BellChime, EscapementTick };
    Kind kind = Kind::Off;
    float panL = 0.707f, panR = 0.707f;
    float env = 0.0f;
    float decay = 0.999f;
    float freq = 440.0f;
    float targetFreq = 880.0f;
    float glide = 0.002f;
    float ph[3] = {0.0f, 0.0f, 0.0f};
    float ratio[3] = {1.0f, 2.756f, 5.404f};
    float amp[3] = {1.0f, 0.35f, 0.14f};
    float dec[3] = {0.9998f, 0.9995f, 0.9990f};

    void triggerBubble(float baseHz, float endHz, float gain, float pan) {
        kind = Kind::BubbleChirp;
        freq = baseHz;
        targetFreq = endHz;
        glide = 0.0022f;
        env = gain;
        decay = 0.9955f;
        ph[0] = 0.0f;
        panL = std::cos(pan * 1.5707963f);
        panR = std::sin(pan * 1.5707963f);
    }

    void triggerWoodPop(float baseHz, float gain, float pan) {
        kind = Kind::WoodPop;
        freq = baseHz;
        env = gain;
        ph[0] = ph[1] = ph[2] = 0.0f;
        ratio[0] = 1.0f;   amp[0] = 0.65f; dec[0] = 0.986f;
        ratio[1] = 2.08f;  amp[1] = 0.45f; dec[1] = 0.975f;
        ratio[2] = 3.55f;  amp[2] = 0.25f; dec[2] = 0.960f;
        panL = std::cos(pan * 1.5707963f);
        panR = std::sin(pan * 1.5707963f);
    }

    void triggerBell(float baseHz, float gain, float pan, float tailSec, float r2 = 2.756f, float r3 = 5.404f) {
        kind = Kind::BellChime;
        freq = baseHz;
        env = gain;
        ph[0] = ph[1] = ph[2] = 0.0f;
        ratio[0] = 1.0f; amp[0] = 0.68f; dec[0] = std::exp(-3.5f / (std::max(0.4f, tailSec) * kSampleRateF));
        ratio[1] = r2;   amp[1] = 0.24f; dec[1] = std::exp(-5.8f / (std::max(0.4f, tailSec) * kSampleRateF));
        ratio[2] = r3;   amp[2] = 0.10f; dec[2] = std::exp(-9.0f / (std::max(0.4f, tailSec) * kSampleRateF));
        panL = std::cos(pan * 1.5707963f);
        panR = std::sin(pan * 1.5707963f);
    }

    void triggerTick(float baseHz, float gain, float pan) {
        kind = Kind::EscapementTick;
        freq = baseHz;
        env = gain;
        ph[0] = ph[1] = ph[2] = 0.0f;
        ratio[0] = 1.0f;  amp[0] = 0.55f; dec[0] = 0.974f;
        ratio[1] = 1.88f; amp[1] = 0.35f; dec[1] = 0.958f;
        ratio[2] = 3.12f; amp[2] = 0.18f; dec[2] = 0.935f;
        panL = std::cos(pan * 1.5707963f);
        panR = std::sin(pan * 1.5707963f);
    }

    void render(float &outL, float &outR) {
        if (kind == Kind::Off) return;
        float s = 0.0f;
        if (kind == Kind::BubbleChirp) {
            freq += (targetFreq - freq) * glide;
            ph[0] += freq * kInvSampleRate;
            if (ph[0] >= 1.0f) ph[0] -= 1.0f;
            s = std::sin(ph[0] * kTauF) * env;
            env *= decay;
            if (env < 0.0004f) kind = Kind::Off;
        } else {
            float maxA = 0.0f;
            for (int m = 0; m < 3; ++m) {
                ph[m] += (freq * ratio[m]) * kInvSampleRate;
                if (ph[m] >= 1.0f) ph[m] -= 1.0f;
                s += std::sin(ph[m] * kTauF) * amp[m];
                amp[m] *= dec[m];
                maxA = std::max(maxA, amp[m]);
            }
            s *= env;
            if (maxA * env < 0.0003f) kind = Kind::Off;
        }
        outL += s * panL;
        outR += s * panR;
    }
};

/* Karplus-Strong Plucked String Voice (Koto / Acoustic Harp for Sumi / Chladni) */
struct PluckedString {
    static constexpr int kMaxDelay = 640;
    std::array<float, kMaxDelay> buf{};
    int len = 240;
    int pos = 0;
    float lp = 0.0f;
    float damp = 0.9965f;
    float panL = 0.707f, panR = 0.707f;
    bool active = false;

    void pluck(float freqHz, float gain, float pan, Rng &rng) {
        len = std::clamp(static_cast<int>(kSampleRateF / std::max(90.0f, freqHz)), 24, kMaxDelay - 1);
        pos = 0;
        lp = 0.0f;
        float prev = 0.0f;
        for (int i = 0; i < len; ++i) {
            // Soft finger-pluck lowpassed excitation
            const float n = rng.nextSigned() * gain;
            prev = prev * 0.62f + n * 0.38f;
            buf[i] = prev;
        }
        panL = std::cos(pan * 1.5707963f);
        panR = std::sin(pan * 1.5707963f);
        active = true;
    }

    void render(float &outL, float &outR) {
        if (!active) return;
        const int next = (pos + 1) % len;
        const float s = 0.5f * (buf[pos] + buf[next]) * damp;
        lp = lp * 0.25f + s * 0.75f;
        buf[pos] = lp;
        pos = next;
        outL += lp * panL;
        outR += lp * panR;
        if (std::abs(lp) < 1e-5f && pos == 0) {
            float energy = 0.0f;
            for (int i = 0; i < len; i += 8) energy += std::abs(buf[i]);
            if (energy < 1e-4f) active = false;
        }
    }
};

/* Warm Electric Piano (Rhodes) Polyphonic Chord Engine for Vinyl Jazz (Hi-Fi) */
struct RhodesChordVoice {
    float ph = 0.0f;
    float tinePh = 0.0f;
    float freq = 220.0f;
    float env = 0.0f;
    float tineEnv = 0.0f;
    float panL = 0.707f, panR = 0.707f;

    void strike(float hz, float vel, float pan) {
        freq = hz;
        env = vel;
        tineEnv = vel * 0.75f;
        panL = std::cos(pan * 1.5707963f);
        panR = std::sin(pan * 1.5707963f);
    }

    void render(float wow, float &outL, float &outR) {
        if (env < 0.0004f) return;
        const float f = freq * wow;
        ph += f * kInvSampleRate;
        if (ph >= 1.0f) ph -= 1.0f;
        tinePh += (f * 3.0f) * kInvSampleRate;
        if (tinePh >= 1.0f) tinePh -= 1.0f;
        const float fm = std::sin(tinePh * kTauF) * tineEnv * 1.15f;
        const float body = std::sin(ph * kTauF + fm) + 0.16f * std::sin(ph * 2.0f * kTauF);
        const float s = body * env * 0.22f;
        outL += s * panL;
        outR += s * panR;
        env *= 0.999935f;
        tineEnv *= 0.9993f;
    }
};

/* True Stereo Schroeder/Freeverb Room Reverb (4 Comb + 2 Allpass per side, zero allocs) */
struct StereoRoomReverb {
    template <int N>
    struct Comb {
        std::array<float, N> buf{};
        int idx = 0;
        float filt = 0.0f;
        float process(float in, float fb, float damp) {
            const float out = buf[idx];
            filt = out * (1.0f - damp) + filt * damp;
            buf[idx] = in + filt * fb;
            if (++idx >= N) idx = 0;
            return out;
        }
    };
    template <int N>
    struct Allpass {
        std::array<float, N> buf{};
        int idx = 0;
        float process(float in) {
            const float b = buf[idx];
            const float out = -in + b;
            buf[idx] = in + b * 0.5f;
            if (++idx >= N) idx = 0;
            return out;
        }
    };

    // Prime-offset delay lines tuned for 48 kHz lush stereo width
    Comb<1237> cL0; Comb<1399> cL1; Comb<1559> cL2; Comb<1741> cL3;
    Comb<1277> cR0; Comb<1433> cR1; Comb<1601> cR2; Comb<1787> cR3;
    Allpass<263> aL0; Allpass<613> aL1;
    Allpass<293> aR0; Allpass<641> aR1;

    void process(float inL, float inR, float roomSize, float damp, float wet, float &outL, float &outR) {
        if (wet <= 0.001f) {
            outL = inL;
            outR = inR;
            return;
        }
        const float fb = std::clamp(0.62f + roomSize * 0.25f, 0.55f, 0.875f);
        const float dm = std::clamp(damp, 0.12f, 0.85f);
        const float monoL = inL * 0.65f + inR * 0.35f;
        const float monoR = inR * 0.65f + inL * 0.35f;

        float wL = (cL0.process(monoL, fb, dm) + cL1.process(monoL, fb, dm) +
                    cL2.process(monoL, fb, dm) + cL3.process(monoL, fb, dm)) * 0.25f;
        float wR = (cR0.process(monoR, fb, dm) + cR1.process(monoR, fb, dm) +
                    cR2.process(monoR, fb, dm) + cR3.process(monoR, fb, dm)) * 0.25f;

        wL = aL1.process(aL0.process(wL));
        wR = aR1.process(aR0.process(wR));

        const float dry = 1.0f - wet * 0.45f;
        outL = inL * dry + wL * wet;
        outR = inR * dry + wR * wet;
    }
};

/* ── 7-Engine Scene-Correlated Procedural Soundscape Generator ────────────── */
struct SoundscapeVoice {
    Rng rng;
    ColoredNoise noiseL, noiseR;
    Svf svfL, svfR, svfMid;
    std::array<ModalVoice, 8> modals{};
    int modalCursor = 0;
    std::array<PluckedString, 2> strings{};
    int stringCursor = 0;
    std::array<RhodesChordVoice, 4> rhodes{};

    double ph[6] = {};
    double lfo[4] = {};
    double clockSecAccum = 0.0;
    bool tickSide = false;
    int chordStep = 0;
    double chordTimer = 0.0;
    float thunderEnv = 0.0f;
    float whaleEnv = 0.0f;
    float whaleFreq = 110.0f;
    float whaleTarget = 165.0f;
    float warmLpL = 0.0f, warmLpR = 0.0f;

    explicit SoundscapeVoice(uint32_t seed = 0x517CC1B7u) : rng(seed) {}

    ModalVoice &nextModal() {
        ModalVoice &v = modals[modalCursor];
        modalCursor = (modalCursor + 1) % static_cast<int>(modals.size());
        return v;
    }

    PluckedString &nextString() {
        PluckedString &s = strings[stringCursor];
        stringCursor = (stringCursor + 1) % static_cast<int>(strings.size());
        return s;
    }

    void reverbParamsFor(PresetId p, float &roomSize, float &damp, float &wet) const {
        switch (p) {
            case PresetId::WindowRain:     roomSize = 0.42f; damp = 0.55f; wet = 0.26f; return;
            case PresetId::Glasshouse:     roomSize = 0.62f; damp = 0.35f; wet = 0.34f; return;
            case PresetId::Courtyard:      roomSize = 0.58f; damp = 0.42f; wet = 0.32f; return;
            case PresetId::HearthAlcove:   roomSize = 0.32f; damp = 0.68f; wet = 0.20f; return;
            case PresetId::VinylJazz:      roomSize = 0.48f; damp = 0.52f; wet = 0.30f; return;
            case PresetId::SnowTemple:     roomSize = 0.88f; damp = 0.32f; wet = 0.50f; return;
            case PresetId::ZenInk:         roomSize = 0.78f; damp = 0.36f; wet = 0.44f; return;
            case PresetId::Horology:       roomSize = 0.36f; damp = 0.58f; wet = 0.22f; return;
            case PresetId::OrbitalRings:   roomSize = 0.92f; damp = 0.25f; wet = 0.54f; return;
            case PresetId::DeepSwell:      roomSize = 0.55f; damp = 0.48f; wet = 0.24f; return;
            case PresetId::AbyssalTide:    roomSize = 0.86f; damp = 0.60f; wet = 0.48f; return;
            case PresetId::ReefFlow:       roomSize = 0.64f; damp = 0.40f; wet = 0.36f; return;
            case PresetId::OrchardDusk:    roomSize = 0.66f; damp = 0.38f; wet = 0.34f; return;
            case PresetId::AuroraChoir:    roomSize = 0.94f; damp = 0.22f; wet = 0.58f; return;
            case PresetId::StratosAir:     roomSize = 0.80f; damp = 0.30f; wet = 0.40f; return;
            case PresetId::Porcelain:      roomSize = 0.74f; damp = 0.28f; wet = 0.44f; return;
            case PresetId::CrystalBowl:    roomSize = 0.90f; damp = 0.22f; wet = 0.52f; return;
            case PresetId::MagneticLab:    roomSize = 0.50f; damp = 0.55f; wet = 0.28f; return;
            case PresetId::OpticalAtelier: roomSize = 0.84f; damp = 0.24f; wet = 0.48f; return;
            case PresetId::LoomPress:      roomSize = 0.28f; damp = 0.66f; wet = 0.16f; return;
            case PresetId::None:           roomSize = 0.40f; damp = 0.50f; wet = 0.00f; return;
        }
    }

    void triggerTouch(PresetId p, float normX, float normY) {
        const float pan = std::clamp(normX, 0.1f, 0.9f);
        const float pitchScale = 0.72f + std::clamp(normY, 0.0f, 1.0f) * 0.75f;
        switch (p) {
            case PresetId::WindowRain:
            case PresetId::Glasshouse:
            case PresetId::Courtyard:
            case PresetId::ReefFlow:
            case PresetId::DeepSwell:
            case PresetId::AbyssalTide:
                nextModal().triggerBubble(420.0f * pitchScale, 1180.0f * pitchScale, 0.24f, pan);
                break;
            case PresetId::HearthAlcove:
                nextModal().triggerWoodPop(950.0f * pitchScale, 0.22f, pan);
                break;
            case PresetId::ZenInk:
            case PresetId::OrchardDusk:
                nextString().pluck(293.66f * pitchScale, 0.26f, pan, rng);
                break;
            case PresetId::Horology:
            case PresetId::LoomPress:
                nextModal().triggerTick(2200.0f * pitchScale, 0.20f, pan);
                break;
            default:
                nextModal().triggerBell(392.0f * pitchScale, 0.16f, pan, 2.8f, 2.756f, 5.404f);
                break;
        }
    }

    void renderSample(PresetId p, const AudioEnvState &env, float &outL, float &outR) {
        outL = 0.0f;
        outR = 0.0f;
        if (p == PresetId::None) return;

        const float wL = rng.nextSigned();
        const float wR = rng.nextSigned();
        const float pinkL = noiseL.nextPink(wL);
        const float pinkR = noiseR.nextPink(wR);
        const float brownL = noiseL.nextBrown(wL);
        const float brownR = noiseR.nextBrown(wR);

        // Living environment modifiers (real weather + solar night + scene intensity + aurora Kp)
        const float rainBoost = 1.0f + env.precip * 0.85f + (env.sceneEnergy - 0.5f) * 0.35f;
        const float windBoost = 1.0f + env.wind * 0.90f;
        const float nightWarmth = std::clamp(env.nightDepth, 0.0f, 1.0f);

        auto adv = [](double &phase, double hz) -> float {
            phase += hz * kInvSampleRate;
            if (phase >= 1.0) phase -= 1.0;
            return static_cast<float>(phase);
        };

        switch (p) {
            /* ── FAMILY 1: RAINFALL, GLASS & WATER IMPACTS ─────────────────── */
            case PresetId::WindowRain: {
                // Muffled exterior rainfall wash through windowpane
                const float gust = 0.78f + 0.22f * std::sin(adv(lfo[0], 0.07 * windBoost) * kTauF);
                svfL.process(pinkL, (820.0f - 220.0f * nightWarmth) * gust, 0.75f);
                svfR.process(pinkR, (860.0f - 220.0f * nightWarmth) * gust, 0.75f);
                outL += svfL.lp * 0.34f * rainBoost + brownL * 0.11f;
                outR += svfR.lp * 0.34f * rainBoost + brownR * 0.11f;

                // Velvet-noise glass raindrop taps (sparse stereo impulses)
                const float dropRate = 0.0022f * rainBoost;
                if (rng.nextUnit() < dropRate) {
                    const float pan = rng.nextUnit();
                    const float hz = 900.0f + rng.nextUnit() * 1400.0f;
                    nextModal().triggerBubble(hz, hz * 1.45f, 0.045f + rng.nextUnit() * 0.06f, pan);
                }
                // Rare soft distant thunder roll
                if (thunderEnv < 0.002f && rng.nextUnit() < 0.0000018f * rainBoost) {
                    thunderEnv = 0.45f + rng.nextUnit() * 0.35f;
                }
                if (thunderEnv > 0.001f) {
                    svfMid.process(brownL, 88.0f + 40.0f * thunderEnv, 0.9f);
                    outL += svfMid.lp * thunderEnv * 0.55f;
                    outR += svfMid.lp * thunderEnv * 0.52f;
                    thunderEnv *= 0.99994f;
                }
                break;
            }

            case PresetId::Glasshouse: {
                // Brighter glass roof pattering + leafy rustle + resonant greenhouse drips
                const float sway = 0.75f + 0.25f * std::sin(adv(lfo[0], 0.11 * windBoost) * kTauF);
                svfL.process(pinkL, 1650.0f * sway, 0.85f);
                svfR.process(pinkR, 1780.0f * sway, 0.85f);
                outL += (svfL.lp * 0.24f + svfL.bp * 0.11f) * rainBoost + brownL * 0.05f;
                outR += (svfR.lp * 0.24f + svfR.bp * 0.11f) * rainBoost + brownR * 0.05f;
                if (rng.nextUnit() < 0.00055f * rainBoost) {
                    const float f0 = 520.0f + rng.nextUnit() * 640.0f;
                    nextModal().triggerBubble(f0, f0 * 1.95f, 0.09f + rng.nextUnit() * 0.09f, rng.nextUnit());
                }
                break;
            }

            case PresetId::Courtyard: {
                // Stone basin fountain babble + open courtyard breeze + water plops
                const float babbleL = 0.72f + 0.28f * std::sin(adv(lfo[0], 0.35) * kTauF);
                const float babbleR = 0.72f + 0.28f * std::sin(adv(lfo[1], 0.41) * kTauF);
                svfL.process(pinkL, 1150.0f * babbleL, 1.35f);
                svfR.process(pinkR, 1280.0f * babbleR, 1.35f);
                outL += svfL.bp * 0.26f + svfL.lp * 0.12f;
                outR += svfR.bp * 0.26f + svfR.lp * 0.12f;
                if (rng.nextUnit() < 0.00085f) {
                    const float f0 = 380.0f + rng.nextUnit() * 520.0f;
                    nextModal().triggerBubble(f0, f0 * 2.15f, 0.07f + rng.nextUnit() * 0.08f, rng.nextUnit());
                }
                break;
            }

            /* ── FAMILY 2: WARM ANALOG VINYL & FIREPLACE HEARTH ────────────── */
            case PresetId::HearthAlcove: {
                // Authentic 3-layer fireplace: NO synthetic sine drone!
                // Layer A: Warm deep combustion roar (brown noise modulated by flame turbulence)
                const float flameL = 0.72f + 0.28f * std::sin(adv(lfo[0], 0.24) * kTauF)
                                          + 0.12f * std::sin(adv(lfo[1], 1.17) * kTauF);
                const float flameR = 0.72f + 0.28f * std::sin(adv(lfo[2], 0.29) * kTauF)
                                          + 0.12f * std::sin(adv(lfo[3], 1.43) * kTauF);
                svfL.process(brownL, 165.0f * flameL, 0.75f);
                svfR.process(brownR, 175.0f * flameR, 0.75f);
                outL += svfL.lp * 0.48f + pinkL * 0.035f * flameL;
                outR += svfR.lp * 0.48f + pinkR * 0.035f * flameR;

                // Layer B: Soft velvet ember sizzle
                if (rng.nextUnit() < 0.0035f) {
                    const float g = (rng.nextUnit() * 0.09f) * (rng.nextUnit() < 0.5f ? 1.0f : -1.0f);
                    if (rng.nextUnit() < 0.5f) outL += g; else outR += g;
                }
                // Layer C: Stochastic modal wood sap-pocket pops
                if (rng.nextUnit() < 0.00042f) {
                    const float hz = 780.0f + rng.nextUnit() * 980.0f;
                    nextModal().triggerWoodPop(hz, 0.16f + rng.nextUnit() * 0.22f, 0.18f + rng.nextUnit() * 0.64f);
                }
                break;
            }

            case PresetId::VinylJazz: {
                // Generative Rhodes electric-piano warm jazz voicings + subtle turntable dust
                static constexpr float kChords[6][4] = {
                    {130.81f, 164.81f, 196.00f, 246.94f}, // Cmaj7
                    {110.00f, 164.81f, 196.00f, 246.94f}, // Am9
                    {174.61f, 220.00f, 261.63f, 329.63f}, // Fmaj7
                    {146.83f, 174.61f, 220.00f, 261.63f}, // Dm7
                    {196.00f, 246.94f, 293.66f, 349.23f}, // G13sus
                    {164.81f, 196.00f, 246.94f, 293.66f}, // Em7
                };
                chordTimer -= kInvSampleRate;
                if (chordTimer <= 0.0) {
                    chordTimer = 5.5 + rng.nextUnit() * 4.0;
                    chordStep = (chordStep + 1 + (rng.nextUnit() < 0.35f ? 1 : 0)) % 6;
                    for (int n = 0; n < 4; ++n) {
                        const float pan = 0.25f + 0.17f * n;
                        rhodes[n].strike(kChords[chordStep][n], 0.28f + rng.nextUnit() * 0.12f, pan);
                    }
                }
                const float wow = 1.0f + 0.0022f * std::sin(adv(lfo[0], 0.55) * kTauF);
                for (auto &rv : rhodes) rv.render(wow, outL, outR);

                // Subtle warm vinyl surface hiss + occasional needle dust pop
                svfL.process(pinkL, 1900.0f, 0.7f);
                svfR.process(pinkR, 2100.0f, 0.7f);
                outL += svfL.hp * 0.018f;
                outR += svfR.hp * 0.018f;
                if (rng.nextUnit() < 0.00055f) {
                    const float crack = (0.04f + rng.nextUnit() * 0.08f) * (rng.nextUnit() < 0.5f ? 1.0f : -1.0f);
                    outL += crack * 0.8f;
                    outR += crack * 0.5f;
                }
                break;
            }

            /* ── FAMILY 3: PLUCKED, BOWED & TEMPLE RESONATORS ──────────────── */
            case PresetId::SnowTemple: {
                // Cold wintry breeze sweeping bamboo + rare distant Japanese rin temple bell
                const float wSweep = 0.55f + 0.45f * std::sin(adv(lfo[0], 0.06 * windBoost) * kTauF);
                const float wSweepR = 0.55f + 0.45f * std::sin(adv(lfo[1], 0.075 * windBoost) * kTauF + 1.1f);
                svfL.process(pinkL, 260.0f + 580.0f * wSweep, 2.2f);
                svfR.process(pinkR, 280.0f + 560.0f * wSweepR, 2.2f);
                outL += svfL.bp * 0.20f * windBoost + svfL.lp * 0.06f;
                outR += svfR.bp * 0.20f * windBoost + svfR.lp * 0.06f;

                static constexpr float kRinNotes[4] = {246.94f, 293.66f, 329.63f, 392.00f};
                if (rng.nextUnit() < 0.0000065f) {
                    const float hz = kRinNotes[static_cast<int>(rng.nextUnit() * 4.0f) % 4];
                    nextModal().triggerBell(hz, 0.20f, 0.25f + rng.nextUnit() * 0.5f, 7.5f, 2.756f, 5.404f);
                }
                break;
            }

            case PresetId::ZenInk: {
                // Airy shakuhachi bamboo flute breath swells + Karplus-Strong koto plucks
                const float breath = std::max(0.0f, std::sin(adv(lfo[0], 0.085) * kTauF));
                const float breathEnv = breath * breath;
                const float fluteHz = 293.66f * (1.0f + 0.004f * std::sin(adv(lfo[1], 4.2) * kTauF));
                svfL.process(pinkL, fluteHz * 2.0f, 4.5f);
                const float fluteTone = std::sin(adv(ph[0], fluteHz) * kTauF) * 0.14f + svfL.bp * 0.18f;
                outL += fluteTone * breathEnv * 0.85f;
                outR += fluteTone * breathEnv * 0.78f;

                // Pentatonic D-Hirajoshi koto plucks
                static constexpr float kKotoNotes[5] = {196.00f, 220.00f, 261.63f, 293.66f, 392.00f};
                if (rng.nextUnit() < 0.000018f) {
                    const float hz = kKotoNotes[static_cast<int>(rng.nextUnit() * 5.0f) % 5];
                    nextString().pluck(hz, 0.28f + rng.nextUnit() * 0.12f, 0.2f + rng.nextUnit() * 0.6f, rng);
                }
                break;
            }

            case PresetId::CrystalBowl: {
                // Authentic beating crystal singing bowl overtones (Chladni / Acoustic Plate)
                const float breathe = 0.65f + 0.35f * std::sin(adv(lfo[0], 0.07) * kTauF);
                const float s1 = std::sin(adv(ph[0], 174.61) * kTauF);
                const float s2 = std::sin(adv(ph[1], 175.38) * kTauF); // 0.77 Hz acoustic beating!
                const float o1 = std::sin(adv(ph[2], 174.61 * 2.756) * kTauF) * 0.22f;
                const float o2 = std::sin(adv(ph[3], 175.38 * 2.756) * kTauF) * 0.22f;
                outL += (s1 * 0.22f + s2 * 0.12f + o1) * breathe;
                outR += (s2 * 0.22f + s1 * 0.12f + o2) * breathe;
                if (rng.nextUnit() < 0.000010f) {
                    nextModal().triggerBell(349.23f, 0.14f, 0.2f + rng.nextUnit() * 0.6f, 6.5f, 2.756f, 5.10f);
                }
                break;
            }

            case PresetId::Porcelain: {
                // Delicate celesta / porcelain chimes floating in calm studio air
                static constexpr float kChimes[6] = {392.00f, 440.00f, 523.25f, 587.33f, 659.25f, 783.99f};
                if (rng.nextUnit() < 0.000024f) {
                    const float hz = kChimes[static_cast<int>(rng.nextUnit() * 6.0f) % 6];
                    nextModal().triggerBell(hz, 0.15f + rng.nextUnit() * 0.08f, 0.15f + rng.nextUnit() * 0.7f, 4.2f, 2.98f, 5.95f);
                }
                svfL.process(pinkL, 520.0f, 0.8f);
                outL += svfL.lp * 0.035f;
                outR += svfL.lp * 0.035f;
                break;
            }

            /* ── FAMILY 4: MECHANICAL & HOROLOGICAL ────────────────────────── */
            case PresetId::Horology: {
                // Crisp comforting antique brass clockwork escapement tick-tock + warm wooden case resonance
                clockSecAccum += kInvSampleRate;
                if (clockSecAccum >= 0.5) {
                    clockSecAccum -= 0.5;
                    tickSide = !tickSide;
                    // Subtle natural tick vs tock frequency & stereo asymmetry
                    nextModal().triggerTick(tickSide ? 2350.0f : 2040.0f, tickSide ? 0.22f : 0.18f, tickSide ? 0.46f : 0.54f);
                }
                // Quiet antique study room air + faint warm pendulum swell
                const float pend = 0.7f + 0.3f * std::sin(adv(lfo[0], 0.5) * kTauF);
                svfL.process(brownL, 190.0f, 0.9f);
                outL += svfL.lp * 0.08f * pend;
                outR += svfL.lp * 0.08f * pend;
                break;
            }

            case PresetId::LoomPress: {
                // Hypnotic rhythmic wooden loom shuttle glide + soft fabric brush
                const float cyc = adv(lfo[0], 0.42);
                const float glide = std::pow(std::max(0.0f, std::sin(cyc * kTauF)), 3.0f);
                const float glideBack = std::pow(std::max(0.0f, -std::sin(cyc * kTauF)), 3.0f);
                svfL.process(pinkL, 620.0f + 780.0f * glide, 1.4f);
                svfR.process(pinkR, 620.0f + 780.0f * glideBack, 1.4f);
                outL += svfL.bp * (0.26f * glide + 0.08f * glideBack) + brownL * 0.06f;
                outR += svfR.bp * (0.26f * glideBack + 0.08f * glide) + brownR * 0.06f;
                clockSecAccum += kInvSampleRate;
                if (clockSecAccum >= 1.190476) {
                    clockSecAccum -= 1.190476;
                    nextModal().triggerWoodPop(420.0f, 0.11f, tickSide ? 0.35f : 0.65f);
                    tickSide = !tickSide;
                }
                break;
            }

            /* ── FAMILY 5: DEEP UNDERWATER & OCEAN SURF ────────────────────── */
            case PresetId::DeepSwell: {
                // Slow asymmetrical rolling ocean surf (9-13s waves washing across stereo field)
                const float w1 = 0.5f - 0.5f * std::cos(adv(lfo[0], 0.095) * kTauF);
                const float w2 = 0.5f - 0.5f * std::cos(adv(lfo[1], 0.095) * kTauF - 0.55f);
                const float crestL = std::pow(w1, 1.8f);
                const float crestR = std::pow(w2, 1.8f);
                svfL.process(pinkL, 210.0f + 1350.0f * crestL, 0.72f);
                svfR.process(pinkR, 210.0f + 1350.0f * crestR, 0.72f);
                outL += svfL.lp * (0.16f + 0.42f * crestL) + brownL * (0.14f + 0.14f * crestL);
                outR += svfR.lp * (0.16f + 0.42f * crestR) + brownR * (0.14f + 0.14f * crestR);
                break;
            }

            case PresetId::AbyssalTide: {
                // Deep muffled underwater hydrophone current + distant haunting whale harmonic glides
                const float swell = 0.65f + 0.35f * std::sin(adv(lfo[0], 0.055) * kTauF);
                svfL.process(brownL, 140.0f + 95.0f * swell, 0.9f);
                svfR.process(brownR, 145.0f + 90.0f * swell, 0.9f);
                outL += svfL.lp * 0.45f;
                outR += svfR.lp * 0.45f;

                if (whaleEnv < 0.002f && rng.nextUnit() < 0.0000045f) {
                    whaleEnv = 0.24f;
                    whaleFreq = 95.0f + rng.nextUnit() * 65.0f;
                    whaleTarget = whaleFreq * (rng.nextUnit() < 0.5f ? 1.45f : 0.72f);
                }
                if (whaleEnv > 0.001f) {
                    whaleFreq += (whaleTarget - whaleFreq) * 0.000018f;
                    const float wTone = std::sin(adv(ph[0], whaleFreq) * kTauF) * 0.75f +
                                        std::sin(adv(ph[1], whaleFreq * 2.0f) * kTauF) * 0.25f;
                    outL += wTone * whaleEnv * 0.75f;
                    outR += wTone * whaleEnv * 0.85f;
                    whaleEnv *= 0.99996f;
                }
                break;
            }

            case PresetId::ReefFlow: {
                // Sunlit underwater reef stream + buoyant rising micro-bubbles
                const float cur = 0.72f + 0.28f * std::sin(adv(lfo[0], 0.16) * kTauF);
                svfL.process(pinkL, 520.0f * cur, 1.1f);
                svfR.process(pinkR, 580.0f * cur, 1.1f);
                outL += svfL.lp * 0.28f + brownL * 0.12f;
                outR += svfR.lp * 0.28f + brownR * 0.12f;
                if (rng.nextUnit() < 0.0011f) {
                    const float f0 = 320.0f + rng.nextUnit() * 480.0f;
                    nextModal().triggerBubble(f0, f0 * 2.35f, 0.06f + rng.nextUnit() * 0.07f, rng.nextUnit());
                }
                break;
            }

            /* ── FAMILY 6: ATMOSPHERIC WIND & CELESTIAL SPACE ──────────────── */
            case PresetId::OrchardDusk: {
                // Warm evening orchard breeze through leaves + delicate pentatonic wind chimes
                const float gustL = 0.55f + 0.45f * std::sin(adv(lfo[0], 0.11 * windBoost) * kTauF);
                const float gustR = 0.55f + 0.45f * std::sin(adv(lfo[1], 0.13 * windBoost) * kTauF + 0.9f);
                svfL.process(pinkL, 480.0f + 920.0f * gustL, 1.4f);
                svfR.process(pinkR, 510.0f + 900.0f * gustR, 1.4f);
                outL += svfL.bp * 0.22f * windBoost + svfL.lp * 0.08f;
                outR += svfR.bp * 0.22f * windBoost + svfR.lp * 0.08f;

                static constexpr float kWindChimes[5] = {523.25f, 587.33f, 659.25f, 783.99f, 880.00f};
                if (rng.nextUnit() < 0.000022f * windBoost) {
                    const float hz = kWindChimes[static_cast<int>(rng.nextUnit() * 5.0f) % 5];
                    nextModal().triggerBell(hz, 0.11f + rng.nextUnit() * 0.06f, rng.nextUnit(), 3.6f, 2.756f, 5.40f);
                }
                break;
            }

            case PresetId::StratosAir: {
                // High-altitude silky stratospheric air currents sweeping left <-> right
                const float gL = 0.5f + 0.5f * std::sin(adv(lfo[0], 0.07 * windBoost) * kTauF);
                const float gR = 0.5f + 0.5f * std::sin(adv(lfo[1], 0.085 * windBoost) * kTauF + 1.5f);
                svfL.process(pinkL, 280.0f + 1150.0f * gL, 2.6f);
                svfR.process(pinkR, 300.0f + 1100.0f * gR, 2.6f);
                outL += svfL.bp * 0.24f * windBoost + svfL.lp * 0.09f;
                outR += svfR.bp * 0.24f * windBoost + svfR.lp * 0.09f;
                break;
            }

            case PresetId::AuroraChoir: {
                // Shimmering wide-reverb vocal/glass choir pad reacting to geomagnetic Kp
                const float kp = std::clamp(env.auroraActivity, 0.0f, 1.0f);
                const float sw1 = 0.62f + 0.38f * std::sin(adv(lfo[0], 0.05) * kTauF);
                const float sw2 = 0.62f + 0.38f * std::sin(adv(lfo[1], 0.068) * kTauF + 1.4f);
                const float f0 = 110.0f;
                const float vL = 0.22f * std::sin(adv(ph[0], f0) * kTauF) +
                                 0.16f * std::sin(adv(ph[1], f0 * 1.5) * kTauF) +
                                 (0.09f + 0.09f * kp) * std::sin(adv(ph[2], f0 * 2.25) * kTauF);
                const float vR = 0.22f * std::sin(adv(ph[3], f0 * 1.003) * kTauF) +
                                 0.16f * std::sin(adv(ph[4], f0 * 1.497) * kTauF) +
                                 (0.09f + 0.09f * kp) * std::sin(adv(ph[5], f0 * 3.004) * kTauF);
                svfL.process(pinkL, 1200.0f + 1600.0f * kp, 3.0f);
                outL += vL * sw1 + svfL.bp * (0.06f + 0.08f * kp);
                outR += vR * sw2 + svfL.bp * (0.06f + 0.08f * kp);
                break;
            }

            case PresetId::OrbitalRings: {
                // Deep cosmic sub-drone + slow sweeping orbital harmonic resonance
                const float sweep = 0.55f + 0.45f * std::sin(adv(lfo[0], 0.04) * kTauF);
                const float sub = 0.24f * std::sin(adv(ph[0], 65.41) * kTauF) +
                                  0.14f * std::sin(adv(ph[1], 98.00) * kTauF);
                const float highL = 0.08f * std::sin(adv(ph[2], 261.63) * kTauF) * sweep;
                const float highR = 0.08f * std::sin(adv(ph[3], 392.00) * kTauF) * (1.0f - 0.5f * sweep);
                svfL.process(brownL, 140.0f + 220.0f * sweep, 1.8f);
                outL += sub + highL + svfL.bp * 0.16f;
                outR += sub + highR + svfL.bp * 0.16f;
                break;
            }

            /* ── FAMILY 7: TACTILE LAB & OPTICAL HARMONICA ─────────────────── */
            case PresetId::MagneticLab: {
                // Warm analog 60/120 Hz transformer hum + deep ferrofluid resonant bends
                const float bend = 1.0f + 0.06f * std::sin(adv(lfo[0], 0.14) * kTauF) * (0.6f + 0.8f * env.sceneEnergy);
                const float hum = 0.18f * std::sin(adv(ph[0], 60.0 * bend) * kTauF) +
                                  0.11f * std::sin(adv(ph[1], 120.0 * bend) * kTauF) +
                                  0.05f * std::sin(adv(ph[2], 180.0 * bend) * kTauF);
                svfL.process(brownL, 210.0f + 260.0f * (0.5f + 0.5f * std::sin(adv(lfo[1], 0.21) * kTauF)), 3.2f);
                outL += hum + svfL.bp * 0.14f;
                outR += hum * 0.96f + svfL.bp * 0.16f;
                break;
            }

            case PresetId::OpticalAtelier: {
                // Pure glass-harmonica sustained crystal triad with delicate shimmer
                const float b1 = 0.65f + 0.35f * std::sin(adv(lfo[0], 0.08) * kTauF);
                const float b2 = 0.65f + 0.35f * std::sin(adv(lfo[1], 0.11) * kTauF + 2.0f);
                const float g1 = std::sin(adv(ph[0], 261.63) * kTauF) * 0.14f * b1;
                const float g2 = std::sin(adv(ph[1], 329.63) * kTauF) * 0.12f * b2;
                const float g3 = std::sin(adv(ph[2], 392.00) * kTauF) * 0.10f * (0.5f * (b1 + b2));
                const float g4 = std::sin(adv(ph[3], 587.33) * kTauF) * 0.05f * b1;
                outL += g1 + g3 * 0.8f + g4;
                outR += g2 + g3 * 0.8f + g4 * 0.6f;
                break;
            }

            case PresetId::None:
                break;
        }

        // Mix active modal voices (droplets, wood pops, temple bells, ticks) & Karplus-Strong strings
        for (auto &mv : modals) mv.render(outL, outR);
        for (auto &st : strings) st.render(outL, outR);

        // Gentle late-night high-frequency warmth filter (never harsh or fatiguing!)
        const float warmAlpha = 0.22f + (1.0f - nightWarmth) * 0.45f;
        warmLpL += warmAlpha * (outL - warmLpL);
        warmLpR += warmAlpha * (outR - warmLpR);
        outL = outL * (1.0f - 0.35f * nightWarmth) + warmLpL * (0.35f * nightWarmth);
        outR = outR * (1.0f - 0.35f * nightWarmth) + warmLpR * (0.35f * nightWarmth);
    }
};

struct FftAnalyzer {
    std::array<float, kFftSize> win{};
    std::array<float, kFftSize / 2> cs{};
    std::array<float, kFftSize / 2> sn{};
    std::array<float, kAudioBands + 1> edges{};
    std::array<float, kFftSize> ring{};
    int ringPos = 0;
    float onsetFloor = 0.0f;
    float prevFluxEnergy = 0.0f;

    FftAnalyzer() {
        for (int i = 0; i < kFftSize; ++i) {
            win[i] = 0.5f - 0.5f * static_cast<float>(std::cos(kTau * i / (kFftSize - 1)));
        }
        for (int i = 0; i < kFftSize / 2; ++i) {
            cs[i] = static_cast<float>(std::cos(kTau * i / kFftSize));
            sn[i] = -static_cast<float>(std::sin(kTau * i / kFftSize));
        }
        for (int b = 0; b <= kAudioBands; ++b) {
            edges[b] = static_cast<float>(28.0 * std::pow(16000.0 / 28.0, static_cast<double>(b) / kAudioBands) *
                                          kFftSize / kSampleRate);
        }
    }

    void pushMonoAndAnalyze(const float *mono, int count, AudioSnapshot &snap) {
        for (int i = 0; i < count; ++i) {
            ring[ringPos] = mono[i];
            ringPos = (ringPos + 1) & (kFftSize - 1);
        }

        std::array<float, kFftSize> re{};
        std::array<float, kFftSize> im{};
        unsigned j = 0;
        for (unsigned i = 0; i < static_cast<unsigned>(kFftSize); ++i) {
            re[j] = ring[(ringPos + i) & (kFftSize - 1)] * win[i];
            unsigned bit = kFftSize / 2;
            while (bit && (j & bit)) {
                j ^= bit;
                bit >>= 1;
            }
            j ^= bit;
        }
        for (int span = 2; span <= kFftSize; span *= 2) {
            const int half = span / 2;
            const int step = kFftSize / span;
            for (int base = 0; base < kFftSize; base += span) {
                for (int k = 0; k < half; ++k) {
                    const float wr = cs[k * step];
                    const float wi = sn[k * step];
                    const float tr = wr * re[base + k + half] - wi * im[base + k + half];
                    const float ti = wr * im[base + k + half] + wi * re[base + k + half];
                    re[base + k + half] = re[base + k] - tr;
                    im[base + k + half] = im[base + k] - ti;
                    re[base + k] += tr;
                    im[base + k] += ti;
                }
            }
        }

        std::array<float, kFftSize / 2 + 1> mag{};
        for (int i = 0; i <= kFftSize / 2; ++i) {
            mag[i] = std::sqrt(re[i] * re[i] + im[i] * im[i]) * (2.0f / kFftSize);
        }

        float bassSum = 0.0f, midSum = 0.0f, trebSum = 0.0f;
        const float invLog19 = 1.0f / std::log(19.0f);
        for (int b = 0; b < kAudioBands; ++b) {
            const int lo = std::clamp(static_cast<int>(edges[b]), 1, kFftSize / 2);
            const int hi = std::clamp(std::max(lo + 1, static_cast<int>(edges[b + 1])), 1, kFftSize / 2);
            float avg = 0.0f;
            for (int k = lo; k <= hi; ++k) avg += mag[k];
            avg /= static_cast<float>(hi - lo + 1);
            const float val = std::clamp(std::log1p(avg * 18.0f) * invLog19, 0.0f, 1.0f);
            const float alpha = (val > snap.bands[b]) ? 0.50f : 0.14f;
            snap.bands[b] = snap.bands[b] + (val - snap.bands[b]) * alpha;
            if (b < 11) bassSum += snap.bands[b];
            else if (b < 35) midSum += snap.bands[b];
            else trebSum += snap.bands[b];
        }

        snap.bass = std::clamp(bassSum / 11.0f, 0.0f, 1.0f);
        snap.mid = std::clamp(midSum / 24.0f, 0.0f, 1.0f);
        snap.treble = std::clamp(trebSum / 29.0f, 0.0f, 1.0f);

        float rmsAcc = 0.0f;
        for (int i = 0; i < count; ++i) rmsAcc += mono[i] * mono[i];
        const float rms = std::sqrt(rmsAcc / std::max(1, count));
        const float spectralEnergy = 0.45f * snap.bass + 0.35f * snap.mid + 0.20f * snap.treble;
        snap.energy = std::clamp(std::max(spectralEnergy, rms * 1.8f), 0.0f, 1.0f);

        const float flux = std::max(0.0f, snap.bass - prevFluxEnergy);
        prevFluxEnergy = snap.bass;
        onsetFloor = onsetFloor * 0.94f + flux * 0.06f;
        const float diff = std::max(0.0f, flux - onsetFloor * 1.25f);
        snap.beat = std::clamp(std::max(snap.beat * 0.85f, diff * 4.5f), 0.0f, 1.0f);
    }

    static void decaySnapshot(AudioSnapshot &snap) {
        for (float &b : snap.bands) b *= 0.86f;
        snap.bass *= 0.86f;
        snap.mid *= 0.86f;
        snap.treble *= 0.86f;
        snap.energy *= 0.86f;
        snap.beat *= 0.84f;
    }
};

#if defined(__linux__) && LULL_HAS_PULSE_HEADERS
struct PulseApi {
    void *handle = nullptr;
    pa_simple *(*simple_new)(const char *, const char *, pa_stream_direction_t,
                             const char *, const char *, const pa_sample_spec *,
                             const pa_channel_map *, const pa_buffer_attr *, int *) = nullptr;
    int (*simple_read)(pa_simple *, void *, size_t, int *) = nullptr;
    void (*simple_free)(pa_simple *) = nullptr;

    bool load() {
        if (handle) return simple_new && simple_read && simple_free;
        handle = ::dlopen("libpulse-simple.so.0", RTLD_LAZY | RTLD_LOCAL);
        if (!handle) return false;
        simple_new = reinterpret_cast<decltype(simple_new)>(::dlsym(handle, "pa_simple_new"));
        simple_read = reinterpret_cast<decltype(simple_read)>(::dlsym(handle, "pa_simple_read"));
        simple_free = reinterpret_cast<decltype(simple_free)>(::dlsym(handle, "pa_simple_free"));
        return simple_new && simple_read && simple_free;
    }

    ~PulseApi() {
        if (handle) ::dlclose(handle);
    }
};

std::string queryDefaultPulseMonitor() {
    FILE *fp = ::popen("pactl get-default-sink 2>/dev/null", "r");
    if (!fp) return {};
    char buf[256] = {};
    std::string sink;
    if (std::fgets(buf, sizeof(buf), fp)) {
        sink = buf;
        while (!sink.empty() && (sink.back() == '\n' || sink.back() == '\r' || sink.back() == ' ')) {
            sink.pop_back();
        }
    }
    ::pclose(fp);
    if (sink.empty() || sink == "@DEFAULT_SINK@") return {};
    return sink + ".monitor";
}
#endif

} // namespace

struct AudioEngine::Impl {
    // Lock-free seqlock snapshot (zero mutex locking on real-time audio callbacks!)
    std::atomic<uint64_t> snapSeq{0};
    AudioSnapshot snapPublished{};

    ma_device playbackDevice{};
    bool playbackReady = false;
    bool playbackRequested = false;

#if defined(_WIN32)
    ma_device loopbackDevice{};
    bool loopbackReady = false;
#endif

#if defined(__linux__) && LULL_HAS_PULSE_HEADERS
    PulseApi pulse;
    std::thread captureThread;
#endif
    std::atomic<bool> stopCapture{false};
    std::atomic<bool> captureExited{false};
    std::atomic<bool> captureEnabled{false};
    std::atomic<bool> captureConnected{false};

    std::atomic<bool> enabled{false};
    std::atomic<bool> externalDuck{false};
    std::atomic<float> masterFade{1.0f};
    std::atomic<int> preset1{static_cast<int>(PresetId::WindowRain)};
    std::atomic<int> preset2{static_cast<int>(PresetId::None)};
    std::atomic<float> volume{0.55f};
    std::atomic<float> layer2Volume{0.35f};

    // Living weather / time-of-day / scene environment atomics
    std::atomic<float> envPrecip{0.0f};
    std::atomic<float> envWind{0.0f};
    std::atomic<float> envNight{0.5f};
    std::atomic<float> envSceneEnergy{0.5f};
    std::atomic<float> envAurora{0.0f};

    std::atomic<float> clickFreq{0.0f};
    std::atomic<bool> chimeReq{false};
    std::atomic<bool> touchPending{false};
    std::atomic<float> touchX{0.5f};
    std::atomic<float> touchY{0.5f};

    // Lock-free ring buffer of Lull's own mono playback for monitor echo cancellation
    std::array<float, kPlaybackHistSize> playbackHist{};
    std::atomic<uint32_t> playbackHistPos{0};

    // Real-instrument TinySoundFont musical composer + gentle layer-2 nature bed
    music::MusicComposer composer;
    music::SoftAmbienceBed layer2Bed;
    std::array<float, 4096 * 2> musicBuf{};
    std::string sf2Path;
    PresetId musicPlayingP1 = PresetId::None;
    float musicSwitchGain = 1.0f;

    // Fallback procedural engines (used only if SoundFont file is unavailable)
    SoundscapeVoice layer1A{0x517CC1B7u};
    SoundscapeVoice layer1B{0x9E3779B9u};
    SoundscapeVoice layer2Voice{0xA5A5A5A5u};
    StereoRoomReverb reverb;
    PresetId activeP1 = PresetId::None;
    PresetId prevP1 = PresetId::None;
    float xfade = 1.0f; // 0 -> prevP1 (B), 1 -> activeP1 (A)
    bool activeIsA = true;
    float smoothVol = 0.0f;
    float duckGain = 1.0f;

    float clickEnv = 0.0f;
    double clickPhase = 0.0;
    float clickHz = 1100.0f;
    ModalVoice focusBell;

    FftAnalyzer ambientAnalyzer;
    AudioSnapshot ambientSnap{};

    FftAnalyzer monitorAnalyzer;
    AudioSnapshot monitorSnap{};

    void publishSnapshot(const AudioSnapshot &s) {
        const uint64_t seq = snapSeq.load(std::memory_order_relaxed);
        snapSeq.store(seq + 1, std::memory_order_release);
        snapPublished = s;
        snapSeq.store(seq + 2, std::memory_order_release);
    }

    AudioSnapshot readSnapshot() const {
        AudioSnapshot out{};
        for (int tries = 0; tries < 64; ++tries) {
            const uint64_t s1 = snapSeq.load(std::memory_order_acquire);
            if (s1 & 1ULL) continue;
            out = snapPublished;
            std::atomic_thread_fence(std::memory_order_acquire);
            const uint64_t s2 = snapSeq.load(std::memory_order_acquire);
            if (s1 == s2) return out;
        }
        return out;
    }

    void subtractPlayback(const float *in, float *out, int n) const {
        std::memcpy(out, in, static_cast<size_t>(n) * sizeof(float));
        if (!enabled.load(std::memory_order_relaxed)) return;

        float inPow = 0.0f;
        for (int i = 0; i < n; ++i) inPow += in[i] * in[i];
        if (inPow < 1e-6f) return;

        const uint32_t head = playbackHistPos.load(std::memory_order_acquire);
        constexpr int kMaxLag = 2400;
        int bestLag = -1;
        float bestScore = 0.0f;
        float bestGain = 0.0f;

        auto evalLag = [&](int lag) {
            float dot = 0.0f, refPow = 0.0f;
            const uint32_t start = (head - static_cast<uint32_t>(n + lag)) & (kPlaybackHistSize - 1);
            for (int i = 0; i < n; i += 2) {
                const float r = playbackHist[(start + static_cast<uint32_t>(i)) & (kPlaybackHistSize - 1)];
                dot += in[i] * r;
                refPow += r * r;
            }
            if (refPow < 1e-6f) return;
            const float score = (dot * dot) / (inPow * 0.5f * refPow + 1e-9f);
            if (score > bestScore) {
                bestScore = score;
                bestLag = lag;
                bestGain = std::clamp(dot / (refPow + 1e-9f), 0.0f, 1.8f);
            }
        };

        for (int lag = 0; lag <= kMaxLag; lag += 16) evalLag(lag);
        if (bestLag >= 0 && bestScore >= 0.14f) {
            const int lo = std::max(0, bestLag - 16);
            const int hi = std::min(kMaxLag, bestLag + 16);
            for (int lag = lo; lag <= hi; ++lag) evalLag(lag);
        }

        if (bestLag >= 0 && bestScore >= 0.20f && bestGain > 0.05f) {
            const uint32_t start = (head - static_cast<uint32_t>(n + bestLag)) & (kPlaybackHistSize - 1);
            for (int i = 0; i < n; ++i) {
                const float r = playbackHist[(start + static_cast<uint32_t>(i)) & (kPlaybackHistSize - 1)];
                out[i] = in[i] - r * bestGain;
            }
        }
    }

    void processMonitorBlock(const float *mono, int n) {
        std::array<float, kCaptureBlock> cleaned{};
        const int chunk = std::min(n, kCaptureBlock);
        subtractPlayback(mono, cleaned.data(), chunk);
        monitorAnalyzer.pushMonoAndAnalyze(cleaned.data(), chunk, monitorSnap);
        const bool extActive = monitorSnap.energy > 0.004f;
        monitorSnap.captureEnabled = true;
        monitorSnap.captureConnected = true;
        monitorSnap.source = AudioSource::Monitor;
        monitorSnap.active = extActive || enabled.load(std::memory_order_relaxed);
        monitorSnap.externalPlaying = externalDuck.load(std::memory_order_relaxed) || extActive;
        publishSnapshot(monitorSnap);
    }

    static void playbackCallback(ma_device *pDevice, void *pOutput, const void * /*pInput*/, ma_uint32 frameCount) {
        auto *self = static_cast<Impl *>(pDevice->pUserData);
        auto *out = static_cast<float *>(pOutput);
        if (!self || !out) return;

        const bool en = self->enabled.load(std::memory_order_relaxed);
        const bool duck = self->externalDuck.load(std::memory_order_relaxed);
        const float exitFadeGain = std::clamp(self->masterFade.load(std::memory_order_relaxed), 0.0f, 1.0f);
        const auto wantP1 = static_cast<PresetId>(self->preset1.load(std::memory_order_relaxed));
        const auto p2 = static_cast<PresetId>(self->preset2.load(std::memory_order_relaxed));
        const float vol = std::clamp(self->volume.load(std::memory_order_relaxed), 0.0f, 1.0f);
        const float v2 = std::clamp(self->layer2Volume.load(std::memory_order_relaxed), 0.0f, 1.0f);

        AudioEnvState env;
        env.precip = self->envPrecip.load(std::memory_order_relaxed);
        env.wind = self->envWind.load(std::memory_order_relaxed);
        env.nightDepth = self->envNight.load(std::memory_order_relaxed);
        env.sceneEnergy = self->envSceneEnergy.load(std::memory_order_relaxed);
        env.auroraActivity = self->envAurora.load(std::memory_order_relaxed);

        // Initiate smooth 2-second crossfade whenever primary preset changes
        if (wantP1 != self->activeP1) {
            self->prevP1 = self->activeP1;
            self->activeP1 = wantP1;
            self->activeIsA = !self->activeIsA;
            self->xfade = (self->prevP1 == PresetId::None) ? 1.0f : 0.0f;
        }

        if (self->touchPending.exchange(false, std::memory_order_relaxed)) {
            if (self->composer.isLoaded()) {
                self->composer.triggerTouchNote(
                    self->touchX.load(std::memory_order_relaxed),
                    self->touchY.load(std::memory_order_relaxed));
            } else {
                SoundscapeVoice &curV = self->activeIsA ? self->layer1A : self->layer1B;
                curV.triggerTouch(self->activeP1,
                                  self->touchX.load(std::memory_order_relaxed),
                                  self->touchY.load(std::memory_order_relaxed));
            }
        }

        float reqClick = self->clickFreq.exchange(0.0f, std::memory_order_relaxed);
        if (reqClick > 50.0f) {
            self->clickHz = reqClick;
            self->clickEnv = 0.11f;
            self->clickPhase = 0.0;
        }
        if (self->chimeReq.exchange(false, std::memory_order_relaxed)) {
            self->focusBell.triggerBell(523.25f, 0.36f, 0.5f, 5.2f, 2.0f, 3.0f);
        }

        const float targetDuck = duck ? 0.08f : 1.0f;
        const float targetMaster = (en && vol > 0.001f) ? vol : 0.0f;
        const bool audible = (targetMaster > 0.001f || self->smoothVol > 0.0005f) &&
                             (self->activeP1 != PresetId::None || (p2 != PresetId::None && v2 > 0.005f));

        float roomSize = 0.45f, roomDamp = 0.50f, roomWet = 0.28f;
        SoundscapeVoice &curVoice = self->activeIsA ? self->layer1A : self->layer1B;
        SoundscapeVoice &oldVoice = self->activeIsA ? self->layer1B : self->layer1A;
        curVoice.reverbParamsFor(self->activeP1, roomSize, roomDamp, roomWet);

        std::array<float, 512> monoBuf{};
        const ma_uint32 monoCap = static_cast<ma_uint32>(monoBuf.size());
        ma_uint32 monoCount = 0;
        uint32_t hPos = self->playbackHistPos.load(std::memory_order_relaxed);

        const bool useMusical = self->composer.isLoaded();
        if (useMusical && audible) {
            // Smooth musical transition: fade down over ~0.35s, switch cleanly, fade up over ~0.65s
            if (self->musicPlayingP1 == PresetId::None && wantP1 != PresetId::None) {
                self->musicPlayingP1 = wantP1;
                self->musicSwitchGain = 0.0f;
            }
            const ma_uint32 capFrames = static_cast<ma_uint32>(self->musicBuf.size() / 2);
            ma_uint32 done = 0;
            while (done < frameCount) {
                const ma_uint32 chunk = std::min(capFrames, frameCount - done);
                self->composer.renderBlock(static_cast<int>(self->musicPlayingP1), env, self->musicBuf.data(), static_cast<int>(chunk));
                const music::BedKind l2Kind = layer2BedForPreset(p2);
                for (ma_uint32 i = 0; i < chunk; ++i) {
                    self->duckGain += (targetDuck - self->duckGain) * 0.0004f;
                    self->smoothVol += (targetMaster - self->smoothVol) * 0.0003f;

                    if (wantP1 != self->musicPlayingP1) {
                        self->musicSwitchGain = std::max(0.0f, self->musicSwitchGain - 2.8f * kInvSampleRate);
                        if (self->musicSwitchGain <= 0.001f) {
                            self->musicPlayingP1 = wantP1;
                            self->composer.resetForPreset(static_cast<int>(wantP1));
                        }
                    } else if (self->musicSwitchGain < 1.0f) {
                        self->musicSwitchGain = std::min(1.0f, self->musicSwitchGain + 1.5f * kInvSampleRate);
                    }

                    float l = self->musicBuf[i * 2 + 0] * self->musicSwitchGain;
                    float r = self->musicBuf[i * 2 + 1] * self->musicSwitchGain;

                    if (l2Kind != music::BedKind::None && v2 > 0.005f) {
                        float bL = 0.0f, bR = 0.0f;
                        self->layer2Bed.render(l2Kind, v2 * 0.45f, env, bL, bR);
                        l += bL;
                        r += bR;
                    }

                    const float g = self->smoothVol * self->duckGain * exitFadeGain * 1.15f;
                    l *= g;
                    r *= g;

                    if (self->clickEnv > 0.0004f) {
                        self->clickPhase = std::fmod(self->clickPhase + self->clickHz * kInvSampleRate, 1.0);
                        const float c = static_cast<float>(std::sin(self->clickPhase * kTau)) * self->clickEnv;
                        l += c;
                        r += c;
                        self->clickEnv *= 0.992f;
                    }
                    self->focusBell.render(l, r);

                    l = std::tanh(l);
                    r = std::tanh(r);
                    const ma_uint32 idx = done + i;
                    out[idx * 2 + 0] = l;
                    out[idx * 2 + 1] = r;
                    const float mono = 0.5f * (l + r);
                    self->playbackHist[hPos & (kPlaybackHistSize - 1)] = mono;
                    ++hPos;
                    if (monoCount < monoCap) monoBuf[monoCount++] = mono;
                }
                done += chunk;
            }
        } else for (ma_uint32 i = 0; i < frameCount; ++i) {
            self->duckGain += (targetDuck - self->duckGain) * 0.0004f;
            self->smoothVol += (targetMaster - self->smoothVol) * 0.0003f;
            if (self->xfade < 1.0f) {
                self->xfade = std::min(1.0f, self->xfade + (0.5f * kInvSampleRate)); // 2.0s crossfade
            }

            float l = 0.0f, r = 0.0f;
            if (audible) {
                float cL = 0.0f, cR = 0.0f;
                curVoice.renderSample(self->activeP1, env, cL, cR);
                const float gCur = std::sin(self->xfade * 1.5707963f);
                l = cL * gCur;
                r = cR * gCur;

                if (self->xfade < 0.999f && self->prevP1 != PresetId::None) {
                    float oL = 0.0f, oR = 0.0f;
                    oldVoice.renderSample(self->prevP1, env, oL, oR);
                    const float gOld = std::cos(self->xfade * 1.5707963f);
                    l += oL * gOld;
                    r += oR * gOld;
                }

                if (p2 != PresetId::None && v2 > 0.005f) {
                    float bL = 0.0f, bR = 0.0f;
                    self->layer2Voice.renderSample(p2, env, bL, bR);
                    l += bL * v2 * 0.75f;
                    r += bR * v2 * 0.75f;
                }

                // True stereo room reverb
                float revL = 0.0f, revR = 0.0f;
                self->reverb.process(l, r, roomSize, roomDamp, roomWet, revL, revR);
                const float g = self->smoothVol * self->duckGain * exitFadeGain * 0.92f;
                l = revL * g;
                r = revR * g;
            }

            if (self->clickEnv > 0.0004f) {
                self->clickPhase = std::fmod(self->clickPhase + self->clickHz * kInvSampleRate, 1.0);
                const float c = static_cast<float>(std::sin(self->clickPhase * kTau)) * self->clickEnv;
                l += c;
                r += c;
                self->clickEnv *= 0.992f;
            }
            self->focusBell.render(l, r);

            // Warm soft mastering limiter
            l = std::tanh(l);
            r = std::tanh(r);
            out[i * 2 + 0] = l;
            out[i * 2 + 1] = r;
            const float mono = 0.5f * (l + r);
            self->playbackHist[hPos & (kPlaybackHistSize - 1)] = mono;
            ++hPos;
            if (monoCount < monoCap) {
                monoBuf[monoCount++] = mono;
            }
        }
        self->playbackHistPos.store(hPos, std::memory_order_release);

        if (self->captureConnected.load(std::memory_order_relaxed)) {
            return;
        }

        self->ambientSnap.externalPlaying = duck;
        self->ambientSnap.captureEnabled = self->captureEnabled.load(std::memory_order_relaxed);
        self->ambientSnap.captureConnected = false;
        self->ambientSnap.active = audible;
        self->ambientSnap.source = audible ? AudioSource::Ambient : AudioSource::Off;
        if (audible && monoCount > 0) {
            self->ambientAnalyzer.pushMonoAndAnalyze(monoBuf.data(), static_cast<int>(monoCount), self->ambientSnap);
        } else {
            FftAnalyzer::decaySnapshot(self->ambientSnap);
        }
        self->publishSnapshot(self->ambientSnap);
    }

#if defined(_WIN32)
    static void loopbackCallback(ma_device *pDevice, void * /*pOutput*/, const void *pInput, ma_uint32 frameCount) {
        auto *self = static_cast<Impl *>(pDevice->pUserData);
        const auto *in = static_cast<const float *>(pInput);
        if (!self || !in || !self->captureEnabled.load(std::memory_order_relaxed)) return;
        ma_uint32 off = 0;
        while (off < frameCount) {
            const int n = static_cast<int>(std::min<ma_uint32>(kCaptureBlock, frameCount - off));
            self->processMonitorBlock(in + off, n);
            off += static_cast<ma_uint32>(n);
        }
    }

    void updateLoopbackState(bool wantCapture) {
        if (!playbackRequested) return;
        if (wantCapture && !loopbackReady) {
            ma_device_config cfg = ma_device_config_init(ma_device_type_loopback);
            cfg.capture.format = ma_format_f32;
            cfg.capture.channels = 1;
            cfg.sampleRate = kSampleRate;
            cfg.dataCallback = &Impl::loopbackCallback;
            cfg.pUserData = this;
            if (ma_device_init(nullptr, &cfg, &loopbackDevice) == MA_SUCCESS) {
                if (ma_device_start(&loopbackDevice) == MA_SUCCESS) {
                    loopbackReady = true;
                    captureConnected.store(true, std::memory_order_relaxed);
                } else {
                    ma_device_uninit(&loopbackDevice);
                }
            }
        } else if (!wantCapture && loopbackReady) {
            captureConnected.store(false, std::memory_order_relaxed);
            ma_device_uninit(&loopbackDevice);
            loopbackReady = false;
        }
    }
#elif defined(__linux__) && LULL_HAS_PULSE_HEADERS
    void captureLoopLinux() {
        std::array<float, kCaptureBlock> buf{};
        while (!stopCapture.load(std::memory_order_relaxed)) {
            if (!captureEnabled.load(std::memory_order_relaxed)) {
                captureConnected.store(false, std::memory_order_relaxed);
                std::this_thread::sleep_for(std::chrono::milliseconds(120));
                continue;
            }
            if (!pulse.load()) {
                captureConnected.store(false, std::memory_order_relaxed);
                std::this_thread::sleep_for(std::chrono::milliseconds(1000));
                continue;
            }
            const std::string dev = queryDefaultPulseMonitor();
            pa_sample_spec ss{};
            ss.format = PA_SAMPLE_FLOAT32LE;
            ss.rate = kSampleRate;
            ss.channels = 1;

            pa_buffer_attr attr{};
            attr.maxlength = static_cast<uint32_t>(-1);
            attr.tlength = static_cast<uint32_t>(-1);
            attr.prebuf = static_cast<uint32_t>(-1);
            attr.minreq = static_cast<uint32_t>(-1);
            attr.fragsize = static_cast<uint32_t>(kCaptureBlock * sizeof(float));

            int err = 0;
            pa_simple *pa = pulse.simple_new(
                nullptr, "lull", PA_STREAM_RECORD,
                dev.empty() ? nullptr : dev.c_str(),
                "spectrum", &ss, nullptr, &attr, &err);
            if (!pa) {
                captureConnected.store(false, std::memory_order_relaxed);
                std::this_thread::sleep_for(std::chrono::milliseconds(350));
                continue;
            }

            captureConnected.store(true, std::memory_order_relaxed);
            while (!stopCapture.load(std::memory_order_relaxed) &&
                   captureEnabled.load(std::memory_order_relaxed)) {
                if (pulse.simple_read(pa, buf.data(), buf.size() * sizeof(float), &err) < 0) {
                    break;
                }
                processMonitorBlock(buf.data(), kCaptureBlock);
            }
            captureConnected.store(false, std::memory_order_relaxed);
            pulse.simple_free(pa);
        }
        captureExited.store(true, std::memory_order_release);
    }
#endif
};

AudioEngine::AudioEngine(bool enablePlayback) : m_impl(std::make_unique<Impl>()) {
    m_impl->playbackRequested = enablePlayback;
    m_impl->composer.loadDefaultSoundFont();
    if (!enablePlayback) return;

    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate = kSampleRate;
    cfg.dataCallback = &Impl::playbackCallback;
    cfg.pUserData = m_impl.get();

    if (ma_device_init(nullptr, &cfg, &m_impl->playbackDevice) == MA_SUCCESS) {
        if (ma_device_start(&m_impl->playbackDevice) == MA_SUCCESS) {
            m_impl->playbackReady = true;
        } else {
            ma_device_uninit(&m_impl->playbackDevice);
        }
    }

#if defined(__linux__) && LULL_HAS_PULSE_HEADERS
    m_impl->captureThread = std::thread(&Impl::captureLoopLinux, m_impl.get());
#endif
}

AudioEngine::~AudioEngine() {
    if (!m_impl) return;
    m_impl->stopCapture.store(true, std::memory_order_relaxed);
    m_impl->captureEnabled.store(false, std::memory_order_relaxed);
#if defined(__linux__) && LULL_HAS_PULSE_HEADERS
    if (m_impl->captureThread.joinable()) {
        for (int i = 0; i < 15 && !m_impl->captureExited.load(std::memory_order_acquire); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        if (!m_impl->captureExited.load(std::memory_order_acquire)) {
            ::pthread_cancel(m_impl->captureThread.native_handle());
        }
        m_impl->captureThread.join();
    }
#elif defined(_WIN32)
    m_impl->updateLoopbackState(false);
#endif
    if (m_impl->playbackReady) {
        ma_device_uninit(&m_impl->playbackDevice);
        m_impl->playbackReady = false;
    }
}

void AudioEngine::setSoundFontPath(const std::string &sf2Path) {
    if (!m_impl || sf2Path.empty()) return;
    m_impl->sf2Path = sf2Path;
    if (!m_impl->playbackReady) {
        m_impl->composer.loadSoundFont(sf2Path);
    }
}

bool AudioEngine::hasSoundFont() const {
    return m_impl && m_impl->composer.isLoaded();
}

bool AudioEngine::renderOfflineSamples(const std::string &presetId,
                                       float durationSec,
                                       std::vector<float> &outStereoInterleaved) const {
    const PresetId pid = parsePreset(presetId);
    if (pid == PresetId::None || durationSec <= 0.0f) return false;
    const int totalFrames = static_cast<int>(std::clamp(durationSec, 0.25f, 60.0f) * kSampleRateF);
    outStereoInterleaved.assign(static_cast<size_t>(totalFrames) * 2, 0.0f);

    music::MusicComposer offline;
    bool loaded = false;
    if (m_impl && !m_impl->sf2Path.empty()) {
        loaded = offline.loadSoundFont(m_impl->sf2Path);
    }
    if (!loaded) {
        loaded = offline.loadDefaultSoundFont();
    }
    if (!loaded) return false;

    AudioEnvState env;
    env.nightDepth = 0.25f;
    offline.resetForPreset(static_cast<int>(pid));
    constexpr int kChunk = 1024;
    int pos = 0;
    while (pos < totalFrames) {
        const int n = std::min(kChunk, totalFrames - pos);
        offline.renderBlock(static_cast<int>(pid), env, outStereoInterleaved.data() + pos * 2, n);
        for (int i = 0; i < n * 2; ++i) {
            outStereoInterleaved[pos * 2 + i] = std::tanh(outStereoInterleaved[pos * 2 + i] * 0.95f);
        }
        pos += n;
    }
    return true;
}

void AudioEngine::configure(const AudioSettings &settings, const std::string &worldDefaultPreset) {
    if (!m_impl) return;
    std::string chosen = (settings.autoFollow || settings.preset.empty() || settings.preset == "auto")
                             ? worldDefaultPreset
                             : settings.preset;
    m_impl->enabled.store(settings.enabled, std::memory_order_relaxed);
    m_impl->preset1.store(static_cast<int>(parsePreset(chosen)), std::memory_order_relaxed);
    m_impl->preset2.store(static_cast<int>(parsePreset(settings.layer2)), std::memory_order_relaxed);
    m_impl->volume.store(std::clamp(settings.volume, 0.0f, 1.0f), std::memory_order_relaxed);
    m_impl->layer2Volume.store(std::clamp(settings.layer2Volume, 0.0f, 1.0f), std::memory_order_relaxed);
    m_impl->captureEnabled.store(settings.captureReactive, std::memory_order_relaxed);
#if defined(_WIN32)
    m_impl->updateLoopbackState(settings.captureReactive);
#endif
}

void AudioEngine::setEnvironment(const AudioEnvState &env) {
    if (!m_impl) return;
    m_impl->envPrecip.store(std::clamp(env.precip, 0.0f, 1.0f), std::memory_order_relaxed);
    m_impl->envWind.store(std::clamp(env.wind, 0.0f, 1.0f), std::memory_order_relaxed);
    m_impl->envNight.store(std::clamp(env.nightDepth, 0.0f, 1.0f), std::memory_order_relaxed);
    m_impl->envSceneEnergy.store(std::clamp(env.sceneEnergy, 0.0f, 1.0f), std::memory_order_relaxed);
    m_impl->envAurora.store(std::clamp(env.auroraActivity, 0.0f, 1.0f), std::memory_order_relaxed);
}

void AudioEngine::setExternalDuck(bool externalMediaPlaying) {
    if (m_impl) m_impl->externalDuck.store(externalMediaPlaying, std::memory_order_relaxed);
}

void AudioEngine::setMasterFade(float fade01) {
    if (m_impl) m_impl->masterFade.store(std::clamp(fade01, 0.0f, 1.0f), std::memory_order_relaxed);
}

void AudioEngine::triggerClick(float freqHz) {
    if (m_impl) m_impl->clickFreq.store(freqHz, std::memory_order_relaxed);
}

void AudioEngine::triggerChime() {
    if (m_impl) m_impl->chimeReq.store(true, std::memory_order_relaxed);
}

void AudioEngine::triggerTouchSound(float normX, float normY) {
    if (!m_impl) return;
    m_impl->touchX.store(std::clamp(normX, 0.0f, 1.0f), std::memory_order_relaxed);
    m_impl->touchY.store(std::clamp(normY, 0.0f, 1.0f), std::memory_order_relaxed);
    m_impl->touchPending.store(true, std::memory_order_relaxed);
}

AudioSnapshot AudioEngine::snapshot() const {
    if (!m_impl) return {};
    return m_impl->readSnapshot();
}

} // namespace lull
