// Each bolt winds around a bent mandrel. Intersect both sides of its
// circular section, then unwrap the cloth into continuous loom coordinates.
const float TAU = 6.28318530718;
float sq(float x) { return x*x; }
float gauss(float x) { return exp2(-x*x); }

// Fade unresolved threads to their area average.
float weave(float x, float dx) {
    return cos(TAU*x) * (1.0 - smoothstep(.16,.54,dx));
}

void silk(inout vec3 col, vec2 p, float seed, float y, float radius,
          float roll, float span, float dye, float gain) {
    float h = (p.y-y)/radius;
    float aa = max(.0001, fwidth(h));
    float edge = 1.0 - smoothstep(1.0-aa*.5,1.0+aa*.5,abs(h));
    float a = acos(clamp(h,-.999999,.999999));
    float dx = fwidth(p.x);
    for(int side=-1; side<=1; side+=2) {
        float phi = a*float(side);
        float angle = phi-roll;
        float da = max(.00001, fwidth(angle));
        float u = fract(angle/TAU+.5)*TAU-3.14159265;
        float d = span-abs(u);
        float mask = edge*smoothstep(-.5*da,.5*da,d);
        // Shadow falloff in projected space, including the tight return.
        float gap = max(max(-d,0.)*max(.3,abs(sin(phi))),abs(h)-1.);
        col *= 1.-.68*exp2(-gap*5.);
        if (edge==0. || d < -da) continue;

        float x = p.x;
        float t = u_Time;
        float flutter = .4*sin(x*8.+2.3*u+seed+.26*t)
                       +.18*sin(17.*x-3.*u+.23*t);
        float reed = 7.3*u+.34*sin(3.*u+seed)+flutter;
        float ridges = weave(reed, da*7.3);
        float fil = 49.*u + flutter*.93;
        float thread = weave(fil,da*49.);
        float yarn = weave(2.*fil+.23*sin(4.*reed),da*98.);
        float weft = weave(195.*x+6.*u,195.*dx);
        float fiber = fun_noise2(vec2(25.*x,fil*1.35));
        float spec = phi+.12*ridges+.044*thread+.26*sin(3.1*u+seed+x*2.)
                   +.41*sin(4.*x+seed-.16*t)+.25*sin(1.8*x-.12*t+seed);
        float key = cos(spec-.42);
        float strip = gauss(key*3.85)+.18*gauss((key-.26)*20.);
        float sky = gauss((key+.46)*3.);
        float rim = gauss((abs(h)-1.)*19.);
        float longLight = .5+.5*cos(5.4*x+1.5*u-.15*t+seed-.6*flutter);
        float sheen = sq(longLight)*.78+.19;
        float facing = .5+.5*cos(u*1.75+seed+.8*sin(.23*t+x*4.));
        float bleach = mix(.12,.96,facing);
        float fleck = (1.+.265*thread+.15*yarn+.12*weft+.41*(fiber-.5));
        float fold = .70+.3*cos(TAU*reed-1.);
        float back = side<0 ? .37 : 1.;
        float light = (.08+.54*bleach+.27*sky)*(.27+.70*sheen)*(.64+.36*fold);
        vec3 base = mix(vec3(.019,.015,.053),vec3(.53,.105,.074),dye);
        vec3 shine = mix(vec3(.099,.17,.4),vec3(1.5,.795,.49),dye);
        vec3 c = base*light+shine*(.052*sky+(.32+u_Param0.z)*(
                 .68*strip*sheen+.20*rim+.07*bleach*fold+.26*gauss((key+.56)*5.)*fold));
        c *= fleck*gain*back;
        // Narrow metallic picks sewn into both hems and sparse brocade stripes.
        float gold = 1.-smoothstep(.006,.006+da,d);
        gold += 1.-smoothstep(.001,.001+da,abs(d-.035));
        gold += (1.-smoothstep(.0015,.0015+da,abs(d-.098)))*.62;
        gold += pow(max(0.,weave(reed*.25,da*1.83)),28.)*.11;
        float stitch = weave(78.*x+seed,78.*dx);
        float chevron = weave(78.*x+abs(d-.067)*3.,78.*dx+3.*da);
        gold += smoothstep(.035,.052,d)*(1.-smoothstep(.084,.098,d))
                *(.10+.42*smoothstep(.12,.82,chevron));
        // Built-in Compact 24k Gold-Bullion Jacquard Selvedge Mark woven off-center on the right stretch of ribbon 1.2
        if (u_BuiltinClock > .5 && abs(seed - 1.2) < 0.05 && side > 0) {
            vec2 lp = vec2(x - 0.54, -u * radius) / 0.082;
            if (abs(lp.x) < 2.25 && abs(lp.y) < 0.78) {
                float pres = mix(1.0, 0.65, u_ClockSubtle);
                float dG = fun_clock_time_d(lp, false, 1);
                float jaa = max(0.024, 1.3 * fwidth(lp.x));
                float bullion = 1.0 - smoothstep(0.072 - jaa, 0.072 + jaa, dG);
                float satinHalo = (1.0 - smoothstep(0.13 - jaa, 0.19 + jaa, dG)) * (1.0 - bullion);
                // Subtle satin shadow thread behind the woven gold bullion for clean contrast
                c *= 1.0 - 0.42 * satinHalo * pres;
                // Modulate with real warp/weft yarn structure & anisotropic silk luster
                float yarnTex = 0.80 + 0.20 * weave(135.0 * x + 4.0 * u, 135.0 * dx)
                              + 0.12 * weave(62.0 * u, 62.0 * da);
                vec3 bullionCol = vec3(1.22, 0.88, 0.38) * yarnTex * (0.56 + 0.72 * strip + 0.44 * sq(longLight));
                c = mix(c, bullionCol, bullion * 0.95 * pres);
            }
        }
        c += vec3(1.,.59,.245)*(1.+.28*stitch)*gold*min(1.,.01/da)*(.22+strip+sq(longLight)*.7)*u_Param0.y*back;
        col = mix(col,c,mask);
    }
}

