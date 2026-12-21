#include "LullCanvasItem.h"

#include "../../engine/src/lull_engine.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutexLocker>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFramebufferObjectFormat>
#include <QQuickOpenGLUtils>
#include <QQuickWindow>
#include <QScreen>
#include <QUrl>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>

namespace {

/* Concise, evocative sensory subtitles — zero truncation on desktop world cards. */
QString sensorySubtitle(const QString &id, const QString &fallback) {
    static const std::unordered_map<std::string, const char *> kSub = {
        {"rainroom",    "Lamplight and city rain"},
        {"hifi",        "Warm vinyl and walnut"},
        {"alcove",      "Paper lanterns at dusk"},
        {"sumi",        "Indigo ink and drifting gold"},
        {"aurora",      "Polar light over quiet snow"},
        {"mycelium",    "A living network of gold"},
        {"aerostat",    "Silk lanterns adrift at dusk"},
        {"calyx",       "Twilight breeze and fireflies"},
        {"carillon",    "Porcelain chimes in sea air"},
        {"chladni",     "Resonant brass and sand"},
        {"cistern",     "Water light on warm stone"},
        {"coral",       "Slow tide over living reef"},
        {"counterform", "Quiet Swiss ink geometry"},
        {"cydippe",     "Bioluminescent deep current"},
        {"ferro",       "Sculpted magnetic horizon"},
        {"greenhouse",  "Morning mist and glass roof"},
        {"iris",        "Precision aperture and light"},
        {"observatory", "Brass celestial planisphere"},
        {"pelagic",     "Open-ocean twilight swell"},
        {"prism",       "Refracted light through glass"},
        {"selvedge",    "Woven linen and quiet rhythm"},
        {"stratos",     "Sunlit clouds above the horizon"},
        {"vesper",      "Saturnian rings in stillness"},
        {"yukimi",      "Snowfall past winter eaves"},
    };
    auto it = kSub.find(id.toStdString());
    return (it != kSub.end()) ? QString::fromUtf8(it->second) : fallback;
}

int curatedRank(const QString &id) {
    static const QStringList kCurated = {
        QStringLiteral("rainroom"), QStringLiteral("hifi"), QStringLiteral("alcove"),
        QStringLiteral("sumi"), QStringLiteral("aurora"), QStringLiteral("mycelium"),
    };
    const int idx = kCurated.indexOf(id);
    return idx >= 0 ? idx : 999;
}

class LullFboRenderer : public QQuickFramebufferObject::Renderer {
public:
    LullFboRenderer(const QString &worldsDir, const QString &shadersDir,
                    const QString &themePath, bool enableAudio)
        : m_worldsDir(worldsDir), m_shadersDir(shadersDir), m_themePath(themePath) {
        m_engine = lull_engine_create(
            m_worldsDir.toUtf8().constData(),
            m_shadersDir.toUtf8().constData(),
            m_themePath.toUtf8().constData(),
            enableAudio
        );
    }

    ~LullFboRenderer() override {
        if (m_engine) {
            if (m_glReady && QOpenGLContext::currentContext()) {
                lull_engine_gl_unrealize(m_engine);
            }
            lull_engine_destroy(m_engine);
            m_engine = nullptr;
        }
    }

    QOpenGLFramebufferObject *createFramebufferObject(const QSize &size) override {
        QOpenGLFramebufferObjectFormat fmt;
        fmt.setAttachment(QOpenGLFramebufferObject::NoAttachment);
        fmt.setTextureTarget(GL_TEXTURE_2D);
        fmt.setInternalTextureFormat(GL_RGBA8);
        auto *fbo = new QOpenGLFramebufferObject(size, fmt);
        if (m_engine && m_glReady) {
            lull_engine_gl_resize(m_engine, size.width(), size.height());
        }
        return fbo;
    }

    void synchronize(QQuickFramebufferObject *item) override {
        auto *canvas = static_cast<LullCanvasItem *>(item);
        m_canvas = canvas;
        m_payload = canvas->takeSyncPayload();
    }

