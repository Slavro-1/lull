/* Shared Vulkan GLSL 450 prelude (QRhi unified set=0 bindings) auto-prepended to every world fragment/compute shader. */
layout(std140, binding = 0) uniform FunGlobals {
    vec4  u_ResTime;      /* xy = resolution px, z = elapsed time s, w = delta time s */
    vec4  u_Mouse;        /* xy = norm mouse [0,1], zw = smooth parallax [-1,1] */
    vec4  u_Audio;        /* x = bass, y = mid, z = treble, w = beat pulse */
    vec4  u_AudioMeta;    /* x = energy, y = audio_active [0,1], z = audio_gain, w = speed */
    vec4  u_Clock;        /* x = hour(1..12 or 0..23), y = min(0..59), z = sec(0..60), w = day_frac */
    vec4  u_Astro;        /* x = sun_elev(-1..1), y = moon_phase(0..1), z = sidereal_rad, w = weather_kind */
    vec4  u_Weather;      /* x = precip(0..1), y = wind_norm(0..1), z = temp_c, w = weather_valid */
    vec4  u_Param0;       /* custom world sliders 0..3 */
    vec4  u_Param1;       /* custom world sliders 4..7 */
    vec4  u_Flags;        /* x = frame_index, y = has_album_art, z = bloom_scale, w = pass_index */
    vec4  u_Life;         /* x = stillness(0..1), y = lunar_tide(-1..1), z = season_frac(0..1), w = night_depth(0..1) */
    vec4  u_Touch;        /* xy = pointer touch UV [0,1], z = ripple/drag radius, w = damped touch energy [0,1] (0 in saver) */
    vec4  u_Cosmos;       /* x = kp_norm(0..1), y = solar_bz(-1..1), z = iss_prox(0..1), w = meteor_peak(0..1) */
    vec4  u_Date;         /* x = year, y = month(1..12), z = day(1..31), w = weekday(0=Sun..6=Sat) */
    vec4  u_ClockMeta;    /* x = builtin_on(0/1), y = is_pm(0/1), z = is_24h(0/1), w = subtle(0/1) */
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
#define u_BuiltinClock (step(0.5, u_ClockMeta.x) * step(u_ClockMeta.x, 1.5))
#define u_ClassicClock (step(1.5, u_ClockMeta.x))
#define u_ClockPM      (u_ClockMeta.y)
#define u_Clock24h     (u_ClockMeta.z)
#define u_ClockSubtle  (u_ClockMeta.w)

layout(binding = 1) uniform sampler2D u_Pass0;        /* Ping-pong / sim pass 0 */
layout(binding = 2) uniform sampler2D u_Pass1;        /* Ping-pong / sim pass 1 */
layout(binding = 3) uniform sampler2D u_Pass2;        /* Ping-pong / sim pass 2 */
layout(binding = 4) uniform sampler2D u_Pass3;        /* Ping-pong / sim pass 3 */
/* bindings 5, 6, 7 reserved for compute SSBO and rgba16f image2D slots (OpenGL < 8 limit) */
layout(binding = 8) uniform sampler2D u_AudioFFT;     /* 64x1 R32F log spectrum */
layout(binding = 9) uniform sampler2D u_BlueNoise;    /* 64x64 tileable blue noise */
layout(binding = 10) uniform sampler2D u_PlateAlbedo; /* 2.5D PBR Albedo plate */
layout(binding = 11) uniform sampler2D u_PlateNormal; /* 2.5D PBR Normal plate */
layout(binding = 12) uniform sampler2D u_PlateDepth;  /* 2.5D PBR Depth/Roughness plate */
layout(binding = 13) uniform sampler2D u_PlateEmissive;/* 2.5D PBR Emissive/Mask plate */
layout(binding = 14) uniform sampler2D u_AlbumArt;    /* Live MPRIS cover art */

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

/* ── Shared Horological & Geometric Vector Typography SDF Helpers ── */
float fun_seg(vec2 p, vec2 a, vec2 b) {
    vec2 pa = p - a, ba = b - a;
    float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-6), 0.0, 1.0);
    return length(pa - ba * h);
}

