#include "StudioController.h"

#include "LullCanvasItem.h"
#include "SpringSolver.h"
#include "StudioMetadata.h"
#include "lull/config_store.hpp"
#include "lull/platform_host.hpp"

#include <QClipboard>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QCursor>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QSysInfo>
#include <QUrl>

#include <algorithm>
#include <cmath>
#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace {

QVariant tomlValueToVariant(const lull::toml::Value &v) {
    if (v.isBool()) return v.asBool();
    if (v.isInt()) return static_cast<qint64>(v.asInt());
    if (v.isDouble()) return v.asDouble();
    if (v.isString()) return QString::fromStdString(v.asString());
    if (const auto *arr = v.asArray()) {
        QStringList sl;
        for (const auto &it : *arr) sl.append(QString::fromStdString(it.asString()));
        return sl;
    }
    return {};
}

lull::toml::Value variantToTomlValue(const QVariant &v) {
    switch (v.typeId()) {
        case QMetaType::Bool:
            return lull::toml::Value{v.toBool()};
        case QMetaType::Int:
        case QMetaType::LongLong:
        case QMetaType::UInt:
        case QMetaType::ULongLong:
            return lull::toml::Value{static_cast<int64_t>(v.toLongLong())};
        case QMetaType::Double:
        case QMetaType::Float:
            return lull::toml::Value{v.toDouble()};
        case QMetaType::QStringList:
        case QMetaType::QVariantList: {
            lull::toml::Array arr;
            for (const QString &s : v.toStringList()) {
                arr.push_back(lull::toml::Value{s.toStdString()});
            }
            return lull::toml::Value{std::move(arr)};
        }
        default:
            return lull::toml::Value{v.toString().toStdString()};
    }
}

QString safeRuntimeDir() {
    if (qEnvironmentVariableIsSet("XDG_RUNTIME_DIR")) {
        return qEnvironmentVariable("XDG_RUNTIME_DIR");
    }
#ifndef _WIN32
    const QString fallback = QStringLiteral("/tmp/lull-%1").arg(static_cast<qulonglong>(::getuid()));
    QDir().mkpath(fallback);
    ::chmod(fallback.toUtf8().constData(), 0700);
    return fallback;
#else
    return QDir::tempPath();
#endif
}

QString localSocketEndpoint(const QString &sockName) {
#ifdef _WIN32
    return sockName;
#else
    return QDir(safeRuntimeDir()).filePath(sockName);
#endif
}

bool pingLocalSocket(const QString &sockName) {
    const QString path = localSocketEndpoint(sockName);
#ifndef _WIN32
    if (!QFileInfo::exists(path)) return false;
#endif
    QLocalSocket sock;
    sock.connectToServer(path);
    if (!sock.waitForConnected(150)) return false;
    sock.write("status\n");
    sock.flush();
    const bool ok = sock.waitForReadyRead(220) && sock.read(4096).contains("\"ok\":true");
    sock.disconnectFromServer();
    return ok;
}

QString resolveLullBinary(const QString &repoRoot) {
    const QString inPath = QStandardPaths::findExecutable(QStringLiteral("lull"));
    if (!inPath.isEmpty()) return inPath;
    for (const QString &cand : {
             QDir::homePath() + QStringLiteral("/.local/bin/lull"),
             QStringLiteral("/usr/bin/lull"),
             QStringLiteral("/usr/local/bin/lull"),
             QDir(repoRoot).filePath(QStringLiteral("lull")),
         }) {
        if (QFileInfo::exists(cand) && QFileInfo(cand).isExecutable()) return cand;
    }
    return {};
}

QString resolveLullIdleBinary(const QString &repoRoot) {
    const QString inPath = QStandardPaths::findExecutable(QStringLiteral("lull-idle"));
    if (!inPath.isEmpty()) return inPath;
    for (const QString &cand : {
             QDir::homePath() + QStringLiteral("/.local/bin/lull-idle"),
             QStringLiteral("/usr/bin/lull-idle"),
             QStringLiteral("/usr/local/bin/lull-idle"),
             QDir(repoRoot).filePath(QStringLiteral("lull-idle")),
         }) {
        if (QFileInfo::exists(cand) && QFileInfo(cand).isExecutable()) return cand;
    }
    return {};
}

int readIdleSnoozeMinutes() {
#if defined(Q_OS_LINUX)
    const QString kind = qEnvironmentVariableIsSet("XDG_SESSION_TYPE")
        ? qEnvironmentVariable("XDG_SESSION_TYPE")
        : (qEnvironmentVariableIsSet("WAYLAND_DISPLAY") ? QStringLiteral("wayland")
           : (qEnvironmentVariableIsSet("DISPLAY") ? QStringLiteral("x11") : QStringLiteral("unknown")));
    const QString display = (kind == QStringLiteral("wayland"))
        ? qEnvironmentVariable("WAYLAND_DISPLAY")
        : qEnvironmentVariable("DISPLAY");
    const QByteArray key = (kind + QLatin1Char('/') + display).toUtf8();
    const QString hash = QString::fromLatin1(
        QCryptographicHash::hash(key, QCryptographicHash::Sha256).toHex().left(16));
    const QString runtimeDir = qEnvironmentVariableIsSet("XDG_RUNTIME_DIR")
        ? qEnvironmentVariable("XDG_RUNTIME_DIR")
        : QStringLiteral("/run/user/%1").arg(static_cast<qulonglong>(::getuid()));
    QString pausePath = QDir(runtimeDir).filePath(QStringLiteral("lull-idle-%1/paused_until").arg(hash));
    if (!QFileInfo::exists(pausePath)) {
        const QStringList dirs = QDir(runtimeDir).entryList({QStringLiteral("lull-idle-*")}, QDir::Dirs);
        for (const QString &d : dirs) {
            const QString cand = QDir(runtimeDir).filePath(d + QStringLiteral("/paused_until"));
            if (QFileInfo::exists(cand)) {
                pausePath = cand;
                break;
            }
        }
    }
    QFile pf(pausePath);
    if (!pf.open(QIODevice::ReadOnly)) return 0;
    const QString raw = QString::fromUtf8(pf.readAll()).trimmed();
    if (raw == QStringLiteral("forever") || raw == QStringLiteral("indefinite")) return -1;
    bool ok = false;
    const double untilEpoch = raw.toDouble(&ok);
    if (!ok) return 0;
    const double remSec = untilEpoch - static_cast<double>(QDateTime::currentSecsSinceEpoch());
    if (remSec <= 0.0) return 0;
    return std::max(1, static_cast<int>(std::ceil(remSec / 60.0)));
#else
    return 0;
#endif
}

} // namespace

StudioController::StudioController(const QString &repoRoot,
                                   const QString &initialWorldArg,
                                   int tourOverride,
                                   QObject *parent)
    : QObject(parent),
      m_media(new MediaService(this)),
      m_telemetry(new LiveTelemetryService(QString::fromStdString(lull::ConfigStore::defaultCacheDir()), this)),
      m_repoRoot(repoRoot),
      m_initialWorldArg(initialWorldArg),
      m_tourOverride(tourOverride) {
    LullCanvasItem::setStudioMediaPlaying(m_media->available() ? 0 : -1);
    connect(this, &StudioController::settingsChanged, this, &StudioController::mediaChanged);
    connect(m_media, &MediaService::progressChanged, this, &StudioController::mediaProgressChanged);
    connect(m_media, &MediaService::changed, this, [this] {
        LullCanvasItem::setStudioMediaPlaying(m_media->available() ? int(mediaPlaying()) : -1);
        LullCanvasItem::setStudioMediaAccent(mediaAccent());
        emit mediaChanged();
    });
    connect(m_telemetry, &LiveTelemetryService::telemetryUpdated, this,
            [this](const lull::LiveExternalState &st, bool onBattery) {
                if (m_canvas) m_canvas->applyLiveTelemetry(st);
                if (m_onBattery != onBattery) {
                    m_onBattery = onBattery;
                    updatePacing();
                }
                emit weatherStatusChanged();
            });
    connect(m_telemetry, &LiveTelemetryService::locationResolved, this,
            [this](double lat, double lon, const QString &city, bool fromCitySearch) {
                if (fromCitySearch) {
                    updateSettings(QVariantMap{
                        {QStringLiteral("lat"), lat},
                        {QStringLiteral("lon"), lon},
                        {QStringLiteral("weather_city"), city},
                        {QStringLiteral("weather_enabled"), true},
                        {QStringLiteral("show_weather"), true},
                    });
                    showToast(QStringLiteral("Location synced · %1").arg(city), 2800);
                } else {
                    pushAllStateToEngine();
                }
                emit weatherStatusChanged();
            });
    connect(m_telemetry, &LiveTelemetryService::citySearchFailed, this,
            [this](const QString &msg) {
                showToast(msg, 3000);
                emit weatherStatusChanged();
            });
    connect(this, &StudioController::settingsChanged, this, &StudioController::effectiveClockZoneChanged);
    connect(this, &StudioController::settingsChanged, this, &StudioController::weatherStatusChanged);
    connect(this, &StudioController::activeWorldChanged, this, &StudioController::effectiveClockZoneChanged);
    buildStaticCatalogs();
    m_lastRotateMs = QDateTime::currentMSecsSinceEpoch();

    // Load VERSION file natively
    QFile vf(QDir(m_repoRoot).filePath(QStringLiteral("VERSION")));
    if (vf.open(QIODevice::ReadOnly)) {
        const QString v = QString::fromUtf8(vf.readAll()).trimmed();
        if (!v.isEmpty()) m_appVersion = v;
    }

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

    m_thumbTimer.setInterval(2000);
    connect(&m_thumbTimer, &QTimer::timeout, this, &StudioController::refreshCatalogThumbnails);
}

StudioController::~StudioController() {
    setCursorHidden(false);
    m_ipcServer.close();
    if (!m_ipcSocketPath.isEmpty()) {
        QLocalServer::removeServer(m_ipcSocketPath);
    }
}

void StudioController::buildStaticCatalogs() {
    StudioMetadata &meta = StudioMetadata::instance();
    meta.loadFromRoot(m_repoRoot);
    m_moodCollections = meta.moodCollections();
    m_soundGroups = meta.soundGroups();
    m_layer2Choices = meta.layer2Choices();
    m_clockStyles = meta.clockStyles();
    m_clockPositions = meta.clockPositions();
    m_playlistChoices = meta.playlistChoices();
}