    void render() override {
        if (!m_engine || m_glInitFailed || m_payload.state.paused) return;
        QOpenGLFramebufferObject *fbo = framebufferObject();
        if (!fbo) return;

        const QSize sz = fbo->size();
        if (sz.width() < 64 || sz.height() < 64) return;

        const auto &st = m_payload.state;

        if (!m_glInitAttempted) {
            m_glInitAttempted = true;
            lull_engine_select_world(m_engine, st.worldId.toUtf8().constData(), true);
            m_curWorldId = st.worldId;
            m_glReady = lull_engine_gl_init_with_loader(m_engine, sz.width(), sz.height(),
                [](const char *name) -> void * {
                    auto *ctx = QOpenGLContext::currentContext();
                    return ctx ? reinterpret_cast<void *>(ctx->getProcAddress(name)) : nullptr;
                });
            m_glInitFailed = !m_glReady;
            if (m_canvas) {
                QByteArray status(lull_engine_get_status_json(m_engine));
                QByteArray catalog(lull_engine_get_catalog_json(m_engine));
                QPointer<LullCanvasItem> target = m_canvas;
                QMetaObject::invokeMethod(target, [target, status, catalog]() {
                    if (!target) return;
                    target->updateStatusFromJson(status, 0);
                    target->setCatalogFromJson(catalog);
                }, Qt::QueuedConnection);
            }
            m_lastTelemetry = std::chrono::steady_clock::now();
            if (!m_glReady) return;
        }

        if (st.worldId != m_curWorldId && !st.worldId.isEmpty()) {
            m_curWorldId = st.worldId;
            lull_engine_select_world(m_engine, m_curWorldId.toUtf8().constData(), st.instantSwitch);
        }

        for (const auto &fav : m_payload.favorites) {
            lull_engine_set_world_favorite(m_engine, fav.worldId.toUtf8().constData(), fav.favorite);
        }
        if (m_payload.resetWorldParams) {
            lull_engine_reset_world_params(m_engine);
        }
        for (const auto &p : m_payload.params) {
            lull_engine_set_world_param(m_engine, p.name.toUtf8().constData(), p.value);
        }
        if (m_payload.freshSeed) {
            lull_engine_fresh_seed(m_engine);
        }
        if (m_payload.reloadShaders) {
            lull_engine_reload_shaders(m_engine);
        }

        lull_engine_set_audio(
            m_engine,
            st.soundEnabled,
            st.soundPreset.toUtf8().constData(),
            st.soundPreset == QStringLiteral("auto"),
            st.soundVolume,
            st.soundLayer2.toUtf8().constData(),
            st.soundLayer2Volume,
            st.audioReactive
        );
        lull_engine_set_look(
            m_engine,
            st.showClock,
            st.clockStyle.toUtf8().constData(),
            st.clockPos.toUtf8().constData(),
            st.clock24h,
            st.clockSubtle,
            st.amberMode.toUtf8().constData(),
            st.vinylMood,
            st.roomLightAuto,
            st.zenMode
        );
        lull_engine_set_clock_mode(m_engine, st.clockMode.toUtf8().constData());
        lull_engine_set_scene_tuning(
            m_engine,
            st.speed,
            st.bloom,
            st.audioGain,
            false,
            0.0f,
            st.touchCanvas,
            st.terrariumMemory,
            st.weatherEnabled
        );
        if (st.lat != 0.0 || st.lon != 0.0) {
            lull_engine_set_location(m_engine, st.lat, st.lon);
        }
        lull_engine_set_lab(m_engine, st.labProfilePasses, st.labSplitAb, st.labSplitX);
        lull_engine_set_pointer(m_engine, st.pointerU, st.pointerV);
        if (st.hasTouch) {
            lull_engine_touch(m_engine, st.touchU, st.touchV, st.touchStrength, st.touchDown);
        }
        if (m_payload.clickHz > 0.0f) {
            lull_engine_trigger_click(m_engine, m_payload.clickHz);
        }
        if (m_payload.chime) {
            lull_engine_trigger_chime(m_engine);
        }

        /* Clear one-shot actions in local payload copy so they aren't replayed if synchronize isn't re-run */
        m_payload.favorites.clear();
        m_payload.params.clear();
        m_payload.resetWorldParams = false;
        m_payload.freshSeed = false;
        m_payload.reloadShaders = false;
        m_payload.clickHz = 0.0f;
        m_payload.chime = false;
        m_payload.state.hasTouch = false;

        const auto now = std::chrono::steady_clock::now();
        double dt = 1.0 / 72.0;
        if (m_drawCount > 0) {
            const double elapsed = std::chrono::duration<double>(now - m_lastRender).count();
            dt = std::clamp(elapsed, 0.001, 0.06);
            m_worldFpsEma = m_worldFpsEma > 0 ? 1.0 / (0.90 / m_worldFpsEma + 0.10 * elapsed)
                                              : 1.0 / elapsed;
        }
        m_lastRender = now;
        lull_engine_set_target_hz(m_engine, st.targetHz);

        lull_engine_gl_render(m_engine, fbo->handle(), sz.width(), sz.height(), dt);
        m_drawCount++;
        if (m_logLifecycle && (m_drawCount % 60 == 0 || m_drawCount == 1)) {
            std::fprintf(stderr, "[RENDER] draws=%lld paused=%d\n",
                         static_cast<long long>(m_drawCount), st.paused ? 1 : 0);
            std::fflush(stderr);
        }

        QQuickOpenGLUtils::resetOpenGLState();

        const double sinceTel = std::chrono::duration<double>(now - m_lastTelemetry).count();
        if (sinceTel >= 0.35 && m_canvas) {
            m_lastTelemetry = now;
            const char *stRaw = lull_engine_get_status_json(m_engine);
            if (stRaw) {
                QByteArray copy(stRaw);
                const double wfps = m_worldFpsEma;
                QPointer<LullCanvasItem> target = m_canvas;
                QMetaObject::invokeMethod(
                    m_canvas,
                    [target, copy, wfps]() {
                        if (target) target->updateStatusFromJson(copy, wfps);
                    },
                    Qt::QueuedConnection);
            }
        }
    }

private:
    QString m_worldsDir;
    QString m_shadersDir;
    QString m_themePath;
    LullEngine *m_engine = nullptr;
    bool m_glReady = false;
    bool m_glInitAttempted = false;
    bool m_glInitFailed = false;
    QString m_curWorldId;
    LullCanvasItem::SyncPayload m_payload;
    QPointer<LullCanvasItem> m_canvas;
    std::chrono::steady_clock::time_point m_lastRender;
    std::chrono::steady_clock::time_point m_lastTelemetry;
    double m_worldFpsEma = 0.0;
    qint64 m_drawCount = 0;
    bool m_logLifecycle = (std::getenv("LULL_STUDIO_LOG_LIFECYCLE") != nullptr);
};

} // namespace

