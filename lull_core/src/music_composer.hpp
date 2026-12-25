#pragma once

#include "lull/types.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "tsf.h"

namespace lull::music {

constexpr int kSr = 48000;
constexpr float kSrF = 48000.0f;
constexpr float kInvSr = 1.0f / kSrF;

/* ── Fast Deterministic PRNG ──────────────────────────────────────────────── */
struct FastRng {
    uint32_t s = 0x5A17C93Du;
    explicit FastRng(uint32_t seed = 0x5A17C93Du) : s(seed ? seed : 0x13579BDFu) {}
    uint32_t nextU32() {
        uint32_t x = s;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        s = x;
        return x;
    }
    float next01() { return static_cast<float>(nextU32() >> 8) * (1.0f / 16777216.0f); }
    float nextSigned() { return next01() * 2.0f - 1.0f; }
    int nextInt(int lo, int hi) {
        if (hi <= lo) return lo;
        return lo + static_cast<int>(nextU32() % static_cast<uint32_t>(hi - lo + 1));
    }
};

/* ── Jon Dattorro (1997) Lush Stereo Plate / Concert-Hall Reverb ──────────── */
struct DattorroReverb {
    struct Allpass {
        std::vector<float> buf;
        int idx = 0;
        void init(int len) { buf.assign(std::max(1, len), 0.0f); idx = 0; }
        float process(float in, float gain) {
            const float d = buf[idx];
            const float v = in - d * gain;
            buf[idx] = v;
            if (++idx >= static_cast<int>(buf.size())) idx = 0;
            return d + v * gain;
        }
    };

    struct DelayLine {
        std::vector<float> buf;
        int idx = 0;
        void init(int len) { buf.assign(std::max(1, len), 0.0f); idx = 0; }
        void write(float v) {
            buf[idx] = v;
            if (++idx >= static_cast<int>(buf.size())) idx = 0;
        }
        float tap(int offset) const {
            const int n = static_cast<int>(buf.size());
            int p = idx - offset;
            while (p < 0) p += n;
            return buf[p % n];
        }
        float readLast() const { return buf[idx]; }
    };

    Allpass inAp[4];
    Allpass tankAp1[2];
    Allpass tankAp2[2];
    DelayLine tankD1[2];
    DelayLine tankD2[2];
    float preLp = 0.0f;
    float dampState[2] = {0.0f, 0.0f};
    float tankFb[2] = {0.0f, 0.0f};
    float modPhase = 0.0f;

    DattorroReverb() {
        // Classic Dattorro prime-scaled lengths at 48 kHz (ratio 48000 / 29761 = 1.6128)
        inAp[0].init(229);
        inAp[1].init(173);
        inAp[2].init(611);
        inAp[3].init(447);

        tankAp1[0].init(1087);
        tankD1[0].init(7187);
        tankAp2[0].init(2903);
        tankD2[0].init(5999);

        tankAp1[1].init(1463);
        tankD1[1].init(6803);
        tankAp2[1].init(4283);
        tankD2[1].init(5101);
    }

    void process(float inL, float inR, float decay, float damp, float wet, float &outL, float &outR) {
        const float mono = 0.5f * (inL + inR);
        // Gentle input pre-warmth (keeps reverb tail silky, never sibilant)
        preLp += (mono - preLp) * 0.42f;

        float x = inAp[0].process(preLp, 0.72f);
        x = inAp[1].process(x, 0.72f);
        x = inAp[2].process(x, 0.62f);
        x = inAp[3].process(x, 0.62f);

        const float dk = std::clamp(decay, 0.25f, 0.86f);
        const float dp = std::clamp(damp, 0.10f, 0.72f);

        // Figure-8 cross-coupled tank (left branch fed from right tail & vice versa)
        float t0 = x + tankFb[1] * dk;
        t0 = tankAp1[0].process(t0, -0.68f);
        tankD1[0].write(t0);
        float d10 = tankD1[0].readLast();
        dampState[0] += (d10 - dampState[0]) * (1.0f - dp);
        float t0b = tankAp2[0].process(dampState[0] * dk, 0.50f);
        tankD2[0].write(t0b);
        tankFb[0] = tankD2[0].readLast();

        float t1 = x + tankFb[0] * dk;
        t1 = tankAp1[1].process(t1, -0.68f);
        tankD1[1].write(t1);
        float d11 = tankD1[1].readLast();
        dampState[1] += (d11 - dampState[1]) * (1.0f - dp);
        float t1b = tankAp2[1].process(dampState[1] * dk, 0.50f);
        tankD2[1].write(t1b);
        tankFb[1] = tankD2[1].readLast();

        // Multi-tap decorrelated stereo outputs
        float wetL = 0.55f * (tankD1[1].tap(428) + tankD1[1].tap(4795) - tankD2[1].tap(3210)
                            + tankD1[0].tap(3209) - tankD2[0].tap(301));
        float wetR = 0.55f * (tankD1[0].tap(569) + tankD1[0].tap(5843) - tankD2[0].tap(1975)
                            + tankD1[1].tap(4319) - tankD2[1].tap(430));

        // Flush denormals
        if (std::abs(tankFb[0]) < 1e-20f) tankFb[0] = 0.0f;
        if (std::abs(tankFb[1]) < 1e-20f) tankFb[1] = 0.0f;

        const float w = std::clamp(wet, 0.0f, 0.78f);
        const float dry = 1.0f - w * 0.35f;
        outL = inL * dry + wetL * w;
        outR = inR * dry + wetR * w;
    }
};

/* ── Warm Analog Tone Filter + Gentle Stereo Chorus ───────────────────────── */
struct WarmToneShaper {
    float lpL = 0.0f, lpR = 0.0f;
    float dcX_L = 0.0f, dcY_L = 0.0f;
    float dcX_R = 0.0f, dcY_R = 0.0f;
    std::array<float, 1024> chBufL{};
    std::array<float, 1024> chBufR{};
    int chPos = 0;
    float chPhase = 0.0f;

