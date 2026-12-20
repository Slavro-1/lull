// Magnetosphere. Distances in the emission volume are in units of 100 km.
// Integrate along the view ray across two folds of the auroral oval.
float sq(float x) { return x*x; }
float hash(float p) {
    uint x = uint(int(p))*1597334677u;
    x = (x^(x>>16u))*2246822519u;
    return float(x)/4294967296.;
}
float noise(float p) {
    float f = fract(p);
    return mix(hash(floor(p)),hash(floor(p)+1.),f*f*(3.-2.*f));
}
float ridge(float p) {
    float f = 0.;
    float amp = .5;
    for (int i=0;i<8;i++) {
        f += amp*noise(p);
        amp *= .538;
        p = p*2.17+7.45;
    }
    return f;
}

// Approximate the slanted sheets where the ray crosses each nominal depth.
float sheetDepth(float x, float z, float phase, bool farSheet) {
    float u = x + .21*sin(2.64*z+phase*.58)+.22*sin(x*1.62-phase);
    float wave = .54*sin(2.28*u+phase*.68)+.125*sin(6.47*u+.65*phase+z);
    if(farSheet) return 5.72+.85*sin(1.43*u-.83*phase+1.2)+wave*.54;
    return 3.18+1.1*cos(u*1.37+.29*phase)-wave-.37*sin(z*2.65+u*2.96+phase);
}

vec3 curtains(vec2 slope) {
    if(slope.y < .10) return vec3(0.);
    float phase = u_Time*.113;
    float shimmer = u_AudioActive*clamp(u_Treble*u_AudioGain,0.,1.);
    vec3 glow = vec3(0.);
    // Field-aligned filaments share the azimuth of their projected ray.
    // Keep this substructure coherent from the violet crown down to the arc.
    float azimuth = (slope.x+.145*slope.y)/(1.-.072*slope.y);
    float streak = azimuth+.012*sin(17.*azimuth+phase)+.016*phase;
    float ray = .595+.59*noise(82.*streak+phase)+(.33+.46*shimmer)*noise(237.*streak);
    ray *= .84+.32*noise(45.*streak-.42*phase);
    float storm = smoothstep(.26,.85,u_KpNorm)*(.68+.32*max(0.,-u_SolarBz));
    vec3 crown = vec3(.227,.016,.135) + storm*vec3(.13,.012,.078);
    for(int i=0;i<2;i++) {
        bool farSheet = i == 1;
        float depth = farSheet ? 5.72 : 3.18;
        float intercept = -.145-.072*azimuth;
        float first = sheetDepth(azimuth*depth+intercept,depth,phase,farSheet);
        depth = mix(depth,first,.68);
        float next = sheetDepth(azimuth*depth+intercept,depth,phase,farSheet);
        depth = mix(depth,next,.7);
        vec2 uv = vec2(azimuth*depth+intercept,depth);
        float altitude = slope.y*(depth-.072)/(1.-.072*slope.y);
        float density = farSheet ? .152 : .304;
        float fibre = uv.x+.12*uv.y+.023*sin(uv.x*8.+phase)+.047*phase;
        float h = altitude-.122*sin(1.96*fibre+.67*phase)-.06*sin(4.17*fibre+.46*phase);
        float low = smoothstep(.96,1.038,h);
        float green = low*exp(-4.47*max(0.,h-1.071));
        float red = smoothstep(1.18,1.86,h)*exp(-2.15*max(0.,h-1.91));
        float line = .73+.45*sin(7.86*fibre+phase*.37);
        float veil = .66+.42*sin(2.79*fibre+phase);
        // Atomic oxygen at 557.7 nm with a red upper layer and violet fringe.
        vec3 spectral = vec3(.062,1.,.436)*green
                      + crown*red
                      + vec3(.133,.062,.282)*exp(-sq((h-.994)*16.));
        glow += spectral*(density*line*ray*veil);
    }

    // Built-in Sculpted Magnetospheric Aurora Curtain Numerals (occluded by peaks & reflected in fjord!)
    if (u_BuiltinClock > .5) {
        vec2 ap = (slope - vec2(-0.02, 0.455)) / 0.135;
        if (abs(ap.x) < 3.10 && abs(ap.y) < 1.35) {
            float pres = mix(1.0, 0.62, u_ClockSubtle);
            float boxFade = smoothstep(3.05, 2.10, abs(ap.x)) * smoothstep(1.30, 0.72, abs(ap.y));
            // Smooth radial calm pocket — zero rectangular seam
            float envBox = exp(-dot(ap * vec2(0.45, 0.95), ap * vec2(0.45, 0.95))) * boxFade;
            glow *= 1.0 - 0.50 * envBox * pres;

            vec2 wp = ap + vec2(0.032 * sin(ap.y * 4.4 + phase * 1.25),
                                0.016 * cos(ap.x * 2.8 - phase * 0.9));
            float d = fun_clock_time_d(wp, false, 1);
            float core = 1.0 - smoothstep(0.038, 0.098, d);
            float inner = 1.0 - smoothstep(0.012, 0.056, d);
            // Vertical magnetic ion filaments climbing upward into a violet-magenta crown
            float dUp = fun_clock_time_d(wp - vec2(0.0, 0.13), false, 1);
            float upwardTrail = exp(-max(0.0, dUp - 0.03) * 10.5) * smoothstep(-0.35, 0.65, ap.y);
            float halo = exp(-max(0.0, d - 0.03) * 11.5);
            // Modulate strongly by live vertical aurora ray streaks so it IS made of curtains
            float vFil = 0.50 + 0.65 * ray;
            vec3 oxyGreen = vec3(0.06, 0.96, 0.46);
            vec3 coreMint = vec3(0.64, 0.98, 0.86);
            vec3 aurTime = (oxyGreen * (core * 0.50 + halo * 0.16)
                          + coreMint * (inner * 0.30)
                          + crown * (upwardTrail * 0.72 + halo * 0.12)) * vFil * pres * boxFade;
            glow += aurTime * 0.50;
        }
    }

    return glow*2.91*ray*(1.+.16*storm);
}

