#include "lull/shader_preprocessor.hpp"

#include <regex>
#include <sstream>

namespace lull {

namespace {

std::string stripLeadingVersion(const std::string &src) {
    std::istringstream iss(src);
    std::ostringstream oss;
    std::string line;
    bool stripped = false;
    while (std::getline(iss, line)) {
        if (!stripped) {
            size_t i = 0;
            while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r')) ++i;
            if (line.compare(i, 8, "#version") == 0) {
                stripped = true;
                continue;
            }
            if (i < line.size()) stripped = true;
        }
        oss << line << '\n';
    }
    return oss.str();
}

} // namespace

uint64_t ShaderPreprocessor::fnv1a64(const std::string &data) {
    uint64_t h = 14695981039346656037ULL;
    for (unsigned char c : data) {
        h ^= static_cast<uint64_t>(c);
        h *= 1099511628211ULL;
    }
    return h;
}

PreprocessedShader ShaderPreprocessor::assembleVulkanGlsl450(const std::string &commonPrelude,
                                                             const std::string &worldBody,
                                                             ShaderStageKind stage) {
    PreprocessedShader out;
    std::string body = stripLeadingVersion(worldBody);

    if (stage == ShaderStageKind::Compute) {
        // Remap OpenGL separate-namespace compute bindings into Vulkan unified set=0 bindings
        // while staying strictly < 8 for OpenGL 4.3+ minimum image/SSBO unit limits:
        //   std430, binding = 0  -> std430, binding = 5
        //   rgba16f, binding = 0 -> rgba16f, binding = 6
        //   rgba16f, binding = 1 -> rgba16f, binding = 7
        static const std::regex kSsboRe(
            R"(layout\s*\(\s*std430\s*,\s*binding\s*=\s*0\s*\))");
        static const std::regex kImg0Re(
            R"(layout\s*\(\s*rgba16f\s*,\s*binding\s*=\s*0\s*\))");
        static const std::regex kImg1Re(
            R"(layout\s*\(\s*rgba16f\s*,\s*binding\s*=\s*1\s*\))");

        if (std::regex_search(body, kSsboRe)) {
            out.usesAgentsSsbo = true;
            body = std::regex_replace(body, kSsboRe, "layout(std430, binding = 5)");
        }
        if (std::regex_search(body, kImg0Re)) {
            out.usesImage0 = true;
            body = std::regex_replace(body, kImg0Re, "layout(rgba16f, binding = 6)");
        }
        if (std::regex_search(body, kImg1Re)) {
            out.usesImage1 = true;
            body = std::regex_replace(body, kImg1Re, "layout(rgba16f, binding = 7)");
        }
    }

    std::ostringstream oss;
    oss << "#version 450\n";
    if (stage == ShaderStageKind::Fragment) {
        oss << "layout(location = 0) in vec2 v_UV;\n";
        oss << "layout(location = 0) out vec4 FragColor;\n";
    }
    oss << commonPrelude << "\n";
    oss << "#line 1\n";
    oss << body;

    out.source = oss.str();
    out.contentHash = fnv1a64(out.source);
    return out;
}

} // namespace lull
