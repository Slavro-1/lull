#include "lull/rhi_pipeline.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFloat16>
#include <QImage>
#include <QOpenGLContext>
#include <QStandardPaths>
#include <QSurfaceFormat>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace lull {

namespace {

// Exact sRGB uint8 -> linear IEEE-754 float16 conversion across all backends
// (Vulkan, D3D12, Metal, OpenGL) so driver sRGB quirks can never wash out colors
// and mipmaps are always generated in true linear space.
QByteArray convertRgba8SrgbToRgba16F(const QImage &rgba) {
    static const auto srgbLut = []() {
        std::array<qfloat16, 256> lut{};
        for (int i = 0; i < 256; ++i) {
            const float c = static_cast<float>(i) / 255.0f;
            const float lin = (c <= 0.04045f)
                ? (c / 12.92f)
                : std::pow((c + 0.055f) / 1.055f, 2.4f);
            lut[static_cast<size_t>(i)] = qfloat16(lin);
        }
        return lut;
    }();
    static const auto linLut = []() {
        std::array<qfloat16, 256> lut{};
        for (int i = 0; i < 256; ++i) {
            lut[static_cast<size_t>(i)] = qfloat16(static_cast<float>(i) / 255.0f);
        }
        return lut;
    }();

    const int w = rgba.width();
    const int h = rgba.height();
    QByteArray out(static_cast<qsizetype>(w) * h * 8, Qt::Uninitialized);
    auto *dst = reinterpret_cast<qfloat16 *>(out.data());
    for (int y = 0; y < h; ++y) {
        const auto *src = reinterpret_cast<const uint8_t *>(rgba.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            *dst++ = srgbLut[src[0]];
            *dst++ = srgbLut[src[1]];
            *dst++ = srgbLut[src[2]];
            *dst++ = linLut[src[3]];
            src += 4;
        }
    }
    return out;
}

QByteArray generateBlueNoise64x64() {
    // Deterministic 64x64 tileable blue-noise-like R2 low-discrepancy + interleaved gradient table
    QByteArray data(64 * 64, Qt::Uninitialized);
    auto *dst = reinterpret_cast<uint8_t *>(data.data());
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            // Interleaved gradient noise folded cleanly over 64x64 torus
            double v = std::fmod(52.9829189 * std::fmod(0.06711056 * x + 0.00583715 * y, 1.0), 1.0);
            if (v < 0.0) v += 1.0;
            dst[y * 64 + x] = static_cast<uint8_t>(std::clamp(static_cast<int>(v * 255.0 + 0.5), 0, 255));
        }
    }
    return data;
}

GpuTier classifyGpuTier(const QString &name) {
    const QString low = name.toLower();
    if (low.contains(QStringLiteral("llvmpipe")) || low.contains(QStringLiteral("softpipe")) ||
        low.contains(QStringLiteral("swrast")) || low.contains(QStringLiteral("lavapipe")) ||
        low.contains(QStringLiteral("basic render"))) {
        return GpuTier::Software;
    }
    if (low.contains(QStringLiteral("intel")) || low.contains(QStringLiteral("iris")) ||
        low.contains(QStringLiteral("uhd")) || low.contains(QStringLiteral("vega")) ||
        low.contains(QStringLiteral("apple"))) {
        return GpuTier::Integrated;
    }
    return GpuTier::Discrete;
}

const char *gpuTierName(GpuTier t) {
    switch (t) {
        case GpuTier::Discrete: return "discrete";
        case GpuTier::Integrated: return "integrated";
        case GpuTier::Software: return "software";
    }
    return "discrete";
}

const char *audioSourceName(AudioSource s) {
    switch (s) {
        case AudioSource::Off: return "off";
        case AudioSource::Ambient: return "ambient";
        case AudioSource::Monitor: return "monitor";
    }
    return "off";
}

} // namespace

RhiPipeline::RhiPipeline(const QString &worldsDir, const QString &rhiShadersDir, const QString &cacheDir)
    : m_worldsDir(worldsDir),
      m_rhiShadersDir(rhiShadersDir),
      m_cacheDir(cacheDir),
      m_shaderCache(cacheDir.isEmpty() ? QString() : (cacheDir + QStringLiteral("/qsb_v2"))) {
    if (m_cacheDir.isEmpty()) {
        const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
        m_cacheDir = base.isEmpty() ? QStringLiteral("/tmp/lull-cache") : (base + QStringLiteral("/lull"));
        m_shaderCache.setCacheDirectory(m_cacheDir + QStringLiteral("/qsb_v2"));
    }

    std::string err;
    if (!m_catalog.loadFromDirectory(m_worldsDir.toStdString(), &err)) {
        m_lastError = QString::fromStdString(err);
    }

    QFile cf(m_rhiShadersDir + QStringLiteral("/common_rhi.glsl"));
    if (cf.open(QIODevice::ReadOnly)) {
        m_commonPrelude = cf.readAll().toStdString();
    } else {
        m_lastError = QStringLiteral("Missing common_rhi.glsl in ") + m_rhiShadersDir;
    }
}

RhiPipeline::~RhiPipeline() {
    releaseResources();
}

bool RhiPipeline::reloadCatalog() {
    std::string err;
    const bool ok = m_catalog.loadFromDirectory(m_worldsDir.toStdString(), &err);
    if (!ok && !err.empty()) {
        m_lastError = QString::fromStdString(err);
    }
    return ok;
}

void RhiPipeline::releaseResources() {
    destroyWorldGpu();
    m_compositePipe.reset();
    m_compositeSrb.reset();
    m_compositeBoundRpDesc = nullptr;
    m_kawaseDownPipe.reset();
    m_kawaseUpPipe.reset();
    m_copyPipe.reset();
    m_lumaCopyPipe.reset();
    m_lumaCopySrb.reset();
    m_prevCopySrb.reset();
    m_prevBlurSrb.reset();
    for (auto &s : m_kawaseDownSrbs) s.reset();
    for (auto &s : m_kawaseUpSrbs) s.reset();

    for (auto &s : m_sim) {
        for (int i = 0; i < 2; ++i) {
            s.rpDesc[i].reset();
            s.rt[i].reset();
            s.tex[i].reset();
        }
        s.width = s.height = 0;
    }
    for (int i = 0; i < kBloomLevels; ++i) {
        m_bloomRpDesc[i].reset();
        m_bloomRt[i].reset();
        m_bloomTex[i].reset();
    }
    m_hdrRpDesc.reset();
    m_hdrRt.reset();
    m_hdrTex.reset();
    m_prevRpDesc.reset();
    m_prevRt.reset();
    m_prevTex.reset();
    m_prevBlurRpDesc.reset();
    m_prevBlurRt.reset();
    m_prevBlurTex.reset();
    m_lumaRpDesc.reset();
    m_lumaRt.reset();
    m_lumaTex.reset();

    for (auto &b : m_globalsUbos) b.reset();
    m_compositeUbo.reset();
    for (auto &b : m_kawaseUbos) b.reset();

    m_albumArtTex.reset();
    m_fftTex.reset();
    m_blueNoiseTex.reset();
    m_blackTex.reset();
    m_samplerLinearMipClamp.reset();
    m_samplerNearestRepeat.reset();
    m_samplerLinearClamp.reset();

    m_viewportSize = QSize();
    m_sceneSize = QSize();
    m_rhi = nullptr;
    m_initialized = false;
}

bool RhiPipeline::loadCoreShaders() {
    QString err;
    auto load = [&](const QString &name, QShader::Stage st, QShader &dst) -> bool {
        dst = m_shaderCache.loadStandaloneFile(m_rhiShadersDir + QLatin1Char('/') + name, st, &err, false);
        if (!dst.isValid()) {
            m_lastError = err;
            return false;
        }
        return true;
    };

    return load(QStringLiteral("fullscreen.vert"), QShader::VertexStage, m_vertFullscreen) &&
           load(QStringLiteral("fullscreen_flipy.vert"), QShader::VertexStage, m_vertFullscreenFlipY) &&
           load(QStringLiteral("kawase_down.frag"), QShader::FragmentStage, m_fragKawaseDown) &&
           load(QStringLiteral("kawase_up.frag"), QShader::FragmentStage, m_fragKawaseUp) &&
           load(QStringLiteral("composite_rhi.frag"), QShader::FragmentStage, m_fragComposite) &&
           load(QStringLiteral("copy_rhi.frag"), QShader::FragmentStage, m_fragCopy);
}