/* Exact arc distance: center c, radius r, angles a0..a1 in radians (ccw from +x). */
float fun_arc(vec2 p, vec2 c, float r, float a0, float a1) {
    vec2 q = p - c;
    float a = atan(q.y, q.x);
    float mid = 0.5 * (a0 + a1);
    float halfSpan = 0.5 * (a1 - a0);
    float da = mod(a - mid + 3.14159265, 6.28318530) - 3.14159265;
    if (abs(da) <= halfSpan) return abs(length(q) - r);
    vec2 e0 = c + r * vec2(cos(a0), sin(a0));
    vec2 e1 = c + r * vec2(cos(a1), sin(a1));
    return min(length(p - e0), length(p - e1));
}

/* Crisp geometric sans numeral 0..9 in Y-up box [-0.30..0.30] x [-0.50..0.50]. */
float fun_digit(vec2 p, int n) {
    if (abs(p.x) > 1.25 || abs(p.y) > 1.45) return 1.5;
    float d = 1.5;
    const float PI = 3.14159265;
    if (n == 0) {
        vec2 q = vec2(p.x, max(abs(p.y) - 0.21, 0.0));
        d = abs(length(q) - 0.28);
    } else if (n == 1) {
        d = fun_seg(p, vec2(0.04, -0.49), vec2(0.04, 0.49));
        d = min(d, fun_seg(p, vec2(-0.18, 0.30), vec2(0.04, 0.49)));
    } else if (n == 2) {
        d = fun_arc(p, vec2(0.0, 0.23), 0.26, -0.25, PI * 0.96);
        d = min(d, fun_seg(p, vec2(0.25, 0.16), vec2(-0.27, -0.49)));
        d = min(d, fun_seg(p, vec2(-0.27, -0.49), vec2(0.28, -0.49)));
    } else if (n == 3) {
        d = fun_arc(p, vec2(-0.01, 0.24), 0.25, -PI * 0.50, PI * 0.88);
        d = min(d, fun_arc(p, vec2(-0.01, -0.24), 0.25, -PI * 0.88, PI * 0.50));
    } else if (n == 4) {
        d = fun_seg(p, vec2(0.14, -0.49), vec2(0.14, 0.49));
        d = min(d, fun_seg(p, vec2(0.14, 0.49), vec2(-0.28, -0.15)));
        d = min(d, fun_seg(p, vec2(-0.28, -0.15), vec2(0.29, -0.15)));
    } else if (n == 5) {
        d = fun_seg(p, vec2(0.24, 0.49), vec2(-0.22, 0.49));
        d = min(d, fun_seg(p, vec2(-0.22, 0.49), vec2(-0.25, 0.05)));
        d = min(d, fun_arc(p, vec2(-0.01, -0.22), 0.27, -PI * 0.88, PI * 0.72));
    } else if (n == 6) {
        d = fun_arc(p, vec2(0.0, -0.22), 0.27, -PI, PI);
        d = min(d, fun_arc(p, vec2(0.04, 0.18), 0.31, PI * 0.36, PI * 1.04));
        d = min(d, fun_seg(p, vec2(-0.27, -0.22), vec2(-0.27, 0.16)));
    } else if (n == 7) {
        d = fun_seg(p, vec2(-0.27, 0.49), vec2(0.27, 0.49));
        d = min(d, fun_seg(p, vec2(0.27, 0.49), vec2(-0.10, -0.49)));
    } else if (n == 8) {
        d = fun_arc(p, vec2(0.0, 0.25), 0.23, -PI, PI);
        d = min(d, fun_arc(p, vec2(0.0, -0.23), 0.26, -PI, PI));
    } else if (n == 9) {
        d = fun_arc(p, vec2(0.0, 0.22), 0.27, -PI, PI);
        d = min(d, fun_arc(p, vec2(-0.04, -0.18), 0.31, -PI * 0.64, 0.04));
        d = min(d, fun_seg(p, vec2(0.27, 0.22), vec2(0.27, -0.16)));
    }
    return d;
}

