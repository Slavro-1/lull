#include "LullCanvasItem.h"
#include "SpringSolver.h"
#include "StudioController.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QOpenGLContext>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QSurfaceFormat>
#include <QTimer>
#include <QUrl>
#if QT_CONFIG(vulkan)
#include <QVulkanInstance>
#include <rhi/qrhi.h>
#endif

#include <algorithm>
#include <cstdio>
#ifndef _WIN32
#include <sysexits.h>
#else
#ifndef EX_CONFIG
#define EX_CONFIG 78
#endif
#endif

namespace {

QString resolveRepoRoot() {
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 5; ++i) {
        if (dir.exists(QStringLiteral("worlds")) &&
            (dir.exists(QStringLiteral("data")) || dir.exists(QStringLiteral("lull_app")))) {
            return dir.absolutePath();
        }
        dir.cdUp();
    }
    if (QDir(QStringLiteral("/usr/lib/lull/lull_app")).exists()) return QStringLiteral("/usr/lib/lull");
    if (QDir(QStringLiteral("/usr/local/lib/lull/lull_app")).exists()) return QStringLiteral("/usr/local/lib/lull");
    return QDir::currentPath();
}

} // namespace

int main(int argc, char *argv[]) {
    /* Force Qt Quick OpenGL RHI backend with Desktop OpenGL 3.3+ Core BEFORE QGuiApplication. */

    QSurfaceFormat fmt;
    fmt.setRenderableType(QSurfaceFormat::OpenGL);
    fmt.setVersion(3, 3);
    fmt.setProfile(QSurfaceFormat::CoreProfile);
    fmt.setSwapBehavior(QSurfaceFormat::DoubleBuffer);
    fmt.setSwapInterval(1);
    QSurfaceFormat::setDefaultFormat(fmt);

    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Lull"));
    app.setOrganizationName(QStringLiteral("Lull"));
    app.setDesktopFileName(QStringLiteral("lull"));

    const QString repoRoot = resolveRepoRoot();
    if (!qEnvironmentVariableIsSet("LULL_SOUNDFONT")) {
        const QString sfPath = repoRoot + QStringLiteral("/data/lull_instruments.sf2");
        if (QFileInfo::exists(sfPath)) {
            qputenv("LULL_SOUNDFONT", sfPath.toUtf8());
        }
    }
    const QStringList iconCandidates = {
        repoRoot + QStringLiteral("/lull.ico"),
        repoRoot + QStringLiteral("/assets/icons/lull-512.png"),
        QDir(repoRoot).filePath(QStringLiteral("../../share/icons/hicolor/512x512/apps/lull.png")),
        QStringLiteral("/usr/share/icons/hicolor/512x512/apps/lull.png"),
        repoRoot + QStringLiteral("/assets/icons/lull.svg"),
        QDir(repoRoot).filePath(QStringLiteral("../../share/icons/hicolor/scalable/apps/lull.svg")),
        QStringLiteral("/usr/share/icons/hicolor/scalable/apps/lull.svg"),
    };
    QIcon appIcon;
    for (const QString &cand : iconCandidates) {
        if (QFileInfo::exists(cand)) {
            QIcon loaded(cand);
            if (!loaded.isNull()) {
                appIcon = loaded;
                break;
            }
        }
    }
    if (appIcon.isNull()) {
        appIcon = QIcon::fromTheme(QStringLiteral("lull"));
    }
    if (!appIcon.isNull()) {
        app.setWindowIcon(appIcon);
    }

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption worldOpt(QStringLiteral("world"), QStringLiteral("Initial world ID"), QStringLiteral("id"), QString());
    QCommandLineOption tourOpt(QStringLiteral("tour"), QStringLiteral("Show welcome whisper on launch"));
    QCommandLineOption noTourOpt(QStringLiteral("no-tour"), QStringLiteral("Suppress welcome whisper on launch"));
    QCommandLineOption windowedOpt(QStringLiteral("windowed"), QStringLiteral("Force windowed launch"));
    QCommandLineOption fullscreenOpt(QStringLiteral("fullscreen"), QStringLiteral("Launch fullscreen"));
    QCommandLineOption metricsOpt(QStringLiteral("metrics"), QStringLiteral("Show 144 Hz performance telemetry pill"));
    QCommandLineOption benchOpt(QStringLiteral("bench"), QStringLiteral("Exit after N seconds and print metrics"), QStringLiteral("sec"), QStringLiteral("0"));
    parser.addOption(worldOpt);
    parser.addOption(tourOpt);
    parser.addOption(noTourOpt);
    parser.addOption(windowedOpt);
    parser.addOption(fullscreenOpt);
    parser.addOption(metricsOpt);
    parser.addOption(benchOpt);
    parser.process(app);

    int tourOverride = -1;
    if (parser.isSet(tourOpt)) tourOverride = 1;
    else if (parser.isSet(noTourOpt)) tourOverride = 0;

    /* Select modern native QRhi backend per OS:
     *   - Windows: Direct3D 12 (fallback OpenGL/Software)
     *   - macOS:   Metal
     *   - Linux:   Vulkan when available (fallback OpenGL/Software)
     * Override with LULL_RHI_BACKEND=vulkan|d3d12|metal|opengl|software.
     */
    const QString forcedBackend = qEnvironmentVariable("LULL_RHI_BACKEND").trimmed().toLower();
    const bool wantSoftware = (qgetenv("QT_QUICK_BACKEND") == "software") || (forcedBackend == QStringLiteral("software"));
    const bool forceMesaGl = qEnvironmentVariableIsSet("LIBGL_ALWAYS_SOFTWARE") ||
                             qEnvironmentVariableIsSet("MESA_GL_VERSION_OVERRIDE");

    auto probeDesktopOpenGL = [&]() -> bool {
        for (int version : {46, 45, 43, 33}) {
            QOpenGLContext probe;
            QSurfaceFormat requested = fmt;
            requested.setVersion(version / 10, version % 10);
            probe.setFormat(requested);
            if (probe.create() && !probe.isOpenGLES() &&
                probe.format().version() >= requested.version()) {
                QSurfaceFormat::setDefaultFormat(requested);
                return true;
            }
        }
        return false;
    };

    if (wantSoftware) {
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
    } else if (forcedBackend == QStringLiteral("opengl") || (forcedBackend.isEmpty() && forceMesaGl)) {
        const bool glOk = probeDesktopOpenGL();
        QQuickWindow::setGraphicsApi(glOk ? QSGRendererInterface::OpenGL : QSGRendererInterface::Software);
    } else if (forcedBackend == QStringLiteral("vulkan")) {
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Vulkan);
#if defined(Q_OS_WIN)
    } else if (forcedBackend.isEmpty() || forcedBackend == QStringLiteral("d3d12")) {
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Direct3D12);
#elif defined(Q_OS_MACOS)
    } else if (forcedBackend.isEmpty() || forcedBackend == QStringLiteral("metal")) {
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Metal);
#else
    } else {
        bool vulkanOk = false;
#if QT_CONFIG(vulkan)
        QVulkanInstance probeVk;
        if (probeVk.create()) {
            QRhiVulkanInitParams vkParams;
            vkParams.inst = &probeVk;
            std::unique_ptr<QRhi> probeRhi(QRhi::create(QRhi::Vulkan, &vkParams));
            if (probeRhi) {
                const QByteArray dev = probeRhi->driverInfo().deviceName.toLower();
                bool incomplete = false;
                for (const char *needle : {"ivybridge", "ivy bridge", "(ivb", "hd graphics 4000", "hd graphics 2500",
                                           "haswell", "(hsw", "baytrail", "(byt", "llvmpipe"}) {
                    if (dev.contains(needle)) { incomplete = true; break; }
                }
                vulkanOk = !incomplete;
                probeRhi.reset();
            }
            probeVk.destroy();
        }
#endif
        if (vulkanOk) {
            QQuickWindow::setGraphicsApi(QSGRendererInterface::Vulkan);
        } else {
            const bool glOk = probeDesktopOpenGL();
            QQuickWindow::setGraphicsApi(glOk ? QSGRendererInterface::OpenGL : QSGRendererInterface::Software);
        }
#endif
    }

    qmlRegisterType<LullCanvasItem>("LullStudio", 1, 0, "LullCanvas");
    qmlRegisterType<SpringValue>("LullStudio", 1, 0, "SpringValue");

    SpringClock springClock;
    WindowActivityFilter activityFilter;
    StudioController studio(repoRoot, parser.value(worldOpt), tourOverride);
    studio.startBridgeAndLoadSync();

    const QVariantMap cfg = studio.settings();
    const int initW = std::clamp(cfg.value(QStringLiteral("window_w"), 1280).toInt(), 640, 3840);
    const int initH = std::clamp(cfg.value(QStringLiteral("window_h"), 720).toInt(), 400, 2160);
    const bool initMax = !parser.isSet(windowedOpt) && cfg.value(QStringLiteral("window_maximized"), false).toBool();
    const bool initFs = parser.isSet(fullscreenOpt) ||
                        (!parser.isSet(windowedOpt) && cfg.value(QStringLiteral("window_fullscreen"), false).toBool());

    const QString qtStudioDir = repoRoot + QStringLiteral("/qt_studio");
    const QString qmlRoot = qtStudioDir + QStringLiteral("/qml");
    const QString shaderRoot = qtStudioDir + QStringLiteral("/shaders");

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("lull-art"), studio.mediaService()->createImageProvider());
    engine.rootContext()->setContextProperty(QStringLiteral("studio"), &studio);
    engine.rootContext()->setContextProperty(QStringLiteral("springClock"), &springClock);
    engine.rootContext()->setContextProperty(QStringLiteral("windowActivity"), &activityFilter);
    engine.rootContext()->setContextProperty(QStringLiteral("shaderDirUrl"), QUrl::fromLocalFile(shaderRoot).toString());
    engine.rootContext()->setContextProperty(QStringLiteral("initialWidth"), initW);
    engine.rootContext()->setContextProperty(QStringLiteral("initialHeight"), initH);
    engine.rootContext()->setContextProperty(QStringLiteral("studioSoftwareFallback"), wantSoftware);
    engine.rootContext()->setContextProperty(QStringLiteral("initialShowMetrics"), parser.isSet(metricsOpt));

    const QUrl mainUrl = QUrl::fromLocalFile(qmlRoot + QStringLiteral("/main.qml"));
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreated, &app,
        [mainUrl](QObject *obj, const QUrl &objUrl) {
            if (!obj && mainUrl == objUrl) QCoreApplication::exit(1);
        },
        Qt::QueuedConnection);
    engine.load(mainUrl);

    if (engine.rootObjects().isEmpty()) return 1;
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (!window) return 1;
    QObject::connect(window, &QQuickWindow::sceneGraphError, &app,
                     [](QQuickWindow::SceneGraphError, const QString &message) {
                         qCritical("lull-studio: %s", qPrintable(message));
                         QCoreApplication::exit(EX_CONFIG);
                     }, Qt::QueuedConnection);

    auto *canvas = window->findChild<LullCanvasItem *>(QStringLiteral("lullCanvas"));
    if (!wantSoftware) springClock.attachWindow(window);
    activityFilter.attachTo(window);
    studio.attachRuntime(window, !wantSoftware ? canvas : nullptr, &springClock);

    if (initFs) window->showFullScreen();
    else if (initMax) window->showMaximized();
    else window->show();

    QObject::connect(&springClock, &SpringClock::frameTick, window, [window]() {
        if (window->isVisible() && !(window->windowStates() & Qt::WindowMinimized)) {
            window->update();
        }
    });

    QObject::connect(&app, &QCoreApplication::aboutToQuit, &studio,
                     &StudioController::saveWindowGeometryAndShutdown);

    const double benchSec = parser.value(benchOpt).toDouble();
    if (benchSec > 0.0) {
        QTimer::singleShot(static_cast<int>(benchSec * 1000.0), &app, [&]() {
            const QVariantMap st = studio.engineStatus();
            std::printf("BENCH present_fps=%.1f p50_ms=%.2f p95_ms=%.2f p99_ms=%.2f spring_steps_s=%.1f world_fps=%.1f cpu_ms=%.2f scene=%dx%d viewport=%dx%d scale=%.2f audio=%s gl=\"%s\"\n",
                        springClock.presentFps(),
                        springClock.p50Ms(),
                        springClock.p95Ms(),
                        springClock.p99Ms(),
                        springClock.springStepsPerSec(),
                        canvas ? canvas->worldFps() : 0.0,
                        st.value(QStringLiteral("gpu_ms"), 0.0).toDouble(),
                        st.value(QStringLiteral("scene_w"), 0).toInt(),
                        st.value(QStringLiteral("scene_h"), 0).toInt(),
                        st.value(QStringLiteral("viewport_w"), 0).toInt(),
                        st.value(QStringLiteral("viewport_h"), 0).toInt(),
                        st.value(QStringLiteral("dynamic_scale"), 1.0).toDouble(),
                        st.value(QStringLiteral("audio_source"), QStringLiteral("off")).toString().toUtf8().constData(),
                        st.value(QStringLiteral("gl_version")).toString().toUtf8().constData());
            std::fflush(stdout);
            app.quit();
        });
    }

    return app.exec();
}
