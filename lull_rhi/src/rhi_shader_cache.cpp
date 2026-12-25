#include "lull/rhi_shader_cache.hpp"

#include <QDir>
#include <QFile>
#include <QList>
#include <QSaveFile>
#include <QStandardPaths>
#include <rhi/qshaderbaker.h>

namespace lull {

namespace {

constexpr uint64_t kCacheSchemaSalt = 0x4C554C4C52484903ULL; // "LULLRHI\x03"

QShader::Stage toQtStage(ShaderStageKind k) {
    return (k == ShaderStageKind::Compute) ? QShader::ComputeStage : QShader::FragmentStage;
}

QList<QShaderBaker::GeneratedShader> buildTargetList(QShader::Stage stage,
                                                     QRhi::Implementation backend,
                                                     bool allTargets) {
    QList<QShaderBaker::GeneratedShader> targets;
    const int glslVer = (stage == QShader::ComputeStage) ? 430 : 330;
    if (allTargets || backend == QRhi::Null) {
        targets.append({QShader::SpirvShader, QShaderVersion(100)});
        targets.append({QShader::GlslShader, QShaderVersion(glslVer)});
        if (allTargets) {
            targets.append({QShader::HlslShader, QShaderVersion(50)});
            targets.append({QShader::MslShader, QShaderVersion(12)});
        }
        return targets;
    }

    switch (backend) {
        case QRhi::Vulkan:
            targets.append({QShader::SpirvShader, QShaderVersion(100)});
            break;
        case QRhi::OpenGLES2:
            targets.append({QShader::GlslShader, QShaderVersion(glslVer)});
            break;
        case QRhi::D3D11:
        case QRhi::D3D12:
            targets.append({QShader::HlslShader, QShaderVersion(50)});
            break;
        case QRhi::Metal:
            targets.append({QShader::MslShader, QShaderVersion(12)});
            break;
        default:
            targets.append({QShader::SpirvShader, QShaderVersion(100)});
            targets.append({QShader::GlslShader, QShaderVersion(glslVer)});
            break;
    }
    return targets;
}

} // namespace

RhiShaderCache::RhiShaderCache(const QString &cacheDir) {
    if (!cacheDir.isEmpty()) {
        setCacheDirectory(cacheDir);
    } else {
        const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
        if (!base.isEmpty()) {
            setCacheDirectory(base + QStringLiteral("/lull/qsb_v2"));
        }
    }
}

void RhiShaderCache::setCacheDirectory(const QString &cacheDir) {
    m_cacheDir = cacheDir;
    if (!m_cacheDir.isEmpty()) {
        QDir().mkpath(m_cacheDir);
    }
}

void RhiShaderCache::clearMemoryCache() {
    m_memCache.clear();
}

QString RhiShaderCache::cacheFilePath(uint64_t hash, QShader::Stage stage, bool allTargets) const {
    if (m_cacheDir.isEmpty()) return {};
    const QString tag = allTargets ? QStringLiteral("all") : QStringLiteral("b%1").arg(static_cast<int>(m_activeBackend));
    return QStringLiteral("%1/%2_%3_%4.qsb")
        .arg(m_cacheDir)
        .arg(QString::number(hash, 16).rightJustified(16, QLatin1Char('0')))
        .arg(static_cast<int>(stage))
        .arg(tag);
}

QShader RhiShaderCache::bakeSource(const std::string &glslSource,
                                   QShader::Stage stage,
                                   const QString &debugName,
                                   QString *errorOut,
                                   bool crossCompileAllTargets) {
    const uint64_t backendTag = crossCompileAllTargets ? 0x100ULL : (static_cast<uint64_t>(m_activeBackend) << 8);
    const uint64_t hash = ShaderPreprocessor::fnv1a64(glslSource) ^
                          kCacheSchemaSalt ^
                          (static_cast<uint64_t>(stage) << 56) ^
                          backendTag;

    if (auto it = m_memCache.find(hash); it != m_memCache.end()) {
        return it->second;
    }

    const QString diskPath = cacheFilePath(hash, stage, crossCompileAllTargets);
    if (!diskPath.isEmpty() && QFile::exists(diskPath)) {
        QFile f(diskPath);
        if (f.open(QIODevice::ReadOnly)) {
            QShader cached = QShader::fromSerialized(f.readAll());
            if (cached.isValid()) {
                m_memCache.emplace(hash, cached);
                return cached;
            }
        }
    }

    QShaderBaker baker;
    baker.setSourceString(QByteArray::fromStdString(glslSource), stage, debugName);
    baker.setGeneratedShaderVariants({QShader::StandardShader});
    baker.setGeneratedShaders(buildTargetList(stage, m_activeBackend, crossCompileAllTargets));

    QShader shader = baker.bake();
    if (!shader.isValid()) {
        if (errorOut) {
            *errorOut = QStringLiteral("QShaderBaker failed for %1: %2").arg(debugName, baker.errorMessage());
        }
        return {};
    }

    if (!diskPath.isEmpty()) {
        QSaveFile sf(diskPath);
        if (sf.open(QIODevice::WriteOnly)) {
            sf.write(shader.serialized());
            sf.commit();
        }
    }

    m_memCache.emplace(hash, shader);
    return shader;
}

QShader RhiShaderCache::loadStandaloneFile(const QString &filePath,
                                           QShader::Stage stage,
                                           QString *errorOut,
                                           bool crossCompileAllTargets) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (errorOut) *errorOut = QStringLiteral("Failed to open shader file: %1").arg(filePath);
        return {};
    }
    return bakeSource(f.readAll().toStdString(), stage, filePath, errorOut, crossCompileAllTargets);
}

QShader RhiShaderCache::loadWorldShader(const std::string &commonPrelude,
                                        const QString &shaderFilePath,
                                        ShaderStageKind stageKind,
                                        PreprocessedShader *metaOut,
                                        QString *errorOut,
                                        bool crossCompileAllTargets) {
    QFile f(shaderFilePath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (errorOut) *errorOut = QStringLiteral("Failed to open world shader: %1").arg(shaderFilePath);
        return {};
    }
    PreprocessedShader pp = ShaderPreprocessor::assembleVulkanGlsl450(
        commonPrelude, f.readAll().toStdString(), stageKind);
    if (metaOut) *metaOut = pp;
    return bakeSource(pp.source, toQtStage(stageKind), shaderFilePath, errorOut, crossCompileAllTargets);
}

} // namespace lull
