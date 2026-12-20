// Optical sections through a drifting cluster of sea gooseberries.
// Local Y runs from the tentacle bulbs towards the aboral pole.
const float TAU = 6.2831853;
float shimmer = 0.;

float soft(float x) { return exp2(-x*x); }

vec3 spectrum(float a) {
    vec3 h = .5+.5*cos(a+vec3(.0,4.19,2.09));
    return h*h + vec3(.04,.095,.17);
}

// Project the nearest of eight meridians, then lay the little transverse
// paddles along it. A second, attenuated image is visible through the far wall.
vec3 combs(vec2 p, float z, float turn, float t, float px, float back) {
    float az = atan(p.x,z);
    float row = floor((az-turn)*8./TAU+.5);
    float angle = row*TAU/8.+turn;
    float around = (az-angle)*max(.05,length(vec2(p.x,z)));
    float latitude = asin(clamp(p.y,-.999,.999));
    float path = latitude + .23*around + .6*around*around;
    float wave = path*12. - t*1.58 + angle*2.;
    float fade = 1.-smoothstep(.94,1.32,abs(latitude));
    float footprint = px/max(abs(z),.15);
    float scale = sqrt(.00049 + footprint*footprint);
    float canal = soft(around/scale)*.022/scale;
    float rail = soft((abs(around)-.038)/(.009+footprint));
    float width = soft(around/.064);
    float phase = (path+.018*sin(wave))*37.;
    float bars = mix(.4,.5+.5*cos(TAU*phase),1.-smoothstep(.15,.54,37.*footprint));
    float glint = .5+.5*cos(wave);
    vec3 iridescence = spectrum(wave*.58 + angle*4. + 1.5*sin(path*3.+t*.32));
    vec3 edge = vec3(.11,.69,1.)*(.24*canal+.086*rail+.06*width);
    vec3 cilia = mix(vec3(.19,.74,1.),iridescence,u_Param0.y)
               * (bars*bars+.13)*(.27+1.47*glint*glint)*width;
    return fade*(edge + cilia*(.6+1.3*u_Param0.y)) * back;
}

