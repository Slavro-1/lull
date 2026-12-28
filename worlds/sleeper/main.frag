#version 460 core
// Midnight Sleeper — 2.5D PBR luxury Pullman compartment gliding through
// a seamless 3-layer Cairo-illustrated alpine panorama with real-location
// lunar phase, full 24-hour dawn/morning/day/sunset/night cycle, live water
// reflections, passing viaduct train, wind-sheared rain, and 3D-lit cabin props.

const vec2  SIZE = vec2(1920.0, 1080.0);
const float PI   = 3.14159265359;
const float TAU  = 6.28318530718;

float gauss(float x) { return exp2(-x * x); }

float cover(float d, float aa) {
    return 1.0 - smoothstep(-aa, aa, d);
}

float sdSegment(vec2 p, vec2 a, vec2 b) {
    vec2 pa = p - a, ba = b - a;
    float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-5), 0.0, 1.0);
    return length(pa - ba * h);
}

// Compute smooth normalized 24h cycle weights: x=night, y=sunset, z=morning, w=day
// Cleanly separates real continuous solar elevation (Auto) and all 4 Settings presets:
//   Night (-0.55), Sunset (+0.03), Morning (+0.22), Day (+0.72)
vec4 dayCycleWeights(float sunElev) {
    float wNight   = smoothstep(-0.02, -0.18, sunElev);
    float wSunset  = exp(-pow((sunElev - 0.025) * (1.0 / 0.062), 2.0));
    float wMorning = exp(-pow((sunElev - 0.215) * (1.0 / 0.085), 2.0));
    float wDay     = smoothstep(0.26, 0.42, sunElev);
    float s = max(wNight + wSunset + wMorning + wDay, 1e-4);
    return vec4(wNight, wSunset, wMorning, wDay) / s;
}

// Real local-sky lunar position (drifts smoothly across the panoramic window over the night)
vec2 computeMoonPos(float dayFrac, float moonPhase) {
    // Shift night progress centered on local midnight (dayFrac = 0.0 / 1.0), offset gently by lunar phase
    float nightPhase = fract(dayFrac + 0.5) - 0.5; // -0.5 (noon) .. 0.0 (midnight) .. +0.5 (noon)
    float phaseLag = (moonPhase - 0.5) * 0.35;
    float arc = clamp((nightPhase - phaseLag) * 1.45, -1.0, 1.0);
    float mx = 845.0 + arc * 235.0;
    float my = 208.0 + arc * arc * 48.0;
    return vec2(mx, my);
}

// ── Physically Accurate Wind-Sheared Train Rain (Y-down screen pixels) ───────
vec4 dropBead(vec2 q, float r) {
    q /= max(r, 1e-3);
    float d2 = dot(q, q);
    if (d2 >= 1.0) return vec4(0.0);
    float m = 1.0 - smoothstep(0.68, 1.0, d2);
    return vec4(q * m, m, 0.0);
}

vec4 trainRivulet(vec2 p, float t, float speed, float pitch, float slant, float amount) {
    vec2 g = vec2(p.x + p.y * slant, p.y);
    float invPitch = 1.0 / pitch;
    float lane = floor(g.x * invPitch);
    vec2 seed = fun_hash22(vec2(lane, pitch));
    float present = smoothstep(0.86 - amount * 0.80, 0.99 - amount * 0.38, seed.x * 0.72 + 0.28);
    if (present <= 0.001) return vec4(0.0);

    float r = pitch * (0.056 + 0.052 * seed.x) * (0.76 + 0.44 * amount);
    float x = (fract(g.x * invPitch) - 0.5) * pitch;
    x += pitch * (0.24 * (seed.y - 0.5) + 0.068 * sin(g.y * 0.038 + lane) + 0.038 * sin(g.y * 0.088 + lane * 1.7));
    if (abs(x) > r * 1.38 + 1.6) return vec4(0.0);

    float travel = t * (34.0 + 96.0 * speed) * (0.65 + 0.70 * seed.x) + seed.y * 290.0;
    travel += sin(travel * 0.036 + lane) * 14.0;
    float period = pitch * 5.2;
    float y = mod(g.y - travel, period) - period * 0.76;

    float trail = (1.0 - smoothstep(-6.0, 1.5, y)) * smoothstep(-period * 0.78, -period * 0.12, y);
    float wake = trail * (1.0 - smoothstep(r * 0.38, r * 1.28, abs(x)));

    vec4 acc = dropBead(vec2(x, y * 0.72), r) + vec4(0.0, 0.0, 0.0, wake);
    if (trail > 0.001) {
        float subId = floor(g.y * (1.0 / 21.0));
        vec2 sp = fun_hash22(vec2(lane, subId));
        acc += trail * 0.85 * dropBead(vec2(x + (sp.x - 0.5) * 3.0, mod(g.y, 21.0) - 10.0), r * (0.12 + sp.y * 0.34));
    }
    return acc * present;
}

vec4 trainSpray(vec2 p, float pitch, float slant, float amount) {
    vec2 g = vec2(p.x + p.y * slant * 0.35, p.y);
    float invPitch = 1.0 / pitch;
    vec2 cell = floor(g * invPitch);
    vec2 h = fun_hash22(cell + vec2(17.3, 5.1));
    float vis = smoothstep(0.82 - amount * 0.74, 0.98 - amount * 0.32, h.x);
    if (vis <= 0.001) return vec4(0.0);
    vec2 q = (fract(g * invPitch) - 0.20 - 0.60 * h) * pitch;
    float s = 0.56 + 0.44 * sin(u_Time * 0.42 + TAU * fract(h.x * 29.0));
    return dropBead(q, 0.70 + pitch * 0.13 * s * h.y) * vis;
}

// ── Seamless Panorama Atlas Sampler (emissive.png: 3840 x 1440, 3 RGBA bands) ──
vec4 samplePanoBand(float uScroll, float yNorm, float vMin, float vMax, float lod) {
    if (yNorm <= 0.0 || yNorm >= 1.0) return vec4(0.0);
    float u = fract(uScroll);
    float v = mix(vMin, vMax, clamp(yNorm, 0.002, 0.998));
    return textureLod(u_PlateEmissive, vec2(u, v), lod);
}

// ── Painterly Stars, Real-Phase Astronomical Moon, Rising Sun & Cloud Veils ──
vec3 starField(vec2 p, float pitch, float t, float aa) {
    float invPitch = 1.0 / pitch;
    vec2 cell = floor(p * invPitch);
    vec2 seed = fun_hash22(cell);
    if (seed.x < 0.38) return vec3(0.0);
    vec2 q = (fract(p * invPitch) - 0.18 - 0.64 * seed) * pitch;
    float d2 = dot(q, q);
    if (d2 > 144.0) return vec3(0.0);
    float d = sqrt(d2);
    float radius = 0.42 + seed.y * seed.y * 1.15;
    float strength = pow(seed.x, 5.2) * (0.68 + 0.32 * sin(t * 0.78 + seed.x * 91.0));
    float core = 1.0 - smoothstep(radius - aa, radius + aa, d);
    vec3 tint = mix(vec3(0.78, 0.88, 1.08), vec3(1.08, 0.92, 0.70), seed.y);
    return tint * strength * (0.16 * gauss(d * (1.0 / 3.8)) + 0.84 * core);
}

vec3 cloudVeil(vec3 sky, vec2 p, float phase, float heightY, float density,
               vec4 cw, vec2 moonPos, float moonIllum, vec2 sunPos) {
    float yFade = smoothstep(0.0, 0.14, p.y * (1.0 / 420.0));
    if (yFade <= 0.001) return sky;
    vec2 q = vec2(p.x * 0.0024, p.y * 0.0062) + phase;
    float large = fun_fbm(q);
    float dBase = (heightY - p.y) * 0.0044 + 0.50 - large;
    if (dBase > 0.265) return sky;
    float mist = fun_fbm(q * 2.25 + large * 2.3);
    float d = dBase - 0.32 * (mist - 0.5);
    float cov = density * (1.0 - smoothstep(-0.24, 0.10, d)) * yFade;
    if (cov <= 0.001) return sky;

    vec3 cNight   = vec3(0.020, 0.034, 0.066) + vec3(0.030, 0.042, 0.070) * mist;
    vec3 cSunset  = vec3(0.36, 0.12, 0.18) + vec3(0.72, 0.26, 0.09) * exp(-3.2 * abs(d));
    vec3 cMorning = vec3(0.88, 0.72, 0.60) + vec3(0.34, 0.22, 0.12) * (0.45 + 0.55 * mist);
    vec3 cDay     = vec3(0.84, 0.89, 0.94) + vec3(0.14, 0.14, 0.12) * mist;
    vec3 cloud    = cNight * cw.x + cSunset * cw.y + cMorning * cw.z + cDay * cw.w;

    // Lunar silver rim scattering on night clouds (scales with real lunar illumination!)
    if (cw.x > 0.12) {
        float nearMoon = gauss(length(p - moonPos) * (1.0 / 150.0)) * cw.x * (0.25 + 0.75 * moonIllum);
        cloud += vec3(0.26, 0.35, 0.52) * nearMoon * (0.45 + 0.55 * mist);
    }
    // Warm golden solar rim on morning / sunset clouds near the sun
    float warmSun = cw.y + cw.z;
    if (warmSun > 0.02) {
        float nearSun = gauss(length(p - sunPos) * (1.0 / 260.0)) * warmSun;
        cloud += mix(vec3(0.95, 0.36, 0.10), vec3(0.82, 0.58, 0.28), cw.z / max(warmSun, 1e-3))
               * nearSun * (0.40 + 0.60 * mist);
    }
    return mix(sky, cloud, clamp(cov, 0.0, 0.72));
}

