#version 460 core
in vec2 v_UV;
out vec4 FragColor;

layout(binding = 0) uniform sampler2D u_Scene;
layout(binding = 1) uniform sampler2D u_Bloom;
layout(binding = 2) uniform sampler2D u_PrevScene;
layout(binding = 3) uniform sampler2D u_BlueNoise;
layout(binding = 4) uniform sampler2D u_PrevBlur;

uniform vec2  u_Resolution;
uniform float u_Time;
uniform float u_Exposure;
uniform float u_BloomIntensity;
uniform float u_Crossfade;    /* 0 = current only, 1 = prev only */
uniform float u_Vignette;     /* subtle cinema vignette [0..0.35] */
uniform float u_Grain;        /* subtle micro-film grain [0..0.02] */
uniform float u_Amber;        /* 0..1 deep-night 2400K candlelight comfort filter */
uniform vec4  u_MediaTint;    /* rgb = album accent, a = Vinyl Mood harmonic infusion [0..1] */
uniform vec4  u_Touch;        /* xy = pointer UV, z = ripple radius, w = damped touch energy [0..1] */
uniform float u_RoomLight;    /* -1..+1 perceptual room brightness (-1 dark room, +1 bright noon, 0 neutral) */
uniform float u_LumaGain;     /* per-display perceptual brightness balance (default 1.0) */
uniform float u_SplitX;       /* >0 enables World Lab A/B split-screen comparison at UV.x = u_SplitX */
uniform float u_ExitFade;     /* 0 = visible, 1 = faded out smoothly on saver exit */