/* Crisp uppercase letters (ch = ASCII 65..90) in [-0.28..0.28] x [-0.48..0.48]. */
float fun_letter(vec2 p, int ch) {
    if (abs(p.x) > 0.52 || abs(p.y) > 0.72) return 1.0;
    float d = 1.0;
    const float PI = 3.14159265;
    if (ch == 65) { /* A */
        d = fun_seg(p, vec2(-0.27, -0.48), vec2(0.0, 0.48));
        d = min(d, fun_seg(p, vec2(0.0, 0.48), vec2(0.27, -0.48)));
        d = min(d, fun_seg(p, vec2(-0.16, -0.12), vec2(0.16, -0.12)));
    } else if (ch == 66) { /* B */
        d = fun_seg(p, vec2(-0.24, -0.48), vec2(-0.24, 0.48));
        d = min(d, fun_seg(p, vec2(-0.24, 0.48), vec2(0.04, 0.48)));
        d = min(d, fun_seg(p, vec2(-0.24, 0.02), vec2(0.06, 0.02)));
        d = min(d, fun_seg(p, vec2(-0.24, -0.48), vec2(0.06, -0.48)));
        d = min(d, fun_arc(p, vec2(0.04, 0.25), 0.23, -PI * 0.5, PI * 0.5));
        d = min(d, fun_arc(p, vec2(0.06, -0.23), 0.25, -PI * 0.5, PI * 0.5));
    } else if (ch == 67) { /* C */
        vec2 q = vec2(p.x - 0.02, p.y);
        d = fun_arc(vec2(q.x, q.y * 0.68), vec2(0.0, 0.0), 0.31, PI * 0.24, PI * 1.76);
    } else if (ch == 68) { /* D */
        d = fun_seg(p, vec2(-0.24, -0.48), vec2(-0.24, 0.48));
        d = min(d, fun_seg(p, vec2(-0.24, 0.48), vec2(-0.04, 0.48)));
        d = min(d, fun_seg(p, vec2(-0.24, -0.48), vec2(-0.04, -0.48)));
        d = min(d, fun_seg(p, vec2(0.24, -0.20), vec2(0.24, 0.20)));
        d = min(d, fun_arc(p, vec2(-0.04, 0.20), 0.28, 0.0, PI * 0.5));
        d = min(d, fun_arc(p, vec2(-0.04, -0.20), 0.28, -PI * 0.5, 0.0));
    } else if (ch == 69) { /* E */
        d = fun_seg(p, vec2(-0.23, -0.48), vec2(-0.23, 0.48));
        d = min(d, fun_seg(p, vec2(-0.23, 0.48), vec2(0.24, 0.48)));
        d = min(d, fun_seg(p, vec2(-0.23, 0.0), vec2(0.18, 0.0)));
        d = min(d, fun_seg(p, vec2(-0.23, -0.48), vec2(0.24, -0.48)));
    } else if (ch == 70) { /* F */
        d = fun_seg(p, vec2(-0.23, -0.48), vec2(-0.23, 0.48));
        d = min(d, fun_seg(p, vec2(-0.23, 0.48), vec2(0.24, 0.48)));
        d = min(d, fun_seg(p, vec2(-0.23, 0.02), vec2(0.17, 0.02)));
    } else if (ch == 71) { /* G */
        d = fun_arc(vec2(p.x, p.y * 0.68), vec2(0.0, 0.0), 0.31, PI * 0.24, PI * 1.96);
        d = min(d, fun_seg(p, vec2(0.04, -0.02), vec2(0.30, -0.02)));
        d = min(d, fun_seg(p, vec2(0.30, -0.02), vec2(0.30, -0.42)));
    } else if (ch == 72) { /* H */
        d = fun_seg(p, vec2(-0.25, -0.48), vec2(-0.25, 0.48));
        d = min(d, fun_seg(p, vec2(0.25, -0.48), vec2(0.25, 0.48)));
        d = min(d, fun_seg(p, vec2(-0.25, 0.0), vec2(0.25, 0.0)));
    } else if (ch == 73) { /* I */
        d = fun_seg(p, vec2(0.0, -0.48), vec2(0.0, 0.48));
    } else if (ch == 74) { /* J */
        d = fun_seg(p, vec2(0.16, 0.48), vec2(0.16, -0.24));
        d = min(d, fun_arc(p, vec2(-0.06, -0.24), 0.22, -PI * 0.92, 0.0));
    } else if (ch == 76) { /* L */
        d = fun_seg(p, vec2(-0.22, 0.48), vec2(-0.22, -0.48));
        d = min(d, fun_seg(p, vec2(-0.22, -0.48), vec2(0.24, -0.48)));
    } else if (ch == 77) { /* M */
        d = fun_seg(p, vec2(-0.30, -0.48), vec2(-0.30, 0.48));
        d = min(d, fun_seg(p, vec2(-0.30, 0.48), vec2(0.0, -0.10)));
        d = min(d, fun_seg(p, vec2(0.0, -0.10), vec2(0.30, 0.48)));
        d = min(d, fun_seg(p, vec2(0.30, 0.48), vec2(0.30, -0.48)));
    } else if (ch == 78) { /* N */
        d = fun_seg(p, vec2(-0.25, -0.48), vec2(-0.25, 0.48));
        d = min(d, fun_seg(p, vec2(-0.25, 0.48), vec2(0.25, -0.48)));
        d = min(d, fun_seg(p, vec2(0.25, -0.48), vec2(0.25, 0.48)));
    } else if (ch == 79) { /* O */
        vec2 q = vec2(p.x, max(abs(p.y) - 0.16, 0.0));
        d = abs(length(q) - 0.30);
    } else if (ch == 80) { /* P */
        d = fun_seg(p, vec2(-0.23, -0.48), vec2(-0.23, 0.48));
        d = min(d, fun_seg(p, vec2(-0.23, 0.48), vec2(0.04, 0.48)));
        d = min(d, fun_seg(p, vec2(-0.23, 0.02), vec2(0.04, 0.02)));
        d = min(d, fun_arc(p, vec2(0.04, 0.25), 0.23, -PI * 0.5, PI * 0.5));
    } else if (ch == 82) { /* R */
        d = fun_seg(p, vec2(-0.23, -0.48), vec2(-0.23, 0.48));
        d = min(d, fun_seg(p, vec2(-0.23, 0.48), vec2(0.04, 0.48)));
        d = min(d, fun_seg(p, vec2(-0.23, 0.02), vec2(0.04, 0.02)));
        d = min(d, fun_arc(p, vec2(0.04, 0.25), 0.23, -PI * 0.5, PI * 0.5));
        d = min(d, fun_seg(p, vec2(0.04, 0.02), vec2(0.26, -0.48)));
    } else if (ch == 83) { /* S */
        d = fun_arc(p, vec2(0.0, 0.24), 0.23, PI * 0.12, PI * 1.48);
        d = min(d, fun_arc(p, vec2(0.0, -0.23), 0.24, -PI * 0.88, PI * 0.48));
    } else if (ch == 84) { /* T */
        d = fun_seg(p, vec2(0.0, -0.48), vec2(0.0, 0.48));
        d = min(d, fun_seg(p, vec2(-0.28, 0.48), vec2(0.28, 0.48)));
    } else if (ch == 85) { /* U */
        d = fun_seg(p, vec2(-0.25, 0.48), vec2(-0.25, -0.22));
        d = min(d, fun_seg(p, vec2(0.25, 0.48), vec2(0.25, -0.22)));
        d = min(d, fun_arc(p, vec2(0.0, -0.22), 0.25, -PI, 0.0));
    } else if (ch == 86) { /* V */
        d = fun_seg(p, vec2(-0.27, 0.48), vec2(0.0, -0.48));
        d = min(d, fun_seg(p, vec2(0.0, -0.48), vec2(0.27, 0.48)));
    } else if (ch == 87) { /* W */
        d = fun_seg(p, vec2(-0.34, 0.48), vec2(-0.17, -0.48));
        d = min(d, fun_seg(p, vec2(-0.17, -0.48), vec2(0.0, 0.08)));
        d = min(d, fun_seg(p, vec2(0.0, 0.08), vec2(0.17, -0.48)));
        d = min(d, fun_seg(p, vec2(0.17, -0.48), vec2(0.34, 0.48)));
    } else if (ch == 89) { /* Y */
        d = fun_seg(p, vec2(-0.27, 0.48), vec2(0.0, 0.0));
        d = min(d, fun_seg(p, vec2(0.27, 0.48), vec2(0.0, 0.0)));
        d = min(d, fun_seg(p, vec2(0.0, 0.0), vec2(0.0, -0.48)));
    }
    return d;
}

