#include "StudioController.h"

#include "LullCanvasItem.h"
#include "SpringSolver.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QCursor>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QProcessEnvironment>
#include <QRandomGenerator>
#include <QSet>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <sys/stat.h>

extern "C" void lull_engine_set_studio_media_playing(int);

namespace {

QVariantMap makeItem(const QString &id, const QString &label, const QString &desc = QString(),
                     const QString &glyph = QString()) {
    QVariantMap m;
    m.insert(QStringLiteral("id"), id);
    m.insert(QStringLiteral("label"), label);
    if (!desc.isEmpty()) m.insert(QStringLiteral("desc"), desc);
    if (!glyph.isEmpty()) m.insert(QStringLiteral("glyph"), glyph);
    return m;
}

QString normalizeSoundAlias(const QString &raw) {
    const QString k = raw.trimmed().toLower();
    static const QMap<QString, QString> kAliases = {
        {QStringLiteral("vinyl"), QStringLiteral("vinyl_jazz")},
        {QStringLiteral("jazz"), QStringLiteral("vinyl_jazz")},
        {QStringLiteral("rain"), QStringLiteral("window_rain")},
        {QStringLiteral("rain_window"), QStringLiteral("window_rain")},
        {QStringLiteral("ocean"), QStringLiteral("deep_swell")},
        {QStringLiteral("hearth"), QStringLiteral("hearth_alcove")},
        {QStringLiteral("wind"), QStringLiteral("stratos_air")},
        {QStringLiteral("chimes"), QStringLiteral("porcelain")},
        {QStringLiteral("night"), QStringLiteral("orchard_dusk")},
    };
    return kAliases.value(k, k);
}

QStringList moodMembers(const QString &moodId) {
    if (moodId == QStringLiteral("curated"))
        return {QStringLiteral("rainroom"), QStringLiteral("hifi"), QStringLiteral("alcove"),
                QStringLiteral("sumi"), QStringLiteral("aurora"), QStringLiteral("mycelium")};
    if (moodId == QStringLiteral("cozy"))
        return {QStringLiteral("rainroom"), QStringLiteral("hifi"), QStringLiteral("alcove"),
                QStringLiteral("yukimi"), QStringLiteral("calyx"), QStringLiteral("greenhouse")};
    if (moodId == QStringLiteral("focus"))
        return {QStringLiteral("sumi"), QStringLiteral("counterform"), QStringLiteral("selvedge"),
                QStringLiteral("cistern"), QStringLiteral("carillon"), QStringLiteral("iris")};
    if (moodId == QStringLiteral("night"))
        return {QStringLiteral("observatory"), QStringLiteral("vesper"), QStringLiteral("aurora"),
                QStringLiteral("cydippe"), QStringLiteral("pelagic"), QStringLiteral("aerostat")};
    if (moodId == QStringLiteral("organic"))
        return {QStringLiteral("mycelium"), QStringLiteral("chladni"), QStringLiteral("ferro"),
                QStringLiteral("coral"), QStringLiteral("prism"), QStringLiteral("stratos")};
    return {};
}

QStringList dayArcWorlds() {
    const int hr = QDateTime::currentDateTime().time().hour();
    if (hr >= 6 && hr < 12)
        return {QStringLiteral("sumi"), QStringLiteral("counterform"), QStringLiteral("cistern"),
                QStringLiteral("greenhouse"), QStringLiteral("carillon"), QStringLiteral("coral")};
    if (hr >= 12 && hr < 17)
        return {QStringLiteral("selvedge"), QStringLiteral("pelagic"), QStringLiteral("iris"),
                QStringLiteral("prism"), QStringLiteral("ferro"), QStringLiteral("chladni")};
    if (hr >= 17 && hr < 21)
        return {QStringLiteral("stratos"), QStringLiteral("aerostat"), QStringLiteral("alcove"),
                QStringLiteral("calyx"), QStringLiteral("yukimi"), QStringLiteral("mycelium")};
    return {QStringLiteral("observatory"), QStringLiteral("cydippe"), QStringLiteral("rainroom"),
            QStringLiteral("vesper"), QStringLiteral("aurora"), QStringLiteral("hifi")};
}

} // namespace

StudioController::StudioController(const QString &repoRoot,
                                   const QString &initialWorldArg,
                                   int tourOverride,
                                   QObject *parent)
    : QObject(parent),
      m_media(new MediaService(this)),
      m_repoRoot(repoRoot),
      m_initialWorldArg(initialWorldArg),
      m_tourOverride(tourOverride) {
    lull_engine_set_studio_media_playing(m_media->available() ? 0 : -1);
    connect(this, &StudioController::settingsChanged, this, &StudioController::mediaChanged);
    connect(m_media, &MediaService::progressChanged, this, &StudioController::mediaProgressChanged);
    connect(m_media, &MediaService::changed, this, [this] {
        lull_engine_set_studio_media_playing(m_media->available() ? int(mediaPlaying()) : -1);
        emit mediaChanged();
    });
    connect(this, &StudioController::settingsChanged, this, &StudioController::effectiveClockZoneChanged);
    connect(this, &StudioController::activeWorldChanged, this, &StudioController::effectiveClockZoneChanged);
    buildStaticCatalogs();
    m_lastRotateMs = QDateTime::currentMSecsSinceEpoch();

    m_saveDebounceTimer.setSingleShot(true);
    m_saveDebounceTimer.setInterval(220);
    connect(&m_saveDebounceTimer, &QTimer::timeout, this, &StudioController::onFlushPendingSaves);

    m_periodicTimer.setInterval(450);
    connect(&m_periodicTimer, &QTimer::timeout, this, &StudioController::onPeriodicTick);

    m_toastTimer.setSingleShot(true);
    connect(&m_toastTimer, &QTimer::timeout, this, [this]() {
        m_toastText.clear();
        emit toastChanged();
    });

    connect(&m_bridge, &QProcess::readyReadStandardOutput, this, &StudioController::onBridgeReadyRead);
}

StudioController::~StudioController() {
    setCursorHidden(false);
    m_ipcServer.close();
    if (!m_ipcSocketPath.isEmpty()) {
        QFile::remove(m_ipcSocketPath);
    }
    if (m_bridge.state() == QProcess::Running) {
        sendBridgeRequest(QJsonObject{{QStringLiteral("op"), QStringLiteral("quit")}});
        m_bridge.closeWriteChannel();
        if (!m_bridge.waitForFinished(700)) {
            m_bridge.terminate();
            m_bridge.waitForFinished(400);
        }
    }
}

