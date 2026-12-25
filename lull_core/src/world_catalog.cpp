#include "lull/world_catalog.hpp"
#include "lull/config_store.hpp"
#include "lull/toml.hpp"

#include <algorithm>
#include <filesystem>

namespace fs = std::filesystem;

namespace lull {

const char *clockZoneToString(ClockZone z) {
    switch (z) {
        case ClockZone::TopLeft: return "top_left";
        case ClockZone::TopRight: return "top_right";
        case ClockZone::BottomLeft: return "bottom_left";
        case ClockZone::BottomRight: return "bottom_right";
        case ClockZone::CenterTop: return "center_top";
        case ClockZone::Diegetic: return "diegetic";
    }
    return "top_left";
}

ClockZone clockZoneFromString(const std::string &s) {
    if (s == "top_right") return ClockZone::TopRight;
    if (s == "bottom_left") return ClockZone::BottomLeft;
    if (s == "bottom_right") return ClockZone::BottomRight;
    if (s == "center_top") return ClockZone::CenterTop;
    if (s == "diegetic") return ClockZone::Diegetic;
    return ClockZone::TopLeft;
}

ClockMode clockModeFromString(const std::string &s) {
    if (s == "off") return ClockMode::Off;
    if (s == "classic") return ClockMode::Classic;
    return ClockMode::Builtin;
}

AmberMode amberModeFromString(const std::string &s) {
    if (s == "off") return AmberMode::Off;
    if (s == "on") return AmberMode::On;
    return AmberMode::Auto;
}

RenderQuality renderQualityFromString(const std::string &s) {
    if (s == "native") return RenderQuality::Native;
    if (s == "crisp") return RenderQuality::Crisp;
    if (s == "ultra") return RenderQuality::Ultra;
    return RenderQuality::Auto;
}

const char *renderQualityToString(RenderQuality q) {
    switch (q) {
        case RenderQuality::Native: return "native";
        case RenderQuality::Crisp: return "crisp";
        case RenderQuality::Ultra: return "ultra";
        case RenderQuality::Auto: return "auto";
    }
    return "auto";
}

namespace {

PassKind passKindFromString(const std::string &s) {
    if (s == "compute_agents") return PassKind::ComputeAgents;
    if (s == "compute_image") return PassKind::ComputeImage;
    return PassKind::FragPingPong;
}

std::string strOr(const toml::Table &t, const std::string &k, const std::string &def = {}) {
    if (const auto *v = toml::findKey(t, k)) return v->asString(def);
    return def;
}

float fltOr(const toml::Table &t, const std::string &k, float def) {
    if (const auto *v = toml::findKey(t, k)) return v->asFloat(def);
    return def;
}

int intOr(const toml::Table &t, const std::string &k, int def) {
    if (const auto *v = toml::findKey(t, k)) return static_cast<int>(v->asInt(def));
    return def;
}

bool boolOr(const toml::Table &t, const std::string &k, bool def) {
    if (const auto *v = toml::findKey(t, k)) return v->asBool(def);
    return def;
}

bool parseWorldManifest(const fs::path &worldDir, WorldManifest &out, std::string *errorOut) {
    const fs::path manifestPath = worldDir / "world.toml";
    auto parsed = toml::parseFile(manifestPath.string());
    if (!parsed.ok) {
        if (errorOut) *errorOut = parsed.error;
        return false;
    }
    const toml::Table &root = parsed.root;
    out = WorldManifest{};
    out.id = worldDir.filename().string();
    out.dirPath = worldDir.string();
    out.hidden = !out.id.empty() && out.id.front() == '_';
    out.name = strOr(root, "name", out.id);
    out.subtitle = strOr(root, "subtitle");
    out.category = strOr(root, "category", "Ambient");
    out.tags = strOr(root, "tags");
    out.soundPreset = strOr(root, "sound", "window_rain");
    out.mainShader = strOr(root, "main_shader", "main.frag");
    out.clockZoneStr = strOr(root, "clock_zone", "top_left");
    out.clockZone = clockZoneFromString(out.clockZoneStr);
    out.clockStyle = strOr(root, "clock_style", "auto");
    out.clockPos = strOr(root, "clock_pos", "auto");

    out.exposure = fltOr(root, "exposure", 1.0f);
    out.bloomThreshold = fltOr(root, "bloom_threshold", 0.78f);
    out.bloomIntensity = fltOr(root, "bloom_intensity", 0.28f);
    out.vignette = fltOr(root, "vignette", 0.16f);
    out.grain = fltOr(root, "grain", 0.005f);
    out.renderScale = std::clamp(fltOr(root, "render_scale", 1.0f), 0.25f, 1.0f);

    out.audioReactive = boolOr(root, "audio_reactive", false);
    out.solarReactive = boolOr(root, "solar_reactive", false);

    out.agentCount = intOr(root, "agent_count", 0);
    out.agentStride = std::max(1, intOr(root, "agent_stride", 4));
    out.initCompute = strOr(root, "init_compute");

    if (const auto *platesVal = toml::findKey(root, "plates")) {
        if (const auto *pt = platesVal->asTable()) {
            out.plates.albedo = strOr(*pt, "albedo");
            out.plates.normal = strOr(*pt, "normal");
            out.plates.depth = strOr(*pt, "depth");
            out.plates.emissive = strOr(*pt, "emissive");
        }
    }

    if (const auto *passesVal = toml::findKey(root, "pass")) {
        if (const auto *arr = passesVal->asArray()) {
            for (const auto &pv : *arr) {
                if (out.passes.size() >= static_cast<size_t>(kMaxPasses)) break;
                const auto *pt = pv.asTable();
                if (!pt) continue;
                PassSpec spec;
                spec.kind = passKindFromString(strOr(*pt, "kind", "frag_pingpong"));
                spec.shader = strOr(*pt, "shader");
                spec.targetSlot = std::clamp(intOr(*pt, "target", 0), 0, kMaxPasses - 1);
                spec.scale = std::clamp(fltOr(*pt, "scale", 1.0f), 0.03125f, 1.0f);
                spec.iterations = std::clamp(intOr(*pt, "iterations", 1), 1, 64);
                spec.workgroupX = std::max(1, intOr(*pt, "workgroup_x",
                    spec.kind == PassKind::ComputeAgents ? 256 : 16));
                spec.workgroupY = std::max(1, intOr(*pt, "workgroup_y",
                    spec.kind == PassKind::ComputeAgents ? 1 : 16));
                if (!spec.shader.empty()) out.passes.push_back(std::move(spec));
            }
        }
    }

    if (const auto *paramsVal = toml::findKey(root, "param")) {
        if (const auto *arr = paramsVal->asArray()) {
            for (const auto &pv : *arr) {
                if (out.params.size() >= static_cast<size_t>(kMaxParams)) break;
                const auto *pt = pv.asTable();
                if (!pt) continue;
                ParamSpec spec;
                spec.name = strOr(*pt, "name");
                spec.label = strOr(*pt, "label", spec.name);
                spec.minVal = fltOr(*pt, "min", 0.0f);
                spec.maxVal = fltOr(*pt, "max", 1.0f);
                spec.defaultVal = std::clamp(fltOr(*pt, "default", 0.5f), spec.minVal, spec.maxVal);
                spec.value = spec.defaultVal;
                if (!spec.name.empty()) out.params.push_back(std::move(spec));
            }
        }
    }

    return true;
}

} // namespace

bool WorldCatalog::loadFromDirectory(const std::string &worldsDir,
                                     std::string *errorOut,
                                     bool includeUserWorlds) {
    m_worlds.clear();
    std::error_code ec;
    if (!fs::is_directory(worldsDir, ec)) {
        if (errorOut) *errorOut = "Worlds directory does not exist: " + worldsDir;
        return false;
    }

    std::vector<fs::path> dirs;
    for (const auto &entry : fs::directory_iterator(worldsDir, ec)) {
        if (!entry.is_directory(ec)) continue;
        if (fs::is_regular_file(entry.path() / "world.toml", ec)) {
            dirs.push_back(entry.path());
        }
    }
    std::sort(dirs.begin(), dirs.end());

    for (const auto &dir : dirs) {
        WorldManifest wm;
        std::string err;
        if (parseWorldManifest(dir, wm, &err)) {
            m_worlds.push_back(std::move(wm));
        } else if (errorOut && errorOut->empty()) {
            *errorOut = err;
        }
    }

    if (includeUserWorlds) {
        const std::string userDir = ConfigStore::defaultUserWorldsDir();
        if (!userDir.empty() && userDir != worldsDir) {
            loadAdditionalDirectory(userDir, true);
        }
    }

    return !m_worlds.empty();
}

bool WorldCatalog::loadAdditionalDirectory(const std::string &worldsDir, bool markCustom) {
    std::error_code ec;
    if (!fs::is_directory(worldsDir, ec)) return false;

    std::vector<fs::path> dirs;
    for (const auto &entry : fs::directory_iterator(worldsDir, ec)) {
        if (!entry.is_directory(ec)) continue;
        if (fs::is_regular_file(entry.path() / "world.toml", ec)) {
            dirs.push_back(entry.path());
        }
    }
    std::sort(dirs.begin(), dirs.end());

    bool addedAny = false;
    for (const auto &dir : dirs) {
        WorldManifest wm;
        if (parseWorldManifest(dir, wm, nullptr)) {
            if (findById(wm.id) != nullptr) continue;
            wm.isCustom = markCustom;
            m_worlds.push_back(std::move(wm));
            addedAny = true;
        }
    }
    return addedAny;
}

const WorldManifest *WorldCatalog::findById(const std::string &id) const {
    for (const auto &w : m_worlds) {
        if (w.id == id) return &w;
    }
    return nullptr;
}

WorldManifest *WorldCatalog::findById(const std::string &id) {
    for (auto &w : m_worlds) {
        if (w.id == id) return &w;
    }
    return nullptr;
}

int WorldCatalog::indexOf(const std::string &id) const {
    for (size_t i = 0; i < m_worlds.size(); ++i) {
        if (m_worlds[i].id == id) return static_cast<int>(i);
    }
    return -1;
}

std::string WorldCatalog::resolvePlatePath(const WorldManifest &world,
                                           const std::string &fileName,
                                           const std::string &cacheDir) {
    if (fileName.empty()) return {};
    std::error_code ec;
    if (!cacheDir.empty()) {
        fs::path cached = fs::path(cacheDir) / "plates" / world.id / fileName;
        if (fs::is_regular_file(cached, ec)) return cached.string();
    }
    fs::path local = fs::path(world.dirPath) / fileName;
    if (fs::is_regular_file(local, ec)) return local.string();
    return {};
}

} // namespace lull