// ── Complete Living Alpine Valley (Front-to-Back Early-Out + Full 24h Cycle + Real Moon) ──
vec3 renderUpperValley(vec2 wp, float t, float scroll, vec4 cw,
                       float rainAmt, float lodBias, float aa,
                       vec2 moonPos, float moonIllum, vec2 sunPos, bool includeNearEffects) {
    float uMid = wp.x * (1.44 / 3840.0) + scroll * 0.032;
    float yMid = (wp.y - 318.0) * (1.0 / 236.0);
    vec4 midLayer = samplePanoBand(uMid, yMid, 0.347, 0.657, lodBias);

    vec3 col = vec3(0.0);

    if (midLayer.a < 0.998) {
        float wy = clamp((wp.y - 78.0) * (1.0 / 480.0), 0.0, 1.0);

        // 4-stage painterly sky horizon palette (Night, Sunset, Morning, Day)
        vec3 skyBot = vec3(0.028, 0.058, 0.128) * cw.x
                    + vec3(0.86,  0.29,  0.12)  * cw.y
                    + vec3(0.98,  0.73,  0.46)  * cw.z
                    + vec3(0.62,  0.80,  0.94)  * cw.w;

        float uFar = wp.x * (1.28 / 3840.0) + scroll * 0.0085;
        float yFar = (wp.y - 178.0) * (1.0 / 315.0);
        vec4 farPeak = samplePanoBand(uFar, yFar, 0.014, 0.325, lodBias);

        if (farPeak.a < 0.998) {
            vec3 skyTop = vec3(0.004, 0.010, 0.032) * cw.x
                        + vec3(0.058, 0.044, 0.155) * cw.y
                        + vec3(0.14,  0.34,  0.64)  * cw.z
                        + vec3(0.10,  0.33,  0.68)  * cw.w;
            col = mix(skyTop, skyBot, pow(wy, 0.84));

            // Horizon atmospheric scattering band (deep blue at night, fiery amber at sunset, radiant apricot-gold in morning)
            vec3 horGlow = vec3(0.020, 0.044, 0.088) * cw.x * (0.55 + 0.45 * moonIllum)
                         + vec3(0.76,  0.22,  0.07)  * cw.y
                         + vec3(0.68,  0.44,  0.18)  * cw.z
                         + vec3(0.14,  0.20,  0.26)  * cw.w;
            col += horGlow * gauss((wy - 0.82) * 3.2);

            // ── Real-Location Astronomical Moon & Starfield (Night + Deep Dusk only) ──
            float nightStars = smoothstep(0.10, 0.65, cw.x + cw.y * 0.22);
            if (nightStars > 0.02) {
                // Stars shine slightly brighter on dark New Moon nights and softer during a bright Full Moon!
                float starBoost = mix(1.22, 0.85, moonIllum);
                float starFade = (1.0 - smoothstep(0.42, 0.84, wy)) * nightStars * (1.0 - rainAmt * 0.55) * starBoost;
                if (starFade > 0.005) {
                    vec2 sp = wp + vec2(scroll * 2.5, 0.0);
                    col += (starField(sp, 52.0, t, aa) + starField(sp + 173.0, 88.0, t, aa)) * starFade;
                }
            }

            // Real astronomical lunar phase renderer (0.0=New, 0.25=First Quarter, 0.5=Full, 0.75=Last Quarter)
            // Strictly hidden during Sunset/Morning/Day so no ghost moon ever appears beside the Sun!
            float moonVis = smoothstep(0.16, 0.62, cw.x) * (1.0 - rainAmt * 0.24);
            if (moonVis > 0.02) {
                vec2 mq = wp - moonPos;
                float md2 = dot(mq, mq);
                if (md2 < 260000.0) {
                    float md = sqrt(md2);
                    float coronaPow = (0.18 + 0.82 * moonIllum) * moonVis;
                    col += vec3(0.22, 0.32, 0.56) * (0.18 * gauss(md * (1.0 / 165.0)) + 0.16 * gauss(md * (1.0 / 70.0))) * coronaPow;
                    col += vec3(0.46, 0.40, 0.30) * 0.18 * gauss(md * (1.0 / 48.0)) * coronaPow;

                    float mR = 39.0;
                    if (md < mR + aa + 1.0) {
                        float diskM = cover(md - mR, aa);
                        if (diskM > 0.001) {
                            vec2 mn = mq / mR;
                            float mz = sqrt(max(0.0, 1.0 - dot(mn, mn)));
                            // Y-up spherical normal on the moon disc (screen Y is down -> -mn.y)
                            vec3 nM = vec3(mn.x, -mn.y, mz);
                            float phaseAng = u_MoonPhase * TAU;
                            vec3 moonSunDir = normalize(vec3(sin(phaseAng), 0.14 * sin(phaseAng), -cos(phaseAng)));
                            float ndl = dot(nM, moonSunDir);

                            // Crisp painterly terminator matching Midnight Sleeper's illustrated art direction
                            float lit = smoothstep(-0.04, 0.14, ndl);

                            // Soft, low-frequency watercolor maria wash (never noisy, gives Full/Gibbous moons gentle character)
                            float mare = smoothstep(0.42, 0.76, fun_noise2(mn * 2.5 + vec2(1.6, 0.9))) * 0.16
                                       + smoothstep(0.48, 0.80, fun_noise2(mn * 4.4 - vec2(0.9, 1.5))) * 0.08;
                            float softAlbedo = 1.0 - mare;
                            float limb = 0.82 + 0.18 * pow(mz, 0.45);

                            vec3 earthshine = col * 0.62 + vec3(0.022, 0.032, 0.056) * softAlbedo;
                            vec3 litMoon = mix(vec3(1.18, 1.08, 0.88), vec3(1.64, 1.50, 1.20), smoothstep(0.0, 0.65, ndl))
                                         * softAlbedo * limb;
                            col = mix(col, mix(earthshine, litMoon, lit), diskM * moonVis);
                        }
                    }
                }
            }

            // ── Rising Morning Sun / Low Sunset Solar Glow (Morning + Sunset; high overhead off-frame in Day) ──
            float sunVis = clamp(cw.z + cw.y * 0.95 + cw.w * 0.35, 0.0, 1.0) * (1.0 - rainAmt * 0.45);
            if (sunVis > 0.02) {
                vec2 sq = wp - sunPos;
                float sd = length(sq);
                vec3 sunHaloCol = vec3(1.42, 0.46, 0.14) * cw.y
                                + vec3(1.28, 0.88, 0.44) * cw.z
                                + vec3(0.86, 0.92, 0.98) * cw.w;
                col += sunHaloCol * (0.32 * gauss(sd * (1.0 / 230.0)) + 0.48 * gauss(sd * (1.0 / 78.0))) * sunVis;
                // Soft painterly morning / sunset sun disc (never drawn during midday!)
                float discVis = smoothstep(0.15, 0.65, cw.z + cw.y * 0.85) * (1.0 - smoothstep(0.15, 0.50, cw.w)) * (1.0 - rainAmt * 0.55);
                if (discVis > 0.02 && sd < 44.0) {
                    float sDisc = cover(sd - 30.0, aa * 1.5);
                    vec3 discCol = mix(vec3(2.05, 1.12, 0.42), vec3(2.05, 1.78, 1.22), cw.z / max(cw.y + cw.z, 1e-3));
                    col = mix(col, discCol, sDisc * discVis);
                }
            }

            // Drifting High Alpine Cloud Veils
            col = cloudVeil(col, wp + vec2(t * 4.5 + scroll * 8.0, 0.0), 11.4, 295.0,
                            0.54 + 0.20 * rainAmt, cw, moonPos, moonIllum, sunPos);
        }

        // Composite Band 0 — Towering Snow-Carved Alpine Peaks (4-stage lighting!)
        if (farPeak.a > 0.001) {
            vec3 pk = farPeak.rgb;
            float snowness = smoothstep(0.14, 0.48, dot(pk, vec3(0.30, 0.45, 0.25)));
            vec3 pkNight   = pk * vec3(0.80, 0.92, 1.12) * (0.78 + 0.34 * moonIllum);
            vec3 pkSunset  = mix(pk * vec3(1.20, 0.54, 0.52), vec3(1.22, 0.48, 0.24) * (0.45 + 0.85 * snowness), snowness * 0.78);
            vec3 pkMorning = mix(pk * vec3(1.24, 1.28, 1.48) + vec3(0.06, 0.07, 0.11),
                                 vec3(1.12, 0.90, 0.74), snowness * 0.72);
            vec3 pkDay     = mix(pk * vec3(1.38, 1.62, 1.92) + vec3(0.07, 0.13, 0.21),
                                 vec3(0.95, 0.98, 1.02), snowness * 0.72);
            vec3 pkLit = pkNight * cw.x + pkSunset * cw.y + pkMorning * cw.z + pkDay * cw.w;
            float baseHaze = smoothstep(0.55, 1.0, yFar);
            pkLit = mix(pkLit, skyBot * 0.90, baseHaze * (0.40 + 0.18 * cw.z + 0.20 * rainAmt));
            col = mix(col, pkLit, farPeak.a);
        }

        // Rolling Volumetric Valley Fog Bank (extra luminous golden-cream mist in Morning!)
        if (wp.y > 320.0 && wp.y < 556.0) {
            float fogEnv = gauss((wp.y - 454.0) * (1.0 / 72.0));
            if (fogEnv > 0.005) {
                vec2 fq = vec2((wp.x + scroll * 55.0) * 0.0022 + t * 0.016, (wp.y - 438.0) * 0.011);
                float f1 = fun_fbm(fq);
                float f2 = fun_fbm(fq * vec2(1.9, 2.8) - vec2(t * 0.022, 0.0));
                float fogBand = fogEnv * smoothstep(0.28, 0.82, 0.66 * f1 + 0.34 * f2);
                if (fogBand > 0.001) {
                    vec3 fogCol = vec3(0.080, 0.128, 0.208) * cw.x * (0.78 + 0.32 * moonIllum)
                                + vec3(0.74,  0.30,  0.18)  * cw.y
                                + vec3(0.96,  0.84,  0.70)  * cw.z
                                + vec3(0.76,  0.85,  0.92)  * cw.w;
                    float fogStrength = 0.44 + 0.24 * cw.z + 0.22 * rainAmt;
                    col = mix(col, fogCol, clamp(fogBand * fogStrength, 0.0, 0.85));
                }
            }
        }
    }

    // Composite Band 1 — Mid Spruce Foothills, 8-Arch Stone Viaduct & Two Alpine Villages
    if (midLayer.a > 0.001) {
        vec3 mRgb = midLayer.rgb;
        float warmGlow = clamp((mRgb.r - mRgb.b * 0.92) * 3.8, 0.0, 1.0);
        // Cool down baked golden chalet windows during Morning & Day so they read as dark reflective glass
        vec3 mDayRgb = mix(mRgb, vec3(0.055, 0.085, 0.125), warmGlow * clamp(cw.z * 0.88 + cw.w, 0.0, 1.0));
        vec3 mNight   = mRgb * vec3(0.74, 0.86, 1.04) * (0.82 + 0.26 * moonIllum);
        vec3 mSunset  = mRgb * vec3(1.36, 0.78, 0.66);
        vec3 mMorning = mDayRgb * vec3(1.52, 1.56, 1.48) + vec3(0.036, 0.038, 0.042);
        vec3 mDay     = mDayRgb * vec3(1.62, 1.98, 1.92) + vec3(0.028, 0.054, 0.066);
        vec3 mLit = mNight * cw.x + mSunset * cw.y + mMorning * cw.z + mDay * cw.w;

        // Chalet windows & viaduct lanterns glow warmly at night & sunset, switched off in morning & day
        if (warmGlow > 0.001) {
            float lampOn = clamp(cw.x + cw.y * 0.92, 0.0, 1.0);
            if (lampOn > 0.01) {
                float twinkle = 0.88 + 0.12 * sin(t * 2.1 + floor(fract(uMid) * 420.0) * 13.7);
                mLit += vec3(1.65, 0.84, 0.26) * warmGlow * lampOn * twinkle * 1.48;
            }
        }
        col = mix(col, mLit, midLayer.a);
    }

    // Distant Illuminated Express Train gliding across the 8-Arch Stone Viaduct
    if (abs(wp.y - 427.0) < 22.0) {
        float um = fract(uMid);
        if (um > 0.244 && um < 0.386) {
            float trCycle = fract(t * 0.034 + 0.24);
            float headU = mix(0.232, 0.425, trCycle);
            float du = um - headU;
            if (du < 0.010 && du > -0.068) {
                float trY = wp.y - 429.0;
                float bodyM = smoothstep(-5.8, -4.6, trY) * (1.0 - smoothstep(1.4, 2.4, trY))
                            * smoothstep(-0.062, -0.060, du) * (1.0 - smoothstep(-0.001, 0.001, du));
                vec3 trainCol = mix(vec3(0.014, 0.018, 0.028), vec3(0.11, 0.06, 0.06), cw.z + cw.w);
                col = mix(col, trainCol, bodyM * 0.92);
                float carPos = fract(-du * (1.0 / 0.0098));
                float winRow = smoothstep(0.12, 0.22, carPos) * (1.0 - smoothstep(0.78, 0.88, carPos));
                float winCol = smoothstep(-3.8, -2.9, trY) * (1.0 - smoothstep(-0.5, 0.3, trY));
                float subWin = smoothstep(0.10, 0.32, sin(carPos * PI * 4.0));
                float nightBoost = 0.28 + 1.05 * clamp(cw.x + cw.y * 0.85, 0.0, 1.0);
                col += vec3(1.95, 1.12, 0.42) * bodyM * winRow * winCol * (0.48 + 0.52 * subWin) * nightBoost;
                float lampD = length(vec2((du - 0.001) * 900.0, trY + 1.5));
                col += vec3(1.95, 1.42, 0.72) * gauss(lampD * 0.34) * nightBoost * 0.85;
                float steamPlume = smoothstep(-0.002, -0.014, du) * (1.0 - smoothstep(-0.022, -0.058, du))
                                 * gauss((trY + 8.5 + (-du) * 140.0) / (4.5 + (-du) * 95.0))
                                 * (0.45 + 0.55 * fun_noise2(vec2(um * 210.0 - t * 1.4, trY * 0.18)));
                vec3 plumeCol = vec3(0.32, 0.42, 0.58) * cw.x + vec3(0.86, 0.62, 0.48) * cw.y
                              + vec3(0.96, 0.90, 0.84) * cw.z + vec3(0.92, 0.95, 0.98) * cw.w;
                col += plumeCol * steamPlume * (0.28 + 0.26 * (cw.z + cw.w));
            }
        }
    }

    if (includeNearEffects && wp.y > 495.0 && wp.y < 556.0) {
        float shoreMist = gauss((wp.y - 544.0) * (1.0 / 14.0))
                        * (0.45 + 0.55 * fun_noise2(vec2((wp.x + scroll * 90.0) * 0.010, wp.y * 0.04)));
        vec3 smCol = vec3(0.06, 0.10, 0.17) * cw.x + vec3(0.45, 0.24, 0.18) * cw.y
                   + vec3(0.86, 0.78, 0.72) * cw.z + vec3(0.68, 0.78, 0.86) * cw.w;
        col = mix(col, smCol, shoreMist * (0.34 + 0.24 * cw.z));
    }

    return col;
}