    void process(float &l, float &r, float cutoffHz, float chorusMix) {
        // Gentle warm low-pass (gives felt-piano & warm vinyl character)
        const float alpha = std::clamp(1.0f - std::exp(-6.2831853f * std::clamp(cutoffHz, 800.0f, 14000.0f) * kInvSr), 0.02f, 0.92f);
        lpL += (l - lpL) * alpha;
        lpR += (r - lpR) * alpha;

        // Subtle DC blocker (~18 Hz)
        const float yL = lpL - dcX_L + 0.9975f * dcY_L; dcX_L = lpL; dcY_L = yL;
        const float yR = lpR - dcX_R + 0.9975f * dcY_R; dcX_R = lpR; dcY_R = yR;
        l = yL;
        r = yR;

        // Optional slow analog stereo chorus (luscious on Rhodes, Guitar, Strings)
        chBufL[chPos] = l;
        chBufR[chPos] = r;
        if (chorusMix > 0.005f) {
            chPhase += 0.28f * kInvSr;
            if (chPhase >= 1.0f) chPhase -= 1.0f;
            const float s1 = std::sin(chPhase * 6.2831853f);
            const float s2 = std::cos(chPhase * 6.2831853f);
            const float dL = 340.0f + s1 * 85.0f;
            const float dR = 410.0f + s2 * 85.0f;
            auto readInterp = [](const std::array<float, 1024> &b, int pos, float delay) {
                float p = static_cast<float>(pos) - delay;
                while (p < 0.0f) p += 1024.0f;
                int i0 = static_cast<int>(p) & 1023;
                int i1 = (i0 + 1) & 1023;
                float f = p - std::floor(p);
                return b[i0] + (b[i1] - b[i0]) * f;
            };
            const float cL = readInterp(chBufL, chPos, dL);
            const float cR = readInterp(chBufR, chPos, dR);
            l = l * (1.0f - chorusMix * 0.35f) + cR * (chorusMix * 0.42f);
            r = r * (1.0f - chorusMix * 0.35f) + cL * (chorusMix * 0.42f);
        }
        chPos = (chPos + 1) & 1023;
    }
};

/* ── Subtle, Warm Nature Texture Bed (NO harsh clicks/ticks!) ─────────────── */
enum class BedKind : uint8_t {
    None = 0,
    SoftRain,
    SoftOcean,
    WarmHearth,
    SoftWind,
    VinylWarmth,
};

struct SoftAmbienceBed {
    FastRng rng{0x91827364u};
    float pL[7] = {}, pR[7] = {};
    float lpL = 0.0f, lpR = 0.0f;
    float lp2L = 0.0f, lp2R = 0.0f;
    float swellPhase = 0.0f;

    static float kelletPink(float w, float b[7]) {
        b[0] = 0.99886f * b[0] + w * 0.0555179f;
        b[1] = 0.99332f * b[1] + w * 0.0750759f;
        b[2] = 0.96900f * b[2] + w * 0.1538520f;
        b[3] = 0.86650f * b[3] + w * 0.3104856f;
        b[4] = 0.55000f * b[4] + w * 0.5329522f;
        b[5] = -0.7616f * b[5] - w * 0.0168980f;
        const float out = (b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.5362f) * 0.11f;
        b[6] = w * 0.115926f;
        return out;
    }

