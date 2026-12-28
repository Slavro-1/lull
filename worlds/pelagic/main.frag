// Open Swell. Gravity waves are grouped by wavenumber, with a bias along
// the prevailing wind. Positive harmonic sharpens crests and widens troughs.
const vec4 kx = vec4(.37,-.51,.162,1.47);
const vec4 kz = vec4(1.05,1.37,1.96,.67);
const vec4 amp = vec4(.153,.106,.071,.049);
const vec4 ax = vec4(-1.37,.27,2.25,-3.24);
const vec4 az = vec4(2.6,3.73,3.35,1.78);
const vec4 sub = vec4(.046,.033,.031,.024);

float waveTime;
vec4 phase(vec2 p,vec4 x,vec4 z) {
    return p.x*x+p.y*z+waveTime*sqrt(9.81*sqrt(x*x+z*z));
}
float swell(vec2 p) {
    vec4 a = sin(phase(p,kx,kz)+vec4(1.,3.8,1.1,2.));
    vec4 b = sin(phase(p,ax,az)+vec4(1.5,.2,2.6,5.));
    return dot(a+.32*(a*a-.5),amp)+dot(b+.26*(b*b-.5),sub);
}

// March to the first crossing, then refine the bracket with safeguarded secants.
float trace(vec3 ro, vec3 rd) {
    float t = (ro.y-.74)/-rd.y;
    float lo = t, gap = .74;
    for(int i=0;i<26;i++) {
        vec3 p = ro+t*rd;
        float d = p.y-swell(p.xz);
        if (d<.0) {
            float hi = t;
            for(int j=0;j<5;++j) {
                t = mix(lo,hi,clamp(gap/(gap-d),.08,.92));
                vec3 q = ro+t*rd;
                float f = q.y-swell(q.xz);
                if (f>0.) { lo = t; gap = f; }
                else { hi = t; d = f; }
            }
            return t;
        }
        lo=t;
        gap=d;
        t+=max(.014+.002*t,d/(.312-rd.y));
    }
    return t;
}

vec2 slope(vec4 a,vec4 x,vec4 z,vec4 weight,float steepness) {
    vec4 s = weight*cos(a)*(1.+steepness*sin(a));
    return vec2(dot(x,s),dot(z,s));
}

vec3 facet(vec2 p,float range) {
    vec4 a = phase(p,kx,kz)+vec4(1.,3.8,1.1,2.);
    vec4 b = phase(p,ax,az)+vec4(1.5,.2,2.6,5.);
    vec2 base = slope(a,kx,kz,amp,.64)+slope(b,ax,az,sub,.52);
    vec2 n = base;
    vec4 x = vec4(-4.37,1.52,6.11,-3.54);
    vec4 z = vec4(3.49,6.8,4.13,7.62);
    // Short waves compress up the forward face. Filter wavelengths
    // smaller than a pixel to keep the remote surface calm.
    p += .126*base;
    float wind = .6+.56*fun_noise2(p*1.67+vec2(.2,.34)*waveTime);
    float weight = wind*.087;
    float footprint = range*.004;
    for(int i=0;i<7;++i) {
        vec4 w = phase(p,x,z)+vec4(1.7,-.36,.28,2.69)*float(i+1);
        vec2 chop = slope(w,x,z,inversesqrt(x*x+z*z),.47);
        n += chop*(weight/(1.+footprint*footprint));
        p += .08*weight*chop;
        x = x.yzwx*vec4(2.3,-1.81,1.58,-2.03);
        z = z.zwxy*vec4(1.62,1.95,2.13,1.74);
        weight *= .84;
        footprint *= 1.95;
    }
    return normalize(vec3(-n.x,1.,-n.y));
}

