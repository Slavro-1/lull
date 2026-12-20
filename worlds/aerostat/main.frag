// A flotilla in a long blue hour. Coordinates in the drawing are y down.
const float pi = 3.14159265;
float sq(float x) { return x*x; }
float bell(float x) { return exp(-x*x); }
float cover(float d) {
    float w = max(.53,.66*fwidth(d));
    return 1.-smoothstep(-w,w,d);
}
mat2 turn(float a) { return mat2(cos(a),sin(a),-sin(a),cos(a)); }

vec3 veil(vec3 sky, vec2 p, float phase, float height, float density) {
    vec2 q = vec2(p.x*.0027,p.y*.0052)+phase;
    float large = fun_fbm(q);
    float mist = fun_fbm(q*2.3+large*2.6);
    float d = (height-p.y)*.0024 + .56-large-.34*(mist-.5);
    float edge = bell(13.*(d+.024));
    vec3 shade = mix(vec3(.042,.039,.105),vec3(.008,.013,.053),u_NightDepth);
    vec3 cloud = shade + vec3(.45,.15,.083) * (edge*.26 + exp(-5.*abs(d))*.35)
               + vec3(.076,.042,.089)*mist;
    return mix(sky,cloud,density*(1.-smoothstep(-.2,.08,d)));
}

vec3 stars(vec2 p, float pitch, float time) {
    vec2 cell = floor(p/pitch);
    vec2 seed = fun_hash22(cell);
    vec2 q = (fract(p/pitch)-.18-.64*seed)*pitch;
    float phase = seed.x*97.1;
    float radius = .4+sq(seed.y)*1.15;
    float strength = pow(seed.x,5.)*(.68+.27*sin(time*.68+phase));
    float d = length(q);
    // Different stars occupy neighbouring cells. Differentiate the
    // unwrapped coordinates to avoid streaks at cell boundaries.
    float aa = max(.5,.64*fwidth(p.x));
    float core = 1.-smoothstep(radius-aa,radius+aa,d);
    return vec3(.93,.86,1.)*strength*(.17*bell(d/4.)+.8*core);
}

vec3 skyfield(vec2 p, float t) {
    float y = smoothstep(-550.,497.,p.y+.085*p.x);
    vec3 zenith = mix(vec3(.014,.024,.096),vec3(.003,.008,.039),u_NightDepth);
    vec3 sky = mix(zenith,vec3(.12,.121,.268),y);
    float summer = .5-.5*cos(2.*pi*u_Season);
    vec3 horizon = mix(vec3(.65,.24,.153),vec3(.81,.32,.114),summer);
    sky += horizon*sq(y)*(1.-.48*u_NightDepth);
    sky += (stars(p,46.,t)+stars(p+176.,83.,t))*(1.-y);
    // Soft earthshine in the crescent's shadow.
    vec2 q = p - vec2(-391.,-178.+22.*u_Tide);
    float d = length(q);
    sky += vec3(.26,.19,.2)*bell(d/232.);
    sky += vec3(.39,.29,.18)*bell(d/103.);
    float cut = length(q-vec2(29.,-27.))-79.;
    float crescent = cover(max(d-77.,-cut));
    sky = mix(sky,sky*.53+vec3(.017,.022,.052),cover(d-77.));
    sky += vec3(1.85,1.35,.74)*crescent;
    float height = 330.-245.*u_Param0.z;
    sky = veil(sky,p-vec2(t*2.6,0.),19.,height,.72);
    return sky;
}

