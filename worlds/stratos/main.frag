// Stratos. The camera rides above a fully three-dimensional moving cloud bank.
// Hash the four corners on both planes of a lattice cell in parallel.
float billow(vec3 p) {
    ivec3 v = ivec3(floor(p));
    vec3 f = fract(p);
    f = f*f*(3.0-2.0*f);
    uvec4 h = uint(v.x + 157*v.y + 11317*v.z) + uvec4(0,1,157,158);
    uvec4 k = h + 11317u;
    h *= 1597334677u; h = (h ^ (h>>16u))*2246822519u;
    k *= 1597334677u; k = (k ^ (k>>16u))*2246822519u;
    vec4 a = mix(vec4(h),vec4(k),f.z);
    vec2 b = mix(a.xz,a.yw,f.x);
    return mix(b.x,b.y,f.y)*(1.0/4294967296.0);
}

float body(vec3 p) {
    return -p.y-2.58 + 2.19*billow(p*vec3(.46,.34,.46)) + 1.02*billow(p*1.21+41.);
}
float puff(vec3 p) {
    return abs(billow(p)-.51);
}
float detail(vec3 p) {
    p.y -= .035*u_Time;
    return .23 - .57*puff(3.4*p) - .28*puff(7.6*p+23.)
          - .135*puff(17.1*p) - .068*puff(37.7*p-12.) - .026*puff(83.3*p);
}

vec3 grade(vec3 night, vec3 gold, vec3 noon, vec2 cycle) {
    return mix(mix(night,gold,cycle.x),noon,cycle.y);
}

float stars(vec2 p) {
    vec2 i = floor(p);
    vec2 r = fun_hash22(i);
    vec2 d = fract(p)-.16-.68*r;
    return smoothstep(.945,1.,fun_hash12(i+29.))*exp(-dot(d,d)*420.)*(.12+r.y*r.y);
}