vec2 cycle;
vec3 lamp, lightColor, highSky, lowSky, haze;
float moonIllum;
vec3 tint(vec3 night,vec3 dusk,vec3 day) {
    return mix(mix(night,dusk,cycle.x),day,cycle.y);
}
vec3 atmosphere(vec3 d) {
    float y = max(.0,d.y);
    float angle = 1.-min(1.,dot(d,lamp));
    float night = 1.-cycle.x;
    float haloScale = mix(1., .38 + .72 * moonIllum, night);
    vec3 sky = mix(highSky,lowSky,exp(-5.3*y));
    sky = mix(sky,haze,exp(-y*24.));
    return sky+lightColor*(.0105/(.009+angle)+.035*exp(-3.*angle))*haloScale;
}
float stars(vec2 uv) {
    vec2 i = floor(uv);
    vec2 d = fract(uv)-.16-.68*fun_hash22(i);
    float m = smoothstep(.926,1.,fun_hash12(i+1.));
    return m*m*(.15+fun_hash12(i+21.))*exp(-dot(d,d)*295.);
}
vec3 applyMarineClouds(vec3 sky, vec3 rd, float angle, float night) {
    if (rd.y <= .002) return sky;
    float horizonFade = smoothstep(.004, .095, rd.y);
    float zenithFade  = 1. - smoothstep(.58, .92, rd.y);
    float moonScale   = mix(1., .42 + .68 * moonIllum, night);

    // Layer 1: High-altitude wind-swept cirrus veils (drifting steadily across the upper sky)
    vec2 cHigh = rd.xz / (rd.y + .065) + vec2(-.024, .011) * u_Time;
    float wHigh = fun_fbm(cHigh * vec2(.88, 1.15) + 1.4);
    float sHigh = fun_fbm(cHigh * vec2(1.45, 3.10) + vec2(wHigh * 1.1, wHigh * 3.8));
    float cirrus = smoothstep(.38, .76, .48 * wHigh + .56 * sHigh) * horizonFade * zenithFade;
    vec3 cirrusLit = tint(vec3(.14, .21, .34) * moonScale,
                          vec3(.92, .44, .24),
                          vec3(.88, .92, .97))
                   + lightColor * (.14 + .46 * exp(-angle * 9.0)) * moonScale;
    sky = mix(sky, sky * .64 + cirrusLit * (.26 + .24 * sHigh), cirrus * .68);

    // Layer 2: Fuller mid-altitude marine stratocumulus banks (sculpted, moving visibly across the sea)
    vec2 cMid = rd.xz / (rd.y + .115) * 1.18 + vec2(-.052, .026) * u_Time;
    float warp = fun_fbm(cMid * .65 + vec2(4.2, 1.9));
    float baseN = fun_fbm(cMid * vec2(1.05, 1.25) + vec2(warp * .85, -warp * .55));
    float puffN = fun_fbm(cMid * vec2(2.35, 2.65) - vec2(.014 * u_Time, -.009 * u_Time) + baseN * 1.1);
    float density = .62 * baseN + .44 * puffN;
    float bank = smoothstep(.42, .74, density) * smoothstep(.010, .125, rd.y);

    if (bank > .001) {
        // Directional 2D self-shadow sample toward the moon/sun for silver linings & warm sunset undersides
        vec2 lightStep = normalize(lamp.xz - rd.xz + vec2(1e-4)) * .16;
        float litSample = fun_fbm((cMid + lightStep) * vec2(1.05, 1.25) + vec2(warp * .85, -warp * .55));
        float litEdge = clamp(1.0 - (litSample - baseN) * 3.4, 0.0, 1.0);
        float topLit  = smoothstep(.36, .78, puffN) * .55 + litEdge * .45;
        float rimGlow = smoothstep(.04, .34, bank) * (1. - smoothstep(.36, .88, bank));

        vec3 belly = tint(vec3(.014, .024, .054),
                          vec3(.13,  .072, .115),
                          vec3(.30,  .40,  .56));
        vec3 crest = tint(vec3(.12,  .18,  .30) * moonScale,
                          vec3(.96,  .46,  .22),
                          vec3(.95,  .96,  .98));
        vec3 cloudCol = mix(belly, crest, clamp(topLit, 0., 1.));
        float fwd = exp(-angle * 6.5) * (0.45 + 0.55 * rimGlow) * moonScale;
        cloudCol += lightColor * (fwd * .52 + rimGlow * .16 * moonScale);
        // Atmospheric distance fade near the horizon so cloud banks settle naturally into sea mist
        cloudCol = mix(haze * .88, cloudCol, smoothstep(.01, .17, rd.y));
        sky = mix(sky, cloudCol, clamp(bank * .84, 0., .88));
    }
    return sky;
}
vec3 applyMarineCloudsRefl(vec3 sky, vec3 rd, float night) {
    if (rd.y <= .005) return sky;
    float moonScale = mix(1., .42 + .68 * moonIllum, night);
    vec2 cMid = rd.xz / (rd.y + .115) * 1.18 + vec2(-.052, .026) * u_Time;
    float n = fun_noise2(cMid * vec2(1.15, 1.35));
    float bank = smoothstep(.38, .78, n) * smoothstep(.01, .14, rd.y);
    vec3 cCol = tint(vec3(.07, .11, .20) * moonScale,
                     vec3(.62, .28, .18),
                     vec3(.78, .82, .88));
    return mix(sky, cCol, bank * .52);
}
vec3 skyColor(vec3 rd) {
    vec3 sky = atmosphere(rd);
    float angle = length(rd-lamp);
    float night = 1.-cycle.x;
    vec2 uv = rd.xy/max(rd.z, .05);
    float starBoost = mix(1.25, .82, moonIllum);
    sky += night*starBoost*(stars(uv*109.)+stars(uv*63.+19.)*.52)*smoothstep(.045,.19,rd.y);
    float radius = mix(.019,.0195,night);
    float disk = 1.-smoothstep(radius-.00065,radius+.00065,angle);
    if (disk > .001) {
        if (night > .5) {
            // Real-location 3D spherical Moon phase (u_MoonPhase: 0=New, 0.25=1st Qtr, 0.5=Full, 0.75=3rd Qtr)
            vec3 mRight = normalize(cross(vec3(0., 1., 0.), lamp));
            vec3 mUp    = cross(lamp, mRight);
            vec3 dVec   = rd - lamp;
            vec2 mn     = vec2(dot(dVec, mRight), dot(dVec, mUp)) / radius;
            float r2    = dot(mn, mn);
            float mz    = sqrt(max(0., 1. - r2));
            vec3 nM     = vec3(mn.x, mn.y, mz);
            float phaseAng = u_MoonPhase * 6.2831853;
            vec3 moonSunDir = normalize(vec3(sin(phaseAng), .14 * sin(phaseAng), -cos(phaseAng)));
            float ndl   = dot(nM, moonSunDir);
            float lit   = smoothstep(-.04, .14, ndl);

            vec2 crater = mn * 2.55;
            float mare  = smoothstep(.40, .76, fun_fbm(crater + vec2(3.1, 1.7))) * .34
                        + smoothstep(.46, .80, fun_fbm(crater * 2.7 - vec2(1.4, 2.2))) * .16;
            float albedo = 1. - mare;
            float limb   = .78 + .22 * pow(mz, .45);

            vec3 earthshine = sky * .42 + vec3(.018, .028, .052) * albedo;
            vec3 litMoon    = lightColor * mix(2.35, 3.65, smoothstep(0., .65, ndl)) * albedo * limb;
            vec3 moonCol    = mix(earthshine, litMoon, lit);
            sky = mix(sky, moonCol, disk * smoothstep(.5, .85, night));
        } else {
            sky += disk * lightColor * 14. * (1. - smoothstep(.2, .6, night));
        }
    }
    sky = applyMarineClouds(sky, rd, angle, night);
    return sky;
}