    void render(BedKind kind, float level, const AudioEnvState &env, float &outL, float &outR) {
        if (kind == BedKind::None || level <= 0.001f) {
            outL = outR = 0.0f;
            return;
        }
        const float pinkL = kelletPink(rng.nextSigned(), pL);
        const float pinkR = kelletPink(rng.nextSigned(), pR);
        swellPhase += kInvSr;

        float cut = 900.0f;
        float mod = 1.0f;
        if (kind == BedKind::SoftRain) {
            // Warm cozy rain muffled gently through window glass
            cut = 1350.0f + env.precip * 650.0f;
            mod = 0.85f + 0.15f * std::sin(swellPhase * 0.23f) + env.precip * 0.35f;
        } else if (kind == BedKind::SoftOcean) {
            // Slow breathing 10-second wave tide
            const float w = 0.5f + 0.5f * std::sin(swellPhase * 0.62f);
            cut = 320.0f + w * w * 980.0f;
            mod = 0.45f + 0.55f * (w * w);
        } else if (kind == BedKind::WarmHearth) {
            // Soft warm low rumble of a cozy fireplace (no sharp plastic clicks)
            const float flicker = 0.78f + 0.22f * std::sin(swellPhase * 2.1f) * std::cos(swellPhase * 0.85f);
            cut = 280.0f + flicker * 260.0f;
            mod = 0.90f * flicker;
        } else if (kind == BedKind::SoftWind) {
            // Gentle slow mountain / orchard breeze
            const float gust = 0.5f + 0.5f * std::sin(swellPhase * 0.31f + 0.6f * std::sin(swellPhase * 0.13f));
            cut = 380.0f + gust * (520.0f + env.wind * 500.0f);
            mod = 0.45f + 0.55f * gust;
        } else if (kind == BedKind::VinylWarmth) {
            // Ultra-subtle warm analog floor
            cut = 1600.0f;
            mod = 0.35f;
        }

        const float a = std::clamp(1.0f - std::exp(-6.2831853f * cut * kInvSr), 0.004f, 0.45f);
        lpL += (pinkL - lpL) * a;
        lpR += (pinkR - lpR) * a;
        // Second smooth pole so there is ZERO fizz or harshness
        lp2L += (lpL - lp2L) * std::min(0.65f, a * 1.4f);
        lp2R += (lpR - lp2R) * std::min(0.65f, a * 1.4f);

        const float g = level * mod * 0.38f;
        outL = lp2L * g;
        outR = lp2R * g;
    }
};

/* ── Musical Composition Styles & Song Blueprints ─────────────────────────── */
enum class PlayStyle : uint8_t {
    FingerpickGuitar = 0, // Rolled acoustic guitar arpeggios + thumb bass + lyrical high harmonics
    FeltPiano,            // Intimate Erik Satie / C418 warm chords + tender sparse top melody
    LofiJazz,             // Warm Rhodes 9th/11th chords + upright bass + soulful melodic fills
    JapaneseKoto,         // Hirajoshi / In-sen pentatonic Koto plucks + airy Shakuhachi flute
    KalimbaOrganic,       // Warm wooden Kalimba / Marimba interlocking rhythms
    CinematicCello,       // Deep emotional bowed Cello + slow strings + distant harp/celesta
    HarpDream,            // Sweeping Concert Harp arpeggios + shimmering celesta / pad
    ResonantBells,        // Vibraphone / Crystal / Singing-bowl harmonies + warm pad
};

struct ChordVoicing {
    int8_t bass;
    int8_t notes[4];
};

struct SongSpec {
    int primaryProgram = 24;   // GM program 0..127
    int secondaryProgram = 32; // GM program 0..127 (-1 = none)
    int sparkleProgram = -1;   // Optional 3rd shimmer instrument (e.g. Celesta, Harp, Shakuhachi)
    PlayStyle style = PlayStyle::FingerpickGuitar;
    BedKind bed = BedKind::None;
    float bedLevel = 0.14f;
    float bpm = 64.0f;
    float reverbDecay = 0.72f;
    float reverbDamp = 0.35f;
    float reverbWet = 0.42f;
    float toneCutoffHz = 4800.0f;
    float chorusMix = 0.18f;
    float primaryGain = 1.0f;
    float secondaryGain = 0.72f;
    int chordCount = 4;
    ChordVoicing chords[6];
    int scaleCount = 7;
    int8_t melodyScale[8];
};

/* Curated musical compositions for all 20 Lull presets! */
inline const SongSpec &songForPreset(int presetIndex) {
    // 0=None, 1=VinylJazz, 2=WindowRain, 3=Glasshouse, 4=ZenInk, 5=SnowTemple,
    // 6=Horology, 7=OrbitalRings, 8=DeepSwell, 9=AbyssalTide, 10=ReefFlow,
    // 11=OrchardDusk, 12=Courtyard, 13=HearthAlcove, 14=AuroraChoir, 15=StratosAir,
    // 16=Porcelain, 17=CrystalBowl, 18=MagneticLab, 19=OpticalAtelier, 20=LoomPress
    static const SongSpec kSongs[21] = {
        // 0: None (fallback silent)
        {24, -1, -1, PlayStyle::FingerpickGuitar, BedKind::None, 0.0f, 60.0f, 0.6f, 0.4f, 0.3f, 4500.0f, 0.1f, 0.0f, 0.0f,
         4, {{48,{60,64,67,71}}, {45,{57,60,64,67}}, {41,{53,57,60,64}}, {43,{55,59,62,67}}},
         5, {72,74,76,79,81,84,86,88}},

        // 1: vinyl_jazz (Analog Listening Room) — Lush Rhodes 9th chords + Upright Bass + Vibraphone
        {4, 32, 11, PlayStyle::LofiJazz, BedKind::VinylWarmth, 0.16f, 68.0f, 0.66f, 0.42f, 0.36f, 3400.0f, 0.32f, 1.05f, 0.85f,
         4, {
             {41, {57, 60, 64, 67}}, // Fmaj9
             {40, {55, 59, 62, 67}}, // Em7(11)
             {38, {53, 57, 60, 64}}, // Dm9
             {36, {52, 55, 59, 62}}, // Cmaj9
         },
         7, {69, 71, 72, 74, 76, 79, 81, 84}},

        // 2: window_rain (Midnight Studio Window) — Warm Felt Piano + Slow Strings + Soft Rain
        {0, 49, 8, PlayStyle::FeltPiano, BedKind::SoftRain, 0.24f, 58.0f, 0.76f, 0.44f, 0.48f, 2900.0f, 0.14f, 1.15f, 0.45f,
         4, {
             {45, {57, 64, 67, 71}}, // Am9
             {41, {53, 60, 64, 69}}, // Fmaj7
             {36, {55, 60, 62, 67}}, // Cadd9
             {43, {55, 59, 62, 69}}, // G6
         },
         7, {72, 74, 76, 79, 81, 83, 84, 88}},

        // 3: glasshouse (Botanical Greenhouse) — Nylon Acoustic Guitar + Vibraphone + Soft Rain
        {24, 11, 32, PlayStyle::FingerpickGuitar, BedKind::SoftRain, 0.16f, 70.0f, 0.72f, 0.36f, 0.42f, 5200.0f, 0.18f, 1.12f, 0.58f,
         4, {
             {43, {55, 59, 62, 66}}, // Gmaj7
             {40, {52, 59, 62, 66}}, // Em9
             {48, {55, 60, 64, 71}}, // Cmaj7
             {50, {57, 62, 66, 69}}, // Dadd9
         },
         7, {71, 74, 76, 78, 79, 81, 83, 86}},

        // 4: zen_ink (Sumi-e Ink Currents) — Authentic Japanese Koto + Shakuhachi Flute (Hirajoshi scale!)
        {107, 77, 14, PlayStyle::JapaneseKoto, BedKind::SoftWind, 0.12f, 54.0f, 0.80f, 0.34f, 0.52f, 5600.0f, 0.10f, 1.15f, 0.62f,
         4, {
             {50, {57, 62, 64, 65}}, // D Hirajoshi
             {46, {57, 62, 65, 69}}, // Bbmaj7
             {45, {57, 62, 64, 69}}, // Asus4
             {50, {57, 62, 65, 74}}, // Dm(add9)
         },
         6, {69, 70, 74, 76, 77, 81, 82, 86}},

        // 5: snow_temple (Snow Temple) — Intimate Felt Piano + Tubular Bells + Slow Strings + Winter Wind
        {0, 49, 14, PlayStyle::FeltPiano, BedKind::SoftWind, 0.18f, 52.0f, 0.84f, 0.46f, 0.58f, 2700.0f, 0.16f, 1.10f, 0.52f,
         4, {
             {40, {59, 62, 66, 67}}, // Em9
             {48, {60, 64, 67, 71}}, // Cmaj7
             {43, {59, 62, 66, 71}}, // Gmaj7
             {47, {59, 62, 66, 69}}, // Bm7
         },
         6, {71, 74, 76, 78, 79, 83, 86, 88}},

        // 6: horology (Observatory / Clockwork) — Music Box + Celesta + Concert Harp
        {10, 46, 8, PlayStyle::HarpDream, BedKind::None, 0.0f, 66.0f, 0.76f, 0.32f, 0.48f, 6400.0f, 0.16f, 1.05f, 0.72f,
         4, {
             {50, {62, 66, 69, 73}}, // Dmaj7
             {47, {59, 62, 66, 69}}, // Bm7
             {43, {59, 62, 66, 71}}, // Gmaj7
             {45, {57, 61, 64, 69}}, // Aadd9
         },
         7, {74, 76, 78, 81, 83, 85, 86, 90}},

        // 7: orbital_rings (Nebula / Cosmos) — Warm Pad + Space Voice + Celesta
        {89, 91, 8, PlayStyle::CinematicCello, BedKind::None, 0.0f, 50.0f, 0.85f, 0.38f, 0.62f, 3800.0f, 0.34f, 0.92f, 0.65f,
         4, {
             {36, {55, 60, 62, 67}}, // Csus2
             {45, {57, 60, 64, 67}}, // Am7
             {41, {53, 57, 60, 64}}, // Fmaj7
             {43, {55, 59, 62, 67}}, // G6
         },
         6, {72, 74, 76, 79, 81, 84, 86, 91}},

        // 8: deep_swell (Ocean / Deep Swell) — Bowed Cello + Slow Strings + Soft Ocean Waves
        {42, 49, 46, PlayStyle::CinematicCello, BedKind::SoftOcean, 0.24f, 52.0f, 0.82f, 0.42f, 0.56f, 3200.0f, 0.22f, 1.05f, 0.68f,
         4, {
             {38, {53, 57, 60, 64}}, // Dm9
             {34, {53, 57, 58, 62}}, // Bbmaj7
             {41, {53, 57, 60, 65}}, // F
             {36, {55, 58, 60, 64}}, // Csus4/C
         },
         6, {69, 72, 74, 76, 77, 81, 84, 86}},

        // 9: abyssal_tide (Abyssal Deep) — Low Cello + Warm Pad + Shimmering Crystal
        {42, 89, 98, PlayStyle::CinematicCello, BedKind::SoftOcean, 0.16f, 48.0f, 0.86f, 0.48f, 0.64f, 2600.0f, 0.28f, 1.00f, 0.66f,
         4, {
             {36, {51, 55, 58, 62}}, // Cm9
             {32, {51, 55, 56, 60}}, // Abmaj7
             {39, {55, 58, 62, 63}}, // Ebmaj7
             {34, {53, 58, 60, 62}}, // Bbsus2
         },
         6, {67, 70, 72, 74, 75, 79, 82, 84}},

        // 10: reef_flow (Coral Reef) — Wooden Kalimba + Marimba + Soft Ocean
        {108, 12, 46, PlayStyle::KalimbaOrganic, BedKind::SoftOcean, 0.14f, 76.0f, 0.72f, 0.34f, 0.42f, 5800.0f, 0.18f, 1.15f, 0.78f,
         4, {
             {48, {60, 64, 67, 74}}, // Cadd9
             {45, {57, 60, 64, 71}}, // Am9
             {41, {57, 60, 64, 69}}, // Fmaj7
             {43, {59, 62, 67, 71}}, // G
         },
         6, {72, 74, 76, 79, 81, 84, 86, 88}},

        // 11: orchard_dusk (Sunlit Alcove) — Warm Nylon Acoustic Guitar + Upright Bass + Soft Wind
        {24, 32, 46, PlayStyle::FingerpickGuitar, BedKind::SoftWind, 0.12f, 68.0f, 0.70f, 0.38f, 0.38f, 5400.0f, 0.15f, 1.18f, 0.72f,
         4, {
             {41, {57, 60, 64, 69}}, // Fmaj7
             {48, {55, 60, 64, 67}}, // C
             {45, {57, 60, 64, 67}}, // Am7
             {43, {55, 59, 62, 67}}, // G6
         },
         7, {69, 72, 74, 76, 79, 81, 84, 86}},

        // 12: courtyard (Courtyard) — Hammered Dulcimer + Nylon Acoustic Guitar + Gentle Breeze
        {15, 24, 77, PlayStyle::FingerpickGuitar, BedKind::SoftWind, 0.10f, 66.0f, 0.74f, 0.36f, 0.44f, 5600.0f, 0.14f, 1.05f, 0.85f,
         4, {
             {45, {57, 64, 67, 71}}, // Am9
             {43, {55, 62, 67, 71}}, // G
             {41, {53, 60, 64, 69}}, // Fmaj7
             {40, {52, 59, 64, 67}}, // Em7
         },
         7, {72, 74, 76, 79, 81, 83, 84, 88}},

        // 13: hearth_alcove (Cozy Fireside) — Steel-String Folk Guitar + Warm Felt Piano + Hearth Warmth
        {25, 0, 32, PlayStyle::FingerpickGuitar, BedKind::WarmHearth, 0.22f, 64.0f, 0.68f, 0.44f, 0.36f, 4600.0f, 0.16f, 1.12f, 0.70f,
         4, {
             {43, {55, 59, 62, 67}}, // G
             {50, {57, 62, 66, 69}}, // D
             {40, {55, 59, 62, 64}}, // Em7
             {48, {55, 60, 64, 67}}, // Cadd9
         },
         7, {71, 74, 76, 78, 79, 81, 83, 86}},

        // 14: aurora_choir (Aurora Borealis) — Slow Strings + Ethereal Space Voice + Concert Harp
        {49, 91, 46, PlayStyle::HarpDream, BedKind::SoftWind, 0.12f, 52.0f, 0.86f, 0.38f, 0.62f, 4200.0f, 0.30f, 0.90f, 0.72f,
         4, {
             {42, {57, 61, 64, 69}}, // F#m7
             {50, {57, 62, 66, 69}}, // Dmaj7
             {45, {57, 61, 64, 69}}, // A
             {40, {56, 59, 64, 68}}, // E
         },
         7, {73, 76, 78, 80, 81, 85, 88, 90}},

        // 15: stratos_air (Above the Clouds) — Concert Harp + Warm Pad + Felt Piano
        {46, 89, 0, PlayStyle::HarpDream, BedKind::SoftWind, 0.12f, 60.0f, 0.82f, 0.36f, 0.56f, 5000.0f, 0.24f, 1.08f, 0.60f,
         4, {
             {41, {57, 60, 64, 67}}, // Fmaj9
             {43, {59, 62, 67, 69}}, // G6
             {45, {60, 64, 67, 71}}, // Am9
             {48, {60, 64, 67, 74}}, // Cadd9
         },
         7, {72, 74, 76, 79, 81, 84, 86, 88}},

        // 16: porcelain (Porcelain / Cistern) — Celesta + Vibraphone + Concert Harp
        {8, 11, 46, PlayStyle::ResonantBells, BedKind::None, 0.0f, 58.0f, 0.84f, 0.32f, 0.58f, 6000.0f, 0.20f, 1.05f, 0.78f,
         4, {
             {48, {60, 64, 67, 71}}, // Cmaj7
             {40, {59, 62, 64, 67}}, // Em7
             {41, {57, 60, 64, 69}}, // Fmaj7
             {43, {59, 62, 67, 74}}, // Gadd9
         },
         6, {72, 74, 76, 79, 83, 84, 88, 91}},

        // 17: crystal_bowl (Prism / Iris) — Shimmering Crystal + Vibraphone + Warm Pad
        {98, 11, 89, PlayStyle::ResonantBells, BedKind::None, 0.0f, 54.0f, 0.86f, 0.34f, 0.62f, 5600.0f, 0.28f, 1.00f, 0.78f,
         4, {
             {38, {57, 62, 64, 69}}, // Dsus2
             {43, {59, 62, 66, 69}}, // Gmaj9
             {47, {59, 62, 66, 73}}, // Bm9
             {45, {57, 61, 64, 71}}, // Aadd9
         },
         6, {74, 76, 78, 81, 83, 86, 88, 90}},

        // 18: magnetic_lab (Ferrofluid) — Modern Minimalist Vibraphone + Warm Pad + Acoustic Bass
        {11, 89, 32, PlayStyle::LofiJazz, BedKind::None, 0.0f, 72.0f, 0.74f, 0.40f, 0.46f, 4000.0f, 0.26f, 1.08f, 0.72f,
         4, {
             {38, {57, 60, 64, 69}}, // Dm9
             {41, {57, 60, 64, 67}}, // Fmaj9
             {36, {55, 60, 62, 67}}, // Cadd9
             {33, {52, 57, 60, 64}}, // Am7
         },
         6, {69, 72, 74, 76, 79, 81, 84, 88}},

        // 19: optical_atelier (Chladni Acoustics) — Hammered Dulcimer + Celesta + Slow Strings
        {15, 8, 49, PlayStyle::HarpDream, BedKind::None, 0.0f, 64.0f, 0.78f, 0.34f, 0.50f, 5800.0f, 0.18f, 1.08f, 0.68f,
         4, {
             {45, {57, 61, 64, 68}}, // Amaj7
             {42, {57, 61, 64, 69}}, // F#m7
             {38, {57, 62, 66, 69}}, // Dmaj7
             {40, {56, 59, 64, 68}}, // E
         },
         6, {73, 76, 78, 80, 81, 85, 88, 92}},

        // 20: loom_press (Mycelium / Terrarium) — Warm Marimba + Kalimba + Nylon Guitar
        {12, 108, 24, PlayStyle::KalimbaOrganic, BedKind::SoftWind, 0.10f, 74.0f, 0.70f, 0.38f, 0.40f, 5000.0f, 0.16f, 1.12f, 0.82f,
         4, {
             {41, {53, 57, 60, 64}}, // Fmaj7
             {38, {53, 57, 60, 67}}, // Dm11
             {34, {53, 58, 60, 65}}, // Bbadd9
             {36, {55, 60, 62, 67}}, // Csus2
         },
         6, {69, 72, 74, 77, 79, 81, 84, 86}},
    };
    const int idx = std::clamp(presetIndex, 0, 20);
    return kSongs[idx];
}

/* ── Live Generative Ambient Music Composer (TinySoundFont Powered) ───────── */
class MusicComposer {
public:
    MusicComposer() = default;
    ~MusicComposer() {
        if (m_sf) {
            tsf_close(m_sf);
            m_sf = nullptr;
        }
    }

