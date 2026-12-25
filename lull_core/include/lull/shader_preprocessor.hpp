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
 * Vulkan-style GLSL 450 binding layout (set = 0, single unified binding namespace):
 *   binding = 0     : FunGlobals UBO (std140)
 *   binding = 1..4  : u_Pass0..u_Pass3 (sampler2D)
 *   binding = 5     : u_AudioFFT (sampler2D)
 *   binding = 6     : u_BlueNoise (sampler2D)
 *   binding = 7     : u_PlateAlbedo (sampler2D)
 *   binding = 8     : u_PlateNormal (sampler2D)
 *   binding = 9     : u_PlateDepth (sampler2D)
 *   binding = 10    : u_PlateEmissive (sampler2D)
 *   binding = 11    : u_AlbumArt (sampler2D)
 *   binding = 12    : Agents SSBO (std430, compute only)
 *   binding = 13    : Storage image slot 0 (rgba16f image2D, compute only)
 *   binding = 14    : Storage image slot 1 (rgba16f image2D, compute only)
 */
inline constexpr int kBindingGlobalsUbo = 0;
inline constexpr int kBindingPass0 = 1;
inline constexpr int kBindingAudioFft = 5;
inline constexpr int kBindingBlueNoise = 6;
inline constexpr int kBindingPlateAlbedo = 7;
inline constexpr int kBindingPlateNormal = 8;
inline constexpr int kBindingPlateDepth = 9;
inline constexpr int kBindingPlateEmissive = 10;
inline constexpr int kBindingAlbumArt = 11;
inline constexpr int kBindingAgentsSsbo = 12;
inline constexpr int kBindingImage0 = 13;
inline constexpr int kBindingImage1 = 14;

class ShaderPreprocessor {
public:
    static PreprocessedShader assembleVulkanGlsl450(const std::string &commonPrelude,
                                                    const std::string &worldBody,
                                                    ShaderStageKind stage);

    static uint64_t fnv1a64(const std::string &data);
};

} // namespace lull