// A section through a fluted envelope. Longitude follows the changing
// radius of each parallel, so the stitching stays attached as it turns.
vec3 silk(vec3 sky, vec2 p, float seed, float t, float heat) {
    float h = p.y/(p.y<0. ? 236. : 294.);
    float width = 224.*sqrt(max(.00001,1.-h*h))*(1.-.62*smoothstep(0.,1.,h));
    float x = clamp(p.x/width,-1.,1.);
    float z = sqrt(max(0.,1.-x*x));
    float longitude = asin(x);
    float panels = (longitude + .097*sin(t*.135+seed)+seed)*12./pi;
    float u = fract(panels);
    float spacing = max(.01,width*z*pi/12.);
    float resolved = 1.-smoothstep(.27,.78,fwidth(panels));
    float lobe = sin(pi*u)*resolved;
    float edge = min(u,1.-u)*spacing;
    float d = max(abs(p.x)-width+4.*(1.-lobe),max(-236.-p.y,p.y-269.));
    float strength = cover(d);
    float band = p.y + 14.*x*x;
    float stripe = mod(floor(panels),4.);
    float ivory = float(stripe==0. || stripe==3.);
    if (seed>1.) ivory = .15+.43*mod(stripe,2.);
    ivory = mix(.5,ivory,resolved);
    vec3 lacquer = mix(vec3(.61,.034,.022),vec3(.023,.154,.208),step(.5,fract(seed*.36)));
    vec3 cream = vec3(.88,.44,.174);
    vec3 fabric = mix(lacquer,cream,ivory*.87);
    float flame = bell((p.y-177.)/162.)*(.28+.72*z);
    float back = bell((x+.65)/.41)*bell((h+.59)/.6);
    float light = (.27+.77*z-.26*x)*(.58+.44*lobe);
    float burner = (.39+1.25*u_Param0.y)*heat;
    vec3 col = fabric*(light*(.21+back*.79)+flame*burner*1.6);
    col += vec3(1.71,.45,.048)*flame*flame*burner;
    col += vec3(.46,.26,.17)*bell((x+.91)*9.)*bell((h+.3)*1.6);
    // Indigo coronet, gilded piping and scalloped suspension net.
    float scallop = band+116.-23.*lobe;
    float skirt = 197.-band-14.*lobe;
    float trim = min(scallop,skirt);
    vec3 navy = vec3(.019,.031,.067)*(.4+1.6*light)+back*vec3(.093,.096,.12);
    col = mix(col,navy,cover(trim));
    float hem = min(abs(trim),abs(trim+7.));
    float cord = min(edge,abs(band-60.-33.*lobe));
    col *= 1.-.63*cover(cord-1.3)*resolved;
    vec3 gilt = vec3(1.,.54,.14)*(.43+.51*light+.44*flame);
    col = mix(col,gilt,cover(hem-1.38));
    col += gilt*.45*cover(abs(edge-2.1)-.61)*resolved;
    float diamond = abs(u-.5)*spacing+.48*abs(band+12.)-.26*spacing;
    if (seed<1.) {
        col = mix(col,navy,cover(diamond)*resolved);
        col += gilt*cover(abs(diamond)-1.3)*resolved;
    } else {
        col = mix(col,navy,cover(abs(band+22.)-13.));
        col += gilt*cover(abs(abs(band+22.)-12.)-1.8);
    }
    float knot = length(vec2(edge,band-60.));
    col += vec3(2.,1.,.32)*(cover(knot-3.)+bell(knot/8.)) * resolved;

    // Built-in Equatorial Navigational Silk Dial stitched directly into the hero envelope
    if (u_BuiltinClock > .5 && seed < 0.5 && z > 0.24) {
        float lon = longitude + .097 * sin(t * .135 + seed);
        vec2 dq = vec2(lon * 208.0, -(band - 10.0)); // Y-up on curved silk surface
        float dr = length(dq);
        if (dr < 122.0) {
            float pres = mix(1.0, 0.68, u_ClockSubtle);
            float hrP = fract((mod(u_Clock.x, 12.0) + u_Clock.y / 60.0) / 12.0);
            float mnP = fract((u_Clock.y + u_Clock.z / 60.0) / 60.0);

            // Warm backlit silk medallion inheriting panel fluting, seams & burner glow
            float mFace = cover(dr - 108.0);
            float dialGlow = max(burner, 0.72) * (0.48 + 0.56 * flame);
            vec3 silkDial = vec3(0.92, 0.64, 0.34) * (light * 0.58 + dialGlow * 0.82) * (0.74 + 0.28 * lobe);
            silkDial *= 1.0 - 0.22 * cover(edge - 1.6) * resolved;
            col = mix(col, silkDial, mFace * 0.92 * pres);

            // Stitched indigo compass track + double gilded piping rings
            float mRingOuter = cover(abs(dr - 108.5) - 2.6);
            float mRingTrack = cover(abs(dr - 99.0) - 5.2);
            float mRingInner = cover(abs(dr - 93.0) - 1.6);
            vec3 dialNavy = vec3(0.014, 0.022, 0.052) * (0.55 + 0.95 * light);
            vec3 dialGilt = vec3(1.15, 0.76, 0.28) * (0.58 + 0.55 * light + 0.35 * flame);
            col = mix(col, dialNavy, mRingTrack * 0.94 * pres);
            col = mix(col, dialGilt, max(mRingOuter, mRingInner) * 0.95 * pres);

            // 12 stitched gilded brass hour knots inside the indigo track
            float aUp = atan(dq.x, dq.y);
            float stepA = 2.0 * pi / 12.0;
            float k = round(aUp / stepA);
            float aK = k * stepA;
            bool isCard = mod(abs(k), 3.0) < 0.5;
            vec2 knotP = vec2(sin(aK), cos(aK)) * 84.0;
            float dKnot = length(dq - knotP) - (isCard ? 4.8 : 3.0);
            col = mix(col, dialNavy, cover(dKnot - 1.6) * 0.84 * pres);
            col = mix(col, dialGilt, cover(dKnot) * 0.96 * pres);

            // Hour hand: bold stitched deep-indigo navigational spear with gilt spine
            float dHr = fun_clock_hand(dq, hrP, 55.0, 13.0, 7.8, 3.0);
            col = mix(col, dialNavy, cover(dHr) * 0.97 * pres);
            col = mix(col, dialGilt, cover(dHr + 3.0) * 0.80 * pres);

            // Minute hand: long slender indigo & gilt celestial lance
            float dMn = fun_clock_hand(dq, mnP, 82.0, 17.0, 5.2, 1.9);
            col = mix(col, dialNavy, cover(dMn) * 0.97 * pres);
            col = mix(col, dialGilt, cover(dMn + 2.0) * 0.82 * pres);

            // Center brass compass rosette pivot
            col = mix(col, dialGilt, cover(dr - 9.5) * 0.96 * pres);
            col = mix(col, dialNavy, cover(dr - 4.4) * 0.96 * pres);
        }
    }

    col *= .93+.14*fun_noise2(p*.37);
    return mix(sky,col,strength);
}