vec3 ACESFilm(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

vec3 linearToSRGB(vec3 c) {
    vec3 lo = c * 12.92;
    vec3 hi = 1.055 * pow(max(c, vec3(0.0)), vec3(1.0 / 2.4)) - 0.055;
    return mix(lo, hi, step(vec3(0.0031308), c));
}

void main() {
    vec2 uv = v_UV;
    float touch_sheen = 0.0;

    /* Interactive Touch the Canvas: delicate damped optical water/light ripple (Studio only) */
    if (u_Touch.w > 0.002) {
        vec2 aspect = vec2(u_Resolution.x / max(u_Resolution.y, 1.0), 1.0);
        vec2 d = (uv - u_Touch.xy) * aspect;
        float dist = length(d);
        float rad = u_Touch.z;
        float ring = exp(-pow((dist - rad) * 14.0, 2.0));
        float core = exp(-dist * dist * 42.0);
        float wave = sin((dist - rad) * 44.0) * ring * u_Touch.w;
        vec2 dir = dist > 1e-4 ? (d / dist) : vec2(0.0);
        uv += dir * (wave * 0.0045) / aspect;
        touch_sheen = (ring * 0.45 + core * 0.35) * u_Touch.w;
    }

    vec3 hdr = texture(u_Scene, uv).rgb;
    vec3 raw_hdr = hdr;

    /* Ultra-gentle 5-tap CAS optical clarity: preserves crisp 1:1 native detail with zero halo/ringing on 1px lines. */
    vec2 px = 1.0 / max(u_Resolution, vec2(1.0));
    vec3 nN = texture(u_Scene, uv + vec2(0.0,  px.y)).rgb;
    vec3 nS = texture(u_Scene, uv - vec2(0.0,  px.y)).rgb;
    vec3 nE = texture(u_Scene, uv + vec2(px.x, 0.0)).rgb;
    vec3 nW = texture(u_Scene, uv - vec2(px.x, 0.0)).rgb;
    vec3 mn = min(hdr, min(min(nN, nS), min(nE, nW)));
    vec3 mx = max(hdr, max(max(nN, nS), max(nE, nW)));
    vec3 amp = clamp(min(mn, max(vec3(2.0) - mx, vec3(0.0))) / max(mx, vec3(1e-4)), 0.0, 1.0);
    vec3 w = -0.055 * sqrt(amp);
    hdr = max((hdr + (nN + nS + nE + nW) * w) / max(vec3(1.0) + 4.0 * w, vec3(0.25)), vec3(0.0));

    vec3 bloom = texture(u_Bloom, uv).rgb;

    /* Vinyl Mood: subtle harmonic album-art palette infusion into bloom & ambient edge glow */
    if (u_MediaTint.a > 0.002) {
        vec3 mt = pow(clamp(u_MediaTint.rgb, vec3(0.05), vec3(1.0)), vec3(2.2));
        float mstr = clamp(u_MediaTint.a, 0.0, 1.0);
        bloom = mix(bloom, bloom * mix(vec3(1.0), mt * 1.45, 0.48), mstr);
        vec2 eq = v_UV * 2.0 - 1.0;
        float edge = smoothstep(0.32, 1.25, length(eq * vec2(0.88, 1.0)));
        hdr += mt * edge * (0.042 * mstr);
    }

    hdr += bloom * u_BloomIntensity;

    if (touch_sheen > 0.001) {
        vec3 sheenCol = u_MediaTint.a > 0.05 ? mix(vec3(1.0, 0.94, 0.84), u_MediaTint.rgb, 0.4) : vec3(1.0, 0.95, 0.86);
        hdr += sheenCol * (touch_sheen * 0.14);
    }

    /* Optical cinema focus-blur cross-dissolve during world transitions */
    if (u_Crossfade > 0.0001) {
        float t = smoothstep(0.0, 1.0, u_Crossfade);
        float veil = sin(t * 3.14159265);
        vec3 prevSharp = texture(u_PrevScene, v_UV).rgb;
        vec3 prevSoft  = texture(u_PrevBlur, v_UV).rgb;
        vec3 prev = mix(prevSharp, prevSoft, veil * 0.65);
        vec3 currSoft = mix(hdr, hdr + bloom * 0.45, veil * 0.55);
        hdr = mix(currSoft, prev, t);
    }

    hdr *= u_Exposure;

    if (u_Vignette > 0.0001) {
        vec2 q = v_UV * 2.0 - 1.0;
        float vig = 1.0 - dot(q * vec2(0.85, 1.0), q * vec2(0.85, 1.0)) * u_Vignette;
        hdr *= clamp(vig, 0.65, 1.0);
    }

    /* Deep-Night Amber Watch (2400K warm candlelight shift + gentle peak-luma rolloff for eye rest) */
    if (u_Amber > 0.002) {
        float am = clamp(u_Amber, 0.0, 1.0);
        vec3 warm = hdr * vec3(1.04, 0.78, 0.44);
        /* Soft shoulder compression dims glaring whites without crushing cozy midtones */
        warm = warm / (vec3(1.0) + warm * 0.24) * 0.86;
        hdr = mix(hdr, warm, am);
    }

    /* Room-Light Auto-Calibration: deepens obsidian blacks in dark rooms, lifts midtones slightly in daylight */
    if (abs(u_RoomLight) > 0.005) {
        float rl = clamp(u_RoomLight, -1.0, 1.0);
        if (rl > 0.0) {
            hdr = hdr * (1.0 + 0.14 * rl) + vec3(0.012 * rl);
        } else {
            float d = -rl;
            hdr = pow(max(hdr, vec3(0.0)), vec3(1.0 + 0.09 * d)) * (1.0 - 0.12 * d);
        }
    }

    /* Per-display brightness balance (Pair mode) */
    if (u_LumaGain > 0.05 && abs(u_LumaGain - 1.0) > 0.002) {
        hdr *= clamp(u_LumaGain, 0.65, 1.35);
    }

    /* World Lab A/B Split-Screen Wipe (left = raw ungraded scene, right = full PostFX) */
    bool ab_divider = false;
    if (u_SplitX > 0.01 && u_SplitX < 0.99) {
        if (v_UV.x < u_SplitX) hdr = raw_hdr * u_Exposure;
        ab_divider = (abs(v_UV.x - u_SplitX) < px.x * 1.6);
    }

    vec3 mapped = ACESFilm(max(hdr, vec3(0.0)));
    vec3 srgb = linearToSRGB(mapped);
    if (ab_divider) srgb = mix(srgb, vec3(0.985, 0.842, 0.640), 0.85);

    /* Temporally jittered blue-noise dithering: eliminates 8-bit banding cleanly */
    vec2 bnUV = gl_FragCoord.xy / 64.0;
    float bn = fract(texture(u_BlueNoise, bnUV).r + fract(u_Time * 1.61803398875 * 13.0));
    float tri = bn * 2.0 - 1.0;
    tri = sign(tri) * (1.0 - sqrt(1.0 - abs(tri)));
    srgb += tri * (1.0 / 255.0);

    if (u_Grain > 0.0001) {
        srgb += (bn - 0.5) * u_Grain;
    }

    if (u_ExitFade > 0.001) {
        srgb *= (1.0 - clamp(u_ExitFade, 0.0, 1.0));
    }

    FragColor = vec4(clamp(srgb, 0.0, 1.0), 1.0);
}
