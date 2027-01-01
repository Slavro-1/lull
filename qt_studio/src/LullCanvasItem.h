#pragma once

#include "lull/types.hpp"

#include <QColor>
#include <QElapsedTimer>
#include <QMutex>
#include <QQuickRhiItem>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <atomic>
#include <vector>

namespace lull {
class WorldCatalog;
} // namespace lull

class LullCanvasItem : public QQuickRhiItem {
    Q_OBJECT
    Q_PROPERTY(QString worldId READ worldId WRITE setWorldId NOTIFY worldIdChanged)
    Q_PROPERTY(QString pacingMode READ pacingMode WRITE setPacingMode NOTIFY pacingModeChanged)
    Q_PROPERTY(bool paused READ paused WRITE setPaused NOTIFY pausedChanged)
    Q_PROPERTY(QVariantList catalog READ catalog NOTIFY catalogChanged)
    Q_PROPERTY(QVariantMap status READ status NOTIFY statusChanged)
    Q_PROPERTY(double worldFps READ worldFps NOTIFY statusChanged)

public:
    explicit LullCanvasItem(QQuickItem *parent = nullptr);
    ~LullCanvasItem() override;

    QQuickRhiItemRenderer *createRenderer() override;

    /* Lock-free media state bridge from MediaService / StudioController (zero C11 engine deps). */
    static void setStudioMediaPlaying(int state);
    static void setStudioArtRevision(int rev);
    static void setStudioMediaAccent(const QColor &accent);
    static int studioMediaPlaying();
    static int studioArtRevision();
    static void studioMediaAccent(float outRgb[3]);

    QString worldId() const { return m_worldId; }
    void setWorldId(const QString &id);
    void selectWorld(const QString &id, bool instant);

    QString pacingMode() const { return m_pacingMode; }
    void setPacingMode(const QString &mode);
    void setFrameCap(int maxFps, int ecoFps, bool unfocused, bool forceNative);

    bool paused() const { return m_paused; }
    void setPaused(bool p);

    QVariantList catalog() const { return m_catalog; }
    QVariantMap status() const { return m_status; }
    int displayRefreshHz() const { return m_displayRefreshHz; }
    double worldFps() const { return m_worldFps; }

    /* Full engine state pushed from StudioController (synchronized cleanly on RHI render thread). */
    struct EngineState {
        QString worldId = QStringLiteral("rainroom");
        int targetHz = 60;
        bool instantSwitch = true;
        bool paused = false;

        bool soundEnabled = false;
        QString soundPreset = QStringLiteral("auto");
        float soundVolume = 0.45f;
        QString soundLayer2 = QStringLiteral("none");
        float soundLayer2Volume = 0.35f;
        bool audioReactive = false;

        QString clockMode = QStringLiteral("builtin");
        bool showClock = true;
        QString clockStyle = QStringLiteral("auto");
        QString clockPos = QStringLiteral("auto");
        bool clock24h = false;
        bool clockSubtle = false;
        QString amberMode = QStringLiteral("auto");
        bool vinylMood = true;
        bool roomLightAuto = true;
        bool zenMode = false;

        float speed = 1.0f;
        float bloom = 1.0f;
        float audioGain = 1.0f;
        bool touchCanvas = true;
        bool terrariumMemory = true;
        bool weatherEnabled = false;
        double lat = 0.0;
        double lon = 0.0;
        QString timeOfDay = QStringLiteral("auto");
        QString renderQuality = QStringLiteral("auto");
        bool forceNative = false;

        bool labProfilePasses = false;
        bool labSplitAb = false;
        float labSplitX = 0.5f;

        float pointerU = 0.5f;
        float pointerV = 0.5f;
        bool hasTouch = false;
        float touchU = 0.5f;
        float touchV = 0.5f;
        float touchStrength = 0.0f;
        bool touchDown = false;
    };

    struct PendingParam {
        QString name;
        float value = 0.0f;
    };

