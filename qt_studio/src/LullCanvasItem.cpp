#include "LullCanvasItem.h"
#include "StudioMetadata.h"

#include "lull/audio_engine.hpp"
#include "lull/rhi_pipeline.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutexLocker>
#include <QPointer>
#include <QQuickWindow>
#include <QScreen>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>

namespace {

std::atomic<int> g_studioMediaPlaying{-1};
std::atomic<int> g_studioArtRevision{0};
std::atomic<uint32_t> g_studioAccentRgb{0xFFB7B5ACu};

QString cacheBaseDir() {
    if (qEnvironmentVariableIsSet("XDG_CACHE_HOME")) {
        return qEnvironmentVariable("XDG_CACHE_HOME") + QStringLiteral("/lull");
    }
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
    return base.isEmpty() ? (QDir::homePath() + QStringLiteral("/.cache/lull")) : (base + QStringLiteral("/lull"));
}

QVariantList buildCatalogVariant(const lull::WorldCatalog &catalog, bool hasCompute) {
    const QString thumbDir = cacheBaseDir() + QStringLiteral("/thumbs/");
    StudioMetadata &meta = StudioMetadata::instance();
    meta.ensureLoaded();

    // Map sound preset id -> human label from StudioMetadata sound groups
    QHash<QString, QString> soundLabels;
    for (const QVariant &gv : meta.soundGroups()) {
        for (const QVariant &iv : gv.toMap().value(QStringLiteral("items")).toList()) {
            const QVariantMap im = iv.toMap();
            soundLabels.insert(im.value(QStringLiteral("id")).toString(),
                               im.value(QStringLiteral("label")).toString());
        }
    }

    struct Item {
        int rank;
        QString name;
        QVariantMap map;
    };
    std::vector<Item> items;
    items.reserve(catalog.worlds().size());

    for (const auto &w : catalog.worlds()) {
        if (w.hidden) continue;
        const QString id = QString::fromStdString(w.id);
        const QString name = QString::fromStdString(w.name);
        const QString rawSub = QString::fromStdString(w.subtitle);
        const QString soundId = QString::fromStdString(w.soundPreset);
        const QString soundLabel = soundLabels.value(soundId, soundId);
        const QString localThumb = QString::fromStdString(w.dirPath) + QStringLiteral("/thumb.png");
        const QString thumbPath = QFileInfo::exists(localThumb) ? localThumb : (thumbDir + id + QStringLiteral(".png"));

        QVariantList paramsList;
        for (const auto &p : w.params) {
            QVariantMap pm;
            pm.insert(QStringLiteral("name"), QString::fromStdString(p.name));
            pm.insert(QStringLiteral("label"), QString::fromStdString(p.label));
            pm.insert(QStringLiteral("min"), p.minVal);
            pm.insert(QStringLiteral("max"), p.maxVal);
            pm.insert(QStringLiteral("default"), p.defaultVal);
            pm.insert(QStringLiteral("value"), p.value);
            paramsList.append(pm);
        }

        const bool supported = !w.usesCompute() || hasCompute;
        QVariantMap m;
        m.insert(QStringLiteral("id"), id);
        m.insert(QStringLiteral("name"), name);
        m.insert(QStringLiteral("subtitle"), meta.sensorySubtitle(id, rawSub));
        m.insert(QStringLiteral("category"), QString::fromStdString(w.category));
        m.insert(QStringLiteral("tags"), QString::fromStdString(w.tags));
        m.insert(QStringLiteral("sound"), soundId);
        m.insert(QStringLiteral("sound_label"), soundLabel);
        m.insert(QStringLiteral("soundLabel"), soundLabel);
        m.insert(QStringLiteral("clock_zone"), QString::fromStdString(w.clockZoneStr));
        m.insert(QStringLiteral("clockZone"), QString::fromStdString(w.clockZoneStr));
        m.insert(QStringLiteral("has_passes"), !w.passes.empty());
        m.insert(QStringLiteral("hasPasses"), !w.passes.empty());
        m.insert(QStringLiteral("uses_compute"), w.usesCompute());
        m.insert(QStringLiteral("supported"), supported);
        m.insert(QStringLiteral("favorite"), w.favorite);
        m.insert(QStringLiteral("isCustom"), w.isCustom);
        m.insert(QStringLiteral("params"), paramsList);
        m.insert(QStringLiteral("thumbUrl"),
                 QFileInfo::exists(thumbPath) ? QUrl::fromLocalFile(thumbPath).toString() : QString());
        items.push_back({meta.curatedRank(id), name, m});
    }

    std::sort(items.begin(), items.end(), [](const Item &a, const Item &b) {
        if (a.rank != b.rank) return a.rank < b.rank;
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });

    QVariantList out;
    out.reserve(static_cast<int>(items.size()));
    for (const Item &it : items) out.append(it.map);
    return out;
}

QVariantMap telemetryToVariant(const lull::TelemetrySnapshot &t) {
    QVariantMap m;
    m.insert(QStringLiteral("gl_ready"), t.rhiReady);
    m.insert(QStringLiteral("rhi_ready"), t.rhiReady);
    m.insert(QStringLiteral("rhi_backend"), QString::fromStdString(t.backendName));
    m.insert(QStringLiteral("gpu_name"), QString::fromStdString(t.gpuName));
    m.insert(QStringLiteral("gl_version"),
             QStringLiteral("%1 (%2)").arg(QString::fromStdString(t.backendName), QString::fromStdString(t.gpuName)));
    m.insert(QStringLiteral("gpu_ms"), t.frameMs);
    m.insert(QStringLiteral("gpu_tier"), QString::fromStdString(t.gpuTier));
    m.insert(QStringLiteral("has_compute"), t.hasCompute);
    m.insert(QStringLiteral("last_error"), QString::fromStdString(t.lastError));
    m.insert(QStringLiteral("world_id"), QString::fromStdString(t.worldId));
    m.insert(QStringLiteral("world_name"), QString::fromStdString(t.worldName));
    m.insert(QStringLiteral("dynamic_scale"), t.dynamicScale);
    m.insert(QStringLiteral("frame_ms"), t.frameMs);
    m.insert(QStringLiteral("fps"), t.fps);
    m.insert(QStringLiteral("media_luma_bl"), t.mediaLumaBl);
    m.insert(QStringLiteral("media_luma_br"), t.mediaLumaBr);
    m.insert(QStringLiteral("luma_tl"), t.lumaTopLeft);
    m.insert(QStringLiteral("luma_tr"), t.lumaTopRight);
    m.insert(QStringLiteral("luma_tc"), t.lumaTopCenter);
    m.insert(QStringLiteral("scene_w"), t.sceneWidth);
    m.insert(QStringLiteral("scene_h"), t.sceneHeight);
    m.insert(QStringLiteral("viewport_w"), t.viewportWidth);
    m.insert(QStringLiteral("viewport_h"), t.viewportHeight);
    m.insert(QStringLiteral("audio_active"), t.audioActive);
    m.insert(QStringLiteral("audio_ducked"), t.audioDucked);
    m.insert(QStringLiteral("audio_source"), QString::fromStdString(t.audioSource));
    m.insert(QStringLiteral("audio_energy"), t.audioEnergy);
    m.insert(QStringLiteral("gpu_temp_c"), t.gpuTempC);
    m.insert(QStringLiteral("gpu_power_w"), t.gpuPowerW);
    m.insert(QStringLiteral("pass_count"), t.passCount);
    return m;
}

class LullRhiRenderer : public QQuickRhiItemRenderer {
public:
    LullRhiRenderer(const QString &worldsDir, const QString &rhiShadersDir, bool enableAudio)
        : m_cacheDir(cacheBaseDir()),
          m_pipeline(worldsDir, rhiShadersDir, m_cacheDir),
          m_audio(enableAudio) {}

