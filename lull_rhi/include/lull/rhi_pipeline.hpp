#pragma once

#include "lull/rhi_shader_cache.hpp"
#include "lull/simulation_clock.hpp"
#include "lull/types.hpp"
#include "lull/world_catalog.hpp"

#include <QSize>
#include <QString>
#include <rhi/qrhi.h>

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace lull {

class RhiPipeline {
public:
    RhiPipeline(const QString &worldsDir, const QString &rhiShadersDir, const QString &cacheDir);
    ~RhiPipeline();

    RhiPipeline(const RhiPipeline &) = delete;
    RhiPipeline &operator=(const RhiPipeline &) = delete;

    bool initialize(QRhi *rhi, QRhiRenderTarget *outputTarget);
    void releaseResources();
    bool isInitialized() const { return m_initialized; }

    WorldCatalog &catalog() { return m_catalog; }
    const WorldCatalog &catalog() const { return m_catalog; }
    bool reloadCatalog();

    bool selectWorld(const std::string &worldId, bool instant = false);
    const WorldManifest *activeWorld() const;
    std::string activeWorldId() const;

    void setWorldParam(const std::string &name, float value);
    void resetWorldParams();
    void setWorldFavorite(const std::string &worldId, bool favorite);
    void requestFreshSeed();
    void requestReloadShaders();

    void setLook(const LookSettings &look) { m_look = look; }
    void setSceneTuning(const SceneTuning &tuning) { m_tuning = tuning; }
    void setLab(const LabSettings &lab) { m_lab = lab; }
    void setLiveExternal(const LiveExternalState &live);
    void setRenderQuality(RenderQuality quality);
    RenderQuality renderQuality() const { return m_renderQuality; }
    void setLocation(double latDeg, double lonDeg) { m_clock.setLocation(latDeg, lonDeg); }
    void setPointer(float u, float v) { m_clock.setPointer(u, v); }
    void triggerTouch(float u, float v, float strength, bool down) { m_clock.triggerTouch(u, v, strength, down); }
    void setTargetHz(double hz) { m_targetHz = hz > 10.0 ? hz : 60.0; }
    void setExitFade(float fade01) { m_exitFade = std::clamp(fade01, 0.0f, 1.0f); }

    /* Execute a full multipass + compute + bloom + composite frame into outputTarget. */
    void renderFrame(QRhiCommandBuffer *cb,
                     QRhiRenderTarget *outputTarget,
                     const QSize &pixelSize,
                     double dtSec,
                     const AudioSnapshot &audio);

    TelemetrySnapshot telemetry() const;
    AudioEnvState audioEnvironment() const;

private:
    struct PingPongTarget {
        int width = 0;
        int height = 0;
        int readIdx = 0;
        std::unique_ptr<QRhiTexture> tex[2];
        std::unique_ptr<QRhiTextureRenderTarget> rt[2];
        std::unique_ptr<QRhiRenderPassDescriptor> rpDesc[2];
    };

    struct PassRuntime {
        PassSpec spec;
        QShader shader;
        PreprocessedShader meta;
        std::unique_ptr<QRhiGraphicsPipeline> gfxPipe;
        std::unique_ptr<QRhiComputePipeline> compPipe;
        std::array<std::unique_ptr<QRhiShaderResourceBindings>, 16> srbs;
    };

    struct WorldGpuState {
        std::string worldId;
        QShader mainShader;
        std::unique_ptr<QRhiGraphicsPipeline> mainPipe;
        std::array<std::unique_ptr<QRhiShaderResourceBindings>, 16> mainSrbs;

        QShader initComputeShader;
        std::unique_ptr<QRhiComputePipeline> initComputePipe;
        std::unique_ptr<QRhiShaderResourceBindings> initComputeSrb;

        std::vector<PassRuntime> passes;
        std::unique_ptr<QRhiBuffer> agentSsbo;
        int effectiveAgentCount = 0;
        bool needsInit = true;

        std::unique_ptr<QRhiTexture> plateAlbedo;
        std::unique_ptr<QRhiTexture> plateNormal;
        std::unique_ptr<QRhiTexture> plateDepth;
        std::unique_ptr<QRhiTexture> plateEmissive;
        bool platesUploaded = false;
    };

    bool loadCoreShaders();
    bool createStaticResources(QRhiResourceUpdateBatch *u);
    void ensureViewportTargets(const QSize &pixelSize, QRhiResourceUpdateBatch *u);
    void ensureWorldSimTargets(const WorldManifest &w, QRhiResourceUpdateBatch *u);
    bool buildWorldGpu(const WorldManifest &w, QRhiResourceUpdateBatch *u);
    void destroyWorldGpu();
    void updateAlbumArtIfNeeded(QRhiResourceUpdateBatch *u);
    int currentSimReadMask() const;
    QRhiShaderResourceBindings *getOrCreateMainSrb(WorldGpuState &gpu, int mask);
    QRhiShaderResourceBindings *getOrCreatePassSrb(WorldGpuState &gpu, size_t passIdx, int mask);
    void invalidateWorldSrbs(WorldGpuState &gpu);
    void buildWorldPipelines(WorldGpuState &gpu);
    void rebuildCompositeBindings(QRhiRenderTarget *outputTarget);
    void updateLumaFromReadback();
    void adaptDynamicScale(double frameMs);
    float computeEffectiveScale(int vw, int vh) const;

    std::unique_ptr<QRhiTexture> loadPlateTexture(const std::string &path,
                                                  bool srgb,
                                                  QRhiResourceUpdateBatch *u);

    QString m_worldsDir;
    QString m_rhiShadersDir;
    QString m_cacheDir;
    std::string m_commonPrelude;

    WorldCatalog m_catalog;
    RhiShaderCache m_shaderCache;
    SimulationClock m_clock;

    QRhi *m_rhi = nullptr;
    bool m_initialized = false;
    bool m_hasCompute = false;
    GpuTier m_gpuTier = GpuTier::Discrete;
    QString m_backendName;
    QString m_gpuName;
    QString m_lastError;

    int m_activeWorldIdx = -1;
    std::string m_pendingWorldId;
    bool m_pendingInstant = true;
    bool m_pendingReload = false;
    bool m_pendingFreshSeed = false;

    LookSettings m_look;
    SceneTuning m_tuning;
    LabSettings m_lab;
    LiveExternalState m_live;

    double m_targetHz = 60.0;
    RenderQuality m_renderQuality = RenderQuality::Auto;
    float m_dynamicScale = 1.0f;
    float m_effectiveScale = 1.0f;
    float m_frameMsEma = 16.6f;
    float m_exitFade = 0.0f;
    float m_renderCpuMsEma = 1.0f;
    int m_adaptCooldown = 0;
    float m_crossfade = 0.0f;
    bool m_capturePrevPending = false;
    bool m_needsStaticUpload = true;
    bool m_kawaseUbosDirty = true;
    float m_cachedBloomThreshold = -1.0f;
    bool m_fftHadData = true;
    QByteArray m_fftUploadBuf;

    QSize m_viewportSize;
    QSize m_sceneSize;

    // Shaders
    QShader m_vertFullscreen;
    QShader m_vertFullscreenFlipY;
    QShader m_fragKawaseDown;
    QShader m_fragKawaseUp;
    QShader m_fragComposite;
    QShader m_fragCopy;

    // Samplers & fallback textures
    std::unique_ptr<QRhiSampler> m_samplerLinearClamp;
    std::unique_ptr<QRhiSampler> m_samplerNearestRepeat;
    std::unique_ptr<QRhiSampler> m_samplerLinearMipClamp;
    std::unique_ptr<QRhiTexture> m_blackTex;
    std::unique_ptr<QRhiTexture> m_blueNoiseTex;
    std::unique_ptr<QRhiTexture> m_fftTex;
    std::unique_ptr<QRhiTexture> m_albumArtTex;
    int64_t m_uploadedArtRev = -1;
    std::string m_uploadedArtPath;
    bool m_hasAlbumArt = false;

    // Uniform buffers (dynamic per-pass UBO pool so multi-pass iterations never stomp each other)
    static constexpr int kMaxGlobalsUbos = 16;
    std::array<std::unique_ptr<QRhiBuffer>, kMaxGlobalsUbos> m_globalsUbos;
    std::unique_ptr<QRhiBuffer> m_compositeUbo;
    std::array<std::unique_ptr<QRhiBuffer>, kBloomLevels * 2 + 2> m_kawaseUbos;

    // Ping-pong sim slots
    std::array<PingPongTarget, kMaxPasses> m_sim;

    // HDR + Prev + Bloom pyramid
    std::unique_ptr<QRhiTexture> m_hdrTex;
    std::unique_ptr<QRhiTextureRenderTarget> m_hdrRt;
    std::unique_ptr<QRhiRenderPassDescriptor> m_hdrRpDesc;

    std::unique_ptr<QRhiTexture> m_prevTex;
    std::unique_ptr<QRhiTextureRenderTarget> m_prevRt;
    std::unique_ptr<QRhiRenderPassDescriptor> m_prevRpDesc;

    std::unique_ptr<QRhiTexture> m_prevBlurTex;
    std::unique_ptr<QRhiTextureRenderTarget> m_prevBlurRt;
    std::unique_ptr<QRhiRenderPassDescriptor> m_prevBlurRpDesc;

    std::array<QSize, kBloomLevels> m_bloomSizes{};
    std::array<std::unique_ptr<QRhiTexture>, kBloomLevels> m_bloomTex;
    std::array<std::unique_ptr<QRhiTextureRenderTarget>, kBloomLevels> m_bloomRt;
    std::array<std::unique_ptr<QRhiRenderPassDescriptor>, kBloomLevels> m_bloomRpDesc;

    // Tiny 8x8 target for zero-stall async QRhiReadbackResult luma sampling
    std::unique_ptr<QRhiTexture> m_lumaTex;
    std::unique_ptr<QRhiTextureRenderTarget> m_lumaRt;
    std::unique_ptr<QRhiRenderPassDescriptor> m_lumaRpDesc;
    std::unique_ptr<QRhiGraphicsPipeline> m_lumaCopyPipe;
    std::unique_ptr<QRhiShaderResourceBindings> m_lumaCopySrb;
    QRhiReadbackResult m_lumaReadback;
    bool m_lumaReadbackPending = false;
    int m_lumaFrameCounter = 0;
    float m_mediaLumaBl = 0.15f;
    float m_mediaLumaBr = 0.15f;
    float m_lumaTopLeft = 0.15f;
    float m_lumaTopRight = 0.15f;
    float m_lumaTopCenter = 0.15f;

    // Post-FX pipelines & SRBs
    std::unique_ptr<QRhiGraphicsPipeline> m_kawaseDownPipe;
    std::unique_ptr<QRhiGraphicsPipeline> m_kawaseUpPipe;
    std::unique_ptr<QRhiGraphicsPipeline> m_copyPipe;
    std::array<std::unique_ptr<QRhiShaderResourceBindings>, kBloomLevels> m_kawaseDownSrbs;
    std::array<std::unique_ptr<QRhiShaderResourceBindings>, kBloomLevels> m_kawaseUpSrbs;
    std::unique_ptr<QRhiShaderResourceBindings> m_prevCopySrb;
    std::unique_ptr<QRhiShaderResourceBindings> m_prevBlurSrb;

    std::unique_ptr<QRhiGraphicsPipeline> m_compositePipe;
    std::unique_ptr<QRhiShaderResourceBindings> m_compositeSrb;
    QRhiRenderPassDescriptor *m_compositeBoundRpDesc = nullptr;

    std::unique_ptr<WorldGpuState> m_worldGpu;

    // Cached audio status for telemetry
    bool m_lastAudioActive = false;
    bool m_lastAudioDucked = false;
    std::string m_lastAudioSource = "off";
    float m_lastAudioEnergy = 0.0f;
};

} // namespace lull