vec3 vessel(vec3 sky, vec2 p, vec2 anchor, float scale, float seed, float t) {
    float wind = .5+.93*u_Param0.x;
    vec2 drift = vec2(72.*sin(.043*t+seed),31.*sin(.155*t+seed*7.))*wind;
    vec2 q = (p-anchor)/scale - drift - 29.*scale*u_Parallax;
    q = turn(.034*sin(.159*t+seed)*wind)*q;
    // Cull outside the plate and its halo before shading silk.
    if (abs(q.x)>390. || q.y < -313. || q.y>650.) return sky;
    vec3 before = sky;
    float heat = .62+.57*pow(.5+.5*cos(.51*t+seed*4.+sin(.21*t)),3.);
    float halo = bell(q.x/142.)*bell((q.y-174.)/165.);
    sky += vec3(.38,.094,.021)*heat*halo;
    if (q.y<277.) sky = silk(sky,q,seed,t,heat);
    if (q.y>208.) {
        vec2 uv = (q-vec2(-200.,206.))/vec2(400.,440.);
        vec4 facade = texture(u_PlateAlbedo,uv);
        vec3 lit = facade.rgb*(1.+.63*heat+.74*u_NightDepth);
        sky = mix(sky,lit,facade.a);
        float light = bell(length((q-vec2(0.,461.))*vec2(.47,1.))/52.);
        float fire = bell(length(q-vec2(0.,282.))/28.);
        sky += vec3(1.6,.47,.066)*(.115*light+heat*fire);
        float beacon = length(q-vec2(-18.,334.));
        sky += vec3(1.4,.04,.017)*bell(beacon/6.)*pow(.5+.5*cos(2.*t+seed),6.);
    }
    return mix(before,sky,.52+.48*smoothstep(.13,.87,scale));
}