/* Unit-height live time string (e.g. "11:24 PM" or "23:24"). align: 0=left, 1=center, 2=right. */
float fun_clock_time_d(vec2 p, bool show_ampm, int align) {
    int hr = int(u_Clock.x + 0.01);
    int mn = int(u_Clock.y + 0.01);
    bool two_hr = (u_Clock24h > 0.5) || (hr >= 10);
    bool ampm = show_ampm && (u_Clock24h < 0.5);
    float sp = 0.78;
    float col_w = 0.36;
    float base_w = (two_hr ? sp * 2.0 : sp) + col_w + sp * 2.0;
    float total_w = base_w + (ampm ? 0.92 : 0.0);
    float x0 = (align == 1) ? -total_w * 0.5 : (align == 2 ? -total_w : 0.0);
    float x = x0 + 0.35;
    float d = 10.0;
    if (two_hr) {
        d = min(d, fun_digit(p - vec2(x, 0.0), hr / 10));
        x += sp;
    }
    d = min(d, fun_digit(p - vec2(x, 0.0), hr % 10));
    x += sp * 0.5 + col_w * 0.5 - 0.04;
    /* Crisp circular colon dots */
    d = min(d, length(p - vec2(x, 0.21)) - 0.032);
    d = min(d, length(p - vec2(x, -0.21)) - 0.032);
    x += col_w * 0.5 + sp * 0.5 - 0.04;
    d = min(d, fun_digit(p - vec2(x, 0.0), mn / 10));
    x += sp;
    d = min(d, fun_digit(p - vec2(x, 0.0), mn % 10));
    if (ampm) {
        vec2 ap = (p - vec2(x + 0.62, -0.25)) / 0.38;
        int c0 = (u_ClockPM > 0.5) ? 80 : 65; /* P or A */
        float ad = min(fun_letter(ap, c0), fun_letter(ap - vec2(0.84, 0.0), 77)); /* M */
        d = min(d, ad * 0.38);
    }
    return d;
}

