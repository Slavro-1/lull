// Phosphor — Curved-glass analog vector CRT oscilloscope in quiet studio light.
// Pure procedural GLSL 330-compatible fragment shader: dual-plane glass parallax,
// quadratic-refined 3D harmonic Lissajous persistence ribbons with continuous
// inverse-velocity dwell, P31 / P7 cascade / P12 amber phosphor science, etched
// edge-lit graticule, and 24-hour solar + real lunar-phase studio reflections.

const float PI  = 3.14159265359;
const float TAU = 6.28318530718;
const float LOG2E = 1.44269504089;
const int   TRACE_SEGS = 160;

vec2 ph_cmul(vec2 a, vec2 b) {
    return vec2(a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x);
}

float ph_gauss(float x) {
    return exp2(-x * x);
}

// Smooth normalized 24h cycle weights: x=night, y=sunset, z=morning, w=day
vec4 ph_dayWeights(float sunElev) {
    float wNight   = smoothstep(-0.02, -0.18, sunElev);
    float wSunset  = exp(-pow((sunElev - 0.025) / 0.068, 2.0));
    float wMorning = exp(-pow((sunElev - 0.215) / 0.088, 2.0));
    float wDay     = smoothstep(0.26, 0.44, sunElev);
    float total    = max(wNight + wSunset + wMorning + wDay, 1e-4);
    return vec4(wNight, wSunset, wMorning, wDay) / total;
}

// Segment distance returning vec2(distance, param_h in [0,1])
vec2 ph_segDistParam(vec2 p, vec2 a, vec2 b) {
    vec2 pa = p - a;
    vec2 ba = b - a;
    float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-6), 0.0, 1.0);
    return vec2(length(pa - ba * h), h);
}

// Dual-stage phosphor emission color as a function of trail age s in [0,1] and phosphor tone [0,1].
// tone=0.0: Tektronix P31 teal-emerald
// tone=0.5: Historical P7 dual-layer cascade (ice-cyan flash -> warm amber-gold phosphorescence)
// tone=1.0: Vintage P12 warm amber-ochre
vec3 ph_phosphorColor(float age, float tone, bool isHalation) {
    float a = clamp(age, 0.0, 1.0);
    vec3 col;
    if (tone < 0.5) {
        // P31 Jade-Emerald
        vec3 c31 = mix(vec3(0.76, 1.48, 1.32), vec3(0.11, 0.94, 0.68), smoothstep(0.0, 0.26, a));
        c31 = mix(c31, vec3(0.03, 0.42, 0.32), smoothstep(0.26, 1.0, a));
        if (tone <= 0.001) {
            col = c31;
        } else {
            // P7 Cascade
            vec3 c7 = mix(vec3(0.84, 1.36, 1.52), vec3(0.58, 0.96, 0.62), smoothstep(0.0, 0.18, a));
            c7 = mix(c7, vec3(1.12, 0.56, 0.14), smoothstep(0.14, 0.62, a));
            col = mix(c31, c7, tone * 2.0);
        }
    } else {
        // P12 Warm Amber-Gold
        vec3 c12 = mix(vec3(1.56, 1.24, 0.68), vec3(1.22, 0.58, 0.14), smoothstep(0.0, 0.28, a));
        c12 = mix(c12, vec3(0.68, 0.24, 0.04), smoothstep(0.28, 1.0, a));
        if (tone >= 0.999) {
            col = c12;
        } else {
            // P7 Cascade
            vec3 c7 = mix(vec3(0.84, 1.36, 1.52), vec3(0.58, 0.96, 0.62), smoothstep(0.0, 0.18, a));
            c7 = mix(c7, vec3(1.12, 0.56, 0.14), smoothstep(0.14, 0.62, a));
            col = mix(c7, c12, (tone - 0.5) * 2.0);
        }
    }

    if (isHalation) {
        // Internal glass scatter shifts slightly warmer/deeper than the hot electron core
        vec3 halTint = mix(vec3(0.45, 0.95, 0.85), vec3(1.05, 0.68, 0.34), smoothstep(0.22, 0.85, tone));
        col *= halTint;
    }
    return col;
}

vec3 ph_secondaryColor(float tone) {
    vec3 c31 = vec3(0.20, 0.72, 0.92);
    vec3 c7  = vec3(0.32, 0.84, 0.96);
    vec3 c12 = vec3(0.96, 0.74, 0.36);
    return (tone < 0.5) ? mix(c31, c7, tone * 2.0) : mix(c7, c12, (tone - 0.5) * 2.0);
}

// 3D harmonic Lissajous knot projected to CRT plane: returns vec3(x, y, depth_z)
vec3 ph_evalLissajous(float s, float t, float drift, float spanRad, float audioAmp, vec2 center, float radius) {
    float theta = t * (0.58 + 0.32 * drift) - s * spanRad;
    float slow  = t * (0.068 + 0.048 * drift);

    // Smooth meditative harmonic morph across pure musical intervals
    float mWave = 0.5 - 0.5 * cos(t * 0.052);
    float morph = smoothstep(0.14, 0.86, mWave) * (0.30 + 0.70 * drift);

    // Interval A: 3:2 Perfect Fifth
    vec3 kA = vec3(
        sin(3.0 * theta + slow * 1.10),
        sin(2.0 * theta + 0.48),
        cos(3.0 * theta - slow * 0.72)
    );

    // Interval B: 4:3 Fourth enriched with subtle 5:4 overtone
    vec3 kB = vec3(
        sin(4.0 * theta + slow * 0.86) * 0.82 + 0.18 * sin(5.0 * theta - slow * 0.90),
        sin(3.0 * theta + 1.04) * 0.84 + 0.16 * cos(2.0 * theta + slow * 1.25),
        cos(4.0 * theta + 0.38)
    );

    vec3 q = mix(kA, kB, morph);
    q.x += 0.075 * drift * sin(5.0 * theta + slow * 1.65);
    q.y += 0.065 * drift * cos(5.0 * theta - slow * 1.35);

    float breathe = 0.93 + 0.06 * sin(t * 0.22) + audioAmp * 0.085;
    q *= breathe;

    // Gentle 3D orbital precession + subtle mouse parallax tilt
    float yaw   = t * 0.082 + u_Parallax.x * 0.22;
    float pitch = 0.26 * sin(t * 0.060 + 0.75) + u_Parallax.y * 0.15;
    float cy = cos(yaw),   sy = sin(yaw);
    float cp = cos(pitch), sp = sin(pitch);

    vec3 r1 = vec3(cy * q.x + sy * q.z, q.y, -sy * q.x + cy * q.z);
    vec3 r2 = vec3(r1.x, cp * r1.y - sp * r1.z, sp * r1.y + cp * r1.z);

    float persp = 1.0 / (2.75 - 0.38 * r2.z);
    vec2 proj = center + vec2(r2.x * 1.24, r2.y * 0.92) * (radius * 2.45 * persp);
    return vec3(proj, r2.z);
}