    ~LullRhiRenderer() override {
        m_pipeline.releaseResources();
    }

    void initialize(QRhiCommandBuffer *cb) override {
        (void)cb;
        QRhi *r = rhi();
        if (!r) return;
        if (!m_pipeline.isInitialized() || m_rhi != r) {
            m_rhi = r;
            m_pipeline.initialize(r, renderTarget());
            m_catalogSent = false;
        }
    }

    void synchronize(QQuickRhiItem *item) override {
        auto *canvas = static_cast<LullCanvasItem *>(item);
        m_canvas = canvas;
        m_payload = canvas->takeSyncPayload();

        const auto &st = m_payload.state;
        if (m_payload.reloadCatalog) {
            m_pipeline.reloadCatalog();
            m_catalogSent = false;
            if (!m_payload.reloadSelectWorld.isEmpty()) {
                m_curWorldId = m_payload.reloadSelectWorld.toStdString();
                m_pipeline.selectWorld(m_curWorldId, true);
            }
        }
        const std::string wantWorld = st.worldId.toStdString();
        bool worldSwitched = false;
        if (!wantWorld.empty() && wantWorld != m_curWorldId) {
            m_curWorldId = wantWorld;
            m_pipeline.selectWorld(m_curWorldId, st.instantSwitch);
            worldSwitched = true;
        }

        for (const auto &fav : m_payload.favorites) {
            m_pipeline.setWorldFavorite(fav.worldId.toStdString(), fav.favorite);
        }
        if (m_payload.resetWorldParams) m_pipeline.resetWorldParams();
        for (const auto &p : m_payload.params) {
            m_pipeline.setWorldParam(p.name.toStdString(), p.value);
        }
        if (m_payload.freshSeed) m_pipeline.requestFreshSeed();
        if (m_payload.reloadShaders) m_pipeline.requestReloadShaders();

        if (m_payload.audioDirty || worldSwitched) {
            lull::AudioSettings as;
            as.enabled = st.soundEnabled;
            as.preset = st.soundPreset.toStdString();
            as.autoFollow = (st.soundPreset.isEmpty() || st.soundPreset == QStringLiteral("auto"));
            as.volume = st.soundVolume;
            as.layer2 = st.soundLayer2.toStdString();
            as.layer2Volume = st.soundLayer2Volume;
            as.captureReactive = st.audioReactive;
            const auto *w = m_pipeline.activeWorld();
            m_audio.configure(as, w ? w->soundPreset : std::string("window_rain"));
        }

        if (m_payload.lookDirty) {
            lull::LookSettings ls;
            ls.showClock = st.showClock;
            ls.clockMode = lull::clockModeFromString(st.clockMode.toStdString());
            ls.clockStyle = st.clockStyle.toStdString();
            ls.clockPos = st.clockPos.toStdString();
            ls.clock24h = st.clock24h;
            ls.clockSubtle = st.clockSubtle;
            ls.amberMode = lull::amberModeFromString(st.amberMode.toStdString());
            ls.vinylMood = st.vinylMood;
            ls.roomLightAuto = st.roomLightAuto;
            ls.zenMode = st.zenMode;
            m_pipeline.setLook(ls);
        }

        if (m_payload.tuningDirty) {
            lull::SceneTuning ts;
            ts.speed = st.speed;
            ts.bloomMul = st.bloom;
            ts.audioGain = st.audioGain;
            ts.touchCanvas = st.touchCanvas;
            ts.terrariumMemory = st.terrariumMemory;
            ts.weatherEnabled = st.weatherEnabled;
            if (st.timeOfDay == QStringLiteral("morning")) { ts.sunOverride = true; ts.sunVal = 0.22f; }
            else if (st.timeOfDay == QStringLiteral("day")) { ts.sunOverride = true; ts.sunVal = 0.72f; }
            else if (st.timeOfDay == QStringLiteral("sunset")) { ts.sunOverride = true; ts.sunVal = 0.03f; }
            else if (st.timeOfDay == QStringLiteral("night")) { ts.sunOverride = true; ts.sunVal = -0.55f; }
            m_pipeline.setSceneTuning(ts);
            m_pipeline.setLocation(st.lat, st.lon);
        }
        const QString effQuality = (st.forceNative && st.renderQuality == QStringLiteral("ultra"))
                                       ? QStringLiteral("native")
                                       : st.renderQuality;
        m_pipeline.setRenderQuality(lull::renderQualityFromString(effQuality.toStdString()));

        if (m_payload.liveDirty) {
            m_live = m_payload.live;
            m_hasDirectLive = true;
        }

        if (m_payload.labDirty) {
            lull::LabSettings lab;
            lab.profilePasses = st.labProfilePasses;
            lab.splitAb = st.labSplitAb;
            lab.splitX = st.labSplitX;
            m_pipeline.setLab(lab);
        }

        m_pipeline.setPointer(st.pointerU, st.pointerV);
        if (st.hasTouch) {
            m_pipeline.triggerTouch(st.touchU, st.touchV, st.touchStrength, st.touchDown);
            if (st.touchDown && st.touchStrength >= 0.8f) {
                m_audio.triggerTouchSound(st.touchU, st.touchV);
            }
        }
        if (m_payload.clickHz > 0.0f) m_audio.triggerClick(m_payload.clickHz);
        if (m_payload.chime) m_audio.triggerChime();
        m_pipeline.setTargetHz(st.targetHz);
    }

