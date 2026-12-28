#pragma once

#include "LiveTelemetryService.h"
#include "MediaService.h"
#include <QJsonObject>
#include <QLocalServer>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QQuickWindow>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

class LullCanvasItem;
class SpringClock;

class StudioController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY settingsChanged)
    Q_PROPERTY(QVariantMap desktopState READ desktopState NOTIFY desktopStateChanged)
    Q_PROPERTY(bool glReady READ glReady NOTIFY engineStatusChanged)
    Q_PROPERTY(QString glError READ glError NOTIFY engineStatusChanged)
    Q_PROPERTY(QString gpuTier READ gpuTier NOTIFY engineStatusChanged)
    Q_PROPERTY(bool hasCompute READ hasCompute NOTIFY engineStatusChanged)
    Q_PROPERTY(double dynamicScale READ dynamicScale NOTIFY engineStatusChanged)
    Q_PROPERTY(int displayRefreshHz READ displayRefreshHz NOTIFY displayRefreshHzChanged)
    Q_PROPERTY(bool effectiveReducedTransparency READ effectiveReducedTransparency NOTIFY effectiveReducedTransparencyChanged)
    Q_PROPERTY(QVariantMap engineStatus READ engineStatus NOTIFY engineStatusChanged)
    Q_PROPERTY(QVariantList catalog READ catalog NOTIFY catalogChanged)

    Q_PROPERTY(QString activeWorldId READ activeWorldId NOTIFY activeWorldChanged)
    Q_PROPERTY(QString activeWorldName READ activeWorldName NOTIFY activeWorldChanged)
    Q_PROPERTY(QString activeWorldSubtitle READ activeWorldSubtitle NOTIFY activeWorldChanged)
    Q_PROPERTY(QString activeWorldThumbUrl READ activeWorldThumbUrl NOTIFY activeWorldChanged)
    Q_PROPERTY(QString activeWorldSoundLabel READ activeWorldSoundLabel NOTIFY activeWorldChanged)
    Q_PROPERTY(bool activeWorldHasPasses READ activeWorldHasPasses NOTIFY activeWorldChanged)
    Q_PROPERTY(bool activeWorldFavorite READ activeWorldFavorite NOTIFY activeWorldChanged)
    Q_PROPERTY(QVariantList activeWorldParams READ activeWorldParams NOTIFY activeWorldChanged)
    Q_PROPERTY(QString clockMode READ clockMode NOTIFY settingsChanged)
    Q_PROPERTY(QString effectiveClockZone READ effectiveClockZone NOTIFY effectiveClockZoneChanged)

    Q_PROPERTY(QString activeSheet READ activeSheet WRITE setActiveSheet NOTIFY activeSheetChanged)
    Q_PROPERTY(bool zenMode READ zenMode WRITE setZenMode NOTIFY zenModeChanged)
    Q_PROPERTY(bool fullscreen READ isFullscreen NOTIFY fullscreenChanged)
    Q_PROPERTY(bool showWelcome READ showWelcome NOTIFY showWelcomeChanged)
    Q_PROPERTY(double speed READ speed WRITE setSpeed NOTIFY speedChanged)

    Q_PROPERTY(bool focusActive READ focusActive NOTIFY statusPillsChanged)
    Q_PROPERTY(bool focusPaused READ focusPaused NOTIFY statusPillsChanged)
    Q_PROPERTY(bool focusCompleted READ focusCompleted NOTIFY statusPillsChanged)
    Q_PROPERTY(bool focusIsBreak READ focusIsBreak NOTIFY statusPillsChanged)
    Q_PROPERTY(QString focusLabel READ focusLabel NOTIFY statusPillsChanged)
    Q_PROPERTY(QString focusTimeText READ focusTimeText NOTIFY statusPillsChanged)
    Q_PROPERTY(QString focusPhaseLabel READ focusPhaseLabel NOTIFY statusPillsChanged)
    Q_PROPERTY(double focusProgress READ focusProgress NOTIFY statusPillsChanged)
    Q_PROPERTY(int focusMinutes READ focusMinutes NOTIFY statusPillsChanged)
    Q_PROPERTY(int focusSessionNumber READ focusSessionNumber NOTIFY statusPillsChanged)
    Q_PROPERTY(QString weatherStatusText READ weatherStatusText NOTIFY weatherStatusChanged)
    Q_PROPERTY(bool snoozeActive READ snoozeActive NOTIFY statusPillsChanged)
    Q_PROPERTY(QString snoozeLabel READ snoozeLabel NOTIFY statusPillsChanged)

    Q_PROPERTY(bool mediaVisible READ mediaVisible NOTIFY mediaChanged)
    Q_PROPERTY(QString mediaTitle READ mediaTitle NOTIFY mediaChanged)
    Q_PROPERTY(QString mediaArtist READ mediaArtist NOTIFY mediaChanged)
    Q_PROPERTY(bool activeWorldIsDiegetic READ activeWorldIsDiegetic NOTIFY activeWorldChanged)
    Q_PROPERTY(QString activeWorldClockLabel READ activeWorldClockLabel NOTIFY activeWorldChanged)
    Q_PROPERTY(double sceneLumaBottomLeft READ sceneLumaBottomLeft NOTIFY engineStatusChanged)
    Q_PROPERTY(double sceneLumaBottomRight READ sceneLumaBottomRight NOTIFY engineStatusChanged)
    Q_PROPERTY(double sceneLumaTopLeft READ sceneLumaTopLeft NOTIFY engineStatusChanged)
    Q_PROPERTY(double sceneLumaTopRight READ sceneLumaTopRight NOTIFY engineStatusChanged)
    Q_PROPERTY(double sceneLumaTopCenter READ sceneLumaTopCenter NOTIFY engineStatusChanged)
    Q_PROPERTY(bool mediaActive READ mediaActive NOTIFY mediaChanged)
    Q_PROPERTY(bool mediaPlaying READ mediaPlaying NOTIFY mediaChanged)
    Q_PROPERTY(bool mediaHasArt READ mediaHasArt NOTIFY mediaChanged)
    Q_PROPERTY(bool mediaHasDuration READ mediaHasDuration NOTIFY mediaChanged)
    Q_PROPERTY(bool mediaCanPlayPause READ mediaCanPlayPause NOTIFY mediaChanged)
    Q_PROPERTY(bool mediaCanGoNext READ mediaCanGoNext NOTIFY mediaChanged)
    Q_PROPERTY(bool mediaCanGoPrevious READ mediaCanGoPrevious NOTIFY mediaChanged)
    Q_PROPERTY(bool mediaCanSeek READ mediaCanSeek NOTIFY mediaChanged)
    Q_PROPERTY(QString mediaAlbum READ mediaAlbum NOTIFY mediaChanged)
    Q_PROPERTY(QString mediaPlayerName READ mediaPlayerName NOTIFY mediaChanged)
    Q_PROPERTY(QString mediaArtUrl READ mediaArtUrl NOTIFY mediaChanged)
    Q_PROPERTY(QColor mediaAccent READ mediaAccent NOTIFY mediaChanged)
    Q_PROPERTY(double mediaProgress READ mediaProgress NOTIFY mediaProgressChanged)
    Q_PROPERTY(double mediaPositionSec READ mediaPositionSec NOTIFY mediaProgressChanged)
    Q_PROPERTY(double mediaDurationSec READ mediaDurationSec NOTIFY mediaChanged)
    Q_PROPERTY(bool audioDucked READ audioDucked NOTIFY engineStatusChanged)

    Q_PROPERTY(int playlistWorldCount READ playlistWorldCount NOTIFY rotationChanged)
    Q_PROPERTY(QString rotationRemainingText READ rotationRemainingText NOTIFY rotationChanged)

    Q_PROPERTY(QString toastText READ toastText NOTIFY toastChanged)
    Q_PROPERTY(QString labNotice READ labNotice NOTIFY labNoticeChanged)
    Q_PROPERTY(QString appVersion READ appVersion NOTIFY updateStateChanged)
    Q_PROPERTY(QVariantMap updateState READ updateState NOTIFY updateStateChanged)
    Q_PROPERTY(bool updateAvailable READ updateAvailable NOTIFY updateStateChanged)
    Q_PROPERTY(bool updateBusy READ updateBusy NOTIFY updateStateChanged)
    Q_PROPERTY(QString updatePillLabel READ updatePillLabel NOTIFY updateStateChanged)

    Q_PROPERTY(QVariantList moodCollections READ moodCollections CONSTANT)
    Q_PROPERTY(QVariantList soundGroups READ soundGroups CONSTANT)
    Q_PROPERTY(QVariantList layer2Choices READ layer2Choices CONSTANT)
    Q_PROPERTY(QVariantList clockStyles READ clockStyles CONSTANT)
    Q_PROPERTY(QVariantList clockPositions READ clockPositions CONSTANT)
    Q_PROPERTY(QVariantList playlistChoices READ playlistChoices CONSTANT)