void main() {
    float t = u_Time;
    vec2 p = (v_UV-.5)*vec2(u_Resolution.x/u_Resolution.y,1.);
    p += u_Parallax*.022;
    p.x += .34*p.y+.14*sin(4.9*p.y+.7*sin(.147*t)+p.x*1.6);
    p.y += .09*sin(p.x*3.3-.135*t)-.16*p.x;
    float x = p.x;
    float turn = (.56+.66*u_Param0.x)*sin(t*.136)+.26*sin(.21*t)+.05*u_Bass;
    vec3 c = vec3(.006,.003,.011)+vec3(.01,.009,.023)*gauss(p.y*4.-x);
    silk(c,p,2.4,.34-.19*cos(x*4.6+.4*turn),.26,
         .65+turn+.7*sin(4.9*x),1.54,.18,.58);
    silk(c,p,7.,-.20+.26*sin(4.2*x-.72-.37*turn),.28,
         2.2-1.5*turn+1.46*x,1.55,.72,.52);
    silk(c,p,4.1,.08+.17*sin(4.8*x-1.6+.38*turn),.245,
         1.3+1.32*sin(3.7*x-.4+turn)+x,1.1,.05,.85);
    if (u_BuiltinClock > .5) {
        // Leave the entire center & left tapestry flowing wild; only keep a small right-side embroidery patch front-facing
        float dxR = x - 0.54;
        float calm = exp(-dxR * dxR * 12.5);
        float y12 = mix(.081 - .212 * sin(4.45 * x + .74 - .46 * turn),
                        .110 - .038 * sin(2.6 * x + .40 - .22 * turn), calm);
        float r12 = mix(.197 + .042 * sin(5. * x), .208, calm);
        float roll12 = mix(1.8 + 2.4 * x + 1.13 * sin(x * 3.5 + turn),
                           1.5708 + .12 * sin(2.2 * x + .28 * turn), calm);
        silk(c,p,1.2,y12,r12,roll12,1.42,1.,1.);
        silk(c,p,3.5,-.50+.131*sin(4.4*x+1.+turn*.6),.23,
             1.67-1.32*x-.68*turn,1.45,.11,.63);
    } else {
        silk(c,p,1.2,.081-.212*sin(4.45*x+.74-.46*turn),.197+.042*sin(5.*x),
             1.8+2.4*x+1.13*sin(x*3.5+turn),1.42,1.,1.);
        silk(c,p,3.5,-.50+.131*sin(4.4*x+1.+turn*.6),.23,
             1.67-1.32*x-.68*turn,1.45,.11,.63);
    }

    // Classic Woven Gold-Thread Jacquard Atelier Timepiece (upper-left)
    if (u_ClassicClock > .5) {
        vec2 sc = vec2(v_UV.x * u_Resolution.x / u_Resolution.y, v_UV.y);
        vec2 org = vec2(0.064, 0.872) + u_Parallax * vec2(-0.003, -0.002);
        vec2 lp = sc - org;
        float aa = 1.15 / u_Resolution.y;
        float pres = mix(1.0, 0.62, u_ClockSubtle);
        vec3 silkIvory = vec3(0.98, 0.94, 0.88);
        vec3 threadGold = vec3(0.94, 0.72, 0.38) * (0.88 + 0.16 * sin(lp.x * 240.0 + u_Time * 0.6));

        float tH = 0.060;
        float dTime = fun_clock_time_d(lp / tH, true, 0) * tH;
        float mTime = 1.0 - smoothstep(0.0021 - aa, 0.0021 + aa, dTime);
        float shTime = 1.0 - smoothstep(0.0021 - aa * 2.0, 0.0021 + aa * 3.0, fun_clock_time_d((lp - vec2(0.0015, -0.0025)) / tH, true, 0) * tH);

        /* Dashed woven gold selvedge stitch rule */
        float barW = 0.242;
        float stitch = step(0.32, fract(lp.x * 72.0));
        float dRule = max(abs(lp.y + 0.042) - 0.0010, max(-lp.x, lp.x - barW));
        float mRule = (1.0 - smoothstep(-aa, aa, dRule)) * (0.45 + 0.55 * stitch);

        float dH = 0.015;
        float dDate = fun_clock_date_d((lp - vec2(0.0, -0.065)) / dH, 0) * dH;
        float mDate = 1.0 - smoothstep(0.00095 - aa, 0.00095 + aa, dDate);

        float scrim = exp(-dot((lp - vec2(0.11, -0.02)) * vec2(3.8, 9.2), (lp - vec2(0.11, -0.02)) * vec2(3.8, 9.2))) * 0.34;
        c *= 1.0 - scrim * pres;
        c *= 1.0 - shTime * 0.45 * pres;
        c = mix(c, threadGold, mRule * 0.90 * pres);
        c = mix(c, silkIvory, mTime * 0.96 * pres);
        c = mix(c, mix(silkIvory, threadGold, 0.30), mDate * 0.84 * pres);
    }

    FragColor = vec4(c,1.);
}