bool RhiPipeline::createStaticResources(QRhiResourceUpdateBatch *u) {
    m_samplerLinearClamp.reset(m_rhi->newSampler(
        QRhiSampler::Linear, QRhiSampler::Linear, QRhiSampler::None,
        QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge));
    m_samplerNearestRepeat.reset(m_rhi->newSampler(
        QRhiSampler::Nearest, QRhiSampler::Nearest, QRhiSampler::None,
        QRhiSampler::Repeat, QRhiSampler::Repeat));
    m_samplerLinearMipClamp.reset(m_rhi->newSampler(
        QRhiSampler::Linear, QRhiSampler::Linear, QRhiSampler::Linear,
        QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge));
    if (!m_samplerLinearClamp->create() || !m_samplerNearestRepeat->create() || !m_samplerLinearMipClamp->create()) {
        m_lastError = QStringLiteral("Failed to create QRhi samplers");
        return false;
    }

    // 1x1 black fallback texture
    m_blackTex.reset(m_rhi->newTexture(QRhiTexture::RGBA8, QSize(1, 1)));
    if (!m_blackTex->create()) return false;

    // 64x64 tileable blue noise
    m_blueNoiseTex.reset(m_rhi->newTexture(QRhiTexture::R8, QSize(64, 64)));
    if (!m_blueNoiseTex->create()) return false;

    // 64x1 R32F audio FFT
    m_fftTex.reset(m_rhi->newTexture(QRhiTexture::R32F, QSize(kAudioBands, 1)));
    if (!m_fftTex->create()) return false;
    m_fftUploadBuf.resize(static_cast<qsizetype>(kAudioBands * sizeof(float)));
    m_fftUploadBuf.fill(0);

    // Uniform buffers
    for (auto &b : m_globalsUbos) {
        b.reset(m_rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, sizeof(GlobalsUniform)));
        if (!b->create()) return false;
    }
    m_compositeUbo.reset(m_rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, sizeof(CompositeUniform)));
    if (!m_compositeUbo->create()) return false;
    for (auto &b : m_kawaseUbos) {
        b.reset(m_rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, sizeof(KawaseUniform)));
        if (!b->create()) return false;
    }

    // 8x8 async luma sample target
    m_lumaTex.reset(m_rhi->newTexture(QRhiTexture::RGBA8, QSize(8, 8), 1, QRhiTexture::RenderTarget));
    if (!m_lumaTex->create()) return false;
    m_lumaRt.reset(m_rhi->newTextureRenderTarget({m_lumaTex.get()}));
    m_lumaRpDesc.reset(m_lumaRt->newCompatibleRenderPassDescriptor());
    m_lumaRt->setRenderPassDescriptor(m_lumaRpDesc.get());
    if (!m_lumaRt->create()) return false;

    m_needsStaticUpload = true;
    m_kawaseUbosDirty = true;
    m_fftHadData = true;
    (void)u;
    return true;
}

bool RhiPipeline::initialize(QRhi *rhi, QRhiRenderTarget *outputTarget) {
    (void)outputTarget;
    if (!rhi) return false;
    if (m_initialized && m_rhi == rhi) return true;

    releaseResources();
    m_rhi = rhi;
    m_shaderCache.setActiveBackend(m_rhi->backend());
    m_backendName = QString::fromLatin1(m_rhi->backendName());
    m_gpuName = QString::fromUtf8(m_rhi->driverInfo().deviceName);
    if (m_rhi->backend() == QRhi::OpenGLES2) {
        if (auto *ctx = QOpenGLContext::currentContext()) {
            const auto fmt = ctx->format();
            m_backendName = QStringLiteral("%1.%2").arg(fmt.majorVersion()).arg(fmt.minorVersion());
        }
    }
    m_gpuTier = classifyGpuTier(m_gpuName);
    m_hasCompute = m_rhi->isFeatureSupported(QRhi::Compute);

    if (!loadCoreShaders()) return false;
    if (!createStaticResources(nullptr)) return false;

    m_initialized = true;
    m_lastError.clear();

    if (m_activeWorldIdx < 0 && !m_catalog.worlds().empty()) {
        if (!m_pendingWorldId.empty()) {
            selectWorld(m_pendingWorldId, true);
        } else {
            int idx = m_catalog.indexOf("rainroom");
            m_activeWorldIdx = (idx >= 0) ? idx : 0;
        }
    }
    return true;
}

bool RhiPipeline::selectWorld(const std::string &worldId, bool instant) {
    int idx = m_catalog.indexOf(worldId);
    if (idx < 0) return false;
    if (idx == m_activeWorldIdx && m_worldGpu) return true;

    if (!instant && m_worldGpu && m_hdrTex) {
        m_capturePrevPending = true;
        m_crossfade = 1.0f;
    } else {
        m_crossfade = 0.0f;
        m_capturePrevPending = false;
    }

    m_activeWorldIdx = idx;
    m_pendingWorldId = worldId;
    m_pendingInstant = instant;
    destroyWorldGpu();
    return true;
}

const WorldManifest *RhiPipeline::activeWorld() const {
    if (m_activeWorldIdx < 0 || m_activeWorldIdx >= static_cast<int>(m_catalog.worlds().size())) {
        return nullptr;
    }
    return &m_catalog.worlds()[static_cast<size_t>(m_activeWorldIdx)];
}

std::string RhiPipeline::activeWorldId() const {
    const auto *w = activeWorld();
    return w ? w->id : std::string();
}

void RhiPipeline::setWorldParam(const std::string &name, float value) {
    if (m_activeWorldIdx < 0 || m_activeWorldIdx >= static_cast<int>(m_catalog.worlds().size())) return;
    auto &w = m_catalog.worlds()[static_cast<size_t>(m_activeWorldIdx)];
    for (auto &p : w.params) {
        if (p.name == name) {
            p.value = std::clamp(value, p.minVal, p.maxVal);
            return;
        }
    }
}

void RhiPipeline::resetWorldParams() {
    if (m_activeWorldIdx < 0 || m_activeWorldIdx >= static_cast<int>(m_catalog.worlds().size())) return;
    auto &w = m_catalog.worlds()[static_cast<size_t>(m_activeWorldIdx)];
    for (auto &p : w.params) p.value = p.defaultVal;
}

void RhiPipeline::setWorldFavorite(const std::string &worldId, bool favorite) {
    if (auto *w = m_catalog.findById(worldId)) {
        w->favorite = favorite;
    }
}

void RhiPipeline::requestFreshSeed() {
    m_pendingFreshSeed = true;
}

void RhiPipeline::requestReloadShaders() {
    m_pendingReload = true;
}

void RhiPipeline::setLiveExternal(const LiveExternalState &live) {
    m_live = live;
}

void RhiPipeline::setRenderQuality(RenderQuality quality) {
    if (m_renderQuality == quality) return;
    m_renderQuality = quality;
    if (m_gpuTier == GpuTier::Discrete) {
        m_dynamicScale = 1.0f;
    }
}

float RhiPipeline::computeEffectiveScale(int vw, int vh) const {
    const auto *w = activeWorld();
    const float worldScale = w ? w->renderScale : 1.0f;

    float qualityMul = 1.0f;
    switch (m_renderQuality) {
        case RenderQuality::Native:
            qualityMul = 1.0f;
            break;
        case RenderQuality::Crisp:
            qualityMul = 1.25f;
            break;
        case RenderQuality::Ultra:
            qualityMul = 1.50f;
            break;
        case RenderQuality::Auto:
            if (m_gpuTier == GpuTier::Discrete) {
                // On discrete GPUs, guarantee crisp >=1080p internal quality even on 1440x810 or 720p viewports!
                if (vh > 0 && vh < 1080) {
                    qualityMul = std::clamp(1080.0f / static_cast<float>(vh), 1.0f, 1.50f);
                } else {
                    qualityMul = 1.0f;
                }
            } else {
                qualityMul = m_dynamicScale;
            }
            break;
    }

    float baseScale = (m_gpuTier == GpuTier::Discrete) ? qualityMul : (qualityMul * m_dynamicScale);
    float eff = std::clamp(baseScale * worldScale, 0.50f, 1.50f);

    // Cap internal scene dimensions at 4K UHD (3840x2160) to keep VRAM and bandwidth predictable.
    const float maxScaleW = 3840.0f / static_cast<float>(std::max(1, vw));
    const float maxScaleH = 2160.0f / static_cast<float>(std::max(1, vh));
    eff = std::min(eff, std::min(maxScaleW, maxScaleH));
    return std::max(0.50f, eff);
}

void RhiPipeline::destroyWorldGpu() {
    m_worldGpu.reset();
}

std::unique_ptr<QRhiTexture> RhiPipeline::loadPlateTexture(const std::string &path,
                                                           bool srgb,
                                                           QRhiResourceUpdateBatch *u) {
    if (path.empty()) return nullptr;
    QImage img(QString::fromStdString(path));
    if (img.isNull()) return nullptr;

    // Upload row 0 = top of PNG directly to t = 0 (matching legacy world.c + shader uv = vec2(v_UV.x, 1.0 - v_UV.y))
    QImage rgba = img.convertToFormat(QImage::Format_RGBA8888);
    QRhiTexture::Flags flags = QRhiTexture::MipMapped | QRhiTexture::UsedWithGenerateMips;

    if (srgb && m_rhi->isTextureFormatSupported(QRhiTexture::RGBA16F)) {
        std::unique_ptr<QRhiTexture> tex(m_rhi->newTexture(QRhiTexture::RGBA16F, rgba.size(), 1, flags));
        if (tex && tex->create()) {
            QByteArray linearBytes = convertRgba8SrgbToRgba16F(rgba);
            QRhiTextureSubresourceUploadDescription sub(linearBytes);
            sub.setDataStride(static_cast<quint32>(rgba.width()) * 8u);
            u->uploadTexture(tex.get(), QRhiTextureUploadDescription({0, 0, sub}));
            u->generateMips(tex.get());
            return tex;
        }
    }

    if (srgb) flags |= QRhiTexture::sRGB;

    std::unique_ptr<QRhiTexture> tex(m_rhi->newTexture(QRhiTexture::RGBA8, rgba.size(), 1, flags));
    if (!tex->create()) return nullptr;
    u->uploadTexture(tex.get(), rgba);
    u->generateMips(tex.get());
    return tex;
}

