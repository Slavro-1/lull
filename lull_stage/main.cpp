/*
 * Lull Stage — Lean Standalone Cross-Platform C++20 + Qt 6.8 QRhi Runner
 * Zero QML, zero QtQuick, zero SDL2, zero Cairo, zero Python runtime!
 *
 * Modes:
 *   --saver                        Fullscreen screensaver (exits on key/mouse, IPC lull-saver.sock)
 *   --wallpaper                    Live desktop wallpaper via lull_platform (X11/Wayland/Win32/macOS)
 *   --ambient                      Headless procedural AudioEngine daemon (IPC lull-ambient.sock)
 *   --headless-capture <world>     Offscreen QRhi render + crisp PNG export (Vulkan/D3D12/Metal/GL)
 *   --gen-thumbs                   Offscreen 320x180 gallery thumbnail builder
 *   --probe-wallpaper              JSON wallpaper capability probe
 *   (default / --windowed)         Standalone QRhi viewport preview
 */

#include "lull/audio_engine.hpp"
#include "lull/config_store.hpp"
#include "lull/platform_host.hpp"
#include "lull/rhi_pipeline.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMouseEvent>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QProcess>
#include <QScreen>
#include <QStandardPaths>
#include <QSurfaceFormat>
#include <QTime>
#include <QTimer>
#include <QVersionNumber>
#include <QWindow>
#include <rhi/qrhi.h>
#if QT_CONFIG(vulkan) && !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
#include <QVulkanInstance>
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <unordered_set>
#include <vector>

#ifndef _WIN32
#include <sys/stat.h>
#include <sysexits.h>
#include <unistd.h>
#else
#ifndef EX_CONFIG
#define EX_CONFIG 78
#endif
#endif

namespace {

std::atomic<bool> g_termRequested{false};

void handleTermSignal(int) {
    g_termRequested.store(true, std::memory_order_relaxed);
}

struct Paths {
    QString repoRoot;
    QString worldsDir;
    QString rhiShadersDir;
    QString cacheDir;
};

Paths resolvePaths(const QString &worldsArg) {
    Paths p;
    p.cacheDir = QString::fromStdString(lull::ConfigStore::defaultCacheDir());
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 6; ++i) {
        if (dir.exists(QStringLiteral("worlds")) && dir.exists(QStringLiteral("lull_rhi/shaders"))) {
            p.repoRoot = dir.absolutePath();
            p.worldsDir = worldsArg.isEmpty() ? dir.filePath(QStringLiteral("worlds")) : worldsArg;
            p.rhiShadersDir = dir.filePath(QStringLiteral("lull_rhi/shaders"));
            if (!qEnvironmentVariableIsSet("LULL_SOUNDFONT")) {
                const QString sfPath = dir.filePath(QStringLiteral("data/lull_instruments.sf2"));
                if (QFileInfo::exists(sfPath)) {
                    qputenv("LULL_SOUNDFONT", sfPath.toUtf8());
                }
            }
            return p;
        }
        dir.cdUp();
    }
    p.repoRoot = QDir::currentPath();
    p.worldsDir = worldsArg.isEmpty() ? QStringLiteral("/usr/lib/lull/worlds") : worldsArg;
    p.rhiShadersDir = QStringLiteral("/usr/lib/lull/lull_rhi/shaders");
    return p;
}

QString runtimeSocketPath(const QString &name) {
#ifdef _WIN32
    // QLocalServer on Windows creates \\.\pipe\<name>; full filesystem paths are invalid pipe names.
    return name;
#else
    if (qEnvironmentVariableIsSet("XDG_RUNTIME_DIR")) {
        return QDir(qEnvironmentVariable("XDG_RUNTIME_DIR")).filePath(name);
    }
    const QString fallback = QStringLiteral("/tmp/lull-%1").arg(static_cast<qulonglong>(::getuid()));
    QDir().mkpath(fallback);
    ::chmod(fallback.toUtf8().constData(), 0700);
    return QDir(fallback).filePath(name);
#endif
}

struct RhiBundle {
    // Declare instance/surface BEFORE rhi so C++ destroys rhi BEFORE vkInst/fallbackSurface!
#if QT_CONFIG(vulkan) && !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
    std::unique_ptr<QVulkanInstance> vkInst;
#endif
    std::unique_ptr<QOffscreenSurface> fallbackSurface;
    std::unique_ptr<QRhi> rhi;
    QRhi::Implementation impl = QRhi::Null;
    QString glVersionStr;
};

static bool isIncompleteVulkanDevice(const QByteArray &rawName) {
    const QByteArray name = rawName.toLower();
    if (name.isEmpty()) return false;
    // Mesa ANV marks Intel Gen7/7.5 (Ivy Bridge, Haswell, Bay Trail) Vulkan support
    // as incomplete, and llvmpipe is CPU software Vulkan; OpenGL is much cleaner on these.
    for (const char *needle : {"ivybridge", "ivy bridge", "(ivb", "hd graphics 4000", "hd graphics 2500",
                               "haswell", "(hsw", "baytrail", "(byt", "llvmpipe"}) {
        if (name.contains(needle)) return true;
    }
    return false;
}

bool initRhi(RhiBundle &out, bool allowVulkan) {
    const QString forced = qEnvironmentVariable("LULL_RHI_BACKEND").trimmed().toLower();
    const bool forceGl = (forced == QStringLiteral("opengl")) ||
                         qEnvironmentVariableIsSet("LIBGL_ALWAYS_SOFTWARE") ||
                         qEnvironmentVariableIsSet("MESA_GL_VERSION_OVERRIDE");

    auto tryVulkan = [&]() -> bool {
#if QT_CONFIG(vulkan) && !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
        if (!allowVulkan) return false;
        auto inst = std::make_unique<QVulkanInstance>();
        inst->setApiVersion(QVersionNumber(1, 1));
        if (!inst->create()) return false;
        QRhiVulkanInitParams params;
        params.inst = inst.get();
        std::unique_ptr<QRhi> r(QRhi::create(QRhi::Vulkan, &params));
        if (!r) return false;
        if (forced != QStringLiteral("vulkan") && isIncompleteVulkanDevice(r->driverInfo().deviceName)) {
            return false;
        }
        out.vkInst = std::move(inst);
        out.rhi = std::move(r);
        out.impl = QRhi::Vulkan;
        return true;
#else
        (void)allowVulkan;
        return false;
#endif
    };

    auto tryOpenGL = [&]() -> bool {
        QSurfaceFormat fmt;
        fmt.setRenderableType(QSurfaceFormat::OpenGL);
        fmt.setProfile(QSurfaceFormat::CoreProfile);
        fmt.setSwapBehavior(QSurfaceFormat::DoubleBuffer);
        fmt.setSwapInterval(1);

        QSurfaceFormat chosen = fmt;
        bool found = false;
        for (int ver : {46, 45, 43, 33}) {
            fmt.setVersion(ver / 10, ver % 10);
            QOpenGLContext probe;
            probe.setFormat(fmt);
            if (probe.create() && !probe.isOpenGLES() && probe.format().version() >= fmt.version()) {
                chosen = probe.format();
                out.glVersionStr = QStringLiteral("%1.%2").arg(chosen.majorVersion()).arg(chosen.minorVersion());
                QSurfaceFormat::setDefaultFormat(chosen);
                found = true;
                break;
            }
        }
        if (!found) {
            fmt.setVersion(3, 3);
            QSurfaceFormat::setDefaultFormat(fmt);
            out.glVersionStr = QStringLiteral("3.3");
        }
        out.fallbackSurface.reset(QRhiGles2InitParams::newFallbackSurface(QSurfaceFormat::defaultFormat()));
        QRhiGles2InitParams params;
        params.format = QSurfaceFormat::defaultFormat();
        params.fallbackSurface = out.fallbackSurface.get();
        std::unique_ptr<QRhi> r(QRhi::create(QRhi::OpenGLES2, &params));
        if (!r) return false;
        out.rhi = std::move(r);
        out.impl = QRhi::OpenGLES2;
        return true;
    };

#if defined(Q_OS_WIN)
    auto tryD3D12 = [&]() -> bool {
        QRhiD3D12InitParams params;
        std::unique_ptr<QRhi> r(QRhi::create(QRhi::D3D12, &params));
        if (!r) return false;
        out.rhi = std::move(r);
        out.impl = QRhi::D3D12;
        return true;
    };
    if (forced.isEmpty() || forced == QStringLiteral("d3d12")) {
        if (tryD3D12()) return true;
    }
#elif defined(Q_OS_MACOS)
    auto tryMetal = [&]() -> bool {
        QRhiMetalInitParams params;
        std::unique_ptr<QRhi> r(QRhi::create(QRhi::Metal, &params));
        if (!r) return false;
        out.rhi = std::move(r);
        out.impl = QRhi::Metal;
        return true;
    };
    if (forced.isEmpty() || forced == QStringLiteral("metal")) {
        if (tryMetal()) return true;
    }
#endif

    if (forced == QStringLiteral("vulkan")) return tryVulkan();
    if (forceGl) return tryOpenGL();
    if (tryVulkan()) return true;
    return tryOpenGL();
}

