#include "lull/audio_engine.hpp"
#include "lull/config_store.hpp"
#include "lull/rhi_shader_cache.hpp"
#include "lull/shader_preprocessor.hpp"
#include "lull/simulation_clock.hpp"
#include "lull/world_catalog.hpp"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

std::string readTextFile(const fs::path &p) {
    std::ifstream f(p);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

} // namespace

int main(int argc, char **argv) {
    const fs::path repoRoot = (argc > 1) ? fs::path(argv[1]) : fs::current_path();
    const fs::path worldsDir = repoRoot / "worlds";
    const fs::path shadersDir = repoRoot / "lull_rhi" / "shaders";

    lull::WorldCatalog catalog;
    std::string err;
    if (!catalog.loadFromDirectory(worldsDir.string(), &err)) {
        std::fprintf(stderr, "FAIL: WorldCatalog::loadFromDirectory: %s\n", err.c_str());
        return 1;
    }

    int visibleCount = 0;
    for (const auto &w : catalog.worlds()) {
        if (!w.hidden) ++visibleCount;
    }
    if (visibleCount < 26) {
        std::fprintf(stderr, "FAIL: expected >= 26 visible worlds, got %d\n", visibleCount);
        return 1;
    }
    const auto *phosphor = catalog.findById("phosphor");
    if (!phosphor || phosphor->params.size() != 4) {
        std::fprintf(stderr, "FAIL: expected phosphor world with 4 params in catalog\n");
        return 1;
    }
    std::printf("OK: Loaded %zu worlds (%d visible)\n", catalog.worlds().size(), visibleCount);

    // Test SimulationClock & GlobalsUniform layout
    lull::SimulationClock clock;
    clock.setLocation(35.68, 139.69);
    clock.setPointer(0.25f, 0.75f);
    clock.triggerTouch(0.5f, 0.5f, 0.9f, true);
    lull::LookSettings look;
    lull::SceneTuning tuning;
    lull::AudioSnapshot audio;
    lull::LiveExternalState live;
    clock.step(0.016, catalog.worlds().front(), look, tuning, audio, live, false);
    if (clock.globals().clockMeta[0] < 0.5f) {
        std::fprintf(stderr, "FAIL: expected builtin clock mode active\n");
        return 1;
    }

    // Test ConfigStore TOML round-trip, v2 migration, alias normalization, and world_params.toml
    {
        QTemporaryDir cfgDir;
        const std::string dir = cfgDir.path().toStdString();
        lull::toml::Table v2;
        v2["version"] = lull::toml::Value{int64_t(2)};
        v2["clock_style"] = lull::toml::Value{std::string("nixie")};
        v2["sound_preset"] = lull::toml::Value{std::string("rain")};
        v2["show_clock"] = lull::toml::Value{false};
        v2["render_quality"] = lull::toml::Value{std::string("ultra")};
        v2["world"] = lull::toml::Value{std::string("yukimi")};
        if (!lull::ConfigStore::saveStudioUpdates(v2, dir)) {
            std::fprintf(stderr, "FAIL: ConfigStore::saveStudioUpdates failed\n");
            return 1;
        }
        const auto loaded = lull::ConfigStore::loadStudioSettings(dir);
        if (loaded.version != 3 || loaded.world != "yukimi" || loaded.clockMode != "off" ||
            loaded.showClock || loaded.renderQuality != "ultra" || loaded.clockStyle != "auto") {
            std::fprintf(stderr, "FAIL: ConfigStore migration/round-trip mismatch\n");
            return 1;
        }

        lull::WorldParamsMap wp;
        wp["rainroom"]["density"] = 0.75;
        if (!lull::ConfigStore::saveWorldParams(wp, dir)) {
            std::fprintf(stderr, "FAIL: ConfigStore::saveWorldParams failed\n");
            return 1;
        }
        const auto wpLoaded = lull::ConfigStore::loadWorldParams(dir);
        if (wpLoaded.at("rainroom").at("density") < 0.74 || wpLoaded.at("rainroom").at("density") > 0.76) {
            std::fprintf(stderr, "FAIL: world_params round-trip mismatch\n");
            return 1;
        }

        // Test lock-free AudioEngine configure + SoundFont musical rendering without playback device
        lull::AudioEngine silentAudio(false);
        const fs::path sfPath = repoRoot / "data" / "lull_instruments.sf2";
        silentAudio.setSoundFontPath(sfPath.string());
        if (!silentAudio.hasSoundFont()) {
            std::fprintf(stderr, "FAIL: AudioEngine failed to load SoundFont %s\n", sfPath.string().c_str());
            return 1;
        }
        lull::AudioSettings as;
        as.enabled = true;
        as.captureReactive = true;
        silentAudio.configure(as, "window_rain");
        const auto snap = silentAudio.snapshot();
        if (snap.energy < 0.0f) {
            std::fprintf(stderr, "FAIL: AudioEngine snapshot invalid\n");
            return 1;
        }

        // Verify musical offline rendering across core instrument archetypes
        const char *presetsToCheck[] = {"orchard_dusk", "window_rain", "vinyl_jazz", "zen_ink", "deep_swell", "reef_flow"};
        const bool exportWavs = (argc > 2 && std::string(argv[2]) == "--export-wavs" && argc > 3);
        const fs::path wavDir = exportWavs ? fs::path(argv[3]) : fs::path();
        if (exportWavs) fs::create_directories(wavDir);

        for (const char *pid : presetsToCheck) {
            std::vector<float> buf;
            const float dur = exportWavs ? 12.0f : 1.5f;
            if (!silentAudio.renderOfflineSamples(pid, dur, buf) || buf.empty()) {
                std::fprintf(stderr, "FAIL: offline render failed for preset %s\n", pid);
                return 1;
            }
            double sumSq = 0.0;
            float peak = 0.0f;
            for (float s : buf) {
                sumSq += static_cast<double>(s) * static_cast<double>(s);
                peak = std::max(peak, std::abs(s));
            }
            const double rms = std::sqrt(sumSq / static_cast<double>(buf.size()));
            if (rms < 0.005 || peak > 1.001f) {
                std::fprintf(stderr, "FAIL: preset %s abnormal audio levels (rms=%.4f peak=%.4f)\n", pid, rms, peak);
                return 1;
            }
            if (exportWavs) {
                const fs::path wp = wavDir / (std::string(pid) + ".wav");
                std::ofstream wf(wp, std::ios::binary);
                const uint32_t numSamples = static_cast<uint32_t>(buf.size());
                const uint32_t dataBytes = numSamples * 2;
                const uint32_t riffSize = 36 + dataBytes;
                auto w16 = [&](uint16_t v) { wf.write(reinterpret_cast<const char *>(&v), 2); };
                auto w32 = [&](uint32_t v) { wf.write(reinterpret_cast<const char *>(&v), 4); };
                wf.write("RIFF", 4); w32(riffSize); wf.write("WAVE", 4);
                wf.write("fmt ", 4); w32(16); w16(1); w16(2); w32(48000); w32(48000 * 4); w16(4); w16(16);
                wf.write("data", 4); w32(dataBytes);
                for (float s : buf) {
                    const int16_t pcm = static_cast<int16_t>(std::clamp(s, -1.0f, 1.0f) * 32767.0f);
                    wf.write(reinterpret_cast<const char *>(&pcm), 2);
                }
                std::printf("WAV: %s (rms=%.3f peak=%.3f)\n", wp.string().c_str(), rms, peak);
            }
        }
        std::printf("OK: ConfigStore TOML + TinySoundFont Musical Composer (6 archetypes) checks passed\n");
    }

    // Bake ALL standalone RHI shaders + ALL 24 worlds (main + passes + compute) across SPIR-V, GLSL, HLSL, MSL!
    QTemporaryDir tmpCache;
    lull::RhiShaderCache cache(tmpCache.path());
    const std::string commonPrelude = readTextFile(shadersDir / "common_rhi.glsl");
    if (commonPrelude.empty()) {
        std::fprintf(stderr, "FAIL: missing common_rhi.glsl\n");
        return 1;
    }

    struct StandaloneSpec {
        const char *file;
        QShader::Stage stage;
    };
    const StandaloneSpec standalone[] = {
        {"fullscreen.vert", QShader::VertexStage},
        {"fullscreen_flipy.vert", QShader::VertexStage},
        {"kawase_down.frag", QShader::FragmentStage},
        {"kawase_up.frag", QShader::FragmentStage},
        {"composite_rhi.frag", QShader::FragmentStage},
        {"copy_rhi.frag", QShader::FragmentStage},
    };

    int bakedCount = 0;
    int failCount = 0;

    auto validateOpenGlCompatibility = [&](const char *label, const QShader &sh, QShader::Stage stage) -> bool {
        const QShaderDescription desc = sh.description();
        for (const auto &img : desc.storageImages()) {
            if (img.binding >= 8) {
                std::fprintf(stderr, "FAIL OpenGL compat %s: storageImage '%s' binding=%d exceeds GL_MAX_IMAGE_UNITS minimum (8)\n",
                             label, img.name.constData(), img.binding);
                return false;
            }
        }
        for (const auto &ssbo : desc.storageBlocks()) {
            if (ssbo.binding >= 8) {
                std::fprintf(stderr, "FAIL OpenGL compat %s: storageBlock '%s' binding=%d exceeds GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS minimum (8)\n",
                             label, ssbo.blockName.constData(), ssbo.binding);
                return false;
            }
        }
        for (const auto &samp : desc.combinedImageSamplers()) {
            if (samp.binding >= 16) {
                std::fprintf(stderr, "FAIL OpenGL compat %s: sampler '%s' binding=%d exceeds GL_MAX_TEXTURE_IMAGE_UNITS minimum (16)\n",
                             label, samp.name.constData(), samp.binding);
                return false;
            }
        }
        if (stage == QShader::FragmentStage) {
            const QByteArray glsl330 = sh.shader(QShaderKey(QShader::GlslShader, QShaderVersion(330))).shader();
            if (glsl330.isEmpty()) {
                std::fprintf(stderr, "FAIL OpenGL compat %s: missing GLSL 330 fragment variant\n", label);
                return false;
            }
            for (const char *forbidden : {"packHalf2x16", "unpackHalf2x16", "packUnorm4x8", "unpackUnorm4x8",
                                          "packSnorm4x8", "unpackSnorm4x8", "bitfieldExtract", "bitfieldInsert",
                                          "imageLoad", "imageStore", "atomicAdd"}) {
                if (glsl330.contains(forbidden)) {
                    std::fprintf(stderr, "FAIL OpenGL compat %s: GLSL 330 fragment shader uses GLSL 400+/420+ builtin '%s'\n",
                                 label, forbidden);
                    return false;
                }
            }
        }
        return true;
    };

    for (const auto &s : standalone) {
        QString qerr;
        QShader sh = cache.loadStandaloneFile(
            QString::fromStdString((shadersDir / s.file).string()),
            s.stage, &qerr, true);
        if (!sh.isValid() || !validateOpenGlCompatibility(s.file, sh, s.stage)) {
            if (!sh.isValid()) std::fprintf(stderr, "FAIL standalone %s: %s\n", s.file, qerr.toUtf8().constData());
            ++failCount;
        } else {
            ++bakedCount;
        }
    }

    for (const auto &w : catalog.worlds()) {
        const fs::path wdir(w.dirPath);
        auto checkWorldShader = [&](const std::string &rel, lull::ShaderStageKind kind) {
            QString qerr;
            lull::PreprocessedShader meta;
            QShader sh = cache.loadWorldShader(
                commonPrelude,
                QString::fromStdString((wdir / rel).string()),
                kind, &meta, &qerr, true);
            const std::string label = w.id + "/" + rel;
            const QShader::Stage qtStage = (kind == lull::ShaderStageKind::Compute)
                                               ? QShader::ComputeStage : QShader::FragmentStage;
            if (!sh.isValid() || !validateOpenGlCompatibility(label.c_str(), sh, qtStage)) {
                if (!sh.isValid()) {
                    std::fprintf(stderr, "FAIL world %s: %s\n", label.c_str(), qerr.toUtf8().constData());
                }
                ++failCount;
            } else {
                ++bakedCount;
            }
        };

        checkWorldShader(w.mainShader, lull::ShaderStageKind::Fragment);
        if (!w.initCompute.empty()) {
            checkWorldShader(w.initCompute, lull::ShaderStageKind::Compute);
        }
        for (const auto &p : w.passes) {
            const auto kind = (p.kind == lull::PassKind::FragPingPong)
                                  ? lull::ShaderStageKind::Fragment
                                  : lull::ShaderStageKind::Compute;
            checkWorldShader(p.shader, kind);
        }
    }

    if (failCount > 0) {
        std::fprintf(stderr, "FAILED: %d shaders failed cross-platform QShaderBaker (%d passed)\n",
                     failCount, bakedCount);
        return 1;
    }

    std::printf("OK: Cross-compiled ALL %d shaders (SPIR-V + GLSL + HLSL + MSL) with 0 failures!\n",
                bakedCount);
    return 0;
}