// ── Full Exterior Window Composition ─────────────────────────────────────────
vec3 renderWindowWorld(vec2 wp, float t, float scroll, vec4 cw,
                       float rainAmt, float sigAmt, float sigX, float sigActive,
                       float lodBias, float aa, vec2 moonPos, float moonIllum, vec2 sunPos) {
    float uNear = wp.x * (1.65 / 3840.0) + scroll * 0.135;
    float yNear = (wp.y - 432.0) * (1.0 / 282.0);
    vec4 nearPine = samplePanoBand(uNear, yNear, 0.678, 0.985, lodBias * 0.5);

    vec3 col = vec3(0.0);
    if (nearPine.a < 0.998) {
        float shoreY = 546.0;
        if (wp.y < shoreY) {
            col = renderUpperValley(wp, t, scroll, cw, rainAmt, lodBias, aa, moonPos, moonIllum, sunPos, true);
        } else {
            // Live Vertically-Reflected Shimmering Alpine Lake
            float depthY = max(1.0, wp.y - shoreY);
            float rx = wp.x + scroll * 145.0;
            float w1 = fun_noise2(vec2(rx * 0.012, depthY * 0.19 + t * 0.55)) - 0.5;
            float w2 = fun_noise2(vec2(rx * 0.036 - t * 0.45, depthY * 0.48 - t * 0.38)) - 0.5;
            float ripple = (w1 * 0.65 + w2 * 0.35) * smoothstep(0.0, 14.0, depthY);

            vec2 reflP = vec2(wp.x + ripple * (14.0 + depthY * 0.22),
                              shoreY - depthY * 1.18 + ripple * (18.0 + depthY * 0.25));
            vec3 refl = renderUpperValley(reflP, t, scroll, cw, rainAmt, lodBias + 0.8, aa, moonPos, moonIllum, sunPos, false);

            vec3 waterDeep = vec3(0.008, 0.018, 0.038) * cw.x
                           + vec3(0.09,  0.045, 0.062) * cw.y
                           + vec3(0.11,  0.16,  0.22)  * cw.z
                           + vec3(0.06,  0.18,  0.28)  * cw.w;
            float fres = 0.56 + 0.28 * smoothstep(0.0, 140.0, depthY);
            col = mix(waterDeep, refl * vec3(0.86, 0.92, 1.02), fres);

            // Shimmering celestial reflection column: tracks real Moon at night, Sun in morning/sunset!
            float glint = pow(clamp(0.52 + 0.95 * (w1 * 0.55 + w2 * 0.45), 0.0, 1.0), 3.4);
            float moonTrack = gauss((wp.x - moonPos.x) / (46.0 + depthY * 0.65));
            float sunTrack  = gauss((wp.x - sunPos.x)  / (56.0 + depthY * 0.72));
            col += vec3(0.54, 0.72, 1.04) * moonTrack * glint * cw.x * (0.20 + 0.85 * moonIllum) * 0.78;
            col += (vec3(1.05, 0.48, 0.18) * cw.y + vec3(1.12, 0.86, 0.54) * cw.z + vec3(0.76, 0.88, 0.98) * cw.w)
                 * sunTrack * glint * 0.68;
            col *= 0.72 + 0.28 * smoothstep(0.0, 10.0, depthY);
        }
    }

    // Composite Band 2 — Near Trackside Spruce & Pine Treeline
    if (nearPine.a > 0.001) {
        vec3 pNight   = nearPine.rgb * vec3(0.66, 0.78, 0.96) * (0.82 + 0.24 * moonIllum);
        vec3 pSunset  = nearPine.rgb * vec3(1.18, 0.70, 0.62);
        vec3 pMorning = nearPine.rgb * vec3(1.42, 1.62, 1.50) + vec3(0.020, 0.026, 0.024);
        vec3 pDay     = nearPine.rgb * vec3(1.58, 1.98, 1.72) + vec3(0.018, 0.036, 0.030);
        vec3 pLit = pNight * cw.x + pSunset * cw.y + pMorning * cw.z + pDay * cw.w;

        float sigNightOn = clamp(cw.x + cw.y * 0.85, 0.0, 1.0);
        if (sigActive > 0.001 && sigNightOn > 0.01) {
            float sigNear = gauss((wp.x - sigX) * (1.0 / 195.0)) * sigActive * sigAmt * sigNightOn;
            float topEdge = smoothstep(0.82, 0.18, yNear);
            pLit += vec3(0.42, 0.20, 0.055) * sigNear * (0.35 + 0.85 * topEdge);
        }
        col = mix(col, pLit, nearPine.a);
    }

    // Subtle Cold-Night Trackside Embers Outside the Glass (Night only)
    if (cw.x > 0.12 && wp.y > 180.0 && wp.y < 695.0) {
        vec2 ep = vec2(wp.x + scroll * 420.0, wp.y - t * 24.0) * (1.0 / 118.0);
        vec2 eid = floor(ep);
        vec2 eh = fun_hash22(eid + vec2(31.7, 19.4));
        if (eh.x > 0.86) {
            vec2 eq = (fract(ep) - 0.5) * 118.0 + 36.0 * vec2(sin(t * 1.4 + eh.x * 18.0), cos(t * 1.8 + eh.y * 18.0));
            float d2 = dot(eq, eq);
            if (d2 < 12.0) {
                float spark = (1.0 - smoothstep(1.2, 3.2, sqrt(d2))) * smoothstep(0.86, 0.98, eh.x)
                            * smoothstep(180.0, 260.0, wp.y) * smoothstep(695.0, 560.0, wp.y);
                float pulse = 0.5 + 0.5 * sin(t * 3.4 + eh.y * 27.0);
                col += vec3(1.45, 0.78, 0.24) * spark * pulse * cw.x * 0.75;
            }
        }
    }

    // Fast Foreground Trackside Catenary Poles & True Downward-Sagging Wires
    if (wp.y > 218.0) {
        float poleSpan = 1040.0;
        float wxPole = wp.x + scroll * 680.0;
        float uSpan = fract(wxPole * (1.0 / poleSpan));
        float poleDist = min(uSpan, 1.0 - uSpan) * poleSpan;

        float poleM = 0.0;
        if (poleDist < 44.0) {
            float poleBody = max(poleDist - 4.8, 224.0 - wp.y);
            float crossArm = fun_sd_rounded_box(vec2(poleDist, wp.y - 266.0), vec2(38.0, 3.8), 1.5);
            float insulator = length(vec2(abs(poleDist - 26.0), wp.y - 258.0)) - 3.6;
            poleM = cover(min(min(poleBody, crossArm), insulator), aa);
        }

        float wireM = 0.0;
        if (wp.y > 258.0 && wp.y < 342.0) {
            float catenary = 4.0 * uSpan * (1.0 - uSpan);
            float wireY1 = 264.0 + 44.0 * catenary;
            float wireY2 = 296.0 + 36.0 * catenary;
            wireM = max(cover(abs(wp.y - wireY1) - 1.0, aa), cover(abs(wp.y - wireY2) - 0.85, aa));
        }

        float pwM = max(poleM * 0.92, wireM * 0.42);
        if (pwM > 0.001) {
            vec3 ironPole = mix(vec3(0.008, 0.010, 0.016), vec3(0.045, 0.048, 0.056), cw.z + cw.w);
            float sigNightOn = clamp(cw.x + cw.y * 0.85, 0.0, 1.0);
            if (sigActive > 0.001 && sigNightOn > 0.01) {
                ironPole += vec3(0.14, 0.068, 0.022) * gauss((wp.x - sigX) * (1.0 / 170.0)) * sigActive * sigAmt * sigNightOn;
            }
            col = mix(col, ironPole, pwM);
        }
    }

    // Periodic Passing Wayside Station Lamp Post (lit warm at Night/Sunset, unlit iron post in Morning/Day!)
    if (sigActive > 0.002) {
        float sigNightOn = clamp(cw.x + cw.y * 0.88, 0.0, 1.0);
        float sigGlow = sigAmt * sigActive * sigNightOn;
        float postX = sigX + 34.0;
        float headY = 398.0;
        vec2 lq = wp - vec2(sigX, headY + 4.0);

        if (abs(wp.x - (sigX + 18.0)) < 54.0 && wp.y > headY - 30.0) {
            float postD = max(abs(wp.x - postX) - 5.2, (headY - 22.0) - wp.y);
            float armD  = sdSegment(wp, vec2(postX, headY - 16.0), vec2(sigX, headY - 11.0)) - 3.2;
            float hoodD = fun_sd_rounded_box(wp - vec2(sigX, headY - 8.0), vec2(19.0, 6.2), 3.0);
            float sigBoxD = fun_sd_rounded_box(wp - vec2(postX + 10.0, headY + 62.0), vec2(8.5, 16.0), 3.0);
            float ironM = cover(min(min(postD, armD), min(hoodD, sigBoxD)), aa);
            if (ironM > 0.001) {
                vec3 castIron = mix(vec3(0.010, 0.010, 0.014), vec3(0.048, 0.050, 0.056), cw.z + cw.w)
                              + vec3(0.16, 0.08, 0.024) * sigGlow * gauss((wp.y - headY) * (1.0 / 85.0));
                col = mix(col, castIron, ironM * 0.96);
            }
        }

        if (sigGlow > 0.01) {
            vec3 amberSig = vec3(1.75, 0.86, 0.26);
            if (dot(lq, lq) < 260.0) {
                float globe = cover(length(lq * vec2(1.05, 0.86)) - 10.5, aa);
                col = mix(col, amberSig * (1.15 + 0.75 * sigGlow), globe);
            }

            float below = max(0.0, wp.y - (headY + 2.0));
            float coneHalf = 16.0 + below * 0.56;
            float lqLen = length(lq);
            float cone = exp(-pow(lq.x / coneHalf, 2.0)) * exp(-below * 0.0046) * smoothstep(-4.0, 24.0, below);
            col += amberSig * sigGlow * (0.28 * cone + 0.26 * gauss(lqLen * (1.0 / 56.0)) + 0.09 * gauss(lqLen * (1.0 / 175.0)));

            vec2 gq = wp - vec2(postX + 10.0, headY + 56.0);
            float gLen2 = dot(gq, gq);
            if (gLen2 < 7500.0) {
                float gLen = sqrt(gLen2);
                vec3 emerald = vec3(0.18, 1.38, 0.62);
                if (gLen < 6.5) {
                    col = mix(col, emerald * (0.85 + 0.65 * sigGlow), cover(gLen - 4.2, aa));
                }
                col += emerald * sigGlow * 0.14 * gauss(gLen * (1.0 / 26.0));
            }
        } else if (dot(lq, lq) < 200.0) {
            // Unlit glass globe in daytime
            float globe = cover(length(lq * vec2(1.05, 0.86)) - 9.5, aa);
            col = mix(col, vec3(0.58, 0.64, 0.70), globe * 0.72);
        }
    }

    // Soft diagonal golden morning sunbeams filtering down across the valley air (Morning only!)
    if (cw.z > 0.05 && rainAmt < 0.75) {
        vec2 sd = wp - sunPos;
        float angle = atan(sd.y, sd.x);
        float shafts = pow(0.5 + 0.5 * sin(angle * 15.0 + t * 0.08), 2.2)
                     * (0.48 + 0.52 * fun_noise2(vec2(angle * 7.5, t * 0.04)));
        float rayFade = exp(-length(sd) * 0.0015) * smoothstep(-40.0, 210.0, sd.y);
        col += vec3(0.84, 0.58, 0.26) * shafts * rayFade * cw.z * (1.0 - rainAmt * 0.7) * 0.34;
    }

    return col;
}