void StudioController::loadNativeConfig() {
    const lull::StudioSettings loaded = lull::ConfigStore::loadStudioSettings();
    const lull::toml::Table tbl = lull::ConfigStore::settingsToTable(loaded);
    m_settings.clear();
    for (const auto &[k, v] : tbl) {
        m_settings.insert(QString::fromStdString(k), tomlValueToVariant(v));
    }

    const lull::WorldParamsMap wp = lull::ConfigStore::loadWorldParams();
    m_worldParams.clear();
    for (const auto &[wid, kv] : wp) {
        QVariantMap wm;
        for (const auto &[pk, pv] : kv) {
            wm.insert(QString::fromStdString(pk), pv);
        }
        m_worldParams.insert(QString::fromStdString(wid), wm);
    }

    if (m_clock) {
        m_clock->setReducedMotion(m_settings.value(QStringLiteral("reduced_motion"), false).toBool());
    }
}

bool StudioController::startBridgeAndLoadSync() {
    // Pure native C++20 config + telemetry startup (zero Python subprocess!)
    loadNativeConfig();
    m_desktop = probeDesktopStateNative();

    const QString localSha = currentLocalCommit();
    const bool hasGitCheckout = !resolveGitSourceDir().isEmpty();
#if defined(Q_OS_WIN)
    const bool canAutoInstall = false;
#else
    const bool canAutoInstall = true;
#endif
    m_updateState = QVariantMap{
        {QStringLiteral("state"), QStringLiteral("idle")},
        {QStringLiteral("available"), false},
        {QStringLiteral("busy"), false},
        {QStringLiteral("progress"), 0.0},
        {QStringLiteral("current_version"), m_appVersion},
        {QStringLiteral("latest_version"), m_appVersion},
        {QStringLiteral("update_kind"), QStringLiteral("none")},
        {QStringLiteral("latest_commit"), QString()},
        {QStringLiteral("commit_summary"), QString()},
        {QStringLiteral("local_commit"), localSha.left(7)},
        {QStringLiteral("release_url"), QStringLiteral("https://github.com/Slavro-1/lull/releases")},
        {QStringLiteral("install_method"), hasGitCheckout ? QStringLiteral("git") : QStringLiteral("release")},
        {QStringLiteral("install_label"), hasGitCheckout ? QStringLiteral("Auto-update ready") : QStringLiteral("Desktop App")},
        {QStringLiteral("can_auto_install"), canAutoInstall},
        {QStringLiteral("needs_auth"), false},
        {QStringLiteral("message"), QStringLiteral("Lull v%1").arg(m_appVersion)},
        {QStringLiteral("error"), QString()},
        {QStringLiteral("relaunching"), false},
    };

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

    if (m_telemetry) {
        m_telemetry->configure(
            m_settings.value(QStringLiteral("weather_enabled"), false).toBool(),
            m_settings.value(QStringLiteral("lat"), 0.0).toDouble(),
            m_settings.value(QStringLiteral("lon"), 0.0).toDouble(),
            m_settings.value(QStringLiteral("weather_city")).toString());
        m_telemetry->start();
    }

    if (m_settings.value(QStringLiteral("check_updates"), true).toBool() &&
        qEnvironmentVariableIntValue("LULL_OFFLINE") == 0 &&
        qEnvironmentVariableIntValue("LULL_QT_BRIDGE_NO_LIVE") == 0) {
        QTimer::singleShot(2400, this, [this]() { checkForUpdates(false); });
    }

    // Stop any background ambient daemon from when Lull was closed so Studio never duplicates audio
    m_ambientOnClose = m_desktop.value(QStringLiteral("ambient_active"), false).toBool();
    if (pingLocalSocket(QStringLiteral("lull-ambient.sock"))) {
        QLocalSocket sock;
        sock.connectToServer(localSocketEndpoint(QStringLiteral("lull-ambient.sock")));
        if (sock.waitForConnected(250)) {
            sock.write("quit\n");
            sock.flush();
            sock.waitForBytesWritten(250);
            sock.waitForReadyRead(350);
            sock.disconnectFromServer();
        }
#if !defined(Q_OS_WIN)
        QProcess::execute(QStringLiteral("pkill"), {QStringLiteral("-TERM"), QStringLiteral("-f"),
                                                    QStringLiteral("lull-stage --ambient")});
#endif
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
            checkStudioOcclusion();
            updatePacing();
        });
        connect(m_window, &QWindow::activeChanged, this, [this]() {
            if (m_window && m_window->isActive() && m_clock) {
                m_clock->setExternalPaused(false);
            } else {
                checkStudioOcclusion();
            }
            updatePacing();
        });
    }
    if (m_clock) {
        m_clock->setReducedMotion(m_settings.value(QStringLiteral("reduced_motion"), false).toBool());
        connect(m_clock, &SpringClock::pausedChanged, this, [this]() {
            if (m_telemetry && m_clock) {
                m_telemetry->setPaused(m_clock->paused());
            }
        });
    }
    if (m_canvas) {
        connect(m_canvas, &LullCanvasItem::catalogChanged, this, &StudioController::onCatalogLoaded);
        connect(m_canvas, &LullCanvasItem::statusChanged, this, &StudioController::onCanvasStatusUpdated);
        m_canvas->selectWorld(m_activeWorldId, true);
        pushAllStateToEngine();
    }

    m_occlusionTimer.setInterval(600);
    connect(&m_occlusionTimer, &QTimer::timeout, this, &StudioController::checkStudioOcclusion);
    m_occlusionTimer.start();

    startIpcServer();
    m_periodicTimer.start();
}

void StudioController::checkStudioOcclusion() {
    if (!m_clock || !m_window) return;
    if (!m_window->isVisible() || (m_window->windowStates() & Qt::WindowMinimized)) {
        m_clock->setExternalPaused(false);
        return;
    }
    if (m_window->isActive() || isFullscreen()) {
        // Active or fullscreen Studio window itself is never paused by another fullscreen app
        const bool saverRunning = pingLocalSocket(QStringLiteral("lull-saver.sock"));
        m_clock->setExternalPaused(saverRunning, saverRunning ? QStringLiteral("saver") : QString());
        return;
    }
    if (pingLocalSocket(QStringLiteral("lull-saver.sock"))) {
        m_clock->setExternalPaused(true, QStringLiteral("saver"));
        return;
    }
    const auto occ = lull::platform::checkWindowOcclusion(m_window, true);
    if (occ == lull::platform::OcclusionReason::FullscreenApp) {
        m_clock->setExternalPaused(true, QStringLiteral("fullscreen"));
    } else if (occ == lull::platform::OcclusionReason::OtherDesktop) {
        m_clock->setExternalPaused(true, QStringLiteral("workspace"));
    } else if (occ == lull::platform::OcclusionReason::DisplayOff) {
        m_clock->setExternalPaused(true, QStringLiteral("display_off"));
    } else {
        m_clock->setExternalPaused(false);
    }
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

    // Hand off ambient audio to the headless daemon ONLY when closing Studio (never while Studio is open)
    if (m_ambientOnClose && !m_suppressAmbientOnExit) {
        const QString stageBin = nativeStageBinaryPath();
        if (!stageBin.isEmpty()) {
            QProcess::startDetached(stageBin, {QStringLiteral("--ambient"), QStringLiteral("--world"), m_activeWorldId});
        } else {
            const QString lullBin = resolveLullBinary(m_repoRoot);
            if (!lullBin.isEmpty()) {
                QProcess::startDetached(lullBin, {QStringLiteral("--ambient")});
            }
        }
    }
}

void StudioController::startIpcServer() {
    m_ipcSocketPath = localSocketEndpoint(QStringLiteral("lull-stage.sock"));
    QLocalServer::removeServer(m_ipcSocketPath);
    if (m_ipcServer.listen(m_ipcSocketPath)) {
#ifndef _WIN32
        ::chmod(m_ipcSocketPath.toUtf8().constData(), 0600);
#endif
        connect(&m_ipcServer, &QLocalServer::newConnection, this, &StudioController::onIpcNewConnection);
    }
}

void StudioController::onIpcNewConnection() {
    while (QLocalSocket *sock = m_ipcServer.nextPendingConnection()) {
        connect(sock, &QLocalSocket::readyRead, sock, [this, sock]() {
            const QByteArray raw = sock->read(4096);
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
            {QStringLiteral("pause_reason"), paused ? m_clock->pauseReason() : QString()},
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
                {QStringLiteral("sound_preset"), StudioMetadata::instance().normalizeSoundAlias(arg)},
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
        setSetting(QStringLiteral("sound_layer2"), StudioMetadata::instance().normalizeSoundAlias(arg));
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
        loadNativeConfig();
        emit settingsChanged();
        emit activeWorldChanged();
        emit rotationChanged();
        pushAllStateToEngine();
        return {{QStringLiteral("ok"), true}};
    }

    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("unsupported command: ") + verb}};
}

QString StudioController::nativeStageBinaryPath() const {
#if defined(Q_OS_WIN)
    const QString exeName = QStringLiteral("lull-stage.exe");
#else
    const QString exeName = QStringLiteral("lull-stage");
#endif
    const QString beside = QDir(QCoreApplication::applicationDirPath()).filePath(exeName);
    if (QFileInfo::exists(beside)) return beside;
    const QString inRepo = QDir(m_repoRoot).filePath(QStringLiteral("qt_studio/bin/") + exeName);
    if (QFileInfo::exists(inRepo)) return inRepo;
    return {};
}

QString StudioController::resolveGitSourceDir() const {
    const QStringList candidates = {
        m_repoRoot,
        QDir::homePath() + QStringLiteral("/lull"),
        QDir::homePath() + QStringLiteral("/Lull"),
    };
    for (const QString &dir : candidates) {
        if (!dir.isEmpty() && QFileInfo::exists(QDir(dir).filePath(QStringLiteral(".git"))) &&
            QFileInfo::exists(QDir(dir).filePath(QStringLiteral("CMakeLists.txt")))) {
            return dir;
        }
    }
    return {};
}

QString StudioController::currentLocalCommit() const {
    const QString gitDir = resolveGitSourceDir();
    if (!gitDir.isEmpty()) {
        QProcess p;
        p.start(QStringLiteral("git"), {QStringLiteral("-C"), gitDir, QStringLiteral("rev-parse"), QStringLiteral("HEAD")});
        if (p.waitForFinished(1500) && p.exitCode() == 0) {
            const QString liveSha = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
            if (!liveSha.isEmpty()) return liveSha;
        }
    }
#if defined(LULL_BUILD_COMMIT)
    const QString built = QStringLiteral(LULL_BUILD_COMMIT).trimmed();
    if (!built.isEmpty()) return built;
#endif
    return {};
}

