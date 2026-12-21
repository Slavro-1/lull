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

#include <algorithm>
#include <cstdio>
#include <sysexits.h>

namespace {

QString resolveRepoRoot() {
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 5; ++i) {
        if (dir.exists(QStringLiteral("lull_app")) && dir.exists(QStringLiteral("worlds"))) {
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
    const QString iconPath = repoRoot + QStringLiteral("/assets/icons/lull.svg");
    if (QFileInfo::exists(iconPath)) {
        app.setWindowIcon(QIcon(iconPath));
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

    // NVIDIA GLX can return exactly 3.3 even on a 4.6 GPU. Probe before
    // creating the Quick window, keeping the baseline for older drivers.
    bool useOpenGL = false;
    if (qgetenv("QT_QUICK_BACKEND") != "software") {
        for (int version : {46, 45, 43, 33}) {
            QOpenGLContext probe;
            QSurfaceFormat requested = fmt;
            requested.setVersion(version / 10, version % 10);
            probe.setFormat(requested);
            if (probe.create() && !probe.isOpenGLES() &&
                probe.format().version() >= requested.version()) {
                QSurfaceFormat::setDefaultFormat(requested);
                useOpenGL = true;
                break;
            }
        }
    }

    QQuickWindow::setGraphicsApi(useOpenGL ? QSGRendererInterface::OpenGL : QSGRendererInterface::Software);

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
    engine.rootContext()->setContextProperty(QStringLiteral("studioSoftwareFallback"), !useOpenGL);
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
    if (useOpenGL) springClock.attachWindow(window);
    activityFilter.attachTo(window);
    studio.attachRuntime(window, useOpenGL ? canvas : nullptr, &springClock);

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
            std::printf("BENCH present_fps=%.1f p50_ms=%.2f p95_ms=%.2f p99_ms=%.2f spring_steps_s=%.1f world_fps=%.1f gpu_ms=%.2f gl=\"%s\"\n",
                        springClock.presentFps(),
                        springClock.p50Ms(),
                        springClock.p95Ms(),
                        springClock.p99Ms(),
                        springClock.springStepsPerSec(),
                        canvas ? canvas->worldFps() : 0.0,
                        st.value(QStringLiteral("gpu_ms"), 0.0).toDouble(),
                        st.value(QStringLiteral("gl_version")).toString().toUtf8().constData());
            std::fflush(stdout);
            app.quit();
        });
    }

    return app.exec();
}
