// The arcade is built back to front, in projected coordinates. The water
// samples the same elevation through a second, reflected view.
float sq(float x) { return x*x; }
float mask(float x, float w) { return smoothstep(-w,w,x); }
float arch(vec2 p, float r) { return length(vec2(p.x,max(p.y,0.)))-r; }

float dialHand(vec2 p, float phase, float len, float back, float w0, float w1) {
    float a = phase * 6.283185307;
    vec2 d = vec2(sin(a), cos(a));
    float t = clamp(dot(p, d), -back, len);
    float f = clamp((t + back) / max(len + back, 1e-4), 0., 1.);
    return length(p - d * t) - mix(w0, w1, f);
}

// Monumental carved-stucco & aged-bronze architectural timepiece inlaid into
// the front-left courtyard wall; reflects automatically in the pool below.
vec3 wallDial(vec3 stucco, vec2 p, float width, vec3 dye, vec3 shade, float sun, float sky, float beam) {
    vec2 ctr = vec2(-0.505, 0.395);
    vec2 q = p - ctr;
    float r = length(q);
    float R = 0.162;
    if (r > R + 0.032) return stucco;

    vec2 lightDir = normalize(vec2(0.55 + 0.45 * beam, 0.78));
    vec2 nrm = q / max(r, 1e-4);
    float ndl = dot(nrm, lightDir);

    // Carved circular stucco recess bevel (R-0.008 .. R+0.006): restrained stone relief, no artificial glow.
    float bevelBand = exp2(-sq((r - R) / max(0.0038, width * 1.3)));
    float inside = mask(R - r, width);
    vec3 litEdge = stucco * 1.15 + dye * (0.14 + 0.22 * sun + 0.10 * sky);
    stucco *= 1. - inside * (0.14 + 0.16 * smoothstep(R * 0.64, R, r) * max(0., ndl));
    stucco += litEdge * bevelBand * max(0., -ndl) * 0.26;
    stucco *= 1. - bevelBand * max(0., ndl) * 0.52;

    if (inside <= 0.001) return stucco;

    // Fine incised travertine/bronze chapter rings.
    float outerTrack = mask(0.0014 - abs(r - 0.146), width);
    float innerTrack = mask(0.0009 - abs(r - 0.114), width);
    vec3 bronze = mix(vec3(0.11, 0.062, 0.036), vec3(0.46, 0.30, 0.16), 0.34 + 0.34 * sun + 0.18 * sky);
    vec3 gilt = mix(vec3(0.30, 0.17, 0.085), vec3(0.72, 0.50, 0.26), 0.36 + 0.34 * sun + 0.18 * sky);
    stucco = mix(stucco, bronze * 0.88, outerTrack * 0.58);
    stucco = mix(stucco, bronze * 0.72, innerTrack * 0.30);

    // 12 architectural inlaid bronze hour markers (bold at 12/3/6/9).
    float ang = atan(q.x, q.y);
    float sector = 6.283185307 / 12.;
    float idx = floor((ang + sector * 0.5) / sector);
    float relA = ang - idx * sector;
    bool cardinal = (mod(idx + 12., 3.) < 0.5);
    bool noon = (abs(mod(idx + 12., 12.)) < 0.5);
    float tLen = cardinal ? 0.022 : 0.011;
    float tW = cardinal ? 0.0028 : 0.0017;
    float tMid = 0.132 - tLen * 0.5;
    float dx = abs(relA) * r;
    float dy = abs(r - tMid) - tLen * 0.5;
    float tickD = noon
        ? min(max(abs(dx - 0.0046) - 0.0020, dy), max(abs(dx + 0.0046) - 0.0020, dy))
        : max(dx - tW, dy);
    float tickMask = mask(-tickD, width) * smoothstep(0.095, 0.108, r);
    stucco = mix(stucco, mix(bronze, gilt, cardinal ? 0.65 : 0.30), tickMask * 0.92);

    // Architectural hands reading u_Clock with directional sun-cast shadow.
    float sec = u_Clock.z;
    float minute = u_Clock.y + sec / 60.;
    float hour = mod(u_Clock.x, 12.) + minute / 60.;
    vec2 shOff = lightDir * 0.0085;

    float shD = min(dialHand(q + shOff, hour / 12., 0.076, 0.016, 0.0046, 0.0022),
                    dialHand(q + shOff, minute / 60., 0.114, 0.021, 0.0034, 0.0015));
    stucco *= 1. - 0.40 * (1. - smoothstep(-width, width * 2.5, shD));

    float hMask = mask(-dialHand(q, hour / 12., 0.076, 0.016, 0.0044, 0.0020), width);
    float mMask = mask(-dialHand(q, minute / 60., 0.114, 0.021, 0.0032, 0.0014), width);
    vec3 handCol = mix(bronze * 0.72 + shade * 0.5, gilt, 0.36 + 0.30 * max(0., ndl));
    stucco = mix(stucco, handCol, max(hMask, mMask));

    // Slender copper-gilt sweeping second needle + domed bronze center boss.
    float sMask = mask(-dialHand(q, sec / 60., 0.124, 0.028, 0.0011, 0.0008), width);
    stucco = mix(stucco, gilt * 1.08, sMask * 0.90);

    float boss = mask(0.0105 - r, width);
    float spec = pow(max(0., dot(normalize(vec3(q / 0.011, sqrt(max(0.01, 1. - dot(q / 0.011, q / 0.011))))),
                                 normalize(vec3(lightDir, 0.75)))), 14.);
    stucco = mix(stucco, bronze * 0.95 + gilt * (0.35 + 0.65 * spec), boss);
    return stucco;
}

