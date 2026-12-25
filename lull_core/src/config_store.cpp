#include "lull/config_store.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

#ifndef _WIN32
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace lull {

namespace {

std::string trimCopy(const std::string &s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string lowerCopy(std::string s) {
    for (char &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string normalizeSoundPreset(const std::string &raw, bool allowAuto, bool allowNone) {
    static const std::unordered_map<std::string, std::string> kAliases = {
        {"rain", "window_rain"},
        {"cafe", "vinyl_jazz"},
        {"jazz", "vinyl_jazz"},
        {"fireplace", "hearth_alcove"},
        {"hearth", "hearth_alcove"},
        {"ocean", "deep_swell"},
        {"waves", "deep_swell"},
        {"abyss", "abyssal_tide"},
        {"forest", "orchard_dusk"},
        {"wind", "stratos_air"},
        {"snow", "snow_temple"},
        {"ink", "zen_ink"},
        {"clock", "horology"},
        {"space", "orbital_rings"},
        {"aurora", "aurora_choir"},
        {"off", "none"},
    };
    std::string k = lowerCopy(trimCopy(raw));
    if (k.empty()) return allowAuto ? "auto" : (allowNone ? "none" : "window_rain");
    if (auto it = kAliases.find(k); it != kAliases.end()) k = it->second;
    if (k == "auto" && allowAuto) return "auto";
    if (k == "none" && allowNone) return "none";
    return k;
}

std::string normalizeClockStyle(const std::string &raw) {
    static const std::unordered_map<std::string, std::string> kAliases = {
        {"signature", "auto"},
        {"split_tile", "modern"},
        {"nixie", "modern"},
        {"swiss", "modern"},
        {"chrono", "modern"},
        {"split", "modern"},
        {"mono", "modern"},
        {"ghost", "minimal"},
        {"horizon", "minimal"},
        {"aperture", "orbital"},
        {"monument", "editorial"},
    };
    std::string k = lowerCopy(trimCopy(raw));
    if (k.empty()) return "auto";
    if (auto it = kAliases.find(k); it != kAliases.end()) return it->second;
    if (k == "auto" || k == "editorial" || k == "modern" || k == "orbital" || k == "seal" || k == "minimal") {
        return k;
    }
    return "auto";
}

std::string normalizePacing(const std::string &raw) {
    std::string k = lowerCopy(trimCopy(raw));
    if (k == "eco" || k == "silent") return "silent";
    if (k == "native" || k == "ultra") return "ultra";
    return "whisper";
}

std::string normalizeRenderQuality(const std::string &raw) {
    std::string k = lowerCopy(trimCopy(raw));
    if (k == "native" || k == "crisp" || k == "ultra" || k == "auto") return k;
    return "auto";
}

std::string escapeTomlString(const std::string &s) {
    std::string out;
    out.reserve(s.size() + 2);
    out.push_back('"');
    for (char c : s) {
        if (c == '\\' || c == '"') {
            out.push_back('\\');
            out.push_back(c);
        } else if (c == '\n') {
            out += "\\n";
        } else if (c == '\r') {
            out += "\\r";
        } else if (c == '\t') {
            out += "\\t";
        } else {
            out.push_back(c);
        }
    }
    out.push_back('"');
    return out;
}

std::string formatTomlValue(const toml::Value &v) {
    if (v.isBool()) return v.asBool() ? "true" : "false";
    if (v.isInt()) return std::to_string(v.asInt());
    if (v.isDouble()) {
        double d = v.asDouble();
        if (!std::isfinite(d)) d = 0.0;
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(4) << d;
        std::string s = oss.str();
        while (s.size() > 2 && s.back() == '0' && s[s.size() - 2] != '.') s.pop_back();
        return s;
    }
    if (v.isString()) return escapeTomlString(v.asString());
    if (const auto *arr = v.asArray()) {
        std::string out = "[";
        for (size_t i = 0; i < arr->size(); ++i) {
            if (i > 0) out += ", ";
            out += formatTomlValue((*arr)[i]);
        }
        out += "]";
        return out;
    }
    return "\"\"";
}

class FileLockGuard {
public:
    explicit FileLockGuard(const fs::path &lockPath) {
        std::error_code ec;
        fs::create_directories(lockPath.parent_path(), ec);
#ifndef _WIN32
        m_fd = ::open(lockPath.c_str(), O_CREAT | O_RDWR, 0600);
        if (m_fd >= 0) {
            ::flock(m_fd, LOCK_EX);
        }
#endif
    }
    ~FileLockGuard() {
#ifndef _WIN32
        if (m_fd >= 0) {
            ::flock(m_fd, LOCK_UN);
            ::close(m_fd);
        }
#endif
    }
private:
#ifndef _WIN32
    int m_fd = -1;
#endif
};

} // namespace

std::string ConfigStore::defaultConfigDir() {
#if defined(_WIN32)
    if (const char *ap = std::getenv("APPDATA"); ap && *ap) {
        return (fs::path(ap) / "Lull").string();
    }
    if (const char *up = std::getenv("USERPROFILE"); up && *up) {
        return (fs::path(up) / "AppData" / "Roaming" / "Lull").string();
    }
    return "lull_config";
#elif defined(__APPLE__)
    if (const char *home = std::getenv("HOME"); home && *home) {
        return (fs::path(home) / "Library" / "Application Support" / "Lull").string();
    }
    return "/tmp/lull-" + std::to_string(static_cast<unsigned long>(::getuid())) + "/config";
#else
    if (const char *xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg) {
        return (fs::path(xdg) / "lull").string();
    }
    if (const char *home = std::getenv("HOME"); home && *home) {
        return (fs::path(home) / ".config" / "lull").string();
    }
    return "/tmp/lull-" + std::to_string(static_cast<unsigned long>(::getuid())) + "/config";
#endif
}

std::string ConfigStore::defaultCacheDir() {
#if defined(_WIN32)
    if (const char *lp = std::getenv("LOCALAPPDATA"); lp && *lp) {
        return (fs::path(lp) / "Lull" / "Cache").string();
    }
    return defaultConfigDir();
#elif defined(__APPLE__)
    if (const char *home = std::getenv("HOME"); home && *home) {
        return (fs::path(home) / "Library" / "Caches" / "Lull").string();
    }
    return "/tmp/lull-" + std::to_string(static_cast<unsigned long>(::getuid())) + "/cache";
#else
    if (const char *xdg = std::getenv("XDG_CACHE_HOME"); xdg && *xdg) {
        return (fs::path(xdg) / "lull").string();
    }
    if (const char *home = std::getenv("HOME"); home && *home) {
        return (fs::path(home) / ".cache" / "lull").string();
    }
    return "/tmp/lull-" + std::to_string(static_cast<unsigned long>(::getuid())) + "/cache";
#endif
}

std::string ConfigStore::defaultUserWorldsDir() {
#if defined(_WIN32)
    return (fs::path(defaultConfigDir()) / "worlds").string();
#elif defined(__APPLE__)
    return (fs::path(defaultConfigDir()) / "worlds").string();
#else
    if (const char *xdg = std::getenv("XDG_DATA_HOME"); xdg && *xdg) {
        return (fs::path(xdg) / "lull" / "worlds").string();
    }
    if (const char *home = std::getenv("HOME"); home && *home) {
        return (fs::path(home) / ".local" / "share" / "lull" / "worlds").string();
    }
    return "/tmp/lull-" + std::to_string(static_cast<unsigned long>(::getuid())) + "/worlds";
#endif
}

std::string ConfigStore::studioConfigPath(const std::string &configDirOverride) {
    const fs::path base = configDirOverride.empty() ? fs::path(defaultConfigDir()) : fs::path(configDirOverride);
    return (base / "studio.toml").string();
}

std::string ConfigStore::worldParamsPath(const std::string &configDirOverride) {
    const fs::path base = configDirOverride.empty() ? fs::path(defaultConfigDir()) : fs::path(configDirOverride);
    return (base / "world_params.toml").string();
}

bool ConfigStore::atomicWriteFile(const std::string &path, const std::string &content) {
    const fs::path target(path);
    std::error_code ec;
    fs::create_directories(target.parent_path(), ec);
    const fs::path tmp = target.parent_path() / (target.filename().string() + ".tmp." + std::to_string(
#ifndef _WIN32
        static_cast<long long>(::getpid())
#else
        0LL
#endif
    ));
    {
        std::ofstream ofs(tmp, std::ios::binary | std::ios::trunc);
        if (!ofs) return false;
        ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
        ofs.flush();
        if (!ofs.good()) return false;
    }
    fs::rename(tmp, target, ec);
    if (ec) {
        fs::remove(target, ec);
        ec.clear();
        fs::rename(tmp, target, ec);
        if (ec) {
            fs::remove(tmp, ec);
            return false;
        }
    }
    return true;
}

StudioSettings ConfigStore::tableToSettings(const toml::Table &raw, bool existingFile) {
    StudioSettings s;
    auto getBool = [&](const char *k, bool def) {
        const auto *v = toml::findKey(raw, k);
        return v ? v->asBool(def) : def;
    };
    auto getInt = [&](const char *k, int def, int lo, int hi) {
        const auto *v = toml::findKey(raw, k);
        return std::clamp(v ? static_cast<int>(v->asInt(def)) : def, lo, hi);
    };
    auto getDbl = [&](const char *k, double def, double lo, double hi) {
        const auto *v = toml::findKey(raw, k);
        return std::clamp(v ? v->asDouble(def) : def, lo, hi);
    };
    auto getStr = [&](const char *k, const std::string &def) {
        const auto *v = toml::findKey(raw, k);
        return v ? v->asString(def) : def;
    };

    const int rawVer = getInt("version", 3, 1, 10);
    s.version = 3;
    s.fps = getInt("fps", s.fps, 1, 1000);
    s.ecoFps = getInt("eco_fps", s.ecoFps, 1, 1000);
    s.minutes = getInt("minutes", s.minutes, 0, 1440);
    s.order = getStr("order", s.order);
    if (s.order != "random" && s.order != "sequential" && s.order != "day_arc") s.order = "random";
    s.world = getStr("world", s.world);
    s.clockStyle = normalizeClockStyle(getStr("clock_style", s.clockStyle));
    s.clock24h = getBool("clock_24h", s.clock24h);
    s.clockPos = getStr("clock_pos", s.clockPos);
    s.clockSubtle = getBool("clock_subtle", s.clockSubtle);

    const bool hasClockMode = toml::findKey(raw, "clock_mode") != nullptr;
    const bool rawShowClock = getBool("show_clock", true);
    std::string cm = hasClockMode ? getStr("clock_mode", "builtin") : (rawShowClock ? "builtin" : "off");
    if (cm != "builtin" && cm != "classic" && cm != "off") cm = "builtin";
    s.clockMode = cm;
    s.showClock = (cm != "off");

    s.showMedia = getBool("show_media", s.showMedia);
    s.mediaMode = getStr("media_mode", s.mediaMode);
    s.showWeather = getBool("show_weather", s.showWeather);
    s.soundEnabled = getBool("sound_enabled", s.soundEnabled);
    s.audioReactive = getBool("audio_reactive", s.audioReactive);
    s.soundPreset = normalizeSoundPreset(getStr("sound_preset", s.soundPreset), true, false);
    s.soundVolume = getDbl("sound_volume", s.soundVolume, 0.0, 1.0);
    s.soundLayer2 = normalizeSoundPreset(getStr("sound_layer2", s.soundLayer2), false, true);
    s.soundLayer2Volume = getDbl("sound_layer2_volume", s.soundLayer2Volume, 0.0, 1.0);
    s.bloom = getDbl("bloom", s.bloom, 0.0, 4.0);
    s.audioGain = getDbl("audio_gain", s.audioGain, 0.0, 4.0);
    s.multiMonitor = getStr("multi_monitor", s.multiMonitor);
    if (s.multiMonitor == "primary") s.multiMonitor = "primary_only";
    s.pacing = normalizePacing(getStr("pacing", s.pacing));
    s.renderQuality = normalizeRenderQuality(getStr("render_quality", s.renderQuality));
    s.weatherEnabled = getBool("weather_enabled", s.weatherEnabled);
    s.timeOfDay = getStr("time_of_day", s.timeOfDay);
    if (s.timeOfDay != "auto" && s.timeOfDay != "morning" && s.timeOfDay != "day" &&
        s.timeOfDay != "sunset" && s.timeOfDay != "night") {
        s.timeOfDay = "auto";
    }
    s.weatherCity = getStr("weather_city", s.weatherCity);
    s.lat = getDbl("lat", s.lat, -90.0, 90.0);
    s.lon = getDbl("lon", s.lon, -180.0, 180.0);
    s.sleepHandoffMinutes = getInt("sleep_handoff_minutes", s.sleepHandoffMinutes, 0, 1440);

    if (const auto *favV = toml::findKey(raw, "favorites")) {
        if (const auto *arr = favV->asArray()) {
            for (const auto &it : *arr) {
                std::string f = it.asString();
                if (!f.empty()) s.favorites.push_back(std::move(f));
            }
        }
    }

    s.amberMode = getStr("amber_mode", s.amberMode);
    if (s.amberMode != "off" && s.amberMode != "auto" && s.amberMode != "on") s.amberMode = "auto";
    s.vinylMood = getBool("vinyl_mood", s.vinylMood);
    s.touchCanvas = getBool("touch_canvas", s.touchCanvas);
    s.dayArc = getBool("day_arc", s.dayArc);
    s.playlist = getStr("playlist", s.playlist);
    s.pairWorld = getStr("pair_world", s.pairWorld);
    s.quietRpmCeiling = getInt("quiet_rpm_ceiling", s.quietRpmCeiling, 0, 10000);
    s.batteryAutoEco = getBool("battery_auto_eco", s.batteryAutoEco);
    s.terrariumMemory = getBool("terrarium_memory", s.terrariumMemory);
    s.ambilightEnabled = getBool("ambilight_enabled", s.ambilightEnabled);
    s.roomLightAuto = getBool("room_light_auto", s.roomLightAuto);
    s.uiClicks = getBool("ui_clicks", s.uiClicks);
    s.alwaysShowDock = getBool("always_show_dock", s.alwaysShowDock);
    s.hideRestingHandle = getBool("hide_resting_handle", s.hideRestingHandle);
    s.reducedTransparency = getBool("reduced_transparency", s.reducedTransparency);
    s.reducedMotion = getBool("reduced_motion", s.reducedMotion);
    s.checkUpdates = getBool("check_updates", s.checkUpdates);
    s.pairLumaBal = getDbl("pair_luma_bal", s.pairLumaBal, 0.0, 2.0);
    s.onboardingCompleted = toml::findKey(raw, "onboarding_completed")
                                ? getBool("onboarding_completed", true)
                                : existingFile;
    s.windowX = getInt("window_x", s.windowX, -32768, 32767);
    s.windowY = getInt("window_y", s.windowY, -32768, 32767);
    s.windowW = getInt("window_w", s.windowW, 320, 16384);
    s.windowH = getInt("window_h", s.windowH, 240, 16384);
    s.windowMaximized = getBool("window_maximized", s.windowMaximized);
    s.windowFullscreen = getBool("window_fullscreen", s.windowFullscreen);

    if (rawVer == 2) {
        s.clockStyle = "auto";
        s.soundPreset = "auto";
    }
    return s;
}

toml::Table ConfigStore::settingsToTable(const StudioSettings &s) {
    toml::Table t;
    auto putB = [&](const char *k, bool v) { t[k] = toml::Value{v}; };
    auto putI = [&](const char *k, int64_t v) { t[k] = toml::Value{v}; };
    auto putD = [&](const char *k, double v) { t[k] = toml::Value{v}; };
    auto putS = [&](const char *k, const std::string &v) { t[k] = toml::Value{v}; };

    putI("version", 3);
    putI("fps", s.fps);
    putI("eco_fps", s.ecoFps);
    putI("minutes", s.minutes);
    putS("order", s.order);
    putS("world", s.world);
    putS("clock_style", s.clockStyle);
    putB("clock_24h", s.clock24h);
    putS("clock_pos", s.clockPos);
    putB("clock_subtle", s.clockSubtle);
    putS("clock_mode", s.clockMode);
    putB("show_clock", s.showClock);
    putB("show_media", s.showMedia);
    putS("media_mode", s.mediaMode);
    putB("show_weather", s.showWeather);
    putB("sound_enabled", s.soundEnabled);
    putB("audio_reactive", s.audioReactive);
    putS("sound_preset", s.soundPreset);
    putD("sound_volume", s.soundVolume);
    putS("sound_layer2", s.soundLayer2);
    putD("sound_layer2_volume", s.soundLayer2Volume);
    putD("bloom", s.bloom);
    putD("audio_gain", s.audioGain);
    putS("multi_monitor", s.multiMonitor);
    putS("pacing", s.pacing);
    putS("render_quality", s.renderQuality);
    putB("weather_enabled", s.weatherEnabled);
    putS("time_of_day", s.timeOfDay);
    putS("weather_city", s.weatherCity);
    putD("lat", s.lat);
    putD("lon", s.lon);
    putI("sleep_handoff_minutes", s.sleepHandoffMinutes);
    toml::Array favArr;
    for (const auto &f : s.favorites) favArr.push_back(toml::Value{f});
    t["favorites"] = toml::Value{std::move(favArr)};
    putS("amber_mode", s.amberMode);
    putB("vinyl_mood", s.vinylMood);
    putB("touch_canvas", s.touchCanvas);
    putB("day_arc", s.dayArc);
    putS("playlist", s.playlist);
    putS("pair_world", s.pairWorld);
    putI("quiet_rpm_ceiling", s.quietRpmCeiling);
    putB("battery_auto_eco", s.batteryAutoEco);
    putB("terrarium_memory", s.terrariumMemory);
    putB("ambilight_enabled", s.ambilightEnabled);
    putB("room_light_auto", s.roomLightAuto);
    putB("ui_clicks", s.uiClicks);
    putB("always_show_dock", s.alwaysShowDock);
    putB("hide_resting_handle", s.hideRestingHandle);
    putB("reduced_transparency", s.reducedTransparency);
    putB("reduced_motion", s.reducedMotion);
    putB("check_updates", s.checkUpdates);
    putD("pair_luma_bal", s.pairLumaBal);
    putB("onboarding_completed", s.onboardingCompleted);
    putI("window_x", s.windowX);
    putI("window_y", s.windowY);
    putI("window_w", s.windowW);
    putI("window_h", s.windowH);
    putB("window_maximized", s.windowMaximized);
    putB("window_fullscreen", s.windowFullscreen);
    return t;
}

StudioSettings ConfigStore::loadStudioSettings(const std::string &configDirOverride) {
    const std::string path = studioConfigPath(configDirOverride);
    const fs::path lockPath = fs::path(path).parent_path() / ".studio.toml.lock";
    FileLockGuard lk(lockPath);

    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) {
        return StudioSettings{};
    }
    auto parsed = toml::parseFile(path);
    if (!parsed.ok) return StudioSettings{};
    return tableToSettings(parsed.root, true);
}

bool ConfigStore::saveStudioUpdates(const toml::Table &updates, const std::string &configDirOverride) {
    const std::string path = studioConfigPath(configDirOverride);
    const fs::path lockPath = fs::path(path).parent_path() / ".studio.toml.lock";
    FileLockGuard lk(lockPath);

    toml::Table merged;
    std::vector<std::string> preservedTopLines;
    std::string preservedSections;

    std::error_code ec;
    const bool existed = fs::is_regular_file(path, ec);
    if (existed) {
        auto parsed = toml::parseFile(path);
        if (parsed.ok) merged = parsed.root;

        std::ifstream ifs(path);
        std::string line;
        bool inSection = false;
        while (std::getline(ifs, line)) {
            const std::string t = trimCopy(line);
            if (!inSection && !t.empty() && t.front() == '[') {
                inSection = true;
            }
            if (inSection) {
                preservedSections += line + "\n";
            } else if (t.empty() || t.front() == '#') {
                preservedTopLines.push_back(line);
            } else {
                const auto eq = t.find('=');
                if (eq != std::string::npos) {
                    const std::string key = trimCopy(t.substr(0, eq));
                    // We'll emit known keys canonically below; keep unknown top-level lines
                    static const toml::Table kKnown = settingsToTable(StudioSettings{});
                    if (kKnown.find(key) == kKnown.end()) {
                        preservedTopLines.push_back(line);
                    }
                }
            }
        }
    }

    for (const auto &[k, v] : updates) {
        merged[k] = v;
    }

    StudioSettings norm = tableToSettings(merged, existed || !updates.empty());
    toml::Table canonical = settingsToTable(norm);

    static const std::vector<std::string> kOrder = {
        "version", "fps", "eco_fps", "minutes", "order", "world",
        "clock_style", "clock_24h", "clock_pos", "clock_subtle", "clock_mode", "show_clock",
        "show_media", "media_mode", "show_weather",
        "sound_enabled", "audio_reactive", "sound_preset", "sound_volume", "sound_layer2", "sound_layer2_volume",
        "bloom", "audio_gain", "multi_monitor", "pacing", "render_quality",
        "weather_enabled", "weather_city", "lat", "lon", "sleep_handoff_minutes",
        "favorites", "amber_mode", "vinyl_mood", "touch_canvas", "day_arc", "playlist", "pair_world",
        "quiet_rpm_ceiling", "battery_auto_eco", "terrarium_memory", "ambilight_enabled",
        "room_light_auto", "ui_clicks", "always_show_dock", "hide_resting_handle",
        "reduced_transparency", "reduced_motion", "check_updates", "pair_luma_bal",
        "onboarding_completed", "window_x", "window_y", "window_w", "window_h",
        "window_maximized", "window_fullscreen"
    };

    std::ostringstream out;
    for (const auto &k : kOrder) {
        if (auto it = canonical.find(k); it != canonical.end()) {
            out << k << " = " << formatTomlValue(it->second) << "\n";
        }
    }
    for (const auto &ln : preservedTopLines) {
        if (!trimCopy(ln).empty()) out << ln << "\n";
    }
    if (!preservedSections.empty()) {
        out << "\n" << preservedSections;
    }
    return atomicWriteFile(path, out.str());
}

bool ConfigStore::saveStudioSettings(const StudioSettings &settings, const std::string &configDirOverride) {
    return saveStudioUpdates(settingsToTable(settings), configDirOverride);
}

StudioSettings ConfigStore::resetStudioSettings(const std::string &configDirOverride) {
    StudioSettings defaults;
    defaults.onboardingCompleted = true;
    saveStudioSettings(defaults, configDirOverride);
    std::error_code ec;
    fs::remove(worldParamsPath(configDirOverride), ec);
    return defaults;
}

WorldParamsMap ConfigStore::loadWorldParams(const std::string &configDirOverride) {
    WorldParamsMap out;
    const std::string path = worldParamsPath(configDirOverride);
    std::ifstream ifs(path);
    if (!ifs) return out;

    std::string cur;
    std::string line;
    while (std::getline(ifs, line)) {
        const std::string t = trimCopy(line);
        if (t.empty() || t.front() == '#') continue;
        if (t.front() == '[' && t.back() == ']') {
            cur = trimCopy(t.substr(1, t.size() - 2));
            out[cur];
        } else if (!cur.empty()) {
            const auto eq = t.find('=');
            if (eq == std::string::npos) continue;
            const std::string k = trimCopy(t.substr(0, eq));
            const std::string v = trimCopy(t.substr(eq + 1));
            try {
                out[cur][k] = std::stod(v);
            } catch (...) {
            }
        }
    }
    return out;
}

bool ConfigStore::saveWorldParams(const WorldParamsMap &params, const std::string &configDirOverride) {
    std::ostringstream out;
    for (const auto &[wid, kv] : params) {
        if (kv.empty()) continue;
        out << "[" << wid << "]\n";
        for (const auto &[k, v] : kv) {
            out << k << " = " << std::fixed << std::setprecision(4) << v << "\n";
        }
    }
    return atomicWriteFile(worldParamsPath(configDirOverride), out.str());
}

} // namespace lull
