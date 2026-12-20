// Orthographic flyby. Work in planet radii, with the ring nodes along x.
float bell(float d) { return exp2(-d*d); }
float edge(float d, float w) { return smoothstep(-w, w, d); }
float ripple(float phase, float width) {
    return sin(phase)*(1.-smoothstep(1.,3.,width));
}

// Return the optical depth normal to the ring plane. Average fine divisions
// before projection, including the much smaller footprint seen from the clouds.
float ice(float r, float dr) {
    float w = max(.001, .65*dr);
    float mainBand = edge(r-1.43,w+.014)*edge(1.95-r,w);
    float outer = edge(r-2.025,w)*edge(2.37-r,w);
    float thin = edge(r-1.19,w)*edge(1.43-r,w);
    float dust = .11*thin + mainBand*(.46+.39*sin(r*9.4)) + outer*.32;
    dust *= 1.-.87*edge(.012-abs(r-2.274),w);
    dust *= 1.-.66*edge(.007-abs(r-1.775),w);
    dust *= 1.+.16*sin(51.*r)+.19*ripple(124.*r+sin(53.*r),dr*160.)
           +.22*ripple(365.*r+3.*sin(68.*r),dr*420.)+.21*ripple(790.*r,dr*790.);
    dust += .13*edge(.005-abs(r-2.46),w)+.07*edge(.003-abs(r-1.988),w);
    return dust*(.22+1.65*u_Param0.y);
}

vec3 sky(vec2 p) {
    vec3 c = vec3(.0015,.0025,.006) + vec3(.006,.009,.016)*fun_fbm(p*1.6);
    for(int i=0;i<2;i++) {
        vec2 st = p*(i==0?22.:8.) + float(i)*6.4;
        vec2 id = floor(st);
        vec2 q = fract(st)-.15-.7*fun_hash22(id);
        float h = fun_hash12(id+8.);
        float d = length(q)/(i==0?.033:.018);
        float glint = 1.;
        if (h>.9 && u_IssProx+u_MeteorPeak>0.) {
            float pulse = bell(5.*sin(.39*u_Time+id.x*2.1+id.y));
            glint += pulse*(.34*u_IssProx+.24*u_MeteorPeak);
        }
        c += glint*mix(vec3(.35,.62,1.),vec3(1.,.78,.48),fun_hash12(id+3.))
           * pow(h,20.)*(.54*bell(d)+.016*bell(d*.23));
    }
    return c;
}