    void render(QRhiCommandBuffer *cb) override {
        if (!m_pipeline.isInitialized()) return;

        const auto now = std::chrono::steady_clock::now();
        double dt = 1.0 / 60.0;
        if (m_drawCount > 0) {
            const double elapsed = std::chrono::duration<double>(now - m_lastRender).count();
            dt = std::clamp(elapsed, 0.001, 0.06);
            m_worldFpsEma = m_worldFpsEma > 0.0 ? 1.0 / (0.90 / m_worldFpsEma + 0.10 * elapsed)
                                                : 1.0 / elapsed;
        }
        m_lastRender = now;

        if (!m_hasDirectLive) {
            pollLiveExternal(now);
        }

        const int studioPlaying = LullCanvasItem::studioMediaPlaying();
        if (studioPlaying >= 0) {
            m_live.mediaPlaying = (studioPlaying > 0);
            m_live.mediaActive = m_live.mediaPlaying;
            LullCanvasItem::studioMediaAccent(m_live.mediaAccent);
        }
        m_live.mediaArtRevision = LullCanvasItem::studioArtRevision();
        m_audio.setExternalDuck(m_live.mediaPlaying);
        m_pipeline.setLiveExternal(m_live);

        const QSize sz = colorTexture() ? colorTexture()->pixelSize() : QSize(1280, 720);
        const lull::AudioSnapshot audioSnap = m_audio.snapshot();
        m_pipeline.renderFrame(cb, renderTarget(), sz, dt, audioSnap);
        m_audio.setEnvironment(m_pipeline.audioEnvironment());
        ++m_drawCount;

        if (!m_catalogSent && m_canvas) {
            m_catalogSent = true;
            const auto tel = m_pipeline.telemetry();
            const QVariantList cat = buildCatalogVariant(m_pipeline.catalog(), tel.hasCompute);
            const QVariantMap stMap = telemetryToVariant(tel);
            QPointer<LullCanvasItem> target = m_canvas;
            QMetaObject::invokeMethod(
                m_canvas,
                [target, cat, stMap]() {
                    if (!target) return;
                    target->setCatalogFromVariant(cat);
                    target->updateTelemetry(stMap, 60.0);
                },
                Qt::QueuedConnection);
        }

        const double sinceTel = std::chrono::duration<double>(now - m_lastTelemetry).count();
        if (sinceTel >= 0.35 && m_canvas) {
            m_lastTelemetry = now;
            const QVariantMap stMap = telemetryToVariant(m_pipeline.telemetry());
            const double wfps = m_worldFpsEma;
            QPointer<LullCanvasItem> target = m_canvas;
            QMetaObject::invokeMethod(
                m_canvas,
                [target, stMap, wfps]() {
                    if (target) target->updateTelemetry(stMap, wfps);
                },
                Qt::QueuedConnection);
        }
    }

private:
    void pollLiveExternal(std::chrono::steady_clock::time_point now) {
        const double since = std::chrono::duration<double>(now - m_lastLivePoll).count();
        if (m_lastLivePoll.time_since_epoch().count() != 0 && since < 1.0) return;
        m_lastLivePoll = now;

        const QString path = m_cacheDir + QStringLiteral("/live_state.json");
        QFileInfo fi(path);
        if (!fi.exists()) return;
        const qint64 mtime = fi.lastModified().toMSecsSinceEpoch();
        if (mtime == m_liveMtime) return;
        m_liveMtime = mtime;

        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) return;
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        if (o.isEmpty()) return;