float caustic(vec2 p, float t) {
    vec2 a = p*vec2(39.,77.);
    a += 1.75*sin(a.yx*.58+vec2(.52,-.31)*t)+sin(a*.74+.38*t);
    float f = sin(a.x+.42*t)+cos(a.y-.36*t)+.72*sin(a.x+a.y+.5*t);
    return exp2(-5.*abs(f));
}

vec3 vista(vec2 p, float w, float t) {
    if (abs(p.x)>.18 || p.y>.24) return vec3(0.);
    float x = p.x;
    vec2 sun = p-vec2(.047+.012*sin(t*.041),.149+.006*cos(.073*t));
    vec3 c = mix(vec3(1.35,.79,.40),vec3(.093,.39,.55),smoothstep(.05,.5,p.y));
    c += vec3(1.4,.72,.23)*exp(-length(sun)*22.);
    c += vec3(3.2,2.,1.1)*mask(.021-length(sun),w);
    for(int i=0;i<3;i++) {
        float k = float(i);
        float ridge = .085-.032*k+.085*fun_fbm(vec2(7.*x,27.*k))+.025*sin(19.*x+4.*k);
        vec3 rock = mix(vec3(.58,.316,.194),vec3(.058,.049,.088),.46*k);
        c = mix(c,rock,mask(ridge-p.y,w));
    }
    // A far terrace and clipped cypresses.
    for(int i=0;i<5;i++) {
        float f = float(i);
        float h = .063+.042*fun_hash12(vec2(5.,f));
        float y = (p.y-.023)/h;
        float dx = x+.091-f*.025-.002*sin(t*.42+f)*y*y;
        float rad = .012*sqrt(max(0.,4.*y*(1.-y)))*(1.2-.52*y);
        rad += .003*(fun_noise2(p*390.)-.5);
        c = mix(c,vec3(.023,.044,.04)+.032*max(0.,dx*80.),
                mask(min(rad-abs(dx),min(y,1.-y)*h),w));
    }
    return mix(c,vec3(.10,.049,.045),mask(.033-p.y,w));
}