vec3 stars(vec2 p,float intensity) {
    vec2 cell = floor(p);
    vec2 random = fun_hash22(cell);
    float chance = fun_hash12(cell+31.78);
    vec2 delta = fract(p)-.14-random*.72;
    float m = smoothstep(.878,1.,chance);
    float r = dot(delta,delta);
    vec3 hue = mix(vec3(.59,.78,1.),vec3(1.,.676,.439),random.x);
    float star = exp(-r*374.) + .028*exp(-r*32.);
    return hue*(intensity*m*m*star*(.76+.24*sin(1.48*u_Time+cell.x*4.267)));
}

vec3 sky(vec2 uv,float jitter) {
    vec3 c = mix(vec3(.003,.006,.029),vec3(.054,.138,.173),exp(-4.87*uv.y));
    c += vec3(.106,.044,.047)*exp(-8.*uv.y-3.*sq(uv.x-.5));
    vec2 p = uv+vec2(.00017*u_Time,0.);
    float dust = fun_fbm(p*vec2(5.,7.));
    float milky = exp(-12.*sq(p.x-.67*p.y+.53+dust*.17));
    c += vec3(.027,.036,.066)*milky*pow(dust*1.53,3.);
    c += (stars(p*76.,1.18)+stars(p*154.+3.,.67)+stars(p*242.+16.,.26))*
         smoothstep(.052,.26,uv.y)*(.8+.85*milky);
    return c+curtains(uv);
}

// Each ridge has its own skyline, windward snow and dark rock gullies.
vec4 peaks(vec2 uv,float offset,float base,float height,float scale,float depth) {
    if (uv.y > base + 1.25*height + .001) return vec4(0.);
    float x = uv.x*scale+offset;
    float r = ridge(x);
    float line = base+height*(r+.087*sin(x*8.4)+.074*sin(x*4.));
    float y = line-uv.y;
    if(y<-.001) return vec4(0.);
    float fall = y/height;
    float delta = .031+.32*fall;
    float face = ridge(x+delta)-ridge(x-delta);
    float wind = smoothstep(-.04,.20,face);
    vec2 p = vec2(x*4.1,uv.y*18.);
    p.x += 6.3*uv.y*smoothstep(-.18,.15,face)+fun_noise2(p*2.7)*.19;
    float ravine = fun_fbm(p*vec2(5.,2.));
    float powder = fun_fbm(p*vec2(17.,7.)+49.);
    float snow = smoothstep(.479,.62,ravine*.62+powder*.379+wind*.164-.43*fall);
    vec3 ice = mix(vec3(.025,.046,.083),vec3(.103,.204,.279),wind);
    vec3 rock = vec3(.003,.008,.019)*(.4+powder*wind*2.45);
    vec3 col = mix(rock,ice,snow*.82)*(.26+.74*powder);
    col = mix(col,vec3(.034,.081,.129),depth);
    col += vec3(.028,.061,.082)*exp(-34.*uv.y)*depth;
    float alpha = smoothstep(-.001,.0005,y);
    return vec4(col*alpha,alpha);
}