/* ── Headless Offscreen PNG Capture Mode ──────────────────────────────────── */
int runHeadlessCapture(const Paths &paths,
                       const QString &worldId,
                       const QString &outPath,
                       const QString &timesCsv,
                       int width,
                       int height,
                       int warmupFrames,
                       const lull::StudioSettings &cfg) {
    RhiBundle rb;
    if (!initRhi(rb, true)) {
        std::fprintf(stderr, "lull-stage: failed to initialize QRhi backend for headless capture\n");
        return 2;
    }

    const QSize sz(std::clamp(width, 64, 7680), std::clamp(height, 64, 4320));
    std::unique_ptr<QRhiTexture> outTex(
        rb.rhi->newTexture(QRhiTexture::RGBA8, sz, 1, QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
    if (!outTex->create()) {
        std::fprintf(stderr, "lull-stage: failed to allocate %dx%d offscreen render target\n", sz.width(), sz.height());
        return 3;
    }
    std::unique_ptr<QRhiTextureRenderTarget> rt(rb.rhi->newTextureRenderTarget({outTex.get()}));
    std::unique_ptr<QRhiRenderPassDescriptor> rpDesc(rt->newCompatibleRenderPassDescriptor());
    rt->setRenderPassDescriptor(rpDesc.get());
    if (!rt->create()) return 3;

    lull::RhiPipeline pipeline(paths.worldsDir, paths.rhiShadersDir, paths.cacheDir);
    if (!pipeline.initialize(rb.rhi.get(), rt.get())) {
        std::fprintf(stderr, "lull-stage: RhiPipeline init failed: %s\n",
                     pipeline.telemetry().lastError.c_str());
        return 4;
    }

    const auto *manifest = pipeline.catalog().findById(worldId.toStdString());
    if (!manifest) {
        std::fprintf(stderr, "lull-stage: unknown world '%s'\n", worldId.toUtf8().constData());
        return 5;
    }
    const bool hasCompute = rb.rhi->isFeatureSupported(QRhi::Compute);
    if (manifest->usesCompute() && !hasCompute) {
        const QString det = rb.glVersionStr.isEmpty() ? QStringLiteral("3.3") : rb.glVersionStr;
        std::fprintf(stderr, "lull-stage: world '%s' requires OpenGL 4.3+ compute shaders (detected OpenGL %s)\n",
                     worldId.toUtf8().constData(), det.toUtf8().constData());
        return 1;
    }

    if (!pipeline.selectWorld(worldId.toStdString(), true)) {
        std::fprintf(stderr, "lull-stage: failed to select world '%s'\n", worldId.toUtf8().constData());
        return 5;
    }

    lull::LookSettings look;
    look.clockMode = lull::clockModeFromString(cfg.clockMode);
    look.showClock = (look.clockMode != lull::ClockMode::Off);
    look.clock24h = cfg.clock24h;
    look.clockSubtle = cfg.clockSubtle;
    look.amberMode = lull::amberModeFromString(cfg.amberMode);
    pipeline.setLook(look);

    lull::SceneTuning tuning;
    tuning.bloomMul = static_cast<float>(cfg.bloom);
    pipeline.setSceneTuning(tuning);
    pipeline.setRenderQuality(lull::RenderQuality::Native);

    std::vector<double> sampleTimes;
    const bool multiTime = !timesCsv.isEmpty();
    if (multiTime) {
        for (const QString &tok : timesCsv.split(',', Qt::SkipEmptyParts)) {
            bool ok = false;
            const double t = tok.trimmed().toDouble(&ok);
            if (ok && t >= 0.0) sampleTimes.push_back(t);
        }
        std::sort(sampleTimes.begin(), sampleTimes.end());
    }
    if (sampleTimes.empty()) sampleTimes.push_back(0.0);

    const lull::AudioSnapshot silentAudio{};
    double simTime = 0.0;
    const double dtStep = 1.0 / 30.0;

    auto renderAndSave = [&](double targetSec, const QString &destFile) -> int {
        int steps = std::max(2, static_cast<int>(std::ceil(std::max(0.0, targetSec - simTime) / dtStep)));
        if (simTime == 0.0 && targetSec <= 0.0) steps = std::max(2, warmupFrames);
        QRhiReadbackResult readback;

        for (int f = 0; f < steps; ++f) {
            QRhiCommandBuffer *cb = nullptr;
            if (rb.rhi->beginOffscreenFrame(&cb) != QRhi::FrameOpSuccess) {
                std::fprintf(stderr, "lull-stage: beginOffscreenFrame failed\n");
                return 6;
            }
            pipeline.renderFrame(cb, rt.get(), sz, dtStep, silentAudio);
            simTime += dtStep;
            if (f == steps - 1) {
                QRhiResourceUpdateBatch *u = rb.rhi->nextResourceUpdateBatch();
                u->readBackTexture({outTex.get()}, &readback);
                cb->resourceUpdate(u);
            }
            rb.rhi->endOffscreenFrame();
        }
        rb.rhi->finish();

        if (readback.data.isEmpty()) {
            std::fprintf(stderr, "lull-stage: GPU readback returned empty buffer\n");
            return 7;
        }
        QImage img(reinterpret_cast<const uchar *>(readback.data.constData()),
                   readback.pixelSize.width(), readback.pixelSize.height(),
                   QImage::Format_RGBA8888);
        QImage finalImg = rb.rhi->isYUpInFramebuffer() ? img.mirrored(false, true) : img.copy();
        QFileInfo fi(destFile);
        QDir().mkpath(fi.absolutePath());
        if (!finalImg.save(destFile, "PNG")) {
            std::fprintf(stderr, "lull-stage: failed to save PNG to %s\n", destFile.toUtf8().constData());
            return 8;
        }
        std::printf("CAPTURED world=%s res=%dx%d backend=%s out=%s\n",
                    worldId.toUtf8().constData(), finalImg.width(), finalImg.height(),
                    rb.rhi->backendName(), destFile.toUtf8().constData());
        std::fflush(stdout);
        return 0;
    };

    if (multiTime) {
        QDir().mkpath(outPath);
        for (double ts : sampleTimes) {
            const QString tag = (std::abs(ts - std::round(ts)) < 1e-4)
                                    ? QString::number(static_cast<int>(std::lround(ts)))
                                    : QString::number(ts, 'g', 4);
            const QString dest = QDir(outPath).filePath(QStringLiteral("%1_t%2.png").arg(worldId, tag));
            const int rc = renderAndSave(ts, dest);
            if (rc != 0) return rc;
        }
        return 0;
    }

    return renderAndSave(0.0, outPath);
}

/* ── Offscreen Silent MP4 Export (--export-mp4) ────────────────────────────── */
int runHeadlessMp4Export(const Paths &paths,
                         const QString &worldId,
                         const QString &outPath,
                         int width,
                         int height,
                         double seconds,
                         int fps,
                         int warmupFrames,
                         const lull::StudioSettings &cfg) {
    const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty()) {
        std::fprintf(stderr, "lull-stage: ffmpeg is required for MP4 export (install ffmpeg and retry)\n");
        return 9;
    }
    if (!std::isfinite(seconds) || seconds <= 0.0 || fps <= 0) {
        std::fprintf(stderr, "lull-stage: export duration and fps must be positive\n");
        return 1;
    }

    const int evenW = std::max(64, std::clamp(width, 64, 7680) & ~1);
    const int evenH = std::max(64, std::clamp(height, 64, 4320) & ~1);
    const int clampedFps = std::clamp(fps, 1, 120);
    const int totalFrames = std::max(1, static_cast<int>(std::lround(seconds * clampedFps)));
    const double dtStep = 1.0 / static_cast<double>(clampedFps);

    RhiBundle rb;
    if (!initRhi(rb, true)) {
        std::fprintf(stderr, "lull-stage: failed to initialize QRhi backend for MP4 export\n");
        return 2;
    }

    const QSize sz(evenW, evenH);
    std::unique_ptr<QRhiTexture> outTex(
        rb.rhi->newTexture(QRhiTexture::RGBA8, sz, 1, QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
    if (!outTex->create()) {
        std::fprintf(stderr, "lull-stage: failed to allocate %dx%d offscreen render target\n", sz.width(), sz.height());
        return 3;
    }
    std::unique_ptr<QRhiTextureRenderTarget> rt(rb.rhi->newTextureRenderTarget({outTex.get()}));
    std::unique_ptr<QRhiRenderPassDescriptor> rpDesc(rt->newCompatibleRenderPassDescriptor());
    rt->setRenderPassDescriptor(rpDesc.get());
    if (!rt->create()) return 3;

    lull::RhiPipeline pipeline(paths.worldsDir, paths.rhiShadersDir, paths.cacheDir);
    if (!pipeline.initialize(rb.rhi.get(), rt.get())) {
        std::fprintf(stderr, "lull-stage: RhiPipeline init failed: %s\n",
                     pipeline.telemetry().lastError.c_str());
        return 4;
    }

    const auto *manifest = pipeline.catalog().findById(worldId.toStdString());
    if (!manifest) {
        std::fprintf(stderr, "lull-stage: unknown world '%s'\n", worldId.toUtf8().constData());
        return 5;
    }
    const bool hasCompute = rb.rhi->isFeatureSupported(QRhi::Compute);
    if (manifest->usesCompute() && !hasCompute) {
        const QString det = rb.glVersionStr.isEmpty() ? QStringLiteral("3.3") : rb.glVersionStr;
        std::fprintf(stderr, "lull-stage: world '%s' requires OpenGL 4.3+ compute shaders (detected OpenGL %s)\n",
                     worldId.toUtf8().constData(), det.toUtf8().constData());
        return 1;
    }

    if (!pipeline.selectWorld(worldId.toStdString(), true)) {
        std::fprintf(stderr, "lull-stage: failed to select world '%s'\n", worldId.toUtf8().constData());
        return 5;
    }

    lull::LookSettings look;
    look.clockMode = lull::clockModeFromString(cfg.clockMode);
    look.showClock = (look.clockMode != lull::ClockMode::Off);
    look.clock24h = cfg.clock24h;
    look.clockSubtle = cfg.clockSubtle;
    look.amberMode = lull::amberModeFromString(cfg.amberMode);
    pipeline.setLook(look);

    lull::SceneTuning tuning;
    tuning.bloomMul = static_cast<float>(cfg.bloom);
    pipeline.setSceneTuning(tuning);
    pipeline.setRenderQuality(lull::RenderQuality::Native);

    const lull::AudioSnapshot silentAudio{};
    const int warm = std::max(2, warmupFrames);
    for (int w = 0; w < warm; ++w) {
        QRhiCommandBuffer *cb = nullptr;
        if (rb.rhi->beginOffscreenFrame(&cb) != QRhi::FrameOpSuccess) {
            std::fprintf(stderr, "lull-stage: beginOffscreenFrame failed during warmup\n");
            return 6;
        }
        pipeline.renderFrame(cb, rt.get(), sz, dtStep, silentAudio);
        rb.rhi->endOffscreenFrame();
    }
    rb.rhi->finish();

    QFileInfo fi(outPath);
    QDir().mkpath(fi.absolutePath());

    QStringList ffArgs = {
        QStringLiteral("-y"),
        QStringLiteral("-hide_banner"),
        QStringLiteral("-loglevel"), QStringLiteral("error"),
        QStringLiteral("-f"), QStringLiteral("rawvideo"),
        QStringLiteral("-pixel_format"), QStringLiteral("rgba"),
        QStringLiteral("-video_size"), QStringLiteral("%1x%2").arg(evenW).arg(evenH),
        QStringLiteral("-framerate"), QString::number(clampedFps),
        QStringLiteral("-i"), QStringLiteral("pipe:0"),
    };
    if (rb.rhi->isYUpInFramebuffer()) {
        ffArgs << QStringLiteral("-vf") << QStringLiteral("vflip");
    }
    ffArgs << QStringLiteral("-an")
           << QStringLiteral("-c:v") << QStringLiteral("libx264")
           << QStringLiteral("-pix_fmt") << QStringLiteral("yuv420p")
           << QStringLiteral("-preset") << QStringLiteral("veryfast")
           << QStringLiteral("-crf") << QStringLiteral("20")
           << QStringLiteral("-movflags") << QStringLiteral("+faststart")
           << QStringLiteral("-f") << QStringLiteral("mp4")
           << outPath;

    QProcess ff;
    ff.setProcessChannelMode(QProcess::SeparateChannels);
    ff.start(ffmpeg, ffArgs);
    if (!ff.waitForStarted(5000)) {
        std::fprintf(stderr, "lull-stage: failed to launch ffmpeg (%s)\n",
                     ff.errorString().toUtf8().constData());
        return 9;
    }

    const qint64 rowBytes = static_cast<qint64>(evenW) * 4;
    const qint64 frameBytes = rowBytes * static_cast<qint64>(evenH);
    bool writeFailed = false;

    auto writeAll = [&](const char *data, qint64 len) -> bool {
        qint64 off = 0;
        while (off < len) {
            const qint64 n = ff.write(data + off, len - off);
            if (n < 0) return false;
            off += n;
            if (ff.bytesToWrite() > frameBytes * 2) {
                if (!ff.waitForBytesWritten(30000)) return false;
            }
        }
        return true;
    };

    for (int f = 0; f < totalFrames; ++f) {
        if (ff.state() != QProcess::Running) {
            writeFailed = true;
            break;
        }
        QRhiReadbackResult readback;
        QRhiCommandBuffer *cb = nullptr;
        if (rb.rhi->beginOffscreenFrame(&cb) != QRhi::FrameOpSuccess) {
            std::fprintf(stderr, "lull-stage: beginOffscreenFrame failed at frame %d\n", f);
            ff.closeWriteChannel();
            ff.kill();
            ff.waitForFinished(3000);
            return 6;
        }
        pipeline.renderFrame(cb, rt.get(), sz, dtStep, silentAudio);
        QRhiResourceUpdateBatch *u = rb.rhi->nextResourceUpdateBatch();
        u->readBackTexture({outTex.get()}, &readback);
        cb->resourceUpdate(u);
        rb.rhi->endOffscreenFrame();
        rb.rhi->finish();

        if (readback.data.size() < frameBytes ||
            readback.pixelSize.width() != evenW ||
            readback.pixelSize.height() != evenH) {
            std::fprintf(stderr, "lull-stage: GPU readback returned unexpected frame %d (%dx%d, %lld bytes)\n",
                         f, readback.pixelSize.width(), readback.pixelSize.height(),
                         static_cast<long long>(readback.data.size()));
            writeFailed = true;
            break;
        }

        if (!writeAll(readback.data.constData(), frameBytes)) {
            writeFailed = true;
            break;
        }
    }

    ff.closeWriteChannel();
    if (!ff.waitForFinished(120000)) {
        ff.kill();
        ff.waitForFinished(3000);
        std::fprintf(stderr, "lull-stage: ffmpeg timed out finalizing MP4\n");
        return 9;
    }

    const QByteArray ffErr = ff.readAllStandardError().trimmed();
    if (writeFailed || ff.exitStatus() != QProcess::NormalExit || ff.exitCode() != 0) {
        std::fprintf(stderr, "lull-stage: ffmpeg failed (exit=%d): %s\n",
                     ff.exitCode(), ffErr.constData());
        return 9;
    }

    QFileInfo outInfo(outPath);
    if (!outInfo.exists() || outInfo.size() <= 0) {
        std::fprintf(stderr, "lull-stage: MP4 output missing or empty: %s\n",
                     outPath.toUtf8().constData());
        return 8;
    }

    std::printf("EXPORTED_MP4 world=%s res=%dx%d fps=%d frames=%d duration=%.2fs backend=%s out=%s\n",
                worldId.toUtf8().constData(), evenW, evenH, clampedFps, totalFrames,
                static_cast<double>(totalFrames) / static_cast<double>(clampedFps),
                rb.rhi->backendName(), outPath.toUtf8().constData());
    std::fflush(stdout);
    return 0;
}

/* ── Offscreen Gallery Thumbnail Builder (--gen-thumbs) ───────────────────── */
int runGenThumbs(const Paths &paths, bool force) {
    RhiBundle rb;
    if (!initRhi(rb, true)) return 2;

    const QSize sz(320, 180);
    std::unique_ptr<QRhiTexture> outTex(
        rb.rhi->newTexture(QRhiTexture::RGBA8, sz, 1, QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
    if (!outTex->create()) return 3;
    std::unique_ptr<QRhiTextureRenderTarget> rt(rb.rhi->newTextureRenderTarget({outTex.get()}));
    std::unique_ptr<QRhiRenderPassDescriptor> rpDesc(rt->newCompatibleRenderPassDescriptor());
    rt->setRenderPassDescriptor(rpDesc.get());
    if (!rt->create()) return 3;

    lull::RhiPipeline pipeline(paths.worldsDir, paths.rhiShadersDir, paths.cacheDir);
    if (!pipeline.initialize(rb.rhi.get(), rt.get())) return 4;
    pipeline.setRenderQuality(lull::RenderQuality::Native);

    const QString thumbDir = paths.cacheDir + QStringLiteral("/thumbs");
    QDir().mkpath(thumbDir);
    const bool hasCompute = rb.rhi->isFeatureSupported(QRhi::Compute);
    const lull::AudioSnapshot silentAudio{};

    for (const auto &w : pipeline.catalog().worlds()) {
        if (w.hidden) continue;
        if (w.usesCompute() && !hasCompute) continue;
        const QString dest = QDir(thumbDir).filePath(QString::fromStdString(w.id) + QStringLiteral(".png"));
        if (!force && QFileInfo::exists(dest)) continue;
        if (!pipeline.selectWorld(w.id, true)) continue;

        QRhiReadbackResult readback;
        for (int f = 0; f < 6; ++f) {
            QRhiCommandBuffer *cb = nullptr;
            if (rb.rhi->beginOffscreenFrame(&cb) != QRhi::FrameOpSuccess) break;
            pipeline.renderFrame(cb, rt.get(), sz, 1.0 / 30.0, silentAudio);
            if (f == 5) {
                QRhiResourceUpdateBatch *u = rb.rhi->nextResourceUpdateBatch();
                u->readBackTexture({outTex.get()}, &readback);
                cb->resourceUpdate(u);
            }
            rb.rhi->endOffscreenFrame();
        }
        rb.rhi->finish();
        if (!readback.data.isEmpty()) {
            QImage img(reinterpret_cast<const uchar *>(readback.data.constData()),
                       readback.pixelSize.width(), readback.pixelSize.height(),
                       QImage::Format_RGBA8888);
            QImage finalImg = rb.rhi->isYUpInFramebuffer() ? img.mirrored(false, true) : img.copy();
            finalImg.save(dest, "PNG");
        }
    }
    return 0;
}

/* ── Headless Ambient Audio Daemon Mode ───────────────────────────────────── */
int runAmbientDaemon(const Paths &paths, const QString &worldArg, lull::StudioSettings cfg) {
    lull::WorldCatalog catalog;
    catalog.loadFromDirectory(paths.worldsDir.toStdString());

    std::string activeWorld = !worldArg.isEmpty() ? worldArg.toStdString()
                                                  : (!cfg.world.empty() ? cfg.world : std::string("rainroom"));
    lull::AudioEngine audio(true);

    auto applyAudio = [&]() {
        lull::AudioSettings as;
        as.enabled = true;
        as.preset = cfg.soundPreset;
        as.autoFollow = (cfg.soundPreset.empty() || cfg.soundPreset == "auto");
        as.volume = static_cast<float>(cfg.soundVolume);
        as.layer2 = cfg.soundLayer2;
        as.layer2Volume = static_cast<float>(cfg.soundLayer2Volume);
        as.captureReactive = cfg.audioReactive;
        const auto *w = catalog.findById(activeWorld);
        audio.configure(as, w ? w->soundPreset : std::string("window_rain"));
    };
    cfg.soundEnabled = true;
    applyAudio();

    QLocalServer server;
    const QString sockPath = runtimeSocketPath(QStringLiteral("lull-ambient.sock"));
    QLocalServer::removeServer(sockPath);
    if (server.listen(sockPath)) {
#ifndef _WIN32
        ::chmod(sockPath.toUtf8().constData(), 0600);
#endif
    }

    QObject::connect(&server, &QLocalServer::newConnection, &server, [&]() {
        while (QLocalSocket *sock = server.nextPendingConnection()) {
            QObject::connect(sock, &QLocalSocket::readyRead, sock, [&, sock]() {
                const QString cmd = QString::fromUtf8(sock->read(4096)).trimmed();
                const QStringList parts = cmd.split(' ', Qt::SkipEmptyParts);
                const QString verb = parts.isEmpty() ? QString() : parts[0].toLower();
                const QString arg = parts.size() > 1 ? parts[1] : QString();
                QJsonObject reply{{QStringLiteral("ok"), true}};
                if (verb == QStringLiteral("status")) {
                    const auto snap = audio.snapshot();
                    reply.insert(QStringLiteral("mode"), QStringLiteral("ambient"));
                    reply.insert(QStringLiteral("world"), QString::fromStdString(activeWorld));
                    reply.insert(QStringLiteral("sound"), cfg.soundEnabled);
                    reply.insert(QStringLiteral("preset"), QString::fromStdString(cfg.soundPreset));
                    reply.insert(QStringLiteral("volume"), cfg.soundVolume);
                    reply.insert(QStringLiteral("active"), snap.active);
                } else if (verb == QStringLiteral("quit")) {
                    lull::AudioSettings off;
                    off.enabled = false;
                    audio.configure(off, "silent");
                    QTimer::singleShot(0, qApp, &QCoreApplication::quit);
                } else if (verb == QStringLiteral("preset") && !arg.isEmpty()) {
                    cfg.soundPreset = arg.toStdString();
                    applyAudio();
                } else if (verb == QStringLiteral("volume") && !arg.isEmpty()) {
                    cfg.soundVolume = std::clamp(arg.toDouble(), 0.0, 1.0);
                    applyAudio();
                } else if (verb == QStringLiteral("reload")) {
                    cfg = lull::ConfigStore::loadStudioSettings();
                    cfg.soundEnabled = true;
                    applyAudio();
                } else {
                    reply.insert(QStringLiteral("ok"), false);
                }
                sock->write(QJsonDocument(reply).toJson(QJsonDocument::Compact) + "\n");
                sock->flush();
                sock->disconnectFromServer();
            });
            QObject::connect(sock, &QLocalSocket::disconnected, sock, &QObject::deleteLater);
        }
    });

    QTimer sigTimer;
    sigTimer.setInterval(100);
    QObject::connect(&sigTimer, &QTimer::timeout, qApp, []() {
        if (g_termRequested.load(std::memory_order_relaxed)) QCoreApplication::quit();
    });
    sigTimer.start();

    const int rc = qApp->exec();
    server.close();
    QLocalServer::removeServer(sockPath);
    return rc;
}

static void notifyWallpaperSaverState(bool active) {
    const QString wpSock = runtimeSocketPath(QStringLiteral("lull-wallpaper.sock"));
#ifndef _WIN32
    if (!QFileInfo::exists(wpSock)) return;
#endif
    QLocalSocket sock;
    sock.connectToServer(wpSock);
    if (sock.waitForConnected(80)) {
        sock.write(active ? "pause saver\n" : "resume saver\n");
        sock.flush();
        sock.waitForBytesWritten(80);
        sock.disconnectFromServer();
    }
}

static bool isSaverSocketActive() {
    const QString saverSock = runtimeSocketPath(QStringLiteral("lull-saver.sock"));
#ifndef _WIN32
    if (!QFileInfo::exists(saverSock)) return false;
#endif
    QLocalSocket sock;
    sock.connectToServer(saverSock);
    if (sock.waitForConnected(40)) {
        sock.disconnectFromServer();
        return true;
    }
    return false;
}

/* ── Interactive / Screensaver / Wallpaper QRhi Window ────────────────────── */
class StageWindow : public QWindow {
public:
    enum class Mode { Windowed, Saver, Wallpaper };

    StageWindow(const Paths &paths,
                Mode mode,
                bool forceWindowed,
                const QString &worldId,
                const lull::StudioSettings &cfg,
                int targetFps,
                bool enableAudio,
                bool enableIpc = true,
                QScreen *targetScreen = nullptr,
                const QRect &overrideGeom = QRect())
        : m_paths(paths),
          m_mode(mode),
          m_forceWindowed(forceWindowed),
          m_cfg(cfg),
          m_targetFps(targetFps),
          m_enableIpc(enableIpc),
          m_targetScreen(targetScreen),
          m_overrideGeom(overrideGeom),
          m_pipeline(paths.worldsDir, paths.rhiShadersDir, paths.cacheDir),
          m_audio(enableAudio) {
        if (!initRhi(m_rb, true)) {
            m_initFailed = true;
            m_exitCode = EX_CONFIG;
            return;
        }
        m_activeWorld = !worldId.isEmpty() ? worldId.toStdString()
                                           : (!cfg.world.empty() ? cfg.world : std::string("rainroom"));

        // Early compute capability check before creating window or marking saver ready
        if (const auto *w = m_pipeline.catalog().findById(m_activeWorld)) {
            if (w->usesCompute() && !m_rb.rhi->isFeatureSupported(QRhi::Compute)) {
                if (worldId.isEmpty() && (m_mode == Mode::Saver || m_mode == Mode::Wallpaper)) {
                    m_activeWorld = "rainroom";
                } else {
                    const QString det = m_rb.glVersionStr.isEmpty() ? QStringLiteral("3.3") : m_rb.glVersionStr;
                    std::fprintf(stderr, "lull-stage: world '%s' requires OpenGL 4.3+ compute shaders (detected OpenGL %s)\n",
                                 m_activeWorld.c_str(), det.toUtf8().constData());
                    std::fflush(stderr);
                    m_initFailed = true;
                    m_exitCode = EX_CONFIG;
                    return;
                }
            }
        }

        if (m_rb.impl == QRhi::Vulkan) {
            setSurfaceType(QSurface::VulkanSurface);
#if QT_CONFIG(vulkan) && !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
            setVulkanInstance(m_rb.vkInst.get());
#endif
        } else if (m_rb.impl == QRhi::Metal) {
            setSurfaceType(QSurface::MetalSurface);
        } else if (m_rb.impl == QRhi::D3D12) {
            setSurfaceType(QSurface::Direct3DSurface);
        } else {
            setSurfaceType(QSurface::OpenGLSurface);
            setFormat(QSurfaceFormat::defaultFormat());
        }

        applyConfigToPipeline();
        if (m_enableIpc) setupIpc();
        m_startTimer.start();
    }

    ~StageWindow() override {
        m_ipcServer.close();
        if (!m_ipcPath.isEmpty()) QLocalServer::removeServer(m_ipcPath);
        m_pipeline.releaseResources();
        m_scRpDesc.reset();
        m_swapChain.reset();
        m_rb.rhi.reset();
    }

    bool initFailed() const { return m_initFailed; }
    int exitCode() const { return m_exitCode; }
    const std::string &activeWorld() const { return m_activeWorld; }
    bool supportsCompute() const { return m_rb.rhi && m_rb.rhi->isFeatureSupported(QRhi::Compute); }
    const lull::WorldCatalog &catalog() const { return m_pipeline.catalog(); }
    void setDismissCallback(std::function<void()> cb) { m_onDismiss = std::move(cb); }

    bool switchWorld(const std::string &worldId, bool instant = false) {
        if (worldId.empty() || worldId == m_activeWorld) return false;
        const auto *w = m_pipeline.catalog().findById(worldId);
        if (!w) return false;
        if (w->usesCompute() && !supportsCompute()) return false;
        if (!m_pipeline.selectWorld(worldId, instant)) return false;
        m_activeWorld = worldId;
        if (m_mode != Mode::Wallpaper && m_cfg.soundEnabled &&
            (m_cfg.soundPreset.empty() || m_cfg.soundPreset == "auto")) {
            lull::AudioSettings as;
            as.enabled = m_cfg.soundEnabled;
            as.preset = m_cfg.soundPreset;
            as.autoFollow = true;
            as.volume = static_cast<float>(m_cfg.soundVolume);
            as.layer2 = m_cfg.soundLayer2;
            as.layer2Volume = static_cast<float>(m_cfg.soundLayer2Volume);
            as.captureReactive = m_cfg.audioReactive;
            m_audio.configure(as, w->soundPreset);
        }
        return true;
    }

    void setSaverPauseCallback(std::function<void(bool)> cb) { m_onSaverPauseChanged = std::move(cb); }

    void setSaverPaused(bool paused) {
        m_saverPaused = paused;
        if (paused) {
            m_saverPauseTimer.restart();
        }
        updateWallpaperOcclusion();
    }

    bool isRenderPaused() const { return m_renderPaused; }
    QString pauseReason() const { return m_pauseReason; }

    void triggerDismiss() {
        if (m_dismissing) return;
        m_dismissing = true;
        m_dismissTimer.start();
        m_frameTimer.setInterval(8); // ~120 Hz buttery dissolve during the short 290ms exit
        if (!m_frameTimer.isActive()) m_frameTimer.start();
        requestUpdate();
    }

    void requestSaverDismiss() {
        if (m_dismissing) return;
        if (m_onDismiss) {
            m_onDismiss();
        } else {
            triggerDismiss();
        }
    }

    void startPresentation() {
        if (m_targetScreen) {
            setScreen(m_targetScreen);
        }
        if (m_mode == Mode::Wallpaper) {
            lull::platform::attachWallpaperWindow(this);
            if (m_overrideGeom.isValid()) setGeometry(m_overrideGeom);
            else if (m_targetScreen) setGeometry(m_targetScreen->geometry());
        } else if (m_mode == Mode::Saver && !m_forceWindowed) {
            if (m_overrideGeom.isValid()) {
                setFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
                setCursor(QCursor(Qt::BlankCursor));
                setGeometry(m_overrideGeom);
                show();
            } else {
                if (m_targetScreen) setGeometry(m_targetScreen->geometry());
                lull::platform::configureScreensaverWindow(this);
            }
        } else {
            resize(std::clamp(m_cfg.windowW, 640, 3840), std::clamp(m_cfg.windowH, 400, 2160));
            show();
        }
        // When VSync-paced (m_targetFps <= 0), renderNow() already chains requestUpdate() on VSync.
        // Keep m_frameTimer at a quiet 200ms heartbeat for SIGTERM/dismiss checks instead of waking 60x/s!
        const int intervalMs = m_targetFps > 0 ? std::max(1, static_cast<int>(std::lround(1000.0 / m_targetFps))) : 200;
        m_frameTimer.setInterval(intervalMs);
        QObject::connect(&m_frameTimer, &QTimer::timeout, this, [this]() {
            if (g_termRequested.load(std::memory_order_relaxed)) {
                if (m_mode == Mode::Saver && !m_forceWindowed) {
                    requestSaverDismiss();
                } else {
                    QCoreApplication::quit();
                    return;
                }
            }
            if (m_dismissing) {
                constexpr double kDismissMs = 290.0;
                const double t = std::clamp(static_cast<double>(m_dismissTimer.elapsed()) / kDismissMs, 0.0, 1.0);
                // Smooth cubic ease-out: immediate tactile response, gentle silky finish
                const double eased = 1.0 - std::pow(1.0 - t, 3.0);
                m_pipeline.setExitFade(static_cast<float>(eased));
                m_audio.setMasterFade(static_cast<float>(1.0 - eased));
                setOpacity(std::max(0.0, 1.0 - eased));
                if (t >= 1.0) {
                    QCoreApplication::quit();
                    return;
                }
                requestUpdate();
            } else if (m_targetFps > 0 && !m_renderPaused) {
                requestUpdate();
            }
        });
        m_frameTimer.start();

        // Live wallpaper auto-pause watcher: suspends GPU rendering whenever a fullscreen app covers
        // this monitor, the Lull screensaver is running, or the display is powered off/locked.
        if (m_mode == Mode::Wallpaper) {
            m_occlusionTimer.setInterval(400);
            QObject::connect(&m_occlusionTimer, &QTimer::timeout, this, [this]() {
                if (g_termRequested.load(std::memory_order_relaxed)) {
                    QCoreApplication::quit();
                    return;
                }
                updateWallpaperOcclusion();
            });
            m_occlusionTimer.start();
            updateWallpaperOcclusion();
        }
        if (!m_renderPaused) {
            requestUpdate();
        }
    }

    lull::TelemetrySnapshot telemetry() const { return m_pipeline.telemetry(); }
    double fpsEma() const { return m_fpsEma; }

protected:
    bool event(QEvent *e) override {
        switch (e->type()) {
            case QEvent::UpdateRequest:
                renderNow();
                return true;
            case QEvent::Expose:
                if (isExposed()) renderNow();
                return true;
            case QEvent::Resize:
                m_swapChainDirty = true;
                return true;
            case QEvent::KeyPress: {
                auto *ke = static_cast<QKeyEvent *>(e);
                if (m_mode == Mode::Saver) {
                    if (m_startTimer.elapsed() > 350) requestSaverDismiss();
                    return true;
                }
                if (ke->key() == Qt::Key_Escape || ke->key() == Qt::Key_Q) {
                    QCoreApplication::quit();
                    return true;
                }
                break;
            }
            case QEvent::MouseMove: {
                auto *me = static_cast<QMouseEvent *>(e);
                if (m_mode == Mode::Saver) {
                    if (m_startTimer.elapsed() > 900) {
                        if (!m_hasSaverMouse) {
                            m_saverMouseOrigin = me->globalPosition();
                            m_hasSaverMouse = true;
                        } else if ((me->globalPosition() - m_saverMouseOrigin).manhattanLength() > 14.0) {
                            requestSaverDismiss();
                        }
                    }
                    return true;
                }
                if (width() > 0 && height() > 0) {
                    m_pipeline.setPointer(
                        static_cast<float>(me->position().x() / width()),
                        static_cast<float>(1.0 - me->position().y() / height()));
                }
                break;
            }
            case QEvent::MouseButtonPress:
            case QEvent::TouchBegin:
                if (m_mode == Mode::Saver && m_startTimer.elapsed() > 350) {
                    requestSaverDismiss();
                    return true;
                }
                break;
            default:
                break;
        }
        return QWindow::event(e);
    }

private:
    void applyConfigToPipeline() {
        m_pipeline.selectWorld(m_activeWorld, true);

        lull::LookSettings look;
        look.clockMode = lull::clockModeFromString(m_cfg.clockMode);
        look.showClock = (look.clockMode != lull::ClockMode::Off);
        look.clockStyle = m_cfg.clockStyle;
        look.clockPos = m_cfg.clockPos;
        look.clock24h = m_cfg.clock24h;
        look.clockSubtle = m_cfg.clockSubtle;
        look.amberMode = lull::amberModeFromString(m_cfg.amberMode);
        look.vinylMood = m_cfg.vinylMood;
        look.roomLightAuto = m_cfg.roomLightAuto;
        m_pipeline.setLook(look);

        lull::SceneTuning tuning;
        tuning.bloomMul = static_cast<float>(m_cfg.bloom);
        tuning.audioGain = static_cast<float>(m_cfg.audioGain);
        tuning.touchCanvas = m_cfg.touchCanvas && (m_mode == Mode::Windowed);
        tuning.terrariumMemory = m_cfg.terrariumMemory;
        tuning.weatherEnabled = m_cfg.weatherEnabled;
        if (m_cfg.timeOfDay == "morning") { tuning.sunOverride = true; tuning.sunVal = 0.22f; }
        else if (m_cfg.timeOfDay == "day") { tuning.sunOverride = true; tuning.sunVal = 0.72f; }
        else if (m_cfg.timeOfDay == "sunset") { tuning.sunOverride = true; tuning.sunVal = 0.03f; }
        else if (m_cfg.timeOfDay == "night") { tuning.sunOverride = true; tuning.sunVal = -0.55f; }
        const double screenHz = (m_targetScreen && m_targetScreen->refreshRate() > 10.0)
            ? m_targetScreen->refreshRate() : 60.0;
        m_pipeline.setTargetHz(m_targetFps > 0 ? static_cast<double>(m_targetFps) : screenHz);
        m_pipeline.setSceneTuning(tuning);
        m_pipeline.setRenderQuality(lull::renderQualityFromString(m_cfg.renderQuality));
        if (m_cfg.lat != 0.0 || m_cfg.lon != 0.0) {
            m_pipeline.setLocation(m_cfg.lat, m_cfg.lon);
        }

        lull::AudioSettings as;
        as.enabled = (m_mode != Mode::Wallpaper) && m_cfg.soundEnabled;
        as.preset = m_cfg.soundPreset;
        as.autoFollow = (m_cfg.soundPreset.empty() || m_cfg.soundPreset == "auto");
        as.volume = static_cast<float>(m_cfg.soundVolume);
        as.layer2 = m_cfg.soundLayer2;
        as.layer2Volume = static_cast<float>(m_cfg.soundLayer2Volume);
        as.captureReactive = m_cfg.audioReactive;
        const auto *w = m_pipeline.activeWorld();
        m_audio.configure(as, w ? w->soundPreset : std::string("window_rain"));
    }

    void setupIpc() {
        const QString sockName = (m_mode == Mode::Saver) ? QStringLiteral("lull-saver.sock")
                               : (m_mode == Mode::Wallpaper ? QStringLiteral("lull-wallpaper.sock")
                                                            : QStringLiteral("lull-stage.sock"));
        m_ipcPath = runtimeSocketPath(sockName);
        QLocalServer::removeServer(m_ipcPath);
        if (m_ipcServer.listen(m_ipcPath)) {
#ifndef _WIN32
            ::chmod(m_ipcPath.toUtf8().constData(), 0600);
#endif
            QObject::connect(&m_ipcServer, &QLocalServer::newConnection, this, [this]() {
                while (QLocalSocket *sock = m_ipcServer.nextPendingConnection()) {
                    QObject::connect(sock, &QLocalSocket::readyRead, sock, [this, sock]() {
                        const QString cmd = QString::fromUtf8(sock->read(4096)).trimmed();
                        const QStringList parts = cmd.split(' ', Qt::SkipEmptyParts);
                        const QString verb = parts.isEmpty() ? QString() : parts[0].toLower();
                        const QString arg = parts.size() > 1 ? parts[1] : QString();
                        QJsonObject rep{{QStringLiteral("ok"), true}};
                        if (verb == QStringLiteral("status")) {
                            const auto t = m_pipeline.telemetry();
                            rep.insert(QStringLiteral("mode"),
                                       m_mode == Mode::Saver ? QStringLiteral("saver")
                                       : (m_mode == Mode::Wallpaper ? QStringLiteral("wallpaper") : QStringLiteral("windowed")));
                            rep.insert(QStringLiteral("backend"), QString::fromStdString(t.backendName));
                            rep.insert(QStringLiteral("world"), QString::fromStdString(t.worldId));
                            rep.insert(QStringLiteral("fps"), m_renderPaused ? 0.0 : std::round(m_fpsEma * 10.0) / 10.0);
                            rep.insert(QStringLiteral("paused"), m_renderPaused);
                            rep.insert(QStringLiteral("pause_reason"), m_pauseReason);
                            rep.insert(QStringLiteral("scene_w"), t.sceneWidth);
                            rep.insert(QStringLiteral("scene_h"), t.sceneHeight);
                            rep.insert(QStringLiteral("dynamic_scale"), t.dynamicScale);
                        } else if (verb == QStringLiteral("pause")) {
                            if (m_mode == Mode::Wallpaper) {
                                if (m_onSaverPauseChanged) m_onSaverPauseChanged(true);
                                else setSaverPaused(true);
                            }
                        } else if (verb == QStringLiteral("resume")) {
                            if (m_mode == Mode::Wallpaper) {
                                if (m_onSaverPauseChanged) m_onSaverPauseChanged(false);
                                else setSaverPaused(false);
                            }
                        } else if (verb == QStringLiteral("quit")) {
                            QTimer::singleShot(0, qApp, &QCoreApplication::quit);
                        } else if (verb == QStringLiteral("world") && !arg.isEmpty()) {
                            if (m_pipeline.selectWorld(arg.toStdString(), false)) {
                                m_activeWorld = arg.toStdString();
                                rep.insert(QStringLiteral("world"), arg);
                            } else {
                                rep.insert(QStringLiteral("ok"), false);
                            }
                        } else if (verb == QStringLiteral("reload")) {
                            m_cfg = lull::ConfigStore::loadStudioSettings();
                            applyConfigToPipeline();
                        } else {
                            rep.insert(QStringLiteral("ok"), false);
                        }
                        sock->write(QJsonDocument(rep).toJson(QJsonDocument::Compact) + "\n");
                        sock->flush();
                        sock->disconnectFromServer();
                    });
                    QObject::connect(sock, &QLocalSocket::disconnected, sock, &QObject::deleteLater);
                }
            });
        }
    }

    void ensureSwapChain() {
        if (!m_swapChain) {
            m_swapChain.reset(m_rb.rhi->newSwapChain());
            m_swapChain->setWindow(this);
            m_scRpDesc.reset(m_swapChain->newCompatibleRenderPassDescriptor());
            m_swapChain->setRenderPassDescriptor(m_scRpDesc.get());
            m_swapChain->createOrResize();
            m_swapChainDirty = false;
        } else if (m_swapChainDirty || m_swapChain->currentPixelSize() != m_swapChain->surfacePixelSize()) {
            m_swapChain->createOrResize();
            m_swapChainDirty = false;
        }
    }

    void updateWallpaperOcclusion() {
        if (m_mode != Mode::Wallpaper) return;

        bool nextPaused = false;
        QString nextReason;

        const bool saverLive = isSaverSocketActive();
        if (m_saverPaused) {
            // Auto-recover if the screensaver exited unexpectedly without sending "resume"
            if (saverLive || (m_saverPauseTimer.isValid() && m_saverPauseTimer.elapsed() < 1500)) {
                nextPaused = true;
                nextReason = QStringLiteral("saver");
            } else {
                m_saverPaused = false;
            }
        }
        if (!nextPaused && saverLive) {
            nextPaused = true;
            nextReason = QStringLiteral("saver");
        }
        if (!nextPaused) {
            const auto occ = lull::platform::checkWindowOcclusion(this, false);
            if (occ == lull::platform::OcclusionReason::FullscreenApp) {
                nextPaused = true;
                nextReason = QStringLiteral("fullscreen");
            } else if (occ == lull::platform::OcclusionReason::DisplayOff) {
                nextPaused = true;
                nextReason = QStringLiteral("display_off");
            }
        }

        if (nextPaused != m_renderPaused || nextReason != m_pauseReason) {
            const bool wasPaused = m_renderPaused;
            m_renderPaused = nextPaused;
            m_pauseReason = nextReason;
            if (m_renderPaused && !wasPaused) {
                m_frameTimer.stop();
            } else if (!m_renderPaused && wasPaused) {
                m_lastFrame = std::chrono::steady_clock::now();
                const int intervalMs = m_targetFps > 0 ? std::max(1, static_cast<int>(std::lround(1000.0 / m_targetFps))) : 200;
                m_frameTimer.setInterval(intervalMs);
                m_frameTimer.start();
                requestUpdate();
            }
        }
    }

    void renderNow() {
        if (m_renderPaused || !isExposed() || m_initFailed || !m_rb.rhi) return;
        ensureSwapChain();
        if (!m_swapChain) return;

        const QSize pxSize = m_swapChain->currentPixelSize();
        if (pxSize.isEmpty()) return;

        if (!m_pipeline.isInitialized()) {
            if (!m_pipeline.initialize(m_rb.rhi.get(), m_swapChain->currentFrameRenderTarget())) {
                return;
            }
            applyConfigToPipeline();
        }

        QRhiCommandBuffer *cb = nullptr;
        const QRhi::FrameOpResult fr = m_rb.rhi->beginFrame(m_swapChain.get());
        if (fr == QRhi::FrameOpSwapChainOutOfDate) {
            m_swapChainDirty = true;
            requestUpdate();
            return;
        }
        if (fr != QRhi::FrameOpSuccess) return;
        cb = m_swapChain->currentFrameCommandBuffer();

        const auto now = std::chrono::steady_clock::now();
        double dt = 1.0 / 60.0;
        if (m_frameCount > 0) {
            const double el = std::chrono::duration<double>(now - m_lastFrame).count();
            dt = std::clamp(el, 0.001, 0.06);
            m_fpsEma = m_fpsEma > 0.0 ? 1.0 / (0.90 / m_fpsEma + 0.10 * el) : 1.0 / el;
        }
        m_lastFrame = now;

        const auto audioSnap = m_audio.snapshot();
        m_pipeline.renderFrame(cb, m_swapChain->currentFrameRenderTarget(), pxSize, dt, audioSnap);
        m_audio.setEnvironment(m_pipeline.audioEnvironment());
        m_rb.rhi->endFrame(m_swapChain.get());
        ++m_frameCount;

        if (m_frameCount == 1 && m_mode == Mode::Saver) {
            const QString readyFile = qEnvironmentVariable("LULL_SAVER_READY_FILE");
            if (!readyFile.isEmpty()) {
                const QString payload = QStringLiteral("pid=%1\nready=1\n")
                                            .arg(static_cast<qint64>(QCoreApplication::applicationPid()));
                lull::ConfigStore::atomicWriteFile(readyFile.toStdString(), payload.toStdString());
            }
        }

        if (m_targetFps <= 0) {
            requestUpdate();
        }
    }

    Paths m_paths;
    Mode m_mode;
    bool m_forceWindowed = false;
    lull::StudioSettings m_cfg;
    std::string m_activeWorld;
    int m_targetFps = 0;
    bool m_enableIpc = true;
    QScreen *m_targetScreen = nullptr;
    QRect m_overrideGeom;

    RhiBundle m_rb;
    bool m_initFailed = false;
    int m_exitCode = 0;
    std::unique_ptr<QRhiSwapChain> m_swapChain;
    std::unique_ptr<QRhiRenderPassDescriptor> m_scRpDesc;
    bool m_swapChainDirty = true;

    lull::RhiPipeline m_pipeline;
    lull::AudioEngine m_audio;

    QLocalServer m_ipcServer;
    QString m_ipcPath;
    QTimer m_frameTimer;
    QTimer m_occlusionTimer;
    QElapsedTimer m_startTimer;
    QElapsedTimer m_dismissTimer;
    QElapsedTimer m_saverPauseTimer;
    bool m_dismissing = false;
    bool m_renderPaused = false;
    bool m_saverPaused = false;
    QString m_pauseReason;
    std::function<void()> m_onDismiss;
    std::function<void(bool)> m_onSaverPauseChanged;
    bool m_hasSaverMouse = false;
    QPointF m_saverMouseOrigin;

    std::chrono::steady_clock::time_point m_lastFrame{};
    double m_fpsEma = 0.0;
    int64_t m_frameCount = 0;
};

static std::vector<std::string> dayArcWorldsForHour(const Paths &paths,
                                                    const std::unordered_set<std::string> &allowedSet) {
    QFile mf(QDir(paths.repoRoot).filePath(QStringLiteral("data/studio_metadata.json")));
    if (!mf.open(QIODevice::ReadOnly)) return {};
    const QJsonObject root = QJsonDocument::fromJson(mf.readAll()).object();
    const QJsonObject arc = root.value(QStringLiteral("day_arc")).toObject();
    if (arc.isEmpty()) return {};
    const int hour = QTime::currentTime().hour();
    QString slotKey = QStringLiteral("night");
    if (hour >= 6 && hour < 12) slotKey = QStringLiteral("morning");
    else if (hour >= 12 && hour < 17) slotKey = QStringLiteral("afternoon");
    else if (hour >= 17 && hour < 21) slotKey = QStringLiteral("evening");
    std::vector<std::string> out;
    for (const QJsonValue &wid : arc.value(slotKey).toArray()) {
        const std::string id = wid.toString().toStdString();
        if (allowedSet.count(id)) out.push_back(id);
    }
    return out;
}

static std::vector<std::string> buildRotationPool(const Paths &paths,
                                                  const lull::WorldCatalog &catalog,
                                                  const lull::StudioSettings &cfg,
                                                  bool allowCompute) {
    std::vector<std::string> allVisible;
    std::unordered_set<std::string> visibleSet;
    for (const auto &w : catalog.worlds()) {
        if (w.hidden) continue;
        if (w.usesCompute() && !allowCompute) continue;
        allVisible.push_back(w.id);
        visibleSet.insert(w.id);
    }
    if (allVisible.empty()) return allVisible;

    if (cfg.playlist == "favorites" && !cfg.favorites.empty()) {
        std::vector<std::string> favs;
        for (const auto &id : cfg.favorites) {
            if (visibleSet.count(id)) favs.push_back(id);
        }
        if (!favs.empty()) return favs;
    }

    if (cfg.playlist == "day_arc") {
        auto arcPool = dayArcWorldsForHour(paths, visibleSet);
        if (!arcPool.empty()) return arcPool;
    }

    if (!cfg.playlist.empty() && cfg.playlist != "all" && cfg.playlist != "day_arc") {
        QFile mf(QDir(paths.repoRoot).filePath(QStringLiteral("data/studio_metadata.json")));
        if (mf.open(QIODevice::ReadOnly)) {
            const QJsonObject root = QJsonDocument::fromJson(mf.readAll()).object();
            const QStringList listKeys = {QStringLiteral("playlists"), QStringLiteral("mood_collections")};
            for (const QString &key : listKeys) {
                for (const QJsonValue &v : root.value(key).toArray()) {
                    const QJsonObject mo = v.toObject();
                    if (mo.value(QStringLiteral("id")).toString().toStdString() == cfg.playlist) {
                        std::vector<std::string> subset;
                        for (const QJsonValue &wid : mo.value(QStringLiteral("worlds")).toArray()) {
                            const std::string id = wid.toString().toStdString();
                            if (visibleSet.count(id)) subset.push_back(id);
                        }
                        if (!subset.empty()) return subset;
                    }
                }
            }
        }
    }

    return allVisible;
}

static std::string pickNextWorld(const Paths &paths,
                                 const std::vector<std::string> &pool,
                                 const std::string &currentId,
                                 const std::string &order,
                                 std::mt19937 &rng) {
    if (pool.empty()) return currentId;
    if (pool.size() == 1) return pool.front();

    if (order == "day_arc") {
        std::unordered_set<std::string> poolSet(pool.begin(), pool.end());
        auto arcPool = dayArcWorldsForHour(paths, poolSet);
        const auto &activePool = arcPool.empty() ? pool : arcPool;
        std::vector<std::string> candidates;
        candidates.reserve(activePool.size());
        for (const auto &id : activePool) {
            if (id != currentId) candidates.push_back(id);
        }
        if (!candidates.empty()) {
            std::uniform_int_distribution<size_t> dist(0, candidates.size() - 1);
            return candidates[dist(rng)];
        }
    }

    if (order == "random") {
        std::vector<std::string> candidates;
        candidates.reserve(pool.size());
        for (const auto &id : pool) {
            if (id != currentId) candidates.push_back(id);
        }
        if (candidates.empty()) return pool.front();
        std::uniform_int_distribution<size_t> dist(0, candidates.size() - 1);
        return candidates[dist(rng)];
    }

    // sequential (default fallback)
    for (size_t i = 0; i < pool.size(); ++i) {
        if (pool[i] == currentId) return pool[(i + 1) % pool.size()];
    }
    return pool.front();
}

} // namespace

int main(int argc, char *argv[]) {
    std::signal(SIGTERM, handleTermSignal);
    std::signal(SIGINT, handleTermSignal);

    // Lightweight tolerant flag parser so legacy CLI passthrough flags never crash lull-stage
    bool wantHelp = false, wantVersion = false, wantList = false, wantProbeWp = false;
    bool wantSaver = false, wantWallpaper = false, wantAmbient = false, wantWindowed = false;
    bool wantGenThumbs = false, wantForceThumbs = false, noAudio = false, wantExportMp4 = false;
    QString worldArg, worldsDirArg, qualityArg, clockModeArg, captureWorld, outPath = QStringLiteral("capture.png");
    QString timesCsv, multiMonArg, pairWorldArg, orderArg, playlistArg;
    int targetFps = 0, minutesArg = -1, capW = 1920, capH = 1080, capFrames = 10;
    double benchSec = 0.0, exportSeconds = 15.0;

    for (int i = 1; i < argc; ++i) {
        const QString a = QString::fromLocal8Bit(argv[i]);
        auto nextVal = [&]() -> QString { return (i + 1 < argc) ? QString::fromLocal8Bit(argv[++i]) : QString(); };

        if (a == QStringLiteral("-h") || a == QStringLiteral("--help")) wantHelp = true;
        else if (a == QStringLiteral("-V") || a == QStringLiteral("--version")) wantVersion = true;
        else if (a == QStringLiteral("--list")) wantList = true;
        else if (a == QStringLiteral("--probe-wallpaper")) wantProbeWp = true;
        else if (a == QStringLiteral("--saver") || a.toLower() == QStringLiteral("/s") || a == QStringLiteral("-s")) wantSaver = true;
        else if (a.toLower().startsWith(QStringLiteral("/c"))) {
            // Windows Screensaver Settings dialog (/c): open Lull Studio
            QGuiApplication tmpApp(argc, argv);
            const QDir appDir(QCoreApplication::applicationDirPath());
            const QStringList candidates = {
                appDir.filePath(QStringLiteral("lull-studio.exe")),
                appDir.filePath(QStringLiteral("qt_studio/bin/lull-studio.exe")),
            };
            for (const QString &studioBin : candidates) {
                if (QFileInfo::exists(studioBin)) {
                    QProcess::startDetached(studioBin, {});
                    break;
                }
            }
            return 0;
        }
        else if (a.toLower() == QStringLiteral("/p") || a.toLower().startsWith(QStringLiteral("/p:"))) {
            // Windows Screen Saver Settings mini-preview (/p <hwnd>): exit cleanly instead of opening a stray window
            return 0;
        }
        else if (a == QStringLiteral("--wallpaper")) wantWallpaper = true;
        else if (a == QStringLiteral("--ambient")) wantAmbient = true;
        else if (a == QStringLiteral("--windowed")) wantWindowed = true;
        else if (a == QStringLiteral("--gen-thumbs")) wantGenThumbs = true;
        else if (a == QStringLiteral("--force-thumbs")) { wantGenThumbs = true; wantForceThumbs = true; }
        else if (a == QStringLiteral("--no-audio") || a == QStringLiteral("--no-sound")) noAudio = true;
        else if (a == QStringLiteral("--world") || a == QStringLiteral("--scene")) worldArg = nextVal();
        else if (a == QStringLiteral("--worlds-dir")) worldsDirArg = nextVal();
        else if (a == QStringLiteral("--fps")) targetFps = nextVal().toInt();
        else if (a == QStringLiteral("--minutes")) minutesArg = nextVal().toInt();
        else if (a == QStringLiteral("--order")) orderArg = nextVal();
        else if (a == QStringLiteral("--playlist")) playlistArg = nextVal();
        else if (a == QStringLiteral("--render-quality")) qualityArg = nextVal();
        else if (a == QStringLiteral("--clock-mode")) clockModeArg = nextVal();
        else if (a == QStringLiteral("--multi-monitor")) multiMonArg = nextVal();
        else if (a == QStringLiteral("--pair-world")) pairWorldArg = nextVal();
        else if (a == QStringLiteral("--bench")) benchSec = nextVal().toDouble();
        else if (a == QStringLiteral("--headless-capture")) captureWorld = nextVal();
        else if (a == QStringLiteral("--export-png")) { outPath = nextVal(); if (captureWorld.isEmpty()) captureWorld = worldArg.isEmpty() ? QStringLiteral("rainroom") : worldArg; }
        else if (a == QStringLiteral("--export-mp4")) { wantExportMp4 = true; outPath = nextVal(); if (captureWorld.isEmpty()) captureWorld = worldArg.isEmpty() ? QStringLiteral("rainroom") : worldArg; }
        else if (a == QStringLiteral("--seconds")) exportSeconds = nextVal().toDouble();
        else if (a == QStringLiteral("--out")) outPath = nextVal();
        else if (a == QStringLiteral("--times")) timesCsv = nextVal();
        else if (a == QStringLiteral("--width")) capW = nextVal().toInt();
        else if (a == QStringLiteral("--height")) capH = nextVal().toInt();
        else if (a == QStringLiteral("--frames")) capFrames = nextVal().toInt();
        else if (a == QStringLiteral("--res")) {
            const QStringList wh = nextVal().toLower().split('x');
            if (wh.size() == 2) { capW = wh[0].toInt(); capH = wh[1].toInt(); }
        }
    }

    if (wantHelp) {
        std::printf("Usage: lull-stage [--saver|--wallpaper|--ambient|--windowed] [--world ID] [--headless-capture ID] [--export-png PATH] [--export-mp4 PATH --seconds SEC --fps FPS] [--gen-thumbs] [--probe-wallpaper] [--list] [--version]\n");
        return 0;
    }

    if (wantProbeWp) {
        const auto caps = lull::platform::probeCapabilities();
        const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP");
        QJsonObject o{
            {QStringLiteral("supported"), caps.wallpaperSupported},
            {QStringLiteral("session"), QString::fromStdString(caps.sessionName)},
            {QStringLiteral("os"), QString::fromStdString(caps.osName)},
            {QStringLiteral("compositor"), desktop},
        };
        std::printf("%s\n", QJsonDocument(o).toJson(QJsonDocument::Compact).constData());
        return 0;
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("lull-stage"));
    app.setOrganizationName(QStringLiteral("Lull"));

    const Paths paths = resolvePaths(worldsDirArg);

    if (wantVersion) {
        QFile vf(QDir(paths.repoRoot).filePath(QStringLiteral("VERSION")));
        QString ver = QStringLiteral("2.0.6");
        if (vf.open(QIODevice::ReadOnly)) ver = QString::fromUtf8(vf.readAll()).trimmed();
        std::printf("lull-stage (QRhi C++20) %s\n", ver.toUtf8().constData());
        return 0;
    }

    if (wantList) {
        lull::WorldCatalog cat;
        cat.loadFromDirectory(paths.worldsDir.toStdString());
        for (const auto &w : cat.worlds()) {
            if (!w.hidden) std::printf("%s\t%s\n", w.id.c_str(), w.name.c_str());
        }
        return 0;
    }

    lull::StudioSettings cfg = lull::ConfigStore::loadStudioSettings();
    if (minutesArg >= 0) cfg.minutes = minutesArg;
    if (!orderArg.isEmpty()) cfg.order = orderArg.toStdString();
    if (!playlistArg.isEmpty()) cfg.playlist = playlistArg.toStdString();
    if (!qualityArg.isEmpty()) cfg.renderQuality = qualityArg.toStdString();
    if (!multiMonArg.isEmpty()) cfg.multiMonitor = multiMonArg.toStdString();
    if (!pairWorldArg.isEmpty()) cfg.pairWorld = pairWorldArg.toStdString();
    if (!clockModeArg.isEmpty()) {
        cfg.clockMode = clockModeArg.toStdString();
        cfg.showClock = (cfg.clockMode != "off");
    }

    if (wantExportMp4) {
        const QString mp4World = !captureWorld.isEmpty() ? captureWorld
            : (!worldArg.isEmpty() ? worldArg : QStringLiteral("rainroom"));
        return runHeadlessMp4Export(paths, mp4World, outPath, capW, capH, exportSeconds,
                                    targetFps > 0 ? targetFps : 60, capFrames, cfg);
    }

    if (!captureWorld.isEmpty()) {
        return runHeadlessCapture(paths, captureWorld, outPath, timesCsv, capW, capH, capFrames, cfg);
    }

    if (wantGenThumbs) {
        return runGenThumbs(paths, wantForceThumbs);
    }

    if (wantAmbient) {
        return runAmbientDaemon(paths, worldArg, cfg);
    }

    StageWindow::Mode mode = StageWindow::Mode::Windowed;
    if (wantSaver) mode = StageWindow::Mode::Saver;
    else if (wantWallpaper) mode = StageWindow::Mode::Wallpaper;

    // Immediately pause any running live wallpaper while the fullscreen screensaver is active
    if (mode == StageWindow::Mode::Saver) {
        notifyWallpaperSaverState(true);
    }

    // Live desktop wallpaper is always silent by default (Background ambient audio handles 24/7 sound)
    const bool enableAudio = (mode != StageWindow::Mode::Wallpaper) && !noAudio &&
                             (std::getenv("LULL_STAGE_NO_AUDIO") == nullptr) &&
                             (std::getenv("LULL_STUDIO_NO_AUDIO") == nullptr);

    std::mt19937 rotRng(static_cast<uint32_t>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count() ^
        static_cast<uint64_t>(QCoreApplication::applicationPid())));

    // When auto-idle/saver launches without an explicit --world and Shuffle is on,
    // start on a fresh random world from the active playlist instead of always repeating cfg.world.
    QString initialWorldArg = worldArg;
    if (mode == StageWindow::Mode::Saver && initialWorldArg.isEmpty() && cfg.order == "random") {
        lull::WorldCatalog startCat;
        startCat.loadFromDirectory(paths.worldsDir.toStdString());
        const auto startPool = buildRotationPool(paths, startCat, cfg, true);
        if (startPool.size() > 1) {
            initialWorldArg = QString::fromStdString(pickNextWorld(paths, startPool, cfg.world, "random", rotRng));
        }
    }

    // Multi-Monitor Companion Mode: primary_only | mirror | pair | span
    std::vector<std::unique_ptr<StageWindow>> windows;
    const QList<QScreen *> screens = QGuiApplication::screens();
    QScreen *primary = QGuiApplication::primaryScreen();
    const bool allowMulti = (mode == StageWindow::Mode::Saver || mode == StageWindow::Mode::Wallpaper) &&
                            !wantWindowed && screens.size() > 1;

    // Cap high-refresh-rate displays / silent pacing when --fps wasn't explicitly provided.
    // On standard 60Hz monitors in active fullscreen/whisper mode, keep pure VSync (0) to avoid timer judder.
    auto resolveEffectiveFps = [&](QScreen *scr) -> int {
        if (targetFps > 0) return targetFps;
        const int maxFps = std::clamp(cfg.fps > 0 ? cfg.fps : 60, 15, 240);
        const int ecoFps = std::clamp(cfg.ecoFps > 0 ? cfg.ecoFps : 30, 5, 60);
        const int cap = (cfg.pacing == "silent") ? ecoFps : maxFps;
        const double hz = (scr && scr->refreshRate() > 10.0) ? scr->refreshRate() : 60.0;
        return (hz > static_cast<double>(cap) + 5.0) ? cap : 0;
    };

    if (allowMulti && cfg.multiMonitor == "span") {
        QRect spanRect;
        for (QScreen *s : screens) spanRect = spanRect.united(s->geometry());
        auto w = std::make_unique<StageWindow>(
            paths, mode, wantWindowed, initialWorldArg, cfg, resolveEffectiveFps(primary), enableAudio, true, primary, spanRect);
        if (w->initFailed()) return w->exitCode() != 0 ? w->exitCode() : 2;
        w->startPresentation();
        windows.push_back(std::move(w));
    } else if (allowMulti && (cfg.multiMonitor == "mirror" || cfg.multiMonitor == "pair")) {
        const QString primaryWorld = !initialWorldArg.isEmpty() ? initialWorldArg
            : (!cfg.world.empty() ? QString::fromStdString(cfg.world) : QStringLiteral("rainroom"));
        QString companionWorld = primaryWorld;
        if (cfg.multiMonitor == "pair") {
            companionWorld = !cfg.pairWorld.empty()
                ? QString::fromStdString(cfg.pairWorld)
                : (primaryWorld == QStringLiteral("pelagic") ? QStringLiteral("stratos") : QStringLiteral("pelagic"));
        }

        for (QScreen *s : screens) {
            const bool isPrimary = (s == primary);
            auto w = std::make_unique<StageWindow>(
                paths, mode, wantWindowed, isPrimary ? primaryWorld : companionWorld,
                cfg, resolveEffectiveFps(s), isPrimary && enableAudio, isPrimary, s);
            if (w->initFailed()) {
                if (isPrimary) return w->exitCode() != 0 ? w->exitCode() : 2;
                continue;
            }
            w->startPresentation();
            windows.push_back(std::move(w));
        }
    } else {
        auto w = std::make_unique<StageWindow>(
            paths, mode, wantWindowed, initialWorldArg, cfg, resolveEffectiveFps(primary), enableAudio, true, primary);
        if (w->initFailed()) return w->exitCode() != 0 ? w->exitCode() : 2;
        w->startPresentation();
        windows.push_back(std::move(w));
    }

    // Automatic world rotation for screensaver & live wallpaper modes (respects studio.toml minutes/order/playlist)
    QTimer rotateTimer;
    if ((mode == StageWindow::Mode::Saver || mode == StageWindow::Mode::Wallpaper) && !windows.empty()) {
        auto computeIntervalMs = [](int mins) -> int {
            if (const char *envSec = std::getenv("LULL_ROTATE_SECONDS")) {
                const int sec = std::atoi(envSec);
                if (sec > 0) return sec * 1000;
            }
            return mins > 0 ? mins * 60 * 1000 : 0;
        };
        const int initMs = computeIntervalMs(cfg.minutes);
        if (initMs > 0) {
            rotateTimer.setInterval(initMs);
            QObject::connect(&rotateTimer, &QTimer::timeout, &app, [&]() {
                const lull::StudioSettings liveCfg = lull::ConfigStore::loadStudioSettings();
                const int nextMs = computeIntervalMs(liveCfg.minutes);
                if (nextMs <= 0) return;
                if (nextMs != rotateTimer.interval()) rotateTimer.setInterval(nextMs);

                StageWindow *primaryWin = windows.front().get();
                if (!primaryWin) return;
                // Skip rotating/recompiling shaders while all wallpaper windows are paused behind fullscreen/saver
                if (mode == StageWindow::Mode::Wallpaper) {
                    bool anyActive = false;
                    for (const auto &w : windows) {
                        if (w && !w->isRenderPaused()) { anyActive = true; break; }
                    }
                    if (!anyActive) return;
                }
                const auto pool = buildRotationPool(paths, primaryWin->catalog(), liveCfg, primaryWin->supportsCompute());
                if (pool.size() <= 1) return;

                const std::string order = !liveCfg.order.empty() ? liveCfg.order
                    : (liveCfg.dayArc ? std::string("day_arc") : std::string("random"));
                const std::string nextPrimary = pickNextWorld(paths, pool, primaryWin->activeWorld(), order, rotRng);
                if (windows.size() == 1 || liveCfg.multiMonitor == "mirror") {
                    for (auto &w : windows) {
                        if (w) w->switchWorld(nextPrimary, false);
                    }
                } else {
                    primaryWin->switchWorld(nextPrimary, false);
                    for (size_t i = 1; i < windows.size(); ++i) {
                        if (!windows[i]) continue;
                        const std::string nextSec = pickNextWorld(paths, pool, nextPrimary, "random", rotRng);
                        windows[i]->switchWorld(nextSec, false);
                    }
                }
            });
            rotateTimer.start();
        }
    }

    if (mode == StageWindow::Mode::Saver && windows.size() > 1) {
        auto dismissAll = [&windows]() {
            for (auto &w : windows) {
                if (w) w->triggerDismiss();
            }
        };
        for (auto &w : windows) {
            if (w) w->setDismissCallback(dismissAll);
        }
    }

    if (mode == StageWindow::Mode::Wallpaper && windows.size() > 1) {
        auto setAllSaverPaused = [&windows](bool paused) {
            for (auto &w : windows) {
                if (w) w->setSaverPaused(paused);
            }
        };
        for (auto &w : windows) {
            if (w) w->setSaverPauseCallback(setAllSaverPaused);
        }
    }

    if (benchSec > 0.0 && !windows.empty()) {
        StageWindow *primaryWin = windows.front().get();
        QTimer::singleShot(static_cast<int>(benchSec * 1000.0), &app, [&, primaryWin]() {
            const auto t = primaryWin->telemetry();
            std::printf("STAGE_BENCH fps=%.1f cpu_ms=%.2f scene=%dx%d viewport=%dx%d scale=%.2f backend=\"%s (%s)\"\n",
                        primaryWin->fpsEma(), t.frameMs, t.sceneWidth, t.sceneHeight,
                        t.viewportWidth, t.viewportHeight, t.dynamicScale,
                        t.backendName.c_str(), t.gpuName.c_str());
            std::fflush(stdout);
            app.quit();
        });
    }

    const int rc = app.exec();
    if (mode == StageWindow::Mode::Saver) {
        notifyWallpaperSaverState(false);
    }
    return rc;
}