        m_live.weatherValid = o.value(QStringLiteral("weather_valid")).toBool();
        m_live.weatherTempC = static_cast<float>(o.value(QStringLiteral("weather_temp_c")).toDouble(20.0));
        m_live.weatherWindKmh = static_cast<float>(o.value(QStringLiteral("weather_wind_kmh")).toDouble(0.0));
        m_live.weatherPrecip = static_cast<float>(o.value(QStringLiteral("weather_precip")).toDouble(0.0));
        const QString wk = o.value(QStringLiteral("weather_kind")).toString();
        m_live.weatherKind = (wk == QStringLiteral("rain")) ? 2 : (wk == QStringLiteral("snow") ? 3 : (wk == QStringLiteral("clouds") ? 1 : 0));

        m_live.cosmosValid = o.value(QStringLiteral("cosmos_valid")).toBool();
        m_live.kpNorm = static_cast<float>(o.value(QStringLiteral("kp_norm")).toDouble(0.0));
        m_live.solarBz = static_cast<float>(o.value(QStringLiteral("solar_bz")).toDouble(0.0));
        m_live.issProx = static_cast<float>(o.value(QStringLiteral("iss_prox")).toDouble(0.0));
        m_live.meteorPeak = static_cast<float>(o.value(QStringLiteral("meteor_peak")).toDouble(0.0));

