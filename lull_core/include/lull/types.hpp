#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace lull {

inline constexpr int kMaxPasses = 4;
inline constexpr int kMaxParams = 8;
inline constexpr int kAudioBands = 64;
inline constexpr int kBloomLevels = 6;

enum class PassKind {
    FragPingPong = 0,
    ComputeAgents = 1,
    ComputeImage = 2,
};

enum class ClockZone {
    TopLeft = 0,
    TopRight = 1,
    BottomLeft = 2,
    BottomRight = 3,
    CenterTop = 4,
    Diegetic = 5,
};

enum class ClockMode {
    Off = 0,
    Builtin = 1,
    Classic = 2,
};

enum class AmberMode {
    Off = 0,
    Auto = 1,
    On = 2,
};

enum class GpuTier {
    Discrete = 0,
    Integrated = 1,
    Software = 2,
};

enum class AudioSource {
    Off = 0,
    Ambient = 1,
    Monitor = 2,
};

enum class RenderQuality {
    Auto = 0,   // 1.0x native; on discrete GPUs supersamples viewports <1080p up to 1080p (<=1.5x)
    Native = 1, // Strict 1.0x physical viewport pixels
    Crisp = 2,  // 1.25x supersampled SSAA
    Ultra = 3,  // 1.5x supersampled SSAA
};

struct PassSpec {
    PassKind kind = PassKind::FragPingPong;
    std::string shader;
    int targetSlot = 0;
    float scale = 1.0f;
    int iterations = 1;
    int workgroupX = 16;
    int workgroupY = 16;
};

struct ParamSpec {
    std::string name;
    std::string label;
    float minVal = 0.0f;
    float maxVal = 1.0f;
    float defaultVal = 0.5f;
    float value = 0.5f;
};

struct PlatesSpec {
    std::string albedo;
    std::string normal;
    std::string depth;
    std::string emissive;

    bool any() const {
        return !albedo.empty() || !normal.empty() || !depth.empty() || !emissive.empty();
    }
};

struct WorldManifest {
    std::string id;
    std::string dirPath;
    std::string name;
    std::string subtitle;
    std::string category;
    std::string tags;
    std::string soundPreset;
    std::string mainShader = "main.frag";
    std::string clockZoneStr = "top_left";
    ClockZone clockZone = ClockZone::TopLeft;
    std::string clockStyle = "auto";
    std::string clockPos = "auto";

    float exposure = 1.0f;
    float bloomThreshold = 0.78f;
    float bloomIntensity = 0.28f;
    float vignette = 0.16f;
    float grain = 0.005f;
    float renderScale = 1.0f;

    bool audioReactive = false;
    bool solarReactive = false;
    bool hidden = false;
    bool favorite = false;
    bool isCustom = false;

    int agentCount = 0;
    int agentStride = 4;
    std::string initCompute;

    PlatesSpec plates;
    std::vector<PassSpec> passes;
    std::vector<ParamSpec> params;

    bool usesCompute() const {
        if (!initCompute.empty()) return true;
        for (const auto &p : passes) {
            if (p.kind == PassKind::ComputeAgents || p.kind == PassKind::ComputeImage) return true;
        }
        return false;
    }
};