QVariantMap StudioController::probeDesktopStateNative() const {
    bool idleEnabled = false;
    int idleMinutes = 13;
    bool ambientBg = false;
    const QString idleCfgPath = QDir(QString::fromStdString(lull::ConfigStore::defaultConfigDir()))
                                    .filePath(QStringLiteral("settings.toml"));
    auto parsed = lull::toml::parseFile(idleCfgPath.toStdString());
    if (parsed.ok) {
        if (const auto *v = lull::toml::findKey(parsed.root, "idle_enabled")) idleEnabled = v->asBool(false);
        if (const auto *v = lull::toml::findKey(parsed.root, "idle_minutes")) {
            idleMinutes = static_cast<int>(std::lround(v->asDouble(13.0)));
        }
        if (const auto *v = lull::toml::findKey(parsed.root, "ambient_background")) {
            ambientBg = v->asBool(false);
        }
    }

    const bool wpActive = pingLocalSocket(QStringLiteral("lull-wallpaper.sock"));

    const bool wpSupported = true;
    const QString wpStatus = wpActive
        ? (ambientBg ? QStringLiteral("Live wallpaper is running")
                     : QStringLiteral("Live wallpaper is running · Silent unless background audio is on"))
        : QStringLiteral("Ready for your desktop · Silent unless background audio is on");

    return QVariantMap{
        {QStringLiteral("idle_enabled"), idleEnabled},
        {QStringLiteral("idle_minutes"), idleMinutes},
        {QStringLiteral("snooze_minutes"), readIdleSnoozeMinutes()},
        {QStringLiteral("wallpaper_supported"), wpSupported},
        {QStringLiteral("wallpaper_status"), wpStatus},
        {QStringLiteral("wallpaper_active"), wpActive},
        {QStringLiteral("ambient_active"), ambientBg},
    };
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

    // If any supported world is missing a cached thumbnail (e.g. first launch), generate
    // them in the background and populate thumbUrl live as files land on disk.
    bool missingThumbs = false;
    for (const QVariant &v : m_catalog) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("supported"), true).toBool() &&
            m.value(QStringLiteral("thumbUrl")).toString().isEmpty()) {
            missingThumbs = true;
            break;
        }
    }
    const bool isBench = QCoreApplication::arguments().contains(QStringLiteral("--bench")) ||
                         qEnvironmentVariableIntValue("LULL_QT_BRIDGE_NO_LIVE") != 0;
    if (missingThumbs && !isBench) {
        if (!m_thumbGenStarted) {
            m_thumbGenStarted = true;
            const QString stageBin = nativeStageBinaryPath();
            if (!stageBin.isEmpty()) {
                QProcess proc;
                proc.setProgram(stageBin);
                proc.setArguments({
                    QStringLiteral("--worlds-dir"), QDir(m_repoRoot).filePath(QStringLiteral("worlds")),
                    QStringLiteral("--gen-thumbs"),
                });
                proc.setStandardInputFile(QProcess::nullDevice());
                proc.setStandardOutputFile(QProcess::nullDevice());
                proc.setStandardErrorFile(QProcess::nullDevice());
                proc.startDetached();
            }
        }
        m_thumbPollCount = 0;
        if (!m_thumbTimer.isActive()) m_thumbTimer.start();
    }
}

void StudioController::refreshCatalogThumbnails() {
    ++m_thumbPollCount;
    const QString cacheBase = qEnvironmentVariableIsSet("XDG_CACHE_HOME")
        ? (qEnvironmentVariable("XDG_CACHE_HOME") + QStringLiteral("/lull"))
        : (QDir::homePath() + QStringLiteral("/.cache/lull"));
    const QString thumbDir = cacheBase + QStringLiteral("/thumbs/");

    bool changed = false;
    bool stillMissing = false;
    for (int i = 0; i < m_catalog.size(); ++i) {
        QVariantMap m = m_catalog[i].toMap();
        if (!m.value(QStringLiteral("supported"), true).toBool()) continue;
        if (!m.value(QStringLiteral("thumbUrl")).toString().isEmpty()) continue;
        const QString id = m.value(QStringLiteral("id")).toString();
        const QString thumbPath = thumbDir + id + QStringLiteral(".png");
        if (QFileInfo::exists(thumbPath)) {
            m.insert(QStringLiteral("thumbUrl"), QUrl::fromLocalFile(thumbPath).toString());
            m_catalog[i] = m;
            changed = true;
        } else {
            stillMissing = true;
        }
    }
    if (changed) {
        emit catalogChanged();
        emit activeWorldChanged();
    }
    if (!stillMissing || m_thumbPollCount >= 30) {
        m_thumbTimer.stop();
    }
}

int StudioController::displayRefreshHz() const {
    return m_canvas ? m_canvas->displayRefreshHz() : 60;
}