LullCanvasItem::LullCanvasItem(QQuickItem *parent) : QQuickFramebufferObject(parent) {
    setMirrorVertically(true);
    m_enableAudio = (std::getenv("LULL_STUDIO_NO_AUDIO") == nullptr);
    resolvePaths();
}

LullCanvasItem::~LullCanvasItem() = default;

void LullCanvasItem::resolvePaths() {
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 5; ++i) {
        if (dir.exists(QStringLiteral("worlds")) && dir.exists(QStringLiteral("engine/shaders"))) {
            m_worldsDir = dir.filePath(QStringLiteral("worlds"));
            m_shadersDir = dir.filePath(QStringLiteral("engine/shaders"));
            m_themePath = dir.filePath(QStringLiteral("engine/ui_theme.toml"));
            return;
        }
        dir.cdUp();
    }
    m_worldsDir = QStringLiteral("/usr/lib/lull/worlds");
    m_shadersDir = QStringLiteral("/usr/lib/lull/engine/shaders");
    m_themePath = QStringLiteral("/usr/lib/lull/engine/ui_theme.toml");
}

QQuickFramebufferObject::Renderer *LullCanvasItem::createRenderer() const {
    return new LullFboRenderer(m_worldsDir, m_shadersDir, m_themePath, m_enableAudio);
}

void LullCanvasItem::setWorldId(const QString &id) {
    selectWorld(id, false);
}

void LullCanvasItem::selectWorld(const QString &id, bool instant) {
    if (id.isEmpty()) return;
    {
        QMutexLocker lk(&m_mutex);
        m_state.worldId = id;
        m_state.instantSwitch = instant;
    }
    if (id != m_worldId) {
        m_worldId = id;
        emit worldIdChanged();
    }
    update();
}

void LullCanvasItem::setPacingMode(const QString &mode) {
    if (mode == m_pacingMode) return;
    m_pacingMode = mode;
    emit pacingModeChanged();
}