// ── Window Glass Shader: Multi-Layer Rain Refraction, Wipeable Mist & Interior Lamp Reflection ──
vec3 renderGlassPane(vec2 p, float t, float scroll, float speed, float rainAmt,
                     vec4 cw, float lampEff, float sigAmt, float sigX, float sigActive,
                     float aa, vec2 moonPos, float moonIllum, vec2 sunPos) {
    vec4 rain = vec4(0.0);
    if (rainAmt > 0.005) {
        float slant = 0.26 + 0.46 * speed;
        vec4 riv = trainRivulet(p, t, speed, 82.0, slant, rainAmt)
                 + trainRivulet(p + vec2(179.0, 64.0), t * 0.80, speed, 48.0, slant, rainAmt) * 0.85;
        float rivOcc = min(1.0, riv.z + riv.w);
        vec4 spr = (rivOcc < 0.99)
            ? (trainSpray(p, 24.0, slant, rainAmt) + trainSpray(p + vec2(143.0, 91.0), 13.0, slant, rainAmt) * 0.62) * (1.0 - rivOcc)
            : vec4(0.0);
        rain = riv + spr;
    }
    float wet = clamp(rain.z, 0.0, 1.0);

    float edgeCool = smoothstep(230.0, 20.0, min(min(p.x - 192.0, 1348.0 - p.x), min(p.y - 82.0, 698.0 - p.y)));
    float wipe = 0.0;
    if (u_TouchEnergy > 0.005) {
        vec2 touchPx = vec2(u_TouchUV.x, 1.0 - u_TouchUV.y) * SIZE;
        wipe = u_TouchEnergy * exp(-dot(p - touchPx, p - touchPx) * (1.0 / 14000.0));
    }
    float mistNoise = 0.62 + 0.38 * fun_noise2(p * 0.015);
    float mist = clamp((0.06 + 0.34 * rainAmt + 0.08 * cw.z) * (0.45 + 0.55 * edgeCool) * mistNoise
                       * (1.0 - min(1.0, wet + rain.w * 0.86)) * (1.0 - wipe * 0.94), 0.0, 0.55);

    vec2 refrP = p + u_Parallax * vec2(12.0, 6.0) + rain.xy * 78.0;
    vec3 outside = renderWindowWorld(refrP, t, scroll, cw, rainAmt,
                                     sigAmt, sigX, sigActive, mist * 2.4, aa, moonPos, moonIllum, sunPos);

    vec3 mistTint = vec3(0.016, 0.028, 0.052) * cw.x + vec3(0.24, 0.13, 0.10) * cw.y
                  + vec3(0.46,  0.40,  0.36)  * cw.z + vec3(0.32, 0.38, 0.46) * cw.w;
    outside = mix(outside, mistTint, mist * 0.46);

    if (wet > 0.001 || rain.w > 0.001) {
        outside *= 1.0 + wet * (0.26 + 0.95 * rain.y) + rain.w * 0.07;
        vec3 skyRimCol = vec3(0.50, 0.72, 1.06) * cw.x + vec3(0.95, 0.60, 0.42) * cw.y
                       + vec3(1.05, 0.88, 0.68) * cw.z + vec3(0.84, 0.92, 1.02) * cw.w;
        outside += skyRimCol * wet * smoothstep(0.38, 0.76, dot(rain.xy, vec2(-0.42, 0.90))) * 0.78;
        float warmRim = 0.42 * lampEff * gauss((p.x - 420.0) * (1.0 / 380.0));
        float sigNightOn = clamp(cw.x + cw.y * 0.85, 0.0, 1.0);
        if (sigActive > 0.001 && sigNightOn > 0.01) {
            warmRim += 0.74 * sigAmt * sigActive * sigNightOn * gauss((p.x - sigX) * (1.0 / 280.0));
        }
        outside += vec3(1.26, 0.66, 0.24) * wet * max(0.0, -rain.x) * warmRim;
    }

    // Subtle interior ghost reflection of the warm lamp on dark night/dusk glass only
    float reflAmt = (0.015 + 0.095 * cw.x + 0.04 * cw.y) * (1.0 - mist * 0.55);
    vec2 lampRefl = (p - vec2(465.0, 392.0)) * vec2(0.75, 1.22);
    outside += vec3(1.05, 0.54, 0.18) * lampEff * gauss(length(lampRefl) * (1.0 / 140.0)) * reflAmt;

    float innerEdge = min(min(p.x - 192.0, 1348.0 - p.x), min(p.y - 82.0, 698.0 - p.y));
    outside *= 0.66 + 0.34 * smoothstep(0.0, 26.0, innerEdge);

    return outside;
}