void StudioController::buildStaticCatalogs() {
    m_moodCollections = {
        makeItem(QStringLiteral("all"), QStringLiteral("All")),
        makeItem(QStringLiteral("curated"), QStringLiteral("Curated")),
        makeItem(QStringLiteral("favorites"), QStringLiteral("Favorites")),
        makeItem(QStringLiteral("cozy"), QStringLiteral("Cozy")),
        makeItem(QStringLiteral("focus"), QStringLiteral("Focus")),
        makeItem(QStringLiteral("night"), QStringLiteral("Night")),
        makeItem(QStringLiteral("organic"), QStringLiteral("Living")),
    };

    auto addGroup = [this](const QString &title, const QVariantList &items) {
        QVariantMap g;
        g.insert(QStringLiteral("title"), title);
        g.insert(QStringLiteral("items"), items);
        m_soundGroups.append(g);
    };

    addGroup(QStringLiteral("Rain & Water"), {
        makeItem(QStringLiteral("window_rain"), QStringLiteral("Midnight Rain"), QStringLiteral("Soft rain on glass with distant city hush")),
        makeItem(QStringLiteral("glasshouse"), QStringLiteral("Glasshouse Mist"), QStringLiteral("Botanical mist and gentle leaf droplets")),
        makeItem(QStringLiteral("courtyard"), QStringLiteral("Courtyard Water"), QStringLiteral("Terracotta water ripples and soft drops")),
        makeItem(QStringLiteral("deep_swell"), QStringLiteral("Deep Ocean Swell"), QStringLiteral("Slow open-ocean waves and underwater warmth")),
        makeItem(QStringLiteral("abyssal_tide"), QStringLiteral("Abyssal Tide"), QStringLiteral("Deep current with subtle glass harmonics")),
        makeItem(QStringLiteral("reef_flow"), QStringLiteral("Coral Reef Flow"), QStringLiteral("Shallow reef flow and rising bubbles")),
    });
    addGroup(QStringLiteral("Warmth & Rooms"), {
        makeItem(QStringLiteral("vinyl_jazz"), QStringLiteral("Vinyl Jazz Trio"), QStringLiteral("Midnight Rhodes chords with soft vinyl warmth")),
        makeItem(QStringLiteral("hearth_alcove"), QStringLiteral("Cedar Hearth"), QStringLiteral("Quiet timber room with gentle ember crackle")),
        makeItem(QStringLiteral("loom_press"), QStringLiteral("Loom & Press"), QStringLiteral("Rhythmic linen loom and paper-press hush")),
        makeItem(QStringLiteral("optical_atelier"), QStringLiteral("Optical Atelier"), QStringLiteral("Hushed darkroom air and fine brass shimmer")),
    });
    addGroup(QStringLiteral("Stillness & Chimes"), {
        makeItem(QStringLiteral("zen_ink"), QStringLiteral("Zen Brush & Ink"), QStringLiteral("Bamboo breath, silk brush, and water drops")),
        makeItem(QStringLiteral("snow_temple"), QStringLiteral("Snow Temple Bell"), QStringLiteral("Winter eaves with distant bronze bell")),
        makeItem(QStringLiteral("orchard_dusk"), QStringLiteral("Orchard Dusk"), QStringLiteral("Twilight breeze with soft evening crickets")),
        makeItem(QStringLiteral("porcelain"), QStringLiteral("Porcelain Chimes"), QStringLiteral("Just-intonation chimes in coastal air")),
        makeItem(QStringLiteral("crystal_bowl"), QStringLiteral("Quartz Singing Bowl"), QStringLiteral("Warm quartz overtones and glass resonance")),
    });
    addGroup(QStringLiteral("Sky & Cosmos"), {
        makeItem(QStringLiteral("aurora_choir"), QStringLiteral("Aurora Choir"), QStringLiteral("Arctic wind whisper and open-fifth pad")),
        makeItem(QStringLiteral("stratos_air"), QStringLiteral("Stratosphere"), QStringLiteral("Silky high-altitude air and sunlit harmonic")),
        makeItem(QStringLiteral("horology"), QStringLiteral("Horology Orrery"), QStringLiteral("Muted brass escapement and celestial drone")),
        makeItem(QStringLiteral("orbital_rings"), QStringLiteral("Saturnian Rings"), QStringLiteral("Deep sub-harmonic pad and crystalline glints")),
        makeItem(QStringLiteral("magnetic_lab"), QStringLiteral("Magnetic Lab Hum"), QStringLiteral("Warm analog induction purr and slow pulse")),
    });

    m_layer2Choices = {
        makeItem(QStringLiteral("none"), QStringLiteral("Off")),
        makeItem(QStringLiteral("window_rain"), QStringLiteral("Midnight Rain")),
        makeItem(QStringLiteral("hearth_alcove"), QStringLiteral("Cedar Hearth")),
        makeItem(QStringLiteral("snow_temple"), QStringLiteral("Snow Temple")),
        makeItem(QStringLiteral("orchard_dusk"), QStringLiteral("Orchard Dusk")),
        makeItem(QStringLiteral("deep_swell"), QStringLiteral("Ocean Swell")),
        makeItem(QStringLiteral("stratos_air"), QStringLiteral("Stratosphere")),
        makeItem(QStringLiteral("courtyard"), QStringLiteral("Courtyard")),
        makeItem(QStringLiteral("vinyl_jazz"), QStringLiteral("Vinyl Warmth")),
    };

    m_clockStyles = {
        makeItem(QStringLiteral("auto"), QStringLiteral("Auto"), QStringLiteral("World signature"), QStringLiteral("✦")),
        makeItem(QStringLiteral("editorial"), QStringLiteral("Editorial"), QStringLiteral("Fine serif"), QStringLiteral("IX")),
        makeItem(QStringLiteral("modern"), QStringLiteral("Modern"), QStringLiteral("Geometric sans"), QStringLiteral("09")),
        makeItem(QStringLiteral("orbital"), QStringLiteral("Orbital"), QStringLiteral("Sweeping dial"), QStringLiteral("◎")),
        makeItem(QStringLiteral("seal"), QStringLiteral("Tategaki"), QStringLiteral("Vertical seal"), QStringLiteral("時")),
        makeItem(QStringLiteral("minimal"), QStringLiteral("Minimal"), QStringLiteral("Quiet whisper"), QStringLiteral("·")),
    };

    m_clockPositions = {
        makeItem(QStringLiteral("auto"), QStringLiteral("Auto")),
        makeItem(QStringLiteral("top_left"), QStringLiteral("Top Left")),
        makeItem(QStringLiteral("top_right"), QStringLiteral("Top Right")),
        makeItem(QStringLiteral("center"), QStringLiteral("Center")),
        makeItem(QStringLiteral("bottom_left"), QStringLiteral("Bottom Left")),
    };

    m_playlistChoices = {
        makeItem(QStringLiteral("all"), QStringLiteral("All Worlds")),
        makeItem(QStringLiteral("favorites"), QStringLiteral("Favorites")),
        makeItem(QStringLiteral("day_arc"), QStringLiteral("Circadian Day Arc")),
        makeItem(QStringLiteral("deep_work"), QStringLiteral("Deep Work")),
        makeItem(QStringLiteral("late_night"), QStringLiteral("Late Night")),
        makeItem(QStringLiteral("calm_focus"), QStringLiteral("Calm Focus")),
    };
}

bool StudioController::startBridgeAndLoadSync() {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString prevPy = env.value(QStringLiteral("PYTHONPATH"));
    env.insert(QStringLiteral("PYTHONPATH"),
               prevPy.isEmpty() ? m_repoRoot : (m_repoRoot + QStringLiteral(":") + prevPy));
    m_bridge.setProcessEnvironment(env);
    m_bridge.setWorkingDirectory(m_repoRoot);
    m_bridge.start(QStringLiteral("/usr/bin/python3"),
                   {QStringLiteral("-u"), QStringLiteral("-m"), QStringLiteral("lull_app.qt_bridge")});

    if (!m_bridge.waitForStarted(3000)) {
        return false;
    }

    QJsonObject initReq{{QStringLiteral("id"), m_nextReqId++}, {QStringLiteral("op"), QStringLiteral("init")}};
    m_bridge.write(QJsonDocument(initReq).toJson(QJsonDocument::Compact) + "\n");

    const qint64 deadline = QDateTime::currentMSecsSinceEpoch() + 3000;
    while (QDateTime::currentMSecsSinceEpoch() < deadline) {
        if (m_bridge.waitForReadyRead(250)) {
            m_bridgeReadBuf.append(m_bridge.readAllStandardOutput());
            const int nl = m_bridgeReadBuf.indexOf('\n');
            if (nl >= 0) {
                const QByteArray line = m_bridgeReadBuf.left(nl);
                m_bridgeReadBuf.remove(0, nl + 1);
                const QJsonObject resp = QJsonDocument::fromJson(line).object();
                handleBridgeResponse(resp);
                break;
            }
        }
    }

    QString startWorld = m_initialWorldArg;
    if (startWorld.isEmpty()) startWorld = m_settings.value(QStringLiteral("world")).toString();
    if (startWorld.isEmpty()) startWorld = QStringLiteral("rainroom");
    m_activeWorldId = startWorld;

    if (m_tourOverride == 1) {
        m_showWelcome = true;
    } else if (m_tourOverride == 0) {
        m_showWelcome = false;
    } else {
        m_showWelcome = !m_settings.value(QStringLiteral("onboarding_completed"), true).toBool();
    }
    if (m_showWelcome) {
        m_activeSheet = QStringLiteral("tour");
    }
    return true;
}

void StudioController::attachRuntime(QQuickWindow *window, LullCanvasItem *canvas, SpringClock *clock) {
    m_window = window;
    m_canvas = canvas;
    connect(this, &StudioController::settingsChanged, this, &StudioController::effectiveReducedTransparencyChanged);
    if (canvas) connect(canvas, &LullCanvasItem::displayRefreshHzChanged, this, &StudioController::displayRefreshHzChanged);
    m_clock = clock;

    if (m_window) {
        connect(m_window, &QWindow::visibilityChanged, this, [this](QWindow::Visibility) {
            emit fullscreenChanged();
        });
    }
    if (m_clock) {
        m_clock->setReducedMotion(m_settings.value(QStringLiteral("reduced_motion"), false).toBool());
    }
    if (m_canvas) {
        connect(m_canvas, &LullCanvasItem::catalogChanged, this, &StudioController::onCatalogLoaded);
        connect(m_canvas, &LullCanvasItem::statusChanged, this, &StudioController::onCanvasStatusUpdated);
        m_canvas->selectWorld(m_activeWorldId, true);
        pushAllStateToEngine();
    }

    startIpcServer();
    m_periodicTimer.start();
}

