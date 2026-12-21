#pragma once

#include <QMutex>
#include <QQuickFramebufferObject>
#include <QElapsedTimer>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <vector>

class LullCanvasItem : public QQuickFramebufferObject {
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

    Renderer *createRenderer() const override;

    QString worldId() const { return m_worldId; }
    void setWorldId(const QString &id);
    void selectWorld(const QString &id, bool instant);

    QString pacingMode() const { return m_pacingMode; }
    void setPacingMode(const QString &mode);

    bool paused() const { return m_paused; }
    void setPaused(bool p);

    QVariantList catalog() const { return m_catalog; }
    QVariantMap status() const { return m_status; }
    int displayRefreshHz() const { return m_displayRefreshHz; }
    double worldFps() const { return m_worldFps; }

    /* Full engine state pushed from StudioController (applied cleanly on GL render thread). */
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
        bool resetWorldParams = false;
        bool freshSeed = false;
        bool reloadShaders = false;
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
                          double lat, double lon);
    void applyLab(bool profilePasses, bool splitAb, float splitX);
    void queueWorldParam(const QString &name, float value);
    void queueResetWorldParams();
    void queueFreshSeed();
    void queueReloadShaders();
    void queueWorldFavorite(const QString &wid, bool favorite);
    void queueClick(float hz);
    void queueChime();

    Q_INVOKABLE void setPointerNorm(qreal u, qreal v);
    Q_INVOKABLE void touchCanvas(qreal u, qreal v, qreal strength, bool down);
    Q_INVOKABLE void tickFrame(qint64 frameIndex);

    /* Internal bridge callbacks from Renderer */
    void setCatalogFromJson(const QByteArray &json);
    void updateStatusFromJson(const QByteArray &json, double worldFps);
    SyncPayload takeSyncPayload();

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
    QString m_shadersDir;
    QString m_themePath;
    bool m_enableAudio = true;

    mutable QMutex m_mutex;
    EngineState m_state;
    std::vector<PendingParam> m_pendingParams;
    std::vector<PendingFav> m_pendingFavs;
    bool m_pendingResetParams = false;
    bool m_pendingFreshSeed = false;
    bool m_pendingReloadShaders = false;
    float m_pendingClickHz = 0.0f;
    bool m_pendingChime = false;

    QString m_worldId = QStringLiteral("rainroom");
    QString m_pacingMode = QStringLiteral("whisper");
    bool m_paused = false;

    QVariantList m_catalog;
    QVariantMap m_status;
    QElapsedTimer m_softwareFrame;
    int m_displayRefreshHz = 60;
    double m_worldFps = 0.0;
};
