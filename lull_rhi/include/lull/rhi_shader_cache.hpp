#pragma once

#include "lull/shader_preprocessor.hpp"

#include <rhi/qrhi.h>
#include <rhi/qshader.h>
#include <QString>

#include <string>
#include <unordered_map>

namespace lull {

class RhiShaderCache {
public:
    explicit RhiShaderCache(const QString &cacheDir = QString());

    void setCacheDirectory(const QString &cacheDir);
    void setActiveBackend(QRhi::Implementation backend) { m_activeBackend = backend; }
    void clearMemoryCache();

    /* Bake raw Vulkan GLSL 450 source (vertex, fragment, or compute) with on-disk .qsb caching. */
    QShader bakeSource(const std::string &glslSource,
                       QShader::Stage stage,
                       const QString &debugName,
                       QString *errorOut = nullptr,
                       bool crossCompileAllTargets = false);

    /* Load a standalone shader file (e.g. fullscreen.vert, composite_rhi.frag). */
    QShader loadStandaloneFile(const QString &filePath,
                               QShader::Stage stage,
                               QString *errorOut = nullptr,
                               bool crossCompileAllTargets = false);

    /* Preprocess and bake a Lull world shader (prepends common_rhi.glsl and remaps compute bindings). */
    QShader loadWorldShader(const std::string &commonPrelude,
                            const QString &shaderFilePath,
                            ShaderStageKind stageKind,
                            PreprocessedShader *metaOut = nullptr,
                            QString *errorOut = nullptr,
                            bool crossCompileAllTargets = false);

private:
    QString cacheFilePath(uint64_t hash, QShader::Stage stage, bool allTargets) const;

    QString m_cacheDir;
    QRhi::Implementation m_activeBackend = QRhi::Null;
    std::unordered_map<uint64_t, QShader> m_memCache;
};

} // namespace lull