void StudioController::setCursorHidden(bool hidden) {
    if (hidden == m_cursorHidden) return;
    m_cursorHidden = hidden;
    if (hidden) {
        if (m_window) m_window->setCursor(QCursor(Qt::BlankCursor));
        QGuiApplication::setOverrideCursor(QCursor(Qt::BlankCursor));
    } else {
        while (QGuiApplication::overrideCursor()) {
            QGuiApplication::restoreOverrideCursor();
        }
        if (m_window) m_window->unsetCursor();
    }
}

void StudioController::saveWindowGeometryAndShutdown() {
    setCursorHidden(false);
    if (m_window) {
        const bool isMax = (m_window->visibility() == QWindow::Maximized);
        const bool isFs = (m_window->visibility() == QWindow::FullScreen);
        if (!isMax && !isFs) {
            m_pendingSettingsSave.insert(QStringLiteral("window_w"), std::max(640, m_window->width()));
            m_pendingSettingsSave.insert(QStringLiteral("window_h"), std::max(400, m_window->height()));
        }
        m_pendingSettingsSave.insert(QStringLiteral("window_maximized"), isMax);
        m_pendingSettingsSave.insert(QStringLiteral("window_fullscreen"), isFs);
    }
    onFlushPendingSaves();
    if (m_bridge.state() == QProcess::Running) {
        m_bridge.waitForBytesWritten(400);
    }
}

void StudioController::startIpcServer() {
    const QString runtimeDir = qEnvironmentVariableIsSet("XDG_RUNTIME_DIR")
        ? qEnvironmentVariable("XDG_RUNTIME_DIR")
        : QStringLiteral("/tmp");
    m_ipcSocketPath = QDir(runtimeDir).filePath(QStringLiteral("lull-stage.sock"));
    QFile::remove(m_ipcSocketPath);
    if (m_ipcServer.listen(m_ipcSocketPath)) {
        ::chmod(m_ipcSocketPath.toUtf8().constData(), 0600);
        connect(&m_ipcServer, &QLocalServer::newConnection, this, &StudioController::onIpcNewConnection);
    }
}

void StudioController::onIpcNewConnection() {
    while (QLocalSocket *sock = m_ipcServer.nextPendingConnection()) {
        connect(sock, &QLocalSocket::readyRead, sock, [this, sock]() {
            const QByteArray raw = sock->readAll();
            const QString cmd = QString::fromUtf8(raw).trimmed();
            const QJsonObject reply = cmd.isEmpty()
                ? QJsonObject{{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("empty command")}}
                : handleIpcCommand(cmd);
            sock->write(QJsonDocument(reply).toJson(QJsonDocument::Compact) + "\n");
            sock->flush();
            sock->disconnectFromServer();
        });
        connect(sock, &QLocalSocket::disconnected, sock, &QObject::deleteLater);
    }
}

QJsonObject StudioController::handleIpcCommand(const QString &cmd) {
    const QStringList parts = cmd.split(' ', Qt::SkipEmptyParts);
    if (parts.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("empty")}};
    }
    const QString verb = parts[0].toLower();
    const QString arg = parts.size() > 1 ? parts[1] : QString();

    if (verb == QStringLiteral("status")) {
        const QStringList plIds = playlistWorldIds();
        const bool paused = m_clock ? m_clock->paused() : false;
        const double fps = paused ? 0.0 : (m_clock ? m_clock->presentFps() : 0.0);
        return QJsonObject{
            {QStringLiteral("ok"), true},
            {QStringLiteral("mode"), QStringLiteral("studio")},
            {QStringLiteral("backend"), QStringLiteral("qt6_gl")},
            {QStringLiteral("wm"), qEnvironmentVariableIsSet("WAYLAND_DISPLAY") ? QStringLiteral("Wayland") : QStringLiteral("X11")},
            {QStringLiteral("layer_role"), QStringLiteral("window")},
            {QStringLiteral("paused"), paused},
            {QStringLiteral("pause_reason"), paused ? QStringLiteral("minimized") : QString()},
            {QStringLiteral("world"), m_activeWorldId},
            {QStringLiteral("world_title"), activeWorldName()},
            {QStringLiteral("sound"), m_settings.value(QStringLiteral("sound_enabled"), false).toBool()},
            {QStringLiteral("preset"), m_settings.value(QStringLiteral("sound_preset"), QStringLiteral("auto")).toString()},
            {QStringLiteral("layer2"), m_settings.value(QStringLiteral("sound_layer2"), QStringLiteral("none")).toString()},
            {QStringLiteral("layer2_volume"), m_settings.value(QStringLiteral("sound_layer2_volume"), 0.35).toDouble()},
            {QStringLiteral("volume"), m_settings.value(QStringLiteral("sound_volume"), 0.45).toDouble()},
            {QStringLiteral("ducked"), audioDucked()},
            {QStringLiteral("audio_reactive"), m_settings.value(QStringLiteral("audio_reactive"), false).toBool()},
            {QStringLiteral("amber"), m_settings.value(QStringLiteral("amber_mode"), QStringLiteral("auto")).toString()},
            {QStringLiteral("pacing"), m_settings.value(QStringLiteral("pacing"), QStringLiteral("whisper")).toString()},
            {QStringLiteral("playlist"), m_settings.value(QStringLiteral("playlist"), QStringLiteral("all")).toString()},
            {QStringLiteral("order"), m_settings.value(QStringLiteral("order"), QStringLiteral("random")).toString()},
            {QStringLiteral("rotate_minutes"), m_settings.value(QStringLiteral("minutes"), 10).toDouble()},
            {QStringLiteral("rotation_remaining_sec"), std::round(rotationRemainingSec() * 10.0) / 10.0},
            {QStringLiteral("playlist_world_count"), plIds.size()},
            {QStringLiteral("gallery"), m_activeSheet == QStringLiteral("worlds")},
            {QStringLiteral("lab"), m_activeSheet == QStringLiteral("lab")},
            {QStringLiteral("active_sheet"), m_activeSheet},
            {QStringLiteral("zen"), m_zenMode},
            {QStringLiteral("fullscreen"), isFullscreen()},
            {QStringLiteral("fps"), std::round(fps * 10.0) / 10.0},
            {QStringLiteral("world_fps"), std::round((m_canvas ? m_canvas->worldFps() : 0.0) * 10.0) / 10.0},
            {QStringLiteral("gpu_ms"), std::round(m_engineStatus.value(QStringLiteral("gpu_ms"), 0.0).toDouble() * 100.0) / 100.0},
            {QStringLiteral("gl_version"), m_engineStatus.value(QStringLiteral("gl_version")).toString()},
        };
    }

    if (verb == QStringLiteral("raise")) {
        if (m_window) {
            m_window->show();
            m_window->raise();
            m_window->requestActivate();
        }
        return {{QStringLiteral("ok"), true}};
    }

    if (verb == QStringLiteral("quit")) {
        QTimer::singleShot(0, qApp, &QCoreApplication::quit);
        return {{QStringLiteral("ok"), true}};
    }

    if (verb == QStringLiteral("world") && !arg.isEmpty()) {
        for (const QVariant &v : m_catalog) {
            if (v.toMap().value(QStringLiteral("id")).toString() == arg) {
                if (!v.toMap().value(QStringLiteral("supported"), true).toBool())
                    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), arg + QStringLiteral(" requires OpenGL 4.3+")}};
                selectWorld(arg, false);
                return {{QStringLiteral("ok"), true}, {QStringLiteral("world"), arg}};
            }
        }
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("unknown world: ") + arg}};
    }

    if (verb == QStringLiteral("next")) {
        stepWorld(1);
        return {{QStringLiteral("ok"), true}, {QStringLiteral("world"), m_activeWorldId}};
    }
    if (verb == QStringLiteral("prev")) {
        stepWorld(-1);
        return {{QStringLiteral("ok"), true}, {QStringLiteral("world"), m_activeWorldId}};
    }
    if (verb == QStringLiteral("rotate")) {
        rotatePlaylistWorld();
        return {{QStringLiteral("ok"), true}, {QStringLiteral("world"), m_activeWorldId}};
    }

    if (verb == QStringLiteral("sound")) {
        if (arg == QStringLiteral("on") || arg == QStringLiteral("true") || arg == QStringLiteral("1")) {
            setSetting(QStringLiteral("sound_enabled"), true);
        } else if (arg == QStringLiteral("off") || arg == QStringLiteral("false") || arg == QStringLiteral("0")) {
            setSetting(QStringLiteral("sound_enabled"), false);
        } else if (arg.isEmpty() || arg == QStringLiteral("toggle")) {
            setSetting(QStringLiteral("sound_enabled"), !m_settings.value(QStringLiteral("sound_enabled"), false).toBool());
        } else {
            updateSettings({
                {QStringLiteral("sound_preset"), normalizeSoundAlias(arg)},
                {QStringLiteral("sound_enabled"), true},
            });
        }
        return {{QStringLiteral("ok"), true}};
    }

    if (verb == QStringLiteral("volume") && !arg.isEmpty()) {
        bool ok = false;
        const double v = arg.toDouble(&ok);
        if (!ok) return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid volume")}};
        setSetting(QStringLiteral("sound_volume"), std::clamp(v, 0.0, 1.0));
        return {{QStringLiteral("ok"), true}};
    }

    if (verb == QStringLiteral("layer2") && !arg.isEmpty()) {
        setSetting(QStringLiteral("sound_layer2"), normalizeSoundAlias(arg));
        return {{QStringLiteral("ok"), true}};
    }

    if (verb == QStringLiteral("layer2_volume") && !arg.isEmpty()) {
        bool ok = false;
        const double v = arg.toDouble(&ok);
        if (!ok) return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("invalid layer2_volume")}};
        setSetting(QStringLiteral("sound_layer2_volume"), std::clamp(v, 0.0, 1.0));
        return {{QStringLiteral("ok"), true}};
    }

    if (verb == QStringLiteral("playlist") && !arg.isEmpty()) {
        updateSettings({
            {QStringLiteral("playlist"), arg},
            {QStringLiteral("day_arc"), arg == QStringLiteral("day_arc")},
        });
        return {{QStringLiteral("ok"), true}};
    }

    if (verb == QStringLiteral("order") &&
        (arg == QStringLiteral("random") || arg == QStringLiteral("sequential") || arg == QStringLiteral("day_arc"))) {
        setSetting(QStringLiteral("order"), arg);
        return {{QStringLiteral("ok"), true}};
    }

    if (verb == QStringLiteral("pacing") &&
        (arg == QStringLiteral("silent") || arg == QStringLiteral("whisper") || arg == QStringLiteral("ultra"))) {
        setSetting(QStringLiteral("pacing"), arg);
        return {{QStringLiteral("ok"), true}};
    }

    if (verb == QStringLiteral("gallery")) {
        if (arg == QStringLiteral("on") || arg == QStringLiteral("true") || arg == QStringLiteral("1"))
            setActiveSheet(QStringLiteral("worlds"));
        else if (arg == QStringLiteral("off") || arg == QStringLiteral("false") || arg == QStringLiteral("0"))
            setActiveSheet(QString());
        else
            toggleSheet(QStringLiteral("worlds"));
        return {{QStringLiteral("ok"), true}};
    }

    if (verb == QStringLiteral("zen")) {
        const bool want = (arg.isEmpty() || arg == QStringLiteral("toggle"))
            ? !m_zenMode
            : (arg == QStringLiteral("on") || arg == QStringLiteral("true") || arg == QStringLiteral("1"));
        setZenMode(want);
        return {{QStringLiteral("ok"), true}};
    }

    if (verb == QStringLiteral("reload")) {
        sendBridgeRequest({{QStringLiteral("op"), QStringLiteral("reload_settings")}});
        return {{QStringLiteral("ok"), true}};
    }

    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("unsupported command: ") + verb}};
}

