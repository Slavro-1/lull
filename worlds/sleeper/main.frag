#version 460 core
// Midnight Sleeper — 2.5D PBR luxury Pullman compartment gliding through
// a seamless 3-layer Cairo-illustrated alpine panorama with live water reflections,
// passing railway viaduct traffic, wind-sheared rain, and 3D-lit animated cabin props.

const vec2  SIZE = vec2(1920.0, 1080.0);
const float PI   = 3.14159265359;
const float TAU  = 6.28318530718;

float gauss(float x) { return exp2(-x * x); }

float cover(float d) {
    float w = max(0.55, 0.68 * fwidth(d));
    return 1.0 - smoothstep(-w, w, d);
}

float sdSegment(vec2 p, vec2 a, vec2 b) {
    vec2 pa = p - a, ba = b - a;
    float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-5), 0.0, 1.0);
    return length(pa - ba * h);
}

// ── Physically Accurate Wind-Sheared Train Rain (Y-down screen pixels) ───────
// Train moves RIGHT (+x) -> scenery scrolls LEFT (-x) -> wind shears rain DOWN-LEFT (↙).
// Constant lane coordinate gx = p.x + p.y * slant slopes top-right -> bottom-left!
vec4 dropBead(vec2 q, float r) {
    q /= max(r, 1e-3);
    float m = 1.0 - smoothstep(0.68, 1.0, dot(q, q));
    return vec4(q * m, m, 0.0);
}

vec4 trainRivulet(vec2 p, float t, float speed, float pitch, float slant, float amount) {
    vec2 g = vec2(p.x + p.y * slant, p.y);
    float lane = floor(g.x / pitch);
    vec2 seed = fun_hash22(vec2(lane, pitch));
    float present = smoothstep(0.86 - amount * 0.80, 0.99 - amount * 0.38, seed.x * 0.72 + 0.28);
    if (present <= 0.001) return vec4(0.0);

    float travel = t * (34.0 + 96.0 * speed) * (0.65 + 0.70 * seed.x) + seed.y * 290.0;
    travel += sin(travel * 0.036 + lane) * 14.0;
    float period = pitch * 5.2;
    float y = mod(g.y - travel, period) - period * 0.76;
    float x = (fract(g.x / pitch) - 0.5) * pitch;
    x += pitch * (0.24 * (seed.y - 0.5) + 0.068 * sin(g.y * 0.038 + lane) + 0.038 * sin(g.y * 0.088 + lane * 1.7));
    float r = pitch * (0.056 + 0.052 * seed.x) * (0.76 + 0.44 * amount);

    // Trail sits behind the falling drop (y < 0 => higher up and further right!)
    float trail = (1.0 - smoothstep(-6.0, 1.5, y)) * smoothstep(-period * 0.78, -period * 0.12, y);
    float wake = trail * (1.0 - smoothstep(r * 0.38, r * 1.28, abs(x)));

    float subId = floor(g.y / 21.0);
    vec2 sp = fun_hash22(vec2(lane, subId));
    vec4 front = dropBead(vec2(x, y * 0.72), r);
    vec4 tail  = dropBead(vec2(x + (sp.x - 0.5) * 3.0, mod(g.y, 21.0) - 10.0), r * (0.12 + sp.y * 0.34));
    return (front + trail * tail * 0.85 + vec4(0.0, 0.0, 0.0, wake)) * present;
}

vec4 trainSpray(vec2 p, float pitch, float slant, float amount) {
    vec2 g = vec2(p.x + p.y * slant * 0.35, p.y);
    vec2 cell = floor(g / pitch);
    vec2 h = fun_hash22(cell + vec2(17.3, 5.1));
    vec2 q = (fract(g / pitch) - 0.20 - 0.60 * h) * pitch;
    float s = 0.56 + 0.44 * sin(u_Time * 0.42 + TAU * fract(h.x * 29.0));
    float vis = smoothstep(0.82 - amount * 0.74, 0.98 - amount * 0.32, h.x);
    return dropBead(q, 0.70 + pitch * 0.13 * s * h.y) * vis;
}

// ── Seamless Panorama Atlas Sampler (emissive.png: 3840 x 1440, 3 RGBA bands) ──
vec4 samplePanoBand(float uScroll, float yNorm, float vMin, float vMax, float lod) {
    if (yNorm <= 0.0 || yNorm >= 1.0) return vec4(0.0);
    float u = fract(uScroll);
    // Keep strictly inside the band's guard rails so mipmaps never bleed across strips
    float v = mix(vMin, vMax, clamp(yNorm, 0.002, 0.998));
    return textureLod(u_PlateEmissive, vec2(u, v), lod);
}

// ── Painterly Night/Twilight Sky, Stars, Cohesive Crescent Moon & Cloud Veils ──
vec3 starField(vec2 p, float pitch, float t) {
    vec2 cell = floor(p / pitch);
    vec2 seed = fun_hash22(cell);
    vec2 q = (fract(p / pitch) - 0.18 - 0.64 * seed) * pitch;
    float radius = 0.42 + seed.y * seed.y * 1.15;
    float strength = pow(seed.x, 5.2) * (0.68 + 0.32 * sin(t * 0.78 + seed.x * 91.0));
    float d = length(q);
    float aa = max(0.55, 0.65 * fwidth(p.x));
    float core = 1.0 - smoothstep(radius - aa, radius + aa, d);
    vec3 tint = mix(vec3(0.78, 0.88, 1.08), vec3(1.08, 0.92, 0.70), seed.y);
    return tint * strength * (0.16 * gauss(d / 3.8) + 0.84 * core);
}

vec3 cloudVeil(vec3 sky, vec2 p, float phase, float heightY, float density,
               float day, float dusk, float night, vec2 moonPos) {
    vec2 q = vec2(p.x * 0.0024, p.y * 0.0062) + phase;
    float large = fun_fbm(q);
    float mist  = fun_fbm(q * 2.25 + large * 2.3);
    float d = (heightY - p.y) * 0.0044 + 0.50 - large - 0.32 * (mist - 0.5);
    float cov = density * (1.0 - smoothstep(-0.24, 0.10, d)) * smoothstep(0.0, 0.14, p.y / 420.0);
    vec3 cNight = vec3(0.022, 0.036, 0.068) + vec3(0.032, 0.044, 0.072) * mist;
    vec3 cDay   = vec3(0.62, 0.68, 0.76) + vec3(0.14, 0.14, 0.12) * mist;
    vec3 cDusk  = vec3(0.32, 0.15, 0.16) + vec3(0.36, 0.14, 0.07) * exp(-4.0 * abs(d));
    vec3 cloud = mix(cNight, cDay, day);
    cloud = mix(cloud, cDusk, dusk * 0.85);
    // Silver-ivory lunar rim scattering on clouds drifting past the crescent moon
    float nearMoon = gauss(length(p - moonPos) / 145.0) * night;
    cloud += vec3(0.26, 0.34, 0.50) * nearMoon * (0.45 + 0.55 * mist);
    return mix(sky, cloud, clamp(cov, 0.0, 0.72));
}