void main() {
    float t = u_Time;
    vec2 p = (v_UV-vec2(.5,.292))*vec2(u_Resolution.x/u_Resolution.y,1.);
    float px = 1./u_Resolution.y;
    float water = max(0.,-p.y);
    float strength = .18+1.5*u_Param0.y;
    vec2 surface = vec2(p.x,1.)/(.16+water);
    float wave = fun_noise2(surface*vec2(6.,11.)+vec2(.3,.84)*t)-.5;
    wave += .56*(fun_noise2(surface*vec2(13.,28.)-vec2(.27,.95)*t)-.5);
    wave += .26*(fun_noise2(surface*vec2(27.,53.)+vec2(.6,.84)*t)-.5);
    float ripple = strength*wave*smoothstep(.0,.05,water);
    p.y = abs(p.y) + (.022+.19*water)*ripple;
    p.x += .037*ripple+.01*u_Parallax.x;
    float w = max(px,.57*fwidth(p.x));
    float plaster = fun_noise2(p*183.)*.33+fun_noise2(p*440.)*.48
                  +fun_noise2(p*950.)*.19;
    float grain = .74+.32*plaster+.14*fun_noise2(p*23.)+.10*fun_noise2(p*vec2(7.,81.));
    float beam = .24+.56*u_Param0.x+.105*sin(.085*t);
    vec3 c = vista(p,w,t);
    vec3 lime = mix(vec3(.92,.59,.32),vec3(.74,.148,.069),u_Param0.z);
    vec3 shade = vec3(.037,.014,.029)*(1.12-.55*p.y);
    float bounce = caustic(p,t)*exp(-abs(p.y-.021)*11.)*(.42+.83*fun_noise2(13.*p));
    for(int i=3;i>=0;i--) {
        float k = float(i);
        float scale = pow(.684,k);
        if (i>0 && (abs(p.x+.067)>1.07*scale || p.y>.033+1.03*scale)) continue;
        vec2 center = vec2(-.067,.033)+vec2(.299,.232)*scale;
        vec2 a = (p-center)/scale;
        float d = arch(a,.407);
        float inner = arch(a-vec2(-.059,-.056),.346);
        float sun = smoothstep(-.009,.009,a.x*beam-a.y-.067+.38*sin(2.57*k));
        float sky = smoothstep(-.8,.64,a.x);
        vec3 dye = mix(lime,vec3(.97,.60,.32),.83*mod(k,2.));
        vec3 wall = mix(shade*(.72+sky*1.7)+dye*.031,dye*(.86+.19*sky),sun);
        wall *= .67+.33*smoothstep(-.02,.25,d);
        // The reveal faces into the opening. Direct sun picks out one jamb.
        float facing = max(0.,-a.x-.92*max(a.y,0.));
        vec3 reveal = dye*(.066+.95*smoothstep(.15,.407,facing))+shade;
        reveal *= .36+.64*smoothstep(.0,.106,inner);
        float width = w/scale;
        vec3 stucco = mix(reveal,wall,mask(d,width));
        stucco += dye*.26*exp(-abs(d)*290.)*(.26+sun+facing);
        stucco *= grain*(.63+.37*smoothstep(-.01,.12,p.y/scale));
        if (i == 0 && u_BuiltinClock > .5) stucco = wallDial(stucco, p, width, dye, shade, sun, sky, beam);
        stucco += vec3(.17,.21,.16)*bounce*(.22+.75*sky);
        // Inset waterline courses with a narrow bullnose catching the light.
        float course = p.y/scale;
        float joint = abs(fract((p.x+k)*4./scale)-.5);
        vec3 base = stucco*.52+vec3(.013,.009,.011);
        base *= .73+.27*smoothstep(0.,.012,joint);
        stucco = mix(stucco,base,mask(.043-course,width));
        stucco += dye*(.033+.16*sun)*exp2(-sq((course-.043)/(.002+width)));
        c = mix(c,stucco,mask(max(d,inner),width));
    }
    if(water>0.) {
        float depth = smoothstep(.0,.31,water);
        vec3 bed = vec3(.004,.047,.052)*(.52+depth+.59*wave);
        c = c*vec3(.77,.87,.91)*(.84-.5*depth)+bed;
        c += vec3(.18,.36,.35)*sq(max(0.,wave+.08))*depth;
        c *= .62+.38*smoothstep(0.,.014,water);
    }
    FragColor = vec4(c,1.);
}
