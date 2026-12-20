// Macro view, in millimetre-like design units with y down.
const float tau = 6.28318530718;
const float pitch = tau/11.;
float sq(float x) { return x*x; }
float gauss(float x) { return exp(-x*x); }
float cover(float d) {
    float w = max(.48,.64*fwidth(d));
    return 1.-smoothstep(-w,w,d);
}
mat2 turn(float a) { return mat2(cos(a),sin(a),-sin(a),cos(a)); }
vec3 film(float x) {
    vec3 c = .5+.5*cos(x + vec3(.2,2.35,4.32) + 3.*u_Param0.y);
    return .06 + c*c;
}

// Collimated pool of light behind the diaphragm, with out-of-focus
// images of small emitters on the far side of the lens.
vec3 pupil(vec2 p, float t, float opening) {
    vec2 q = p - vec2(34.*cos(t),26.*sin(.71*t)) - 18.*u_Parallax;
    float r = length(q);
    vec3 c = vec3(.07,.18,.24) + vec3(1.85,.84,.29)*gauss(r/132.);
    for(int i=0;i<7;i++) {
        float n = float(i);
        vec2 center = turn(n*2.4+t*.27)*vec2(79.+n*17.,0.);
        float d = length(q-center) - 32. - 15.*cos(n*3.+t);
        c += film(n*1.35)*(.18*(1.-smoothstep(-13.,9.,d))+.09*gauss(d/6.));
    }
    float quiet = smoothstep(.48,.96,u_Stillness);
    float a = atan(q.y,q.x+.001);
    float ray = abs(sin(5.5*a))*r;
    c += quiet*vec3(3.,2.24,1.68)*(gauss(r/12.)+gauss(ray/2.4)*exp(-r/95.));
    return c * (.19+1.38*u_Param0.z) * (.59+.41*gauss(r/opening));
}

vec3 aperture(vec2 p, float r, float angle, float opening, float t) {
    // Each leaf pivots around a fixed pin on the barrel. Find its edge
    // by intersecting this radius with a tangent, then curl the tip.
    float pivot = asin(opening/348.);
    float a = angle - pivot;
    float limiting = opening/cos(.5*pitch);
    float seam = acos(opening/max(r,limiting))-.00058*max(0.,r-limiting);
    float u = fract((a-seam)/pitch);
    float span = r*pitch;
    float edge = min(u,1.-u)*span;
    float face = a - pitch*round(a/pitch);
    float hole = r*cos(face)-opening;
    float normal = angle - seam - u*pitch;
    vec2 brush = turn(-normal)*p;
    float textureLine = fun_noise2(brush*vec2(.39,.009));
    float soft = .5+.5*cos(normal+1.27+.34*sin(t));
    float light = .13+.47*soft+.53*gauss((soft-.72)*5.);
    float grain = .89+.16*textureLine+.09*fun_hash12(floor(p));
    vec3 blade = vec3(.083,.103,.132)*light*grain*(.63+.43*u);
    blade *= 1.-.67*exp(-u*span*.091);
    blade *= 1.-.8*cover(edge-.91);
    blade += vec3(.21,.22,.22)*light*gauss(((1.-u)*span-1.95)/1.04);
    blade *= 1.-.84*smoothstep(208.,326.,r);
    blade += vec3(.94,.61,.35)*(.21*exp(-.085*abs(hole))+.61*cover(abs(hole)-1.15));
    return mix(blade,pupil(p,t,opening),cover(hole));
}