public:
    explicit StudioController(const QString &repoRoot,
                              const QString &initialWorldArg,
                              int tourOverride /* -1 auto, 0 no, 1 force */,
                              QObject *parent = nullptr);
    ~StudioController() override;

    bool startBridgeAndLoadSync();
    void attachRuntime(QQuickWindow *window, LullCanvasItem *canvas, SpringClock *clock);
    void saveWindowGeometryAndShutdown();

    QVariantMap settings() const { return m_settings; }
    QVariantMap desktopState() const { return m_desktop; }
    bool glReady() const { return m_engineStatus.value("gl_ready", false).toBool(); }
    QString glError() const { return m_engineStatus.value("last_error", QString()).toString(); }
    QString gpuTier() const { return m_engineStatus.value("gpu_tier", QStringLiteral("discrete")).toString(); }
    bool hasCompute() const { return m_engineStatus.value("has_compute", true).toBool(); }
    double dynamicScale() const { return m_engineStatus.value("dynamic_scale", 1.0).toDouble(); }
    int displayRefreshHz() const;
    bool effectiveReducedTransparency() const {
        return m_settings.value("reduced_transparency").toBool() || gpuTier() == "software";
    }
    QVariantMap engineStatus() const { return m_engineStatus; }
    QVariantList catalog() const { return m_catalog; }

    QString activeWorldId() const { return m_activeWorldId; }
    QString activeWorldName() const;
    QString activeWorldSubtitle() const;
    QString activeWorldThumbUrl() const;
    QString activeWorldSoundLabel() const;
    bool activeWorldHasPasses() const;
    bool activeWorldFavorite() const;
    QVariantList activeWorldParams() const;
    QString clockMode() const;
    Q_INVOKABLE void setClockMode(const QString &mode);
    QString effectiveClockZone() const;

    QString activeSheet() const { return m_activeSheet; }
    Q_INVOKABLE void setActiveSheet(const QString &name);

    bool zenMode() const { return m_zenMode; }
    Q_INVOKABLE void setZenMode(bool zen);

    bool isFullscreen() const;

    bool showWelcome() const { return m_showWelcome; }

    double speed() const { return m_speed; }
    Q_INVOKABLE void setSpeed(double s);

    bool focusActive() const;
    bool focusPaused() const { return m_focusPausedRemMs > 0; }
    bool focusCompleted() const { return m_focusCompleted; }
    bool focusIsBreak() const { return m_focusIsBreak; }
    QString focusLabel() const;
    QString focusTimeText() const;
    QString focusPhaseLabel() const;
    double focusProgress() const;
    int focusMinutes() const { return m_focusMinutes; }
    int focusSessionNumber() const { return m_focusSessionNumber; }
    QString weatherStatusText() const;
    bool snoozeActive() const;
    QString snoozeLabel() const;

    bool mediaVisible() const;
    QString mediaTitle() const;
    QString mediaArtist() const;
    MediaService *mediaService() const { return m_media; }
    bool activeWorldIsDiegetic() const;
    QString activeWorldClockLabel() const;
    double sceneLumaBottomLeft() const;
    double sceneLumaBottomRight() const;
    double sceneLumaTopLeft() const;
    double sceneLumaTopRight() const;
    double sceneLumaTopCenter() const;
    bool mediaActive() const;
    bool mediaPlaying() const;
    bool mediaHasArt() const;
    bool mediaHasDuration() const;
    bool mediaCanPlayPause() const;
    bool mediaCanGoNext() const;
    bool mediaCanGoPrevious() const;
    bool mediaCanSeek() const;
    QString mediaAlbum() const;
    QString mediaPlayerName() const;
    QString mediaArtUrl() const;
    QColor mediaAccent() const;
    double mediaProgress() const;
    double mediaPositionSec() const;
    double mediaDurationSec() const;
    Q_INVOKABLE void mediaPlayPause() { m_media->playPause(); }
    Q_INVOKABLE void mediaPrevious() { m_media->previous(); }
    Q_INVOKABLE void mediaNext() { m_media->next(); }
    Q_INVOKABLE void mediaSeekFraction(double fraction) { m_media->seekFraction(fraction); }
    bool audioDucked() const;

    int playlistWorldCount() const;
    QString rotationRemainingText() const;

    QString toastText() const { return m_toastText; }
    QString labNotice() const { return m_labNotice; }
    QString appVersion() const { return m_appVersion; }
    QVariantMap updateState() const { return m_updateState; }
    bool updateAvailable() const { return m_updateState.value(QStringLiteral("available"), false).toBool(); }
    bool updateBusy() const { return m_updateState.value(QStringLiteral("busy"), false).toBool(); }
    QString updatePillLabel() const;

    QVariantList moodCollections() const { return m_moodCollections; }
    QVariantList soundGroups() const { return m_soundGroups; }
    QVariantList layer2Choices() const { return m_layer2Choices; }
    QVariantList clockStyles() const { return m_clockStyles; }
    QVariantList clockPositions() const { return m_clockPositions; }
    QVariantList playlistChoices() const { return m_playlistChoices; }

    /* QML-invocable controls */
    Q_INVOKABLE void toggleSheet(const QString &name);
    Q_INVOKABLE void closeSheets();
    Q_INVOKABLE void toggleZen();
    Q_INVOKABLE void toggleFullscreen();
    Q_INVOKABLE void exitFullscreen();
    Q_INVOKABLE void setCursorHidden(bool hidden);
    Q_INVOKABLE void quitApp();
    Q_INVOKABLE void showNotice(const QString &msg, int ms = 2200);
    Q_INVOKABLE void dismissWelcome();

    Q_INVOKABLE void selectWorld(const QString &wid, bool closeDrawer = false);
    Q_INVOKABLE QVariantMap createCustomWorld(const QString &name,
                                              const QString &sourceUrlOrPath,
                                              const QString &atmosphere,
                                              const QString &soundPreset);
    Q_INVOKABLE bool deleteCustomWorld(const QString &worldId);
    Q_INVOKABLE void stepWorld(int delta);
    Q_INVOKABLE void rotatePlaylistWorld();
    Q_INVOKABLE void toggleFavorite(const QString &wid);
    Q_INVOKABLE bool isFavorite(const QString &wid) const;
    Q_INVOKABLE bool worldMatchesMood(const QString &wid, const QString &moodId) const;
    Q_INVOKABLE QVariantList filteredWorlds(const QString &moodId, const QString &query) const;

    Q_INVOKABLE void setSetting(const QString &key, const QVariant &value);
    Q_INVOKABLE void updateSettings(const QVariantMap &updates);
    Q_INVOKABLE void setWorldParam(const QString &paramName, double value);
    Q_INVOKABLE void resetActiveScene();
    Q_INVOKABLE void freshSeed();
    Q_INVOKABLE void reloadShaders();
    Q_INVOKABLE void setLabSplit(bool enabled, double splitX);
    Q_INVOKABLE void setFocusTimer(int minutes);
    Q_INVOKABLE void startFocusTimer(int minutes);
    Q_INVOKABLE void startFocusSession(int minutes, bool hideDistractions, bool autoMusic);
    Q_INVOKABLE void startFocusBreak(int minutes = 5);
    Q_INVOKABLE void toggleFocusPause();
    Q_INVOKABLE void stopFocusTimer();
    Q_INVOKABLE void dismissFocusComplete();
    Q_INVOKABLE void searchWeatherCity(const QString &city);
    Q_INVOKABLE void useAutoWeatherLocation();
    Q_INVOKABLE void previewSoundPreset(const QString &presetId);

    Q_INVOKABLE void refreshDesktopState();
    Q_INVOKABLE void setIdleConfig(bool enabled, int minutes);
    Q_INVOKABLE void applySnooze(const QString &mode);
    Q_INVOKABLE void toggleWallpaper(bool enable);
    Q_INVOKABLE void toggleAmbient(bool enable);
    Q_INVOKABLE void startScreensaver();
    Q_INVOKABLE void exportCapture(const QString &mode);
    Q_INVOKABLE void copyDiagnostics();
    Q_INVOKABLE void checkForUpdates(bool force = true);
    Q_INVOKABLE void installUpdate();
    Q_INVOKABLE void openUpdateUrl();
    Q_INVOKABLE void resetAllPreferences();