vec3 ocean(vec3 ro, vec3 rd) {
    float night = 1.-cycle.x;
    if (rd.y>=-.001) return skyColor(rd);
    float t = trace(ro,rd);
    vec3 p = ro+rd*t;
    vec3 n = facet(p.xz,t);
    // Short facets on the hidden side of a breaker reflect adjacent swell.
    n = normalize(n-rd*max(0.,dot(n,rd)+.026));
    float nv = clamp(dot(-rd,n),0.,1.);
    float fresnel = .0204+.9796*pow(1.-nv,5.);
    vec3 r = reflect(rd,n);
    vec3 reflSky = applyMarineCloudsRefl(atmosphere(r), r, night);
    vec3 reflected = mix(tint(vec3(.009,.019,.038),vec3(.064,.054,.065),vec3(.06,.162,.252)),
                          reflSky,smoothstep(-.015,.105,r.y));
    float moonReflect = mix(1., .36 + .76 * moonIllum, night);
    float delta = max(0.,1.-dot(lamp,r));
    float gloss = mix(1050.,190.,smoothstep(12.,100.,t));
    reflected += lightColor*(38.*exp(-gloss*delta)+1.43*exp(-110.*delta))*moonReflect;
    float crest = smoothstep(-.22,.54,p.y);
    float scatter = pow(max(dot(rd,lamp),0.),4.)*crest*crest;
    vec3 depth = tint(vec3(.001,.004,.015),vec3(.003,.021,.039),vec3(.001,.034,.077));
    vec3 thru = tint(vec3(.003,.061,.098),vec3(.011,.158,.134),vec3(.008,.38,.347));
    vec3 body = depth*(.6+.62*crest)+thru*scatter*(.57+1.15*max(0.,dot(-n,lamp)));

    // Built-in Bioluminescent Noctiluca Plankton Shoal glowing beneath the swells
    if (u_BuiltinClock > .5) {
        vec2 rel = p.xz - ro.xz;
        // Anchor ahead of the moving camera beside the moonlight path, gracefully perspective-balanced
        vec2 sp = rel - vec2(0.76, 6.2);
        vec2 qs = vec2(sp.x, sp.y * 0.36) / 0.72;
        if (abs(qs.x) < 3.00 && abs(qs.y) < 1.35) {
            float pres = mix(1.0, 0.62, u_ClockSubtle);
            float boxFade = smoothstep(2.95, 2.05, abs(qs.x)) * smoothstep(1.30, 0.75, abs(qs.y));
            // Bounded low-frequency swell refraction keeps digits legible while alive in the sea
            vec2 refr = clamp(n.xz, vec2(-0.28), vec2(0.28)) * 0.11
                      + vec2(0.022 * sin(u_Time * 0.45 + sp.y * 1.1),
                             0.016 * cos(u_Time * 0.38 + sp.x * 1.1));
            float dS = fun_clock_time_d(qs + refr, false, 1);
            float core = 1.0 - smoothstep(0.040, 0.095, dS);
            float halo = exp(-max(0.0, dS - 0.03) * 12.5);
            // Organic stippled bioluminescent plankton shoal texture (no flat solid rectangle!)
            float cloud = 0.60 + 0.48 * fun_fbm(sp * 3.2 + vec2(0.0, -u_Time * 0.18));
            float sparkle = smoothstep(0.60, 0.94, fun_noise2(sp * 22.0 + vec2(u_Time * 0.18, -u_Time * 0.32)));
            float crestAtten = 1.0 - 0.34 * crest;
            vec3 bioCol = mix(vec3(0.04, 0.74, 0.92), vec3(0.62, 0.99, 0.96), core * 0.58 + sparkle * 0.42);
            float dayBoost = mix(1.0, 1.45, cycle.y);
            body += bioCol * (core * 0.74 * cloud + halo * 0.18 * cloud + core * sparkle * 0.48) * crestAtten * dayBoost * pres * boxFade;
        }
    }

    vec3 color = mix(body,reflected,fresnel);
    // Unresolved capillary waves broaden the glitter at distance.
    float lobe = dot(n,normalize(lamp-rd));
    color += lightColor*pow(max(0.,lobe),150.)*(.11+.21*night)*fresnel;
    float mist = 1.-exp(-.0026*t-.000019*t*t);
    color = mix(color,atmosphere(vec3(rd.x,0.,rd.z)),mist);
    return color;
}