    MusicComposer(const MusicComposer &) = delete;
    MusicComposer &operator=(const MusicComposer &) = delete;

    bool loadSoundFont(const std::string &path) {
        if (path.empty()) return false;
        tsf *loaded = tsf_load_filename(path.c_str());
        if (!loaded) return false;
        if (m_sf) tsf_close(m_sf);
        m_sf = loaded;
        tsf_set_output(m_sf, TSF_STEREO_INTERLEAVED, kSr, -2.5f);
        tsf_set_max_voices(m_sf, 48);
        buildProgramIndexMap();
        return true;
    }

    bool loadDefaultSoundFont() {
        namespace fs = std::filesystem;
        std::vector<fs::path> candidates;
        if (const char *envSf = std::getenv("LULL_SOUNDFONT"); envSf && *envSf) {
            candidates.emplace_back(envSf);
        }
        candidates.emplace_back("data/lull_instruments.sf2");
        candidates.emplace_back("../data/lull_instruments.sf2");
        candidates.emplace_back("../../data/lull_instruments.sf2");
#if !defined(_WIN32)
        if (const char *home = std::getenv("HOME"); home && *home) {
            candidates.emplace_back(fs::path(home) / ".local/lib/lull/data/lull_instruments.sf2");
            candidates.emplace_back(fs::path(home) / "lull/data/lull_instruments.sf2");
        }
        candidates.emplace_back("/usr/local/lib/lull/data/lull_instruments.sf2");
        candidates.emplace_back("/usr/lib/lull/data/lull_instruments.sf2");
#endif
        std::error_code ec;
        for (const auto &p : candidates) {
            if (fs::is_regular_file(p, ec)) {
                if (loadSoundFont(p.string())) return true;
            }
        }
        return false;
    }