void StudioController::sendBridgeRequest(const QJsonObject &obj) {
    if (m_bridge.state() != QProcess::Running) return;
    QJsonObject req = obj;
    req.insert(QStringLiteral("id"), m_nextReqId++);
    m_bridge.write(QJsonDocument(req).toJson(QJsonDocument::Compact) + "\n");
}

void StudioController::onBridgeReadyRead() {
    m_bridgeReadBuf.append(m_bridge.readAllStandardOutput());
    while (true) {
        const int nl = m_bridgeReadBuf.indexOf('\n');
        if (nl < 0) break;
        const QByteArray line = m_bridgeReadBuf.left(nl);
        m_bridgeReadBuf.remove(0, nl + 1);
        const QJsonObject resp = QJsonDocument::fromJson(line).object();
        if (!resp.isEmpty()) handleBridgeResponse(resp);
    }
}

void StudioController::handleBridgeResponse(const QJsonObject &resp) {
    const QString op = resp.value(QStringLiteral("op")).toString();
    if (resp.contains(QStringLiteral("settings"))) {
        m_settings = resp.value(QStringLiteral("settings")).toObject().toVariantMap();
        if (m_window) {
        connect(m_window, &QWindow::visibilityChanged, this, [this](QWindow::Visibility) {
            emit fullscreenChanged();
        });
    }
    if (m_clock) {
            m_clock->setReducedMotion(m_settings.value(QStringLiteral("reduced_motion"), false).toBool());
        }
        emit settingsChanged();
        emit activeWorldChanged();
        emit rotationChanged();
        pushAllStateToEngine();
    }
    if (resp.contains(QStringLiteral("world_params"))) {
        m_worldParams = resp.value(QStringLiteral("world_params")).toObject().toVariantMap();
        emit activeWorldChanged();
    }
    if (resp.contains(QStringLiteral("app_version"))) {
        const QString ver = resp.value(QStringLiteral("app_version")).toString();
        if (!ver.isEmpty()) m_appVersion = ver;
    }
    if (resp.contains(QStringLiteral("update"))) {
        m_updateState = resp.value(QStringLiteral("update")).toObject().toVariantMap();
        emit updateStateChanged();
        emit statusPillsChanged();
        const QString st = m_updateState.value(QStringLiteral("state")).toString();
        const bool manual = resp.value(QStringLiteral("manual")).toBool(false);
        if (m_updateState.value(QStringLiteral("relaunching"), false).toBool()) {
            showToast(m_updateState.value(QStringLiteral("message"), QStringLiteral("Restarting Lull…")).toString(), 2200);
            QTimer::singleShot(450, this, &StudioController::quitApp);
        } else if (manual && st == QStringLiteral("up_to_date")) {
            showToast(m_updateState.value(QStringLiteral("message"), QStringLiteral("Lull is up to date")).toString(), 2800);
        } else if (st == QStringLiteral("available") && manual) {
            showToast(m_updateState.value(QStringLiteral("message"), QStringLiteral("Update available")).toString(), 3200);
        } else if (st == QStringLiteral("done")) {
            showToast(m_updateState.value(QStringLiteral("message"), QStringLiteral("Update installed")).toString(), 3600);
        } else if (st == QStringLiteral("error") && manual) {
            showToast(m_updateState.value(QStringLiteral("error"), QStringLiteral("Update check failed")).toString(), 3600);
        }
    }
    if (resp.contains(QStringLiteral("desktop"))) {
        m_desktop = resp.value(QStringLiteral("desktop")).toObject().toVariantMap();
        emit desktopStateChanged();
        emit statusPillsChanged();
    }
    if (op == QStringLiteral("export")) {
        const QString msg = resp.value(QStringLiteral("message")).toString();
        if (!msg.isEmpty()) {
            m_labNotice = msg;
            emit labNoticeChanged();
            showToast(msg, 3400);
        }
    } else if (op == QStringLiteral("diagnostics")) {
        const QString report = resp.value(QStringLiteral("report")).toString();
        if (!report.isEmpty()) {
            if (QClipboard *cb = QGuiApplication::clipboard()) {
                cb->setText(report);
            }
            showToast(QStringLiteral("Copied scrubbed diagnostics to clipboard"), 3200);
        }
    } else if (op == QStringLiteral("reset_all")) {
        m_speed = 1.0;
        if (m_canvas) m_canvas->queueResetWorldParams();
        emit speedChanged();
        showToast(QStringLiteral("Preferences restored to defaults"), 2800);
    }
}

void StudioController::onCatalogLoaded() {
    if (!m_canvas) return;
    m_catalog = m_canvas->catalog();

    /* Validate active world exists in catalog */
    bool found = false;
    for (const QVariant &v : m_catalog) {
        if (v.toMap().value(QStringLiteral("id")).toString() == m_activeWorldId) {
            found = true;
            break;
        }
    }
    if (!found && !m_catalog.isEmpty()) {
        m_activeWorldId = m_catalog.first().toMap().value(QStringLiteral("id")).toString();
        m_canvas->selectWorld(m_activeWorldId, true);
    }

    /* Push persisted favorites & active world params into engine */
    const QStringList favs = m_settings.value(QStringLiteral("favorites")).toStringList();
    for (const QString &f : favs) {
        m_canvas->queueWorldFavorite(f, true);
    }
    applySavedWorldParams(m_activeWorldId);

    emit catalogChanged();
    emit activeWorldChanged();
    emit rotationChanged();
}

int StudioController::displayRefreshHz() const {
    return m_canvas ? m_canvas->displayRefreshHz() : 60;
}