// ── Live Animated Foreground Props ───────────────────────────────────────────

vec3 drawLampPullChain(vec3 col, vec2 p, float t, float speed, float lampEff, float dayLum, float sweep, float aa) {
    vec2 anchor = vec2(486.0, 444.0);
    if (abs(p.x - anchor.x) > 54.0 || p.y < anchor.y - 4.0 || p.y > anchor.y + 188.0) return col;

    float swing = (0.055 + 0.045 * speed) * sin(t * 1.48)
                + 0.022 * sin(t * 3.12 + 0.8) * (0.4 + speed);
    float lenChain = 152.0;

    vec2 dir = vec2(sin(swing), cos(swing));
    vec2 nrm = vec2(dir.y, -dir.x);
    vec2 q = p - anchor;
    float along = dot(q, dir);
    float perp  = dot(q, nrm);

    if (along >= 0.0 && along <= lenChain + 24.0 && abs(perp) < 16.0) {
        float cordM = cover(abs(perp) - 1.1, aa) * step(along, lenChain);
        col = mix(col, vec3(0.18, 0.10, 0.036) * (0.45 + lampEff * 0.75 + 0.35 * dayLum), cordM * 0.85);

        float pitch = 6.2;
        float bIdx = floor(along * (1.0 / pitch));
        if (bIdx >= 0.0 && bIdx < 24.0) {
            vec2 bc = vec2(perp, along - (bIdx + 0.5) * pitch);
            float br = length(bc);
            float beadM = cover(br - 2.45, aa);
            if (beadM > 0.001) {
                float hl = gauss(length(bc - vec2(-0.7, -0.7)) * (1.0 / 1.4));
                vec3 brass = vec3(0.32, 0.18, 0.06) * (0.45 + 0.65 * lampEff + 0.45 * dayLum + 0.45 * sweep)
                           + vec3(1.15, 0.78, 0.34) * hl * (0.35 + 0.65 * lampEff + 0.35 * dayLum);
                col = mix(col, brass, beadM);
            }
        }

        vec2 ac = vec2(perp, along - (lenChain + 10.0));
        if (ac.y >= -12.0 && ac.y <= 14.0) {
            float acR = mix(3.2, 7.6, smoothstep(-10.0, 4.0, ac.y)) * (1.0 - 0.55 * smoothstep(4.0, 12.0, ac.y));
            float acD = max(abs(ac.x) - acR, max(-10.0 - ac.y, ac.y - 12.0));
            float acM = cover(acD, aa);
            if (acM > 0.001) {
                float nx = clamp(ac.x / max(acR, 1.0), -1.0, 1.0);
                float spec = pow(max(0.0, 1.0 - abs(nx + 0.35) * 1.9), 3.0);
                vec3 acorn = vec3(0.30, 0.17, 0.055) * (0.45 + 0.65 * lampEff + 0.45 * dayLum + 0.5 * sweep) * (0.55 + 0.55 * sqrt(max(0.0, 1.0 - nx * nx)))
                           + vec3(1.22, 0.84, 0.38) * spec * (0.35 + 0.65 * lampEff + 0.35 * dayLum);
                col = mix(col, acorn, acM);
            }
        }
    }
    return col;
}