vec3 landscape(vec2 uv,float jitter) {
    vec4 front = peaks(uv,8.19,-.081,.102+.288*pow(abs(uv.x),1.6),3.37,.009);
    if(front.a == 1.) return front.rgb;
    front += (1.-front.a)*peaks(uv,36.41,-.018,.11+abs(uv.x+.02)*.24,2.98,.127);
    if(front.a == 1.) return front.rgb;
    front += (1.-front.a)*peaks(uv,15.3,.032,.137,3.17,.53);
    if(front.a == 1.) return front.rgb;
    return front.rgb+(1.-front.a)*sky(uv,jitter);
}

void main() {
    vec2 q = (v_UV-.5)*u_Resolution/u_Resolution.y;
    q += vec2(.011*u_Parallax.x+.018*sin(.043*u_Time),.192+.009*u_Parallax.y);
    float jitter = .5+.94*(fract(texture(u_BlueNoise,gl_FragCoord.xy/64.).r+fun_hash12(gl_FragCoord.xy))-.5);
    float y = max(0.,-q.y);
    if(q.y<0.) {
        vec2 p = vec2(q.x,1.)/(y+.011);
        vec2 drift = vec2(.033,.16)*u_Time;
        float a = fun_noise2(p*vec2(1.6,11.)+drift);
        float b = fun_noise2(p*vec2(4.7,29.)-drift*1.57);
        float chop = fun_noise2(p*vec2(9.3,48.)+drift*2.1);
        vec2 r = vec2(q.x,y)+vec2(.029*(b-.5),.081*(a+.61*b+.317*chop-.96))*sqrt(y);
        q = vec2(r.x,max(0.,r.y));
    }
    vec3 c = landscape(q,jitter);
    if(y>0.) c = c*vec3(.51,.59,.68)*exp(-y*2.5)+vec3(.0015,.003,.007);

    // Classic Polar Compass & Fjord Reflection Timepiece (lower-right dark water)
    if (u_ClassicClock > .5) {
        float asp = u_Resolution.x / u_Resolution.y;
        vec2 sc = vec2(v_UV.x * asp, v_UV.y);
        vec2 org = vec2(asp - 0.064, 0.145) + u_Parallax * vec2(-0.003, -0.002);
        vec2 lp = sc - org;
        float aa = 1.15 / u_Resolution.y;
        float pres = mix(1.0, 0.62, u_ClockSubtle);
        vec3 frost = vec3(0.90, 0.97, 0.96);
        vec3 aurCol = mix(vec3(0.28, 0.96, 0.74), vec3(0.66, 0.42, 0.98), 0.5 + 0.5 * sin(u_Time * 0.25 + lp.x * 4.0));

        float tH = 0.058;
        float dTime = fun_clock_time_d(lp / tH, true, 2) * tH;
        float mTime = 1.0 - smoothstep(0.0021 - aa, 0.0021 + aa, dTime);

        /* Rippled polar fjord water reflection directly underneath the numerals */
        float wave = (fun_noise2(vec2(sc.x * 16.0, sc.y * 52.0 - u_Time * 0.6)) - 0.5) * 0.008;
        vec2 rp = vec2(lp.x + wave, -0.072 - lp.y * 1.35);
        float dRefl = fun_clock_time_d(rp / tH, true, 2) * tH;
        float mRefl = (1.0 - smoothstep(0.0025 - aa * 2.5, 0.0025 + aa * 2.5, dRefl)) * smoothstep(-0.088, -0.036, lp.y) * step(lp.y, -0.032);

        /* Subtle magnetic meridian arc + sweeping second aurora spark */
        float barW = 0.23;
        float dRule = max(abs(lp.y + 0.036) - 0.0007, max(-lp.x - barW, lp.x));
        float mRule = 1.0 - smoothstep(-aa, aa, dRule);
        float sx = -barW + (u_Clock.z / 60.0) * barW;
        float spark = exp(-dot(lp - vec2(sx, -0.036), lp - vec2(sx, -0.036)) * 12000.0);

        float dH = 0.0145;
        float dDate = fun_clock_date_d((lp - vec2(0.0, -0.056)) / dH, 2) * dH;
        float mDate = 1.0 - smoothstep(0.00095 - aa, 0.00095 + aa, dDate);

        c += aurCol * (mRefl * 0.16 + spark * 0.55) * pres;
        c = mix(c, aurCol, mRule * 0.45 * pres);
        c = mix(c, frost, mTime * 0.94 * pres);
        c = mix(c, mix(frost, aurCol, 0.35), mDate * 0.80 * pres);
    }

    FragColor = vec4(c,1.);
}
