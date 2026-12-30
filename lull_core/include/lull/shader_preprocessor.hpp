#pragma once

#include <cstdint>
#include <string>

namespace lull {

enum class ShaderStageKind {
    Fragment,
    Compute,
};

struct PreprocessedShader {
    std::string source;
    uint64_t contentHash = 0;
    bool usesAgentsSsbo = false;
    bool usesImage0 = false;
    bool usesImage1 = false;
};

/*
 * Vulkan-style GLSL 450 binding layout (set = 0, single unified binding namespace).
 * Compute SSBO & storage images stay strictly < 8 so OpenGL 4.3+ drivers with
 * GL_MAX_IMAGE_UNITS == 8 / GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS == 8 always accept them;
 * all sampled textures stay < 16 (OpenGL 3.3 minimum GL_MAX_TEXTURE_IMAGE_UNITS):
 *   binding = 0     : FunGlobals UBO (std140)
 *   binding = 1..4  : u_Pass0..u_Pass3 (sampler2D)
 *   binding = 5     : Agents SSBO (std430, compute only)
 *   binding = 6     : Storage image slot 0 (rgba16f image2D, compute only)
 *   binding = 7     : Storage image slot 1 (rgba16f image2D, compute only)
 *   binding = 8     : u_AudioFFT (sampler2D)
 *   binding = 9     : u_BlueNoise (sampler2D)
 *   binding = 10    : u_PlateAlbedo (sampler2D)
 *   binding = 11    : u_PlateNormal (sampler2D)
 *   binding = 12    : u_PlateDepth (sampler2D)
 *   binding = 13    : u_PlateEmissive (sampler2D)
 *   binding = 14    : u_AlbumArt (sampler2D)
 */
inline constexpr int kBindingGlobalsUbo = 0;
inline constexpr int kBindingPass0 = 1;
inline constexpr int kBindingAgentsSsbo = 5;
inline constexpr int kBindingImage0 = 6;
inline constexpr int kBindingImage1 = 7;
inline constexpr int kBindingAudioFft = 8;
inline constexpr int kBindingBlueNoise = 9;
inline constexpr int kBindingPlateAlbedo = 10;
inline constexpr int kBindingPlateNormal = 11;
inline constexpr int kBindingPlateDepth = 12;
inline constexpr int kBindingPlateEmissive = 13;
inline constexpr int kBindingAlbumArt = 14;

class ShaderPreprocessor {
public:
    static PreprocessedShader assembleVulkanGlsl450(const std::string &commonPrelude,
                                                    const std::string &worldBody,
                                                    ShaderStageKind stage);

    static uint64_t fnv1a64(const std::string &data);
};

} // namespace lull