// ── Complete Living Alpine Valley (Sky, Moon, Peaks, Fog, Viaduct, Villages, Distant Train) ──
// Called both directly (above lake shoreline) AND vertically mirrored inside the alpine lake!
vec3 renderUpperValley(vec2 wp, float t, float scroll, float day, float dusk, float night,
                       float rainAmt, float lodBias, bool includeNearEffects) {
    float wy = clamp((wp.y - 78.0) / 480.0, 0.0, 1.0);

    // 1. Painterly Sky Gradient (Rich Midnight Sapphire -> Deep Twilight Violet/Rose -> Crisp Alpine Day)
    vec3 skyNightTop = vec3(0.004, 0.010, 0.032);
    vec3 skyNightBot = vec3(0.030, 0.062, 0.132);
    vec3 skyDuskTop  = vec3(0.022, 0.032, 0.095);
    vec3 skyDuskBot  = vec3(0.46, 0.175, 0.115);
    vec3 skyDayTop   = vec3(0.14, 0.30, 0.54);
    vec3 skyDayBot   = vec3(0.54, 0.65, 0.76);

    vec3 skyTop = mix(mix(skyNightTop, skyDayTop, day), skyDuskTop, dusk * 0.85);
    vec3 skyBot = mix(mix(skyNightBot, skyDayBot, day), skyDuskBot, dusk * 0.88);
    vec3 col = mix(skyTop, skyBot, pow(wy, 0.88));

    // Soft glowing twilight / moonlit horizon band
    col += mix(vec3(0.022, 0.045, 0.088), vec3(0.42, 0.15, 0.068), dusk)
         * gauss((wy - 0.80) * 3.6) * (0.36 + 0.64 * dusk);

    // 2. Pinpoint Twinkling Stars + Cohesive Painterly Crescent Moon (luminous at night & twilight, vanishes in bright day!)
    vec2 moonPos = vec2(842.0 + sin(t * 0.008) * 10.0, 224.0);
    float celestialVis = clamp(night + dusk * 0.72, 0.0, 1.0) * smoothstep(0.12, -0.06, u_SunElev);
    if (celestialVis > 0.02) {
        float starFade = (1.0 - smoothstep(0.42, 0.84, wy)) * clamp(night + dusk * 0.42, 0.0, 1.0) * (1.0 - rainAmt * 0.55);
        vec2 sp = wp + vec2(scroll * 2.5, 0.0);
        col += (starField(sp, 52.0, t) + starField(sp + 173.0, 88.0, t)) * starFade;

        vec2 mq = wp - moonPos;
        float md = length(mq);
        float moonVis = celestialVis * (1.0 - rainAmt * 0.24);
        // Luminous soft nocturnal corona (painterly glow, zero harshness)
        col += vec3(0.24, 0.34, 0.58) * (0.18 * gauss(md / 150.0) + 0.16 * gauss(md / 66.0)) * moonVis;
        col += vec3(0.48, 0.42, 0.32) * 0.18 * gauss(md / 46.0) * moonVis;

        float mR = 39.0;
        float diskM = cover(md - mR);
        if (diskM > 0.001) {
            float cutOff = mix(17.5, 25.0, 0.5 + 0.5 * sin(u_MoonPhase * TAU + 0.6));
            float cut = length(mq - vec2(cutOff, -cutOff * 0.72)) - (mR * 1.02);
            float crescent = cover(max(md - mR, -cut));
            float softWash = 0.91 + 0.09 * fun_noise2(mq * 0.075 + vec2(2.4, 1.3));
            vec3 earthshine = col * 0.58 + vec3(0.020, 0.030, 0.054) * softWash;
            vec3 crescentCol = mix(vec3(1.24, 1.12, 0.90), vec3(1.75, 1.58, 1.22),
                                   smoothstep(-6.0, 14.0, -cut)) * softWash;
            vec3 moonCol = mix(earthshine, crescentCol, crescent);
            col = mix(col, moonCol, diskM * moonVis);
        }
    }

    // 3. Drifting High Alpine Cloud Veils
    col = cloudVeil(col, wp + vec2(t * 4.5 + scroll * 8.0, 0.0), 11.4, 295.0,
                    0.56 + 0.20 * rainAmt, day, dusk, night, moonPos);

    // 4. BAND 0 — Towering Snow-Carved Alpine Peaks (v: 0.014 .. 0.326 of emissive.png)
    float uFar = wp.x / 3840.0 * 1.28 + scroll * 0.0085;
    float yFar = (wp.y - 178.0) / 315.0;
    vec4 farPeak = samplePanoBand(uFar, yFar, 0.014, 0.325, lodBias);
    if (farPeak.a > 0.001) {
        vec3 pk = farPeak.rgb;
        float snowness = smoothstep(0.14, 0.48, dot(pk, vec3(0.30, 0.45, 0.25)));
        // Cohesive time-of-day atmospheric relighting of the painted snow peaks!
        vec3 pkNight = pk * vec3(0.84, 0.94, 1.12);
        vec3 pkDusk  = mix(pk * vec3(1.15, 0.65, 0.58), vec3(0.95, 0.48, 0.30) * (0.45 + 0.85 * snowness), snowness * 0.72);
        vec3 pkDay   = mix(pk * vec3(1.35, 1.55, 1.80) + vec3(0.06, 0.10, 0.16),
                           vec3(0.86, 0.91, 0.97), snowness * 0.62);
        vec3 pkLit = mix(pkNight, pkDay, day);
        pkLit = mix(pkLit, pkDusk, dusk * 0.82);
        // Subtle atmospheric distance mist at the base of the peaks
        float baseHaze = smoothstep(0.55, 1.0, yFar);
        pkLit = mix(pkLit, skyBot * 0.88, baseHaze * (0.42 + 0.20 * rainAmt));
        col = mix(col, pkLit, farPeak.a);
    }

    // 5. Rolling Volumetric Valley Fog Bank drifting smoothly between far peaks & mid hills!
    if (wp.y > 320.0 && wp.y < 556.0) {
        vec2 fq = vec2((wp.x + scroll * 55.0) * 0.0022 + t * 0.016, (wp.y - 438.0) * 0.011);
        float f1 = fun_fbm(fq);
        float f2 = fun_fbm(fq * vec2(1.9, 2.8) - vec2(t * 0.022, 0.0));
        float fogBand = gauss((wp.y - 454.0) / 72.0) * smoothstep(0.28, 0.82, 0.66 * f1 + 0.34 * f2);
        vec3 fogCol = mix(vec3(0.085, 0.132, 0.208), vec3(0.68, 0.74, 0.80), day);
        fogCol = mix(fogCol, vec3(0.55, 0.28, 0.20), dusk * 0.78);
        col = mix(col, fogCol, fogBand * (0.46 + 0.24 * rainAmt));
    }

    // 6. BAND 1 — Mid Spruce Foothills, 8-Arch Stone Viaduct & Two Cosy Alpine Villages (v: 0.347 .. 0.657)
    float uMid = wp.x / 3840.0 * 1.44 + scroll * 0.032;
    float yMid = (wp.y - 318.0) / 236.0;
    vec4 midLayer = samplePanoBand(uMid, yMid, 0.347, 0.657, lodBias);
    if (midLayer.a > 0.001) {
        vec3 mRgb = midLayer.rgb;
        // Separate warm glowing chalet windows & viaduct parapet lanterns from cool moonlit foliage/stone!
        float warmGlow = clamp((mRgb.r - mRgb.b * 0.92) * 3.8, 0.0, 1.0);
        float twinkle = 0.88 + 0.12 * sin(t * 2.1 + floor(fract(uMid) * 420.0) * 13.7);

        vec3 mNight = mRgb * vec3(0.76, 0.88, 1.05);
        vec3 mDay   = mRgb * vec3(1.55, 1.85, 1.80) + vec3(0.025, 0.045, 0.055);
        vec3 mDusk  = mRgb * vec3(1.30, 0.85, 0.78);
        vec3 mLit = mix(mix(mNight, mDay, day), mDusk, dusk * 0.72);

        // HDR warm golden chalet & viaduct lantern glow at dusk & night (turns off cleanly in bright daylight!)
        float lampOn = smoothstep(0.20, -0.10, u_SunElev);
        mLit += vec3(1.65, 0.84, 0.26) * warmGlow * lampOn * twinkle * 1.48;
        col = mix(col, mLit, midLayer.a);
    }

    // 7. Distant Illuminated Night Express Train gliding smoothly across the 8-Arch Stone Viaduct!
    // Viaduct occupies uMid in [0.246 .. 0.384], deck sits at yMid ≈ 0.484 (screen y ≈ 429)!
    if (abs(wp.y - 427.0) < 22.0) {
        float um = fract(uMid);
        if (um > 0.244 && um < 0.386) {
            float trCycle = fract(t * 0.034 + 0.24);
            float headU = mix(0.232, 0.425, trCycle);
            float du = um - headU;
            // 6 glowing miniature sleeper carriages spanning du in [-0.064 .. 0.0]
            if (du < 0.010 && du > -0.068) {
                float trY = wp.y - 429.0;
                float bodyM = smoothstep(-5.8, -4.6, trY) * (1.0 - smoothstep(1.4, 2.4, trY))
                            * smoothstep(-0.062, -0.060, du) * (1.0 - smoothstep(-0.001, 0.001, du));
                col = mix(col, vec3(0.014, 0.018, 0.028), bodyM * 0.92);
                float carPos = fract(-du / 0.0098);
                float winRow = smoothstep(0.12, 0.22, carPos) * (1.0 - smoothstep(0.78, 0.88, carPos));
                float winCol = smoothstep(-3.8, -2.9, trY) * (1.0 - smoothstep(-0.5, 0.3, trY));
                float subWin = smoothstep(0.10, 0.32, sin(carPos * PI * 4.0));
                float nightBoost = 0.42 + 0.95 * clamp(night + dusk * 0.85, 0.0, 1.0);
                col += vec3(1.95, 1.12, 0.42) * bodyM * winRow * winCol * (0.48 + 0.52 * subWin) * nightBoost;
                // Warm locomotive headlamp + soft moonlit steam plume drifting gently above the carriages
                float lampD = length(vec2((du - 0.001) * 900.0, trY + 1.5));
                col += vec3(1.95, 1.42, 0.72) * gauss(lampD * 0.34) * nightBoost * 0.92;
                float steamPlume = smoothstep(-0.002, -0.014, du) * (1.0 - smoothstep(-0.022, -0.058, du))
                                 * gauss((trY + 8.5 + (-du) * 140.0) / (4.5 + (-du) * 95.0))
                                 * (0.45 + 0.55 * fun_noise2(vec2(um * 210.0 - t * 1.4, trY * 0.18)));
                col += mix(vec3(0.32, 0.42, 0.58), vec3(0.75, 0.72, 0.68), day) * steamPlume * 0.28;
            }
        }
    }

    if (includeNearEffects && wp.y > 495.0 && wp.y < 556.0) {
        // Delicate mist ribbon kissing the alpine lake shoreline
        float shoreMist = gauss((wp.y - 544.0) / 14.0)
                        * (0.45 + 0.55 * fun_noise2(vec2((wp.x + scroll * 90.0) * 0.010, wp.y * 0.04)));
        vec3 smCol = mix(vec3(0.06, 0.10, 0.17), vec3(0.58, 0.66, 0.74), day);
        col = mix(col, smCol, shoreMist * 0.34);
    }

    return col;
}