void RhiPipeline::ensureViewportTargets(const QSize &pixelSize, QRhiResourceUpdateBatch *u) {
    const int vw = std::max(64, pixelSize.width());
    const int vh = std::max(64, pixelSize.height());
    const float effScale = computeEffectiveScale(vw, vh);
    m_effectiveScale = effScale;
    const int sw = std::max(64, static_cast<int>(std::lround(vw * effScale)));
    const int sh = std::max(64, static_cast<int>(std::lround(vh * effScale)));

    const bool vpChanged = (m_viewportSize != QSize(vw, vh));
    const bool scChanged = (m_sceneSize != QSize(sw, sh)) || !m_hdrTex;
    if (!vpChanged && !scChanged) return;

    m_viewportSize = QSize(vw, vh);
    m_sceneSize = QSize(sw, sh);
    m_kawaseUbosDirty = true;

    auto makeRtTex = [&](const QSize &sz,
                         std::unique_ptr<QRhiTexture> &tex,
                         std::unique_ptr<QRhiTextureRenderTarget> &rt,
                         std::unique_ptr<QRhiRenderPassDescriptor> &rp) {
        rp.reset();
        rt.reset();
        tex.reset(m_rhi->newTexture(QRhiTexture::RGBA16F, sz, 1, QRhiTexture::RenderTarget));
        tex->create();
        rt.reset(m_rhi->newTextureRenderTarget({tex.get()}));
        rp.reset(rt->newCompatibleRenderPassDescriptor());
        rt->setRenderPassDescriptor(rp.get());
        rt->create();
    };

    makeRtTex(m_sceneSize, m_hdrTex, m_hdrRt, m_hdrRpDesc);
    makeRtTex(m_sceneSize, m_prevTex, m_prevRt, m_prevRpDesc);
    makeRtTex(QSize(std::max(16, sw / 8), std::max(16, sh / 8)), m_prevBlurTex, m_prevBlurRt, m_prevBlurRpDesc);

    int bw = std::max(16, sw / 2);
    int bh = std::max(16, sh / 2);
    for (int i = 0; i < kBloomLevels; ++i) {
        m_bloomSizes[i] = QSize(bw, bh);
        makeRtTex(m_bloomSizes[i], m_bloomTex[i], m_bloomRt[i], m_bloomRpDesc[i]);
        bw = std::max(4, bw / 2);
        bh = std::max(4, bh / 2);
    }

    // Internal pass vertex shader: keep row 0 = bottom on every backend!
    const bool internalFlipY = (m_rhi->isYUpInNDC() != m_rhi->isYUpInFramebuffer());
    const QShader &internalVert = internalFlipY ? m_vertFullscreenFlipY : m_vertFullscreen;

    // Rebuild Kawase & Copy SRBs + Pipelines
    auto makeSingleSamplerPipe = [&](const QShader &frag,
                                     QRhiRenderPassDescriptor *rpDesc,
                                     QRhiShaderResourceBindings *layoutSrb) -> std::unique_ptr<QRhiGraphicsPipeline> {
        std::unique_ptr<QRhiGraphicsPipeline> pipe(m_rhi->newGraphicsPipeline());
        pipe->setShaderStages({
            {QRhiShaderStage::Vertex, internalVert},
            {QRhiShaderStage::Fragment, frag},
        });
        pipe->setVertexInputLayout(QRhiVertexInputLayout{});
        pipe->setTopology(QRhiGraphicsPipeline::Triangles);
        pipe->setCullMode(QRhiGraphicsPipeline::None);
        pipe->setShaderResourceBindings(layoutSrb);
        pipe->setRenderPassDescriptor(rpDesc);
        pipe->create();
        return pipe;
    };

    for (int i = 0; i < kBloomLevels; ++i) {
        QRhiTexture *downSrc = (i == 0) ? m_hdrTex.get() : m_bloomTex[i - 1].get();
        m_kawaseDownSrbs[i].reset(m_rhi->newShaderResourceBindings());
        m_kawaseDownSrbs[i]->setBindings({
            QRhiShaderResourceBinding::uniformBuffer(0, QRhiShaderResourceBinding::FragmentStage, m_kawaseUbos[i].get()),
            QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage, downSrc, m_samplerLinearClamp.get()),
        });
        m_kawaseDownSrbs[i]->create();

        QRhiTexture *upSrc = (i < kBloomLevels - 1) ? m_bloomTex[i + 1].get() : m_bloomTex[i].get();
        m_kawaseUpSrbs[i].reset(m_rhi->newShaderResourceBindings());
        m_kawaseUpSrbs[i]->setBindings({
            QRhiShaderResourceBinding::uniformBuffer(0, QRhiShaderResourceBinding::FragmentStage, m_kawaseUbos[kBloomLevels + i].get()),
            QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage, upSrc, m_samplerLinearClamp.get()),
        });
        m_kawaseUpSrbs[i]->create();
    }

    m_kawaseDownPipe = makeSingleSamplerPipe(m_fragKawaseDown, m_bloomRpDesc[0].get(), m_kawaseDownSrbs[0].get());
    m_kawaseUpPipe = makeSingleSamplerPipe(m_fragKawaseUp, m_bloomRpDesc[0].get(), m_kawaseUpSrbs[0].get());

    // Prev snapshot + 1/8 blur + 8x8 luma copy SRBs
    m_prevCopySrb.reset(m_rhi->newShaderResourceBindings());
    m_prevCopySrb->setBindings({
        QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage, m_hdrTex.get(), m_samplerLinearClamp.get()),
    });
    m_prevCopySrb->create();
    m_copyPipe = makeSingleSamplerPipe(m_fragCopy, m_prevRpDesc.get(), m_prevCopySrb.get());

    m_prevBlurSrb.reset(m_rhi->newShaderResourceBindings());
    m_prevBlurSrb->setBindings({
        QRhiShaderResourceBinding::uniformBuffer(0, QRhiShaderResourceBinding::FragmentStage, m_kawaseUbos[kBloomLevels * 2].get()),
        QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage, m_prevTex.get(), m_samplerLinearClamp.get()),
    });
    m_prevBlurSrb->create();

    m_lumaCopySrb.reset(m_rhi->newShaderResourceBindings());
    m_lumaCopySrb->setBindings({
        QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage, m_hdrTex.get(), m_samplerLinearClamp.get()),
    });
    m_lumaCopySrb->create();
    m_lumaCopyPipe = makeSingleSamplerPipe(m_fragCopy, m_lumaRpDesc.get(), m_lumaCopySrb.get());

    // Force composite SRB rebuild on next render because m_hdrTex/m_bloomTex/m_prevTex changed
    m_compositeSrb.reset();
    m_compositePipe.reset();
    m_compositeBoundRpDesc = nullptr;

    // World pipelines bound against m_hdrRpDesc need rebuild if scene recreated
    if (m_worldGpu && activeWorld()) {
        ensureWorldSimTargets(*activeWorld(), u);
        invalidateWorldSrbs(*m_worldGpu);
        m_worldGpu->mainPipe.reset();
        for (auto &pr : m_worldGpu->passes) {
            pr.gfxPipe.reset();
            pr.compPipe.reset();
        }
        buildWorldPipelines(*m_worldGpu);
    }
}

void RhiPipeline::ensureWorldSimTargets(const WorldManifest &w, QRhiResourceUpdateBatch *u) {
    (void)u;
    std::array<bool, kMaxPasses> usedSlots{};
    std::array<QSize, kMaxPasses> slotSizes{};

    for (const auto &p : w.passes) {
        if (p.targetSlot < 0 || p.targetSlot >= kMaxPasses) continue;
        usedSlots[p.targetSlot] = true;
        const int pw = std::max(16, static_cast<int>(std::lround(m_sceneSize.width() * p.scale)));
        const int ph = std::max(16, static_cast<int>(std::lround(m_sceneSize.height() * p.scale)));
        slotSizes[p.targetSlot] = QSize(pw, ph);
    }

    QRhiTexture::Flags simFlags = QRhiTexture::RenderTarget;
    if (m_hasCompute) simFlags |= QRhiTexture::UsedWithLoadStore;

    for (int s = 0; s < kMaxPasses; ++s) {
        if (!usedSlots[s]) continue;
        auto &pp = m_sim[s];
        if (pp.tex[0] && pp.width == slotSizes[s].width() && pp.height == slotSizes[s].height()) {
            continue;
        }
        pp.width = slotSizes[s].width();
        pp.height = slotSizes[s].height();
        pp.readIdx = 0;
        for (int i = 0; i < 2; ++i) {
            pp.rpDesc[i].reset();
            pp.rt[i].reset();
            pp.tex[i].reset(m_rhi->newTexture(QRhiTexture::RGBA16F, slotSizes[s], 1, simFlags));
            pp.tex[i]->create();
            pp.rt[i].reset(m_rhi->newTextureRenderTarget({pp.tex[i].get()}));
            pp.rpDesc[i].reset(pp.rt[i]->newCompatibleRenderPassDescriptor());
            pp.rt[i]->setRenderPassDescriptor(pp.rpDesc[i].get());
            pp.rt[i]->create();
        }
    }
}