    struct PendingFav {
        QString worldId;
        bool favorite = false;
    };

    struct SyncPayload {
        EngineState state;
        std::vector<PendingParam> params;
        std::vector<PendingFav> favorites;
        lull::LiveExternalState live;
        bool liveDirty = false;
        bool audioDirty = false;
        bool lookDirty = false;
        bool tuningDirty = false;
        bool labDirty = false;
        bool resetWorldParams = false;
        bool freshSeed = false;
        bool reloadShaders = false;
        bool reloadCatalog = false;
        QString reloadSelectWorld;
        float clickHz = 0.0f;
        bool chime = false;
    };

    void applyAudio(bool enabled, const QString &preset, float volume,
                    const QString &layer2, float layer2Volume, bool reactive);
    void applyLook(bool showClock, const QString &style, const QString &pos,
                   bool clock24h, bool clockSubtle, const QString &amberMode,
                   bool vinylMood, bool roomLightAuto, bool zenMode, const QString &clockMode);
    void applySceneTuning(float speed, float bloom, float audioGain,
                          bool touchCanvas, bool terrariumMemory, bool weatherEnabled,
                          double lat, double lon, const QString &renderQuality = QStringLiteral("auto"),
                          const QString &timeOfDay = QStringLiteral("auto"));
    void applyLiveTelemetry(const lull::LiveExternalState &live);
    void applyLab(bool profilePasses, bool splitAb, float splitX);
    void queueWorldParam(const QString &name, float value);
    void queueResetWorldParams();
    void queueFreshSeed();
    void queueReloadShaders();
    void queueReloadCatalog(const QString &selectAfter = QString());
    void queueWorldFavorite(const QString &wid, bool favorite);
    void queueClick(float hz);
    void queueChime();

    Q_INVOKABLE void setPointerNorm(qreal u, qreal v);
    Q_INVOKABLE void touchCanvas(qreal u, qreal v, qreal strength, bool down);
    Q_INVOKABLE void tickFrame(qint64 frameIndex);

    /* Internal bridge callbacks from RHI Renderer */
    void setCatalogFromVariant(const QVariantList &catalog);
    void updateTelemetry(const QVariantMap &status, double worldFps);
    SyncPayload takeSyncPayload();

    QString worldsDir() const { return m_worldsDir; }
    QString rhiShadersDir() const { return m_rhiShadersDir; }
    bool audioEnabled() const { return m_enableAudio; }

signals:
    void worldIdChanged();
    void pacingModeChanged();
    void pausedChanged();
    void catalogChanged();
    void statusChanged();
    void displayRefreshHzChanged();

private:
    void resolvePaths();

    QString m_worldsDir;
    QString m_rhiShadersDir;
    bool m_enableAudio = true;

    mutable QMutex m_mutex;
    EngineState m_state;
    lull::LiveExternalState m_liveState;
    bool m_liveDirty = false;
    std::vector<PendingParam> m_pendingParams;
    std::vector<PendingFav> m_pendingFavs;
    bool m_audioDirty = true;
    bool m_lookDirty = true;
    bool m_tuningDirty = true;
    bool m_labDirty = true;
    bool m_pendingResetParams = false;
    bool m_pendingFreshSeed = false;
    bool m_pendingReloadShaders = false;
    bool m_pendingReloadCatalog = false;
    QString m_pendingReloadSelectWorld;
    float m_pendingClickHz = 0.0f;
    bool m_pendingChime = false;

    QString m_worldId = QStringLiteral("rainroom");
    QString m_pacingMode = QStringLiteral("whisper");
    bool m_paused = false;
    int m_maxFps = 60;
    int m_ecoFps = 30;
    bool m_unfocused = false;
    bool m_forceNative = false;

    QVariantList m_catalog;
    QVariantMap m_status;
    QElapsedTimer m_softwareFrame;
    int m_displayRefreshHz = 60;
    double m_worldFps = 0.0;
};