void LullCanvasItem::setPaused(bool p) {
    {
        QMutexLocker lk(&m_mutex);
        m_state.paused = p;
    }
    if (p == m_paused) return;
    m_paused = p;
    emit pausedChanged();
    if (!m_paused) update();
}

void LullCanvasItem::applyAudio(bool enabled, const QString &preset, float volume,
                                const QString &layer2, float layer2Volume, bool reactive) {
    QMutexLocker lk(&m_mutex);
    m_state.soundEnabled = enabled;
    m_state.soundPreset = preset;
    m_state.soundVolume = volume;
    m_state.soundLayer2 = layer2;
    m_state.soundLayer2Volume = layer2Volume;
    m_state.audioReactive = reactive;
    update();
}

void LullCanvasItem::applyLook(bool showClock, const QString &style, const QString &pos,
                               bool clock24h, bool clockSubtle, const QString &amberMode,
                               bool vinylMood, bool roomLightAuto, bool zenMode, const QString &clockMode) {
    QMutexLocker lk(&m_mutex);
    m_state.clockMode = clockMode;
    m_state.showClock = showClock;
    m_state.clockStyle = style;
    m_state.clockPos = pos;
    m_state.clock24h = clock24h;
    m_state.clockSubtle = clockSubtle;
    m_state.amberMode = amberMode;
    m_state.vinylMood = vinylMood;
    m_state.roomLightAuto = roomLightAuto;
    m_state.zenMode = zenMode;
    update();
}

void LullCanvasItem::applySceneTuning(float speed, float bloom, float audioGain,
                                      bool touchCanvas, bool terrariumMemory, bool weatherEnabled,
                                      double lat, double lon) {
    QMutexLocker lk(&m_mutex);
    m_state.speed = speed;
    m_state.bloom = bloom;
    m_state.audioGain = audioGain;
    m_state.touchCanvas = touchCanvas;
    m_state.terrariumMemory = terrariumMemory;
    m_state.weatherEnabled = weatherEnabled;
    m_state.lat = lat;
    m_state.lon = lon;
    update();
}

void LullCanvasItem::applyLab(bool profilePasses, bool splitAb, float splitX) {
    QMutexLocker lk(&m_mutex);
    m_state.labProfilePasses = profilePasses;
    m_state.labSplitAb = splitAb;
    m_state.labSplitX = splitX;
    update();
}

void LullCanvasItem::queueWorldParam(const QString &name, float value) {
    QMutexLocker lk(&m_mutex);
    m_pendingParams.push_back({name, value});
    update();
}

void LullCanvasItem::queueResetWorldParams() {
    QMutexLocker lk(&m_mutex);
    m_pendingResetParams = true;
    m_pendingParams.clear();
    update();
}

void LullCanvasItem::queueFreshSeed() {
    QMutexLocker lk(&m_mutex);
    m_pendingFreshSeed = true;
    update();
}

void LullCanvasItem::queueReloadShaders() {
    QMutexLocker lk(&m_mutex);
    m_pendingReloadShaders = true;
    update();
}

void LullCanvasItem::queueWorldFavorite(const QString &wid, bool favorite) {
    QMutexLocker lk(&m_mutex);
    m_pendingFavs.push_back({wid, favorite});
    update();
}

void LullCanvasItem::queueClick(float hz) {
    QMutexLocker lk(&m_mutex);
    m_pendingClickHz = hz;
    update();
}

void LullCanvasItem::queueChime() {
    QMutexLocker lk(&m_mutex);
    m_pendingChime = true;
    update();
}

void LullCanvasItem::setPointerNorm(qreal u, qreal v) {
    QMutexLocker lk(&m_mutex);
    m_state.pointerU = static_cast<float>(std::clamp(u, 0.0, 1.0));
    m_state.pointerV = static_cast<float>(std::clamp(v, 0.0, 1.0));
}

void LullCanvasItem::touchCanvas(qreal u, qreal v, qreal strength, bool down) {
    QMutexLocker lk(&m_mutex);
    m_state.hasTouch = true;
    m_state.touchU = static_cast<float>(std::clamp(u, 0.0, 1.0));
    m_state.touchV = static_cast<float>(std::clamp(v, 0.0, 1.0));
    m_state.touchStrength = static_cast<float>(std::clamp(strength, 0.0, 1.2));
    m_state.touchDown = down;
    update();
}