void main() {
    cycle = smoothstep(vec2(-.29,.13),vec2(.06,.56),vec2(u_SunElev));
    float night = 1.-cycle.x;
    moonIllum = .5 - .5 * cos(u_MoonPhase * 6.2831853);
    // Natural high ocean-sky lunar arc at night (keeps the Moon high and serene above the sea)
    float nightPhase = fract(u_Clock.w + .5) - .5;
    float moonArc = clamp((nightPhase - (u_MoonPhase - .5) * .35) * 1.25, -1., 1.);
    float moonX = -.25 + moonArc * .14;
    float moonY = .228 - moonArc * moonArc * .022;
    vec3 nightLamp = normalize(vec3(moonX, moonY, 1.));
    vec3 dayLamp   = normalize(vec3(-.264, .036 + .37 * max(0., u_SunElev), 1.));
    lamp = normalize(mix(dayLamp, nightLamp, night));
    lightColor = tint(vec3(.272,.386,.62)*(.76 + .32 * moonIllum),vec3(1.82,.79,.245),vec3(1.24,1.27,1.23));
    highSky = tint(vec3(.0024,.0041,.022),vec3(.018,.038,.102),vec3(.016,.139,.497));
    lowSky = tint(vec3(.028,.038,.127),vec3(.32,.144,.152),vec3(.208,.577,1.04));
    haze = tint(vec3(.131,.17,.284),vec3(1.01,.307,.084),vec3(.849,1.08,1.31));
    waveTime = u_Time*.36;
    vec3 ro = vec3(.15*sin(u_Time*.16),1.52+.095*sin(u_Time*.64),.036*u_Time);
    ro.xy += vec2(.23,.11)*u_Parallax;
    vec2 q = (v_UV-.5)*u_Resolution/u_Resolution.y;
    float pitch = -.117+.009*sin(u_Time*.41)+.017*u_Parallax.y;
    q += vec2(.028*u_Parallax.x,pitch);
    vec3 color = vec3(0.);
    if (q.y>.001) {
        color = skyColor(normalize(vec3(q,1.08)));
    } else {
        // Rotated-grid supersampling limits sparkle breakup on subpixel crests.
        const vec2 offsets[4] = vec2[4](vec2(-.125,.375),vec2(.375,.125),
                                        vec2(.125,-.375),vec2(-.375,-.125));
        for (int i=0;i<4;i++)
            color += .25*ocean(ro,normalize(vec3(q+offsets[i]/u_Resolution.y,1.08)));
    }
    // Classic Nautical Sextant Chronometer (upper-left sky above ocean horizon)
    if (u_ClassicClock > .5) {
        vec2 sc = vec2(v_UV.x * u_Resolution.x / u_Resolution.y, v_UV.y);
        vec2 org = vec2(0.068, 0.872) + u_Parallax * vec2(-0.004, -0.002);
        vec2 lp = sc - org;
        float aa = 1.15 / u_Resolution.y;
        float pres = mix(1.0, 0.62, u_ClockSubtle);
        float dayAmt = smoothstep(-0.04, 0.38, u_SunElev);
        vec3 ink = mix(vec3(0.92, 0.95, 0.98), vec3(0.09, 0.13, 0.19), dayAmt);
        vec3 brass = mix(vec3(0.84, 0.91, 0.96), vec3(0.56, 0.39, 0.18), dayAmt);

        float tH = 0.060;
        float dTime = fun_clock_time_d(lp / tH, true, 0) * tH;
        float mTime = 1.0 - smoothstep(0.0021 - aa, 0.0021 + aa, dTime);

        /* Sextant vernier degree scale along bearing line */
        float barW = 0.245;
        float barY = -0.042;
        float dLine = max(abs(lp.y - barY) - 0.0007, max(-lp.x, lp.x - barW));
        float mLine = 1.0 - smoothstep(-aa, aa, dLine);
        float tx = mod(lp.x, 0.01225) - 0.006125;
        bool major = mod(floor(lp.x / 0.01225 + 0.5), 5.0) < 0.5;
        float dTick = max(abs(tx) - 0.0005, abs(lp.y - (barY + (major ? 0.003 : 0.0018))) - (major ? 0.0035 : 0.0020));
        float mTick = (1.0 - smoothstep(-aa, aa, dTick)) * step(0.0, lp.x) * step(lp.x, barW);
        float vx = (u_Clock.z / 60.0) * barW;
        float mBead = 1.0 - smoothstep(0.0034 - aa, 0.0034 + aa, length(lp - vec2(vx, barY)));

        float dH = 0.015;
        float dDate = fun_clock_date_d((lp - vec2(0.0, -0.066)) / dH, 0) * dH;
        float mDate = 1.0 - smoothstep(0.00095 - aa, 0.00095 + aa, dDate);

        float scrim = exp(-dot((lp - vec2(0.11, -0.02)) * vec2(3.9, 9.5), (lp - vec2(0.11, -0.02)) * vec2(3.9, 9.5))) * 0.22;
        color = mix(color, mix(vec3(0.012, 0.020, 0.036), vec3(0.92, 0.94, 0.96), dayAmt), scrim * pres);
        color = mix(color, ink, (mLine * 0.34 + mTick * 0.28) * pres);
        color = mix(color, brass, mBead * 0.95 * pres);
        color = mix(color, ink, mTime * 0.94 * pres);
        color = mix(color, ink, mDate * 0.78 * pres);
    }

    FragColor = vec4(color,1.);
}