// ── Full Exterior Window Composition (Upper Valley + Shimmering Reflected Lake + Near Pines + Poles + Passing Signal) ──
vec3 renderWindowWorld(vec2 wp, float t, float scroll, float day, float dusk, float night,
                       float rainAmt, float sigAmt, float sigX, float sigActive, float lodBias) {
    float shoreY = 546.0;
    vec3 col;

    if (wp.y < shoreY) {
        col = renderUpperValley(wp, t, scroll, day, dusk, night, rainAmt, lodBias, true);
    } else {
        // ── Live Vertically-Reflected Shimmering Alpine Lake (y: 546 .. 704) ──
        float depthY = max(1.0, wp.y - shoreY);
        float persp = 1.0 / (0.14 + depthY / 160.0);
        float rx = wp.x + scroll * 145.0;
        float w1 = fun_noise2(vec2(rx * 0.012, depthY * 0.19 + t * 0.55)) - 0.5;
        float w2 = fun_noise2(vec2(rx * 0.036 - t * 0.45, depthY * 0.48 - t * 0.38)) - 0.5;
        float ripple = (w1 * 0.65 + w2 * 0.35) * smoothstep(0.0, 14.0, depthY);

        vec2 reflP = vec2(wp.x + ripple * (14.0 + depthY * 0.22),
                          shoreY - depthY * 1.18 + ripple * (18.0 + depthY * 0.25));
        vec3 refl = renderUpperValley(reflP, t, scroll, day, dusk, night, rainAmt, lodBias + 0.8, false);

        // Deep alpine lake water tint + Fresnel reflection blend
        vec3 waterDeep = mix(vec3(0.008, 0.018, 0.038), vec3(0.06, 0.14, 0.22), day);
        waterDeep = mix(waterDeep, vec3(0.08, 0.042, 0.055), dusk * 0.72);
        float fres = 0.56 + 0.28 * smoothstep(0.0, 140.0, depthY);
        col = mix(waterDeep, refl * vec3(0.84, 0.90, 1.02), fres);

        // Shimmering silver moonbeam glitter track directly beneath the crescent moon
        float moonTrack = gauss((wp.x - 842.0) / (46.0 + depthY * 0.65));
        float glint = pow(clamp(0.52 + 0.95 * (w1 * 0.55 + w2 * 0.45), 0.0, 1.0), 3.4);
        vec3 trackCol = mix(vec3(0.55, 0.72, 1.02), vec3(0.96, 0.46, 0.20), dusk);
        trackCol = mix(trackCol, vec3(0.76, 0.84, 0.94), day);
        col += trackCol * moonTrack * glint * (0.28 + 0.95 * night + 0.65 * dusk) * 0.75;

        // Soft misty transition right along the lake shoreline
        col *= 0.72 + 0.28 * smoothstep(0.0, 10.0, depthY);
    }

    // ── BAND 2: Detailed Near Trackside Spruce & Pine Treeline (v: 0.678 .. 0.985 of emissive.png) ──
    float uNear = wp.x / 3840.0 * 1.65 + scroll * 0.135;
    float yNear = (wp.y - 432.0) / 282.0;
    vec4 nearPine = samplePanoBand(uNear, yNear, 0.678, 0.985, lodBias * 0.5);
    if (nearPine.a > 0.001) {
        vec3 pNight = nearPine.rgb * vec3(0.68, 0.80, 0.96);
        vec3 pDay   = nearPine.rgb * vec3(1.50, 1.85, 1.65) + vec3(0.016, 0.032, 0.028);
        vec3 pDusk  = nearPine.rgb * vec3(1.18, 0.72, 0.64);
        vec3 pLit = mix(mix(pNight, pDay, day), pDusk, dusk * 0.68);

        // Passing trackside railway station lantern dynamically illuminates the pine needles underneath it!
        float sigNear = gauss((wp.x - sigX) / 195.0) * sigActive * sigAmt;
        float topEdge = smoothstep(0.82, 0.18, yNear);
        pLit += vec3(0.42, 0.20, 0.055) * sigNear * (0.35 + 0.85 * topEdge);
        col = mix(col, pLit, nearPine.a);
    }

    // ── Subtle Cold-Night Drifting Snow/Frost Motes or Trackside Embers Outside the Glass ──
    if (night > 0.12 || rainAmt > 0.25) {
        vec2 ep = vec2(wp.x + scroll * 420.0, wp.y - t * 24.0);
        vec2 eid = floor(ep / 118.0);
        vec2 eh = fun_hash22(eid + vec2(31.7, 19.4));
        vec2 eq = (fract(ep / 118.0) - 0.5) * 118.0 + 36.0 * vec2(sin(t * 1.4 + eh.x * 18.0), cos(t * 1.8 + eh.y * 18.0));
        float spark = (1.0 - smoothstep(1.2, 3.2, length(eq))) * smoothstep(0.86, 0.98, eh.x)
                    * smoothstep(180.0, 260.0, wp.y) * smoothstep(695.0, 560.0, wp.y);
        float pulse = 0.5 + 0.5 * sin(t * 3.4 + eh.y * 27.0);
        col += vec3(1.45, 0.78, 0.24) * spark * pulse * night * 0.75;
    }

    // ── Fast Foreground Trackside Catenary Poles & True Downward-Sagging Wires (0.58 * scroll) ──
    float poleSpan = 1040.0;
    float wxPole = wp.x + scroll * 680.0;
    float uSpan = fract(wxPole / poleSpan);
    float poleDist = min(uSpan, 1.0 - uSpan) * poleSpan;
    float poleBody = max(poleDist - 4.8, 224.0 - wp.y);
    float crossArm = fun_sd_rounded_box(vec2(poleDist, wp.y - 266.0), vec2(38.0, 3.8), 1.5);
    float insulator = length(vec2(abs(poleDist - 26.0), wp.y - 258.0)) - 3.6;
    float poleM = cover(min(min(poleBody, crossArm), insulator));

    float catenary = 4.0 * uSpan * (1.0 - uSpan);
    float wireY1 = 264.0 + 44.0 * catenary;
    float wireY2 = 296.0 + 36.0 * catenary;
    float wireM = max(cover(abs(wp.y - wireY1) - 1.0), cover(abs(wp.y - wireY2) - 0.85));

    vec3 ironPole = vec3(0.008, 0.010, 0.016)
                  + vec3(0.14, 0.068, 0.022) * gauss((wp.x - sigX) / 170.0) * sigActive * sigAmt;
    col = mix(col, ironPole, max(poleM * 0.92, wireM * 0.42));

    // ── Periodic Passing Wayside Station Lamp Post & Emerald Railway Signal Aspect ──
    float sigGlow = sigAmt * sigActive * (0.42 + 0.80 * (1.0 - day) + 0.38 * dusk);
    if (sigActive > 0.002) {
        float postX = sigX + 34.0;
        float headY = 398.0;
        float postD = max(abs(wp.x - postX) - 5.2, (headY - 22.0) - wp.y);
        float armD  = sdSegment(wp, vec2(postX, headY - 16.0), vec2(sigX, headY - 11.0)) - 3.2;
        float hoodD = fun_sd_rounded_box(wp - vec2(sigX, headY - 8.0), vec2(19.0, 6.2), 3.0);
        float sigBoxD = fun_sd_rounded_box(wp - vec2(postX + 10.0, headY + 62.0), vec2(8.5, 16.0), 3.0);
        float ironM = cover(min(min(postD, armD), min(hoodD, sigBoxD)));

        vec3 castIron = vec3(0.010, 0.010, 0.014) + vec3(0.16, 0.08, 0.024) * sigGlow * gauss((wp.y - headY) / 85.0);
        col = mix(col, castIron, ironM * 0.96);

        // Glowing warm sodium-amber station lantern globe + soft downward volumetric misty cone
        vec2 lq = wp - vec2(sigX, headY + 4.0);
        float globe = cover(length(lq * vec2(1.05, 0.86)) - 10.5);
        vec3 amberSig = vec3(1.75, 0.86, 0.26);
        col = mix(col, amberSig * (1.15 + 0.75 * sigGlow), globe);

        float below = max(0.0, wp.y - (headY + 2.0));
        float coneHalf = 16.0 + below * 0.56;
        float cone = exp(-pow(lq.x / coneHalf, 2.0)) * exp(-below * 0.0046) * smoothstep(-4.0, 24.0, below);
        col += amberSig * sigGlow * (0.28 * cone + 0.26 * gauss(length(lq) / 56.0) + 0.09 * gauss(length(lq) / 175.0));

        // Subtle emerald-green railway clear-track signal aspect lens on the lower mast
        vec2 gq = wp - vec2(postX + 10.0, headY + 56.0);
        float gLens = cover(length(gq) - 4.2);
        vec3 emerald = vec3(0.18, 1.38, 0.62);
        col = mix(col, emerald * (0.85 + 0.65 * sigGlow), gLens);
        col += emerald * sigGlow * 0.14 * gauss(length(gq) / 26.0);
    }

    return col;
}