// Soft-box reflections on nested coated surfaces. Each arc has its own
// center of curvature, spectral dispersion and focus.
vec3 glass(vec2 p, float r, float a, float t) {
    vec2 offset = vec2(54.*sin(.79*t),36.*cos(.53*t))+28.*u_Parallax;
    vec2 q = p-offset;
    float b = length(q);
    vec3 c = film(3.6+.015*r+.5*sin(a+t))*.042;
    float outer = smoothstep(250.,351.,r);
    c += film(.021*r+.4*sin(t))*.32*outer*(.6+.4*cos(a*2.+t));
    float phi = a+.27*sin(t*.69);
    float mask = smoothstep(.55,.96,cos(phi+2.12));
    c += vec3(.26,.58,.68)*mask*gauss((b-263.)/37.);
    c += film(.044*b)*mask*.56*gauss((b-274.)/6.);
    c += film(.028*b)*.26*gauss((b-229.)/2.8)*smoothstep(.0,.94,cos(phi-1.));
    vec2 softbox = turn(.65+.21*sin(t))*q;
    float strip = fun_sd_rounded_box(softbox+vec2(15.,215.+sq(softbox.x)*.0017),
                                    vec2(98.,15.),10.);
    c += vec3(.38,.6,.74)*(.58*gauss(max(strip,0.)/8.)+.14*gauss(strip/26.));
    for(int i=0;i<4;++i) {
        float n = float(i);
        float d = length(q+offset*(1.9+n*.75)+vec2(104.,-120.)*(1.-.32*n));
        c += film(1.7*n+.4)*(.18*gauss(d/(9.+n*5.))+.31*gauss((d-12.-n*6.)/3.));
    }
    return c*(.56+.28*u_Param0.z+.24*u_NightDepth);
}

vec3 barrel(vec2 p, float r, float a, float focus, float t) {
    float steel = .48+.38*cos(a+2.2)+.19*cos(3.*a-.9+.25*sin(t));
    float lobe = gauss(4.*sin(a+.74+.19*sin(t)));
    float light = .09+.85*steel+.51*lobe;
    float brush = .87+.17*fun_noise2(vec2(.61*r,0.))+.1*fun_hash12(floor(p));
    vec3 metal = vec3(.19,.22,.25)*max(.06,light)*brush;
    vec3 col = metal*.18;
    // Internal light traps and two raised collars around the front glass.
    float groove = .5+.5*cos((r-350.)*1.33);
    if (r<384.) col *= .26+.82*groove;
    if (r>424.) col = metal*.49;
    if (r>457.) {
        float knurl = cos((a-focus)*312.);
        float resolved = 1.-smoothstep(2.,4.,312.*fwidth(p.x)/r);
        col = metal*(.43+.36*knurl*resolved)*(.5+.5*smoothstep(461.,467.,r));
    }
    col *= 1.-.95*smoothstep(477.,495.,r);
    col *= 1.-.84*cover(min(abs(r-423.)-1.8,abs(r-458.)-1.4));
    col += metal*(3.2*gauss((r-385.)/1.7)+2.6*gauss((r-426.)/1.3)
           +3.7*gauss((r-456.)/1.4)+2.8*gauss((r-479.)/2.4));
    col += vec3(1.,.23,.053)*(.18+.77*light)*cover(abs(r-388.5)-1.3);
    if (u_BuiltinClock > .5) {
        // 12 stationary engraved champagne-white indices on the fixed inner bezel
        float idxA = a + 1.5707963;
        float stepA = tau / 12.0;
        float modA = mod(idxA + stepA * 0.5, stepA) - stepA * 0.5;
        float arcD = abs(modA) * r;
        bool isCard = abs(sin(idxA * 2.0)) < 0.08;
        float r0 = isCard ? 360.0 : 365.0;
        float r1 = 380.0;
        float hw = isCard ? 2.1 : 1.25;
        float dIdx = max(arcD - hw, max(r0 - r, r - r1));
        float mIdx = cover(dIdx);
        col = mix(col, vec3(.94, .89, .78) * (.55 + .45 * light), mIdx * mix(.92, .62, u_ClockSubtle));
    }
    vec2 uv = (r>424. ? turn(-focus)*p : p)/1024.+.5;
    vec2 dx = vec2(fwidth(p.x),0.)/1024.;
    float ink = textureGrad(u_PlateAlbedo,uv,dx,dx.yx).r;
    col += vec3(.86,.84,.75)*ink*(.22+.55*light);
    float index = length(p+vec2(0.,419.));
    col = mix(col,vec3(1.1,.032,.008),cover(index-2.7));
    // Four countersunk, slotted titanium fasteners.
    float h = atan(abs(p.y),abs(p.x)+.001)-.315;
    vec2 screw = vec2(r*cos(h)-406.,r*sin(h));
    float d = length(screw);
    col *= 1.-.96*cover(d-8.);
    col += metal*(2.+screw.x*.24)*cover(d-6.)*(1.-cover(abs(screw.y)-1.25));
    return col;
}