/* Unit-height live date string ("SUN · DEC 20") reading u_Date. align: 0=left, 1=center, 2=right. */
float fun_clock_date_d(vec2 p, int align) {
    const int WD[21] = int[21](
        83,85,78,  77,79,78,  84,85,69,  87,69,68,  84,72,85,  70,82,73,  83,65,84
    );
    const int MO[36] = int[36](
        74,65,78,  70,69,66,  77,65,82,  65,80,82,  77,65,89,  74,85,78,
        74,85,76,  65,85,71,  83,69,80,  79,67,84,  78,79,86,  68,69,67
    );
    int wd = clamp(int(u_Date.w + 0.01), 0, 6);
    int mo = clamp(int(u_Date.y + 0.01) - 1, 0, 11);
    int dy = clamp(int(u_Date.z + 0.01), 1, 31);
    bool two_dy = (dy >= 10);
    float sp = 0.86;
    float total_w = 3.0 * sp + 0.72 + 3.0 * sp + 0.46 + (two_dy ? 2.0 * sp : sp);
    float x = (align == 1) ? -total_w * 0.5 : (align == 2 ? -total_w : 0.0);
    x += 0.35;
    float d = 10.0;
    for (int i = 0; i < 3; ++i) {
        d = min(d, fun_letter(p - vec2(x, 0.0), WD[wd * 3 + i]));
        x += sp;
    }
    d = min(d, length(p - vec2(x + 0.02, 0.0)) - 0.055);
    x += 0.72;
    for (int i = 0; i < 3; ++i) {
        d = min(d, fun_letter(p - vec2(x, 0.0), MO[mo * 3 + i]));
        x += sp;
    }
    x += 0.46;
    if (two_dy) {
        d = min(d, fun_digit(p - vec2(x, 0.0), dy / 10));
        x += sp;
    }
    d = min(d, fun_digit(p - vec2(x, 0.0), dy % 10));
    return d;
}

/* Unit-height stacked vertical numerals (HH over MM) for Tategaki/cartouche clocks. */
float fun_clock_stack_d(vec2 p) {
    int hr = int(u_Clock.x + 0.01);
    int mn = int(u_Clock.y + 0.01);
    float sp = 0.78;
    float d = fun_digit(p - vec2(-sp * 0.5, 0.66), hr / 10);
    d = min(d, fun_digit(p - vec2(sp * 0.5, 0.66), hr % 10));
    d = min(d, fun_digit(p - vec2(-sp * 0.5, -0.66), mn / 10));
    d = min(d, fun_digit(p - vec2(sp * 0.5, -0.66), mn % 10));
    return d;
}

/* Tapered analog clock hand SDF (Y-up, 12 o'clock = (0, +1)). */
float fun_clock_hand(vec2 p, float phase, float len, float back, float w0, float w1) {
    float a = phase * 6.283185307;
    vec2 dir = vec2(sin(a), cos(a));
    float t = clamp(dot(p, dir), -back, len);
    float f = clamp((t + back) / max(len + back, 1e-4), 0.0, 1.0);
    return length(p - dir * t) - mix(w0, w1, f);
}