// ── Window Glass Shader: Multi-Layer Rain Refraction, Wipeable Mist & Interior Lamp Reflection ──
vec3 renderGlassPane(vec2 p, float t, float scroll, float speed, float rainAmt,
                     float day, float dusk, float night, float warmth,
                     float sigAmt, float sigX, float sigActive) {
    float slant = 0.26 + 0.46 * speed;
    vec4 riv = trainRivulet(p, t, speed, 82.0, slant, rainAmt)
             + trainRivulet(p + vec2(179.0, 64.0), t * 0.80, speed, 48.0, slant, rainAmt) * 0.85;
    vec4 spr = (trainSpray(p, 24.0, slant, rainAmt) + trainSpray(p + vec2(143.0, 91.0), 13.0, slant, rainAmt) * 0.62)
             * (1.0 - min(1.0, riv.z + riv.w));
    vec4 rain = riv + spr;
    float wet = clamp(rain.z, 0.0, 1.0);

    // Subtle cool window-edge condensation that users can wipe clear by dragging with the mouse!
    float edgeCool = smoothstep(230.0, 20.0, min(min(p.x - 192.0, 1348.0 - p.x), min(p.y - 82.0, 698.0 - p.y)));
    vec2 touchPx = vec2(u_TouchUV.x, 1.0 - u_TouchUV.y) * SIZE;
    float wipe = u_TouchEnergy * exp(-dot(p - touchPx, p - touchPx) / 14000.0);
    float mistNoise = 0.62 + 0.38 * fun_noise2(p * 0.015);
    float mist = clamp((0.06 + 0.34 * rainAmt) * (0.45 + 0.55 * edgeCool) * mistNoise
                       * (1.0 - min(1.0, wet + rain.w * 0.86)) * (1.0 - wipe * 0.94), 0.0, 0.55);

    vec2 refrP = p + u_Parallax * vec2(12.0, 6.0) + rain.xy * 78.0;
    vec3 outside = renderWindowWorld(refrP, t, scroll, day, dusk, night, rainAmt,
                                     sigAmt, sigX, sigActive, mist * 2.4);

    // Subtle frosty condensation tint + optical wet-droplet rim highlights (cool moon + warm lamp + passing signal!)
    vec3 mistTint = mix(vec3(0.016, 0.028, 0.052), vec3(0.28, 0.34, 0.42), day);
    mistTint = mix(mistTint, vec3(0.22, 0.12, 0.09), dusk * 0.65);
    outside = mix(outside, mistTint, mist * 0.46);

    outside *= 1.0 + wet * (0.26 + 0.95 * rain.y) + rain.w * 0.07;
    outside += vec3(0.52, 0.74, 1.08) * wet * smoothstep(0.38, 0.76, dot(rain.xy, vec2(-0.42, 0.90)))
             * (0.42 + 0.40 * day + 0.38 * night);
    outside += vec3(1.26, 0.66, 0.24) * wet * max(0.0, -rain.x)
             * (0.42 * warmth * gauss((p.x - 420.0) / 380.0)
              + 0.74 * sigAmt * sigActive * gauss((p.x - sigX) / 280.0));

    // Delicate interior ghost reflection of the glowing amber lamp dome in the dark night glass
    float reflAmt = (0.045 + 0.095 * night) * (1.0 - mist * 0.55);
    vec2 lampRefl = (p - vec2(465.0, 392.0)) * vec2(0.75, 1.22);
    outside += vec3(1.05, 0.54, 0.18) * warmth * gauss(length(lampRefl) / 140.0) * reflAmt;

    // Subtle recessed window-frame ambient occlusion along the inner wood edges
    float innerEdge = min(min(p.x - 192.0, 1348.0 - p.x), min(p.y - 82.0, 698.0 - p.y));
    outside *= 0.66 + 0.34 * smoothstep(0.0, 26.0, innerEdge);

    return outside;
}