        m_live.gpuTempC = static_cast<float>(o.value(QStringLiteral("gpu_temp_c")).toDouble(0.0));
        m_live.gpuPowerW = static_cast<float>(o.value(QStringLiteral("gpu_power_w")).toDouble(0.0));

        if (LullCanvasItem::studioMediaPlaying() < 0) {
            m_live.mediaActive = o.value(QStringLiteral("media_active")).toBool();
            m_live.mediaPlaying = o.value(QStringLiteral("media_playing")).toBool();
            m_live.mediaProgress = static_cast<float>(o.value(QStringLiteral("media_progress")).toDouble(0.0));
            m_live.mediaAccent[0] = static_cast<float>(o.value(QStringLiteral("media_accent_r")).toDouble(0.0));
            m_live.mediaAccent[1] = static_cast<float>(o.value(QStringLiteral("media_accent_g")).toDouble(0.0));
            m_live.mediaAccent[2] = static_cast<float>(o.value(QStringLiteral("media_accent_b")).toDouble(0.0));
            m_live.mediaArtPath = o.value(QStringLiteral("media_art_path")).toString().toStdString();
        }
    }

    QString m_cacheDir;
    lull::RhiPipeline m_pipeline;
    lull::AudioEngine m_audio;
    QRhi *m_rhi = nullptr;
    QPointer<LullCanvasItem> m_canvas;
    LullCanvasItem::SyncPayload m_payload;
    lull::LiveExternalState m_live;
    std::string m_curWorldId;
    bool m_catalogSent = false;
    bool m_hasDirectLive = false;
    qint64 m_liveMtime = -1;
    std::chrono::steady_clock::time_point m_lastRender{};
    std::chrono::steady_clock::time_point m_lastTelemetry{};
    std::chrono::steady_clock::time_point m_lastLivePoll{};
    double m_worldFpsEma = 0.0;
    qint64 m_drawCount = 0;
};

} // namespace