void StudioController::updatePacing() {
    if (!m_canvas) return;
    const bool eco = m_settings.value(QStringLiteral("battery_auto_eco"), true).toBool() &&
                     (m_onBattery || m_engineStatus.value(QStringLiteral("on_battery")).toBool());
    const bool isFs = isFullscreen();
    const bool unfocused = m_window && !m_window->isActive() && !isFs;
    const int maxFps = qBound(15, m_settings.value(QStringLiteral("fps"), 60).toInt(), 240);
    const int ecoFps = qBound(5, m_settings.value(QStringLiteral("eco_fps"), 30).toInt(), 60);
    m_canvas->setFrameCap(maxFps, ecoFps, unfocused, !isFs || unfocused);
    m_canvas->setPacingMode((eco || unfocused) ? QStringLiteral("silent") :
        m_settings.value(QStringLiteral("pacing"), QStringLiteral("whisper")).toString());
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
    double effLat = m_settings.value(QStringLiteral("lat"), 0.0).toDouble();
    double effLon = m_settings.value(QStringLiteral("lon"), 0.0).toDouble();
    if (effLat == 0.0 && effLon == 0.0 && m_telemetry) {
        effLat = m_telemetry->effectiveLat();
        effLon = m_telemetry->effectiveLon();
    }
    m_canvas->applySceneTuning(
        static_cast<float>(m_speed),
        static_cast<float>(m_settings.value(QStringLiteral("bloom"), 1.0).toDouble()),
        static_cast<float>(m_settings.value(QStringLiteral("audio_gain"), 1.0).toDouble()),
        m_settings.value(QStringLiteral("touch_canvas"), true).toBool(),
        m_settings.value(QStringLiteral("terrarium_memory"), true).toBool(),
        m_settings.value(QStringLiteral("weather_enabled"), false).toBool(),
        effLat,
        effLon,
        m_settings.value(QStringLiteral("render_quality"), QStringLiteral("auto")).toString(),
        m_settings.value(QStringLiteral("time_of_day"), QStringLiteral("auto")).toString()
    );
    if (m_telemetry) {
        m_telemetry->configure(
            m_settings.value(QStringLiteral("weather_enabled"), false).toBool(),
            m_settings.value(QStringLiteral("lat"), 0.0).toDouble(),
            m_settings.value(QStringLiteral("lon"), 0.0).toDouble(),
            m_settings.value(QStringLiteral("weather_city")).toString());
    }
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
            showToast(wid + QStringLiteral(" isn't supported by this graphics driver"));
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

QVariantMap StudioController::createCustomWorld(const QString &name,
                                                const QString &sourceUrlOrPath,
                                                const QString &atmosphere,
                                                const QString &soundPreset) {
    auto fail = [this](const QString &msg) -> QVariantMap {
        showToast(msg, 3400);
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), msg}};
    };

    QString srcPath = sourceUrlOrPath.trimmed();
    if (srcPath.startsWith(QStringLiteral("file://"))) {
        srcPath = QUrl(srcPath).toLocalFile();
    }
    QFileInfo srcInfo(srcPath);
    if (!srcInfo.exists() || !srcInfo.isFile()) {
        return fail(QStringLiteral("Please choose a photo or video file first."));
    }
    const QString canonicalSrc = srcInfo.canonicalFilePath();
    if (canonicalSrc.isEmpty()) {
        return fail(QStringLiteral("Could not resolve selected media file."));
    }

    QString displayName = name.trimmed();
    if (displayName.isEmpty()) displayName = srcInfo.completeBaseName();
    if (displayName.isEmpty()) displayName = QStringLiteral("Custom Scene");
    if (displayName.size() > 48) displayName = displayName.left(48).trimmed();

    QString slug = displayName.toLower();
    slug.replace(QRegularExpression(QStringLiteral("[^a-z0-9]+")), QStringLiteral("_"));
    slug.remove(QRegularExpression(QStringLiteral("^_+|_+$")));
    if (slug.isEmpty()) slug = QStringLiteral("custom_world");
    slug = QStringLiteral("custom_") + slug;

    const QString userRoot = QString::fromStdString(lull::ConfigStore::defaultUserWorldsDir());
    QDir rootDir(userRoot);
    if (!rootDir.mkpath(QStringLiteral("."))) {
        return fail(QStringLiteral("Could not create custom worlds folder."));
    }

    // Ensure unique slug
    QString finalSlug = slug;
    int suffix = 2;
    while (QFileInfo::exists(rootDir.filePath(finalSlug))) {
        finalSlug = QStringLiteral("%1_%2").arg(slug).arg(suffix++);
    }

    const QString worldDirPath = rootDir.filePath(finalSlug);
    if (!QDir().mkpath(worldDirPath)) {
        return fail(QStringLiteral("Could not create world directory."));
    }

    const QString ext = srcInfo.suffix().toLower();
    const bool isVideo = (ext == QStringLiteral("mp4") || ext == QStringLiteral("webm") ||
                          ext == QStringLiteral("mkv") || ext == QStringLiteral("mov") ||
                          ext == QStringLiteral("gif") || ext == QStringLiteral("m4v"));

    const QString platePath = QDir(worldDirPath).filePath(QStringLiteral("plate_bg.png"));
    const QString thumbPath = QDir(worldDirPath).filePath(QStringLiteral("thumb.png"));

    if (isVideo) {
        const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
        if (ffmpeg.isEmpty()) {
            QDir(worldDirPath).removeRecursively();
            return fail(QStringLiteral("Install ffmpeg to import video clips, or pick a photo instead."));
        }
        // Extract a crisp 4x4 (16-frame) animated loop atlas (960x540 per tile -> 3840x2160)
        // Lock ffmpeg to local files only (prevents protocol/flag injection from crafted filenames)
        const QString ffInput = QStringLiteral("file:") + canonicalSrc;
        QProcess ff;
        ff.start(ffmpeg, {
            QStringLiteral("-y"),
            QStringLiteral("-protocol_whitelist"), QStringLiteral("file"),
            QStringLiteral("-i"), ffInput,
            QStringLiteral("-vf"),
            QStringLiteral("fps=4,scale=960:540:force_original_aspect_ratio=increase,crop=960:540,tile=4x4"),
            QStringLiteral("-frames:v"), QStringLiteral("1"),
            platePath
        });
        if (!ff.waitForFinished(25000) || ff.exitCode() != 0 || !QFileInfo::exists(platePath)) {
            QDir(worldDirPath).removeRecursively();
            return fail(QStringLiteral("Could not import that video clip (try a shorter MP4/WebM)."));
        }
        QProcess ffThumb;
        ffThumb.start(ffmpeg, {
            QStringLiteral("-y"),
            QStringLiteral("-protocol_whitelist"), QStringLiteral("file"),
            QStringLiteral("-i"), ffInput,
            QStringLiteral("-vf"),
            QStringLiteral("scale=512:288:force_original_aspect_ratio=increase,crop=512:288"),
            QStringLiteral("-frames:v"), QStringLiteral("1"),
            thumbPath
        });
        ffThumb.waitForFinished(10000);
    } else {
        QImage img(canonicalSrc);
        if (img.isNull()) {
            QDir(worldDirPath).removeRecursively();
            return fail(QStringLiteral("Could not read that image file."));
        }
        // Crisp 16:9 cover crop up to 1920x1080 (never blurs smaller images)
        const int targetW = std::min(1920, std::max(img.width(), 1280));
        const int targetH = (targetW * 9) / 16;
        QImage scaled = img.scaled(targetW, targetH, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        const int cx = std::max(0, (scaled.width() - targetW) / 2);
        const int cy = std::max(0, (scaled.height() - targetH) / 2);
        QImage plate = scaled.copy(cx, cy, std::min(targetW, scaled.width()), std::min(targetH, scaled.height()));
        if (!plate.save(platePath, "PNG")) {
            QDir(worldDirPath).removeRecursively();
            return fail(QStringLiteral("Failed to save custom world image."));
        }
        QImage thumb = plate.scaled(512, 288, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        thumb.save(thumbPath, "PNG");
    }

    int atmoMode = -1; // none (untouched original photo/video)
    QString safeAtmo = QStringLiteral("none");
    QString atmoLabel = QStringLiteral("Original");
    if (atmosphere == QStringLiteral("none") || atmosphere.trimmed().isEmpty()) {
        atmoMode = -1; safeAtmo = QStringLiteral("none"); atmoLabel = QStringLiteral("Original");
    } else if (atmosphere == QStringLiteral("motion") || atmosphere == QStringLiteral("clean")) {
        atmoMode = 0; safeAtmo = QStringLiteral("motion"); atmoLabel = QStringLiteral("Gentle motion");
    } else if (atmosphere == QStringLiteral("rain")) {
        atmoMode = 1; safeAtmo = QStringLiteral("rain"); atmoLabel = QStringLiteral("Rain on glass");
    } else if (atmosphere == QStringLiteral("snow")) {
        atmoMode = 2; safeAtmo = QStringLiteral("snow"); atmoLabel = QStringLiteral("Falling snow");
    } else if (atmosphere == QStringLiteral("dust") || atmosphere == QStringLiteral("fireflies")) {
        atmoMode = 3; safeAtmo = QStringLiteral("dust"); atmoLabel = QStringLiteral("Glowing dust");
    } else if (atmosphere == QStringLiteral("sunbeams")) {
        atmoMode = 4; safeAtmo = QStringLiteral("sunbeams"); atmoLabel = QStringLiteral("Sunbeams");
    } else if (atmosphere == QStringLiteral("stars")) {
        atmoMode = 5; safeAtmo = QStringLiteral("stars"); atmoLabel = QStringLiteral("Twinkling stars");
    }

    QString sound = soundPreset.trimmed().toLower();
    sound.remove(QRegularExpression(QStringLiteral("[^a-z0-9_]")));
    if (sound.isEmpty()) sound = QStringLiteral("none");

    QString safeName = displayName;
    safeName.remove(QRegularExpression(QStringLiteral("[\\r\\n\\t]")));
    safeName.replace(QLatin1Char('\\'), QLatin1Char(' '));
    safeName.replace(QLatin1Char('"'), QLatin1Char('\''));

    const QString subtitle = (atmoMode < 0)
        ? (isVideo ? QStringLiteral("Custom video") : QStringLiteral("Custom photo"))
        : (isVideo ? QStringLiteral("Custom video · %1").arg(atmoLabel)
                   : QStringLiteral("Custom photo · %1").arg(atmoLabel));

    const QString tomlText = QStringLiteral(
        "name = \"%1\"\n"
        "subtitle = \"%2\"\n"
        "category = \"Custom\"\n"
        "tags = \"custom,living,photo,video,%3\"\n"
        "sound = \"%4\"\n"
        "main_shader = \"main.frag\"\n"
        "clock_zone = \"top_left\"\n"
        "exposure = %5\n"
        "bloom_threshold = 0.85\n"
        "bloom_intensity = %6\n"
        "vignette = %7\n"
        "grain = %8\n"
        "render_scale = 1.0\n"
        "solar_reactive = %9\n\n"
        "[plates]\n"
        "albedo = \"plate_bg.png\"\n\n"
        "[[param]]\n"
        "name = \"intensity\"\n"
        "label = \"Effect Strength\"\n"
        "min = 0.0\n"
        "max = 1.0\n"
        "default = 0.65\n\n"
        "[[param]]\n"
        "name = \"motion\"\n"
        "label = \"Motion\"\n"
        "min = 0.0\n"
        "max = 1.0\n"
        "default = %10\n\n"
        "[[param]]\n"
        "name = \"warmth\"\n"
        "label = \"Warmth\"\n"
        "min = 0.0\n"
        "max = 1.0\n"
        "default = 0.50\n\n"
        "[[param]]\n"
        "name = \"night_tint\"\n"
        "label = \"Day/Night Sync\"\n"
        "min = 0.0\n"
        "max = 1.0\n"
        "default = %11\n"
    ).arg(safeName, subtitle, safeAtmo, sound,
          atmoMode < 0 ? QStringLiteral("1.0") : QStringLiteral("1.02"),
          atmoMode < 0 ? QStringLiteral("0.0") : QStringLiteral("0.22"),
          atmoMode < 0 ? QStringLiteral("0.0") : QStringLiteral("0.12"),
          atmoMode < 0 ? QStringLiteral("0.0") : QStringLiteral("0.003"),
          atmoMode < 0 ? QStringLiteral("false") : QStringLiteral("true"),
          atmoMode == 0 ? QStringLiteral("0.50") : QStringLiteral("0.0"),
          atmoMode < 0 ? QStringLiteral("0.0") : QStringLiteral("0.35"));

    const QString fragText = QStringLiteral(
        "#version 460 core\n"
        "const int ATMO_MODE = %1;\n"
        "const int IS_VIDEO = %2;\n\n"
        "vec3 sampleBase(vec2 uv, float t, float motion) {\n"
        "    if (IS_VIDEO == 1) {\n"
        "        float speed = mix(2.2, 6.5, motion);\n"
        "        float f = mod(t * speed, 16.0);\n"
        "        int i0 = int(floor(f));\n"
        "        int i1 = (i0 + 1) % 16;\n"
        "        float blend = smoothstep(0.0, 1.0, fract(f));\n"
        "        vec2 c0 = vec2(float(i0 % 4), float(i0 / 4));\n"
        "        vec2 c1 = vec2(float(i1 % 4), float(i1 / 4));\n"
        "        vec2 padUv = clamp(uv, 0.008, 0.992);\n"
        "        vec3 a = texture(u_PlateAlbedo, (c0 + padUv) * 0.25).rgb;\n"
        "        vec3 b = texture(u_PlateAlbedo, (c1 + padUv) * 0.25).rgb;\n"
        "        return mix(a, b, blend);\n"
        "    }\n"
        "    return texture(u_PlateAlbedo, clamp(uv, 0.002, 0.998)).rgb;\n"
        "}\n\n"
        "void main() {\n"
        "    float intensity = clamp(u_Param0.x, 0.0, 1.0);\n"
        "    float motion = clamp(u_Param0.y, 0.0, 1.0);\n"
        "    float warmth = clamp(u_Param0.z, 0.0, 1.0);\n"
        "    float daySync = clamp(u_Param0.w, 0.0, 1.0);\n"
        "    float t = u_Time;\n"
        "    vec2 uv = vec2(v_UV.x, 1.0 - v_UV.y);\n"
        "    float aspect = u_Resolution.x / max(u_Resolution.y, 1.0);\n\n"
        "    if (ATMO_MODE < 0) {\n"
        "        // Pure untouched photo or video (no forced zoom, tilt, or overlay)\n"
        "        vec3 col = sampleBase(uv, t, motion);\n"
        "        FragColor = vec4(col, 1.0);\n"
        "        return;\n"
        "    }\n\n"
        "    // Only apply gentle breathing/parallax when Gentle Motion is explicitly chosen (zero unwanted sway!)\n"
        "    vec2 baseUv = uv;\n"
        "    if (ATMO_MODE == 0 && motion > 0.001) {\n"
        "        float breath = 1.0 + (0.016 * motion) * sin(t * 0.22);\n"
        "        vec2 drift = vec2(sin(t * 0.13), cos(t * 0.11)) * (0.005 * motion);\n"
        "        baseUv = (uv - 0.5) / breath + 0.5 + drift + u_Parallax * (0.012 * motion);\n"
        "    }\n\n"
        "    vec2 refractOff = vec2(0.0);\n"
        "    float rainGloss = 0.0;\n"
        "    if (ATMO_MODE == 1 && intensity > 0.01) {\n"
        "        for (int layer = 0; layer < 2; ++layer) {\n"
        "            float sc = layer == 0 ? 18.0 : 32.0;\n"
        "            vec2 st = vec2(uv.x * aspect * sc, uv.y * sc);\n"
        "            float colId = floor(st.x);\n"
        "            vec2 rnd = fun_hash22(vec2(colId, float(layer) * 19.7));\n"
        "            float dropT = t * (0.45 + rnd.x * 0.55) * (0.5 + motion) + rnd.y * 12.0;\n"
        "            vec2 cell = vec2(fract(st.x) - 0.5, fract(st.y - dropT) - 0.5);\n"
        "            float wobble = sin(st.y * 1.4 + rnd.x * 6.28) * 0.12;\n"
        "            cell.x += wobble;\n"
        "            float d = length(vec2(cell.x * 1.6, cell.y * 0.85));\n"
        "            float drop = smoothstep(0.26, 0.05, d);\n"
        "            float trail = smoothstep(0.10, 0.0, abs(cell.x)) * smoothstep(-0.5, 0.2, cell.y) * smoothstep(0.5, 0.1, cell.y) * 0.35;\n"
        "            refractOff += cell * (drop * 0.018 + trail * 0.006) * intensity;\n"
        "            rainGloss += (drop * 0.16 + trail * 0.05) * intensity;\n"
        "        }\n"
        "    }\n\n"
        "    vec3 col = sampleBase(baseUv + refractOff, t, motion);\n"
        "    col += vec3(0.75, 0.85, 0.96) * rainGloss;\n\n"
        "    if (ATMO_MODE == 2 && intensity > 0.01) {\n"
        "        float snowAcc = 0.0;\n"
        "        for (int i = 0; i < 3; ++i) {\n"
        "            float sc = 12.0 + float(i) * 9.0;\n"
        "            vec2 st = vec2(uv.x * aspect * sc, uv.y * sc);\n"
        "            st.x += sin(t * (0.4 + 0.15 * float(i)) + st.y * 0.35) * 0.4;\n"
        "            st.y -= t * (0.65 + 0.35 * float(i)) * (0.5 + motion);\n"
        "            vec2 id = floor(st);\n"
        "            vec2 f = fract(st) - 0.5;\n"
        "            vec2 r = fun_hash22(id + float(i) * 31.3) - 0.5;\n"
        "            float d = length(f - r * 0.65);\n"
        "            snowAcc += smoothstep(0.14 - float(i) * 0.025, 0.02, d) * (0.65 - float(i) * 0.15);\n"
        "        }\n"
        "        col += vec3(0.88, 0.93, 1.0) * snowAcc * intensity * 0.65;\n"
        "    } else if (ATMO_MODE == 3 && intensity > 0.01) {\n"
        "        vec3 glow = vec3(0.0);\n"
        "        for (int i = 0; i < 2; ++i) {\n"
        "            float sc = 8.0 + float(i) * 6.0;\n"
        "            vec2 st = vec2(uv.x * aspect * sc, uv.y * sc);\n"
        "            vec2 id = floor(st);\n"
        "            vec2 f = fract(st) - 0.5;\n"
        "            vec2 r = fun_hash22(id + float(i) * 17.1);\n"
        "            vec2 pos = (r - 0.5) * 0.55 + 0.18 * vec2(sin(t * 0.6 + r.x * 6.28), cos(t * 0.5 + r.y * 6.28));\n"
        "            float pulse = 0.45 + 0.55 * sin(t * (1.2 + r.x * 1.4) + r.y * 6.28);\n"
        "            float d = length(f - pos);\n"
        "            float orb = exp(-d * d * 42.0) * pulse;\n"
        "            glow += vec3(1.0, 0.78, 0.36) * orb;\n"
        "        }\n"
        "        col += glow * intensity * 0.75;\n"
        "    } else if (ATMO_MODE == 4 && intensity > 0.01) {\n"
        "        float diag = uv.x * 0.75 + uv.y * 0.55;\n"
        "        float rays = 0.5 + 0.5 * sin(diag * 14.0 - t * (0.25 + 0.3 * motion));\n"
        "        rays = pow(rays, 3.0) * smoothstep(1.0, 0.05, uv.y) * smoothstep(1.0, 0.05, uv.x);\n"
        "        float mist = fun_noise2(uv * 3.5 + vec2(t * 0.05, -t * 0.03));\n"
        "        col += vec3(1.0, 0.86, 0.62) * (rays * 0.24 + mist * 0.06) * intensity;\n"
        "    } else if (ATMO_MODE == 5 && intensity > 0.01) {\n"
        "        vec2 st = vec2(uv.x * aspect * 42.0, uv.y * 42.0);\n"
        "        vec2 id = floor(st);\n"
        "        vec2 f = fract(st) - 0.5;\n"
        "        vec2 r = fun_hash22(id);\n"
        "        float present = step(0.84, r.x);\n"
        "        float tw = 0.4 + 0.6 * sin(t * (1.5 + r.y * 3.0) + r.x * 12.0);\n"
        "        float star = smoothstep(0.14, 0.01, length(f - (r - 0.5) * 0.5)) * present * tw;\n"
        "        col += vec3(0.85, 0.90, 1.0) * star * intensity * 0.85;\n"
        "    }\n\n"
        "    // Living warmth & day/night sync\n"
        "    vec3 warmMul = mix(vec3(0.92, 0.96, 1.06), vec3(1.08, 0.98, 0.88), warmth);\n"
        "    col *= warmMul;\n"
        "    vec3 nightMul = mix(vec3(1.0), vec3(0.68, 0.76, 0.95), u_NightDepth * daySync * 0.65);\n"
        "    col *= nightMul;\n\n"
        "    FragColor = vec4(col, 1.0);\n"
        "}\n"
    ).arg(atmoMode).arg(isVideo ? 1 : 0);

    const QString tomlPath = QDir(worldDirPath).filePath(QStringLiteral("world.toml"));
    const QString fragPath = QDir(worldDirPath).filePath(QStringLiteral("main.frag"));
    if (!lull::ConfigStore::atomicWriteFile(tomlPath.toStdString(), tomlText.toStdString()) ||
        !lull::ConfigStore::atomicWriteFile(fragPath.toStdString(), fragText.toStdString())) {
        QDir(worldDirPath).removeRecursively();
        return fail(QStringLiteral("Failed to write custom world files."));
    }

    m_activeWorldId = finalSlug;
    m_settings.insert(QStringLiteral("world"), finalSlug);
    m_pendingSettingsSave.insert(QStringLiteral("world"), finalSlug);
    m_saveDebounceTimer.start();
    if (m_canvas) {
        m_canvas->queueReloadCatalog(finalSlug);
    }
    emit settingsChanged();
    emit activeWorldChanged();
    showToast(QStringLiteral("Created custom world \"%1\"").arg(displayName), 3000);
    return {{QStringLiteral("ok"), true}, {QStringLiteral("id"), finalSlug}, {QStringLiteral("name"), displayName}};
}

bool StudioController::deleteCustomWorld(const QString &worldId) {
    static const QRegularExpression kValidCustomId(QStringLiteral("^custom_[a-z0-9_]{1,64}$"));
    if (!kValidCustomId.match(worldId).hasMatch()) {
        showToast(QStringLiteral("Only custom worlds can be deleted."), 2400);
        return false;
    }
    const QString userRoot = QString::fromStdString(lull::ConfigStore::defaultUserWorldsDir());
    const QString canonRoot = QFileInfo(userRoot).canonicalFilePath();
    if (canonRoot.isEmpty()) return false;
    const QString targetPath = QDir(canonRoot).filePath(worldId);
    QFileInfo fi(targetPath);
    if (!fi.exists() || !fi.isDir() || fi.isSymLink()) return false;
    const QString canonTarget = fi.canonicalFilePath();
    if (!canonTarget.startsWith(canonRoot + QLatin1Char('/'))) {
        showToast(QStringLiteral("Refused unsafe world path."), 2600);
        return false;
    }
    if (!QDir(canonTarget).removeRecursively()) {
        showToast(QStringLiteral("Could not delete custom world."), 2600);
        return false;
    }

    // Immediately remove from UI catalog so the card disappears right away
    for (int i = m_catalog.size() - 1; i >= 0; --i) {
        if (m_catalog[i].toMap().value(QStringLiteral("id")).toString() == worldId) {
            m_catalog.removeAt(i);
        }
    }
    emit catalogChanged();

    QString nextWorld;
    if (m_activeWorldId == worldId) {
        nextWorld = QStringLiteral("rainroom");
        m_activeWorldId = nextWorld;
        m_settings.insert(QStringLiteral("world"), nextWorld);
        m_pendingSettingsSave.insert(QStringLiteral("world"), nextWorld);
        m_saveDebounceTimer.start();
    }
    if (m_canvas) {
        m_canvas->queueReloadCatalog(nextWorld);
    }
    emit settingsChanged();
    emit activeWorldChanged();
    emit rotationChanged();
    showToast(QStringLiteral("Deleted custom world"), 2200);
    return true;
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
    const StudioMetadata &meta = StudioMetadata::instance();
    if (pl == QStringLiteral("day_arc")) {
        allowed = meta.dayArcWorlds(QDateTime::currentDateTime().time().hour());
    } else {
        allowed = meta.playlistMembers(pl);
        if (allowed.isEmpty()) return allIds;
    }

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
    return StudioMetadata::instance().moodMembers(moodId).contains(wid);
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
        stopFocusTimer();
    } else {
        startFocusTimer(minutes);
    }
}