void main() {
    float t = u_Time;
    float tilt = .34+.055*sin(.037*t);
    mat2 frame = mat2(cos(tilt),-sin(tilt),sin(tilt),cos(tilt));
    vec2 uv = (v_UV-.5)*vec2(u_Resolution.x/u_Resolution.y,1.);
    vec2 p = frame*(uv-vec2(.215+.063*sin(.041*t),.024*cos(.049*t))-.018*u_Parallax)
           / (.411+.022*sin(.055*t));
    float s = .145+.32*u_Param0.x+.053*sin(.063*t);
    float c = sqrt(1.-s*s);
    vec3 axis = vec3(0,c,s);
    vec3 sun = normalize(vec3(-.91,.54,-.54+1.18*u_Param0.z+.12*sin(.073*t)));
    vec3 col = sky(uv+.017*vec2(sin(.042*t),cos(.051*t)));
    float r = length(p), aa = fwidth(r);
    vec3 n = vec3(p,sqrt(max(0.,1.-r*r)));
    float light = dot(sun,n);
    float lat = dot(n,axis);
    float shadowRadius = length(n-sun*(lat/dot(axis,sun)));
    float shadow = exp(-ice(shadowRadius,fwidth(shadowRadius))/dot(axis,sun));
    if(lat>0.) shadow=1.;

    // Advect thin zonal jets at different speeds. A broad shear curl gives
    // the middle belt a long-lived oval storm.
    vec2 q = vec2(atan(n.x,c*n.z-s*n.y)+.054*t,lat*3.);
    q.x = atan(sin(q.x),cos(q.x));
    vec2 vortex = (q-vec2(.5,1.04))*vec2(4.,6.);
    float spin = 2.6*exp(-dot(vortex,vortex)*.52);
    q += (mat2(cos(spin),sin(spin),-sin(spin),cos(spin))*vortex-vortex)/vec2(4.,6.);
    vec2 flow = vec2(sin(q.x+.14*sin(7.*q.y+.18*t)),q.y);
    float cloud = fun_fbm(flow*vec2(6.,14.)+fun_noise2(flow*8.)*1.8);
    float pole = smoothstep(.90,1.,abs(lat));
    cloud = mix(cloud,.5,pole);
    float y = q.y+.072*(cloud-.5)+.014*(1.-pole)*sin(q.x*7.+q.y*13.);
    float band = .43+.18*sin(y*5.)+.11*sin(y*16.)+.28*cloud+.06*ripple(y*83.,fwidth(y)*83.);
    vec3 pigment = mix(vec3(.016,.073,.162),vec3(.29,.61,.71),smoothstep(.18,.92,band));
    pigment = mix(pigment,vec3(.82,.61,.41),.74*bell((y-.93)*3.)*(.25+cloud));
    float limb = pow(1.-n.z,3.);
    vec3 air = vec3(.21,.57,1.)*pow(max(.0,light+.19),1.6);
    vec3 globe = pigment*(max(light,0.)*shadow+.009+.048*bell(lat*2.))
               + vec3(.002,.006,.013)+air*(.24*limb+.88*bell((r-1.)*155.));
    col += air*(.94*bell((r-1.)*130.)+.21*exp(-abs(1.-r)*25.));
    col = mix(col,globe,edge(1.-r,.6*aa));

    vec3 rp = vec3(p,-p.y*c/s);
    float rr = length(rp);
    float opacity = 1.-exp(-ice(rr,fwidth(rr))/s);
    float along = min(dot(rp,sun),0.);
    float lit = smoothstep(.97,1.035,length(rp-sun*along));
    vec3 frost = mix(vec3(.39,.26,.165),vec3(1.1,.92,.72),.44+.39*sin(rr*11.)+.16*sin(rr*32.));
    frost *= .64+.19*ripple(rr*246.,246.*fwidth(rr))+.17*ripple(rr*603.,603.*fwidth(rr));
    frost *= mix(vec3(.019,.03,.052),vec3(.94,.89,.82),lit);
    float ions = u_KpNorm*(.6+.4*max(0.,-u_SolarBz));
    frost += vec3(.015,.031,.051)*ions*(.5+.5*sin(rr*15.+rp.x*3.-.36*t));
    col = mix(col,frost,opacity*max(step(0.,rp.z),edge(r-1.,.6*aa)));

    // Built-in Celestial Starlight Orrery tucked cleanly inside the open lower-right starfield
    // (leaves the dramatic tilted planet, sweeping rings, and basalt moon 100% untouched)
    if (u_BuiltinClock > .5) {
        float asp = u_Resolution.x / u_Resolution.y;
        vec2 oCenter = vec2(min(0.69, 0.5 * asp - 0.165), -0.352) + u_Parallax * vec2(-0.008, -0.006);
        vec2 oq = (uv - oCenter) / 0.098;
        float orr = length(oq);
        // Composite cleanly in deep space outside the planetary rings
        float clearOfPlanet = edge(r - 1.04, 0.04) * (1.0 - opacity * 0.85);
        if (orr < 1.50 && clearOfPlanet > 0.01) {
            float oaa = max(0.016, 1.2 / (u_Resolution.y * 0.098));
            float pres = mix(1.0, 0.68, u_ClockSubtle) * clearOfPlanet;
            float hrP = fract((mod(u_Clock.x, 12.0) + u_Clock.y / 60.0) / 12.0);
            float mnP = fract((u_Clock.y + u_Clock.z / 60.0) / 60.0);

            vec3 nebBlue = vec3(0.26, 0.58, 0.96);
            vec3 ringGold = vec3(1.04, 0.78, 0.42);
            vec3 iceStar = vec3(0.84, 0.95, 1.15);

            // Faint galactic-dust astrolabe ring + subtle inner resonance track
            float nebGlow = exp(-orr * orr * 2.4) * 0.075;
            float outerTrack = exp(-pow((orr - 0.96) / 0.038, 2.0)) * 0.24
                             + (1.0 - smoothstep(-oaa, oaa, abs(orr - 0.96) - 0.009)) * 0.44;
            float innerTrack = (1.0 - smoothstep(-oaa, oaa, abs(orr - 0.58) - 0.006)) * 0.20;
            col += nebBlue * nebGlow * pres;
            col += mix(ringGold, nebBlue, 0.42) * outerTrack * pres;
            col += ringGold * innerTrack * pres;

            // 12 ecliptic star beacons with delicate diffraction glints
            float aUp = atan(oq.x, oq.y);
            float stepA = 6.2831853 / 12.0;
            float k = round(aUp / stepA);
            float aK = k * stepA;
            bool isCard = mod(abs(k), 3.0) < 0.5;
            vec2 sPos = vec2(sin(aK), cos(aK)) * 0.96;
            vec2 sd = oq - sPos;
            float dS = length(sd);
            float starCore = 1.0 - smoothstep((isCard ? 0.044 : 0.028) - oaa, (isCard ? 0.044 : 0.028) + oaa, dS);
            float starHalo = exp(-dS * dS * (isCard ? 120.0 : 240.0));
            float spike = isCard ? (exp(-abs(sd.x) * 44.0 - abs(sd.y) * 14.0) + exp(-abs(sd.y) * 44.0 - abs(sd.x) * 14.0)) * 0.34 : 0.0;
            vec3 starCol = isCard ? ringGold * 1.12 : iceStar * 0.92;
            col += starCol * (starCore * 0.95 + starHalo * 0.34 + spike) * pres;

            // Hour orbital pointer: warm-gold solar spear + amber shepherd orb
            float hrA = hrP * 6.2831853;
            vec2 hrDir = vec2(sin(hrA), cos(hrA));
            float dHr = fun_clock_hand(oq, hrP, 0.56, 0.10, 0.052, 0.022);
            float mHr = 1.0 - smoothstep(-oaa, oaa, dHr);
            float dHrOrb = length(oq - hrDir * 0.58);
            float mHrOrb = 1.0 - smoothstep(0.068 - oaa, 0.068 + oaa, dHrOrb);
            float hrGlow = exp(-dHrOrb * dHrOrb * 80.0) * 0.45;
            col += ringGold * (mHr * 0.96 + hrGlow) * pres;
            col = mix(col, ringGold * 1.25, mHrOrb * pres);

            // Minute orbital pointer: sleek icy-diamond astrolabe needle + outer shepherd star
            float mnA = mnP * 6.2831853;
            vec2 mnDir = vec2(sin(mnA), cos(mnA));
            float dMn = fun_clock_hand(oq, mnP, 0.86, 0.14, 0.032, 0.014);
            float mMn = 1.0 - smoothstep(-oaa, oaa, dMn);
            float dMnOrb = length(oq - mnDir * 0.89);
            float mMnOrb = 1.0 - smoothstep(0.050 - oaa, 0.050 + oaa, dMnOrb);
            float mnGlow = exp(-dMnOrb * dMnOrb * 110.0) * 0.48;
            col += iceStar * (mMn * 0.98 + mnGlow) * pres;
            col = mix(col, iceStar * 1.22, mMnOrb * pres);

            // Central golden solar pivot
            float mPivot = 1.0 - smoothstep(0.060 - oaa, 0.060 + oaa, orr);
            col += ringGold * exp(-orr * orr * 110.0) * 0.40 * pres;
            col = mix(col, vec3(1.18, 0.96, 0.68), mPivot * pres);
        }
    }

    // A small, much nearer basalt moon.
    vec2 m = (p-vec2(-1.53+.27*sin(.081*t),.90+.075*cos(.072*t)))/.086;
    float d = length(m), moonAA = .63*fwidth(d);
    if(d<1.+moonAA) {
        vec3 mn = vec3(m,sqrt(max(0.,1.-d*d)));
        vec3 moon = vec3(.009,.012,.018)+vec3(.52,.42,.34)*max(0.,dot(sun,mn))
              *(.46+fun_fbm(m*4.+.06*t));
        col = mix(col,moon,edge(1.-d,moonAA));
    }

    // Classic Orbital Ring Ephemeris (upper-left starfield, matching planetary ring tilt)
    if (u_ClassicClock > .5) {
        vec2 sc = vec2(v_UV.x * u_Resolution.x / u_Resolution.y, v_UV.y);
        vec2 org = vec2(0.165, 0.835) + u_Parallax * vec2(-0.003, -0.002);
        vec2 lp = sc - org;
        float aa = 1.15 / u_Resolution.y;
        float pres = mix(1.0, 0.62, u_ClockSubtle);
        vec3 ivory = vec3(0.96, 0.94, 0.89);
        vec3 ringGold = vec3(0.92, 0.80, 0.58);

        /* Subtle tilted elliptical planetary-ring orbit echoing the ice giant */
        float tilt = 0.28;
        mat2 R = mat2(cos(tilt), -sin(tilt), sin(tilt), cos(tilt));
        vec2 ep = R * (lp - vec2(0.0, -0.008));
        vec2 er = vec2(0.138, 0.066);
        float ell = (length(ep / er) - 1.0) * min(er.x, er.y);
        float mRing = 1.0 - smoothstep(0.0006 - aa, 0.0006 + aa, abs(ell));
        float sang = 1.5707963 - (u_Clock.z / 60.0) * 6.2831853;
        vec2 sat = vec2(cos(sang) * er.x, sin(sang) * er.y);
        float dSat = length(ep - sat);
        float mSat = 1.0 - smoothstep(0.0034 - aa, 0.0034 + aa, dSat);
        float satGlow = exp(-dSat * dSat * 14000.0) * 0.55;

        float tH = 0.040;
        float dTime = fun_clock_time_d((lp - vec2(0.0, 0.006)) / tH, true, 1) * tH;
        float mTime = 1.0 - smoothstep(0.0016 - aa, 0.0016 + aa, dTime);

        float dH = 0.0128;
        float dDate = fun_clock_date_d((lp - vec2(0.0, -0.030)) / dH, 1) * dH;
        float mDate = 1.0 - smoothstep(0.0009 - aa, 0.0009 + aa, dDate);

        col = mix(col, ringGold, mRing * 0.36 * pres);
        col += ringGold * satGlow * pres;
        col = mix(col, ringGold * 1.15, mSat * 0.96 * pres);
        col = mix(col, ivory, mTime * 0.95 * pres);
        col = mix(col, mix(ivory, ringGold, 0.35), mDate * 0.80 * pres);
    }

    FragColor = vec4(col,1.);
}
