#pragma once

#include "lull/toml.hpp"

#include <map>
#include <string>
#include <vector>

namespace lull {

struct StudioSettings {
    int version = 3;
    int fps = 60;
    int ecoFps = 30;
    int minutes = 10;
    std::string order = "random";
    std::string world;
    std::string clockStyle = "auto";
    bool clock24h = false;
    std::string clockPos = "auto";
    bool clockSubtle = false;
    std::string clockMode = "builtin";
    bool showClock = true;
    bool showMedia = true;
    std::string mediaMode = "playing";
    bool showWeather = false;
    bool soundEnabled = false;
    bool audioReactive = false;
    std::string soundPreset = "auto";
    double soundVolume = 0.45;
    std::string soundLayer2 = "none";
    double soundLayer2Volume = 0.35;
    double bloom = 1.0;
    double audioGain = 1.0;
    std::string multiMonitor = "mirror";
    std::string pacing = "whisper";
    std::string renderQuality = "auto";
    bool weatherEnabled = false;
    std::string timeOfDay = "auto";
    std::string weatherCity;
    double lat = 0.0;
    double lon = 0.0;
    int sleepHandoffMinutes = 0;
    std::vector<std::string> favorites;
    std::string amberMode = "auto";
    bool vinylMood = true;
    bool touchCanvas = true;
    bool dayArc = false;
    std::string playlist = "all";
    std::string pairWorld;
    int quietRpmCeiling = 0;
    bool batteryAutoEco = true;
    bool terrariumMemory = true;
    bool ambilightEnabled = false;
    bool roomLightAuto = true;
    bool uiClicks = false;
    bool alwaysShowDock = false;
    bool hideRestingHandle = false;
    bool reducedTransparency = false;
    bool reducedMotion = false;
    bool checkUpdates = true;
    double pairLumaBal = 1.0;
    bool onboardingCompleted = false;
    int windowX = -1;
    int windowY = -1;
    int windowW = 1280;
    int windowH = 720;
    bool windowMaximized = false;
    bool windowFullscreen = false;
};

using WorldParamsMap = std::map<std::string, std::map<std::string, double>>;

class ConfigStore {
public:
    static std::string defaultConfigDir();
    static std::string defaultCacheDir();
    static std::string defaultUserWorldsDir();
    static std::string studioConfigPath(const std::string &configDirOverride = {});
    static std::string worldParamsPath(const std::string &configDirOverride = {});

    static StudioSettings loadStudioSettings(const std::string &configDirOverride = {});
    static bool saveStudioSettings(const StudioSettings &settings,
                                   const std::string &configDirOverride = {});
    static bool saveStudioUpdates(const toml::Table &updates,
                                  const std::string &configDirOverride = {});
    static StudioSettings resetStudioSettings(const std::string &configDirOverride = {});

    static WorldParamsMap loadWorldParams(const std::string &configDirOverride = {});
    static bool saveWorldParams(const WorldParamsMap &params,
                                const std::string &configDirOverride = {});

    static toml::Table settingsToTable(const StudioSettings &s);
    static StudioSettings tableToSettings(const toml::Table &raw, bool existingFile);
    static bool atomicWriteFile(const std::string &path, const std::string &content);
};

} // namespace lull