// A high, distant stream of tiny pilot lights gradually comes into view.
vec3 convoy(vec2 p, float t) {
    float cycle = (p.x-8.*t)/85.;
    float n = floor(cycle);
    float seed = fun_hash12(vec2(n,7.));
    float f = .0042*(85.*n+8.*t);
    vec2 q = vec2(85.*(fract(cycle)-.5),p.y-74.-96.*sin(f)-145.*(seed-.5));
    q.y += 12.*cos(.21*t+seed*48.);
    float r = length(q);
    return vec3(1.55,.53,.13)*(bell(r/3.4)+.17*bell(r/13.))*(.32+.68*seed);
}

void main() {
    vec2 p = (v_UV-.5)*vec2(1.,-1.)*u_Resolution*1080./u_Resolution.y;
    float t = u_Time;
    vec3 col = skyfield(p,t);
    col += convoy(p,t)*smoothstep(.29,.98,u_Stillness);
    col = vessel(col,p,vec2(-826.,-19.),.19,3.6,t);
    col = vessel(col,p,vec2(-138.,192.),.155,6.7,t);
    col = vessel(col,p,vec2(546.,113.),.21,2.3,t);
    col = vessel(col,p,vec2(754.,-125.),.39,1.7,t);
    col = vessel(col,p,vec2(-585.,84.),.51,4.2,t);
    col = veil(col,p-vec2(t*6.4,14.),53.,487.-148.*u_Param0.z,.89);
    float center = clamp((u_Resolution.x/u_Resolution.y-1.)*260.,0.,207.);
    col = vessel(col,p,vec2(center,-149.),1.,.37,t);

    // Classic Gilded Airship Flight Plaque (upper-right starry twilight sky)
    if (u_ClassicClock > .5) {
        float asp = u_Resolution.x / u_Resolution.y;
        vec2 sc = vec2(v_UV.x * asp, v_UV.y);
        vec2 sway = vec2(0.0025 * sin(t * 0.35), 0.0018 * cos(t * 0.28));
        vec2 org = vec2(asp - 0.064, 0.874) + sway + u_Parallax * vec2(-0.004, -0.002);
        vec2 lp = sc - org;
        float aa = 1.15 / u_Resolution.y;
        float pres = mix(1.0, 0.62, u_ClockSubtle);
        vec3 cream = vec3(1.00, 0.93, 0.80);
        vec3 gilt = vec3(0.98, 0.74, 0.42);

        float tH = 0.058;
        float dTime = fun_clock_time_d(lp / tH, true, 2) * tH;
        float mTime = 1.0 - smoothstep(0.0021 - aa, 0.0021 + aa, dTime);

        /* Delicate lantern-brass compass bracket & glowing ember pin */
        float barW = 0.235;
        float barY = -0.042;
        float dBar = max(abs(lp.y - barY) - 0.0007, max(-lp.x - barW, lp.x));
        float mBar = 1.0 - smoothstep(-aa, aa, dBar);
        float dCapL = length(lp - vec2(-barW, barY)) - 0.0026;
        float dCapR = length(lp - vec2(0.0, barY)) - 0.0026;
        float mCaps = 1.0 - smoothstep(-aa, aa, min(dCapL, dCapR));
        float glow = exp(-dot(lp - vec2(-barW * 0.5, -0.015), lp - vec2(-barW * 0.5, -0.015)) * 18.0) * 0.09;

        float dH = 0.015;
        float dDate = fun_clock_date_d((lp - vec2(0.0, -0.065)) / dH, 2) * dH;
        float mDate = 1.0 - smoothstep(0.00095 - aa, 0.00095 + aa, dDate);

        col += vec3(0.45, 0.22, 0.08) * glow * pres;
        col = mix(col, gilt, (mBar * 0.52 + mCaps * 0.85) * pres);
        col = mix(col, cream, mTime * 0.94 * pres);
        col = mix(col, mix(cream, gilt, 0.38), mDate * 0.82 * pres);
    }

    FragColor = vec4(col,1.);
}
