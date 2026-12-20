/* Shared GLSL 4.60 prelude auto-prepended to every world fragment/compute shader. */
layout(std140, binding = 0) uniform FunGlobals {
    vec4  u_ResTime;      /* xy = resolution px, z = elapsed time s, w = delta time s */
    vec4  u_Mouse;        /* xy = norm mouse [0,1], zw = smooth parallax [-1,1] */
    vec4  u_Audio;        /* x = bass, y = mid, z = treble, w = beat pulse */
    vec4  u_AudioMeta;    /* x = energy, y = audio_active [0,1], z = audio_gain, w = speed */
    vec4  u_Clock;        /* x = hour(0..23), y = min(0..59), z = sec(0..60), w = day_frac */
    vec4  u_Astro;        /* x = sun_elev(-1..1), y = moon_phase(0..1), z = sidereal_rad, w = weather_kind */
    vec4  u_Weather;      /* x = precip(0..1), y = wind_norm(0..1), z = temp_c, w = weather_valid */
    vec4  u_Param0;       /* custom world sliders 0..3 */
    vec4  u_Param1;       /* custom world sliders 4..7 */
    vec4  u_Flags;        /* x = frame_index, y = has_album_art, z = bloom_scale, w = pass_index */
    vec4  u_Life;         /* x = stillness(0..1), y = lunar_tide(-1..1), z = season_frac(0..1), w = night_depth(0..1) */
    vec4  u_Touch;        /* xy = pointer touch UV [0,1], z = ripple/drag radius, w = damped touch energy [0,1] (0 in saver) */
    vec4  u_Cosmos;       /* x = kp_norm(0..1), y = solar_bz(-1..1), z = iss_prox(0..1), w = meteor_peak(0..1) */
};

#define u_Resolution   (u_ResTime.xy)
#define u_Time         (u_ResTime.z)
#define u_Delta        (u_ResTime.w)
#define u_MouseUV      (u_Mouse.xy)
#define u_Parallax     (u_Mouse.zw)
#define u_Bass         (u_Audio.x)
#define u_Mid          (u_Audio.y)
#define u_Treble       (u_Audio.z)
#define u_Beat         (u_Audio.w)
#define u_Energy       (u_AudioMeta.x)
#define u_AudioActive  (u_AudioMeta.y)
#define u_AudioGain    (u_AudioMeta.z)
#define u_Speed        (u_AudioMeta.w)
#define u_SunElev      (u_Astro.x)
#define u_MoonPhase    (u_Astro.y)
#define u_Sidereal     (u_Astro.z)
#define u_WeatherKind  (u_Astro.w)
#define u_Precip       (u_Weather.x)
#define u_Wind         (u_Weather.y)
#define u_Frame        (u_Flags.x)
#define u_HasAlbumArt  (u_Flags.y)
#define u_Stillness    (u_Life.x)
#define u_Tide         (u_Life.y)
#define u_Season       (u_Life.z)
#define u_NightDepth   (u_Life.w)
#define u_TouchUV      (u_Touch.xy)
#define u_TouchEnergy  (u_Touch.w)
#define u_KpNorm       (u_Cosmos.x)
#define u_SolarBz      (u_Cosmos.y)
#define u_IssProx      (u_Cosmos.z)
#define u_MeteorPeak   (u_Cosmos.w)

layout(binding = 0) uniform sampler2D u_Pass0;        /* Ping-pong / sim pass 0 */
layout(binding = 1) uniform sampler2D u_Pass1;        /* Ping-pong / sim pass 1 */
layout(binding = 2) uniform sampler2D u_Pass2;        /* Ping-pong / sim pass 2 */
layout(binding = 3) uniform sampler2D u_Pass3;        /* Ping-pong / sim pass 3 */
layout(binding = 4) uniform sampler2D u_AudioFFT;     /* 64x1 R32F log spectrum */
layout(binding = 5) uniform sampler2D u_BlueNoise;    /* 64x64 tileable blue noise */
layout(binding = 6) uniform sampler2D u_PlateAlbedo;  /* 2.5D PBR Albedo plate */
layout(binding = 7) uniform sampler2D u_PlateNormal;  /* 2.5D PBR Normal plate */
layout(binding = 8) uniform sampler2D u_PlateDepth;   /* 2.5D PBR Depth/Roughness plate */
layout(binding = 9) uniform sampler2D u_PlateEmissive;/* 2.5D PBR Emissive/Mask plate */
layout(binding = 10) uniform sampler2D u_AlbumArt;    /* Live MPRIS cover art */

float fun_fft(float norm_freq) {
    return texture(u_AudioFFT, vec2(clamp(norm_freq, 0.0, 1.0), 0.5)).r * u_AudioGain;
}

float fun_hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

vec2 fun_hash22(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.xx + p3.yz) * p3.zy);
}

float fun_noise2(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = fun_hash12(i);
    float b = fun_hash12(i + vec2(1.0, 0.0));
    float c = fun_hash12(i + vec2(0.0, 1.0));
    float d = fun_hash12(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

float fun_fbm(vec2 p) {
    float v = 0.0;
    float a = 0.5;
    mat2 rot = mat2(0.80, -0.60, 0.60, 0.80);
    for (int i = 0; i < 5; ++i) {
        v += a * fun_noise2(p);
        p = rot * p * 2.02 + vec2(17.3, 9.2);
        a *= 0.5;
    }
    return v;
}

float fun_sd_rounded_box(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + r;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

vec3 fun_srgb_to_linear(vec3 c) {
    return pow(max(c, vec3(0.0)), vec3(2.2));
}