vec3 jelly(vec2 p, float t, float seed, float px, float still) {
    vec3 c = vec3(0.);
    float pulse = sin(t*.83+seed);
    float flex = .18*sin(t*.52+seed);
    p.x -= .047*sin(t*.66+seed+p.y*2.3);

    // Two extended fishing threads with an uneven fringe of fine side branches.
    float trail = -.34-p.y;
    if (trail > 0. && trail < 4.2) {
        for (int i=0; i<2; ++i) {
            float side = i==0 ? -1. : 1.;
            float f = seed+2.7*side;
            float a = 3.3*trail-t*.67+f;
            float x = side*(.215+.128*trail) + trail*(.12*sin(a*.57)+.09*sin(a)+flex);
            float dx = p.x-x;
            float w = .0047+px;
            float s = trail*17.+.52*sin(5.*trail+f);
            float fringe = fract(s);
            float thread = soft(dx/w)*.005/w + .085*soft(dx/.031);
            float barb = soft((dx*side+.085*fringe*fringe)/(.003+px))
                       * (1.-fringe)*smoothstep(.36,.94,trail);
            float sparkle = soft((fringe-.22)/.19)*soft(dx/(.01+px));
            float light = .54+.46*sin(a*1.3+1.8*trail);
            float mask = smoothstep(0.,.28,trail)*(1.-smoothstep(1.2,3.1+.46*side,trail));
            c += vec3(.18,.62,.91) * mask * ((.36*thread+.09*barb)*(.5+light)
               + (.11+.73*still)*sparkle*light*light);
        }
    }

    p.y *= .87+.014*pulse;
    p.x /= .81+.069*p.y-.021*pulse+.035*sin(p.y*4.+t*.7+seed);
    float r = length(p);
    float d = r-1.;
    float aa = max(.0035,px*1.45);
    float rim = soft(d/aa)*(.004/aa) + .28*soft(d/.027);
    vec3 aqua = vec3(.11,.73,.94);
    c += aqua * (rim*(.48+.38*sin(6.*p.x+3.*p.y+seed)) + .021*soft(d/.15));
    if (d < 0.) {
        float z = sqrt(max(0.,1.-r*r));
        float turn = seed + .14*sin(t*.35+seed)+.085*t+.21*p.y;
        vec3 body = combs(p, z,turn,t,px,1.) + combs(p,-z,turn,t,px,.19);
        if (u_TouchEnergy > .001) {
            // Light travels along the combs, leaving the bell translucent.
            body += body*vec3(.17,.62,.51)*shimmer*(.7+.3*cos(14.*p.y-5.*t));
        }
        // Translucent stomach and the two looped sheaths behind the combs.
        float y = p.y+.17;
        float sac = length(vec2(p.x*4.6,y*1.62));
        float flute = abs(p.x)-.28*(1.-y*y)+.082*cos(5.*y+.3*pulse);
        body += vec3(.44,.31,.73)*(.18*soft(sac)+.17*soft((sac-1.)/.078));
        body += aqua*(.21*soft(flute/.018)+.17*soft(flute/.053))*soft((y+.13)*1.85);
        body += vec3(.58,.82,1.)*(.19*soft(p.x/.026)*soft(y*1.52)
              + .55*soft(length((vec2(abs(p.x),p.y)-vec2(.218,-.34))*vec2(22.,10.))));
        float veins = sin(61.*r+3.*sin(5.*p.x+6.*p.y+t*.46));
        body += aqua*(.018+.089*pow(1.-z,2.)*(1.+.41*veins));
        // Bioluminescent wake along the two inner canals as the room settles.
        float wake = .5+.5*cos(9.*p.y+t*1.64);
        body += vec3(.025,1.,.63)*still*soft(flute/.08)*soft(y*1.55)*(.09+.57*wake*wake);
        c += body*smoothstep(0.,aa*2.,-d);
    }
    return c;
}