int RhiPipeline::currentSimReadMask() const {
    int mask = 0;
    for (int s = 0; s < kMaxPasses; ++s) {
        if (m_sim[s].readIdx & 1) mask |= (1 << s);
    }
    return mask;
}

void RhiPipeline::invalidateWorldSrbs(WorldGpuState &gpu) {
    for (auto &s : gpu.mainSrbs) s.reset();
    for (auto &pr : gpu.passes) {
        for (auto &s : pr.srbs) s.reset();
    }
}

QRhiShaderResourceBindings *RhiPipeline::getOrCreateMainSrb(WorldGpuState &gpu, int mask) {
    mask &= 0xF;
    if (gpu.mainSrbs[mask]) return gpu.mainSrbs[mask].get();

    QVector<QRhiShaderResourceBinding> list;
    list.reserve(12);
    const auto stages = QRhiShaderResourceBinding::FragmentStage;
    list.append(QRhiShaderResourceBinding::uniformBuffer(kBindingGlobalsUbo, stages, m_globalsUbos[0].get()));
    for (int s = 0; s < kMaxPasses; ++s) {
        const int rIdx = (mask >> s) & 1;
        QRhiTexture *tex = m_sim[s].tex[rIdx] ? m_sim[s].tex[rIdx].get() : m_blackTex.get();
        list.append(QRhiShaderResourceBinding::sampledTexture(kBindingPass0 + s, stages, tex, m_samplerLinearClamp.get()));
    }
    list.append(QRhiShaderResourceBinding::sampledTexture(kBindingAudioFft, stages, m_fftTex.get(), m_samplerLinearClamp.get()));
    list.append(QRhiShaderResourceBinding::sampledTexture(kBindingBlueNoise, stages, m_blueNoiseTex.get(), m_samplerNearestRepeat.get()));
    list.append(QRhiShaderResourceBinding::sampledTexture(
        kBindingPlateAlbedo, stages,
        gpu.plateAlbedo ? gpu.plateAlbedo.get() : m_blackTex.get(),
        gpu.plateAlbedo ? m_samplerLinearMipClamp.get() : m_samplerLinearClamp.get()));
    list.append(QRhiShaderResourceBinding::sampledTexture(
        kBindingPlateNormal, stages,
        gpu.plateNormal ? gpu.plateNormal.get() : m_blackTex.get(),
        gpu.plateNormal ? m_samplerLinearMipClamp.get() : m_samplerLinearClamp.get()));
    list.append(QRhiShaderResourceBinding::sampledTexture(
        kBindingPlateDepth, stages,
        gpu.plateDepth ? gpu.plateDepth.get() : m_blackTex.get(),
        gpu.plateDepth ? m_samplerLinearMipClamp.get() : m_samplerLinearClamp.get()));
    list.append(QRhiShaderResourceBinding::sampledTexture(
        kBindingPlateEmissive, stages,
        gpu.plateEmissive ? gpu.plateEmissive.get() : m_blackTex.get(),
        gpu.plateEmissive ? m_samplerLinearMipClamp.get() : m_samplerLinearClamp.get()));
    list.append(QRhiShaderResourceBinding::sampledTexture(
        kBindingAlbumArt, stages,
        (m_hasAlbumArt && m_albumArtTex) ? m_albumArtTex.get() : m_blackTex.get(),
        (m_hasAlbumArt && m_albumArtTex) ? m_samplerLinearMipClamp.get() : m_samplerLinearClamp.get()));

    gpu.mainSrbs[mask].reset(m_rhi->newShaderResourceBindings());
    gpu.mainSrbs[mask]->setBindings(list.cbegin(), list.cend());
    gpu.mainSrbs[mask]->create();
    return gpu.mainSrbs[mask].get();
}

QRhiShaderResourceBindings *RhiPipeline::getOrCreatePassSrb(WorldGpuState &gpu, size_t passIdx, int mask) {
    mask &= 0xF;
    auto &pr = gpu.passes[passIdx];
    if (pr.srbs[mask]) return pr.srbs[mask].get();

    const int slot = pr.spec.targetSlot;
    const bool isCompute = (pr.spec.kind != PassKind::FragPingPong);
    const auto stages = isCompute ? QRhiShaderResourceBinding::ComputeStage
                                  : QRhiShaderResourceBinding::FragmentStage;
    const int excludeSlot = (pr.spec.kind == PassKind::ComputeAgents ||
                             (pr.spec.kind == PassKind::ComputeImage && pr.meta.usesImage0)) ? slot : -1;
    QRhiBuffer *passUbo = m_globalsUbos[(passIdx + 1) % kMaxGlobalsUbos].get();

    QVector<QRhiShaderResourceBinding> list;
    list.reserve(16);
    list.append(QRhiShaderResourceBinding::uniformBuffer(kBindingGlobalsUbo, stages, passUbo));
    for (int s = 0; s < kMaxPasses; ++s) {
        QRhiTexture *tex = m_blackTex.get();
        if (s != excludeSlot) {
            const int rIdx = (mask >> s) & 1;
            if (m_sim[s].tex[rIdx]) tex = m_sim[s].tex[rIdx].get();
        }
        list.append(QRhiShaderResourceBinding::sampledTexture(kBindingPass0 + s, stages, tex, m_samplerLinearClamp.get()));
    }
    list.append(QRhiShaderResourceBinding::sampledTexture(kBindingAudioFft, stages, m_fftTex.get(), m_samplerLinearClamp.get()));
    list.append(QRhiShaderResourceBinding::sampledTexture(kBindingBlueNoise, stages, m_blueNoiseTex.get(), m_samplerNearestRepeat.get()));
    list.append(QRhiShaderResourceBinding::sampledTexture(
        kBindingPlateAlbedo, stages,
        gpu.plateAlbedo ? gpu.plateAlbedo.get() : m_blackTex.get(),
        gpu.plateAlbedo ? m_samplerLinearMipClamp.get() : m_samplerLinearClamp.get()));
    list.append(QRhiShaderResourceBinding::sampledTexture(
        kBindingPlateNormal, stages,
        gpu.plateNormal ? gpu.plateNormal.get() : m_blackTex.get(),
        gpu.plateNormal ? m_samplerLinearMipClamp.get() : m_samplerLinearClamp.get()));
    list.append(QRhiShaderResourceBinding::sampledTexture(
        kBindingPlateDepth, stages,
        gpu.plateDepth ? gpu.plateDepth.get() : m_blackTex.get(),
        gpu.plateDepth ? m_samplerLinearMipClamp.get() : m_samplerLinearClamp.get()));
    list.append(QRhiShaderResourceBinding::sampledTexture(
        kBindingPlateEmissive, stages,
        gpu.plateEmissive ? gpu.plateEmissive.get() : m_blackTex.get(),
        gpu.plateEmissive ? m_samplerLinearMipClamp.get() : m_samplerLinearClamp.get()));
    list.append(QRhiShaderResourceBinding::sampledTexture(
        kBindingAlbumArt, stages,
        (m_hasAlbumArt && m_albumArtTex) ? m_albumArtTex.get() : m_blackTex.get(),
        (m_hasAlbumArt && m_albumArtTex) ? m_samplerLinearMipClamp.get() : m_samplerLinearClamp.get()));

    if (isCompute) {
        if (pr.meta.usesAgentsSsbo && gpu.agentSsbo) {
            list.append(QRhiShaderResourceBinding::bufferLoadStore(
                kBindingAgentsSsbo, stages, gpu.agentSsbo.get()));
        }
        auto &pp = m_sim[slot];
        if (pp.tex[0] && pp.tex[1]) {
            const int rIdx = (mask >> slot) & 1;
            const int wIdx = rIdx ^ 1;
            if (pr.spec.kind == PassKind::ComputeAgents) {
                if (pr.meta.usesImage0) {
                    list.append(QRhiShaderResourceBinding::imageStore(kBindingImage0, stages, pp.tex[rIdx].get(), 0));
                }
                if (pr.meta.usesImage1) {
                    list.append(QRhiShaderResourceBinding::imageStore(kBindingImage1, stages, pp.tex[wIdx].get(), 0));
                }
            } else {
                if (pr.meta.usesImage0) {
                    list.append(QRhiShaderResourceBinding::imageLoad(kBindingImage0, stages, pp.tex[rIdx].get(), 0));
                }
                if (pr.meta.usesImage1) {
                    list.append(QRhiShaderResourceBinding::imageStore(kBindingImage1, stages, pp.tex[wIdx].get(), 0));
                }
            }
        }
    }

    pr.srbs[mask].reset(m_rhi->newShaderResourceBindings());
    pr.srbs[mask]->setBindings(list.cbegin(), list.cend());
    pr.srbs[mask]->create();
    return pr.srbs[mask].get();
}