void main() {
    vec2 q = (v_UV-.5)*u_Resolution/u_Resolution.y;
    vec2 cycle = smoothstep(vec2(-.27,.13),vec2(.07,.53),vec2(u_SunElev));
    float night = 1.-cycle.x;
    vec3 view = normalize(vec3(q+.015*u_Parallax,1.04));
    view.yz = mat2(.9895,.1445,-.1445,.9895)*view.yz;
    vec3 sun = normalize(vec3(.33,.036+.32*max(0.,u_SunElev)+night*.155,1.));
    float mu = max(0.,dot(view,sun));
    float theta = length(view-sun);
    vec3 horizon = grade(vec3(.148,.079,.228),vec3(1.15,.322,.119),vec3(.47,.83,1.31),cycle);
    vec3 zenith = grade(vec3(.003,.006,.032),vec3(.029,.079,.213),vec3(.009,.071,.292),cycle);
    vec3 solar = grade(vec3(.24,.315,.61),vec3(1.55,.725,.313),vec3(1.,.96,.84),cycle);
    vec3 mid = grade(vec3(.032,.031,.12),vec3(.46,.225,.255),vec3(.069,.37,.925),cycle);
    // Rayleigh sky, with a compact aerosol aureole around the light.
    float y = max(view.y,0.);
    float phaseR = .65+.35*mu*mu;
    vec3 sky = mix(zenith,mid,exp(-7.*y))*phaseR;
    sky = mix(sky,horizon*phaseR,exp(-y*18.));
    sky += solar*(.011/(.015+theta*theta)+.085*exp(-theta*12.));
    float disk = 1.-smoothstep(.016,.0176,theta);
    float maria = 1.;
    if (disk>0. && night>0.) {
        vec2 moon = (view-sun).xy*112.;
        maria = .46+.46*fun_fbm(moon+1.7)+.24*fun_fbm(moon*4.);
    }
    sky += solar*disk*mix(12.,3.4*maria,night);
    if(view.y>.0) {
        vec2 uv = view.xy/view.z;
        sky += night*smoothstep(.018,.17,y)*(stars(uv*94.)+.58*stars(uv*162.+11.));
        vec2 cirrus = uv/(y+.04);
        float veil = fun_fbm(cirrus*vec2(1.1,6.)+vec2(17.+.009*u_Time,9.));
        sky += solar*.21*smoothstep(.48,.79,veil)*smoothstep(.0,.16,y);
    }

    vec3 ro = vec3(3.73,1.27,2.5)+vec3(.018*u_Time,.024*sin(u_Time*.13),.065*u_Time);
    vec3 shade = grade(vec3(.004,.009,.027),vec3(.035,.039,.108),vec3(.021,.066,.204),cycle);
    vec3 diffuse = grade(vec3(.035,.042,.097),vec3(.209,.091,.162),vec3(.207,.368,.596),cycle);
    vec3 air = mix(horizon*phaseR,sky,.19);
    vec3 col = vec3(0.);
    float trans = 1.;
    // Henyey-Greenstein forward scattering and a wider secondary bounce.
    float g = .71;
    float hg = (1.-g*g)*pow(1.+g*g-2.*g*mu,-1.5);

    // Built-in Sculpted Volumetric Cumulus Cloud Numerals floating above the deck
    if (u_BuiltinClock > .5 && view.y > 0.005) {
        vec2 uvSky = view.xy / max(view.z, 0.05);
        vec2 cp = (uvSky - vec2(-0.22, 0.135)) / 0.102;
        if (abs(cp.x) < 2.95 && abs(cp.y) < 1.35) {
            float pres = mix(1.0, 0.62, u_ClockSubtle);
            float boxFade = smoothstep(2.90, 2.25, abs(cp.x)) * smoothstep(1.30, 0.85, abs(cp.y));
            vec2 drift = vec2(u_Time * 0.014, u_Time * 0.008);
            vec2 puffW = (vec2(fun_fbm(cp * 2.6 + drift),
                               fun_fbm(cp * 2.6 + vec2(11.3, 4.7) - drift * 0.7)) - 0.5) * 0.16;
            float d0 = fun_clock_time_d(cp + puffW, false, 1);
            // Multi-scale cumulus billowing edge + fine vapor wisps
            float billowEdge = (fun_fbm(cp * 5.2 + drift * 1.4 + vec2(3.1, 7.4)) - 0.46) * 0.10
                             + (fun_fbm(cp * 11.5 - drift * 1.8) - 0.5) * 0.045;
            float finePuff = fun_fbm(cp * 8.5 - drift * 1.6);
            float thick = smoothstep(0.155, 0.015, d0 + billowEdge) * boxFade;
            if (thick > 0.002) {
                vec2 sun2D = normalize(sun.xy / max(sun.z, 0.1) - uvSky + vec2(0.0001));
                float dSun = fun_clock_time_d(cp + puffW + sun2D * 0.11, false, 1);
                float sunEdge = (fun_fbm((cp + sun2D * 0.11) * 5.2 + drift * 1.4 + vec2(3.1, 7.4)) - 0.46) * 0.09;
                float occ = smoothstep(0.165, 0.012, dSun + sunEdge);
                // Sculpted 3D cumulus dome: deep shadowed cloud belly + moon/sunlit silver-lined crest
                float dome = pow(thick, 0.72) * (0.64 + 0.46 * finePuff);
                float heightLit = smoothstep(-0.52, 0.48, cp.y + (finePuff - 0.5) * 0.35);
                float lit = exp(-occ * 2.25) * (0.32 + 0.68 * heightLit);
                float rimSilver = smoothstep(0.04, 0.42, thick) * (1.0 - smoothstep(0.42, 0.92, thick)) * (0.28 + 0.72 * lit);
                vec3 cloudBase = mix(shade * 1.25 + diffuse * 0.32, diffuse * 1.48 + solar * 0.15, lit);
                vec3 cloudLit = cloudBase + solar * (0.34 * lit + 0.34 * rimSilver + 0.09 * hg * dome);
                vec3 cloudFinal = mix(air, cloudLit, 0.84);
                float alpha = smoothstep(0.05, 0.72, dome) * 0.88 * pres;
                sky = mix(sky, cloudFinal, alpha);
            }
        }
    }
    vec2 corner = mod(floor(gl_FragCoord.xy),2.);
    float offset = texture(u_BlueNoise,gl_FragCoord.xy/64.).r;
    float cell = fun_hash12(floor(gl_FragCoord.xy*.5));
    float jitter = fract(cell+.25*(offset+corner.y+2.*abs(corner.x-corner.y)));
    // Jitter every step so adaptive empty-space skips cannot reset the ray offset.
    float t = .67;
    for(int i=0;i<72;++i) {
        float spacing = .026+.010*t;
        vec3 p = ro + (t + fract(jitter + float(i)*.381966)*spacing)*view;
        if (trans<.008 || p.y>1.54 || t>53.) break;
        float b = body(p);
        float dt = max(spacing, (-b-.13)*.51);
        if(b>-.195) {
            float d = b+detail(p)*(.46+.54*exp(-.099*t));
            if(d>0.) {
                float nearD = body(p+sun*.097) + .124 - .57*puff(3.4*(p+sun*.097-vec3(0.,.035*u_Time,0.)));
                float farD = body(p+sun*.34);
                float deep = body(p+sun*1.13);
                float tau = 8.2*max(nearD,0.) + 5.3*max(farD,0.) + 4.2*max(deep-.02,0.);
                float direct = exp(-tau);
                float up = smoothstep(-1.45,.46,p.y-.5*d);
                float bounce = exp(-.53*tau)*(.2+.8*up);
                vec3 lighting = mix(shade,diffuse,up*exp(-2.4*d)) + solar*
                    (direct*(.43+.109*hg)+bounce*.16)*(.88+.6*up);
                float opacity = 1.-exp(-dt*13.*min(1.,d*5.5));
                col += trans*opacity*mix(air,lighting,exp(-.011*t-.0021*t*t));
                trans *= 1.-opacity;
            }
        }
        t += dt;
    }
    // Reconstruct neighboring stratified samples only inside the cloud deck.
    col += trans*mix(air,sky,smoothstep(-.05,.012,view.y));
    vec2 signXY = 1.-2.*corner;
#if __VERSION__ >= 450
    vec3 diff = dFdxFine(col)*signXY.x+dFdyFine(col)*signXY.y;
#else
    vec3 diff = dFdx(col)*signXY.x+dFdy(col)*signXY.y;
#endif
    vec3 outCol = col+.259*(1.-trans)*diff;

    // Classic Stratospheric Meridian Instrument (upper-left sky, solar-adaptive ink)
    if (u_ClassicClock > .5) {
        vec2 sc = vec2(v_UV.x * u_Resolution.x / u_Resolution.y, v_UV.y);
        vec2 org = vec2(0.068, 0.875) + u_Parallax * vec2(-0.004, -0.002);
        vec2 lp = sc - org;
        float aa = 1.15 / u_Resolution.y;
        float pres = mix(1.0, 0.62, u_ClockSubtle);
        float dayAmt = smoothstep(-0.08, 0.35, u_SunElev);
        vec3 ink = mix(vec3(0.95, 0.92, 0.88), vec3(0.11, 0.14, 0.21), dayAmt);
        vec3 acc = mix(vec3(1.00, 0.74, 0.48), vec3(0.76, 0.36, 0.16), dayAmt);

        float tH = 0.062;
        float dTime = fun_clock_time_d(lp / tH, true, 0) * tH;
        float mTime = 1.0 - smoothstep(0.0022 - aa, 0.0022 + aa, dTime);

        /* Altimeter meridian horizon line with live solar/lunar transit diamond */
        float barW = 0.255;
        float barY = -0.044;
        float dBar = max(abs(lp.y - barY) - 0.0007, max(-lp.x, lp.x - barW));
        float mBar = 1.0 - smoothstep(-aa, aa, dBar);
        /* Fine flight-level degree ticks along the meridian */
        float tickX = mod(lp.x, 0.032) - 0.016;
        float dTick = max(abs(tickX) - 0.0005, abs(lp.y - barY) - 0.0032);
        float mTick = (1.0 - smoothstep(-aa, aa, dTick)) * step(0.0, lp.x) * step(lp.x, barW);
        float dotX = clamp(u_Clock.w, 0.02, 0.98) * barW;
        vec2 dp = lp - vec2(dotX, barY);
        float dDia = abs(dp.x) + abs(dp.y) - 0.0055;
        float mDia = 1.0 - smoothstep(-aa, aa, dDia);
        float halo = exp(-dot(dp, dp) * 9000.0) * 0.42;

        float dH = 0.0155;
        float dDate = fun_clock_date_d((lp - vec2(0.0, -0.068)) / dH, 0) * dH;
        float mDate = 1.0 - smoothstep(0.0010 - aa, 0.0010 + aa, dDate);

        float scrim = exp(-dot((lp - vec2(0.11, -0.022)) * vec2(3.8, 9.5), (lp - vec2(0.11, -0.022)) * vec2(3.8, 9.5))) * 0.22;
        outCol = mix(outCol, mix(vec3(0.01, 0.012, 0.025), vec3(0.95, 0.94, 0.92), dayAmt), scrim * pres);
        outCol = mix(outCol, ink, (mBar * 0.36 + mTick * 0.24) * pres);
        outCol = mix(outCol, ink, mTime * 0.92 * pres);
        outCol = mix(outCol, ink, mDate * 0.78 * pres);
        outCol += acc * halo * pres * (1.0 - 0.65 * dayAmt);
        outCol = mix(outCol, acc, mDia * 0.95 * pres);
    }

    FragColor = vec4(outCol,1.);
}