void StudioController::updatePacing() {
    const bool eco = m_settings.value("battery_auto_eco", true).toBool() &&
                     m_engineStatus.value("on_battery").toBool();
    m_canvas->setPacingMode(eco ? QStringLiteral("silent") :
        m_settings.value("pacing", QStringLiteral("whisper")).toString());
}

void StudioController::onCanvasStatusUpdated() {
    if (!m_canvas) return;
    const bool reduced = effectiveReducedTransparency();
    m_engineStatus = m_canvas->status();
    updatePacing();
    if (reduced != effectiveReducedTransparency()) emit effectiveReducedTransparencyChanged();
    QString wid = m_engineStatus.value("world_id").toString();
    if (glError().isEmpty()) m_lastWorldError.clear();
    else if (!wid.isEmpty() && wid != m_activeWorldId) {
        m_activeWorldId = wid;
        m_canvas->selectWorld(wid, true);
        emit activeWorldChanged();
        if (m_lastWorldError != glError()) showToast(glError());
        m_lastWorldError = glError();
        if (m_pendingSettingsSave.contains("world")) m_pendingSettingsSave.insert("world", wid);
        m_settings.insert("world", wid);
        emit settingsChanged();
    }
    QString label = m_engineStatus.value("clock_label").toString();
    if (!label.isEmpty()) for (auto &entry : m_catalog) {
        auto world = entry.toMap();
        if (world.value("id") != wid) continue;
        if (world.value("clock_label") != label) {
            world.insert("clock_label",label);
            entry = world;
            emit catalogChanged();
            if (wid == m_activeWorldId) emit activeWorldChanged();
        }
        break;
    }
    emit engineStatusChanged();
    if (!m_media->available()) {
        emit mediaChanged();
        emit mediaProgressChanged();
    }
}

void StudioController::pushAllStateToEngine() {
    if (!m_canvas) return;
    updatePacing();
    m_canvas->applyAudio(
        m_settings.value(QStringLiteral("sound_enabled"), false).toBool(),
        m_settings.value(QStringLiteral("sound_preset"), QStringLiteral("auto")).toString(),
        static_cast<float>(m_settings.value(QStringLiteral("sound_volume"), 0.45).toDouble()),
        m_settings.value(QStringLiteral("sound_layer2"), QStringLiteral("none")).toString(),
        static_cast<float>(m_settings.value(QStringLiteral("sound_layer2_volume"), 0.35).toDouble()),
        m_settings.value(QStringLiteral("audio_reactive"), false).toBool()
    );
    m_canvas->applyLook(
        clockMode() != QStringLiteral("off"),
        m_settings.value(QStringLiteral("clock_style"), QStringLiteral("auto")).toString(),
        m_settings.value(QStringLiteral("clock_pos"), QStringLiteral("auto")).toString(),
        m_settings.value(QStringLiteral("clock_24h"), false).toBool(),
        m_settings.value(QStringLiteral("clock_subtle"), false).toBool(),
        m_settings.value(QStringLiteral("amber_mode"), QStringLiteral("auto")).toString(),
        m_settings.value(QStringLiteral("vinyl_mood"), true).toBool(),
        m_settings.value(QStringLiteral("room_light_auto"), true).toBool(),
        m_zenMode, clockMode()
    );
    m_canvas->applySceneTuning(
        static_cast<float>(m_speed),
        static_cast<float>(m_settings.value(QStringLiteral("bloom"), 1.0).toDouble()),
        static_cast<float>(m_settings.value(QStringLiteral("audio_gain"), 1.0).toDouble()),
        m_settings.value(QStringLiteral("touch_canvas"), true).toBool(),
        m_settings.value(QStringLiteral("terrarium_memory"), true).toBool(),
        m_settings.value(QStringLiteral("weather_enabled"), false).toBool(),
        m_settings.value(QStringLiteral("lat"), 0.0).toDouble(),
        m_settings.value(QStringLiteral("lon"), 0.0).toDouble()
    );
    m_canvas->applyLab(m_activeSheet == QStringLiteral("lab"), m_labSplitAb, static_cast<float>(m_labSplitX));
}

void StudioController::applySavedWorldParams(const QString &wid) {
    if (!m_canvas) return;
    const QVariantMap saved = m_worldParams.value(wid).toMap();
    for (auto it = saved.constBegin(); it != saved.constEnd(); ++it) {
        m_canvas->queueWorldParam(it.key(), static_cast<float>(it.value().toDouble()));
    }
}

QVariantMap StudioController::activeWorldEntry() const {
    for (const QVariant &v : m_catalog) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == m_activeWorldId) return m;
    }
    return {};
}

QString StudioController::activeWorldName() const {
    const QVariantMap e = activeWorldEntry();
    return e.value(QStringLiteral("name"), m_activeWorldId).toString();
}

QString StudioController::activeWorldSubtitle() const {
    return activeWorldEntry().value(QStringLiteral("subtitle")).toString();
}

QString StudioController::activeWorldThumbUrl() const {
    return activeWorldEntry().value(QStringLiteral("thumbUrl")).toString();
}

QString StudioController::activeWorldSoundLabel() const {
    return activeWorldEntry().value(QStringLiteral("soundLabel"), QStringLiteral("World audio")).toString();
}

bool StudioController::activeWorldHasPasses() const {
    return activeWorldEntry().value(QStringLiteral("hasPasses"), false).toBool();
}

bool StudioController::activeWorldFavorite() const {
    return isFavorite(m_activeWorldId);
}

QVariantList StudioController::activeWorldParams() const {
    const QVariantList raw = activeWorldEntry().value(QStringLiteral("params")).toList();
    const QVariantMap saved = m_worldParams.value(m_activeWorldId).toMap();
    QVariantList out;
    out.reserve(raw.size());
    for (const QVariant &item : raw) {
        QVariantMap p = item.toMap();
        const QString name = p.value(QStringLiteral("name")).toString();
        if (saved.contains(name)) {
            p.insert(QStringLiteral("value"), saved.value(name).toDouble());
        }
        out.append(p);
    }
    return out;
}

static QString normalizedClockMode(const QString &mode) {
    return mode == "classic" || mode == "off" ? mode : QStringLiteral("builtin");
}

QString StudioController::clockMode() const {
    const QString fallback = m_settings.value("show_clock", true).toBool() ? "builtin" : "off";
    return normalizedClockMode(m_settings.value("clock_mode", fallback).toString());
}

void StudioController::setClockMode(const QString &mode) {
    const QString value = normalizedClockMode(mode);
    updateSettings({{"clock_mode", value}, {"show_clock", value != "off"}});
}

QString StudioController::effectiveClockZone() const {
    if (clockMode() == "builtin") return QStringLiteral("diegetic");
    if (clockMode() == "off") return QStringLiteral("off");
    if (!activeWorldIsDiegetic()) return QStringLiteral("baked_classic");
    const QString pos = m_settings.value(QStringLiteral("clock_pos"), QStringLiteral("auto")).toString();
    if (pos != QStringLiteral("auto")) return pos;
    const QString zone = activeWorldEntry().value("clockZone").toString();
    return zone.isEmpty() || zone == "diegetic" ? QStringLiteral("top_left") : zone;
}

void StudioController::setActiveSheet(const QString &name) {
    if (name == m_activeSheet) return;
    if (m_activeSheet == QStringLiteral("tour") && name != QStringLiteral("tour")) {
        dismissWelcome();
    }
    if (m_zenMode && !name.isEmpty()) setZenMode(false);
    m_activeSheet = name;
    if (!name.isEmpty() && name != QStringLiteral("tour")) dismissWelcome();
    if (name == QStringLiteral("settings") || name == QStringLiteral("tour")) refreshDesktopState();
    if (m_canvas) {
        m_canvas->applyLab(m_activeSheet == QStringLiteral("lab"), m_labSplitAb, static_cast<float>(m_labSplitX));
    }
    maybeClick();
    emit activeSheetChanged();
    emit mediaChanged();
}

void StudioController::toggleSheet(const QString &name) {
    setActiveSheet(m_activeSheet == name ? QString() : name);
}

void StudioController::closeSheets() {
    setActiveSheet(QString());
}

void StudioController::setZenMode(bool zen) {
    if (zen == m_zenMode) return;
    m_zenMode = zen;
    if (m_zenMode && !m_activeSheet.isEmpty()) {
        m_activeSheet.clear();
        emit activeSheetChanged();
    }
    if (m_zenMode) {
        showToast(QStringLiteral("UI hidden · Move to bottom edge, or press H / Esc"), 3400);
    } else if (m_toastText.startsWith(QStringLiteral("UI hidden"))) {
        m_toastTimer.stop();
        m_toastText.clear();
        emit toastChanged();
    }
    pushAllStateToEngine();
    emit zenModeChanged();
    emit statusPillsChanged();
    emit mediaChanged();
}