void RhiPipeline::buildWorldPipelines(WorldGpuState &gpu) {
    const bool internalFlipY = (m_rhi->isYUpInNDC() != m_rhi->isYUpInFramebuffer());
    const QShader &internalVert = internalFlipY ? m_vertFullscreenFlipY : m_vertFullscreen;

    QRhiShaderResourceBindings *mainLayout = getOrCreateMainSrb(gpu, 0);
    if (!gpu.mainPipe && gpu.mainShader.isValid() && m_hdrRpDesc) {
        gpu.mainPipe.reset(m_rhi->newGraphicsPipeline());
        gpu.mainPipe->setShaderStages({
            {QRhiShaderStage::Vertex, internalVert},
            {QRhiShaderStage::Fragment, gpu.mainShader},
        });
        gpu.mainPipe->setVertexInputLayout(QRhiVertexInputLayout{});
        gpu.mainPipe->setTopology(QRhiGraphicsPipeline::Triangles);
        gpu.mainPipe->setCullMode(QRhiGraphicsPipeline::None);
        gpu.mainPipe->setShaderResourceBindings(mainLayout);
        gpu.mainPipe->setRenderPassDescriptor(m_hdrRpDesc.get());
        if (!gpu.mainPipe->create()) {
            m_lastError = QStringLiteral("Failed to create main graphics pipeline for world %1")
                              .arg(QString::fromStdString(gpu.worldId));
            gpu.mainPipe.reset();
        }
    }

    if (m_hasCompute && gpu.initComputeShader.isValid() && gpu.agentSsbo && !gpu.initComputePipe) {
        const auto stages = QRhiShaderResourceBinding::ComputeStage;
        QVector<QRhiShaderResourceBinding> list;
        list.append(QRhiShaderResourceBinding::uniformBuffer(kBindingGlobalsUbo, stages, m_globalsUbos[0].get()));
        for (int s = 0; s < kMaxPasses; ++s) {
            list.append(QRhiShaderResourceBinding::sampledTexture(kBindingPass0 + s, stages, m_blackTex.get(), m_samplerLinearClamp.get()));
        }
        list.append(QRhiShaderResourceBinding::sampledTexture(kBindingAudioFft, stages, m_fftTex.get(), m_samplerLinearClamp.get()));
        list.append(QRhiShaderResourceBinding::sampledTexture(kBindingBlueNoise, stages, m_blueNoiseTex.get(), m_samplerNearestRepeat.get()));
        list.append(QRhiShaderResourceBinding::sampledTexture(kBindingPlateAlbedo, stages, m_blackTex.get(), m_samplerLinearClamp.get()));
        list.append(QRhiShaderResourceBinding::sampledTexture(kBindingPlateNormal, stages, m_blackTex.get(), m_samplerLinearClamp.get()));
        list.append(QRhiShaderResourceBinding::sampledTexture(kBindingPlateDepth, stages, m_blackTex.get(), m_samplerLinearClamp.get()));
        list.append(QRhiShaderResourceBinding::sampledTexture(kBindingPlateEmissive, stages, m_blackTex.get(), m_samplerLinearClamp.get()));
        list.append(QRhiShaderResourceBinding::sampledTexture(kBindingAlbumArt, stages, m_blackTex.get(), m_samplerLinearClamp.get()));
        list.append(QRhiShaderResourceBinding::bufferLoadStore(kBindingAgentsSsbo, stages, gpu.agentSsbo.get()));

        gpu.initComputeSrb.reset(m_rhi->newShaderResourceBindings());
        gpu.initComputeSrb->setBindings(list.cbegin(), list.cend());
        gpu.initComputeSrb->create();

        gpu.initComputePipe.reset(m_rhi->newComputePipeline());
        gpu.initComputePipe->setShaderStage({QRhiShaderStage::Compute, gpu.initComputeShader});
        gpu.initComputePipe->setShaderResourceBindings(gpu.initComputeSrb.get());
        if (!gpu.initComputePipe->create()) {
            m_lastError = QStringLiteral("Failed to create init compute pipeline for world %1")
                              .arg(QString::fromStdString(gpu.worldId));
            gpu.initComputePipe.reset();
        }
    }

    for (size_t i = 0; i < gpu.passes.size(); ++i) {
        auto &pr = gpu.passes[i];
        const int slot = pr.spec.targetSlot;
        QRhiShaderResourceBindings *layoutSrb = getOrCreatePassSrb(gpu, i, 0);
        if (pr.spec.kind == PassKind::FragPingPong) {
            if (!pr.gfxPipe && pr.shader.isValid() && m_sim[slot].rpDesc[0]) {
                pr.gfxPipe.reset(m_rhi->newGraphicsPipeline());
                pr.gfxPipe->setShaderStages({
                    {QRhiShaderStage::Vertex, internalVert},
                    {QRhiShaderStage::Fragment, pr.shader},
                });
                pr.gfxPipe->setVertexInputLayout(QRhiVertexInputLayout{});
                pr.gfxPipe->setTopology(QRhiGraphicsPipeline::Triangles);
                pr.gfxPipe->setCullMode(QRhiGraphicsPipeline::None);
                pr.gfxPipe->setShaderResourceBindings(layoutSrb);
                pr.gfxPipe->setRenderPassDescriptor(m_sim[slot].rpDesc[0].get());
                if (!pr.gfxPipe->create()) {
                    m_lastError = QStringLiteral("Failed to create pass pipeline %1 for world %2")
                                      .arg(QString::fromStdString(pr.spec.shader),
                                           QString::fromStdString(gpu.worldId));
                    pr.gfxPipe.reset();
                }
            }
        } else if (m_hasCompute && pr.shader.isValid() && !pr.compPipe) {
            pr.compPipe.reset(m_rhi->newComputePipeline());
            pr.compPipe->setShaderStage({QRhiShaderStage::Compute, pr.shader});
            pr.compPipe->setShaderResourceBindings(layoutSrb);
            if (!pr.compPipe->create()) {
                m_lastError = QStringLiteral("Failed to create compute pipeline %1 for world %2")
                                  .arg(QString::fromStdString(pr.spec.shader),
                                       QString::fromStdString(gpu.worldId));
                pr.compPipe.reset();
            }
        }
    }
}

bool RhiPipeline::buildWorldGpu(const WorldManifest &w, QRhiResourceUpdateBatch *u) {
    destroyWorldGpu();
    ensureWorldSimTargets(w, u);

    auto gpu = std::make_unique<WorldGpuState>();
    gpu->worldId = w.id;

    QString err;
    const QString wdir = QString::fromStdString(w.dirPath);
    gpu->mainShader = m_shaderCache.loadWorldShader(
        m_commonPrelude,
        wdir + QLatin1Char('/') + QString::fromStdString(w.mainShader),
        ShaderStageKind::Fragment, nullptr, &err, false);
    if (!gpu->mainShader.isValid()) {
        m_lastError = err;
        return false;
    }

    // Load 2.5D PBR plates
    const std::string cacheStr = m_cacheDir.toStdString();
    if (w.plates.any()) {
        gpu->plateAlbedo = loadPlateTexture(WorldCatalog::resolvePlatePath(w, w.plates.albedo, cacheStr), true, u);
        gpu->plateNormal = loadPlateTexture(WorldCatalog::resolvePlatePath(w, w.plates.normal, cacheStr), false, u);
        gpu->plateDepth = loadPlateTexture(WorldCatalog::resolvePlatePath(w, w.plates.depth, cacheStr), false, u);
        gpu->plateEmissive = loadPlateTexture(WorldCatalog::resolvePlatePath(w, w.plates.emissive, cacheStr), true, u);
    }

    // Compute SSBO + init compute
    if (m_hasCompute && w.agentCount > 0) {
        int count = w.agentCount;
        if (m_gpuTier == GpuTier::Integrated) count = std::max(16384, count / 2);
        else if (m_gpuTier == GpuTier::Software) count = std::max(16384, count / 8);
        count = ((count + 255) / 256) * 256;
        gpu->effectiveAgentCount = count;

        const quint32 bytes = static_cast<quint32>(static_cast<size_t>(count) * static_cast<size_t>(w.agentStride) * sizeof(float));
        gpu->agentSsbo.reset(m_rhi->newBuffer(QRhiBuffer::Static, QRhiBuffer::StorageBuffer, bytes));
        if (!gpu->agentSsbo->create()) {
            m_lastError = QStringLiteral("Failed to create agent SSBO");
            return false;
        }

        if (!w.initCompute.empty()) {
            gpu->initComputeShader = m_shaderCache.loadWorldShader(
                m_commonPrelude,
                wdir + QLatin1Char('/') + QString::fromStdString(w.initCompute),
                ShaderStageKind::Compute, nullptr, &err, false);
            if (!gpu->initComputeShader.isValid()) {
                m_lastError = err;
                return false;
            }
        }
    }

    // Bake per-pass shaders
    gpu->passes.reserve(w.passes.size());
    for (const auto &ps : w.passes) {
        const auto kind = (ps.kind == PassKind::FragPingPong) ? ShaderStageKind::Fragment : ShaderStageKind::Compute;
        if (kind == ShaderStageKind::Compute && !m_hasCompute) continue;
        PassRuntime pr;
        pr.spec = ps;
        pr.shader = m_shaderCache.loadWorldShader(
            m_commonPrelude,
            wdir + QLatin1Char('/') + QString::fromStdString(ps.shader),
            kind, &pr.meta, &err, false);
        if (!pr.shader.isValid()) {
            m_lastError = err;
            return false;
        }
        gpu->passes.push_back(std::move(pr));
    }

    m_worldGpu = std::move(gpu);
    buildWorldPipelines(*m_worldGpu);
    m_lastError.clear();
    return true;
}