// Dedicated aboral polar-view ctenophore anatomy for the hero swimmer in Built-in mode.
// Keeps translation, gentle breathing pulse, spectral palette, tissue translucency & trailing filaments,
// while locking its 12 radial comb canals upright so time reads instantaneously.
vec3 polarJelly(vec2 p, float t, float seed, float px, float still) {
    vec3 c = vec3(0.);
    float pres = mix(1.0, 0.68, u_ClockSubtle);
    float pulse = sin(t * .83 + seed);
    float flex = .14 * sin(t * .52 + seed);

    // Delicate peripheral fishing threads drifting down below the circular bell
    float trail = -.68 - p.y;
    if (trail > 0. && trail < 3.4) {
        for (int i = 0; i < 2; ++i) {
            float side = i == 0 ? -1. : 1.;
            float f = seed + 2.7 * side;
            float a = 3.1 * trail - t * .62 + f;
            float x = side * (.34 + .12 * trail) + trail * (.11 * sin(a * .57) + .08 * sin(a) + flex);
            float dx = p.x - x;
            float w = .0048 + px;
            float thread = soft(dx / w) * .005 / w + .075 * soft(dx / .030);
            float mask = smoothstep(0., .28, trail) * (1. - smoothstep(1.1, 2.9 + .4 * side, trail));
            c += vec3(.16, .60, .92) * mask * thread * (.55 + .45 * sin(a * 1.3 + 1.6 * trail));
        }
    }

    vec2 bp = p / (1.0 + 0.022 * pulse);
    float r = length(bp);
    float d = r - 1.0;
    float aa = max(.0038, px * 1.45);
    vec3 aqua = vec3(.11, .73, .94);
    float rim = soft(d / aa) * (.0042 / aa) + .28 * soft(d / .028);
    c += aqua * (rim * (.52 + .36 * sin(7. * bp.x + 4. * bp.y + seed)) + .024 * soft(d / .16));

    if (d < 0.06) {
        float z = sqrt(max(0., 1. - min(r * r, 1.0)));
        float aUp = atan(bp.x, bp.y); // 0 at 12 o'clock, clockwise
        vec3 body = vec3(0.);

        // Translucent gelatinous bell veil & radial concentric tissue folds
        float veins = sin(44. * r + 2.2 * sin(6. * aUp + t * .42));
        body += aqua * (.032 + .115 * pow(1. - z, 2.2) * (1. + .36 * veins));
        body += vec3(.24, .18, .48) * .16 * soft(r * 1.55);

        // 12 radial comb-row meridians terminating at 12 bioluminescent peripheral light organs
        float step12 = TAU / 12.0;
        float k = round(aUp / step12);
        float aK = k * step12;
        float dAng = abs(aUp - aK) * max(r, 0.08);
        bool is12 = abs(k) < 0.5;
        bool isCard = mod(abs(k), 3.0) < 0.5;

        // Subtle iridescent cilia paddles travelling outward along all 12 faint meridians
        float ciliaWave = .5 + .5 * cos(r * 28.0 - t * 2.2 + aK * 2.0);
        vec3 irid = spectrum(r * 5.0 - t * 0.75 + aK * 2.0);
        float radialLine = soft(dAng / (.011 + px)) * smoothstep(0.14, 0.25, r) * (1. - smoothstep(0.82, 0.94, r));
        body += mix(aqua, irid, u_Param0.y * 0.75) * radialLine * (.18 + .26 * ciliaWave);

        // 12 glowing peripheral statocyst light organs (12 o'clock golden-amber beacon)
        vec2 orgP = vec2(sin(aK), cos(aK)) * 0.855;
        float dOrg = length(bp - orgP);
        float orgRad = is12 ? 0.056 : (isCard ? 0.042 : 0.028);
        float mOrg = 1.0 - smoothstep(orgRad - aa * 1.6, orgRad + aa * 1.6, dOrg);
        float gOrg = exp(-dOrg * dOrg * (isCard ? 160.0 : 320.0));
        vec3 orgCol = is12 ? vec3(1.15, 0.68, 0.26) : (isCard ? vec3(0.76, 0.96, 1.05) : vec3(0.32, 0.82, 0.98));
        body += orgCol * (mOrg * 0.92 + gOrg * 0.44) * pres;

        // Two luminous active radial canals indicating Hour & Minute
        float hrP = fract((mod(u_Clock.x, 12.0) + u_Clock.y / 60.0) / 12.0);
        float mnP = fract((u_Clock.y + u_Clock.z / 60.0) / 60.0);

        // Hour canal: warm magenta-gold bioluminescent primary meridian
        float dHr = fun_clock_hand(bp, hrP, 0.55, 0.09, 0.054, 0.024);
        float mHr = 1.0 - smoothstep(-aa * 1.4, aa * 1.4, dHr);
        float gHr = exp(-max(0.0, dHr) * 14.0);
        float hrWave = 0.78 + 0.28 * cos(r * 22.0 - t * 2.4);
        vec3 hrCol = mix(vec3(1.05, 0.42, 0.72), vec3(1.18, 0.84, 0.44), smoothstep(0.0, 0.55, r));
        body += hrCol * (mHr * 0.96 * hrWave + gHr * 0.46) * pres;

        // Minute canal: long razor-bright cyan-diamond bioluminescent comb meridian
        float dMn = fun_clock_hand(bp, mnP, 0.82, 0.12, 0.036, 0.015);
        float mMn = 1.0 - smoothstep(-aa * 1.4, aa * 1.4, dMn);
        float gMn = exp(-max(0.0, dMn) * 18.0);
        float mnWave = 0.82 + 0.24 * cos(r * 28.0 - t * 3.1);
        vec3 mnCol = mix(vec3(0.28, 0.96, 1.00), vec3(0.92, 0.99, 1.00), mMn * 0.75);
        body += mnCol * (mMn * 0.98 * mnWave + gMn * 0.44) * pres;

        // Central translucent statocyst nucleus
        float mCore = 1.0 - smoothstep(0.088 - aa * 1.5, 0.088 + aa * 1.5, r);
        float mInner = 1.0 - smoothstep(0.038 - aa * 1.5, 0.038 + aa * 1.5, r);
        body = mix(body, vec3(0.45, 0.92, 1.00) * 1.05, mCore * 0.88 * pres);
        body = mix(body, vec3(1.00, 0.96, 0.88), mInner * 0.95 * pres);

        if (u_TouchEnergy > .001) {
            body += body * vec3(.17, .62, .51) * shimmer * (.7 + .3 * cos(14. * r - 5. * t));
        }
        c += body * smoothstep(-aa * 2.0, aa * 3.0, -d);
    }
    return c;
}