// Analytical Channel B standing Fourier harmonic trace + its derivative wrt x
vec2 ph_evalCarrier(float x, float t, float drift, float audioLive) {
    float env = exp(-x * x * 2.15);
    float dEnv = -4.30 * x * env;

    float k1 = 6.6 + 2.4 * drift;
    float k2 = 13.8 + 4.8 * drift;
    float ph1 = t * 0.42;
    float ph2 = -t * 0.68 + 1.1;

    float a1 = 0.056 + 0.022 * drift + 0.028 * audioLive * clamp(u_Bass * u_AudioGain, 0.0, 1.2);
    float a2 = 0.022 + 0.016 * drift + 0.022 * audioLive * clamp(u_Mid * u_AudioGain, 0.0, 1.2);

    float w  = a1 * sin(k1 * x + ph1) + a2 * sin(k2 * x + ph2);
    float dw = a1 * k1 * cos(k1 * x + ph1) + a2 * k2 * cos(k2 * x + ph2);

    float y  = -0.022 + w * env;
    float dy = dw * env + w * dEnv;
    return vec2(y, dy);
}

// Soft defocused studio room & mullioned window reflection on curved borosilicate glass
vec3 ph_studioReflection(vec3 R, vec4 cw, float moonIllum, float rainAmt, float t) {
    // Map reflected direction to a soft virtual studio wall behind the viewer
    vec2 envP = R.xy / max(abs(R.z), 0.35);

    // Subtle dark architectural wall & wooden bench bounce below
    vec3 wallNight   = vec3(0.014, 0.019, 0.032);
    vec3 wallSunset  = vec3(0.068, 0.034, 0.030);
    vec3 wallMorning = vec3(0.072, 0.066, 0.062);
    vec3 wallDay     = vec3(0.068, 0.082, 0.104);
    vec3 envCol = wallNight * cw.x + wallSunset * cw.y + wallMorning * cw.z + wallDay * cw.w;

    // Warm desk-wood bounce along lower reflection horizon
    float deskBand = smoothstep(0.02, -0.45, envP.y);
    vec3 deskTint = vec3(0.052, 0.028, 0.014) * (cw.x * 0.55 + cw.y * 1.15 + cw.z * 0.95 + cw.w * 0.65);
    envCol += deskTint * deskBand;

    // Soft defocused tall studio window positioned upper-right (leaves top_left clock dark & quiet)
    vec2 winC = vec2(0.30, 0.18);
    vec2 wq = envP - winC;
    float winBox = fun_sd_rounded_box(wq, vec2(0.34, 0.28), 0.035);
    float winMask = 1.0 - smoothstep(-0.045, 0.095, winBox);

    // Soft architectural mullion crossbars inside the reflected window
    float mullV = 1.0 - smoothstep(0.008, 0.032, abs(wq.x));
    float mullH = 1.0 - smoothstep(0.008, 0.032, abs(wq.y - 0.03));
    float paneMask = winMask * (1.0 - max(mullV, mullH) * 0.84);

    if (paneMask > 0.001) {
        float wy = clamp((wq.y + 0.28) / 0.56, 0.0, 1.0);

        vec3 skyTop = vec3(0.016, 0.028, 0.068) * cw.x * (0.65 + 0.55 * moonIllum)
                    + vec3(0.18,  0.10,  0.22)  * cw.y
                    + vec3(0.28,  0.48,  0.76)  * cw.z
                    + vec3(0.34,  0.54,  0.82)  * cw.w;
        vec3 skyBot = vec3(0.045, 0.072, 0.135) * cw.x * (0.65 + 0.55 * moonIllum)
                    + vec3(0.88,  0.38,  0.16)  * cw.y
                    + vec3(0.96,  0.78,  0.54)  * cw.z
                    + vec3(0.68,  0.80,  0.90)  * cw.w;
        vec3 winSky = mix(skyBot, skyTop, pow(wy, 0.85));

        // Gentle morning venetian-blind/eave softness
        if (cw.z > 0.05) {
            float slats = 0.82 + 0.18 * sin(wq.y * 46.0 - wq.x * 8.0);
            winSky *= mix(1.0, slats, cw.z * 0.45);
        }

        // Real-phase reflected astronomical Moon softly visible in the night window pane
        if (cw.x > 0.12) {
            float nightArc = clamp((fract(u_Clock.w + 0.5) - 0.5) * 0.9, -0.45, 0.45);
            vec2 moonC = vec2(0.10 + nightArc * 0.26, 0.11 - nightArc * nightArc * 0.12);
            vec2 mq = wq - moonC;
            float md = length(mq);
            float mR = 0.058;
            // Soft lunar corona in the blurred window reflection
            winSky += vec3(0.24, 0.34, 0.56) * ph_gauss(md / 0.14) * cw.x * (0.18 + 0.82 * moonIllum);
            if (md < mR * 1.45) {
                vec2 mn = mq / mR;
                float r2 = dot(mn, mn);
                float disc = 1.0 - smoothstep(0.76, 1.38, r2);
                float mz = sqrt(max(0.0, 1.0 - min(r2, 1.0)));
                vec3 nM = normalize(vec3(mn.x, mn.y, mz + 0.08));
                float pAng = u_MoonPhase * TAU;
                vec3 mSun = normalize(vec3(sin(pAng), 0.14 * sin(pAng), -cos(pAng)));
                float lit = smoothstep(-0.08, 0.22, dot(nM, mSun));
                vec3 moonCol = mix(vec3(0.05, 0.07, 0.12), vec3(0.92, 0.94, 1.02), lit);
                winSky = mix(winSky, moonCol, disc * cw.x * 0.82);
            }
        }

        // Subtle animated rain-dappled refraction on the reflected window when real-world rain is active
        if (rainAmt > 0.02) {
            float rainFlow = fun_noise2(vec2(wq.x * 24.0, wq.y * 18.0 + t * 0.95));
            winSky *= mix(1.0, 0.82 + 0.34 * rainFlow, rainAmt * 0.55);
        }

        envCol = mix(envCol, winSky, paneMask);
    }

    // Soft warm incandescent bench-lamp pool reflected on the lower-right glass shoulder at night/dusk
    float lampVis = cw.x * 0.92 + cw.y * 0.55;
    if (lampVis > 0.02) {
        vec2 lq = envP - vec2(0.46, -0.34);
        float lampSpot = ph_gauss(length(lq * vec2(0.95, 1.25)) / 0.24);
        envCol += vec3(0.42, 0.22, 0.08) * lampSpot * lampVis;
    }

    return envCol;
}

