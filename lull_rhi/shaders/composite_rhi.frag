#version 450

layout(location = 0) in vec2 v_UV;
layout(location = 0) out vec4 FragColor;

layout(std140, binding = 0) uniform CompositeParams {
    vec4 u_ResTimeExpBloom;   /* xy = resolution, z = time, w = exposure */
    vec4 u_BloomFadeVigGrain; /* x = bloomIntensity, y = crossfade, z = vignette, w = grain */
    vec4 u_AmberRoomLumaSplit;/* x = amber, y = roomLight, z = lumaGain, w = splitX */
    vec4 u_MediaTint;         /* rgb = album accent, a = Vinyl Mood strength */
    vec4 u_Touch;             /* xy = pointer UV, z = radius, w = energy */
    vec4 u_ExitPad;           /* x = exitFade */
};

layout(binding = 1) uniform sampler2D u_Scene;
layout(binding = 2) uniform sampler2D u_Bloom;
layout(binding = 3) uniform sampler2D u_PrevScene;
layout(binding = 4) uniform sampler2D u_BlueNoise;
layout(binding = 5) uniform sampler2D u_PrevBlur;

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
    vec2  u_Resolution     = u_ResTimeExpBloom.xy;
    float u_Time           = u_ResTimeExpBloom.z;
    float u_Exposure       = u_ResTimeExpBloom.w;
    float u_BloomIntensity = u_BloomFadeVigGrain.x;
    float u_Crossfade      = u_BloomFadeVigGrain.y;
    float u_Vignette       = u_BloomFadeVigGrain.z;
    float u_Grain          = u_BloomFadeVigGrain.w;
    float u_Amber          = u_AmberRoomLumaSplit.x;
    float u_RoomLight      = u_AmberRoomLumaSplit.y;
    float u_LumaGain       = u_AmberRoomLumaSplit.z;
    float u_SplitX         = u_AmberRoomLumaSplit.w;
    float u_ExitFade       = u_ExitPad.x;

    vec2 uv = v_UV;
    float exitT = clamp(u_ExitFade, 0.0, 1.0);
    if (exitT > 0.001) {
        /* Gentle cinematic exhale zoom-out as the screensaver dissolves */
        float zoom = 1.0 + exitT * 0.036;
        uv = (uv - vec2(0.5)) / zoom + vec2(0.5);
    }
    float touch_sheen = 0.0;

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

    vec2 sceneSize = vec2(textureSize(u_Scene, 0));
    vec2 px = 1.0 / max(sceneSize, vec2(1.0));
    vec2 vpPx = 1.0 / max(u_Resolution, vec2(1.0));

    /* When supersampling (sceneSize > viewport), apply a crisp 4-tap rotated RGSS filter
       before Contrast Adaptive Sharpening so 1080p->810p/720p downscales without shimmer or blur. */
    vec3 hdr;
    if (sceneSize.x > u_Resolution.x * 1.04 || sceneSize.y > u_Resolution.y * 1.04) {
        vec2 off = vpPx * 0.25;
        vec3 s0 = texture(u_Scene, uv + vec2( off.x,  off.y * 0.5)).rgb;
        vec3 s1 = texture(u_Scene, uv + vec2(-off.x, -off.y * 0.5)).rgb;
        vec3 s2 = texture(u_Scene, uv + vec2(-off.x * 0.5,  off.y)).rgb;
        vec3 s3 = texture(u_Scene, uv + vec2( off.x * 0.5, -off.y)).rgb;
        hdr = (s0 + s1 + s2 + s3) * 0.25;
    } else {
        hdr = texture(u_Scene, uv).rgb;
    }
    vec3 raw_hdr = hdr;

    /* Tuned Contrast Adaptive Sharpening (RCAS) at true scene texel spacing with anti-ringing clamp */
    vec3 nN = texture(u_Scene, uv + vec2(0.0,  px.y)).rgb;
    vec3 nS = texture(u_Scene, uv - vec2(0.0,  px.y)).rgb;
    vec3 nE = texture(u_Scene, uv + vec2(px.x, 0.0)).rgb;
    vec3 nW = texture(u_Scene, uv - vec2(px.x, 0.0)).rgb;
    vec3 mn = min(hdr, min(min(nN, nS), min(nE, nW)));
    vec3 mx = max(hdr, max(max(nN, nS), max(nE, nW)));
    vec3 amp = clamp(min(mn, max(vec3(2.0) - mx, vec3(0.0))) / max(mx, vec3(1e-4)), 0.0, 1.0);
    vec3 w = -0.095 * sqrt(amp);
    vec3 sharp = max((hdr + (nN + nS + nE + nW) * w) / max(vec3(1.0) + 4.0 * w, vec3(0.25)), vec3(0.0));
    hdr = clamp(sharp, mn * 0.92, mx * 1.08);

    vec3 bloom = texture(u_Bloom, uv).rgb;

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

    if (u_Amber > 0.002) {
        float am = clamp(u_Amber, 0.0, 1.0);
        vec3 warm = hdr * vec3(1.04, 0.78, 0.44);
        warm = warm / (vec3(1.0) + warm * 0.24) * 0.86;
        hdr = mix(hdr, warm, am);
    }

    if (abs(u_RoomLight) > 0.005) {
        float rl = clamp(u_RoomLight, -1.0, 1.0);
        if (rl > 0.0) {
            hdr = hdr * (1.0 + 0.14 * rl) + vec3(0.012 * rl);
        } else {
            float d = -rl;
            hdr = pow(max(hdr, vec3(0.0)), vec3(1.0 + 0.09 * d)) * (1.0 - 0.12 * d);
        }
    }

    if (u_LumaGain > 0.05 && abs(u_LumaGain - 1.0) > 0.002) {
        hdr *= clamp(u_LumaGain, 0.65, 1.35);
    }

    bool ab_divider = false;
    if (u_SplitX > 0.01 && u_SplitX < 0.99) {
        if (v_UV.x < u_SplitX) hdr = raw_hdr * u_Exposure;
        ab_divider = (abs(v_UV.x - u_SplitX) < px.x * 1.6);
    }

    vec3 mapped = ACESFilm(max(hdr, vec3(0.0)));
    vec3 srgb = linearToSRGB(mapped);
    if (ab_divider) srgb = mix(srgb, vec3(0.985, 0.842, 0.640), 0.85);

    vec2 bnUV = gl_FragCoord.xy / 64.0;
    float bn = fract(texture(u_BlueNoise, bnUV).r + fract(u_Time * 1.61803398875 * 13.0));
    float tri = bn * 2.0 - 1.0;
    tri = sign(tri) * (1.0 - sqrt(1.0 - abs(tri)));
    srgb += tri * (1.0 / 255.0);

    if (u_Grain > 0.0001) {
        srgb += (bn - 0.5) * u_Grain;
    }

    float outAlpha = 1.0;
    if (exitT > 0.001) {
        /* Soft warm mist dissolve + smooth fade so waking feels calm, never abrupt */
        vec3 mist = mix(srgb, srgb + bloom * 0.22, exitT * 0.55);
        srgb = mist * (1.0 - exitT);
        outAlpha = 1.0 - exitT;
    }

    FragColor = vec4(clamp(srgb, 0.0, 1.0), outAlpha);
}