/* Exact 240-byte std140 UBO layout shared with common_rhi.glsl (binding = 0). */
struct alignas(16) GlobalsUniform {
    float resTime[4] = {1280.0f, 720.0f, 0.0f, 0.016f};
    float mouse[4] = {0.5f, 0.5f, 0.0f, 0.0f};
    float audio[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float audioMeta[4] = {0.0f, 0.0f, 1.0f, 1.0f};
    float clock[4] = {12.0f, 0.0f, 0.0f, 0.5f};
    float astro[4] = {0.0f, 0.5f, 0.0f, 0.0f};
    float weather[4] = {0.0f, 0.0f, 20.0f, 0.0f};
    float param0[4] = {0.5f, 0.5f, 0.5f, 0.5f};
    float param1[4] = {0.5f, 0.5f, 0.5f, 0.5f};
    float flags[4] = {0.0f, 0.0f, 0.28f, 0.0f};
    float life[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float touch[4] = {0.5f, 0.5f, 0.0f, 0.0f};
    float cosmos[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float date[4] = {2026.0f, 1.0f, 1.0f, 0.0f};
    float clockMeta[4] = {1.0f, 0.0f, 0.0f, 0.0f};
};
static_assert(sizeof(GlobalsUniform) == 240, "GlobalsUniform must match std140 15*vec4");

struct alignas(16) KawaseUniform {
    float halfPixel[2] = {0.0f, 0.0f};
    float offset = 1.0f;
    float threshold = 0.0f;
};
static_assert(sizeof(KawaseUniform) == 16, "KawaseUniform must match std140");

struct alignas(16) CompositeUniform {
    float resTimeExpBloom[4] = {1280.0f, 720.0f, 0.0f, 1.0f};   // xy=res, z=time, w=exposure
    float bloomFadeVigGrain[4] = {0.28f, 0.0f, 0.16f, 0.005f};  // x=bloom, y=crossfade, z=vignette, w=grain
    float amberRoomLumaSplit[4] = {0.0f, 0.0f, 1.0f, 0.0f};     // x=amber, y=roomLight, z=lumaGain, w=splitX
    float mediaTint[4] = {0.0f, 0.0f, 0.0f, 0.0f};              // rgb=accent, a=strength
    float touch[4] = {0.5f, 0.5f, 0.0f, 0.0f};                  // xy=uv, z=rad, w=energy
    float exitPad[4] = {0.0f, 0.0f, 0.0f, 0.0f};                // x=exitFade
};
static_assert(sizeof(CompositeUniform) == 96, "CompositeUniform must match std140");

struct AudioSettings {
    bool enabled = false;
    std::string preset = "auto";
    bool autoFollow = true;
    float volume = 0.55f;
    std::string layer2 = "none";
    float layer2Volume = 0.35f;
    bool captureReactive = true;
};

/* Real-time living environment & scene state driving procedural soundscapes. */
struct AudioEnvState {
    float precip = 0.0f;         // 0..1 live weather rain/snow intensity
    float wind = 0.0f;           // 0..1 live weather wind speed
    float nightDepth = 0.5f;     // 0..1 solar twilight/night warmth
    float sceneEnergy = 0.5f;    // 0..1 active world's primary parameter
    float auroraActivity = 0.0f; // 0..1 live NOAA Kp geomagnetic shimmer
};

struct LookSettings {
    bool showClock = true;
    ClockMode clockMode = ClockMode::Builtin;
    std::string clockStyle = "auto";
    std::string clockPos = "auto";
    bool clock24h = false;
    bool clockSubtle = false;
    AmberMode amberMode = AmberMode::Auto;
    bool vinylMood = true;
    bool roomLightAuto = true;
    bool zenMode = false;
};

struct SceneTuning {
    float speed = 1.0f;
    float bloomMul = 1.0f;
    float audioGain = 1.0f;
    bool sunOverride = false;
    float sunVal = 0.0f;
    bool touchCanvas = true;
    bool terrariumMemory = true;
    bool weatherEnabled = false;
};

struct LabSettings {
    bool profilePasses = false;
    bool splitAb = false;
    float splitX = 0.5f;
};

struct LiveExternalState {
    bool weatherValid = false;
    int weatherKind = 0;
    float weatherTempC = 20.0f;
    float weatherWindKmh = 0.0f;
    float weatherPrecip = 0.0f;

    bool cosmosValid = false;
    float kpNorm = 0.0f;
    float solarBz = 0.0f;
    float issProx = 0.0f;
    float meteorPeak = 0.0f;

    bool mediaActive = false;
    bool mediaPlaying = false;
    float mediaProgress = 0.0f;
    float mediaAccent[3] = {0.0f, 0.0f, 0.0f};
    std::string mediaTitle;
    std::string mediaArtist;
    std::string mediaArtPath;
    int64_t mediaArtRevision = 0;

    float gpuTempC = 0.0f;
    float gpuPowerW = 0.0f;
};

struct AudioSnapshot {
    std::array<float, kAudioBands> bands{};
    float bass = 0.0f;
    float mid = 0.0f;
    float treble = 0.0f;
    float energy = 0.0f;
    float beat = 0.0f;
    bool active = false;
    bool externalPlaying = false;
    bool captureEnabled = false;
    bool captureConnected = false;
    AudioSource source = AudioSource::Off;
};

struct TelemetrySnapshot {
    bool rhiReady = false;
    std::string backendName;
    std::string gpuName;
    std::string gpuTier = "discrete";
    bool hasCompute = true;
    std::string lastError;
    std::string worldId;
    std::string worldName;
    float dynamicScale = 1.0f;
    float frameMs = 16.6f;
    float fps = 60.0f;
    float mediaLumaBl = 0.15f;
    float mediaLumaBr = 0.15f;
    float lumaTopLeft = 0.15f;
    float lumaTopRight = 0.15f;
    float lumaTopCenter = 0.15f;
    int sceneWidth = 0;
    int sceneHeight = 0;
    int viewportWidth = 0;
    int viewportHeight = 0;
    bool audioActive = false;
    bool audioDucked = false;
    std::string audioSource = "off";
    float audioEnergy = 0.0f;
    float gpuTempC = 0.0f;
    float gpuPowerW = 0.0f;
    int passCount = 0;
};

const char *clockZoneToString(ClockZone z);
ClockZone clockZoneFromString(const std::string &s);
ClockMode clockModeFromString(const std::string &s);
AmberMode amberModeFromString(const std::string &s);
RenderQuality renderQualityFromString(const std::string &s);
const char *renderQualityToString(RenderQuality q);

} // namespace lull