// ── Live Animated Foreground Props (Zero Static Feeling!) ────────────────────

// 1. Live Swinging Beaded Brass Pull-Chain & Acorn Drop hanging below the Art-Deco lamp shade
vec3 drawLampPullChain(vec3 col, vec2 p, float t, float speed, float warmth, float day, float sweep) {
    vec2 anchor = vec2(486.0, 444.0);
    if (abs(p.x - anchor.x) > 54.0 || p.y < anchor.y - 4.0 || p.y > anchor.y + 188.0) return col;

    // Physical damped pendulum driven by carriage roll + subtle rail clack
    float swing = (0.055 + 0.045 * speed) * sin(t * 1.48)
                + 0.022 * sin(t * 3.12 + 0.8) * (0.4 + speed);
    float lenChain = 152.0;

    // Project pixel onto swung chain axis
    vec2 dir = vec2(sin(swing), cos(swing));
    vec2 nrm = vec2(dir.y, -dir.x);
    vec2 q = p - anchor;
    float along = dot(q, dir);
    float perp  = dot(q, nrm);

    if (along >= 0.0 && along <= lenChain + 24.0 && abs(perp) < 16.0) {
        // Fine central brass cord wire
        float cordM = cover(abs(perp) - 1.1) * step(along, lenChain);
        col = mix(col, vec3(0.18, 0.10, 0.036) * (0.55 + warmth * 0.75), cordM * 0.85);

        // 24 individually shaded 3D spherical brass beads along the swinging pull-chain!
        float pitch = 6.2;
        float bIdx = floor(along / pitch);
        if (bIdx >= 0.0 && bIdx < 24.0) {
            vec2 bc = vec2(perp, along - (bIdx + 0.5) * pitch);
            float br = length(bc);
            float beadM = cover(br - 2.45);
            if (beadM > 0.001) {
                float hl = gauss(length(bc - vec2(-0.7, -0.7)) / 1.4);
                vec3 brass = vec3(0.32, 0.18, 0.06) * (0.5 + 0.65 * warmth + 0.35 * day + 0.45 * sweep)
                           + vec3(1.15, 0.78, 0.34) * hl * (0.45 + 0.65 * warmth);
                col = mix(col, brass, beadM);
            }
        }

        // Turned brass teardrop acorn weight at the tip of the chain
        vec2 ac = vec2(perp, along - (lenChain + 10.0));
        float acR = mix(3.2, 7.6, smoothstep(-10.0, 4.0, ac.y)) * (1.0 - 0.55 * smoothstep(4.0, 12.0, ac.y));
        float acD = max(abs(ac.x) - acR, max(-10.0 - ac.y, ac.y - 12.0));
        float acM = cover(acD);
        if (acM > 0.001) {
            float nx = clamp(ac.x / max(acR, 1.0), -1.0, 1.0);
            float spec = pow(max(0.0, 1.0 - abs(nx + 0.35) * 1.9), 3.0);
            vec3 acorn = vec3(0.30, 0.17, 0.055) * (0.55 + 0.65 * warmth + 0.35 * day + 0.5 * sweep) * (0.55 + 0.55 * sqrt(max(0.0, 1.0 - nx * nx)))
                       + vec3(1.22, 0.84, 0.38) * spec * (0.45 + 0.65 * warmth);
            col = mix(col, acorn, acM);
        }
    }
    return col;
}