void RhiPipeline::updateAlbumArtIfNeeded(QRhiResourceUpdateBatch *u) {
    if (m_live.mediaArtPath.empty() && m_live.mediaArtRevision <= 0) {
        if (m_hasAlbumArt) {
            m_hasAlbumArt = false;
            if (m_worldGpu) invalidateWorldSrbs(*m_worldGpu);
        }
        return;
    }

    const std::string artPath = !m_live.mediaArtPath.empty()
                                    ? m_live.mediaArtPath
                                    : (m_cacheDir.toStdString() + "/album_art.png");
    if (m_live.mediaArtRevision == m_uploadedArtRev && artPath == m_uploadedArtPath) {
        return;
    }

    QImage img(QString::fromStdString(artPath));
    if (img.isNull()) return;

    QImage rgba = img.convertToFormat(QImage::Format_RGBA8888);
    const bool useLinearF16 = m_rhi->isTextureFormatSupported(QRhiTexture::RGBA16F);
    if (!m_albumArtTex || m_albumArtTex->pixelSize() != rgba.size()) {
        if (useLinearF16) {
            m_albumArtTex.reset(m_rhi->newTexture(
                QRhiTexture::RGBA16F, rgba.size(), 1,
                QRhiTexture::MipMapped | QRhiTexture::UsedWithGenerateMips));
        } else {
            m_albumArtTex.reset(m_rhi->newTexture(
                QRhiTexture::RGBA8, rgba.size(), 1,
                QRhiTexture::sRGB | QRhiTexture::MipMapped | QRhiTexture::UsedWithGenerateMips));
        }
        if (!m_albumArtTex->create()) return;
    }
    if (useLinearF16) {
        QByteArray linearBytes = convertRgba8SrgbToRgba16F(rgba);
        QRhiTextureSubresourceUploadDescription sub(linearBytes);
        sub.setDataStride(static_cast<quint32>(rgba.width()) * 8u);
        u->uploadTexture(m_albumArtTex.get(), QRhiTextureUploadDescription({0, 0, sub}));
    } else {
        u->uploadTexture(m_albumArtTex.get(), rgba);
    }
    u->generateMips(m_albumArtTex.get());
    m_uploadedArtRev = m_live.mediaArtRevision;
    m_uploadedArtPath = artPath;
    m_hasAlbumArt = true;
    if (m_worldGpu) invalidateWorldSrbs(*m_worldGpu);
}

void RhiPipeline::rebuildCompositeBindings(QRhiRenderTarget *outputTarget) {
    if (!outputTarget || !m_hdrTex) return;
    QRhiRenderPassDescriptor *rpDesc = outputTarget->renderPassDescriptor();
    if (!rpDesc) return;

    if (m_compositePipe && m_compositeSrb && m_compositeBoundRpDesc == rpDesc) return;

    m_compositeSrb.reset(m_rhi->newShaderResourceBindings());
    m_compositeSrb->setBindings({
        QRhiShaderResourceBinding::uniformBuffer(0, QRhiShaderResourceBinding::FragmentStage, m_compositeUbo.get()),
        QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage, m_hdrTex.get(), m_samplerLinearClamp.get()),
        QRhiShaderResourceBinding::sampledTexture(2, QRhiShaderResourceBinding::FragmentStage, m_bloomTex[0].get(), m_samplerLinearClamp.get()),
        QRhiShaderResourceBinding::sampledTexture(3, QRhiShaderResourceBinding::FragmentStage, m_prevTex.get(), m_samplerLinearClamp.get()),
        QRhiShaderResourceBinding::sampledTexture(4, QRhiShaderResourceBinding::FragmentStage, m_blueNoiseTex.get(), m_samplerNearestRepeat.get()),
        QRhiShaderResourceBinding::sampledTexture(5, QRhiShaderResourceBinding::FragmentStage, m_prevBlurTex.get(), m_samplerLinearClamp.get()),
    });
    m_compositeSrb->create();

    // Present vertex shader: flip Y in NDC only when backend NDC is Y-down (Vulkan)
    const QShader &presentVert = m_rhi->isYUpInNDC() ? m_vertFullscreen : m_vertFullscreenFlipY;

    m_compositePipe.reset(m_rhi->newGraphicsPipeline());
    m_compositePipe->setShaderStages({
        {QRhiShaderStage::Vertex, presentVert},
        {QRhiShaderStage::Fragment, m_fragComposite},
    });
    m_compositePipe->setVertexInputLayout(QRhiVertexInputLayout{});
    m_compositePipe->setTopology(QRhiGraphicsPipeline::Triangles);
    m_compositePipe->setCullMode(QRhiGraphicsPipeline::None);
    m_compositePipe->setShaderResourceBindings(m_compositeSrb.get());
    m_compositePipe->setRenderPassDescriptor(rpDesc);
    m_compositePipe->create();
    m_compositeBoundRpDesc = rpDesc;
}

void RhiPipeline::updateLumaFromReadback() {
    if (!m_lumaReadbackPending || m_lumaReadback.data.isEmpty()) return;
    m_lumaReadbackPending = false;
    const QSize sz = m_lumaReadback.pixelSize;
    if (sz.width() < 4 || sz.height() < 4) return;
    const auto *px = reinterpret_cast<const uint8_t *>(m_lumaReadback.data.constData());
    if (m_lumaReadback.data.size() < sz.width() * sz.height() * 4) return;

    auto avgRegion = [&](int x0, int x1, int y0, int y1) -> float {
        double sum = 0.0;
        int n = 0;
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                const int idx = (y * sz.width() + x) * 4;
                const double r = px[idx + 0] / 255.0;
                const double g = px[idx + 1] / 255.0;
                const double b = px[idx + 2] / 255.0;
                sum += 0.2126 * r + 0.7152 * g + 0.0722 * b;
                ++n;
            }
        }
        return n > 0 ? static_cast<float>(sum / n) : 0.15f;
    };

    const int w = sz.width();
    const int h = sz.height();
    const int hw = w / 2;
    const int hh = h / 2;
    const int qw = std::max(1, w / 4);
    const bool yUp = m_rhi && m_rhi->isYUpInFramebuffer();

    // Handle OpenGL (row 0 = bottom) vs Vulkan/D3D12/Metal (row 0 = top) accurately
    const int botY0 = yUp ? 0 : hh;
    const int botY1 = yUp ? hh : h;
    const int topY0 = yUp ? hh : 0;
    const int topY1 = yUp ? h : hh;

    const float bl = avgRegion(0, hw, botY0, botY1);
    const float br = avgRegion(hw, w, botY0, botY1);
    const float tl = avgRegion(0, hw, topY0, topY1);
    const float tr = avgRegion(hw, w, topY0, topY1);
    const float tc = avgRegion(qw, w - qw, topY0, topY1);

    m_mediaLumaBl = m_mediaLumaBl * 0.75f + bl * 0.25f;
    m_mediaLumaBr = m_mediaLumaBr * 0.75f + br * 0.25f;
    m_lumaTopLeft = m_lumaTopLeft * 0.75f + tl * 0.25f;
    m_lumaTopRight = m_lumaTopRight * 0.75f + tr * 0.25f;
    m_lumaTopCenter = m_lumaTopCenter * 0.75f + tc * 0.25f;
}

void RhiPipeline::adaptDynamicScale(double frameMs) {
    m_frameMsEma = m_frameMsEma * 0.92f + static_cast<float>(frameMs) * 0.08f;

    // Never downscale on Discrete GPUs (RTX / Radeon) — keep razor-sharp full/supersampled fidelity!
    if (m_gpuTier == GpuTier::Discrete) {
        m_dynamicScale = 1.0f;
        return;
    }

    if (m_adaptCooldown > 0) {
        --m_adaptCooldown;
        return;
    }
    const float budgetMs = static_cast<float>(1000.0 / std::max(24.0, m_targetHz));
    // Only drop scale when genuinely missing frame pacing by >38%, and recover cleanly when holding target pacing.
    if (m_frameMsEma > budgetMs * 1.38f && m_dynamicScale > 0.65f) {
        m_dynamicScale = std::max(0.65f, m_dynamicScale - 0.08f);
        m_adaptCooldown = 90;
    } else if (m_frameMsEma <= budgetMs * 1.08f && m_dynamicScale < 1.0f) {
        m_dynamicScale = std::min(1.0f, m_dynamicScale + 0.05f);
        m_adaptCooldown = 120;
    }
}