    bool isLoaded() const { return m_sf != nullptr; }

    void resetForPreset(int presetIdx) {
        m_presetIdx = presetIdx;
        if (m_sf) {
            tsf_note_off_all(m_sf);
        }
        m_scheduled.clear();
        m_activeNotes.clear();
        m_sampleClock = 0;
        m_chordIdx = 0;
        m_barIdx = 0;
        m_nextBarSample = 0; // Start playing gently right away!
    }

    void triggerTouchNote(float normX, float normY) {
        if (!m_sf || m_presetIdx <= 0) return;
        const SongSpec &song = songForPreset(m_presetIdx);
        const int pIdx = programToPresetIndex(song.sparkleProgram >= 0 ? song.sparkleProgram : song.primaryProgram);
        if (pIdx < 0) return;
        const int si = std::clamp(static_cast<int>(normX * song.scaleCount), 0, std::max(0, song.scaleCount - 1));
        int note = song.melodyScale[si];
        if (normY > 0.65f) note += 12;
        const float vel = 0.42f + 0.30f * std::clamp(normY, 0.0f, 1.0f);
        tsf_note_on(m_sf, pIdx, note, vel);
        m_activeNotes.push_back({pIdx, note, m_sampleClock + static_cast<uint64_t>(kSr * 2.2f)});
    }