signals:
    void settingsChanged();
    void desktopStateChanged();
    void updateStateChanged();
    void engineStatusChanged();
    void displayRefreshHzChanged();
    void effectiveReducedTransparencyChanged();
    void catalogChanged();
    void activeWorldChanged();
    void activeSheetChanged();
    void zenModeChanged();
    void fullscreenChanged();
    void showWelcomeChanged();
    void speedChanged();
    void statusPillsChanged();
    void weatherStatusChanged();
    void mediaChanged();
    void effectiveClockZoneChanged();
    void mediaProgressChanged();
    void rotationChanged();
    void toastChanged();
    void labNoticeChanged();

private slots:
    void onCatalogLoaded();
    void onCanvasStatusUpdated();
    void onPeriodicTick();
    void checkStudioOcclusion();
    void onFlushPendingSaves();
    void onIpcNewConnection();
    void refreshCatalogThumbnails();

private:
    void buildStaticCatalogs();
    void loadNativeConfig();
    void pushAllStateToEngine();
    void applySavedWorldParams(const QString &wid);
    QVariantMap probeDesktopStateNative() const;
    QString nativeStageBinaryPath() const;
    QString resolveGitSourceDir() const;
    QString currentLocalCommit() const;
    void startIpcServer();
    QJsonObject handleIpcCommand(const QString &cmd);
    QStringList supportedWorldIds() const;
    QStringList playlistWorldIds() const;
    void maybeClick();
    void showToast(const QString &msg, int ms = 2600);
    QVariantMap activeWorldEntry() const;
    double rotationRemainingSec() const;

    MediaService *m_media;
    LiveTelemetryService *m_telemetry = nullptr;
    QNetworkAccessManager m_updateNet;
    bool m_onBattery = false;
    QString m_repoRoot;
    QString m_initialWorldArg;
    int m_tourOverride = -1;

    QPointer<QQuickWindow> m_window;
    QPointer<LullCanvasItem> m_canvas;
    QPointer<SpringClock> m_clock;

    QLocalServer m_ipcServer;
    QString m_ipcSocketPath;

    QVariantMap m_settings;
    QVariantMap m_worldParams; /* worldId -> QVariantMap(paramName -> double) */
    QVariantMap m_desktop;
    bool m_ambientOnClose = false;
    bool m_suppressAmbientOnExit = false;
    QVariantMap m_updateState;
    QString m_appVersion = QStringLiteral("2.0.2");
    void updatePacing();
    QString m_lastWorldError;
    QVariantMap m_engineStatus;
    QVariantList m_catalog;

    QVariantMap m_pendingSettingsSave;
    bool m_pendingWorldParamsSave = false;
    QTimer m_saveDebounceTimer;
    QTimer m_periodicTimer;
    QTimer m_occlusionTimer;
    QTimer m_toastTimer;
    QTimer m_thumbTimer;
    int m_thumbPollCount = 0;
    bool m_thumbGenStarted = false;

    QString m_activeWorldId = QStringLiteral("rainroom");
    QString m_activeSheet;
    bool m_zenMode = false;
    bool m_cursorHidden = false;
    bool m_showWelcome = false;
    double m_speed = 1.0;
    bool m_labSplitAb = false;
    double m_labSplitX = 0.5;

    qint64 m_lastRotateMs = 0;
    qint64 m_focusEndMs = 0;
    qint64 m_focusPausedRemMs = 0;
    int m_focusTotalSec = 0;
    int m_focusMinutes = 0;
    int m_focusSessionNumber = 1;
    bool m_focusCompleted = false;
    bool m_focusIsBreak = false;
    bool m_focusAutoHidUi = false;
    QString m_toastText;
    QString m_labNotice;
    QStringList m_history;

    QVariantList m_moodCollections;
    QVariantList m_soundGroups;
    QVariantList m_layer2Choices;
    QVariantList m_clockStyles;
    QVariantList m_clockPositions;
    QVariantList m_playlistChoices;
};