vec3 drawTeaLife(vec3 col, vec2 p, float t, float speed, float clack, float lampEff, float dayLum, float morningW, float sweep) {
    vec2 tq = (p - vec2(764.0, 783.0)) * vec2(1.0 / 74.0, 1.0 / 10.0);
    float tr2 = dot(tq, tq);
    if (tr2 < 1.0) {
        float tr = sqrt(tr2);
        float phase = tr * 18.0 - t * (2.4 + 1.8 * speed);
        float crest = pow(0.5 + 0.5 * sin(phase), 3.0);
        float env = (1.0 - tr2) * smoothstep(0.04, 0.30, tr);
        float amp = 0.55 + 0.45 * clack;
        col += vec3(0.88, 0.56, 0.24) * crest * env * amp * (0.055 + 0.095 * lampEff + 0.05 * dayLum + 0.07 * sweep);
    }

    vec2 s = vec2(p.x - 764.0, 774.0 - p.y);
    if (s.y > 0.0 && s.y < 230.0 && abs(s.x) < 125.0) {
        float y = s.y;
        float drift = fun_noise2(vec2(s.x * 0.017 - t * 0.10, y * 0.012 - t * 0.52));
        float envY = smoothstep(0.0, 18.0, y) * (1.0 - smoothstep(18.0, 224.0, y)) * (0.32 + 0.68 * drift);
        float invW = 1.0 / (4.2 + 0.072 * y);
        float ampX = 4.5 + y * 0.11;
        float sumW = 0.0;
        for (int i = 0; i < 3; ++i) {
            float k = float(i) - 1.0;
            float x = s.x + 28.0 * k + (sin(y * 0.044 - t * 1.48 + k * 2.8) + drift * 2.0 - 1.0) * ampX;
            sumW += exp(-abs(x) * invW);
        }
        vec3 steamTint = mix(vec3(0.76, 0.80, 0.86), vec3(1.06, 0.78, 0.52), clamp(lampEff * 0.75 + morningW * 0.45, 0.0, 1.0));
        steamTint += vec3(0.34, 0.18, 0.06) * sweep + vec3(0.24, 0.24, 0.26) * dayLum;
        col += steamTint * sumW * envY * (0.11 + 0.03 * morningW);
    }
    return col;
}

// Clean cut-crystal water meniscus inside the glass (removed the unmotivated bright stain beside the glass!)
vec3 drawCrystalWater(vec3 col, vec2 p, float t, float speed, float clack, float lampEff, float dayLum, float sweep, float aa) {
    vec2 q = p - vec2(1398.0, 822.0);
    if (abs(q.x) > 52.0 || abs(q.y) > 70.0) return col;

    float ty = clamp((p.y - 760.0) * (1.0 / 124.0), 0.0, 1.0);
    float halfW = mix(42.5, 36.2, ty);
    float inGlass = cover(abs(q.x) - halfW, aa) * smoothstep(762.0, 768.0, p.y) * (1.0 - smoothstep(866.0, 874.0, p.y));
    if (inGlass > 0.001) {
        float nx = clamp(q.x / max(halfW, 1.0), -1.0, 1.0);
        float ellArc = sqrt(max(0.0, 1.0 - nx * nx));
        float tilt = 3.8 * sin(t * 1.12) * nx;
        float wave = 1.6 * sin(q.x * 0.26 + t * (5.0 + 3.2 * speed)) * (0.30 + 0.70 * clack);
        float surfCenter = 805.0 + tilt + wave;
        float surfFront = surfCenter + 6.4 * ellArc;
        float surfBack  = surfCenter - 5.2 * ellArc;

        float inBody = smoothstep(surfBack - 1.5, surfBack + 2.0, p.y);
        float onTopDisk = smoothstep(surfBack - 1.2, surfBack + 1.5, p.y) * (1.0 - smoothstep(surfFront - 1.2, surfFront + 1.5, p.y));
        float frontRim = gauss((p.y - surfFront) * (1.0 / 1.45)) * (0.65 + 0.35 * ellArc);
        float backRim  = gauss((p.y - surfBack) * (1.0 / 1.35)) * 0.45;

        col = mix(col, col * vec3(0.84, 0.90, 0.98) + vec3(0.022, 0.030, 0.044) * (0.45 + 0.55 * dayLum), inGlass * inBody * 0.36);
        vec3 menCol = mix(vec3(0.68, 0.82, 1.04), vec3(1.18, 0.86, 0.50), clamp(lampEff * 0.58 + sweep * 0.5, 0.0, 1.0));
        col += menCol * onTopDisk * inGlass * (0.08 + 0.09 * lampEff + 0.06 * dayLum + 0.09 * sweep);
        col += menCol * (frontRim * 0.58 + backRim * 0.32) * inGlass * (0.32 + 0.38 * lampEff + 0.28 * dayLum + 0.28 * clack + 0.38 * sweep);
    }
    return col;
}

vec3 drawCompassNeedle(vec3 col, vec2 p, float t, float speed, float lampEff, float dayLum, float sweep, float aa) {
    vec2 ctr = vec2(1586.0, 903.0);
    if (abs(p.x - ctr.x) > 38.0 || abs(p.y - ctr.y) > 28.0) return col;
    vec2 q = vec2(p.x - ctr.x, (p.y - ctr.y) * (1.0 / 0.70));
    float r = length(q);
    if (r > 36.0) return col;

    float heading = -0.52 + 0.26 * sin(t * 0.24) + 0.09 * sin(t * 0.73 + 1.1) * (0.4 + speed)
                  + 0.03 * sin(t * 2.4);
    vec2 dir = vec2(sin(heading), -cos(heading));
    vec2 perp = vec2(dir.y, -dir.x);

    vec2 qs = q - vec2(1.8, 2.2);
    float alongS = dot(qs, dir);
    float sideS  = abs(dot(qs, perp));
    float widthS = 3.8 * max(0.0, 1.0 - abs(alongS) * (1.0 / 26.0));
    float shM = cover(sideS - widthS, aa) * step(abs(alongS), 26.0);
    col *= 1.0 - 0.34 * shM;

    float along = dot(q, dir);
    float side  = abs(dot(q, perp));
    float width = 3.8 * max(0.0, 1.0 - abs(along) * (1.0 / 26.0));
    float needleM = cover(side - width, aa) * step(abs(along), 26.0);
    if (needleM > 0.001) {
        float l = 0.50 + 0.52 * lampEff + 0.55 * dayLum + 0.55 * sweep;
        col = mix(col, (along > 0.0 ? vec3(0.66, 0.09, 0.07) : vec3(0.06, 0.09, 0.16)) * l, needleM);
    }

    col = mix(col, vec3(0.68, 0.46, 0.18) * (0.50 + 0.60 * lampEff + 0.48 * dayLum), cover(r - 3.4, aa));
    float glass = gauss((q.x * 0.65 + q.y * 0.75 + 13.0) * (1.0 / 8.5)) * smoothstep(34.0, 12.0, r);
    col += vec3(0.32, 0.28, 0.24) * glass * (0.14 + 0.18 * lampEff + 0.25 * sweep + 0.20 * dayLum);
    return col;
}