// 2. Live Concentric Rail-Vibration Ripples & Rising Curling Steam above the Bone-China Teacup (764, 780)
vec3 drawTeaLife(vec3 col, vec2 p, float t, float speed, float clack, float warmth, float day, float sweep) {
    // Smooth, continuous concentric ripples gliding softly across the dark tea/coffee surface
    vec2 tq = (p - vec2(764.0, 783.0)) / vec2(74.0, 10.0);
    float tr = length(tq);
    if (tr < 1.0) {
        float phase = tr * 18.0 - t * (2.4 + 1.8 * speed);
        float crest = pow(0.5 + 0.5 * sin(phase), 3.0);
        float env = (1.0 - tr * tr) * smoothstep(0.04, 0.30, tr);
        float amp = 0.55 + 0.45 * clack;
        col += vec3(0.88, 0.56, 0.24) * crest * env * amp * (0.065 + 0.095 * warmth + 0.07 * sweep);
    }

    // 3 soft translucent wisps of warm steam curling up from the hot tea
    vec2 s = vec2(p.x - 764.0, 774.0 - p.y);
    if (s.y > 0.0 && s.y < 230.0 && abs(s.x) < 125.0) {
        float y = s.y;
        float drift = fun_noise2(vec2(s.x * 0.017 - t * 0.10, y * 0.012 - t * 0.52));
        for (int i = 0; i < 3; ++i) {
            float k = float(i) - 1.0;
            float x = s.x + 28.0 * k + (sin(y * 0.044 - t * 1.48 + k * 2.8) + drift * 2.0 - 1.0) * (4.5 + y * 0.11);
            float wisp = exp(-abs(x) / (4.2 + 0.072 * y))
                       * smoothstep(0.0, 18.0, y) * (1.0 - smoothstep(18.0, 224.0, y))
                       * (0.32 + 0.68 * drift);
            vec3 steamTint = mix(vec3(0.68, 0.72, 0.80), vec3(1.06, 0.78, 0.52), clamp(warmth * 0.75, 0.0, 1.0));
            steamTint += vec3(0.34, 0.18, 0.06) * sweep + vec3(0.18, 0.20, 0.24) * day;
            col += steamTint * wisp * 0.11;
        }
    }
    return col;
}

// 3. Live Sloshing Water Meniscus & Animated Golden Table Caustic in the Cut-Crystal Tumbler (1398, 760..884)
vec3 drawCrystalWater(vec3 col, vec2 p, float t, float speed, float clack, float warmth, float day, float sweep) {
    vec2 q = p - vec2(1398.0, 822.0);
    // Dancing warm refracted golden caustic pool on the varnished mahogany table to the right of the glass
    vec2 cq = p - vec2(1446.0, 886.0);
    if (abs(cq.x) < 95.0 && abs(cq.y) < 34.0) {
        float shimmer = 0.76 + 0.24 * sin(cq.x * 0.14 + t * 4.4) * (0.45 + 0.55 * clack);
        float pool = gauss(length(cq * vec2(0.022, 0.072)));
        col += vec3(0.42, 0.22, 0.07) * pool * shimmer * (0.48 * warmth + 0.75 * sweep + 0.18 * day);
    }

    if (abs(q.x) > 52.0 || abs(q.y) > 70.0) return col;

    // Tapered crystal interior volume with true 3D perspective curved meniscus ellipse!
    float ty = clamp((p.y - 760.0) / 124.0, 0.0, 1.0);
    float halfW = mix(42.5, 36.2, ty);
    float inGlass = cover(abs(q.x) - halfW) * smoothstep(762.0, 768.0, p.y) * (1.0 - smoothstep(866.0, 874.0, p.y));
    if (inGlass > 0.001) {
        float nx = clamp(q.x / max(halfW, 1.0), -1.0, 1.0);
        float ellArc = sqrt(max(0.0, 1.0 - nx * nx));
        // Live sloshing water plane tilting gently with carriage roll + rail-joint micro-ripple
        float tilt = 3.8 * sin(t * 1.12) * nx;
        float wave = 1.6 * sin(q.x * 0.26 + t * (5.0 + 3.2 * speed)) * (0.30 + 0.70 * clack);
        float surfCenter = 805.0 + tilt + wave;
        float surfFront = surfCenter + 6.4 * ellArc;
        float surfBack  = surfCenter - 5.2 * ellArc;

        float inBody = smoothstep(surfBack - 1.5, surfBack + 2.0, p.y);
        float onTopDisk = smoothstep(surfBack - 1.2, surfBack + 1.5, p.y) * (1.0 - smoothstep(surfFront - 1.2, surfFront + 1.5, p.y));
        float frontRim = gauss((p.y - surfFront) / 1.45) * (0.65 + 0.35 * ellArc);
        float backRim  = gauss((p.y - surfBack) / 1.35) * 0.45;

        // Subtle cool-amber liquid refraction + crisp thin 3D elliptical meniscus gleam
        col = mix(col, col * vec3(0.84, 0.90, 0.98) + vec3(0.022, 0.030, 0.044) * (0.45 + 0.55 * day), inGlass * inBody * 0.36);
        vec3 menCol = mix(vec3(0.64, 0.80, 1.05), vec3(1.18, 0.84, 0.46), clamp(warmth * 0.62 + sweep * 0.5, 0.0, 1.0));
        col += menCol * onTopDisk * inGlass * (0.09 + 0.10 * warmth + 0.10 * sweep);
        col += menCol * (frontRim * 0.58 + backRim * 0.32) * inGlass * (0.36 + 0.42 * warmth + 0.34 * clack + 0.42 * sweep);
    }
    return col;
}

// 4. Live Oscillating Blued-Steel & Vermilion Magnetic Needle inside the Brass Pocket Compass (1586, 903)
vec3 drawCompassNeedle(vec3 col, vec2 p, float t, float speed, float warmth, float day, float sweep) {
    vec2 ctr = vec2(1586.0, 903.0);
    // Perspective-foreshortened circular dial plane (ry / rx = 0.70)
    vec2 q = vec2(p.x - ctr.x, (p.y - ctr.y) / 0.70);
    float r = length(q);
    if (r > 36.0) return col;

    // Gentle magnetic drift + micro-oscillation as the sleeper winds through alpine curves
    float heading = -0.52 + 0.26 * sin(t * 0.24) + 0.09 * sin(t * 0.73 + 1.1) * (0.4 + speed)
                  + 0.03 * sin(t * 2.4);
    vec2 dir = vec2(sin(heading), -cos(heading));
    vec2 perp = vec2(dir.y, -dir.x);

    // Subtle cast shadow onto cream compass rose
    vec2 qs = q - vec2(1.8, 2.2);
    float alongS = dot(qs, dir);
    float sideS  = abs(dot(qs, perp));
    float widthS = 3.8 * max(0.0, 1.0 - abs(alongS) / 26.0);
    float shM = cover(sideS - widthS) * step(abs(alongS), 26.0);
    col *= 1.0 - 0.34 * shM;

    float along = dot(q, dir);
    float side  = abs(dot(q, perp));
    float width = 3.8 * max(0.0, 1.0 - abs(along) / 26.0);
    float needleM = cover(side - width) * step(abs(along), 26.0);
    if (needleM > 0.001) {
        vec3 northRed = vec3(0.66, 0.09, 0.07) * (0.55 + 0.55 * warmth + 0.45 * day + 0.55 * sweep);
        vec3 southBlue = vec3(0.06, 0.09, 0.16) * (0.55 + 0.55 * warmth + 0.45 * day + 0.55 * sweep);
        col = mix(col, along > 0.0 ? northRed : southBlue, needleM);
    }

    // Turned brass center pin + convex curved compass glass specular glint
    col = mix(col, vec3(0.68, 0.46, 0.18) * (0.55 + 0.65 * warmth + 0.4 * day), cover(r - 3.4));
    float glass = gauss((q.x * 0.65 + q.y * 0.75 + 13.0) / 8.5) * smoothstep(34.0, 12.0, r);
    col += vec3(0.32, 0.28, 0.24) * glass * (0.14 + 0.20 * warmth + 0.25 * sweep + 0.18 * day);
    return col;
}