void StudioController::toggleZen() {
    setZenMode(!m_zenMode);
}

bool StudioController::isFullscreen() const {
    return m_window && m_window->visibility() == QWindow::FullScreen;
}

void StudioController::toggleFullscreen() {
    if (!m_window) return;
    m_window->setVisibility(m_window->visibility() == QWindow::FullScreen ? QWindow::Windowed : QWindow::FullScreen);
    emit fullscreenChanged();
}

void StudioController::exitFullscreen() {
    if (!m_window || m_window->visibility() != QWindow::FullScreen) return;
    m_window->setVisibility(QWindow::Windowed);
    emit fullscreenChanged();
}

void StudioController::quitApp() {
    QCoreApplication::quit();
}

void StudioController::showNotice(const QString &msg, int ms) {
    showToast(msg, ms);
}

void StudioController::dismissWelcome() {
    if (m_showWelcome) {
        m_showWelcome = false;
        emit showWelcomeChanged();
    }
    if (!m_settings.value(QStringLiteral("onboarding_completed"), true).toBool()) {
        setSetting(QStringLiteral("onboarding_completed"), true);
    }
}

void StudioController::setSpeed(double s) {
    s = std::clamp(s, 0.2, 2.0);
    if (std::abs(s - m_speed) < 1e-4) return;
    m_speed = s;
    pushAllStateToEngine();
    emit speedChanged();
}

void StudioController::selectWorld(const QString &wid, bool closeDrawer) {
    if (wid.isEmpty()) return;
    for (const QVariant &entry : m_catalog) {
        const auto world = entry.toMap();
        if (world.value("id").toString() == wid && !world.value("supported", true).toBool()) {
            showToast(wid + QStringLiteral(" requires OpenGL 4.3+"));
            return;
        }
    }
    if (wid != m_activeWorldId) {
        m_history.append(m_activeWorldId);
        if (m_history.size() > 24) m_history.removeFirst();
        m_activeWorldId = wid;
        if (m_canvas) {
            m_canvas->selectWorld(wid, false);
            applySavedWorldParams(wid);
        }
        m_settings.insert(QStringLiteral("world"), wid);
        m_pendingSettingsSave.insert(QStringLiteral("world"), wid);
        m_saveDebounceTimer.start();
        m_lastRotateMs = QDateTime::currentMSecsSinceEpoch();
        maybeClick();
        emit settingsChanged();
        emit activeWorldChanged();
        emit rotationChanged();
    }
    if (closeDrawer && m_activeSheet == QStringLiteral("worlds")) {
        setActiveSheet(QString());
    }
}

void StudioController::stepWorld(int delta) {
    const QStringList worlds = supportedWorldIds();
    if (worlds.isEmpty()) return;
    const int idx = worlds.indexOf(m_activeWorldId);
    const int n = worlds.size();
    const int next = idx < 0 ? (delta < 0 ? n - 1 : 0) : ((idx + delta) % n + n) % n;
    selectWorld(worlds[next], false);
}

QStringList StudioController::supportedWorldIds() const {
    QStringList ids;
    for (const QVariant &entry : m_catalog) {
        const auto world = entry.toMap();
        if (world.value("supported", true).toBool()) ids.append(world.value("id").toString());
    }
    return ids;
}

QStringList StudioController::playlistWorldIds() const {
    const QStringList allIds = supportedWorldIds();
    const QString pl = m_settings.value(QStringLiteral("playlist"), QStringLiteral("all")).toString();
    if (pl == QStringLiteral("favorites")) {
        const QStringList favs = m_settings.value(QStringLiteral("favorites")).toStringList();
        QStringList out;
        for (const QString &id : allIds) {
            if (favs.contains(id)) out.append(id);
        }
        return out;
    }
    QStringList allowed;
    if (pl == QStringLiteral("day_arc")) allowed = dayArcWorlds();
    else if (pl == QStringLiteral("deep_work"))
        allowed = {QStringLiteral("sumi"), QStringLiteral("counterform"), QStringLiteral("selvedge"), QStringLiteral("cistern"),
                   QStringLiteral("chladni"), QStringLiteral("mycelium"), QStringLiteral("iris"), QStringLiteral("ferro")};
    else if (pl == QStringLiteral("late_night"))
        allowed = {QStringLiteral("rainroom"), QStringLiteral("hifi"), QStringLiteral("alcove"), QStringLiteral("observatory"),
                   QStringLiteral("vesper"), QStringLiteral("aurora"), QStringLiteral("cydippe"), QStringLiteral("yukimi")};
    else if (pl == QStringLiteral("calm_focus"))
        allowed = {QStringLiteral("rainroom"), QStringLiteral("sumi"), QStringLiteral("alcove"), QStringLiteral("greenhouse"),
                   QStringLiteral("carillon"), QStringLiteral("pelagic"), QStringLiteral("calyx"), QStringLiteral("stratos")};
    else
        return allIds;

    QStringList out;
    for (const QString &id : allIds) {
        if (allowed.contains(id)) out.append(id);
    }
    return out.isEmpty() ? allIds : out;
}

void StudioController::rotatePlaylistWorld() {
    const QStringList pool = playlistWorldIds();
    if (pool.isEmpty()) return;
    const QString order = m_settings.value(QStringLiteral("order"), QStringLiteral("random")).toString();
    if (order == QStringLiteral("sequential") || pool.size() <= 1) {
        const int idx = pool.indexOf(m_activeWorldId);
        selectWorld(pool[(idx + 1) % pool.size()], false);
        return;
    }
    QStringList candidates;
    for (const QString &w : pool) {
        if (w != m_activeWorldId) candidates.append(w);
    }
    if (candidates.isEmpty()) candidates = pool;
    const int pick = QRandomGenerator::global()->bounded(candidates.size());
    selectWorld(candidates[pick], false);
}

bool StudioController::isFavorite(const QString &wid) const {
    return m_settings.value(QStringLiteral("favorites")).toStringList().contains(wid);
}

void StudioController::toggleFavorite(const QString &wid) {
    if (wid.isEmpty()) return;
    QStringList favs = m_settings.value(QStringLiteral("favorites")).toStringList();
    bool isFav = false;
    if (favs.contains(wid)) {
        favs.removeAll(wid);
    } else {
        favs.append(wid);
        isFav = true;
    }
    if (m_canvas) m_canvas->queueWorldFavorite(wid, isFav);
    setSetting(QStringLiteral("favorites"), favs);
    emit activeWorldChanged();
    emit rotationChanged();
}

bool StudioController::worldMatchesMood(const QString &wid, const QString &moodId) const {
    if (moodId == QStringLiteral("all")) return true;
    if (moodId == QStringLiteral("favorites")) return isFavorite(wid);
    return moodMembers(moodId).contains(wid);
}

QVariantList StudioController::filteredWorlds(const QString &moodId, const QString &query) const {
    const QString q = query.trimmed().toLower();
    QVariantList out;
    for (const QVariant &v : m_catalog) {
        const QVariantMap m = v.toMap();
        const QString wid = m.value(QStringLiteral("id")).toString();
        if (!worldMatchesMood(wid, moodId)) continue;
        if (!q.isEmpty()) {
            const QString hay = (m.value(QStringLiteral("name")).toString() + QLatin1Char(' ') +
                                 wid + QLatin1Char(' ') +
                                 m.value(QStringLiteral("subtitle")).toString() + QLatin1Char(' ') +
                                 m.value(QStringLiteral("tags")).toString()).toLower();
            if (!hay.contains(q)) continue;
        }
        out.append(m);
    }
    return out;
}

void StudioController::setSetting(const QString &key, const QVariant &value) {
    updateSettings({{key, value}});
}

void StudioController::updateSettings(const QVariantMap &updates) {
    bool changed = false;
    for (auto it = updates.constBegin(); it != updates.constEnd(); ++it) {
        if (it.key() == QStringLiteral("speed")) {
            setSpeed(it.value().toDouble());
            continue;
        }
        m_settings.insert(it.key(), it.value());
        m_pendingSettingsSave.insert(it.key(), it.value());
        changed = true;
    }
    if (!changed) return;

    if (m_clock && updates.contains(QStringLiteral("reduced_motion"))) {
        m_clock->setReducedMotion(m_settings.value(QStringLiteral("reduced_motion"), false).toBool());
    }
    m_saveDebounceTimer.start();
    pushAllStateToEngine();
    maybeClick();
    emit settingsChanged();
    emit activeWorldChanged();
    emit rotationChanged();
}