float clockHand(vec2 p, float phase, float extent, float back, float w0, float w1) {
    vec2 d = vec2(sin(phase * TAU), -cos(phase * TAU));
    float proj = clamp(dot(p, d), -back, extent);
    float f = clamp((proj + back) / max(extent + back, 1e-4), 0.0, 1.0);
    return length(p - d * proj) - mix(w0, w1, f);
}

vec3 drawChronometerHands(vec3 col, vec2 p, vec2 lightDir2D, float lampEff, float dayLum, float sweep, float aa) {
    vec2 ctr = vec2(1636.0, 354.0);
    vec2 q = p - ctr;
    if (abs(q.x) > 107.0 || abs(q.y) > 107.0) return col;
    float r = length(q);
    if (r > 106.0) return col;

    float sec = u_Clock.z;
    float minute = u_Clock.y + sec * (1.0 / 60.0);
    float hour = mod(u_Clock.x, 12.0) + minute * (1.0 / 60.0);

    vec2 sq = p - vec2(1636.0, 404.0);
    if (dot(sq, sq) < 625.0) {
        float sSh = clockHand(sq - lightDir2D * 1.8, sec * (1.0 / 60.0), 19.5, 5.5, 1.0, 0.65);
        col *= 1.0 - 0.28 * (1.0 - smoothstep(-0.6, 2.2, sSh));
        float sM = cover(clockHand(sq, sec * (1.0 / 60.0), 19.5, 5.5, 0.95, 0.55), aa);
        vec3 railRed = vec3(0.58, 0.065, 0.042) * (0.55 + 0.52 * lampEff + 0.50 * dayLum + 0.60 * sweep);
        col = mix(col, railRed, sM);
        col = mix(col, vec3(0.48, 0.30, 0.11) * (0.55 + 0.48 * lampEff + 0.45 * dayLum), cover(length(sq) - 2.3, aa));
    }

    vec2 shOff = lightDir2D * 3.4;
    float hSh = min(clockHand(q - shOff, hour * (1.0 / 12.0), 54.0, 14.0, 4.4, 1.9),
                    clockHand(q - shOff, minute * (1.0 / 60.0), 82.0, 18.0, 3.1, 1.3));
    col *= 1.0 - 0.30 * (1.0 - smoothstep(-0.8, 3.2, hSh));

    float hM = cover(clockHand(q, hour * (1.0 / 12.0), 54.0, 14.0, 4.1, 1.7), aa);
    float mM = cover(clockHand(q, minute * (1.0 / 60.0), 82.0, 18.0, 2.8, 1.1), aa);
    vec2 hDir = vec2(sin(hour * (TAU / 12.0)), -cos(hour * (TAU / 12.0)));
    float breguetRing = cover(abs(length(q - hDir * 39.0) - 4.4) - 1.35, aa);

    vec3 bluedSteel = vec3(0.020, 0.026, 0.044) + vec3(0.07, 0.09, 0.14) * (0.35 + 0.55 * sweep + 0.45 * dayLum);
    col = mix(col, bluedSteel, max(max(hM, mM), breguetRing));

    col = mix(col, vec3(0.04, 0.025, 0.018), cover(r - 6.2, aa));
    col = mix(col, vec3(0.76, 0.48, 0.18) * (0.60 + 0.52 * lampEff + 0.45 * sweep + 0.42 * dayLum), cover(r - 3.6, aa));
    float crystalSweep = gauss((q.x * 0.68 + q.y * 0.73 + 38.0 - sweep * 52.0) * (1.0 / 20.0)) * smoothstep(104.0, 48.0, r);
    col += vec3(0.36, 0.28, 0.20) * crystalSweep * (0.06 + 0.26 * sweep + 0.10 * dayLum);
    return col;
}