void RhiPipeline::renderFrame(QRhiCommandBuffer *cb,
                              QRhiRenderTarget *outputTarget,
                              const QSize &pixelSize,
                              double dtSec,
                              const AudioSnapshot &audio) {
    if (!m_initialized || !m_rhi || !cb || !outputTarget) return;
    const auto cpuStart = std::chrono::steady_clock::now();

    m_lastAudioActive = audio.active;
    m_lastAudioDucked = audio.externalPlaying;
    m_lastAudioSource = audioSourceName(audio.source);
    m_lastAudioEnergy = audio.energy;

    adaptDynamicScale(dtSec * 1000.0);
    updateLumaFromReadback();

    QRhiResourceUpdateBatch *u = m_rhi->nextResourceUpdateBatch();

    if (m_needsStaticUpload) {
        m_needsStaticUpload = false;
        QImage blackImg(1, 1, QImage::Format_RGBA8888);
        blackImg.fill(Qt::black);
        u->uploadTexture(m_blackTex.get(), blackImg);
        QRhiTextureSubresourceUploadDescription bnDesc(generateBlueNoise64x64());
        u->uploadTexture(m_blueNoiseTex.get(), QRhiTextureUploadDescription({0, 0, bnDesc}));
        QRhiTextureSubresourceUploadDescription fftZero(m_fftUploadBuf);
        u->uploadTexture(m_fftTex.get(), QRhiTextureUploadDescription({0, 0, fftZero}));
    }

    // Upload 64x1 audio FFT strip ONLY when audio is active (or one zero-flush when going silent)
    const bool audioLive = audio.active || audio.energy > 1e-4f;
    if (audioLive || m_fftHadData) {
        if (audioLive) {
            std::memcpy(m_fftUploadBuf.data(), audio.bands.data(), kAudioBands * sizeof(float));
        } else {
            m_fftUploadBuf.fill(0);
        }
        QRhiTextureSubresourceUploadDescription fftDesc(m_fftUploadBuf);
        u->uploadTexture(m_fftTex.get(), QRhiTextureUploadDescription({0, 0, fftDesc}));
        m_fftHadData = audioLive;
    }

    ensureViewportTargets(pixelSize, u);

    if (m_pendingReload) {
        m_pendingReload = false;
        m_shaderCache.clearMemoryCache();
        destroyWorldGpu();
    }

    // Snapshot previous scene before replacing m_worldGpu if crossfading
    if (m_capturePrevPending && m_prevRt && m_prevBlurRt && m_copyPipe && m_kawaseDownPipe) {
        m_capturePrevPending = false;
        KawaseUniform blurU{};
        blurU.halfPixel[0] = 0.5f / static_cast<float>(m_sceneSize.width());
        blurU.halfPixel[1] = 0.5f / static_cast<float>(m_sceneSize.height());
        blurU.offset = 2.5f;
        blurU.threshold = 0.0f;
        u->updateDynamicBuffer(m_kawaseUbos[kBloomLevels * 2].get(), 0, sizeof(blurU), &blurU);
        cb->resourceUpdate(u);
        u = m_rhi->nextResourceUpdateBatch();

        cb->beginPass(m_prevRt.get(), Qt::black, {1.0f, 0}, nullptr);
        cb->setGraphicsPipeline(m_copyPipe.get());
        cb->setViewport({0, 0, float(m_sceneSize.width()), float(m_sceneSize.height())});
        cb->setShaderResources(m_prevCopySrb.get());
        cb->draw(3);
        cb->endPass();

        const QSize bsz = m_prevBlurTex->pixelSize();
        cb->beginPass(m_prevBlurRt.get(), Qt::black, {1.0f, 0}, nullptr);
        cb->setGraphicsPipeline(m_kawaseDownPipe.get());
        cb->setViewport({0, 0, float(bsz.width()), float(bsz.height())});
        cb->setShaderResources(m_prevBlurSrb.get());
        cb->draw(3);
        cb->endPass();
    }

    const WorldManifest *w = activeWorld();
    if (!w) {
        cb->resourceUpdate(u);
        cb->beginPass(outputTarget, Qt::black, {1.0f, 0}, nullptr);
        cb->endPass();
        return;
    }

    if (!m_worldGpu || m_worldGpu->worldId != w->id) {
        if (!buildWorldGpu(*w, u)) {
            cb->resourceUpdate(u);
            cb->beginPass(outputTarget, QColor(12, 12, 16), {1.0f, 0}, nullptr);
            cb->endPass();
            return;
        }
        m_kawaseUbosDirty = true;
    }

    if (m_pendingFreshSeed) {
        m_pendingFreshSeed = false;
        m_worldGpu->needsInit = true;
    }

    updateAlbumArtIfNeeded(u);

    // Advance SimulationClock
    m_clock.step(dtSec, *w, m_look, m_tuning, audio, m_live, m_hasAlbumArt);
    if (m_crossfade > 0.0f) {
        m_crossfade = std::max(0.0f, m_crossfade - static_cast<float>(dtSec / 1.18));
    }

    // Batch ALL per-pass + main + Kawase (only when dirty!) + Composite UBO updates into ONE batch!
    for (size_t i = 0; i < m_worldGpu->passes.size(); ++i) {
        const auto &pr = m_worldGpu->passes[i];
        const auto &pp = m_sim[pr.spec.targetSlot];
        if (!pp.tex[0]) continue;
        QRhiBuffer *passUbo = m_globalsUbos[(i + 1) % kMaxGlobalsUbos].get();
        m_clock.setPassResolutionAndIndex(float(pp.width), float(pp.height), static_cast<int>(i));
        u->updateDynamicBuffer(passUbo, 0, sizeof(GlobalsUniform), &m_clock.globals());
    }

    m_clock.setPassResolutionAndIndex(float(m_sceneSize.width()), float(m_sceneSize.height()), 0);
    u->updateDynamicBuffer(m_globalsUbos[0].get(), 0, sizeof(GlobalsUniform), &m_clock.globals());

    const float bloomAmt = w->bloomIntensity * m_tuning.bloomMul;
    if (bloomAmt > 0.001f && (m_kawaseUbosDirty || std::abs(m_cachedBloomThreshold - w->bloomThreshold) > 1e-4f)) {
        m_kawaseUbosDirty = false;
        m_cachedBloomThreshold = w->bloomThreshold;
        int sw = m_sceneSize.width();
        int sh = m_sceneSize.height();
        for (int i = 0; i < kBloomLevels; ++i) {
            KawaseUniform kd{};
            kd.halfPixel[0] = 0.5f / static_cast<float>(sw);
            kd.halfPixel[1] = 0.5f / static_cast<float>(sh);
            kd.offset = 1.0f;
            kd.threshold = (i == 0) ? w->bloomThreshold : 0.0f;
            u->updateDynamicBuffer(m_kawaseUbos[i].get(), 0, sizeof(kd), &kd);
            sw = m_bloomSizes[i].width();
            sh = m_bloomSizes[i].height();
        }
        for (int i = kBloomLevels - 1; i > 0; --i) {
            KawaseUniform ku{};
            ku.halfPixel[0] = 0.5f / static_cast<float>(m_bloomSizes[i].width());
            ku.halfPixel[1] = 0.5f / static_cast<float>(m_bloomSizes[i].height());
            ku.offset = 1.15f;
            ku.threshold = 0.0f;
            u->updateDynamicBuffer(m_kawaseUbos[kBloomLevels + (i - 1)].get(), 0, sizeof(ku), &ku);
        }
    }

    CompositeUniform comp{};
    comp.resTimeExpBloom[0] = static_cast<float>(m_viewportSize.width());
    comp.resTimeExpBloom[1] = static_cast<float>(m_viewportSize.height());
    comp.resTimeExpBloom[2] = m_clock.elapsedSeconds();
    comp.resTimeExpBloom[3] = w->exposure;
    comp.bloomFadeVigGrain[0] = bloomAmt;
    comp.bloomFadeVigGrain[1] = m_crossfade;
    comp.bloomFadeVigGrain[2] = w->vignette;
    comp.bloomFadeVigGrain[3] = w->grain;
    comp.amberRoomLumaSplit[0] = m_clock.amberAmount();
    comp.amberRoomLumaSplit[1] = m_clock.roomLightAmount();
    comp.amberRoomLumaSplit[2] = 1.0f;
    comp.amberRoomLumaSplit[3] = m_lab.splitAb ? std::clamp(m_lab.splitX, 0.02f, 0.98f) : 0.0f;
    comp.mediaTint[0] = m_live.mediaAccent[0];
    comp.mediaTint[1] = m_live.mediaAccent[1];
    comp.mediaTint[2] = m_live.mediaAccent[2];
    comp.mediaTint[3] = m_clock.vinylMoodStrength();
    const auto &g = m_clock.globals();
    comp.touch[0] = g.touch[0];
    comp.touch[1] = g.touch[1];
    comp.touch[2] = g.touch[2];
    comp.touch[3] = g.touch[3];
    comp.exitPad[0] = m_exitFade;
    u->updateDynamicBuffer(m_compositeUbo.get(), 0, sizeof(comp), &comp);

    // Single resourceUpdate commit for the entire frame!
    cb->resourceUpdate(u);

    // 0. Clear sim textures & dispatch init.comp once on world start / freshSeed
    if (m_worldGpu->needsInit) {
        m_worldGpu->needsInit = false;
        for (int s = 0; s < kMaxPasses; ++s) {
            if (!m_sim[s].rt[0]) continue;
            for (int i = 0; i < 2; ++i) {
                cb->beginPass(m_sim[s].rt[i].get(), Qt::transparent, {1.0f, 0}, nullptr);
                cb->endPass();
            }
        }
        if (m_hasCompute && m_worldGpu->initComputePipe && m_worldGpu->effectiveAgentCount > 0) {
            cb->beginComputePass();
            cb->setComputePipeline(m_worldGpu->initComputePipe.get());
            cb->setShaderResources(m_worldGpu->initComputeSrb.get());
            const int groups = (m_worldGpu->effectiveAgentCount + 255) / 256;
            cb->dispatch(groups, 1, 1);
            cb->endComputePass();
        }
    }

    // 1. Multi-pass simulation & compute loop (zero UBO sync splits!)
    for (size_t i = 0; i < m_worldGpu->passes.size(); ++i) {
        auto &pr = m_worldGpu->passes[i];
        const int slot = pr.spec.targetSlot;
        auto &pp = m_sim[slot];
        if (!pp.tex[0]) continue;

        for (int iter = 0; iter < pr.spec.iterations; ++iter) {
            const int mask = currentSimReadMask();
            QRhiShaderResourceBindings *srb = getOrCreatePassSrb(*m_worldGpu, i, mask);
            if (pr.spec.kind == PassKind::FragPingPong && pr.gfxPipe) {
                const int writeIdx = pp.readIdx ^ 1;
                cb->beginPass(pp.rt[writeIdx].get(), Qt::transparent, {1.0f, 0}, nullptr);
                cb->setGraphicsPipeline(pr.gfxPipe.get());
                cb->setViewport({0, 0, float(pp.width), float(pp.height)});
                cb->setShaderResources(srb);
                cb->draw(3);
                cb->endPass();
                pp.readIdx = writeIdx;
            } else if (pr.spec.kind == PassKind::ComputeAgents && pr.compPipe && m_worldGpu->effectiveAgentCount > 0) {
                cb->beginComputePass();
                cb->setComputePipeline(pr.compPipe.get());
                cb->setShaderResources(srb);
                const int wgx = std::max(1, pr.spec.workgroupX);
                const int groups = (m_worldGpu->effectiveAgentCount + wgx - 1) / wgx;
                cb->dispatch(groups, 1, 1);
                cb->endComputePass();
            } else if (pr.spec.kind == PassKind::ComputeImage && pr.compPipe) {
                const int writeIdx = pp.readIdx ^ 1;
                cb->beginComputePass();
                cb->setComputePipeline(pr.compPipe.get());
                cb->setShaderResources(srb);
                const int wgx = std::max(1, pr.spec.workgroupX);
                const int wgy = std::max(1, pr.spec.workgroupY);
                cb->dispatch((pp.width + wgx - 1) / wgx, (pp.height + wgy - 1) / wgy, 1);
                cb->endComputePass();
                pp.readIdx = writeIdx;
            }
        }
    }

    // 2. Main HDR World Pass
    QRhiShaderResourceBindings *mainSrb = getOrCreateMainSrb(*m_worldGpu, currentSimReadMask());

    cb->beginPass(m_hdrRt.get(), Qt::black, {1.0f, 0}, nullptr);
    if (m_worldGpu->mainPipe) {
        cb->setGraphicsPipeline(m_worldGpu->mainPipe.get());
        cb->setViewport({0, 0, float(m_sceneSize.width()), float(m_sceneSize.height())});
        cb->setShaderResources(mainSrb);
        cb->draw(3);
    }
    cb->endPass();

    // 3. 6-Level Dual-Kawase HDR Bloom Pyramid
    if (bloomAmt > 0.001f && m_kawaseDownPipe && m_kawaseUpPipe) {
        for (int i = 0; i < kBloomLevels; ++i) {
            cb->beginPass(m_bloomRt[i].get(), Qt::black, {1.0f, 0}, nullptr);
            cb->setGraphicsPipeline(m_kawaseDownPipe.get());
            cb->setViewport({0, 0, float(m_bloomSizes[i].width()), float(m_bloomSizes[i].height())});
            cb->setShaderResources(m_kawaseDownSrbs[i].get());
            cb->draw(3);
            cb->endPass();
        }
        for (int i = kBloomLevels - 1; i > 0; --i) {
            cb->beginPass(m_bloomRt[i - 1].get(), Qt::black, {1.0f, 0}, nullptr);
            cb->setGraphicsPipeline(m_kawaseUpPipe.get());
            cb->setViewport({0, 0, float(m_bloomSizes[i - 1].width()), float(m_bloomSizes[i - 1].height())});
            cb->setShaderResources(m_kawaseUpSrbs[i - 1].get());
            cb->draw(3);
            cb->endPass();
        }
    } else if (m_bloomRt[0]) {
        cb->beginPass(m_bloomRt[0].get(), Qt::black, {1.0f, 0}, nullptr);
        cb->endPass();
    }

    // 4. Async non-blocking 8x8 luminance sample every 30 frames (zero GPU stalls!)
    ++m_lumaFrameCounter;
    if (!m_lumaReadbackPending && (m_lumaFrameCounter % 30 == 1) && m_lumaRt && m_lumaCopyPipe) {
        cb->beginPass(m_lumaRt.get(), Qt::black, {1.0f, 0}, nullptr);
        cb->setGraphicsPipeline(m_lumaCopyPipe.get());
        cb->setViewport({0, 0, 8.0f, 8.0f});
        cb->setShaderResources(m_lumaCopySrb.get());
        cb->draw(3);
        QRhiResourceUpdateBatch *rb = m_rhi->nextResourceUpdateBatch();
        m_lumaReadback = QRhiReadbackResult{};
        m_lumaReadbackPending = true;
        rb->readBackTexture({m_lumaTex.get()}, &m_lumaReadback);
        cb->endPass(rb);
    }

    // 5. Final Composite directly into QQuickRhiItem's output render target!
    rebuildCompositeBindings(outputTarget);
    cb->beginPass(outputTarget, Qt::black, {1.0f, 0}, nullptr);
    cb->setGraphicsPipeline(m_compositePipe.get());
    cb->setViewport({0, 0, float(m_viewportSize.width()), float(m_viewportSize.height())});
    cb->setShaderResources(m_compositeSrb.get());
    cb->draw(3);
    cb->endPass();

    const double cpuMs = std::chrono::duration<double, std::milli>(
                             std::chrono::steady_clock::now() - cpuStart).count();
    m_renderCpuMsEma = m_renderCpuMsEma * 0.90f + static_cast<float>(cpuMs) * 0.10f;
}