void LullCanvasItem::setStudioMediaPlaying(int state) {
    g_studioMediaPlaying.store(state, std::memory_order_relaxed);
}

void LullCanvasItem::setStudioArtRevision(int rev) {
    g_studioArtRevision.store(rev, std::memory_order_relaxed);
}

void LullCanvasItem::setStudioMediaAccent(const QColor &accent) {
    if (accent.isValid()) {
        g_studioAccentRgb.store(accent.rgb(), std::memory_order_relaxed);
    }
}

int LullCanvasItem::studioMediaPlaying() {
    return g_studioMediaPlaying.load(std::memory_order_relaxed);
}

int LullCanvasItem::studioArtRevision() {
    return g_studioArtRevision.load(std::memory_order_relaxed);
}

void LullCanvasItem::studioMediaAccent(float outRgb[3]) {
    const uint32_t rgb = g_studioAccentRgb.load(std::memory_order_relaxed);
    outRgb[0] = ((rgb >> 16) & 0xFF) / 255.0f;
    outRgb[1] = ((rgb >> 8) & 0xFF) / 255.0f;
    outRgb[2] = (rgb & 0xFF) / 255.0f;
}

LullCanvasItem::LullCanvasItem(QQuickItem *parent) : QQuickRhiItem(parent) {
    setAlphaBlending(false);
    setSmooth(false);
    setColorBufferFormat(QQuickRhiItem::TextureFormat::RGBA8);
    m_enableAudio = (std::getenv("LULL_STUDIO_NO_AUDIO") == nullptr);
    resolvePaths();
}

LullCanvasItem::~LullCanvasItem() = default;

void LullCanvasItem::resolvePaths() {
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 6; ++i) {
        if (dir.exists(QStringLiteral("worlds")) && dir.exists(QStringLiteral("lull_rhi/shaders"))) {
            m_worldsDir = dir.filePath(QStringLiteral("worlds"));
            m_rhiShadersDir = dir.filePath(QStringLiteral("lull_rhi/shaders"));
            return;
        }
        dir.cdUp();
    }
    m_worldsDir = QStringLiteral("/usr/lib/lull/worlds");
    m_rhiShadersDir = QStringLiteral("/usr/lib/lull/lull_rhi/shaders");
}