void main() {
    float t = u_Time;
    float aa = max(0.55, 0.68 * (1080.0 / max(u_Resolution.y, 1.0)));
    float speed  = 0.18 + 1.32 * u_Param0.x;
    float warmth = 0.25 + 1.15 * u_Param0.y;
    float rainP  = u_Param0.z;
    float sigAmt = u_Param0.w;

    // Full 24h atmospheric cycle weights: x=night, y=sunset, z=morning, w=day
    vec4 cw = dayCycleWeights(u_SunElev);
    float dayLum = cw.w + cw.z * 0.82 + cw.y * 0.35;

    // Real astronomical lunar phase & local sky position
    float moonIllum = 0.5 - 0.5 * cos(u_MoonPhase * TAU);
    vec2  moonPos   = computeMoonPos(u_Clock.w, u_MoonPhase);
    // Sun position: left-center alpine saddle in Morning, right-center pass at Sunset, high above frame in Day
    vec2  sunPos    = mix(vec2(1060.0, 286.0), vec2(692.0, 250.0), clamp(cw.z / max(cw.y + cw.z, 1e-3), 0.0, 1.0));
    sunPos = mix(sunPos, vec2(860.0, -70.0), cw.w);

    float liveRain = (u_Weather.w > 0.5) ? clamp(u_Precip * 0.85, 0.0, 0.85) : 0.0;
    float rainAmt  = clamp(max(rainP, liveRain), 0.0, 1.0);

    // Organic train suspension sway + C1-smooth twin-axle rail-joint rhythm
    float railRate = 0.42 + 0.68 * u_Param0.x;
    float u1 = fract(t * railRate);
    float u2 = fract(t * railRate + 0.14);
    float p1 = smoothstep(0.0, 0.07, u1) * exp(-u1 * 9.0) * 1.45;
    float p2 = smoothstep(0.0, 0.07, u2) * exp(-u2 * 9.0) * 1.05;
    float clack = clamp(p1 + p2, 0.0, 1.0);
    float swayX = sin(t * 0.58) * 1.4 + sin(t * 1.37) * 0.45;
    float swayY = sin(t * 1.16) * 0.9 + clack * 0.65;

    // 2.5D PBR depth parallax + subtle live curtain hem & right-side leaf sway!
    vec2 uv = vec2(v_UV.x, 1.0 - v_UV.y);
    float zCoarse = textureLod(u_PlateDepth, uv, 2.0).r;
    uv += (u_Parallax * (zCoarse - 0.40) * 6.5 + vec2(swayX, swayY) * (0.25 + 0.75 * zCoarse)) / SIZE;

    vec2 p = uv * SIZE;
    if (p.x < 236.0 && p.y > 466.0 && p.y < 752.0) {
        float cMask = smoothstep(466.0, 520.0, p.y) * smoothstep(236.0, 195.0, p.x);
        float cWave = (sin(t * 1.25 + p.y * 0.014) * 2.2 + clack * 0.8) * cMask;
        uv.x += cWave / SIZE.x;
        p = uv * SIZE;
    } else if (p.x > 1765.0 && p.y > 295.0 && p.y < 654.0) {
        float lDepth = textureLod(u_PlateDepth, uv, 0.0).r;
        float leafM = smoothstep(0.64, 0.70, lDepth) * (1.0 - smoothstep(0.75, 0.82, lDepth));
        float lSway = (sin(t * 1.65 + p.y * 0.022) * 1.8 + sin(t * 3.8 + p.x * 0.03) * 0.8 * clack) * leafM;
        uv += vec2(lSway, lSway * 0.45) / SIZE;
        p = uv * SIZE;
    }

    vec3 mat = textureLod(u_PlateDepth, uv, 0.0).rgb;

    // Periodic passing wayside station/signal lamp post gliding RIGHT -> LEFT
    float sigPeriod  = 15.5 / max(0.55 + 0.75 * u_Param0.x, 0.45);
    float sigPhase   = fract((t + 2.8) / sigPeriod);
    float sigX       = mix(1540.0, -40.0, clamp(sigPhase * (1.0 / 0.36), 0.0, 1.0));
    float sigActive  = smoothstep(0.0, 0.04, sigPhase) * (1.0 - smoothstep(0.32, 0.37, sigPhase));
    float sigNightOn = clamp(cw.x + cw.y * 0.88, 0.0, 1.0);
    float sigPower   = sigAmt * sigActive * sigNightOn;

    // Cabin reading lamp glows richly at Night & Sunset, switches cleanly off in bright Morning & Day!
    float bulb = 1.0 + 0.032 * sin(t * 1.34) + 0.018 * sin(t * 2.71);
    float lampCycle = cw.x * 1.04 + cw.y * 0.92 + cw.z * 0.14 + cw.w * 0.0;
    float lampEff   = warmth * lampCycle * bulb;
    vec3  warmCol   = vec3(1.00, 0.60, 0.26) * lampEff;

    vec2 apQ = p - vec2(398.0, 436.0);
    float aperture = 1.0 - smoothstep(0.88, 1.0, length(apQ * vec2(1.0 / 169.0, 1.0 / 21.0)));

    float sweepMask = 0.0;
    if (sigPower > 0.001) {
        float sweepCenter = 1650.0 - (sigX - 200.0) * 1.15;
        sweepMask = gauss((p.x - sweepCenter + (p.y - 460.0) * 0.24) * (1.0 / 340.0)) * sigPower;
    }

    vec3 col = vec3(0.0);

    // ── Interior 3D PBR Lighting (SKIPPED completely on solid window glass pixels mat.b >= 0.999!) ──
    if (mat.b < 0.999) {
        vec3 base = textureLod(u_PlateAlbedo, uv, 0.0).rgb;
        // When lamp is turned off in bright Morning/Day, tone down baked warm lamp-underside diffuser
        float lampOff = 1.0 - clamp(lampCycle * 1.8, 0.0, 1.0);
        if (lampOff > 0.001 && aperture > 0.001) {
            base = mix(base, base * vec3(0.56, 0.54, 0.58), aperture * lampOff);
        }
        vec3 n    = normalize(textureLod(u_PlateNormal, uv, 0.0).rgb * 2.0 - 1.0);

        vec2 qLamp = p - vec2(398.0, 444.0);
        vec3 lLamp = normalize(vec3(-qLamp, 220.0));
        float diffLamp = max(0.0, dot(n, lLamp));
        float specLamp = pow(max(0.0, dot(n, normalize(lLamp + vec3(0.0, 0.0, 1.0)))), 36.0) * (1.0 - mat.g);
        float falloff  = 1.0 / (1.0 + dot(qLamp, qLamp) * (1.0 / 345000.0));
        float onUpperDome = (1.0 - smoothstep(140.0, 185.0, abs(p.x - 398.0))) * smoothstep(436.0, 396.0, p.y) * smoothstep(278.0, 315.0, p.y);
        float domeProtect = mix(1.0, 0.62, onUpperDome);

        // Window bounce & directional sunlight (cool moonlight at night, fiery amber at sunset, warm morning sun, crisp daylight!)
        vec2 winLightSrc = mix(vec2(770.0, 395.0), sunPos, clamp(cw.z + cw.y * 0.6, 0.0, 1.0));
        vec3 lWin = normalize(vec3(winLightSrc - p, 420.0));
        float diffWin = max(0.0, dot(n, lWin));
        float specWin = pow(max(0.0, dot(n, normalize(lWin + vec3(0.0, 0.0, 1.0)))), 28.0) * (1.0 - mat.g);

        vec3 ambient = vec3(0.20, 0.25, 0.40) * cw.x
                     + vec3(0.46, 0.28, 0.24) * cw.y
                     + vec3(0.64, 0.56, 0.52) * cw.z
                     + vec3(0.72, 0.77, 0.84) * cw.w;
        vec3 winFill = vec3(0.13, 0.21, 0.37) * cw.x * (0.75 + 0.35 * moonIllum)
                     + vec3(0.62, 0.28, 0.14) * cw.y
                     + vec3(0.84, 0.62, 0.40) * cw.z
                     + vec3(0.60, 0.68, 0.76) * cw.w;

        vec3 lightSum = ambient + winFill * (0.16 + diffWin * 0.54)
                      + warmCol * falloff * domeProtect * (0.72 + diffLamp * 1.14);
        vec3 specSum  = warmCol * falloff * domeProtect * specLamp * 0.42
                      + winFill * specWin * (0.14 + 0.22 * (cw.z + cw.w));

        if (sweepMask > 0.001) {
            float transomShadow = 1.0 - 0.28 * gauss((p.y - 245.0 - (p.x - 1360.0) * 0.14) * (1.0 / 28.0)) * step(1355.0, p.x);
            vec3 lSweep = normalize(vec3(sigX - p.x, 380.0 - p.y, 260.0));
            float diffSweep = max(0.0, dot(n, lSweep));
            float specSweep = pow(max(0.0, dot(n, normalize(lSweep + vec3(0.0, 0.0, 1.0)))), 30.0) * (1.0 - mat.g);
            vec3 sweepAmber = vec3(1.15, 0.56, 0.16) * sweepMask * transomShadow;
            lightSum += sweepAmber * (0.42 + diffSweep * 1.25);
            specSum  += sweepAmber * specSweep * 0.55;
        }

        col = base * lightSum + specSum;

        if (u_BuiltinClock > 0.5) {
            vec2 lightDir2D = (sweepMask > 0.001)
                ? normalize(mix(vec2(1.0, 0.35), vec2(p.x - sigX, p.y - 380.0) * 0.002, clamp(sweepMask * 0.85, 0.0, 1.0)))
                : normalize(vec2(1.0, 0.35));
            col = drawChronometerHands(col, p, lightDir2D, lampEff, dayLum, sweepMask, aa);
        }
    }

    // ── Composite Living Scrolling Exterior World through Window Glass (mat.b) ──
    if (mat.b > 0.001) {
        vec3 glassCol = renderGlassPane(p, t, t * speed, u_Param0.x, rainAmt,
                                        cw, lampEff, sigAmt, sigX, sigActive, aa, moonPos, moonIllum, sunPos);
        col = (mat.b >= 0.999) ? glassCol : mix(col, glassCol, mat.b);
    }

    // ── Soft Golden Morning Sunlight Streaming Diagonally Onto the Cabin Table & Brass (Morning only!) ──
    if (cw.z > 0.05 && rainAmt < 0.75) {
        float diag = (p.x - 840.0) - (p.y - 720.0) * 0.55;
        float sunPool = gauss(diag * (1.0 / 320.0)) * smoothstep(320.0, 820.0, p.y);
        col += vec3(0.24, 0.15, 0.06) * sunPool * cw.z * (1.0 - rainAmt * 0.65);
    }

    // ── Glowing Art-Deco Lamp Underside Aperture, Soft Dome Glow & Reading Cone ──
    if (lampEff > 0.005) {
        float domeHalo = exp(-length((p - vec2(398.0, 432.0)) * vec2(0.56, 1.05)) * 0.014);
        float readingCone = exp(-abs(apQ.x) / (155.0 + max(0.0, apQ.y) * 0.62))
                          * smoothstep(-6.0, 115.0, apQ.y) * (1.0 - smoothstep(260.0, 560.0, apQ.y));
        col += warmCol * (aperture * 1.75 + domeHalo * 0.22 * smoothstep(-32.0, 22.0, apQ.y)
                        + vec3(1.0, 0.50, 0.14) * readingCone * 0.10);
    }

    // ── Live Animated Foreground Cabin Props ──
    col = drawLampPullChain(col, p, t, u_Param0.x, lampEff, dayLum, sweepMask, aa);
    col = drawTeaLife(col, p, t, u_Param0.x, clack, lampEff, dayLum, cw.z, sweepMask);
    col = drawCrystalWater(col, p, t, u_Param0.x, clack, lampEff, dayLum, sweepMask, aa);
    col = drawCompassNeedle(col, p, t, u_Param0.x, lampEff, dayLum, sweepMask, aa);

    // ── Delicate Floating Dust Motes Drifting Lazily in the Warm Table Lamp Cone / Morning Sunbeams ──
    float moteVis = max(lampEff, cw.z * 0.85);
    if (moteVis > 0.18) {
        vec2 dp = p - vec2(398.0, 620.0);
        if (abs(dp.x) < 280.0 && abs(dp.y) < 220.0) {
            vec2 mg = (dp + vec2(sin(t * 0.25) * 28.0, -t * 7.5)) * (1.0 / 52.0);
            vec2 mid = floor(mg);
            vec2 mh = fun_hash22(mid + vec2(61.3, 19.7));
            if (mh.x > 0.45) {
                vec2 mq = (fract(mg) - 0.5) * 52.0 + 16.0 * vec2(sin(t * 0.55 + mh.x * 20.0), cos(t * 0.48 + mh.y * 20.0));
                float d2 = dot(mq, mq);
                if (d2 < 6.0) {
                    float mote = (1.0 - smoothstep(0.6, 2.2, sqrt(d2))) * smoothstep(0.45, 0.94, mh.x);
                    float inCone = gauss(dp.x * (1.0 / 190.0)) * gauss(dp.y * (1.0 / 160.0));
                    col += vec3(1.25, 0.82, 0.40) * mote * inCone * moteVis * 0.38;
                }
            }
        }
    }

    FragColor = vec4(max(col, vec3(0.0)), 1.0);
}