TelemetrySnapshot RhiPipeline::telemetry() const {
    TelemetrySnapshot t;
    t.rhiReady = m_initialized;
    t.backendName = m_backendName.toStdString();
    t.gpuName = m_gpuName.toStdString();
    t.gpuTier = gpuTierName(m_gpuTier);
    t.hasCompute = m_hasCompute;
    t.lastError = m_lastError.toStdString();
    if (const auto *w = activeWorld()) {
        t.worldId = w->id;
        t.worldName = w->name;
        t.passCount = static_cast<int>(w->passes.size());
    }
    t.dynamicScale = m_effectiveScale;
    t.frameMs = m_renderCpuMsEma;
    t.fps = m_frameMsEma > 0.01f ? (1000.0f / m_frameMsEma) : 60.0f;
    t.mediaLumaBl = m_mediaLumaBl;
    t.mediaLumaBr = m_mediaLumaBr;
    t.lumaTopLeft = m_lumaTopLeft;
    t.lumaTopRight = m_lumaTopRight;
    t.lumaTopCenter = m_lumaTopCenter;
    t.sceneWidth = m_sceneSize.width();
    t.sceneHeight = m_sceneSize.height();
    t.viewportWidth = m_viewportSize.width();
    t.viewportHeight = m_viewportSize.height();
    t.audioActive = m_lastAudioActive;
    t.audioDucked = m_lastAudioDucked;
    t.audioSource = m_lastAudioSource;
    t.audioEnergy = m_lastAudioEnergy;
    t.gpuTempC = m_live.gpuTempC;
    t.gpuPowerW = m_live.gpuPowerW;
    return t;
}

AudioEnvState RhiPipeline::audioEnvironment() const {
    const auto &g = m_clock.globals();
    AudioEnvState env;
    env.precip = g.weather[0];
    env.wind = g.weather[1];
    env.nightDepth = g.life[3];
    env.sceneEnergy = g.param0[0];
    env.auroraActivity = g.cosmos[0];
    return env;
}

} // namespace lull