void main() {
    vec2 p = (v_UV-.5)*u_Resolution*vec2(1.,-1.)*(1080./min(u_Resolution.y,u_Resolution.x));
    p.x -= min(98., max(0.,u_Resolution.x/u_Resolution.y-1.)*147.);
    float t = u_Time*.19;
    float r = length(p);
    float a = atan(p.y,p.x+.001);
    float flux = .69*sin(t)+.31*sin(.61*t+.8);
    float opening = 143.+109.*u_Param0.x*flux + 12.*u_AudioActive*clamp(u_Energy,0.,1.);
    float shadow = length(p-vec2(63.,89.));
    float matte = .18+.63*gauss(length(p+vec2(460.,320.))/636.);
    vec3 col = vec3(.055,.082,.103)*matte*(.86+.24*fun_hash12(floor(p)));
    col *= (.12+.88*smoothstep(390.,620.,shadow))*(.27+.73*smoothstep(478.,509.,r));
    if (r<501.) {
        float focusAngle = (u_BuiltinClock > .5) ? 0.0 : .63*flux;
        vec3 body = barrel(p,r,a,focusAngle,t);
        if (r<356.) {
            vec3 lens = aperture(p,r,a,opening,t);
            lens *= 1.-smoothstep(302.,328.,r);
            if (u_BuiltinClock > .5) {
                // Optical rangefinder reticle hands inside the lens, beneath coated glass reflections
                vec2 q = vec2(p.x, -p.y);
                float pres = mix(1.0, 0.65, u_ClockSubtle);
                float hrP = fract((mod(u_Clock.x, 12.0) + u_Clock.y / 60.0) / 12.0);
                float mnP = fract((u_Clock.y + u_Clock.z / 60.0) / 60.0);

                // Calibrated reticle ring + 60 fine minute ticks + 12 cardinal/hour pips
                float dRing = abs(r - 294.0) - 0.85;
                float aUp = atan(q.x, q.y);
                float mStep = tau / 60.0;
                float kTick = round(aUp / mStep);
                float mMod = aUp - kTick * mStep;
                bool isHr = mod(abs(kTick), 5.0) < 0.5;
                bool isCard = mod(abs(kTick), 15.0) < 0.5;
                float dMinTick = max(abs(mMod) * r - (isCard ? 2.4 : (isHr ? 1.6 : 0.85)),
                                     max((isCard ? 269.0 : (isHr ? 277.0 : 284.0)) - r, r - 294.0));
                float mTrack = max(cover(dRing) * 0.28, cover(dMinTick) * (isHr ? 0.86 : 0.42));
                vec3 reticleInk = vec3(0.92, 0.90, 0.84);
                lens = mix(lens, reticleInk, mTrack * pres);

                // Subtle cast shadow onto aperture blades behind the hands
                vec2 qs = q - vec2(5.0, -7.0);
                float dHrS = fun_clock_hand(qs, hrP, 182.0, 30.0, 8.6, 3.0);
                float dMnS = fun_clock_hand(qs, mnP, 266.0, 42.0, 5.4, 1.8);
                float shadowM = max(1.0 - smoothstep(-2.0, 14.0, dHrS), 1.0 - smoothstep(-2.0, 12.0, dMnS));
                lens *= 1.0 - 0.56 * shadowM * pres;

                // Hour hand: deep brushed bronze-gold optical rangefinder pointer
                float dHr = fun_clock_hand(q, hrP, 182.0, 30.0, 8.4, 2.8);
                float mHr = cover(dHr);
                float mHrOutline = cover(dHr - 1.4) * (1.0 - mHr);
                float hrCore = cover(dHr + 2.3);
                vec3 goldHand = mix(vec3(0.72, 0.46, 0.14), vec3(0.96, 0.78, 0.42), 0.35 + 0.65 * hrCore);
                lens = mix(lens, vec3(0.06, 0.05, 0.04), mHrOutline * 0.72 * pres);
                lens = mix(lens, goldHand, mHr * 0.96 * pres);

                // Minute hand: long razor-crisp silver-ivory rangefinder needle
                float dMn = fun_clock_hand(q, mnP, 266.0, 42.0, 4.8, 1.5);
                float mMn = cover(dMn);
                vec3 ivoryHand = mix(vec3(0.76, 0.80, 0.84), vec3(0.98, 0.97, 0.94), cover(dMn + 1.3));
                lens = mix(lens, ivoryHand, mMn * 0.96 * pres);

                // Center anodized brass & sapphire-black reticle hub
                float mCap = cover(r - 12.5);
                float mCore = cover(r - 5.2);
                lens = mix(lens, vec3(0.88, 0.70, 0.36), mCap * pres);
                lens = mix(lens, vec3(0.06, 0.08, 0.11), mCore * pres);
            }
            lens += glass(p,r,a,t);
            lens *= 1.-.94*smoothstep(322.,351.,r);
            lens += vec3(.2,.57,.7)*gauss((r-346.)/1.6)*sq(sin(a+.6));
            body = mix(body,lens,cover(r-352.));
        }
        col = mix(col,body,cover(r-494.));
    }

    // Classic Etched Optical Rangefinder Scale (upper-left matte atelier tabletop)
    if (u_ClassicClock > .5) {
        vec2 sc = vec2(v_UV.x * u_Resolution.x / u_Resolution.y, v_UV.y);
        vec2 org = vec2(0.062, 0.868) + u_Parallax * vec2(-0.003, -0.002);
        vec2 lp = sc - org;
        float aa = 1.15 / u_Resolution.y;
        float pres = mix(1.0, 0.62, u_ClockSubtle);
        vec3 etch = vec3(0.92, 0.94, 0.96);
        vec3 coat = vec3(0.56, 0.92, 0.76);
        vec3 amber = vec3(0.95, 0.58, 0.24);

        float tH = 0.056;
        float dTime = fun_clock_time_d(lp / tH, true, 0) * tH;
        float mTime = 1.0 - smoothstep(0.0019 - aa, 0.0019 + aa, dTime);

        /* Leica/Zeiss-style calibrated optical focus scale + glowing emerald second vernier */
        float barW = 0.238;
        float barY = -0.042;
        float dBar = max(abs(lp.y - barY) - 0.00065, max(-lp.x, lp.x - barW));
        float mBar = 1.0 - smoothstep(-aa, aa, dBar);
        float stepX = barW / 30.0;
        float tx = mod(lp.x + stepX * 0.5, stepX) - stepX * 0.5;
        bool maj = mod(floor(lp.x / stepX + 0.5), 5.0) < 0.5;
        float dTick = max(abs(tx) - 0.0005, abs(lp.y - (barY + (maj ? 0.0036 : 0.002))) - (maj ? 0.0036 : 0.002));
        float mTick = (1.0 - smoothstep(-aa, aa, dTick)) * step(-0.001, lp.x) * step(lp.x, barW + 0.001);

        /* Center reference diamond + live sweeping optical second index */
        float dIdx = abs(lp.x - barW * 0.5) + abs(lp.y - (barY - 0.006)) - 0.0028;
        float mIdx = 1.0 - smoothstep(-aa, aa, dIdx);
        float sx = (u_Clock.z / 60.0) * barW;
        float dSec = length(lp - vec2(sx, barY));
        float mSec = 1.0 - smoothstep(0.0032 - aa, 0.0032 + aa, dSec);
        float sGlow = exp(-dSec * dSec * 14000.0) * 0.50;

        float dH = 0.0145;
        float dDate = fun_clock_date_d((lp - vec2(0.0, -0.068)) / dH, 0) * dH;
        float mDate = 1.0 - smoothstep(0.00095 - aa, 0.00095 + aa, dDate);

        col = mix(col, etch, (mBar * 0.34 + mTick * 0.42) * pres);
        col = mix(col, amber, mIdx * 0.90 * pres);
        col += coat * sGlow * pres;
        col = mix(col, coat, mSec * 0.96 * pres);
        col = mix(col, etch, mTime * 0.94 * pres);
        col = mix(col, etch, mDate * 0.76 * pres);
    }

    FragColor = vec4(col,1.);
}