// 5. Live Master Railway Bulkhead Chronometer Hands (1636, 354) + 6-o'clock Small-Seconds Hand (1636, 404)
float clockHand(vec2 p, float phase, float extent, float back, float w0, float w1) {
    vec2 d = vec2(sin(phase * TAU), -cos(phase * TAU));
    float proj = clamp(dot(p, d), -back, extent);
    float f = clamp((proj + back) / max(extent + back, 1e-4), 0.0, 1.0);
    return length(p - d * proj) - mix(w0, w1, f);
}

vec3 drawChronometerHands(vec3 col, vec2 p, vec2 lightDir2D, float warmth, float day, float sweep) {
    vec2 ctr = vec2(1636.0, 354.0);
    vec2 q = p - ctr;
    float r = length(q);
    if (r > 106.0) return col;

    float sec = u_Clock.z;
    float minute = u_Clock.y + sec / 60.0;
    float hour = mod(u_Clock.x, 12.0) + minute / 60.0;

    // 6-o'clock recessed small-seconds sub-dial hand (1636, 404)
    vec2 sq = p - vec2(1636.0, 404.0);
    if (length(sq) < 25.0) {
        float sSh = clockHand(sq - lightDir2D * 1.8, sec / 60.0, 19.5, 5.5, 1.0, 0.65);
        col *= 1.0 - 0.28 * (1.0 - smoothstep(-0.6, 2.2, sSh));
        float sM = cover(clockHand(sq, sec / 60.0, 19.5, 5.5, 0.95, 0.55));
        vec3 railRed = vec3(0.58, 0.065, 0.042) * (0.58 + 0.55 * warmth + 0.45 * day + 0.60 * sweep);
        col = mix(col, railRed, sM);
        col = mix(col, vec3(0.48, 0.30, 0.11) * (0.6 + 0.5 * warmth + 0.4 * day), cover(length(sq) - 2.3));
    }

    // Main Breguet/spade blued-steel Hour & Minute hands + dynamic directional shadows!
    vec2 shOff = lightDir2D * 3.4;
    float hSh = min(clockHand(q - shOff, hour / 12.0, 54.0, 14.0, 4.4, 1.9),
                    clockHand(q - shOff, minute / 60.0, 82.0, 18.0, 3.1, 1.3));
    col *= 1.0 - 0.30 * (1.0 - smoothstep(-0.8, 3.2, hSh));

    float hM = cover(clockHand(q, hour / 12.0, 54.0, 14.0, 4.1, 1.7));
    float mM = cover(clockHand(q, minute / 60.0, 82.0, 18.0, 2.8, 1.1));
    // Classic Breguet circular hollow eyelet near tip of hour hand
    vec2 hDir = vec2(sin(hour / 12.0 * TAU), -cos(hour / 12.0 * TAU));
    float breguetRing = cover(abs(length(q - hDir * 39.0) - 4.4) - 1.35);

    vec3 bluedSteel = vec3(0.020, 0.026, 0.044) + vec3(0.07, 0.09, 0.14) * (0.35 + 0.55 * sweep + 0.35 * day);
    col = mix(col, bluedSteel, max(max(hM, mM), breguetRing));

    // Turned brass center boss + subtle convex curved chronometer crystal reflection reacting to passing station light!
    col = mix(col, vec3(0.04, 0.025, 0.018), cover(r - 6.2));
    col = mix(col, vec3(0.76, 0.48, 0.18) * (0.65 + 0.55 * warmth + 0.45 * sweep + 0.35 * day), cover(r - 3.6));
    float crystalSweep = gauss((q.x * 0.68 + q.y * 0.73 + 38.0 - sweep * 52.0) / 20.0) * smoothstep(104.0, 48.0, r);
    col += vec3(0.36, 0.28, 0.20) * crystalSweep * (0.06 + 0.26 * sweep + 0.08 * day);
    return col;
}