void StudioController::startFocusTimer(int minutes) {
    startFocusSession(minutes, false, false);
}

void StudioController::startFocusSession(int minutes, bool hideDistractions, bool autoMusic) {
    const int mins = std::clamp(minutes, 1, 180);
    m_focusMinutes = mins;
    m_focusTotalSec = mins * 60;
    m_focusEndMs = QDateTime::currentMSecsSinceEpoch() + static_cast<qint64>(m_focusTotalSec) * 1000LL;
    m_focusPausedRemMs = 0;
    m_focusCompleted = false;
    m_focusIsBreak = false;
    m_focusAutoHidUi = hideDistractions;
    if (autoMusic && !m_settings.value(QStringLiteral("sound_enabled"), false).toBool()) {
        setSetting(QStringLiteral("sound_enabled"), true);
    }
    if (hideDistractions) {
        closeSheets();
        setZenMode(true);
    }
    showToast(QStringLiteral("Timer started · %1 min").arg(mins), 2200);
    maybeClick();
    emit statusPillsChanged();
}

void StudioController::startFocusBreak(int minutes) {
    const int mins = std::clamp(minutes, 1, 60);
    m_focusMinutes = mins;
    m_focusTotalSec = mins * 60;
    m_focusEndMs = QDateTime::currentMSecsSinceEpoch() + static_cast<qint64>(m_focusTotalSec) * 1000LL;
    m_focusPausedRemMs = 0;
    m_focusCompleted = false;
    m_focusIsBreak = false;
    showToast(QStringLiteral("Added %1 more minutes").arg(mins), 2200);
    maybeClick();
    emit statusPillsChanged();
}

void StudioController::toggleFocusPause() {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_focusPausedRemMs > 0) {
        m_focusEndMs = now + m_focusPausedRemMs;
        m_focusPausedRemMs = 0;
    } else if (m_focusEndMs > now) {
        m_focusPausedRemMs = m_focusEndMs - now;
        m_focusEndMs = 0;
    } else {
        return;
    }
    maybeClick();
    emit statusPillsChanged();
}

void StudioController::stopFocusTimer() {
    m_focusMinutes = 0;
    m_focusTotalSec = 0;
    m_focusEndMs = 0;
    m_focusPausedRemMs = 0;
    m_focusCompleted = false;
    m_focusIsBreak = false;
    if (m_focusAutoHidUi) {
        m_focusAutoHidUi = false;
        setZenMode(false);
    }
    maybeClick();
    emit statusPillsChanged();
}

void StudioController::dismissFocusComplete() {
    if (!m_focusIsBreak) {
        m_focusSessionNumber = (m_focusSessionNumber % 4) + 1;
    }
    m_focusCompleted = false;
    m_focusIsBreak = false;
    m_focusMinutes = 0;
    m_focusTotalSec = 0;
    if (m_focusAutoHidUi) {
        m_focusAutoHidUi = false;
        setZenMode(false);
    }
    maybeClick();
    emit statusPillsChanged();
}