void main() {
    float t = u_Time;
    float aspect = u_Resolution.x / max(u_Resolution.y, 1.0);
    float pxSize = 1.0 / max(u_Resolution.y, 1.0);

    // Custom sliders (u_Param0)
    float driftP = clamp(u_Param0.x, 0.0, 1.0);
    float toneP  = clamp(u_Param0.y, 0.0, 1.0);
    float persP  = clamp(u_Param0.z, 0.0, 1.0);
    float gratP  = clamp(u_Param0.w, 0.0, 1.0);

    // 24h solar & astronomical lunar state
    vec4 cw = ph_dayWeights(u_SunElev);
    float dayLum = cw.w + cw.z * 0.78 + cw.y * 0.32;
    float moonIllum = 0.5 - 0.5 * cos(u_MoonPhase * TAU);
    float rainAmt = (u_Weather.w > 0.5) ? clamp(u_Precip, 0.0, 1.0) : 0.0;
    float audioLive = clamp(u_AudioActive, 0.0, 1.0);
    float audioAmp  = audioLive * clamp((u_Bass * 0.55 + u_Mid * 0.35 + u_Treble * 0.15) * u_AudioGain, 0.0, 1.25);

    // Screen coordinates centered at (0, 0), height = 1.0, width = aspect
    vec2 p = (v_UV - 0.5) * vec2(aspect, 1.0);
    vec2 ndc = v_UV * 2.0 - 1.0;

    // ── 1. Curved Borosilicate CRT Glass Geometry & Dual-Plane Optical Parallax ──
    float r2Norm = dot(ndc * vec2(0.88, 1.0), ndc * vec2(0.88, 1.0));
    float barrel = 1.0 + 0.072 * r2Norm;
    vec2 glassP = p * barrel;

    // 3D convex glass surface normal for Schlick Fresnel reflections & bevel shading
    vec3 glassN = normalize(vec3(ndc.x * 0.31, ndc.y * 0.24, 1.0));
    vec3 viewV  = vec3(0.0, 0.0, 1.0);
    float ndv   = max(dot(glassN, viewV), 0.0);
    float fresnel = 0.032 + 0.30 * pow(1.0 - ndv, 4.0);

    // Internal phosphor layer lies ~8mm behind the curved glass faceplate
    vec2 phosP = glassP + glassN.xy * 0.018 + u_Parallax * vec2(0.016, 0.012);

    // Subtle magnetic beam deflection on user touch (calm damped yoke bend)
    float touchGlow = 0.0;
    if (u_TouchEnergy > 0.002) {
        vec2 tP = (u_TouchUV - 0.5) * vec2(aspect, 1.0) * barrel;
        vec2 td = phosP - tP;
        float td2 = dot(td, td);
        float field = exp(-td2 * 18.0) * u_TouchEnergy;
        phosP += vec2(-td.y, td.x) * (field * 0.14) - td * (field * 0.18);
        touchGlow = exp(-td2 * 36.0) * u_TouchEnergy;
    }

    // Subtle recessed outer CRT mask & rounded anodized bezel along extreme screen margin
    vec2 bezelHalf = vec2(aspect * 0.5 - 0.016, 0.5 - 0.016);
    float dTube = fun_sd_rounded_box(p, bezelHalf, 0.068);
    float insideGlass = 1.0 - smoothstep(-0.0035, 0.0025, dTube);
    float innerShadow = smoothstep(0.0, -0.058, dTube);

    // Quiet sanctuary mask in top_left so graticule never clutters Classic or Built-in clock
    float clockActive = max(u_BuiltinClock, u_ClassicClock);
    vec2 clkCenter = vec2(-aspect * 0.5 + 0.22, 0.355);
    float clkQuiet = exp(-dot((glassP - clkCenter) * vec2(2.6, 5.2), (glassP - clkCenter) * vec2(2.6, 5.2)));
    float gratAtten = 1.0 - 0.72 * clkQuiet * clockActive;

    // ── 2. Matte Aluminized Phosphor Coat Base (Reacts Tastefully to Ambient Room Light) ──
    float grainFine = fun_noise2(phosP * 320.0);
    float grainSoft = fun_noise2(phosP * 44.0 + vec2(3.7, 1.9));
    // Ultra-delicate shadow-mask / phosphor bed micro-texture (fades smoothly so zero moire)
    float scanMicro = 0.965 + 0.035 * sin(phosP.y * u_Resolution.y * 0.78);
    scanMicro = mix(1.0, scanMicro, smoothstep(480.0, 900.0, u_Resolution.y) * 0.45);

    vec3 coatNight = mix(vec3(0.006, 0.013, 0.012), vec3(0.012, 0.010, 0.007), toneP);
    vec3 coatDay   = mix(vec3(0.028, 0.044, 0.042), vec3(0.044, 0.038, 0.030), toneP);
    vec3 coatDusk  = mix(vec3(0.020, 0.022, 0.024), vec3(0.034, 0.022, 0.016), toneP);
    vec3 col = coatNight * cw.x + coatDusk * cw.y + mix(coatDusk, coatDay, 0.72) * cw.z + coatDay * cw.w;
    col *= (0.86 + 0.14 * grainSoft) * (0.94 + 0.06 * grainFine) * scanMicro;
    // Slight dark domed falloff toward tube corners
    col *= 0.62 + 0.38 * innerShadow;

    // ── 3. Primary Channel A: Quadratic-Refined 3D Lissajous Persistence Ribbon ──
    float fitScale = min(1.0, aspect / 1.48);
    vec2 traceCenter = vec2(0.065 * fitScale, -0.024);
    float traceRadius = 0.315 * fitScale;
    float spanRad = mix(2.1, 4.35, persP) * PI;
    float invSegs = 1.0 / float(TRACE_SEGS);
    float invDTheta = 1.0 / max(invSegs * spanRad, 1e-4);

    // Beam widths scale gently with resolution and persistence slider
    float wCoreBase = max(0.0029, pxSize * 1.60);
    float wGlowBase = mix(0.015, 0.024, persP);
    float wHalBase  = mix(0.070, 0.118, persP);
    float decayExp  = mix(2.85, 1.08, persP);

    // max()-composited core & inner glow eliminate vertex doubling while preserving
    // the full bright-head -> fading-tail persistence gradient across self-crossings.
    vec3 coreMax  = vec3(0.0);
    vec3 glowMax  = vec3(0.0);
    vec3 halAccum = vec3(0.0);

    // Precompute frame-constant harmonic, rotation, and projection coefficients once per pixel.
    // All 8 Lissajous terms are strictly linear in (cos(k*theta), sin(k*theta)) for k = 2..5,
    // so morph, drift, breathe, yaw, pitch, and aspect scale fold into 4 harmonic basis vectors.
    float theta0 = t * (0.58 + 0.32 * driftP);
    float dTheta = invSegs * spanRad;
    float slow   = t * (0.068 + 0.048 * driftP);
    float mWave  = 0.5 - 0.5 * cos(t * 0.052);
    float morph  = smoothstep(0.14, 0.86, mWave) * (0.30 + 0.70 * driftP);
    float oneMm  = 1.0 - morph;

    float breathe = 0.93 + 0.06 * sin(t * 0.22) + audioAmp * 0.085;
    float yaw     = t * 0.082 + u_Parallax.x * 0.22;
    float pitch   = 0.26 * sin(t * 0.060 + 0.75) + u_Parallax.y * 0.15;
    float cy = cos(yaw),   sy = sin(yaw);
    float cp = cos(pitch), sp = sin(pitch);

    // Helper basis weights: sin(k*th + p) = dot(z_k, vec2(sin(p), cos(p)))
    //                       cos(k*th + p) = dot(z_k, vec2(cos(p), -sin(p)))
    vec2 bA3x = vec2(sin(slow * 1.10),  cos(slow * 1.10)) * oneMm;
    vec2 bA2y = vec2(sin(0.48),         cos(0.48)) * oneMm;
    vec2 bA3z = vec2(cos(-slow * 0.72), -sin(-slow * 0.72)) * oneMm;

    vec2 bB4x = vec2(sin(slow * 0.86),  cos(slow * 0.86)) * (0.82 * morph);
    vec2 bB5x = vec2(sin(-slow * 0.90), cos(-slow * 0.90)) * (0.18 * morph)
              + vec2(sin(slow * 1.65),  cos(slow * 1.65)) * (0.075 * driftP);
    vec2 bB3y = vec2(sin(1.04),         cos(1.04)) * (0.84 * morph);
    vec2 bB2y = vec2(cos(slow * 1.25),  -sin(slow * 1.25)) * (0.16 * morph);
    vec2 bB4z = vec2(cos(0.38),         -sin(0.38)) * morph;
    vec2 bD5y = vec2(cos(-slow * 1.35), -sin(-slow * 1.35)) * (0.065 * driftP);

    vec2 qx2 = vec2(0.0);  vec2 qy2 = bA2y + bB2y;  vec2 qz2 = vec2(0.0);
    vec2 qx3 = bA3x;       vec2 qy3 = bB3y;         vec2 qz3 = bA3z;
    vec2 qx4 = bB4x;       vec2 qy4 = vec2(0.0);    vec2 qz4 = bB4z;
    vec2 qx5 = bB5x;       vec2 qy5 = bD5y;         vec2 qz5 = vec2(0.0);

    // Combined 3D rotation * breathe matrix rows: r2 = M * q
    // r2.x =  cy*q.x + sy*q.z
    // r2.y = -sp*(-sy*q.x + cy*q.z) + cp*q.y = (sp*sy)*q.x + cp*q.y + (-sp*cy)*q.z
    // r2.z =  cp*(-sy*q.x + cy*q.z) + sp*q.y = (-cp*sy)*q.x + sp*q.y + (cp*cy)*q.z
    float projScale = traceRadius * 2.45 * breathe;
    float pxScale = 1.24 * projScale;
    float pyScale = 0.92 * projScale;

    vec2 rx2 = (cy * qx2 + sy * qz2) * pxScale;
    vec2 ry2 = (sp * sy * qx2 + cp * qy2 - sp * cy * qz2) * pyScale;
    vec2 rz2 = (-cp * sy * qx2 + sp * qy2 + cp * cy * qz2) * breathe;

    vec2 rx3 = (cy * qx3 + sy * qz3) * pxScale;
    vec2 ry3 = (sp * sy * qx3 + cp * qy3 - sp * cy * qz3) * pyScale;
    vec2 rz3 = (-cp * sy * qx3 + sp * qy3 + cp * cy * qz3) * breathe;

    vec2 rx4 = (cy * qx4 + sy * qz4) * pxScale;
    vec2 ry4 = (sp * sy * qx4 + cp * qy4 - sp * cy * qz4) * pyScale;
    vec2 rz4 = (-cp * sy * qx4 + sp * qy4 + cp * cy * qz4) * breathe;

    vec2 rx5 = (cy * qx5 + sy * qz5) * pxScale;
    vec2 ry5 = (sp * sy * qx5 + cp * qy5 - sp * cy * qz5) * pyScale;
    vec2 rz5 = (-cp * sy * qx5 + sp * qy5 + cp * cy * qz5) * breathe;

    // Conservative exact analytical AABB around the entire projected curve (+ 0.34 halo margin)
    float maxX = length(rx2) + length(rx3) + length(rx4) + length(rx5);
    float maxY = length(ry2) + length(ry3) + length(ry4) + length(ry5);
    float maxZ = length(rz2) + length(rz3) + length(rz4) + length(rz5);
    float maxPersp = 1.0 / max(2.75 - 0.38 * maxZ, 0.5);
    vec2 curveBound = vec2(maxX, maxY) * maxPersp + vec2(0.34);

    // Evaluate head point (always needed for leading electron beam spot)
    vec2 z1 = vec2(cos(theta0), sin(theta0));
    vec2 z2 = vec2(z1.x * z1.x - z1.y * z1.y, 2.0 * z1.x * z1.y);
    vec2 z3 = vec2(z2.x * z1.x - z2.y * z1.y, z2.x * z1.y + z2.y * z1.x);
    vec2 z4 = vec2(z2.x * z2.x - z2.y * z2.y, 2.0 * z2.x * z2.y);
    vec2 z5 = vec2(z4.x * z1.x - z4.y * z1.y, z4.x * z1.y + z4.y * z1.x);

    float hrz = dot(rz2, z2) + dot(rz3, z3) + dot(rz4, z4) + dot(rz5, z5);
    vec3 prevPt = vec3(
        traceCenter + vec2(
            dot(rx2, z2) + dot(rx3, z3) + dot(rx4, z4) + dot(rx5, z5),
            dot(ry2, z2) + dot(ry3, z3) + dot(ry4, z4) + dot(ry5, z5)
        ) / (2.75 - 0.38 * hrz),
        hrz
    );
    vec2 headPt = prevPt.xy;
    float headZ = prevPt.z;

    // Conservative per-tile lower bound on distance to each 40-segment quarter (u_Pass0 from curve.frag).
    vec4 qBound = vec4(0.0);
    if (u_TouchEnergy <= 0.002) {
        ivec2 tileSz = textureSize(u_Pass0, 0);
        ivec2 tileCoord = clamp(ivec2(v_UV * vec2(tileSz)), ivec2(0), tileSz - 1);
        qBound = texelFetch(u_Pass0, tileCoord, 0);
    }
    bool anyQuarter = (qBound.x < 0.34) || (qBound.y < 0.34) || (qBound.z < 0.34) || (qBound.w < 0.34);

    if (anyQuarter &&
        abs(phosP.x - traceCenter.x) < curveBound.x &&
        abs(phosP.y - traceCenter.y) < curveBound.y) {
        // Constant per-step and half-step complex phasors (eliminates 1,600+ sin/cos per pixel)
        vec2 w1  = vec2(cos(dTheta), -sin(dTheta));
        vec2 w2  = vec2(w1.x * w1.x - w1.y * w1.y, 2.0 * w1.x * w1.y);
        vec2 w3  = ph_cmul(w2, w1);
        vec2 w4  = vec2(w2.x * w2.x - w2.y * w2.y, 2.0 * w2.x * w2.y);
        vec2 w5  = ph_cmul(w4, w1);

        vec2 hw1 = vec2(cos(dTheta * 0.5), -sin(dTheta * 0.5));
        vec2 hw2 = vec2(hw1.x * hw1.x - hw1.y * hw1.y, 2.0 * hw1.x * hw1.y);
        vec2 hw3 = ph_cmul(hw2, hw1);
        vec2 hw4 = vec2(hw2.x * hw2.x - hw2.y * hw2.y, 2.0 * hw2.x * hw2.y);
        vec2 hw5 = ph_cmul(hw4, hw1);

        // 40-step phasors for jumping past culled quarters in O(1)
        vec2 w2_8 = ph_cmul(w2, w2); w2_8 = ph_cmul(w2_8, w2_8); w2_8 = ph_cmul(w2_8, w2_8);
        vec2 w3_8 = ph_cmul(w3, w3); w3_8 = ph_cmul(w3_8, w3_8); w3_8 = ph_cmul(w3_8, w3_8);
        vec2 w4_8 = ph_cmul(w4, w4); w4_8 = ph_cmul(w4_8, w4_8); w4_8 = ph_cmul(w4_8, w4_8);
        vec2 w5_8 = ph_cmul(w5, w5); w5_8 = ph_cmul(w5_8, w5_8); w5_8 = ph_cmul(w5_8, w5_8);
        vec2 w2_16 = ph_cmul(w2_8, w2_8); vec2 w2_40 = ph_cmul(ph_cmul(w2_16, w2_16), w2_8);
        vec2 w3_16 = ph_cmul(w3_8, w3_8); vec2 w3_40 = ph_cmul(ph_cmul(w3_16, w3_16), w3_8);
        vec2 w4_16 = ph_cmul(w4_8, w4_8); vec2 w4_40 = ph_cmul(ph_cmul(w4_16, w4_16), w4_8);
        vec2 w5_16 = ph_cmul(w5_8, w5_8); vec2 w5_40 = ph_cmul(ph_cmul(w5_16, w5_16), w5_8);

        // Hoisted frame-constant phosphor & decay coefficients
        vec3 halTint = mix(vec3(0.45, 0.95, 0.85), vec3(1.05, 0.68, 0.34), smoothstep(0.22, 0.85, toneP));
        float negDecayExpLog2E = -decayExp * LOG2E;
        float negWHalLog2E = -LOG2E / wHalBase;
        vec2 pMin = phosP - 0.34;
        vec2 pMax = phosP + 0.34;

        bool toneLo = (toneP < 0.5);
        bool tonePureLo = (toneP <= 0.001);
        bool tonePureHi = (toneP >= 0.999);
        float toneMix = toneLo ? (toneP * 2.0) : ((toneP - 0.5) * 2.0);

        float qBounds[4];
        qBounds[0] = qBound.x;
        qBounds[1] = qBound.y;
        qBounds[2] = qBound.z;
        qBounds[3] = qBound.w;

        bool needPrevPt = false;
        for (int q = 0; q < 4; ++q) {
            if (qBounds[q] >= 0.34) {
                z2 = ph_cmul(z2, w2_40);
                z3 = ph_cmul(z3, w3_40);
                z4 = ph_cmul(z4, w4_40);
                z5 = ph_cmul(z5, w5_40);
                needPrevPt = true;
                continue;
            }
            if (needPrevPt) {
                float prz = dot(rz2, z2) + dot(rz3, z3) + dot(rz4, z4) + dot(rz5, z5);
                prevPt = vec3(
                    traceCenter + vec2(
                        dot(rx2, z2) + dot(rx3, z3) + dot(rx4, z4) + dot(rx5, z5),
                        dot(ry2, z2) + dot(ry3, z3) + dot(ry4, z4) + dot(ry5, z5)
                    ) / (2.75 - 0.38 * prz),
                    prz
                );
                needPrevPt = false;
            }

            int iBase = q * 40;
            for (int j = 0; j < 40; ++j) {
                vec2 pz2 = z2, pz3 = z3, pz4 = z4, pz5 = z5;
                z2 = ph_cmul(z2, w2);
                z3 = ph_cmul(z3, w3);
                z4 = ph_cmul(z4, w4);
                z5 = ph_cmul(z5, w5);

                float nrz = dot(rz2, z2) + dot(rz3, z3) + dot(rz4, z4) + dot(rz5, z5);
                vec3 nextPt = vec3(
                    traceCenter + vec2(
                        dot(rx2, z2) + dot(rx3, z3) + dot(rx4, z4) + dot(rx5, z5),
                        dot(ry2, z2) + dot(ry3, z3) + dot(ry4, z4) + dot(ry5, z5)
                    ) / (2.75 - 0.38 * nrz),
                    nrz
                );

                // Fast segment AABB reject using hoisted pMin/pMax
                vec2 segMin = min(prevPt.xy, nextPt.xy);
                vec2 segMax = max(prevPt.xy, nextPt.xy);
                if (pMax.x > segMin.x && pMin.x < segMax.x &&
                    pMax.y > segMin.y && pMin.y < segMax.y) {
                    vec2 ab = nextPt.xy - prevPt.xy;
                    float ab2 = dot(ab, ab);
                    float u = clamp(dot(phosP - prevPt.xy, ab) / max(ab2, 1e-7), 0.0, 1.0);
                    vec2 diff = phosP - (prevPt.xy + ab * u);
                    float d2 = dot(diff, diff);

                    if (d2 < 0.1156) { // 0.34 * 0.34
                        float fi = float(iBase + j);
                        float d = sqrt(d2);
                        float segLen = sqrt(ab2);
                        float localSpeed = segLen;
                        float zVal = mix(prevPt.z, nextPt.z, u);

                        // Near the beam core/glow, project onto the exact quadratic arc through (P0, Pm, P1)
                        // using polynomial form A*u^2 + B*u + C so each Newton step is 2 FMAs.
                        if (d < 0.12) {
                            vec2 mz2 = ph_cmul(pz2, hw2);
                            vec2 mz3 = ph_cmul(pz3, hw3);
                            vec2 mz4 = ph_cmul(pz4, hw4);
                            vec2 mz5 = ph_cmul(pz5, hw5);
                            float mrz = dot(rz2, mz2) + dot(rz3, mz3) + dot(rz4, mz4) + dot(rz5, mz5);
                            vec2 pm = traceCenter + vec2(
                                dot(rx2, mz2) + dot(rx3, mz3) + dot(rx4, mz4) + dot(rx5, mz5),
                                dot(ry2, mz2) + dot(ry3, mz3) + dot(ry4, mz4) + dot(ry5, mz5)
                            ) / (2.75 - 0.38 * mrz);
                            vec2 p0 = prevPt.xy;
                            vec2 p1 = nextPt.xy;
                            vec2 qA = 2.0 * (p0 + p1 - 2.0 * pm);
                            vec2 qB = -3.0 * p0 + 4.0 * pm - p1;
                            vec2 qTwoA = 2.0 * qA;
                            for (int k = 0; k < 2; ++k) {
                                vec2 qPos = (qA * u + qB) * u + p0;
                                vec2 dq = qTwoA * u + qB;
                                float stepU = dot(qPos - phosP, dq) / max(dot(dq, dq), 1e-5);
                                u = clamp(u - clamp(stepU, -0.35, 0.35), 0.0, 1.0);
                            }
                            vec2 qFinal = (qA * u + qB) * u + p0;
                            vec2 dqFinal = qTwoA * u + qB;
                            d = length(phosP - qFinal);
                            localSpeed = length(dqFinal);
                            float zA = 2.0 * (prevPt.z + nextPt.z - 2.0 * mrz);
                            float zB = -3.0 * prevPt.z + 4.0 * mrz - nextPt.z;
                            zVal = (zA * u + zB) * u + prevPt.z;
                        }

                        float age = (fi + u) * invSegs;
                        float zDepth = clamp(0.5 + 0.5 * zVal, 0.0, 1.0);

                        // Smooth exponential phosphor persistence decay (exp2 avoids pow for age <= 0.88)
                        float negAgeD = age * negDecayExpLog2E;
                        float tailFade = (age > 0.88) ? smoothstep(1.0, 0.88, age) : 1.0;
                        float halDecay = exp2(negAgeD * 0.72) * ((age > 0.88) ? pow(tailFade, 0.72) : 1.0);
                        float depthBri = mix(0.58, 1.08, zDepth);

                        float hal = exp2(d * negWHalLog2E);

                        // Branch-hoisted exact phosphor emission color
                        vec3 pCol;
                        if (toneLo) {
                            vec3 c31 = mix(vec3(0.76, 1.48, 1.32), vec3(0.11, 0.94, 0.68), smoothstep(0.0, 0.26, age));
                            c31 = mix(c31, vec3(0.03, 0.42, 0.32), smoothstep(0.26, 1.0, age));
                            if (tonePureLo) {
                                pCol = c31;
                            } else {
                                vec3 c7 = mix(vec3(0.84, 1.36, 1.52), vec3(0.58, 0.96, 0.62), smoothstep(0.0, 0.18, age));
                                c7 = mix(c7, vec3(1.12, 0.56, 0.14), smoothstep(0.14, 0.62, age));
                                pCol = mix(c31, c7, toneMix);
                            }
                        } else {
                            vec3 c12 = mix(vec3(1.56, 1.24, 0.68), vec3(1.22, 0.58, 0.14), smoothstep(0.0, 0.28, age));
                            c12 = mix(c12, vec3(0.68, 0.24, 0.04), smoothstep(0.28, 1.0, age));
                            if (tonePureHi) {
                                pCol = c12;
                            } else {
                                vec3 c7 = mix(vec3(0.84, 1.36, 1.52), vec3(0.58, 0.96, 0.62), smoothstep(0.0, 0.18, age));
                                c7 = mix(c7, vec3(1.12, 0.56, 0.14), smoothstep(0.14, 0.62, age));
                                pCol = mix(c7, c12, toneMix);
                            }
                        }

                        // True arc-length integral for wide borosilicate glass halation (zero vertex seams);
                        // halTint and 0.22 scale are hoisted outside the loop.
                        halAccum += pCol * (hal * segLen * halDecay * depthBri);

                        // Skip core/glow exponentials when strictly zero (d > 6*max(wC) or d > 9*max(wG))
                        if (d < 0.25) {
                            // Real CRT electron beam dwell physics normalized to angular speed
                            float normSpeed = localSpeed * invDTheta;
                            float dwell = clamp(0.72 / max(normSpeed, 0.25), 0.76, 1.52);
                            float decay = exp2(negAgeD) * tailFade;
                            float weight = decay * dwell * depthBri;

                            float wG = wGlowBase * mix(1.18, 0.92, zDepth);
                            float glow = exp2((-d * LOG2E) / wG);
                            glowMax = max(glowMax, pCol * (glow * 0.28 * weight));

                            if (d < 0.036) {
                                float invWC = 1.0 / (wCoreBase * mix(1.38, 0.86, zDepth));
                                float core = exp2(-(d * d * invWC * invWC) * LOG2E);
                                coreMax = max(coreMax, pCol * (core * 0.92 * weight));
                            }
                        }
                    }
                }
                prevPt = nextPt;
            }
        }
        halAccum *= halTint * 0.22;
    }

    // Soft bright electron-beam impact spot at the actual live beam head (s = 0)
    float dHead = length(phosP - headPt);
    float headFocus = mix(0.78, 1.12, clamp(0.5 + 0.5 * headZ, 0.0, 1.0));
    vec3 headCol = ph_phosphorColor(0.0, toneP, false);
    vec3 headSpot = headCol * (exp(-(dHead * dHead) / (wCoreBase * wCoreBase * 6.0)) * 1.12
                             + exp(-dHead / 0.030) * 0.28) * headFocus;

    vec3 beamAccum = max(coreMax, headSpot) + glowMax;

    // ── 4. Secondary Channel B: Analytical Standing Harmonic Reference Trace ──
    vec2 car = ph_evalCarrier(phosP.x, t, driftP, audioLive);
    float dCar = abs(phosP.y - car.x) / sqrt(1.0 + car.y * car.y);
    float carEnv = exp(-phosP.x * phosP.x * 0.85);
    vec3 secCol = ph_secondaryColor(toneP);
    float carCore = exp(-(dCar * dCar) / (wCoreBase * wCoreBase * 1.8));
    float carGlow = exp(-dCar / (wGlowBase * 1.15));
    float carHal  = exp(-dCar / (wHalBase * 0.85));
    beamAccum += secCol * (carCore * 0.42 + carGlow * 0.11) * carEnv;
    halAccum  += secCol * (carHal * 0.024) * carEnv;

    // Subtle whisper harmonic envelope (ghost reference trace)
    float ghostY = -0.022 + 0.044 * sin(phosP.x * 4.2 - t * 0.24) * exp(-phosP.x * phosP.x * 1.8);
    float dGhost = abs(phosP.y - ghostY);
    beamAccum += secCol * (exp(-(dGhost * dGhost) / (wCoreBase * wCoreBase * 4.0)) * 0.11
                         + exp(-dGhost / 0.022) * 0.028) * carEnv;

    // Gentle touch excitation shimmer on phosphor bed
    if (touchGlow > 0.001) {
        halAccum += ph_phosphorColor(0.15, toneP, true) * touchGlow * 0.18;
    }

    // Soft shoulder compression on accumulated overlaps so crossings stay luminous & creamy
    vec3 traceLight = beamAccum / (vec3(1.0) + beamAccum * 0.24) + halAccum;
    // Slight contrast balance in bright daytime room light while staying crisp
    traceLight *= mix(1.0, 0.92, cw.w * 0.5);
    col += traceLight * (0.94 + 0.06 * grainFine) * scanMicro;

    // ── 5. Etched Internal Optical Graticule (Front Glass Plane, Edge-Lit) ──
    if (gratP > 0.01) {
        float cell = 0.108;
        vec2 gp = glassP / cell;
        vec2 fGrid = abs(fract(gp + 0.5) - 0.5) * cell;
        float lineW = max(0.00085, pxSize * 0.72);

        float majorGrid = max(1.0 - smoothstep(lineW * 0.5, lineW * 1.7, fGrid.x),
                              1.0 - smoothstep(lineW * 0.5, lineW * 1.7, fGrid.y));

        // Central X & Y calibrated axes with 5 fine minor subdivisions per division
        float axisX = 1.0 - smoothstep(lineW * 0.6, lineW * 2.1, abs(glassP.y));
        float axisY = 1.0 - smoothstep(lineW * 0.6, lineW * 2.1, abs(glassP.x));
        float subCell = cell * 0.2;
        float subTickX = (1.0 - smoothstep(lineW * 0.5, lineW * 1.6, abs(fract(glassP.x / subCell + 0.5) - 0.5) * subCell))
                       * (1.0 - smoothstep(0.0055, 0.0075, abs(glassP.y)));
        float subTickY = (1.0 - smoothstep(lineW * 0.5, lineW * 1.6, abs(fract(glassP.y / subCell + 0.5) - 0.5) * subCell))
                       * (1.0 - smoothstep(0.0055, 0.0075, abs(glassP.x)));

        // Subtle rise-time dashed calibration ticks at +/- 2 divisions vertically
        float dashBand = (1.0 - smoothstep(lineW * 0.6, lineW * 1.8, abs(abs(glassP.y) - cell * 2.0)))
                       * step(0.45, fract(glassP.x * 28.0))
                       * smoothstep(aspect * 0.45, aspect * 0.34, abs(glassP.x));

        // Fade graticule gently near outer bezel edges and behind the top-left clock
        float gratBound = smoothstep(-0.012, -0.052, dTube) * gratAtten;
        float gratMask = clamp(majorGrid * 0.34 + max(axisX, axisY) * 0.42
                             + max(subTickX, subTickY) * 0.58 + dashBand * 0.24, 0.0, 1.0) * gratBound;

        // Edge-lit graticule catches warm incandescent amber at night, cool glass scatter in day,
        // PLUS catches local phosphor glow right where bright traces cross behind the etched acrylic!
        vec3 edgeLight = vec3(0.42, 0.28, 0.14) * cw.x
                       + vec3(0.54, 0.30, 0.18) * cw.y
                       + vec3(0.48, 0.44, 0.38) * cw.z
                       + vec3(0.32, 0.38, 0.44) * cw.w;
        vec3 gratCol = edgeLight * (0.20 + 0.42 * gratP) + traceLight * 0.42;
        col += gratCol * gratMask * (0.35 + 0.65 * gratP);
    }

    // ── 6. Built-in Vector CRT Beam Readout (Inside Curved Phosphor Plane) ──
    if (u_BuiltinClock > 0.5) {
        vec2 orgB = vec2(-aspect * 0.5 + 0.088, 0.370);
        vec2 lp = phosP - orgB;
        if (lp.x > -0.06 && lp.x < 0.52 && abs(lp.y + 0.025) < 0.13) {
            float pres = mix(1.0, 0.60, u_ClockSubtle);
            float tH = 0.054;
            float dTime = fun_clock_time_d(lp / tH, true, 0) * tH;
            float dH = 0.0145;
            float dDate = fun_clock_date_d((lp - vec2(0.0, -0.056)) / dH, 0) * dH;

            // Fine vector seconds sweep line beneath the time readout
            float barW = 0.225;
            float barY = -0.036;
            float dBar = max(abs(lp.y - barY) - 0.00055, max(-lp.x, lp.x - barW));
            float secX = (u_Clock.z / 60.0) * barW;
            float dDot = length(lp - vec2(secX, barY));

            float strokeW = max(0.0017, pxSize * 1.15);
            float mTimeCore = 1.0 - smoothstep(strokeW * 0.45, strokeW * 1.45, dTime);
            float mTimeHalo = exp(-max(0.0, dTime - strokeW) * 68.0);
            float mDateCore = 1.0 - smoothstep(strokeW * 0.32, strokeW * 1.10, dDate);
            float mDateHalo = exp(-max(0.0, dDate - strokeW * 0.7) * 90.0);
            float mBar      = 1.0 - smoothstep(0.0, pxSize * 1.3, dBar);
            float mDotCore  = exp(-(dDot * dDot) / (strokeW * strokeW * 5.2));
            float mDotHalo  = exp(-dDot * 52.0);

            vec3 readHead = ph_phosphorColor(0.08, toneP, false);
            vec3 readGlow = ph_phosphorColor(0.32, toneP, true);
            // Soft subtle dark pocket only right under numerals if a stray wave crosses
            float quiet = exp(-dot((lp - vec2(0.11, -0.018)) * vec2(3.6, 8.8), (lp - vec2(0.11, -0.018)) * vec2(3.6, 8.8)));
            col *= 1.0 - 0.28 * quiet * pres;

            vec3 readOut = readHead * (mTimeCore * 0.86 + mDateCore * 0.62 + mDotCore * 0.95)
                         + readGlow * (mTimeHalo * 0.24 + mDateHalo * 0.14 + mBar * 0.32 + mDotHalo * 0.28);
            col += readOut * pres;
        }
    }

    // ── 7. Curved Borosilicate Glass Specular & 24h Studio Window Reflections ──
    vec3 reflDir = reflect(-viewV, glassN);
    reflDir.xy += u_Parallax * vec2(0.085, 0.055);
    reflDir = normalize(reflDir);

    vec3 envRefl = ph_studioReflection(reflDir, cw, moonIllum, rainAmt, t);
    float reflStrength = (0.36 + 0.64 * gratP) * mix(0.65, 1.05, dayLum);
    // Slightly soften reflection inside top_left sanctuary so clocks stay effortlessly legible
    float reflQuiet = 1.0 - 0.38 * clkQuiet * clockActive;
    col += envRefl * fresnel * reflStrength * reflQuiet * 1.45;

    // Delicate anti-reflective magnesium-fluoride coating corner sheen
    float arSheen = pow(1.0 - ndv, 3.0) * (0.04 + 0.07 * dayLum);
    col += mix(vec3(0.03, 0.06, 0.09), vec3(0.08, 0.06, 0.04), cw.y) * arSheen * (0.4 + 0.6 * gratP);

    // ── 8. Machined Dark-Anodized Corner Bezel & Optical Seal ──
    if (insideGlass < 0.999) {
        vec3 bezelBase = mix(vec3(0.012, 0.014, 0.017), vec3(0.036, 0.040, 0.046), dayLum);
        // Subtle brushed aluminum chamfer catching ambient window direction (upper-right)
        vec2 gradB = normalize(p / max(bezelHalf, vec2(0.1)));
        float bevelRim = ph_gauss((dTube - 0.002) / 0.0045);
        float lightDir = clamp(dot(gradB, normalize(vec2(0.65, 0.75))) * 0.5 + 0.5, 0.0, 1.0);
        vec3 rimCol = vec3(0.09, 0.12, 0.18) * cw.x * (0.6 + 0.5 * moonIllum)
                    + vec3(0.32, 0.16, 0.09) * cw.y
                    + vec3(0.34, 0.28, 0.22) * cw.z
                    + vec3(0.24, 0.29, 0.36) * cw.w;
        vec3 bezelCol = bezelBase * (0.85 + 0.15 * grainFine) + rimCol * bevelRim * (0.35 + 0.65 * lightDir);
        col = mix(bezelCol, col, insideGlass);
    }

    // ── 9. Classic Instrument Overlay Timepiece (Top-Left Sanctuary) ──
    if (u_ClassicClock > 0.5) {
        vec2 sc = vec2(v_UV.x * aspect, v_UV.y);
        vec2 org = vec2(0.068, 0.872) + u_Parallax * vec2(-0.004, -0.002);
        vec2 lp = sc - org;
        if (lp.x > -0.25 && lp.x < 0.52 && lp.y > -0.22 && lp.y < 0.16) {
        float aa = 1.15 * pxSize;
        float pres = mix(1.0, 0.62, u_ClockSubtle);

        vec3 ink   = mix(vec3(0.92, 0.96, 0.94), vec3(0.96, 0.92, 0.84), toneP);
        vec3 accent = normalize(max(ph_phosphorColor(0.22, toneP, false), vec3(0.08))) * 1.10;

        float tH = 0.058;
        float dTime = fun_clock_time_d(lp / tH, true, 0) * tH;
        float mTime = 1.0 - smoothstep(0.0020 - aa, 0.0020 + aa, dTime);

        float barW = 0.240;
        float barY = -0.041;
        float dRule = max(abs(lp.y - barY) - 0.00065, max(-lp.x, lp.x - barW));
        float mRule = 1.0 - smoothstep(-aa, aa, dRule);

        // Calibrated scope timebase ticks along rule
        float tx = mod(lp.x, 0.012) - 0.006;
        bool majorT = mod(floor(lp.x / 0.012 + 0.5), 5.0) < 0.5;
        float tickH = majorT ? 0.0034 : 0.0019;
        float dTick = max(abs(tx) - 0.00048, abs(lp.y - (barY + tickH * 0.7)) - tickH);
        float mTick = (1.0 - smoothstep(-aa, aa, dTick)) * step(0.0, lp.x) * step(lp.x, barW);

        float sx = (u_Clock.z / 60.0) * barW;
        float dBead = length(lp - vec2(sx, barY));
        float mBead = 1.0 - smoothstep(0.0032 - aa, 0.0032 + aa, dBead);
        float beadGlow = exp(-dBead * dBead * 14000.0);

        float dH = 0.0145;
        float dDate = fun_clock_date_d((lp - vec2(0.0, -0.065)) / dH, 0) * dH;
        float mDate = 1.0 - smoothstep(0.00095 - aa, 0.00095 + aa, dDate);

        float scrim = exp(-dot((lp - vec2(0.11, -0.022)) * vec2(3.8, 9.2), (lp - vec2(0.11, -0.022)) * vec2(3.8, 9.2))) * 0.24;
        col = mix(col, vec3(0.006, 0.010, 0.012), scrim * pres);
        col = mix(col, ink, (mRule * 0.30 + mTick * 0.26) * pres);
        col += accent * beadGlow * 0.42 * pres;
        col = mix(col, accent, mBead * 0.94 * pres);
        col = mix(col, ink, mTime * 0.94 * pres);
        col = mix(col, mix(ink, accent, 0.24), mDate * 0.80 * pres);
        }
    }

    FragColor = vec4(max(col, vec3(0.0)), 1.0);
}