void main() {
    float t = u_Time;
    float speed  = 0.18 + 1.32 * u_Param0.x;
    float warmth = 0.25 + 1.15 * u_Param0.y;
    float rainP  = u_Param0.z;
    float sigAmt = u_Param0.w;

    float day   = 1.0 - u_NightDepth;
    float dusk  = exp(-pow((u_SunElev - 0.02) / 0.22, 2.0));
    float night = clamp(u_NightDepth - dusk * 0.35, 0.0, 1.0);

    float liveRain = (u_Weather.w > 0.5) ? clamp(u_Precip * 0.85, 0.0, 0.85) : 0.0;
    float rainAmt  = clamp(max(rainP, liveRain), 0.0, 1.0);

    // Organic train suspension sway + C1-smooth twin-axle rail-joint rhythm (zero sudden frame jumps!)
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
    // Gentle swaying velvet drapery hem & hanging gold tassel (left margin, below tieback y=468)
    if (p.x < 236.0 && p.y > 466.0 && p.y < 752.0) {
        float cMask = smoothstep(466.0, 520.0, p.y) * smoothstep(236.0, 195.0, p.x);
        float cWave = (sin(t * 1.25 + p.y * 0.014) * 2.2 + clack * 0.8) * cMask;
        uv.x += cWave / SIZE.x;
    }
    // Gentle trembling botanical leaves on far-right bronze vase (x > 1765, y: 295..654)
    if (p.x > 1765.0 && p.y > 295.0 && p.y < 654.0) {
        float lDepth = textureLod(u_PlateDepth, uv, 0.0).r;
        float leafM = smoothstep(0.64, 0.70, lDepth) * (1.0 - smoothstep(0.75, 0.82, lDepth));
        float lSway = (sin(t * 1.65 + p.y * 0.022) * 1.8 + sin(t * 3.8 + p.x * 0.03) * 0.8 * clack) * leafM;
        uv += vec2(lSway, lSway * 0.45) / SIZE;
    }
    p = uv * SIZE;

    vec3 mat  = textureLod(u_PlateDepth, uv, 0.0).rgb;
    vec3 base = textureLod(u_PlateAlbedo, uv, 0.0).rgb;
    vec3 n    = normalize(textureLod(u_PlateNormal, uv, 0.0).rgb * 2.0 - 1.0);

    // Periodic passing wayside station/signal lamp post gliding RIGHT -> LEFT
    float sigPeriod = 15.5 / max(0.55 + 0.75 * u_Param0.x, 0.45);
    float sigPhase  = fract((t + 2.8) / sigPeriod);
    float sigX      = mix(1540.0, -40.0, clamp(sigPhase / 0.36, 0.0, 1.0));
    float sigActive = smoothstep(0.0, 0.04, sigPhase) * (1.0 - smoothstep(0.32, 0.37, sigPhase));
    float sigPower  = sigAmt * sigActive * (0.45 + 0.80 * (1.0 - day) + 0.38 * dusk);

    // ── 3D Normal-Mapped Cabin Lighting (Art-Deco Lamp + Sky Window Fill + Passing Station Sweep!) ──
    // 1. Breathing warm incandescent lamp at (398, 444)
    vec2 qLamp = p - vec2(398.0, 444.0);
    float bulb = 1.0 + 0.032 * sin(t * 1.34) + 0.018 * sin(t * 2.71);
    vec3 lLamp = normalize(vec3(-qLamp, 220.0));
    float diffLamp = max(0.0, dot(n, lLamp));
    float specLamp = pow(max(0.0, dot(n, normalize(lLamp + vec3(0.0, 0.0, 1.0)))), 36.0) * (1.0 - mat.g);
    float falloff  = 1.0 / (1.0 + dot(qLamp, qLamp) / 345000.0);
    // Keep the sculpted honey-amber dome glass rich & jewel-like (prevent over-blowing upper shade ribs!)
    float onUpperDome = (1.0 - smoothstep(140.0, 185.0, abs(p.x - 398.0))) * smoothstep(436.0, 396.0, p.y) * smoothstep(278.0, 315.0, p.y);
    float domeProtect = mix(1.0, 0.62, onUpperDome);
    vec3 warmCol   = vec3(1.00, 0.60, 0.26) * bulb * warmth * (0.52 + 0.52 * u_NightDepth + 0.18 * dusk);

    // 2. Ambient sky & window bounce light reacting to Time of Day
    vec2 qWin = p - vec2(770.0, 395.0);
    vec3 lWin = normalize(vec3(-qWin, 420.0));
    float diffWin = max(0.0, dot(n, lWin));
    vec3 ambNight = vec3(0.20, 0.25, 0.40);
    vec3 ambDay   = vec3(0.66, 0.71, 0.78);
    vec3 ambDusk  = vec3(0.46, 0.28, 0.24);
    vec3 ambient  = mix(mix(ambNight, ambDay, day), ambDusk, dusk * 0.72);
    vec3 winFill  = mix(vec3(0.13, 0.21, 0.37), vec3(0.50, 0.55, 0.62), day);
    winFill       = mix(winFill, vec3(0.52, 0.24, 0.13), dusk * 0.78);

    // 3. Sweeping angled beam + soft window-mullion bars cast by the passing outside station lantern!
    float sweepCenter = 1650.0 - (sigX - 200.0) * 1.15;
    float sweepMask = gauss((p.x - sweepCenter + (p.y - 460.0) * 0.24) / 340.0) * sigPower;
    float transomShadow = 1.0 - 0.28 * gauss((p.y - 245.0 - (p.x - 1360.0) * 0.14) / 28.0) * step(1355.0, p.x);
    vec3 lSweep = normalize(vec3(sigX - p.x, 380.0 - p.y, 260.0));
    float diffSweep = max(0.0, dot(n, lSweep));
    float specSweep = pow(max(0.0, dot(n, normalize(lSweep + vec3(0.0, 0.0, 1.0)))), 30.0) * (1.0 - mat.g);
    vec3 sweepAmber = vec3(1.15, 0.56, 0.16) * sweepMask * transomShadow;

    vec3 col = base * (ambient + winFill * diffWin * 0.44
                     + warmCol * falloff * domeProtect * (0.72 + diffLamp * 1.14)
                     + sweepAmber * (0.42 + diffSweep * 1.25))
             + warmCol * falloff * domeProtect * specLamp * 0.42
             + sweepAmber * specSweep * 0.55;

    // ── Live Bulkhead Chronometer Hands (before window glass & foreground props) ──
    if (u_BuiltinClock > 0.5) {
        vec2 lightDir2D = normalize(mix(vec2(1.0, 0.35), vec2(p.x - sigX, p.y - 380.0) * 0.002, clamp(sweepMask * 0.85, 0.0, 1.0)));
        col = drawChronometerHands(col, p, lightDir2D, warmth, day, sweepMask);
    }

    // ── Composite Living Scrolling Exterior World through Window Glass (mat.b) ──
    float scroll = t * speed;
    if (mat.b > 0.001) {
        vec3 glassCol = renderGlassPane(p, t, scroll, u_Param0.x, rainAmt,
                                        day, dusk, night, warmth, sigAmt, sigX, sigActive);
        col = mix(col, glassCol, mat.b);
    }

    // ── Glowing Art-Deco Lamp Underside Aperture, Soft Dome Glow & Reading Cone ──
    vec2 apQ = p - vec2(398.0, 436.0);
    float aperture = 1.0 - smoothstep(0.88, 1.0, length(apQ / vec2(169.0, 21.0)));
    float domeHalo = exp(-length((p - vec2(398.0, 432.0)) * vec2(0.56, 1.05)) * 0.014);
    float readingCone = exp(-abs(apQ.x) / (155.0 + max(0.0, apQ.y) * 0.62))
                      * smoothstep(-6.0, 115.0, apQ.y) * (1.0 - smoothstep(260.0, 560.0, apQ.y));
    col += warmCol * (aperture * 1.75 + domeHalo * 0.22 * smoothstep(-32.0, 22.0, apQ.y)
                    + vec3(1.0, 0.50, 0.14) * readingCone * 0.10);

    // ── Live Animated Foreground Cabin Props ──
    col = drawLampPullChain(col, p, t, u_Param0.x, warmth, day, sweepMask);
    col = drawTeaLife(col, p, t, u_Param0.x, clack, warmth, day, sweepMask);
    col = drawCrystalWater(col, p, t, u_Param0.x, clack, warmth, day, sweepMask);
    col = drawCompassNeedle(col, p, t, u_Param0.x, warmth, day, sweepMask);

    // ── Delicate Floating Dust Motes Drifting Lazily in the Warm Table Lamp Cone ──
    if (warmth > 0.18) {
        vec2 dp = p - vec2(398.0, 620.0);
        if (abs(dp.x) < 280.0 && abs(dp.y) < 220.0) {
            vec2 mg = (dp + vec2(sin(t * 0.25) * 28.0, -t * 7.5)) / 52.0;
            vec2 mid = floor(mg);
            vec2 mh = fun_hash22(mid + vec2(61.3, 19.7));
            vec2 mq = (fract(mg) - 0.5) * 52.0 + 16.0 * vec2(sin(t * 0.55 + mh.x * 20.0), cos(t * 0.48 + mh.y * 20.0));
            float mote = (1.0 - smoothstep(0.6, 2.2, length(mq))) * smoothstep(0.45, 0.94, mh.x);
            float inCone = gauss(dp.x / 190.0) * gauss(dp.y / 160.0);
            col += vec3(1.25, 0.78, 0.34) * mote * inCone * warmth * 0.40;
        }
    }

    FragColor = vec4(max(col, vec3(0.0)), 1.0);
}