    /* Render a block of stereo interleaved frames (48kHz). Zero-allocation fast path! */
    void renderBlock(int presetIdx, const AudioEnvState &env, float *outLR, int frameCount) {
        if (presetIdx != m_presetIdx) {
            resetForPreset(presetIdx);
        }
        if (presetIdx <= 0 || frameCount <= 0) {
            std::fill(outLR, outLR + frameCount * 2, 0.0f);
            return;
        }

        const SongSpec &song = songForPreset(presetIdx);

        // Schedule next bar if due
        if (m_sf && m_sampleClock + static_cast<uint64_t>(frameCount) >= m_nextBarSample) {
            scheduleBar(song, env);
        }

        // Dispatch scheduled note-on & note-off events in clean 128-frame sub-blocks for tight human timing!
        int offset = 0;
        while (offset < frameCount) {
            const int chunk = std::min(128, frameCount - offset);
            const uint64_t blockEnd = m_sampleClock + static_cast<uint64_t>(chunk);

            if (m_sf) {
                for (size_t i = 0; i < m_scheduled.size(); ) {
                    if (m_scheduled[i].atSample <= blockEnd) {
                        const auto ev = m_scheduled[i];
                        tsf_note_on(m_sf, ev.presetIdx, ev.key, ev.vel);
                        m_activeNotes.push_back({ev.presetIdx, ev.key, blockEnd + ev.durSamples});
                        m_scheduled[i] = m_scheduled.back();
                        m_scheduled.pop_back();
                    } else {
                        ++i;
                    }
                }
                for (size_t i = 0; i < m_activeNotes.size(); ) {
                    if (m_activeNotes[i].offSample <= blockEnd) {
                        tsf_note_off(m_sf, m_activeNotes[i].presetIdx, m_activeNotes[i].key);
                        m_activeNotes[i] = m_activeNotes.back();
                        m_activeNotes.pop_back();
                    } else {
                        ++i;
                    }
                }
                tsf_render_float(m_sf, outLR + offset * 2, chunk, 0);
            } else {
                std::fill(outLR + offset * 2, outLR + (offset + chunk) * 2, 0.0f);
            }

            // Apply warm analog tone shaper + lush Dattorro reverb + subtle nature bed
            const float nightWarm = 1.0f - 0.25f * std::clamp(env.nightDepth, 0.0f, 1.0f);
            const float cutHz = song.toneCutoffHz * nightWarm;
            for (int i = 0; i < chunk; ++i) {
                float l = outLR[(offset + i) * 2 + 0];
                float r = outLR[(offset + i) * 2 + 1];

                m_tone.process(l, r, cutHz, song.chorusMix);

                float revL = 0.0f, revR = 0.0f;
                m_reverb.process(l, r, song.reverbDecay, song.reverbDamp, song.reverbWet, revL, revR);

                float bedL = 0.0f, bedR = 0.0f;
                m_bed.render(song.bed, song.bedLevel, env, bedL, bedR);

                outLR[(offset + i) * 2 + 0] = revL + bedL;
                outLR[(offset + i) * 2 + 1] = revR + bedR;
            }

            m_sampleClock = blockEnd;
            offset += chunk;
        }
    }

private:
    struct ScheduledNote {
        uint64_t atSample;
        uint64_t durSamples;
        int presetIdx;
        int key;
        float vel;
    };
    struct ActiveNote {
        int presetIdx;
        int key;
        uint64_t offSample;
    };

    tsf *m_sf = nullptr;
    std::array<int, 128> m_progToIdx{};
    int m_presetIdx = 0;
    uint64_t m_sampleClock = 0;
    uint64_t m_nextBarSample = 0;
    int m_chordIdx = 0;
    int m_barIdx = 0;
    FastRng m_rng{0x31415926u};
    std::vector<ScheduledNote> m_scheduled;
    std::vector<ActiveNote> m_activeNotes;
    DattorroReverb m_reverb;
    WarmToneShaper m_tone;
    SoftAmbienceBed m_bed;

    void buildProgramIndexMap() {
        m_progToIdx.fill(-1);
        if (!m_sf) return;
        const int count = tsf_get_presetcount(m_sf);
        for (int i = 0; i < count; ++i) {
            if (m_sf->presets[i].bank == 0 && m_sf->presets[i].preset < 128) {
                m_progToIdx[m_sf->presets[i].preset] = i;
            }
        }
    }

    int programToPresetIndex(int gmProgram) const {
        if (gmProgram < 0 || gmProgram >= 128) return -1;
        return m_progToIdx[gmProgram];
    }

    void queueNote(uint64_t at, float durSec, int gmProg, int key, float vel) {
        const int pIdx = programToPresetIndex(gmProg);
        if (pIdx < 0) return;
        const float clampedVel = std::clamp(vel, 0.08f, 0.92f);
        const uint64_t dur = static_cast<uint64_t>(std::max(0.15f, durSec) * kSrF);
        m_scheduled.push_back({at, dur, pIdx, std::clamp(key, 24, 102), clampedVel});
    }