void StudioController::setWorldParam(const QString &paramName, double value) {
    if (m_canvas) m_canvas->queueWorldParam(paramName, static_cast<float>(value));
    QVariantMap wmap = m_worldParams.value(m_activeWorldId).toMap();
    wmap.insert(paramName, value);
    m_worldParams.insert(m_activeWorldId, wmap);
    m_pendingWorldParamsSave = true;
    m_saveDebounceTimer.start();
    emit activeWorldChanged();
}

void StudioController::resetActiveScene() {
    m_speed = 1.0;
    if (m_canvas) m_canvas->queueResetWorldParams();
    m_worldParams.remove(m_activeWorldId);
    m_pendingWorldParamsSave = true;
    updateSettings({{QStringLiteral("bloom"), 1.0}});
    emit speedChanged();
    emit activeWorldChanged();
    showToast(QStringLiteral("Scene parameters reset"), 2200);
}

void StudioController::freshSeed() {
    if (m_canvas) m_canvas->queueFreshSeed();
    m_labNotice = QStringLiteral("Simulation reseeded.");
    emit labNoticeChanged();
    showToast(QStringLiteral("Fresh simulation seed"), 2000);
}

void StudioController::reloadShaders() {
    if (m_canvas) m_canvas->queueReloadShaders();
    m_labNotice = QStringLiteral("Reloaded active world shaders.");
    emit labNoticeChanged();
    showToast(QStringLiteral("Shaders reloaded"), 2000);
}

void StudioController::setLabSplit(bool enabled, double splitX) {
    m_labSplitAb = enabled;
    m_labSplitX = std::clamp(splitX, 0.1, 0.9);
    if (m_canvas) {
        m_canvas->applyLab(m_activeSheet == QStringLiteral("lab"), m_labSplitAb, static_cast<float>(m_labSplitX));
    }
}

void StudioController::setFocusTimer(int minutes) {
    if (minutes <= 0) {
        m_focusMinutes = 0;
        m_focusEndMs = 0;
    } else {
        m_focusMinutes = minutes;
        m_focusEndMs = QDateTime::currentMSecsSinceEpoch() + static_cast<qint64>(minutes) * 60000LL;
        showToast(QStringLiteral("Focus session started · %1 min").arg(minutes), 2400);
    }
    maybeClick();
    emit statusPillsChanged();
}

bool StudioController::focusActive() const {
    return !m_zenMode && m_focusEndMs > QDateTime::currentMSecsSinceEpoch();
}

QString StudioController::focusLabel() const {
    const qint64 remMs = m_focusEndMs - QDateTime::currentMSecsSinceEpoch();
    if (remMs <= 0) return {};
    const int totalSec = static_cast<int>(remMs / 1000);
    return QStringLiteral("Focus %1:%2")
        .arg(totalSec / 60, 2, 10, QLatin1Char('0'))
        .arg(totalSec % 60, 2, 10, QLatin1Char('0'));
}

bool StudioController::snoozeActive() const {
    return !m_zenMode && m_desktop.value(QStringLiteral("snooze_minutes"), 0).toInt() != 0;
}

QString StudioController::snoozeLabel() const {
    const int sm = m_desktop.value(QStringLiteral("snooze_minutes"), 0).toInt();
    if (sm == 0) return {};
    if (sm < 0) return QStringLiteral("Snoozed · Until resumed");
    return QStringLiteral("Snoozed · %1m").arg(sm);
}

bool StudioController::mediaVisible() const {
    if (m_zenMode || m_activeSheet == QStringLiteral("worlds") ||
        m_activeSheet == QStringLiteral("settings") ||
        m_activeSheet == QStringLiteral("palette") ||
        m_activeSheet == QStringLiteral("shortcuts") ||
        m_activeSheet == QStringLiteral("tour")) {
        return false;
    }
    const QString mode = m_settings.value(QStringLiteral("media_mode"), QStringLiteral("playing")).toString();
    if (mode == QStringLiteral("off")) return false;
    return mediaActive() && (mode == QStringLiteral("always") || mediaPlaying());
}

bool StudioController::audioDucked() const {
    return m_engineStatus.value(QStringLiteral("audio_ducked"), false).toBool() &&
           m_settings.value(QStringLiteral("sound_enabled"), false).toBool();
}

int StudioController::playlistWorldCount() const {
    return playlistWorldIds().size();
}

double StudioController::rotationRemainingSec() const {
    const double mins = m_settings.value(QStringLiteral("minutes"), 0).toDouble();
    if (mins <= 0.0) return 0.0;
    const double elapsed = static_cast<double>(QDateTime::currentMSecsSinceEpoch() - m_lastRotateMs) / 1000.0;
    return std::max(0.0, mins * 60.0 - elapsed);
}