vec3 swimmer(vec2 p, vec2 center, float size, float roll, float seed, float t, float px) {
    float tide = u_Tide;
    float still = smoothstep(.06,.96,u_Stillness);
    center += vec2(.047*sin(.27*t+seed)+.046*tide,
                   .066*sin(.33*t+seed*3.)+.081*tide);
    if (u_BuiltinClock > .5 && abs(seed - 5.0) < 0.1) {
        vec2 q = (p - center) / (size * 1.12);
        if (abs(q.x) > 1.8 || q.y > 1.4 || q.y < -4.2) return vec3(0.);
        return polarJelly(q, t, seed, px / (size * 1.12), still);
    }
    roll += .083*sin(.41*t+seed)+.12*tide;
    vec2 q = (p-center)/size;
    q = mat2(cos(roll),sin(roll),-sin(roll),cos(roll))*q;
    if (abs(q.x)>2.65 || q.y>1.64 || q.y< -4.7) return vec3(0.);
    return jelly(q,t,seed,px/size,still);
}

float snow(vec2 p, float t, float scale, float blur, float seed) {
    vec2 cell = scale*(p-vec2(.008,.012)*t)+seed;
    cell.x += .29*sin(p.y*5.+.3*t+seed);
    vec2 h = fun_hash22(floor(cell));
    vec2 q = fract(cell)-.5-.7*(h-.5);
    float light = .66+.34*sin(t*.69+h.x*38.);
    float r = blur*(.38+.62*h.y);
    return soft(length(q)/r)*light*h.x*h.x * smoothstep(h.y,h.y+.16,u_Param0.z+.16);
}