QString StudioController::weatherStatusText() const {
    const QString tod = m_settings.value(QStringLiteral("time_of_day"), QStringLiteral("auto")).toString();
    QString todSuffix;
    if (tod == QStringLiteral("morning")) todSuffix = QStringLiteral(" · Morning override");
    else if (tod == QStringLiteral("day")) todSuffix = QStringLiteral(" · Daytime override");
    else if (tod == QStringLiteral("sunset")) todSuffix = QStringLiteral(" · Sunset override");
    else if (tod == QStringLiteral("night")) todSuffix = QStringLiteral(" · Night override");
    const QString base = m_telemetry ? m_telemetry->weatherSummary()
                                     : QStringLiteral("Using your computer's local time for day & night");
    return base + todSuffix;
}

void StudioController::searchWeatherCity(const QString &city) {
    if (!m_telemetry) return;
    showToast(QStringLiteral("Looking up %1…").arg(city.trimmed()), 1800);
    m_telemetry->searchCity(city);
}

void StudioController::useAutoWeatherLocation() {
    updateSettings(QVariantMap{
        {QStringLiteral("lat"), 0.0},
        {QStringLiteral("lon"), 0.0},
        {QStringLiteral("weather_city"), QString()},
        {QStringLiteral("weather_enabled"), true},
        {QStringLiteral("show_weather"), true},
    });
    if (m_telemetry) m_telemetry->clearManualLocation();
    showToast(QStringLiteral("Auto-detecting your location…"), 2200);
    emit weatherStatusChanged();
}

void StudioController::previewSoundPreset(const QString &presetId) {
    if (!m_canvas) return;
    const QString clean = presetId.trimmed().toLower();
    if (clean.isEmpty() || clean == QStringLiteral("none")) {
        m_canvas->applyAudio(false, QStringLiteral("none"), 0.0f, QStringLiteral("none"), 0.0f, false);
        return;
    }
    const float vol = static_cast<float>(std::max(0.42, m_settings.value(QStringLiteral("sound_volume"), 0.45).toDouble()));
    m_canvas->applyAudio(true, clean, vol, QStringLiteral("none"), 0.0f, false);
}

bool StudioController::focusActive() const {
    if (m_focusPausedRemMs > 0) return true;
    return m_focusEndMs > QDateTime::currentMSecsSinceEpoch();
}

QString StudioController::focusTimeText() const {
    const qint64 remMs = (m_focusPausedRemMs > 0)
        ? m_focusPausedRemMs
        : (m_focusEndMs - QDateTime::currentMSecsSinceEpoch());
    if (remMs <= 0) return QStringLiteral("00:00");
    const int totalSec = static_cast<int>((remMs + 999) / 1000);
    return QStringLiteral("%1:%2")
        .arg(totalSec / 60, 2, 10, QLatin1Char('0'))
        .arg(totalSec % 60, 2, 10, QLatin1Char('0'));
}

QString StudioController::focusPhaseLabel() const {
    if (m_focusCompleted) return QStringLiteral("Time's up!");
    if (m_focusPausedRemMs > 0) return QStringLiteral("Paused");
    return QStringLiteral("Timer");
}

double StudioController::focusProgress() const {
    if (m_focusCompleted) return 1.0;
    if (m_focusTotalSec <= 0) return 0.0;
    const qint64 remMs = (m_focusPausedRemMs > 0)
        ? m_focusPausedRemMs
        : (m_focusEndMs - QDateTime::currentMSecsSinceEpoch());
    const double totalMs = static_cast<double>(m_focusTotalSec) * 1000.0;
    return std::clamp(1.0 - static_cast<double>(std::max<qint64>(0, remMs)) / totalMs, 0.0, 1.0);
}

QString StudioController::focusLabel() const {
    if (m_focusCompleted) return focusPhaseLabel();
    if (!focusActive()) return {};
    return QStringLiteral("%1 %2").arg(focusPhaseLabel(), focusTimeText());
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
    m_desktop = probeDesktopStateNative();
    emit desktopStateChanged();
    emit statusPillsChanged();
}

void StudioController::setIdleConfig(bool enabled, int minutes) {
    const int clampedMinutes = std::clamp(minutes, 1, 240);
    m_desktop.insert(QStringLiteral("idle_enabled"), enabled);
    m_desktop.insert(QStringLiteral("idle_minutes"), clampedMinutes);
    emit desktopStateChanged();

    const QString cfgPath = QDir(QString::fromStdString(lull::ConfigStore::defaultConfigDir()))
                                .filePath(QStringLiteral("settings.toml"));
    lull::toml::Table tbl;
    auto parsed = lull::toml::parseFile(cfgPath.toStdString());
    if (parsed.ok) tbl = std::move(parsed.root);
    tbl["idle_enabled"] = lull::toml::Value{enabled};
    tbl["idle_minutes"] = lull::toml::Value{static_cast<int64_t>(clampedMinutes)};

    QString out;
    for (const auto &[k, v] : tbl) {
        const QString qk = QString::fromStdString(k);
        if (v.isBool()) {
            out += QStringLiteral("%1 = %2\n").arg(qk, v.asBool() ? QStringLiteral("true") : QStringLiteral("false"));
        } else if (v.isInt()) {
            out += QStringLiteral("%1 = %2\n").arg(qk).arg(static_cast<qlonglong>(v.asInt()));
        } else if (v.isDouble()) {
            out += QStringLiteral("%1 = %2\n").arg(qk).arg(v.asDouble());
        } else if (v.isString()) {
            QString s = QString::fromStdString(v.asString());
            s.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
            s.replace(QLatin1Char('"'), QStringLiteral("\\\""));
            out += QStringLiteral("%1 = \"%2\"\n").arg(qk, s);
        }
    }
    lull::ConfigStore::atomicWriteFile(cfgPath.toStdString(), out.toStdString());

    const QString lullIdle = resolveLullIdleBinary(m_repoRoot);
    if (!lullIdle.isEmpty()) {
        QProcess::startDetached(lullIdle, {enabled ? QStringLiteral("--start") : QStringLiteral("--stop")});
    }
}

void StudioController::applySnooze(const QString &mode) {
    const QString lullIdle = resolveLullIdleBinary(m_repoRoot);
    if (!lullIdle.isEmpty()) {
        if (mode == QStringLiteral("off")) QProcess::startDetached(lullIdle, {QStringLiteral("--resume")});
        else if (mode == QStringLiteral("forever")) QProcess::startDetached(lullIdle, {QStringLiteral("--pause"), QStringLiteral("forever")});
        else QProcess::startDetached(lullIdle, {QStringLiteral("--pause"), mode});
    }
    int nextSnooze = 0;
    if (mode == QStringLiteral("forever")) nextSnooze = -1;
    else if (mode != QStringLiteral("off")) nextSnooze = mode.toInt();
    m_desktop.insert(QStringLiteral("snooze_minutes"), nextSnooze);
    emit desktopStateChanged();
    emit statusPillsChanged();

    if (mode == QStringLiteral("off")) showToast(QStringLiteral("Auto-idle resumed"), 2200);
    else if (mode == QStringLiteral("forever")) showToast(QStringLiteral("Auto-idle paused until resumed"), 2400);
    else showToast(QStringLiteral("Auto-idle paused for %1 min").arg(mode), 2400);
    QTimer::singleShot(450, this, &StudioController::refreshDesktopState);
}

static void stopStageDaemon(const QString &sockName, const QString &modeFlag) {
    const QString sockPath = localSocketEndpoint(sockName);
    QLocalSocket sock;
    sock.connectToServer(sockPath);
    if (sock.waitForConnected(250)) {
        sock.write("quit\n");
        sock.flush();
        sock.waitForBytesWritten(250);
        sock.waitForReadyRead(350);
        sock.disconnectFromServer();
    }
#if !defined(Q_OS_WIN)
    // Ensure any orphaned duplicate daemon (whose socket was replaced) is also terminated
    QProcess::execute(QStringLiteral("pkill"), {QStringLiteral("-TERM"), QStringLiteral("-f"),
                                                QStringLiteral("lull-stage ") + modeFlag});
#endif
}

void StudioController::toggleWallpaper(bool enable) {
    m_desktop.insert(QStringLiteral("wallpaper_active"), enable);
    emit desktopStateChanged();
    const QString stageBin = nativeStageBinaryPath();
    const bool useNative = !stageBin.isEmpty() && !qEnvironmentVariableIsSet("WAYLAND_DISPLAY");
    if (useNative) {
        stopStageDaemon(QStringLiteral("lull-wallpaper.sock"), QStringLiteral("--wallpaper"));
        if (enable) {
            QProcess::startDetached(stageBin, {QStringLiteral("--wallpaper"), QStringLiteral("--world"), m_activeWorldId});
        }
    } else {
        const QString lullBin = resolveLullBinary(m_repoRoot);
        if (!lullBin.isEmpty()) {
            QStringList args = {QStringLiteral("wallpaper"), enable ? QStringLiteral("apply") : QStringLiteral("stop")};
            if (enable && !m_activeWorldId.isEmpty()) args.append(m_activeWorldId);
            QProcess::startDetached(lullBin, args);
        }
    }
    showToast(enable ? QStringLiteral("Applying live desktop wallpaper…") : QStringLiteral("Stopping live wallpaper"), 2400);
    QTimer::singleShot(1200, this, &StudioController::refreshDesktopState);
}

void StudioController::toggleAmbient(bool enable) {
    m_ambientOnClose = enable;
    m_desktop.insert(QStringLiteral("ambient_active"), enable);
    emit desktopStateChanged();

    // Persist preference in settings.toml; daemon only runs after Studio closes so audio never duplicates
    const QString cfgPath = QDir(QString::fromStdString(lull::ConfigStore::defaultConfigDir()))
                                .filePath(QStringLiteral("settings.toml"));
    lull::toml::Table tbl;
    auto parsed = lull::toml::parseFile(cfgPath.toStdString());
    if (parsed.ok) tbl = std::move(parsed.root);
    tbl["ambient_background"] = lull::toml::Value{enable};

    QString out;
    for (const auto &[k, v] : tbl) {
        const QString qk = QString::fromStdString(k);
        if (v.isBool()) {
            out += QStringLiteral("%1 = %2\n").arg(qk, v.asBool() ? QStringLiteral("true") : QStringLiteral("false"));
        } else if (v.isInt()) {
            out += QStringLiteral("%1 = %2\n").arg(qk).arg(static_cast<qlonglong>(v.asInt()));
        } else if (v.isDouble()) {
            out += QStringLiteral("%1 = %2\n").arg(qk).arg(v.asDouble());
        } else if (v.isString()) {
            QString s = QString::fromStdString(v.asString());
            s.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
            s.replace(QLatin1Char('"'), QStringLiteral("\\\""));
            out += QStringLiteral("%1 = \"%2\"\n").arg(qk, s);
        }
    }
    lull::ConfigStore::atomicWriteFile(cfgPath.toStdString(), out.toStdString());

    // Never run the headless ambient daemon while Studio itself is open
    stopStageDaemon(QStringLiteral("lull-ambient.sock"), QStringLiteral("--ambient"));

    showToast(enable ? QStringLiteral("Background ambient audio on — keeps playing after you close Lull")
                     : QStringLiteral("Background ambient audio off"), 2800);
    QTimer::singleShot(300, this, &StudioController::refreshDesktopState);
}