    void scheduleBar(const SongSpec &song, const AudioEnvState &env) {
        const float nightSlow = 1.0f - 0.08f * std::clamp(env.nightDepth, 0.0f, 1.0f);
        const float beatSec = 60.0f / std::max(36.0f, song.bpm * nightSlow);
        const float barSec = beatSec * 4.0f;
        const uint64_t barStart = std::max(m_sampleClock, m_nextBarSample);
        const uint64_t beatSamples = static_cast<uint64_t>(beatSec * kSrF);

        const ChordVoicing &ch = song.chords[m_chordIdx % std::max(1, song.chordCount)];
        const float velScale = (1.0f - 0.14f * env.nightDepth) * song.primaryGain;
        const float secScale = (1.0f - 0.12f * env.nightDepth) * song.secondaryGain;
        auto jitter = [&](float maxMs) -> uint64_t {
            return static_cast<uint64_t>(m_rng.next01() * maxMs * 0.001f * kSrF);
        };

        switch (song.style) {
            case PlayStyle::FingerpickGuitar: {
                // Authentic Travis/classical acoustic fingerpicking pattern across 8 eighth-notes!
                // Thumb plays bass on beats 1 & 3; fingers weave chord strings gently
                static constexpr int kPattern[8] = {-1, 0, 1, 2, -1, 3, 1, 2};
                for (int step = 0; step < 8; ++step) {
                    if (step == 7 && m_rng.next01() < 0.35f) continue; // natural breath
                    const uint64_t t = barStart + (beatSamples * static_cast<uint64_t>(step)) / 2 + jitter(18.0f);
                    const int slot = kPattern[step];
                    const int note = (slot < 0) ? (ch.bass + (step == 4 ? 12 : 0)) : ch.notes[slot];
                    const float v = ((slot < 0) ? 0.56f : (0.44f + 0.14f * m_rng.next01())) * velScale;
                    queueNote(t, beatSec * (slot < 0 ? 2.4f : 1.9f), song.primaryProgram, note, v);
                }
                // Warm upright bass or secondary accompaniment on beat 1
                if (song.secondaryProgram >= 0) {
                    queueNote(barStart + jitter(15.0f), barSec * 0.92f, song.secondaryProgram, ch.bass, 0.44f * secScale);
                }
                // Occasional sweet lyrical guitar harmonic / counter-note on beat 3.5
                if (m_barIdx % 2 == 1 && m_rng.next01() < 0.72f) {
                    const int mNote = song.melodyScale[m_rng.nextInt(0, song.scaleCount - 1)];
                    queueNote(barStart + beatSamples * 2 + beatSamples / 2 + jitter(25.0f),
                              beatSec * 2.4f, song.primaryProgram, mNote, 0.46f * velScale);
                }
                break;
            }

            case PlayStyle::FeltPiano: {
                // Intimate Erik Satie / C418 style warm rolled piano chord + sparse lyrical high notes
                queueNote(barStart + jitter(10.0f), barSec * 1.10f, song.primaryProgram, ch.bass, 0.50f * velScale);
                for (int i = 0; i < 4; ++i) {
                    const uint64_t roll = static_cast<uint64_t>((0.032f * i + m_rng.next01() * 0.015f) * kSrF);
                    queueNote(barStart + roll, barSec * 1.05f, song.primaryProgram, ch.notes[i],
                              (0.38f + 0.06f * i) * velScale);
                }
                // Tender sparse melody notes with breathing room
                const int phraseNotes = (m_barIdx % 4 == 3) ? 1 : m_rng.nextInt(2, 3);
                for (int p = 0; p < phraseNotes; ++p) {
                    const uint64_t t = barStart + beatSamples * static_cast<uint64_t>(1 + p) + jitter(45.0f);
                    const int mNote = song.melodyScale[m_rng.nextInt(0, song.scaleCount - 1)];
                    queueNote(t, beatSec * 2.6f, song.primaryProgram, mNote, (0.42f + 0.12f * m_rng.next01()) * velScale);
                }
                // Subtle warm strings swell every 2 bars
                if (song.secondaryProgram >= 0 && m_barIdx % 2 == 0) {
                    queueNote(barStart + beatSamples / 2, barSec * 1.85f, song.secondaryProgram, ch.notes[0], 0.30f * secScale);
                    queueNote(barStart + beatSamples / 2, barSec * 1.85f, song.secondaryProgram, ch.notes[2], 0.28f * secScale);
                }
                // Rare delicate temple bell / celesta sparkle
                if (song.sparkleProgram >= 0 && m_barIdx % 4 == 0 && m_rng.next01() < 0.65f) {
                    queueNote(barStart + beatSamples * 3, barSec * 1.2f, song.sparkleProgram,
                              song.melodyScale[0], 0.30f * secScale);
                }
                break;
            }

            case PlayStyle::LofiJazz: {
                // Lush rolled Rhodes 9th chord on beat 1 + soft syncopated ghost chord on beat 3.5!
                for (int i = 0; i < 4; ++i) {
                    const uint64_t roll = static_cast<uint64_t>((0.028f * i) * kSrF) + jitter(10.0f);
                    queueNote(barStart + roll, beatSec * 2.8f, song.primaryProgram, ch.notes[i],
                              (0.46f + 0.04f * i) * velScale);
                }
                // Soft syncopated Rhodes answer on beat 3.5
                if (m_rng.next01() < 0.78f) {
                    const uint64_t t2 = barStart + beatSamples * 2 + (beatSamples * 3) / 4 + jitter(15.0f);
                    queueNote(t2, beatSec * 1.5f, song.primaryProgram, ch.notes[1], 0.36f * velScale);
                    queueNote(t2 + static_cast<uint64_t>(0.025f * kSrF), beatSec * 1.5f, song.primaryProgram, ch.notes[3], 0.38f * velScale);
                }
                // Warm walking Upright Bass on beats 1 and 3
                if (song.secondaryProgram >= 0) {
                    queueNote(barStart + jitter(8.0f), beatSec * 2.1f, song.secondaryProgram, ch.bass, 0.60f * secScale);
                    const int walkNote = ch.bass + ((m_barIdx % 2 == 0) ? 7 : 5);
                    queueNote(barStart + beatSamples * 2 + jitter(12.0f), beatSec * 1.8f, song.secondaryProgram, walkNote, 0.50f * secScale);
                }
                // Silky Vibraphone jazz lick on alternating bars
                if (song.sparkleProgram >= 0 && m_barIdx % 2 == 1) {
                    const int i0 = m_rng.nextInt(0, song.scaleCount - 2);
                    queueNote(barStart + beatSamples + jitter(20.0f), beatSec * 1.6f, song.sparkleProgram, song.melodyScale[i0], 0.42f * secScale);
                    queueNote(barStart + beatSamples * 2 + beatSamples / 2 + jitter(20.0f), beatSec * 2.0f, song.sparkleProgram, song.melodyScale[i0 + 1], 0.38f * secScale);
                }
                break;
            }

            case PlayStyle::JapaneseKoto: {
                // Authentic Hirajoshi Koto plucks with ornamental grace notes + airy Shakuhachi flute
                queueNote(barStart, barSec * 1.1f, song.primaryProgram, ch.bass, 0.52f * velScale);
                const int plucks = m_rng.nextInt(3, 5);
                for (int p = 0; p < plucks; ++p) {
                    const uint64_t t = barStart + (beatSamples * static_cast<uint64_t>(p * 3)) / 4 + jitter(35.0f);
                    const int note = (p < 2) ? ch.notes[p % 4] : song.melodyScale[m_rng.nextInt(0, song.scaleCount - 1)];
                    // Occasional grace-note pluck 65ms earlier (signature Koto articulation!)
                    if (p == 2 && m_rng.next01() < 0.6f) {
                        queueNote(t > 3200 ? t - 3100 : t, beatSec * 0.6f, song.primaryProgram, note - 2, 0.32f * velScale);
                    }
                    queueNote(t, beatSec * 2.4f, song.primaryProgram, note, (0.46f + 0.14f * m_rng.next01()) * velScale);
                }
                // Airy Shakuhachi bamboo flute breath every 2 bars
                if (song.secondaryProgram >= 0 && m_barIdx % 2 == 0) {
                    const int fNote = song.melodyScale[m_rng.nextInt(0, std::min(3, song.scaleCount - 1))];
                    queueNote(barStart + beatSamples + jitter(40.0f), beatSec * 2.8f, song.secondaryProgram, fNote, 0.36f * secScale);
                }
                break;
            }

            case PlayStyle::KalimbaOrganic: {
                // Warm interlocking wooden thumb-piano / marimba ripples
                queueNote(barStart + jitter(8.0f), beatSec * 2.2f, song.primaryProgram, ch.bass + 12, 0.52f * velScale);
                for (int step = 0; step < 8; ++step) {
                    if (m_rng.next01() < 0.30f) continue;
                    const uint64_t t = barStart + (beatSamples * static_cast<uint64_t>(step)) / 2 + jitter(14.0f);
                    const bool useSec = (song.secondaryProgram >= 0) && (step % 2 == 1);
                    const int prog = useSec ? song.secondaryProgram : song.primaryProgram;
                    const int note = (step < 4) ? ch.notes[step] : song.melodyScale[m_rng.nextInt(0, song.scaleCount - 1)];
                    queueNote(t, beatSec * 1.4f, prog, note, (0.40f + 0.14f * m_rng.next01()) * (useSec ? secScale : velScale));
                }
                break;
            }

            case PlayStyle::CinematicCello: {
                // Deep emotional bowed Cello root + warm slow strings harmonic swell + distant harp/crystal
                queueNote(barStart, barSec * 1.15f, song.primaryProgram, ch.bass, 0.56f * velScale);
                queueNote(barStart + beatSamples / 2, barSec * 1.05f, song.primaryProgram, ch.notes[0], 0.44f * velScale);
                if (song.secondaryProgram >= 0) {
                    queueNote(barStart + beatSamples / 4, barSec * 1.15f, song.secondaryProgram, ch.notes[1], 0.38f * secScale);
                    queueNote(barStart + beatSamples / 2, barSec * 1.15f, song.secondaryProgram, ch.notes[3], 0.36f * secScale);
                }
                if (song.sparkleProgram >= 0 && m_rng.next01() < 0.72f) {
                    const int sNote = song.melodyScale[m_rng.nextInt(0, song.scaleCount - 1)];
                    queueNote(barStart + beatSamples * 2 + jitter(40.0f), beatSec * 2.8f,
                              song.sparkleProgram, sNote, 0.36f * secScale);
                }
                break;
            }

            case PlayStyle::HarpDream: {
                // Sweeping upward Concert Harp arpeggio + shimmering celesta / strings bed
                const int arp[5] = {ch.bass + 12, ch.notes[0], ch.notes[1], ch.notes[2], ch.notes[3]};
                for (int i = 0; i < 5; ++i) {
                    const uint64_t t = barStart + static_cast<uint64_t>(i * beatSec * 0.38f * kSrF) + jitter(14.0f);
                    queueNote(t, barSec * 0.95f, song.primaryProgram, arp[i], (0.42f + 0.04f * i) * velScale);
                }
                if (song.secondaryProgram >= 0) {
                    queueNote(barStart + beatSamples / 2, barSec * 1.15f, song.secondaryProgram, ch.notes[0], 0.36f * secScale);
                    queueNote(barStart + beatSamples / 2, barSec * 1.15f, song.secondaryProgram, ch.notes[2], 0.34f * secScale);
                }
                if (song.sparkleProgram >= 0 && m_barIdx % 2 == 0) {
                    const int sNote = song.melodyScale[m_rng.nextInt(0, song.scaleCount - 1)];
                    queueNote(barStart + beatSamples * 2 + beatSamples / 2 + jitter(30.0f),
                              beatSec * 2.5f, song.sparkleProgram, sNote, 0.40f * secScale);
                }
                break;
            }

            case PlayStyle::ResonantBells: {
                // Luminous Vibraphone / Crystal / Singing-bowl harmonies blooming in a wide hall
                queueNote(barStart, barSec * 1.2f, song.primaryProgram, ch.notes[0], 0.46f * velScale);
                queueNote(barStart + beatSamples / 3, barSec * 1.2f, song.primaryProgram, ch.notes[2], 0.42f * velScale);
                if (song.secondaryProgram >= 0) {
                    queueNote(barStart + beatSamples + jitter(30.0f), barSec * 1.0f, song.secondaryProgram, ch.notes[3], 0.40f * secScale);
                    const int mNote = song.melodyScale[m_rng.nextInt(0, song.scaleCount - 1)];
                    queueNote(barStart + beatSamples * 2 + beatSamples / 2 + jitter(30.0f),
                              beatSec * 2.6f, song.secondaryProgram, mNote, 0.38f * secScale);
                }
                if (song.sparkleProgram >= 0 && m_barIdx % 2 == 0) {
                    queueNote(barStart + beatSamples / 2, barSec * 1.85f, song.sparkleProgram, ch.bass + 12, 0.32f * secScale);
                }
                break;
            }
        }

        m_nextBarSample = barStart + static_cast<uint64_t>(barSec * kSrF);
        ++m_barIdx;
        // Hold each chord for 1 bar (or 2 bars for ultra-slow cinematic styles) for unhurried flow
        const bool holdTwo = (song.style == PlayStyle::CinematicCello || song.style == PlayStyle::ResonantBells);
        if (!holdTwo || (m_barIdx % 2 == 0)) {
            m_chordIdx = (m_chordIdx + 1) % std::max(1, song.chordCount);
        }
    }
};

} // namespace lull::music