void main() {
    vec2 p = (v_UV-.5) * vec2(u_Resolution.x/u_Resolution.y,1.);
    float px = fwidth(p.y);
    float t = u_Time*(.17+.43*u_Param0.x);
    p.x += .144*(1.-smoothstep(.58,1.39,u_Resolution.x/u_Resolution.y));
    p -= .012*u_Parallax;
    float depth = 1.+.22*u_Tide;
    float x = p.x-.37*p.y;
    float rays = fun_noise2(vec2(8.*x+t*.12,t*.14))
               + .39*fun_noise2(vec2(27.*x-t*.19,t*.21));
    vec3 c = vec3(.002,.006,.021) + vec3(.002,.045,.074)
           * soft((p.x-.16)*1.66)*exp2(2.85*p.y)*(.46+.52*rays)*depth;
    c += vec3(.037,.013,.064)*soft(length(p-vec2(-.38,-.26))*3.);
    c += vec3(.28,.75,1.)*(.47*snow(p,t,17.,.029,7.)+.26*snow(p,t,9.,.023,15.)
                          +.065*snow(p,t,4.7,.062,41.));
    if (u_TouchEnergy > .001) {
        // The eddy advects the bells and their trailing threads together.
        vec2 offset = (v_UV-u_TouchUV)*u_Resolution/u_Resolution.y;
        float r2 = dot(offset,offset);
        float curl = u_TouchEnergy*exp(-22.*r2);
        p -= .13*curl*vec2(-offset.y,offset.x);
        shimmer = .5*curl+.5*u_TouchEnergy*soft((sqrt(r2)-u_Touch.z)*8.);
    }
    c += .19*swimmer(p,vec2(-.24,.265),.054,.64,1.,t,px);
    c += .29*swimmer(p,vec2(.64,-.22),.072,.46,4.,t,px);
    c += .13*swimmer(p,vec2(.74,.27),.04,-.16,7.,t,px);
    c += .73*swimmer(p,vec2(-.427,-.115),.144,.39,2.,t,px);
    c += swimmer(p,vec2(.209,.093),.237,-.53,5.,t,px);

    // Classic Bioluminescent Abyssal Comb-Ring Timepiece (upper-left deep ocean)
    if (u_ClassicClock > .5) {
        vec2 sc = vec2(v_UV.x * u_Resolution.x / u_Resolution.y, v_UV.y);
        vec2 drift = vec2(0.002 * sin(t * 0.42), 0.0025 * cos(t * 0.35));
        vec2 org = vec2(0.140, 0.832) + drift + u_Parallax * vec2(-0.004, -0.002);
        vec2 lp = sc - org;
        float aa = 1.15 / u_Resolution.y;
        float pres = mix(1.0, 0.62, u_ClockSubtle);
        float rD = length(lp);
        float rad = 0.088;

        /* Iridescent ctenophore comb-row ring */
        float ang = atan(lp.x, lp.y);
        float secAng = (u_Clock.z / 60.0) * 6.2831853;
        float angDiff = mod(ang - secAng + 3.14159265, 6.2831853) - 3.14159265;
        vec3 irid = mix(vec3(0.36, 0.90, 0.98), vec3(0.72, 0.48, 0.98), 0.5 + 0.5 * sin(ang * 2.0 - t * 0.9));
        vec3 seaGlass = vec3(0.90, 0.97, 1.00);

        float dRing = abs(rD - rad) - 0.0008;
        float mRing = 1.0 - smoothstep(-aa, aa, dRing);
        /* 24 delicate comb-plate cilia ticks pulsing softly around the rim */
        float s24 = 6.2831853 / 24.0;
        float rel24 = ang - round(ang / s24) * s24;
        float dCil = max(abs(rel24) * rD - 0.0006, abs(rD - (rad - 0.005)) - 0.004);
        float mCil = 1.0 - smoothstep(-aa, aa, dCil);
        float pulseWave = 0.38 + 0.62 * exp(-angDiff * angDiff * 6.0);

        vec2 sPos = vec2(sin(secAng), cos(secAng)) * rad;
        float dDot = length(lp - sPos);
        float mDot = 1.0 - smoothstep(0.0036 - aa, 0.0036 + aa, dDot);
        float dGlow = exp(-dDot * dDot * 11000.0) * 0.62;

        float tH = 0.036;
        float dTime = fun_clock_time_d((lp - vec2(0.0, 0.008)) / tH, false, 1) * tH;
        float mTime = 1.0 - smoothstep(0.0015 - aa, 0.0015 + aa, dTime);

        float dH = 0.0125;
        float dDate = fun_clock_date_d((lp - vec2(0.0, -0.042)) / dH, 1) * dH;
        float mDate = 1.0 - smoothstep(0.00085 - aa, 0.00085 + aa, dDate);

        c += irid * ((mRing * 0.36 + mCil * 0.55) * pulseWave + dGlow) * pres;
        c = mix(c, seaGlass, mDot * 0.96 * pres);
        c = mix(c, seaGlass, mTime * 0.95 * pres);
        c = mix(c, mix(seaGlass, irid, 0.45), mDate * 0.82 * pres);
    }

    FragColor = vec4(c,1.);
}