void StudioController::startScreensaver() {
    onFlushPendingSaves();

    // Close any already-running screensaver instance so we never stack duplicates
    {
        QLocalSocket sock;
        sock.connectToServer(localSocketEndpoint(QStringLiteral("lull-saver.sock")));
        if (sock.waitForConnected(150)) {
            sock.write("quit\n");
            sock.flush();
            sock.waitForBytesWritten(150);
        }
    }

    bool launched = false;
#if !defined(Q_OS_WIN)
    const QString lullBin = resolveLullBinary(m_repoRoot);
    if (!lullBin.isEmpty()) {
        launched = QProcess::startDetached(lullBin, {QStringLiteral("--saver")});
    }
#endif
    if (!launched) {
        const QString stageBin = nativeStageBinaryPath();
        if (!stageBin.isEmpty()) {
            launched = QProcess::startDetached(stageBin, {QStringLiteral("--saver")});
        }
    }
    if (launched) {
        m_suppressAmbientOnExit = true;
        QTimer::singleShot(300, this, &StudioController::quitApp);
    } else {
        showToast(QStringLiteral("Could not start screensaver"), 3000);
    }
}

void StudioController::exportCapture(const QString &mode) {
    const QString picDir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    const QString outDir = (picDir.isEmpty() ? (QDir::homePath() + QStringLiteral("/Pictures")) : picDir) + QStringLiteral("/lull");
    QDir().mkpath(outDir);
    const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    const QString stageBin = nativeStageBinaryPath();

    if (mode != QStringLiteral("mp4") && !stageBin.isEmpty()) {
        const QString outFile = QStringLiteral("%1/%2-%3-4k.png").arg(outDir, m_activeWorldId, ts);
        QProcess::startDetached(stageBin, {
            QStringLiteral("--headless-capture"), m_activeWorldId,
            QStringLiteral("--width"), QStringLiteral("3840"),
            QStringLiteral("--height"), QStringLiteral("2160"),
            QStringLiteral("--out"), outFile,
        });
        const QString msg = QStringLiteral("Exporting 4K PNG of %1 to ~/Pictures/lull/…").arg(m_activeWorldId);
        m_labNotice = msg;
        emit labNoticeChanged();
        showToast(msg, 3400);
        return;
    }

    const QString lullBin = resolveLullBinary(m_repoRoot);
    if (!lullBin.isEmpty()) {
        QStringList args;
        QString msg;
        if (mode == QStringLiteral("mp4")) {
            args = {QStringLiteral("export"), m_activeWorldId, QStringLiteral("--mode"), QStringLiteral("mp4"),
                    QStringLiteral("--seconds"), QStringLiteral("15")};
            msg = QStringLiteral("Exporting 15s silent MP4 of %1 to ~/Pictures/lull/…").arg(m_activeWorldId);
        } else {
            args = {QStringLiteral("export"), QStringLiteral("--world"), m_activeWorldId,
                    QStringLiteral("--res"), QStringLiteral("3840x2160")};
            msg = QStringLiteral("Exporting 4K PNG of %1 to ~/Pictures/lull/…").arg(m_activeWorldId);
        }
        QProcess::startDetached(lullBin, args);
        m_labNotice = msg;
        emit labNoticeChanged();
        showToast(msg, 3400);
    }
}

void StudioController::copyDiagnostics() {
    const QString report = QStringLiteral(
        "Lull Diagnostics (Native QRhi)\n"
        "Version: %1\n"
        "OS: %2 (%3)\n"
        "RHI Backend: %4\n"
        "GPU Tier: %5 · Compute: %6\n"
        "Active World: %7\n"
        "Scene Resolution: %8x%9 (Viewport %10x%11, Scale %12x)\n"
        "Render Quality: %13 · Pacing: %14\n"
        "Audio Source: %15 · Active: %16\n")
        .arg(m_appVersion,
             QSysInfo::prettyProductName(),
             QSysInfo::currentCpuArchitecture(),
             m_engineStatus.value(QStringLiteral("gl_version")).toString(),
             gpuTier(),
             hasCompute() ? QStringLiteral("yes") : QStringLiteral("no"),
             m_activeWorldId)
        .arg(m_engineStatus.value(QStringLiteral("scene_w")).toInt())
        .arg(m_engineStatus.value(QStringLiteral("scene_h")).toInt())
        .arg(m_engineStatus.value(QStringLiteral("viewport_w")).toInt())
        .arg(m_engineStatus.value(QStringLiteral("viewport_h")).toInt())
        .arg(dynamicScale(), 0, 'f', 2)
        .arg(m_settings.value(QStringLiteral("render_quality"), QStringLiteral("auto")).toString(),
             m_settings.value(QStringLiteral("pacing"), QStringLiteral("whisper")).toString(),
             m_engineStatus.value(QStringLiteral("audio_source"), QStringLiteral("off")).toString(),
             m_engineStatus.value(QStringLiteral("audio_active"), false).toBool() ? QStringLiteral("yes") : QStringLiteral("no"));

    if (QClipboard *cb = QGuiApplication::clipboard()) {
        cb->setText(report);
    }
    showToast(QStringLiteral("Copied scrubbed diagnostics to clipboard"), 3200);
}

QString StudioController::updatePillLabel() const {
    if (updateBusy()) {
        const QString st = m_updateState.value(QStringLiteral("state")).toString();
        if (st == QStringLiteral("checking")) return QStringLiteral("Checking…");
        if (st == QStringLiteral("verifying")) return QStringLiteral("Verifying…");
        if (st == QStringLiteral("installing")) return QStringLiteral("Updating…");
        const int pct = qRound(m_updateState.value(QStringLiteral("progress"), 0.0).toDouble() * 100.0);
        return pct > 0 ? QStringLiteral("Updating %1%").arg(pct) : QStringLiteral("Updating…");
    }
    return QStringLiteral("↑ Update Available");
}

void StudioController::checkForUpdates(bool force) {
    if (updateBusy()) return;
    if (qEnvironmentVariableIntValue("LULL_OFFLINE") != 0) return;

    m_updateState.insert(QStringLiteral("state"), QStringLiteral("checking"));
    m_updateState.insert(QStringLiteral("busy"), true);
    m_updateState.insert(QStringLiteral("error"), QString());
    m_updateState.insert(QStringLiteral("message"), QStringLiteral("Checking for updates…"));
    emit updateStateChanged();
    emit statusPillsChanged();

    const QString gitDir = resolveGitSourceDir();
    const bool hasGit = !gitDir.isEmpty();

    if (!hasGit) {
        // Use the public GitHub release redirect (HEAD) instead of api.github.com so
        // unauthenticated 60 req/hr IP rate limits never break update checks.
        QNetworkRequest req(QUrl(QStringLiteral("https://github.com/Slavro-1/lull/releases/latest")));
        req.setRawHeader("User-Agent", "Lull-Studio-QRhi");
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setTransferTimeout(7000);
        QNetworkReply *reply = m_updateNet.head(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply, force]() {
            reply->deleteLater();
            m_updateState.insert(QStringLiteral("busy"), false);
            if (reply->error() != QNetworkReply::NoError) {
                m_updateState.insert(QStringLiteral("state"), QStringLiteral("error"));
                m_updateState.insert(QStringLiteral("error"), reply->errorString());
                m_updateState.insert(QStringLiteral("message"), QStringLiteral("Could not check updates"));
                emit updateStateChanged();
                emit statusPillsChanged();
                if (force) showToast(QStringLiteral("Update check failed"), 3000);
                return;
            }
#if defined(Q_OS_WIN)
            m_updateState.insert(QStringLiteral("can_auto_install"), false);
#else
            m_updateState.insert(QStringLiteral("can_auto_install"), true);
#endif
            const QString finalUrl = reply->url().toString();
            const QString marker = QStringLiteral("/releases/tag/");
            const int idx = finalUrl.indexOf(marker);
            const QString tag = (idx >= 0) ? finalUrl.mid(idx + marker.size()).section(QLatin1Char('?'), 0, 0).trimmed() : QString();
            const QString cleanTag = tag.startsWith(QLatin1Char('v'), Qt::CaseInsensitive) ? tag.mid(1) : tag;
            if (!finalUrl.isEmpty()) m_updateState.insert(QStringLiteral("release_url"), finalUrl);

            auto parseVer = [](const QString &v) {
                QList<int> nums;
                const QString core = v.section(QLatin1Char('-'), 0, 0);
                for (const QString &part : core.split(QLatin1Char('.'), Qt::SkipEmptyParts)) {
                    nums.append(part.toInt());
                }
                while (nums.size() < 3) nums.append(0);
                return nums;
            };
            const auto remoteVer = parseVer(cleanTag);
            const auto localVer = parseVer(m_appVersion);
            const bool newer = !cleanTag.isEmpty() && (remoteVer > localVer);

            m_updateState.insert(QStringLiteral("latest_version"), cleanTag.isEmpty() ? m_appVersion : cleanTag);
            if (newer) {
                m_updateState.insert(QStringLiteral("state"), QStringLiteral("available"));
                m_updateState.insert(QStringLiteral("available"), true);
                m_updateState.insert(QStringLiteral("update_kind"), QStringLiteral("release"));
                m_updateState.insert(QStringLiteral("summary"),
                                     QStringLiteral("Lull v%1 is ready to install").arg(cleanTag));
                m_updateState.insert(QStringLiteral("message"),
                                     QStringLiteral("Update available: v%1").arg(cleanTag));
                if (force) showToast(QStringLiteral("Lull v%1 is available").arg(cleanTag), 3200);
            } else {
                m_updateState.insert(QStringLiteral("state"), QStringLiteral("up_to_date"));
                m_updateState.insert(QStringLiteral("available"), false);
                m_updateState.insert(QStringLiteral("update_kind"), QStringLiteral("none"));
                m_updateState.insert(QStringLiteral("summary"), QString());
                m_updateState.insert(QStringLiteral("message"),
                                     QStringLiteral("Lull v%1 is up to date").arg(m_appVersion));
                if (force) showToast(QStringLiteral("Lull is up to date"), 2800);
            }
            emit updateStateChanged();
            emit statusPillsChanged();
        });
        return;
    }

    const QUrl apiUrl(QStringLiteral("https://api.github.com/repos/Slavro-1/lull/commits/main"));

    QNetworkRequest req(apiUrl);
    req.setRawHeader("User-Agent", "Lull-Studio-QRhi");
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(7000);
    QNetworkReply *reply = m_updateNet.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, force, gitDir]() {
        reply->deleteLater();
        m_updateState.insert(QStringLiteral("busy"), false);
#if defined(Q_OS_WIN)
        m_updateState.insert(QStringLiteral("can_auto_install"), false);
#else
        m_updateState.insert(QStringLiteral("can_auto_install"), true);
#endif
        QString remoteSha;
        QString summary;
        QString htmlUrl;
        if (reply->error() != QNetworkReply::NoError) {
            // Fallback to git ls-remote when api.github.com is rate-limited (HTTP 403).
            QProcess gp;
            gp.setWorkingDirectory(gitDir);
            gp.start(QStringLiteral("git"), {QStringLiteral("ls-remote"), QStringLiteral("origin"), QStringLiteral("refs/heads/main")});
            if (gp.waitForFinished(5000) && gp.exitCode() == 0) {
                remoteSha = QString::fromUtf8(gp.readAllStandardOutput()).trimmed().section(QChar::Space, 0, 0).section(QLatin1Char('\t'), 0, 0);
            }
            if (remoteSha.isEmpty()) {
                m_updateState.insert(QStringLiteral("state"), QStringLiteral("error"));
                m_updateState.insert(QStringLiteral("error"), reply->errorString());
                m_updateState.insert(QStringLiteral("message"), QStringLiteral("Could not check updates"));
                emit updateStateChanged();
                emit statusPillsChanged();
                if (force) showToast(QStringLiteral("Update check failed"), 3000);
                return;
            }
            htmlUrl = QStringLiteral("https://github.com/Slavro-1/lull/commit/") + remoteSha;
        } else {
            const QJsonObject o = QJsonDocument::fromJson(reply->read(512 * 1024)).object();
            remoteSha = o.value(QStringLiteral("sha")).toString().trimmed();
            const QString rawMsg = o.value(QStringLiteral("commit")).toObject()
                                       .value(QStringLiteral("message")).toString();
            summary = rawMsg.section(QLatin1Char('\n'), 0, 0).trimmed();
            htmlUrl = o.value(QStringLiteral("html_url")).toString();
        }
        const QString shortSha = remoteSha.left(7);
        if (!htmlUrl.isEmpty()) m_updateState.insert(QStringLiteral("release_url"), htmlUrl);

        const QString localSha = currentLocalCommit();
        m_updateState.insert(QStringLiteral("local_commit"), localSha.left(7));

        if (!remoteSha.isEmpty() && (localSha.isEmpty() || !remoteSha.startsWith(localSha.left(7), Qt::CaseInsensitive))) {
            m_updateState.insert(QStringLiteral("state"), QStringLiteral("available"));
            m_updateState.insert(QStringLiteral("available"), true);
            m_updateState.insert(QStringLiteral("update_kind"), QStringLiteral("commit"));
            m_updateState.insert(QStringLiteral("latest_commit"), shortSha);
            m_updateState.insert(QStringLiteral("commit_summary"), summary);
            m_updateState.insert(QStringLiteral("summary"), summary);
            m_updateState.insert(QStringLiteral("message"), QStringLiteral("Update available"));
            if (force) showToast(QStringLiteral("A new update is available"), 3200);
        } else {
            m_updateState.insert(QStringLiteral("state"), QStringLiteral("up_to_date"));
            m_updateState.insert(QStringLiteral("available"), false);
            m_updateState.insert(QStringLiteral("update_kind"), QStringLiteral("none"));
            m_updateState.insert(QStringLiteral("latest_commit"), shortSha);
            m_updateState.insert(QStringLiteral("message"),
                                 QStringLiteral("Lull v%1 is up to date").arg(m_appVersion));
            if (force) showToast(QStringLiteral("Lull is up to date"), 2800);
        }
        emit updateStateChanged();
        emit statusPillsChanged();
    });
}