QQuickRhiItemRenderer *LullCanvasItem::createRenderer() {
    return new LullRhiRenderer(m_worldsDir, m_rhiShadersDir, m_enableAudio);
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

void LullCanvasItem::setFrameCap(int maxFps, int ecoFps, bool unfocused, bool forceNative) {
    m_maxFps = qBound(10, maxFps, 240);
    m_ecoFps = qBound(5, ecoFps, 60);
    m_unfocused = unfocused;
    if (m_forceNative != forceNative) {
        m_forceNative = forceNative;
        QMutexLocker lk(&m_mutex);
        m_state.forceNative = forceNative;
        m_tuningDirty = true;
    }
}

void LullCanvasItem::setPaused(bool p) {
    {
        QMutexLocker lk(&m_mutex);
        m_state.paused = p;
    }
    if (p == m_paused) return;
    m_paused = p;
    emit pausedChanged();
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
    m_audioDirty = true;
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
    m_lookDirty = true;
    update();
}

void LullCanvasItem::applySceneTuning(float speed, float bloom, float audioGain,
                                      bool touchCanvas, bool terrariumMemory, bool weatherEnabled,
                                      double lat, double lon, const QString &renderQuality,
                                      const QString &timeOfDay) {
    QMutexLocker lk(&m_mutex);
    m_state.speed = speed;
    m_state.bloom = bloom;
    m_state.audioGain = audioGain;
    m_state.touchCanvas = touchCanvas;
    m_state.terrariumMemory = terrariumMemory;
    m_state.weatherEnabled = weatherEnabled;
    m_state.lat = lat;
    m_state.lon = lon;
    m_state.renderQuality = renderQuality;
    m_state.timeOfDay = timeOfDay;
    m_tuningDirty = true;
    update();
}

void LullCanvasItem::applyLiveTelemetry(const lull::LiveExternalState &live) {
    QMutexLocker lk(&m_mutex);
    m_liveState = live;
    m_liveDirty = true;
}

void LullCanvasItem::applyLab(bool profilePasses, bool splitAb, float splitX) {
    QMutexLocker lk(&m_mutex);
    m_state.labProfilePasses = profilePasses;
    m_state.labSplitAb = splitAb;
    m_state.labSplitX = splitX;
    m_labDirty = true;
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

void LullCanvasItem::queueReloadCatalog(const QString &selectAfter) {
    QMutexLocker lk(&m_mutex);
    m_pendingReloadCatalog = true;
    m_pendingReloadSelectWorld = selectAfter;
    if (!selectAfter.isEmpty()) {
        m_state.worldId = selectAfter;
        m_state.instantSwitch = true;
    }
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
    if (m_status.value(QStringLiteral("gpu_tier")).toString() == QStringLiteral("software")) {
        divisor = qMax(1, qRound(hz / 23.0));
        if (frameIndex % divisor || (m_softwareFrame.isValid() && m_softwareFrame.elapsed() < 38)) return;
        m_softwareFrame.start();
    } else if (m_pacingMode == QStringLiteral("silent")) divisor = hz >= 80 ? 3 : 2;
    else if (m_pacingMode == QStringLiteral("whisper") && hz >= 80) divisor = 2;

    if (m_status.value(QStringLiteral("gpu_tier")).toString() != QStringLiteral("software")) {
        int capFps = m_maxFps;
        if (m_unfocused) {
            capFps = qMin(m_ecoFps, 15);
        } else if (m_pacingMode == QStringLiteral("silent")) {
            capFps = m_ecoFps;
        }
        const int minDivisor = qMax(1, (hz + qMax(1, capFps) - 1) / qMax(1, capFps));
        divisor = qMax(divisor, minDivisor);
    }

    if (frameIndex % divisor == 0) {
        QMutexLocker lk(&m_mutex);
        m_state.targetHz = qMax(1, hz / divisor);
        update();
    }
}

void LullCanvasItem::setCatalogFromVariant(const QVariantList &catalog) {
    m_catalog = catalog;
    emit catalogChanged();
}

void LullCanvasItem::updateTelemetry(const QVariantMap &status, double worldFps) {
    m_status = status;
    m_worldFps = worldFps;
    emit statusChanged();
}

LullCanvasItem::SyncPayload LullCanvasItem::takeSyncPayload() {
    QMutexLocker lk(&m_mutex);
    SyncPayload out;
    out.state = m_state;
    out.params.swap(m_pendingParams);
    out.favorites.swap(m_pendingFavs);
    out.live = m_liveState;
    out.liveDirty = m_liveDirty;
    out.audioDirty = m_audioDirty;
    out.lookDirty = m_lookDirty;
    out.tuningDirty = m_tuningDirty;
    out.labDirty = m_labDirty;
    out.resetWorldParams = m_pendingResetParams;
    out.freshSeed = m_pendingFreshSeed;
    out.reloadShaders = m_pendingReloadShaders;
    out.reloadCatalog = m_pendingReloadCatalog;
    out.reloadSelectWorld = m_pendingReloadSelectWorld;
    out.clickHz = m_pendingClickHz;
    out.chime = m_pendingChime;

    m_liveDirty = false;
    m_audioDirty = false;
    m_lookDirty = false;
    m_tuningDirty = false;
    m_labDirty = false;
    m_state.hasTouch = false;
    m_pendingResetParams = false;
    m_pendingFreshSeed = false;
    m_pendingReloadShaders = false;
    m_pendingReloadCatalog = false;
    m_pendingReloadSelectWorld.clear();
    m_pendingClickHz = 0.0f;
    m_pendingChime = false;
    return out;
}