void LullCanvasItem::tickFrame(qint64 frameIndex) {
    if (m_paused) return;
    const QScreen *screen = window() ? window()->screen() : nullptr;
    const int hz = screen && screen->refreshRate() > 0 ? qRound(screen->refreshRate()) : 60;
    if (hz != m_displayRefreshHz) {
        m_displayRefreshHz = hz;
        emit displayRefreshHzChanged();
    }
    int divisor = 1;
    if (m_status.value("gpu_tier").toString() == "software") {
        divisor = qMax(1, qRound(hz / 23.0));
        // Virtual outputs can run the scene graph without vsync.
        if (frameIndex % divisor || (m_softwareFrame.isValid() && m_softwareFrame.elapsed() < 38)) return;
        m_softwareFrame.start();
    } else if (m_pacingMode == "silent") divisor = hz >= 80 ? 3 : 2;
    else if (m_pacingMode == "whisper" && hz >= 80) divisor = 2;
    if (frameIndex % divisor == 0) {
        QMutexLocker lk(&m_mutex);
        m_state.targetHz = hz / divisor;
        update();
    }
}

void LullCanvasItem::setCatalogFromJson(const QByteArray &json) {
    const QJsonArray arr = QJsonDocument::fromJson(json).array();
    const QString cacheBase = qEnvironmentVariableIsSet("XDG_CACHE_HOME")
        ? qEnvironmentVariable("XDG_CACHE_HOME")
        : (QDir::homePath() + QStringLiteral("/.cache"));
    const QString thumbDir = cacheBase + QStringLiteral("/lull/thumbs/");

    struct Item {
        int rank;
        QString name;
        QVariantMap map;
    };
    std::vector<Item> items;
    items.reserve(arr.size());

    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        const QString id = o.value(QStringLiteral("id")).toString();
        const QString name = o.value(QStringLiteral("name")).toString();
        const QString rawSub = o.value(QStringLiteral("subtitle")).toString();
        const QString thumbPath = thumbDir + id + QStringLiteral(".png");
        QVariantMap m = o.toVariantMap();
        m.insert(QStringLiteral("id"), id);
        m.insert(QStringLiteral("name"), name);
        m.insert(QStringLiteral("subtitle"), sensorySubtitle(id, rawSub));
        m.insert(QStringLiteral("clockZone"), o.value(QStringLiteral("clock_zone")).toString());
        m.insert(QStringLiteral("soundLabel"), o.value(QStringLiteral("sound_label")).toString());
        m.insert(QStringLiteral("hasPasses"), o.value(QStringLiteral("has_passes")).toBool());
        m.insert(QStringLiteral("thumbUrl"),
                 QFileInfo::exists(thumbPath) ? QUrl::fromLocalFile(thumbPath).toString() : QString());
        items.push_back({curatedRank(id), name, m});
    }

    std::sort(items.begin(), items.end(), [](const Item &a, const Item &b) {
        if (a.rank != b.rank) return a.rank < b.rank;
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });

    QVariantList out;
    out.reserve(static_cast<int>(items.size()));
    for (const Item &it : items) out.append(it.map);
    m_catalog = out;
    emit catalogChanged();
}

void LullCanvasItem::updateStatusFromJson(const QByteArray &json, double worldFps) {
    m_status = QJsonDocument::fromJson(json).object().toVariantMap();
    m_worldFps = worldFps;
    emit statusChanged();
}

LullCanvasItem::SyncPayload LullCanvasItem::takeSyncPayload() {
    QMutexLocker lk(&m_mutex);
    SyncPayload out;
    out.state = m_state;
    out.params.swap(m_pendingParams);
    out.favorites.swap(m_pendingFavs);
    out.resetWorldParams = m_pendingResetParams;
    out.freshSeed = m_pendingFreshSeed;
    out.reloadShaders = m_pendingReloadShaders;
    out.clickHz = m_pendingClickHz;
    out.chime = m_pendingChime;

    m_state.hasTouch = false;
    m_pendingResetParams = false;
    m_pendingFreshSeed = false;
    m_pendingReloadShaders = false;
    m_pendingClickHz = 0.0f;
    m_pendingChime = false;
    return out;
}
