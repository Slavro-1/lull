// Two registered woodblocks with a moving veil of valley fog between them.
// All coordinates below are in the print's 1920 x 1080 top-down design space.
float flurry(vec2 p, float cell, float speed, float radius, float blur, float seed) {
    float t = u_Time;
    vec2 q = (p - vec2(.16, 1.) * speed * t) / cell + seed;
    q.x += .44 * sin(.29 * t + .0026 * p.y + seed);
    float lane = fun_hash12(vec2(floor(q.x), seed));
    q.y += 43. * lane - t * speed * (.32 * lane - .16) / cell;
    vec2 id = floor(q);
    vec2 h = fun_hash22(id);
    float roll = t * (.6 + .45 * h.y) + 39. * h.x;
    vec2 d = fract(q) - .5 - .55 * (h - .5)
           - vec2(.114 * sin(roll), .06 * cos(roll));
    float r = radius * (.54 + .6 * lane + .22 * cos(roll));
    float aa = max(blur, .48 * fwidth(p.y));
    float coverage = 1. - smoothstep(r - aa, r + aa, length(d) * cell);
    float density = smoothstep(h.y, h.y + .13, 1.13 * u_Param0.x);
    return coverage * density * (.58 + .42 * h.x);
}

void main() {
    vec2 size = vec2(1920., 1080.);
    vec2 p = (v_UV - .5) * u_Resolution * vec2(1., -1.)
           * min(1920. / u_Resolution.x, 1080. / u_Resolution.y);
    vec2 drift = vec2(sin(.043 * u_Time), cos(.033 * u_Time)) + 1.9 * u_Parallax;
    vec2 uv = .5 + .981 * p / size;
    uv.x += .18 * max(0., 1.-1.3*u_Resolution.x/u_Resolution.y);
    vec2 valley = uv + 1.35 * drift / size;
    vec2 near = uv + vec2(5.4, 3.4) * drift / size;
    vec3 sky = texture(u_PlateAlbedo, valley).rgb;
    vec4 print = texture(u_PlateNormal, near);
    float z = texture(u_PlateDepth, valley).r;
    float frontZ = texture(u_PlateDepth, near).g;
    vec3 glow = sqrt(texture(u_PlateEmissive, near).rgb);
    vec2 paper = valley * size;
    float sun = length(paper - vec2(754., 312.));
    sky += vec3(.32,.056,.009) * exp(-sun * sun / 40800.);

    // Built-in Vermilion Rising Sun Woodblock Dial (carved directly into the sun disc)
    if (u_BuiltinClock > .5 && sun < 142.) {
        vec2 sc = paper - vec2(754., 312.);
        vec2 q = vec2(sc.x, -sc.y); // Y-up in woodblock valley coordinates
        float aa = max(0.85, 0.72 * fwidth(sun));
        float pres = mix(1.0, 0.65, u_ClockSubtle);
        float hrP = fract((mod(u_Clock.x, 12.0) + u_Clock.y / 60.0) / 12.0);
        float mnP = fract((u_Clock.y + u_Clock.z / 60.0) / 60.0);

        float grain = 0.90 + 0.14 * fun_noise2(paper * 0.22);
        vec3 sumi = vec3(0.055, 0.068, 0.095) * grain;
        vec3 washi = vec3(0.95, 0.90, 0.80) * grain;

        // 12 unprinted washi-paper woodblock notches carved along the sun's inner rim
        float aUp = atan(q.x, q.y);
        float stepA = 6.2831853 / 12.0;
        float kN = round(aUp / stepA);
        float modA = aUp - kN * stepA;
        bool isCard = mod(abs(kN), 3.0) < 0.5;
        float dNotch = max(abs(modA) * sun - (isCard ? 2.6 : 1.5),
                           max((isCard ? 105.0 : 113.0) - sun, sun - 125.0));
        float mNotch = (1.0 - smoothstep(-aa, aa, dNotch)) * (1.0 - smoothstep(126.0, 129.0, sun));

        // Hour hand: bold tapered sumi-black woodblock spear
        float dHr = fun_clock_hand(q, hrP, 76.0, 16.0, 7.6, 2.8);
        float mHr = 1.0 - smoothstep(-aa, aa, dHr);
        float mHrHalo = (1.0 - smoothstep(-aa, aa, dHr - 1.5)) * (1.0 - mHr);

        // Minute hand: negative-space unprinted washi-ivory blade with delicate sumi keyline
        float dMn = fun_clock_hand(q, mnP, 105.0, 19.0, 4.6, 1.6);
        float mMn = 1.0 - smoothstep(-aa, aa, dMn);
        float mMnEdge = (1.0 - smoothstep(-aa, aa, dMn - 1.45)) * (1.0 - mMn);

        // Center woodblock pivot
        float mCap = 1.0 - smoothstep(-aa, aa, sun - 9.0);
        float mPin = 1.0 - smoothstep(-aa, aa, sun - 3.2);

        sky = mix(sky, washi, mNotch * 0.86 * pres);
        sky = mix(sky, washi, mHrHalo * 0.35 * pres);
        sky = mix(sky, sumi, mHr * 0.95 * pres);
        sky = mix(sky, sumi, mMnEdge * 0.82 * pres);
        sky = mix(sky, washi, mMn * 0.95 * pres);
        sky = mix(sky, sumi, mCap * 0.96 * pres);
        sky = mix(sky, washi, mPin * 0.94 * pres);
    }

    vec2 wind = vec2(.042 * u_Time, 0.);
    vec2 q = paper * vec2(.0025,.012);
    float bank = fun_fbm(q - wind + .42 * fun_noise2(q * .62));
    float wisp = fun_fbm(q * vec2(1.85, 3.) - wind * 2.52);
    float mist = smoothstep(.13, .39, z) * smoothstep(.24,.81, .68*bank + .32*wisp);
    float sunClear = (u_BuiltinClock > .5) ? mix(0.42, 1.0, smoothstep(118., 175., sun)) : 1.0;
    sky = mix(sky, vec3(.82,.85,.78), mist * u_Param0.y * .94 * sunClear);

    float distant = .6 * flurry(p, 34., 13., .99, .79, 14.)
                  + .54 * flurry(p, 47., 21., 1.38, .97, 33.);
    sky = mix(sky, vec3(1.23,1.28,1.34), distant * (.46 + z) * mix(0.55, 1.0, sunClear));
    float flame = u_Param0.z * (1. + .09*sin(.8*u_Time) + .04*sin(2.3*u_Time)
                + .17 * clamp(u_AudioActive * u_AudioGain * u_Energy, 0., 1.));
    print.rgb *= mix(vec3(.77,.89,1.), vec3(.99,.97,.94), 1. - frontZ);
    print.rgb += vec3(1.75,.54,.065) * glow.x * flame;
    vec3 col = mix(sky, print.rgb, print.a);
    col += vec3(1.25,.39,.05) * flame * (.55 * glow.y + .81 * glow.z);

    // Classic Ukiyo-e Woodblock Tanzaku Cartouche (upper-left sky, snow falls in front!)
    if (u_ClassicClock > .5) {
        vec2 sc = vec2(v_UV.x * u_Resolution.x / u_Resolution.y, v_UV.y);
        vec2 org = vec2(0.120, 0.780);
        vec2 lp = sc - org;
        float aa = 1.15 / u_Resolution.y;
        float pres = mix(1.0, 0.65, u_ClockSubtle);

        vec2 boxHalf = vec2(0.068, 0.124);
        float dCard = fun_sd_rounded_box(lp, boxHalf, 0.004);
        float mCard = 1.0 - smoothstep(-aa, aa, dCard);
        float dBorder1 = abs(dCard) - 0.0014;
        float dBorder2 = abs(fun_sd_rounded_box(lp, boxHalf - vec2(0.0055), 0.0025)) - 0.00075;
        float mBorders = max(1.0 - smoothstep(-aa, aa, dBorder1), 1.0 - smoothstep(-aa, aa, dBorder2));

        vec3 washi = vec3(0.95, 0.91, 0.83);
        vec3 indigo = vec3(0.11, 0.16, 0.24);
        vec3 vermilion = vec3(0.82, 0.20, 0.12);

        float tH = 0.044;
        float dStack = fun_clock_stack_d((lp - vec2(0.0, 0.022)) / tH) * tH;
        float mStack = 1.0 - smoothstep(0.0019 - aa, 0.0019 + aa, dStack);

        /* Tiny vermilion woodblock seal dot + horizontal rule + compact date */
        float dRule = max(abs(lp.y + 0.052) - 0.0007, abs(lp.x) - 0.040);
        float mRule = 1.0 - smoothstep(-aa, aa, dRule);
        float dChop = fun_sd_rounded_box(lp - vec2(0.0, -0.098), vec2(0.007, 0.007), 0.0012);
        float mChop = 1.0 - smoothstep(-aa, aa, dChop);

        float dH = 0.0098;
        float dDate = fun_clock_date_d((lp - vec2(0.0, -0.072)) / dH, 1) * dH;
        float mDate = 1.0 - smoothstep(0.00080 - aa, 0.00080 + aa, dDate);

        vec3 cardCol = mix(washi, indigo, mBorders * 0.82);
        cardCol = mix(cardCol, indigo, mStack * 0.94);
        cardCol = mix(cardCol, vermilion, max(mRule * 0.78, mChop * 0.92));
        cardCol = mix(cardCol, indigo, mDate * 0.82);
        col = mix(col, cardCol, mCard * 0.88 * pres);
    }

    float snow = .68 * flurry(p, 68., 34., 1.74, 1., 61.)
               + .60 * flurry(p, 97., 47., 2.46, 1.65, 90.)
               + .31 * flurry(p, 154., 72., 3.89, 4.4, 73.)
               + .14 * flurry(p, 215., 101., 6.3, 8., 29.);
    col = mix(col, vec3(1.13,1.18,1.2), min(1., snow));
    float fiber = fun_noise2(p * vec2(.19,.62)) - .5;
    col = pow(max(col, vec3(0.)), vec3(1.18));
    col *= .79 + .067 * fiber + .07 * (fun_noise2(.056*p) - .5);
    FragColor = vec4(col, 1.);
}