QString StudioController::rotationRemainingText() const {
    const int cnt = playlistWorldCount();
    const double rem = rotationRemainingSec();
    if (rem > 0.5) {
        const int s = static_cast<int>(rem);
        return QStringLiteral("%1 worlds · Next switch in %2m %3s")
            .arg(cnt)
            .arg(s / 60)
            .arg(s % 60, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1 worlds in playlist").arg(cnt);
}

void StudioController::refreshDesktopState() {
    sendBridgeRequest({{QStringLiteral("op"), QStringLiteral("probe_desktop")}});
}

void StudioController::setIdleConfig(bool enabled, int minutes) {
    m_desktop.insert(QStringLiteral("idle_enabled"), enabled);
    m_desktop.insert(QStringLiteral("idle_minutes"), minutes);
    emit desktopStateChanged();
    sendBridgeRequest({
        {QStringLiteral("op"), QStringLiteral("set_idle")},
        {QStringLiteral("enabled"), enabled},
        {QStringLiteral("minutes"), minutes},
    });
}

void StudioController::applySnooze(const QString &mode) {
    sendBridgeRequest({
        {QStringLiteral("op"), QStringLiteral("snooze")},
        {QStringLiteral("mode"), mode},
    });
    if (mode == QStringLiteral("off")) showToast(QStringLiteral("Auto-idle resumed"), 2200);
    else if (mode == QStringLiteral("forever")) showToast(QStringLiteral("Auto-idle snoozed until resumed"), 2400);
    else showToast(QStringLiteral("Auto-idle snoozed for %1 min").arg(mode), 2400);
}

void StudioController::toggleWallpaper(bool enable) {
    m_desktop.insert(QStringLiteral("wallpaper_active"), enable);
    emit desktopStateChanged();
    sendBridgeRequest({
        {QStringLiteral("op"), QStringLiteral("toggle_wallpaper")},
        {QStringLiteral("enable"), enable},
        {QStringLiteral("world"), m_activeWorldId},
    });
    showToast(enable ? QStringLiteral("Applying live desktop wallpaper…") : QStringLiteral("Stopping live wallpaper"), 2400);
    QTimer::singleShot(1200, this, &StudioController::refreshDesktopState);
}

void StudioController::toggleAmbient(bool enable) {
    m_desktop.insert(QStringLiteral("ambient_active"), enable);
    emit desktopStateChanged();
    sendBridgeRequest({
        {QStringLiteral("op"), QStringLiteral("toggle_ambient")},
        {QStringLiteral("enable"), enable},
    });
    showToast(enable ? QStringLiteral("Background ambient audio enabled") : QStringLiteral("Background ambient audio stopped"), 2400);
    QTimer::singleShot(900, this, &StudioController::refreshDesktopState);
}

void StudioController::startScreensaver() {
    sendBridgeRequest({{QStringLiteral("op"), QStringLiteral("start_saver")}});
}

void StudioController::exportCapture(const QString &mode) {
    sendBridgeRequest({
        {QStringLiteral("op"), QStringLiteral("export")},
        {QStringLiteral("mode"), mode},
        {QStringLiteral("world"), m_activeWorldId},
    });
}

void StudioController::copyDiagnostics() {
    sendBridgeRequest({{QStringLiteral("op"), QStringLiteral("diagnostics")}});
}

QString StudioController::updatePillLabel() const {
    if (updateBusy()) {
        const QString st = m_updateState.value(QStringLiteral("state")).toString();
        if (st == QStringLiteral("checking")) return QStringLiteral("Checking…");
        if (st == QStringLiteral("verifying")) return QStringLiteral("Verifying…");
        if (st == QStringLiteral("installing")) return QStringLiteral("Installing…");
        const int pct = qRound(m_updateState.value(QStringLiteral("progress"), 0.0).toDouble() * 100.0);
        return pct > 0 ? QStringLiteral("Updating %1%").arg(pct) : QStringLiteral("Updating…");
    }
    const QString kind = m_updateState.value(QStringLiteral("update_kind")).toString();
    if (kind == QStringLiteral("commit")) {
        const QString sha = m_updateState.value(QStringLiteral("latest_commit")).toString();
        return sha.isEmpty() ? QStringLiteral("↑ Update") : QStringLiteral("↑ Update · %1").arg(sha);
    }
    const QString ver = m_updateState.value(QStringLiteral("latest_version")).toString();
    return ver.isEmpty() ? QStringLiteral("↑ Update") : QStringLiteral("↑ Update · v%1").arg(ver);
}

void StudioController::checkForUpdates(bool force) {
    if (updateBusy()) return;
    m_updateState.insert(QStringLiteral("state"), QStringLiteral("checking"));
    m_updateState.insert(QStringLiteral("busy"), true);
    m_updateState.insert(QStringLiteral("error"), QString());
    m_updateState.insert(QStringLiteral("message"), QStringLiteral("Checking GitHub for updates…"));
    emit updateStateChanged();
    emit statusPillsChanged();
    sendBridgeRequest({
        {QStringLiteral("op"), QStringLiteral("check_updates")},
        {QStringLiteral("force"), force},
    });
}

void StudioController::installUpdate() {
    if (updateBusy()) return;
    if (!m_updateState.value(QStringLiteral("can_auto_install"), false).toBool()) {
        openUpdateUrl();
        return;
    }
    m_updateState.insert(QStringLiteral("state"), QStringLiteral("downloading"));
    m_updateState.insert(QStringLiteral("busy"), true);
    m_updateState.insert(QStringLiteral("progress"), 0.05);
    m_updateState.insert(QStringLiteral("error"), QString());
    m_updateState.insert(QStringLiteral("message"), QStringLiteral("Preparing update…"));
    emit updateStateChanged();
    emit statusPillsChanged();
    sendBridgeRequest({
        {QStringLiteral("op"), QStringLiteral("install_update")},
        {QStringLiteral("studio_pid"), static_cast<qint64>(QCoreApplication::applicationPid())},
    });
}

void StudioController::openUpdateUrl() {
    QString url = m_updateState.value(QStringLiteral("release_url")).toString();
    if (url.isEmpty()) url = QStringLiteral("https://github.com/Slavro-1/lull/releases");
    QDesktopServices::openUrl(QUrl(url));
}

void StudioController::resetAllPreferences() {
    m_pendingSettingsSave.clear();
    m_pendingWorldParamsSave = false;
    sendBridgeRequest({{QStringLiteral("op"), QStringLiteral("reset_all")}});
}

void StudioController::onFlushPendingSaves() {
    if (!m_pendingSettingsSave.isEmpty()) {
        sendBridgeRequest({
            {QStringLiteral("op"), QStringLiteral("save_settings")},
            {QStringLiteral("updates"), QJsonObject::fromVariantMap(m_pendingSettingsSave)},
        });
        m_pendingSettingsSave.clear();
    }
    if (m_pendingWorldParamsSave) {
        sendBridgeRequest({
            {QStringLiteral("op"), QStringLiteral("save_world_params")},
            {QStringLiteral("world_params"), QJsonObject::fromVariantMap(m_worldParams)},
        });
        m_pendingWorldParamsSave = false;
    }
}

void StudioController::onPeriodicTick() {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    /* Focus timer tick & completion chime */
    if (m_focusEndMs > 0) {
        if (now >= m_focusEndMs) {
            m_focusEndMs = 0;
            m_focusMinutes = 0;
            if (m_canvas) m_canvas->queueChime();
            showToast(QStringLiteral("Focus session complete"), 3600);
        }
        emit statusPillsChanged();
    }

    /* Auto-rotation check */
    const double mins = m_settings.value(QStringLiteral("minutes"), 0).toDouble();
    const bool paused = m_clock ? m_clock->paused() : false;
    if (mins > 0.0 && !paused) {
        if (rotationRemainingSec() <= 0.01) {
            rotatePlaylistWorld();
        } else if (m_activeSheet == QStringLiteral("settings")) {
            emit rotationChanged();
        }
    }
}

void StudioController::maybeClick() {
    if (m_canvas && m_settings.value(QStringLiteral("ui_clicks"), false).toBool()) {
        m_canvas->queueClick(1100.0f);
    }
}

void StudioController::showToast(const QString &msg, int ms) {
    m_toastText = msg;
    emit toastChanged();
    m_toastTimer.start(ms);
}

bool StudioController::mediaActive() const {
    return m_media->available() ? m_media->active != nullptr : m_engineStatus.value("media_active").toBool();
}

bool StudioController::mediaPlaying() const {
    return m_media->available() ? (m_media->active && m_media->active->playbackStatus == "Playing") : m_engineStatus.value("media_playing").toBool();
}

bool StudioController::mediaHasArt() const {
    return !m_media->artwork.isEmpty();
}

QString StudioController::mediaArtUrl() const {
    return m_media->artwork;
}

QColor StudioController::mediaAccent() const {
    return m_media->accent;
}

double StudioController::mediaDurationSec() const {
    return m_media->active ? m_media->active->lengthUs / 1e6 : 0;
}

double StudioController::mediaPositionSec() const {
    return m_media->active ? m_media->active->position() / 1e6 : 0;
}

bool StudioController::mediaHasDuration() const {
    return mediaDurationSec() > 0;
}

double StudioController::mediaProgress() const {
    return mediaHasDuration() ? mediaPositionSec()/mediaDurationSec() : (m_media->available() ? 0 : m_engineStatus.value("media_progress").toDouble());
}

QString StudioController::activeWorldClockLabel() const {
    static const QHash<QString, QString> titles = {
        {"aerostat", "Backlit Balloon Silk Dial"},
        {"alcove", "Cedar & Brass Wall Clock"},
        {"aurora", "Solar-Wind Curtain Calligraphy"},
        {"calyx", "Backlit Berry Shadow-Lantern"},
        {"carillon", "Raised Porcelain Hex Dial"},
        {"chladni", "Acoustic Brass-Sand Dial"},
        {"cistern", "Carved Stucco Courtyard Dial"},
        {"coral", "Calcified Reef Numerals"},
        {"counterform", "Kinetic Silkscreen Print Dial"},
        {"cydippe", "Polar Bioluminescent Jelly-Bell"},
        {"ferro", "Liquid-Metal Spike Dial"},
        {"greenhouse", "Victorian Conservatory Clock"},
        {"hifi", "Amplifier Phosphor Clock"},
        {"iris", "Optical Barrel & Reticle"},
        {"mycelium", "Gilded Vascular Relief Dial"},
        {"observatory", "Celestial Solar Sub-Dial"},
        {"pelagic", "Submerged Plankton Shoal"},
        {"prism", "Refracted Spectral Caustics"},
        {"rainroom", "Brass Studio Desk Clock"},
        {"selvedge", "Jacquard Gold-Bullion Sash"},
        {"stratos", "Volumetric Cloud Numerals"},
        {"sumi", "Wet-on-Washi Brush Calligraphy"},
        {"vesper", "Orbital Ring-Plane & Moons"},
        {"yukimi", "Vermilion Sun Woodblock Dial"},
        {"_calibration", "Calibration Reference Clock"},
    };
    return titles.value(m_activeWorldId, activeWorldEntry().value("name").toString() + " Clock");
}

bool StudioController::activeWorldIsDiegetic() const {
    return activeWorldEntry().value("clockZone") == QStringLiteral("diegetic");
}

QString StudioController::mediaAlbum() const {
    return m_media->active ? m_media->active->album : QString();
}

QString StudioController::mediaPlayerName() const {
    return m_media->active ? m_media->active->identity : QString();
}

QString StudioController::mediaTitle() const {
    if (!m_media->available()) return m_engineStatus.value("media_title").toString();
    return m_media->active ? m_media->active->title : QString();
}

QString StudioController::mediaArtist() const {
    if (!m_media->available()) return m_engineStatus.value("media_artist").toString();
    return m_media->active ? m_media->active->artist : QString();
}

bool StudioController::mediaCanPlayPause() const {
    return m_media->active && m_media->active->canControl && (mediaPlaying() ? m_media->active->canPause : m_media->active->canPlay);
}

bool StudioController::mediaCanGoNext() const {
    return m_media->active && m_media->active->canControl && m_media->active->canGoNext;
}

bool StudioController::mediaCanGoPrevious() const {
    return m_media->active && m_media->active->canControl && m_media->active->canGoPrevious;
}

bool StudioController::mediaCanSeek() const {
    return m_media->active && m_media->active->canControl && m_media->active->canSeek && mediaHasDuration() && !m_media->active->trackId.isEmpty();
}

double StudioController::sceneLumaBottomLeft() const {
    return m_engineStatus.value("media_luma_bl", 0.15).toDouble();
}

double StudioController::sceneLumaBottomRight() const {
    return m_engineStatus.value("media_luma_br", 0.15).toDouble();
}
