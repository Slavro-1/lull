#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 u_Size;          // Item size in logical px (includes shadow pad)
    vec2 u_SceneSize;     // Root canvas size in logical px
    vec2 u_Origin;        // Item top-left in root canvas logical px
    float u_Pad;          // Outer shadow padding px
    float u_Radius;       // Corner radius px
    vec4 u_Tint;          // Dark obsidian glass tint RGBA
    vec4 u_BorderColor;   // Warm specular rim RGBA
    float u_Refract;      // Edge refraction displacement px (3..6)
    float u_Shadow;       // Contact + ambient drop shadow strength
    float u_PressGlow;    // Subtle tactile highlight response [0..1]
    float u_ReducedTrans; // 1.0 when Reduced Transparency accessibility is enabled
};

layout(binding = 1) uniform sampler2D u_BlurTex;
layout(binding = 2) uniform sampler2D u_SharpTex;

float sdRoundedBox(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + r;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

void main() {
    vec2 localPx = qt_TexCoord0 * u_Size;
    vec2 boxSize = max(vec2(2.0), u_Size - vec2(u_Pad * 2.0));
    vec2 halfSize = boxSize * 0.5;
    vec2 rel = localPx - u_Size * 0.5;
    float r = clamp(u_Radius, 0.0, min(halfSize.x, halfSize.y));

    float d = sdRoundedBox(rel, halfSize, r);
    float aa = max(fwidth(d), 1.0);
    float coverage = clamp(0.5 - d / aa, 0.0, 1.0);

    // Soft diffused ambient drop shadow + crisp contact lip — strictly bounded inside u_Pad
    // so shadows NEVER clip to a rectangular edge even over pure white paper.
    float yShift = min(6.0, u_Pad * 0.14);
    float h = max(0.0, sdRoundedBox(rel - vec2(0.0, yShift), halfSize, r));
    float maxSpan = max(8.0, u_Pad - yShift - 3.0);
    float sigma = max(5.5, maxSpan * 0.30);
    float ambient = 0.24 * exp(-0.5 * (h * h) / (sigma * sigma));
    float contact = 0.15 * exp(-max(d, 0.0) / 3.6);
    float edgeDist = min(min(localPx.x, u_Size.x - localPx.x),
                         min(localPx.y, u_Size.y - localPx.y));
    float edgeFade = smoothstep(0.0, max(6.0, u_Pad * 0.28), edgeDist);
    float shadow = u_Shadow * (ambient + contact) * edgeFade;

    if (coverage <= 0.001) {
        if (shadow < 0.002) discard;
        fragColor = vec4(0.0, 0.0, 0.0, shadow) * qt_Opacity;
        return;
    }

    vec2 nrm = normalize(vec2(dFdx(d), dFdy(d)) + vec2(1e-5, 0.0));
    float depth = max(-d, 0.0);
    float bevel = 1.0 - smoothstep(0.0, 14.0, depth);
    float innerEdge = 1.0 - smoothstep(0.0, 5.5, depth);
    vec2 scenePx = u_Origin + localPx;
    vec2 normPos = clamp(rel / max(boxSize, vec2(1.0)) + 0.5, 0.0, 1.0);

    vec3 glass;
    if (u_ReducedTrans > 0.5) {
        glass = u_Tint.rgb * 1.18 + vec3(0.032, 0.036, 0.046) * (1.0 - normPos.y);
    } else {
        vec2 uv = clamp(scenePx / max(u_SceneSize, vec2(1.0)), vec2(0.002), vec2(0.998));

        // Optical edge lensing: bend background along SDF rim normal with restrained chromatic split (<0.6 px)
        vec2 bend = nrm * (bevel * u_Refract) / max(u_SceneSize, vec2(1.0));
        vec2 chroma = nrm * (bevel * 0.55) / max(u_SceneSize, vec2(1.0));

        vec3 blurBg;
        blurBg.r = texture(u_BlurTex, clamp(uv + bend + chroma, vec2(0.002), vec2(0.998))).r;
        blurBg.g = texture(u_BlurTex, clamp(uv + bend, vec2(0.002), vec2(0.998))).g;
        blurBg.b = texture(u_BlurTex, clamp(uv + bend - chroma, vec2(0.002), vec2(0.998))).b;

        vec3 sharpBg;
        sharpBg.r = texture(u_SharpTex, clamp(uv + bend * 1.35 + chroma, vec2(0.002), vec2(0.998))).r;
        sharpBg.g = texture(u_SharpTex, clamp(uv + bend * 1.35, vec2(0.002), vec2(0.998))).g;
        sharpBg.b = texture(u_SharpTex, clamp(uv + bend * 1.35 - chroma, vec2(0.002), vec2(0.998))).b;

        vec3 bg = mix(blurBg, sharpBg, innerEdge * 0.42);

        // Vibrancy boost + adaptive darkening over luminous worlds (like Sumi-e paper)
        float luma = dot(bg, vec3(0.2126, 0.7152, 0.0722));
        vec3 saturated = clamp(mix(vec3(luma), bg, 1.18), 0.0, 1.0);
        float adaptiveTint = clamp(u_Tint.a + smoothstep(0.45, 0.85, luma) * 0.16, 0.0, 0.92);
        glass = mix(saturated, u_Tint.rgb, adaptiveTint);

        float topSheen = (1.0 - normPos.y) * (1.0 - normPos.y);
        glass += vec3(0.055, 0.058, 0.068) * topSheen;
    }

    // Directional specular rim + warm caustic lip
    float keyLight = clamp(dot(nrm, normalize(vec2(-0.38, -0.92))), 0.0, 1.0);
    float rim = clamp(0.5 + (d + 1.15) / aa, 0.0, 1.0);
    float caustic = exp2(-1.2 * abs(depth - 1.8)) * keyLight * (1.0 - 0.45 * normPos.x);
    glass += u_BorderColor.rgb * u_BorderColor.a * (0.26 * caustic + 0.045 * bevel + 0.08 * u_PressGlow);
    glass = mix(glass, u_BorderColor.rgb, rim * u_BorderColor.a * (0.42 + 0.75 * keyLight + 0.25 * u_PressGlow));

    // Pixel-locked micro-grain (eliminates 8-bit banding)
    float grain = (hash12(floor(scenePx)) - 0.5) * 0.011;
    glass = clamp(glass + grain, 0.0, 1.0);

    float outAlpha = mix(shadow, 1.0, coverage) * qt_Opacity;
    vec3 outRgb = glass * (coverage * qt_Opacity);
    fragColor = vec4(outRgb, outAlpha);
}
