#version 460 core
in vec2 v_UV;
out vec4 FragColor;

layout(binding = 0) uniform sampler2D u_BlurTex;    /* Live Kawase blurred scene */
layout(binding = 1) uniform sampler2D u_BlueNoise;

uniform vec2  u_ScreenRes;    /* full physical screen size */
uniform vec4  u_Rect;         /* x, y (top-left px), w, h (px) */
uniform float u_Radius;       /* corner radius px */
uniform vec4  u_Tint;         /* rgba glass tint (e.g. 0.07, 0.08, 0.10, 0.58) */
uniform vec4  u_BorderColor;  /* rgba rim highlight */
uniform float u_Opacity;      /* overall panel opacity [0..1] */
uniform float u_Shadow;       /* drop shadow strength [0..1] */
uniform float u_Refract;      /* subtle chromatic edge refraction px */

float sdRoundedBox(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + r;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

void main() {
    vec2 px = vec2(gl_FragCoord.x, u_ScreenRes.y - gl_FragCoord.y);
    vec2 halfSize = u_Rect.zw * 0.5;
    vec2 rel = px - u_Rect.xy - halfSize;
    float r = clamp(u_Radius, 0.0, min(halfSize.x, halfSize.y));
    float d = sdRoundedBox(rel, halfSize, r);
    float scale = clamp(u_ScreenRes.y / 1080.0, 0.6, 3.0);
    float aa = max(fwidth(d), 1.0);
    vec2 normal = vec2(dFdx(d), dFdy(d));
    float coverage = clamp(0.5 - d / aa, 0.0, 1.0);

    // Broad ambient occlusion and a tighter contact shadow beneath the lip.
    float h = max(0.0, sdRoundedBox(rel - vec2(0.0, 9.0 * scale), halfSize, r) / scale);
    float shadow = u_Shadow * (0.26 * exp2(-h*h / 520.0)
                 + 0.15 * exp2(-max(d, 0.0) / (4.5 * scale)));
    if (coverage <= 0.0) {
        if (shadow < 0.001) discard;
        FragColor = vec4(0.0, 0.0, 0.0, shadow * u_Opacity);
        return;
    }

    // SDF derivatives are in GL coordinates, as are the blur texture UVs.
    float depth = max(-d, 0.0) / scale;
    float bevel = 1.0 - smoothstep(0.0, 15.0, depth);
    vec2 uv = gl_FragCoord.xy / u_ScreenRes;
    vec2 bend = normal * (bevel * u_Refract) / u_ScreenRes;
    vec3 bg = textureLod(u_BlurTex, uv + bend, 0.0).rgb;
    if (bevel > 0.0) {
        bg.r = textureLod(u_BlurTex, uv + 1.12 * bend, 0.0).r;
        bg.b = textureLod(u_BlurTex, uv + 0.88 * bend, 0.0).b;
    }
    float luma = dot(bg, vec3(0.2126, 0.7152, 0.0722));
    vec3 glass = mix(clamp(mix(vec3(luma), bg, 1.14), 0.0, 1.0), u_Tint.rgb, u_Tint.a);
    vec2 pos = rel / u_Rect.zw + 0.5;
    glass += vec3(0.043, 0.045, 0.052) * (1.0 - pos.y) * (1.0 - pos.y);
    float key = clamp(dot(normal, vec2(-0.42, 0.91)), 0.0, 1.0);
    float rim = clamp(0.5 + (d + max(scale, 1.0)) / aa, 0.0, 1.0);
    float caustic = exp2(-1.3 * abs(depth - 2.0)) * key * (1.0 - 0.6 * pos.x);
    glass += u_BorderColor.rgb * u_BorderColor.a * (0.21 * caustic + 0.029 * bevel);
    glass = mix(glass, u_BorderColor.rgb, rim * u_BorderColor.a * (0.48 + 0.88 * key));

    // Static, pixel-locked grain also dithers the final 8-bit conversion.
    float grain = texelFetch(u_BlueNoise, ivec2(gl_FragCoord.xy) & 63, 0).r - 0.5;
    glass += grain * 0.012;
    FragColor = vec4(glass * coverage, mix(shadow, 1.0, coverage)) * u_Opacity;
}