void StudioController::installUpdate() {
    if (updateBusy()) return;
#if defined(Q_OS_WIN)
    openUpdateUrl();
    return;
#endif
    const QString gitDir = resolveGitSourceDir();

    m_updateState.insert(QStringLiteral("state"), QStringLiteral("installing"));
    m_updateState.insert(QStringLiteral("busy"), true);
    m_updateState.insert(QStringLiteral("progress"), 0.25);
    m_updateState.insert(QStringLiteral("error"), QString());
    m_updateState.insert(QStringLiteral("message"), QStringLiteral("Downloading & installing update…"));
    emit updateStateChanged();
    emit statusPillsChanged();

    auto *proc = new QProcess(this);
    QString script;
    if (!gitDir.isEmpty()) {
        proc->setWorkingDirectory(gitDir);
        script = QStringLiteral(
            "set -e; "
            "git pull --ff-only origin main; "
            "CMAKE_BIN=\"$(command -v cmake || printf '%s' \"$HOME/.local/opt/Qt/Tools/CMake/bin/cmake\")\"; "
            "\"$CMAKE_BIN\" -B build-v2 -G Ninja -DCMAKE_PREFIX_PATH=\"$HOME/.local/opt/Qt/6.8.3/gcc_64\" -DCMAKE_BUILD_TYPE=Release; "
            "\"$CMAKE_BIN\" --build build-v2; "
            "./install.sh --user --prebuilt"
        );
    } else {
        script = QStringLiteral(
            "set -e; "
            "export PATH=\"$HOME/.local/bin:/usr/local/bin:/usr/bin:$PATH\"; "
            "lull update --apply"
        );
    }
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc](int exitCode, QProcess::ExitStatus exitStatus) {
                const QString stderrText = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                const QString stdoutText = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
                proc->deleteLater();
                m_updateState.insert(QStringLiteral("busy"), false);
                if (exitStatus == QProcess::NormalExit && exitCode == 0) {
                    m_updateState.insert(QStringLiteral("state"), QStringLiteral("done"));
                    m_updateState.insert(QStringLiteral("available"), false);
                    m_updateState.insert(QStringLiteral("progress"), 1.0);
                    m_updateState.insert(QStringLiteral("relaunching"), true);
                    m_updateState.insert(QStringLiteral("message"), QStringLiteral("Update installed! Restarting Lull…"));
                    emit updateStateChanged();
                    emit statusPillsChanged();
                    showToast(QStringLiteral("Update installed · Restarting Lull…"), 2200);
                    const QString lullBin = resolveLullBinary(m_repoRoot);
                    m_suppressAmbientOnExit = true;
                    if (!lullBin.isEmpty()) {
                        QProcess::startDetached(lullBin, {QStringLiteral("--studio"), QStringLiteral("--no-tour")});
                    } else {
                        const QString exe = QCoreApplication::applicationFilePath();
                        QProcess::startDetached(exe, {QStringLiteral("--no-tour")});
                    }
                    QTimer::singleShot(450, this, &StudioController::quitApp);
                } else {
                    const QString errMsg = !stderrText.isEmpty() ? stderrText : stdoutText;
                    m_updateState.insert(QStringLiteral("state"), QStringLiteral("error"));
                    m_updateState.insert(QStringLiteral("progress"), 0.0);
                    m_updateState.insert(QStringLiteral("error"), errMsg.isEmpty() ? QStringLiteral("Update install failed") : errMsg.left(180));
                    m_updateState.insert(QStringLiteral("message"), QStringLiteral("Update failed"));
                    emit updateStateChanged();
                    emit statusPillsChanged();
                    showToast(QStringLiteral("Update failed — see Settings → Tools"), 3600);
                }
            });
    proc->start(QStringLiteral("/bin/bash"), {QStringLiteral("-lc"), script});
}

void StudioController::openUpdateUrl() {
    const QUrl candidate(m_updateState.value(QStringLiteral("release_url")).toString());
    const bool trusted = candidate.isValid() &&
                         candidate.scheme() == QStringLiteral("https") &&
                         candidate.host().compare(QStringLiteral("github.com"), Qt::CaseInsensitive) == 0 &&
                         candidate.path().startsWith(QStringLiteral("/Slavro-1/lull"), Qt::CaseInsensitive);
    QDesktopServices::openUrl(trusted ? candidate : QUrl(QStringLiteral("https://github.com/Slavro-1/lull/releases")));
}

void StudioController::resetAllPreferences() {
    m_pendingSettingsSave.clear();
    m_pendingWorldParamsSave = false;
    lull::ConfigStore::resetStudioSettings();
    loadNativeConfig();
    m_speed = 1.0;
    if (m_canvas) m_canvas->queueResetWorldParams();
    pushAllStateToEngine();
    emit settingsChanged();
    emit activeWorldChanged();
    emit rotationChanged();
    emit speedChanged();
    showToast(QStringLiteral("Preferences restored to defaults"), 2800);
}

void StudioController::onFlushPendingSaves() {
    if (!m_pendingSettingsSave.isEmpty()) {
        lull::toml::Table updates;
        for (auto it = m_pendingSettingsSave.constBegin(); it != m_pendingSettingsSave.constEnd(); ++it) {
            updates[it.key().toStdString()] = variantToTomlValue(it.value());
        }
        lull::ConfigStore::saveStudioUpdates(updates);
        m_pendingSettingsSave.clear();
    }
    if (m_pendingWorldParamsSave) {
        lull::WorldParamsMap wp;
        for (auto it = m_worldParams.constBegin(); it != m_worldParams.constEnd(); ++it) {
            const QVariantMap vm = it.value().toMap();
            auto &dst = wp[it.key().toStdString()];
            for (auto pit = vm.constBegin(); pit != vm.constEnd(); ++pit) {
                dst[pit.key().toStdString()] = pit.value().toDouble();
            }
        }
        lull::ConfigStore::saveWorldParams(wp);
        m_pendingWorldParamsSave = false;
    }
}

void StudioController::onPeriodicTick() {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    /* Focus timer tick & completion chime */
    if (m_focusEndMs > 0) {
        if (now >= m_focusEndMs) {
            m_focusEndMs = 0;
            m_focusPausedRemMs = 0;
            m_focusCompleted = true;
            if (m_canvas) m_canvas->queueChime();
            showToast(QStringLiteral("Time's up!"), 4500);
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
    return StudioMetadata::instance().worldClockLabel(
        m_activeWorldId,
        activeWorldEntry().value("name").toString() + " Clock"
    );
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
    return m_engineStatus.value(QStringLiteral("media_luma_bl"), 0.15).toDouble();
}

double StudioController::sceneLumaBottomRight() const {
    return m_engineStatus.value(QStringLiteral("media_luma_br"), 0.15).toDouble();
}

double StudioController::sceneLumaTopLeft() const {
    return m_engineStatus.value(QStringLiteral("luma_tl"), 0.15).toDouble();
}

double StudioController::sceneLumaTopRight() const {
    return m_engineStatus.value(QStringLiteral("luma_tr"), 0.15).toDouble();
}

double StudioController::sceneLumaTopCenter() const {
    return m_engineStatus.value(QStringLiteral("luma_tc"), 0.15).toDouble();
}
