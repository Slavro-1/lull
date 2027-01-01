// Caustic Glass & Obsidian
// Object transforms take studio coordinates into the optical frame of each solid.
mat3 cut[3];
vec3 center[3];
vec4 orb[4];
float orbR2[4];
float orbInvR[4];
mat2 causticRot[3];
float pulse;

mat2 rot(float t) {
    float s = sin(t), c = cos(t);
    return mat2(c,s,-s,c);
}
mat3 orient(float yaw, float roll, float pitch) {
    float sy = sin(yaw), cy = cos(yaw);
    float sr = sin(roll), cr = cos(roll);
    float sp = sin(pitch), cp = cos(pitch);
    float sry = sr*cp, srp = sr*sp;
    return mat3(
        cy*cr, -sr, -sy*cr,
        cy*sry - sy*sp, cr*cp, -sy*sry - cy*sp,
        cy*srp + sy*cp, cr*sp, -sy*srp + cy*cp
    );
}
void arrange() {
    float t = u_Time*.19;
    float st = sin(t), ct = cos(t);
    pulse = u_AudioActive*clamp(dot(u_Audio,vec4(.32,.19,.18,.31))*u_AudioGain,0.,1.);
    center[0] = vec3(-.18,1.67+.076*st+pulse*.055,.36);
    center[1] = vec3(-1.96,.945+.072*cos(t*1.21),-.36);
    center[2] = vec3(1.59,1.65+.117*cos(t*.81),.47);
    cut[0] = orient(.56+.17*sin(.54*t),-.18+.053*st,.088);
    cut[1] = orient(-.48+.21*cos(.64*t),.14+.083*st,-.159);
    cut[2] = orient(-.54+.18*sin(.66*t),.29+.074*ct,-.205);
    for (int i=0;i<3;i++) causticRot[i] = rot(.49*float(i)-.68+.55*cut[i][0].z);
    orb[0] = vec4(.69,.71+.086*ct,-.98,.565);
    orb[1] = vec4(-2.19,2.54+.119*sin(t*.71),.63,.433);
    orb[2] = vec4(2.36,.73+.11*sin(t*1.1),-.245,.235);
    orb[3] = vec4(-.67,.426+.065*(st*cos(1.1)+ct*sin(1.1)),-1.38,.174);
    for (int i=0;i<4;i++) {
        orbR2[i] = orb[i].w*orb[i].w;
        orbInvR[i] = 1./orb[i].w;
    }
}

float softEdge(float a,float b,float r,float inv4r) {
    float h = max(0.,r-abs(a-b));
    return max(a,b)+h*h*inv4r;
}
float glass(vec3 p,int id) {
    float sides;
    float depth;
    if (id==1) {
        sides = softEdge(dot(vec2(abs(p.x),p.y),vec2(.8660254,.5))-.478,-p.y-.478,.046,5.4347826);
        depth = abs(p.z)-.38;
    } else {
        vec3 size = id==0 ? vec3(.528,1.29,.463) : vec3(.319,.994,.298);
        vec3 f = abs(p)-size;
        // Two oblique lapidary cuts and polished corner facets.
        float cap = id==0 ? .913*p.y-.408*p.x-1.042 : .81*p.y+.586*p.x-.748;
        float bevel = .7071*(f.x+f.z)+.063;
        sides = softEdge(softEdge(f.x,f.y,.024,10.4166667),cap,.024,10.4166667);
        depth = softEdge(f.z,bevel,.022,11.3636364);
    }
    return softEdge(sides,depth,.026,9.6153846);
}

vec3 normalAt(vec3 p,int id) {
    const vec2 k = vec2(1.,-1.);
    const float h = .0003175;
    return normalize(k.xyy*glass(p+k.xyy*h,id)+
                     k.yyx*glass(p+k.yyx*h,id)+
                     k.yxy*glass(p+k.yxy*h,id)+
                     k.xxx*glass(p+k.xxx*h,id));
}

float scene(vec3 p,out int id) {
    float nearest = 99.;
    id = -1;
    for (int i=0;i<4;i++) {
        float d = length(p-orb[i].xyz)-orb[i].w;
        if (d<nearest) { nearest=d; id=i+3; }
    }
    for (int i=0;i<3;i++) {
        vec3 dp = p-center[i];
        float boundR = i==0 ? 1.4688 : (i==1 ? 1.3220 : 1.0858);
        float lim = nearest+boundR;
        if (lim>0. && dot(dp,dp)<lim*lim) {
            vec3 q = cut[i]*dp;
            vec3 size = i==0 ? vec3(.528,1.29,.463) : (i==1 ? vec3(.83,.956,.38) : vec3(.319,.994,.298));
            vec3 box = abs(q)-size;
            float d = max(box.x,max(box.y,box.z));
            if (d<nearest) {
                if (d<.11) d = glass(q,i);
                if (d<nearest) { nearest=d; id=i; }
            }
        }
    }
    return nearest;
}

float sq(float n) { return n*n; }
float panel(vec2 p,vec2 edge1,float inv2b) {
    vec2 t = clamp((edge1-abs(p))*inv2b,0.,1.);
    vec2 g = t*t*(3.-2.*t);
    return g.x*g.y;
}
vec3 studio(vec3 d) {
    vec3 c = mix(vec3(.004,.005,.011),vec3(.047,.062,.084),smoothstep(-.4,.82,d.y));
    float y = d.y;
    vec2 uv = vec2(atan(d.x,d.z),y);
    c += vec3(.19,.51,.82)*exp(-4.*sq(uv.x+.88)-5.*sq(y-.06));
    c += vec3(.47,.223,.079)*exp(-7.*sq(uv.x-1.09)-9.*sq(y-.15));
    c += vec3(2.36,3.55,5.12)*panel(uv-vec2(-1.46,.27),vec2(.217,.662),11.9047619);
    c += vec3(3.8,4.2,5.5)*panel(uv-vec2(-1.76,.38),vec2(.040,.724),35.7142857);
    c += vec3(4.8,3.1,1.92)*panel(uv-vec2(1.56,.16),vec2(.083,.644),20.8333333);
    c += vec3(1.2,1.44,1.8)*panel(uv-vec2(2.37,.26),vec2(.415,.225),9.0909091);
    if (y>.4) c += vec3(3.3,3.7,4.)*panel(d.xz-vec2(-.29,.12),vec2(.488,.218),13.1578947)*smoothstep(.4,.73,y);
    c += vec3(1.2,1.46,2.1)*panel(uv-vec2(-.13,.19),vec2(.509,.065),17.2413793);
    if (d.z>.47) c += vec3(.72,1.1,1.62)*exp(-12.*sq(d.x)-29.*sq(d.y+.09))*smoothstep(.47,.9,d.z);
    c += vec3(.72,.47,.28)*panel(uv-vec2(.39,-.15),vec2(.136,.572),8.0645161);
    return c*(1.+pulse*.24);
}

// Narrow spectral foci in the footprint of each polished edge. Their shape
// and lateral spread follow the position and turn of the suspended optic.
vec3 caustic(vec2 p, int i) {
    vec2 v = p-center[i].xz;
    float turn = cut[i][0].z;
    vec2 q = causticRot[i]*v;
    q.x -= .43*turn;
    q.y += .245*center[i].y;
    float a = q.x;
    float b = q.y-.13*a+.09*a*a;
    vec3 x = b+.035*turn + vec3(-.115,0.,.106)*(.9+.68*a);
    float focus = exp(-2.25*sq(a-.04));
    vec3 spectrum = exp(-x*x*102.)*focus;
    vec3 y = .72*a-.46*b+vec3(-.028,.0,.024);
    vec3 rim = exp(-y*y*716.)*exp(-7.*sq(b+.012));
    float taper = exp(-6.*sq(b+.135)-3.*sq(a-.19));
    vec3 fan = smoothstep(vec3(-.01),vec3(.01),x+.06)*exp(-abs(x)*6.);
    return .39*spectrum+.27*rim+taper*fan*.76;
}

vec3 slate(vec2 p) {
    float grain = fun_noise2(p*221.)-.5;
    float stone = fun_fbm(p*vec2(3.,12.));
    vec3 c = vec3(.007,.012,.022);
    c += vec3(.041,.068,.092)*exp(-.46*sq(p.x+1.92)-.16*sq(p.y-.6));
    c += vec3(.063,.037,.021)*exp(-.27*sq(p.x-2.45)-.29*sq(p.y-.08));
    for(int i=0;i<4;i++) {
        vec2 v = p-orb[i].xz;
        float height = max(.1,orb[i].y-orb[i].w);
        c *= 1.-.92*exp(-dot(v,v)/(.58*sq(orb[i].w)+.32*height)-height*.61);
    }
    vec3 pool = vec3(0.);
    for(int i=0;i<3;i++) {
        vec2 v = p-center[i].xz;
        c *= 1.-.64*exp(-2.3*dot(v,v));
        pool += caustic(p,i);
    }
    c += pool*(1.4+.57*pulse);

    // Built-in Refracted Foreground Caustic Projection on the Obsidian Slate
    if (u_BuiltinClock > .5) {
        // Project onto open foreground slate ahead of the left prism, clear of bottom edge & orbs
        vec2 cp = p - vec2(-1.62, -0.92);
        vec2 q = vec2(cp.x, cp.y * 0.42) / 0.27;
        if (abs(q.x) < 2.25 && abs(q.y) < 0.78) {
            float pres = mix(1.0, 0.62, u_ClockSubtle);
            float aa = max(0.032, 0.85 * fwidth(q.x));
            float disp = 0.042;
            float dR = fun_clock_time_d(q - vec2(disp, 0.008), false, 1);
            float dG = fun_clock_time_d(q, false, 1);
            float dB = fun_clock_time_d(q + vec2(disp, -0.008), false, 1);
            float w = 0.056;
            vec3 sharp = vec3(
                1.0 - smoothstep(w - aa, w + aa, dR),
                1.0 - smoothstep(w - aa, w + aa, dG),
                1.0 - smoothstep(w - aa, w + aa, dB)
            );
            vec3 bloom = vec3(
                exp(-max(0.0, dR - w) * 8.5),
                exp(-max(0.0, dG - w) * 9.2),
                exp(-max(0.0, dB - w) * 8.5)
            );
            float boxFade = smoothstep(2.25, 1.85, abs(q.x)) * smoothstep(0.78, 0.54, abs(q.y));
            // Focused white-gold caustic core with real crimson/cyan spectral fringes
            vec3 causticTime = sharp * vec3(1.18, 1.08, 0.94) * 1.15
                             + bloom * vec3(0.46, 0.38, 0.34) * 0.42 * boxFade
                             + max(vec3(0.0), sharp - vec3(sharp.g)) * vec3(1.15, 0.0, 1.25) * 0.75;
            c += causticTime * (1.05 + 0.28 * pulse) * pres * boxFade;
        }
    }

    return c*(.6+.61*stone+.28*grain);
}

vec3 backdrop(vec3 d) {
    vec3 c = vec3(.003,.0045,.011);
    c += vec3(.038,.067,.107)*exp(-4.7*sq(d.x+.25)-31.*sq(d.y+.078));
    c += vec3(.04,.02,.014)*exp(-14.*sq(d.x-.36)-25.*sq(d.y+.1));
    return c;
}
vec3 room(vec3 o,vec3 d) {
    vec3 c = studio(d);
    if (d.y<-.01) {
        vec2 p = o.xz - d.xz*o.y/d.y;
        vec3 base = vec3(.014,.021,.034)+vec3(.097,.15,.21)*exp(-.24*dot(p,p));
        base += vec3(.165,.093,.057)*exp(-.64*dot(p-vec2(2.,0.),p-vec2(2.,0.)));
        c = mix(c,base,smoothstep(.01,.34,-d.y));
    }
    return c;
}

// Unpolarized Fresnel reflectance with the transmitted angle from Snell's law.
float fresnel(float ci,float ct,float n) {
    return .5*(sq((ci-n*ct)/(ci+n*ct))+sq((n*ci-ct)/(n*ci+ct)));
}
vec3 mercury(vec3 o,vec3 d,vec3 n,int id) {
    vec3 r = reflect(d,n);
    vec3 c = room(o,r);
    // Mirror the neighboring optics in the mercury. Use their oriented
    // bounding slabs for these small, secondary images.
    float nearest=99.;
    for (int i=0;i<3;i++) {
        vec3 dp = center[i]-o;
        float b = dot(dp,r);
        float boundR = i==0 ? 1.4426 : (i==1 ? .8541 : 1.0638);
        if (b>-boundR && b-boundR<nearest && dot(dp,dp)-b*b<boundR*boundR) {
            vec3 a = cut[i]*(-dp);
            vec3 v = cut[i]*r;
            vec3 size = i==0 ? vec3(.528,1.26,.463) : (i==1 ? vec3(.51,.57,.38) : vec3(.319,.97,.298));
            vec3 invV = 1./v;
            vec3 split = -a*invV;
            vec3 span = size*abs(invV);
            vec3 enter = split-span, leave=split+span;
            float hit = max(max(enter.x,enter.y),enter.z);
            float far = min(min(leave.x,leave.y),leave.z);
            if(hit>0. && hit<nearest && hit<far) {
                nearest=hit;
                float edge = 1.-smoothstep(.0,.24,far-hit);
                vec3 image = mix(vec3(.017,.046,.081)+vec3(.073,.118,.16)*abs(v.y),
                                 vec3(.24,.36,.49),edge);
                c = mix(c,image,.62*smoothstep(0.,.23,far-hit));
            }
        }
    }
    if(r.y<-.01) {
        vec2 q = o.xz-r.xz*o.y/r.y;
        c += smoothstep(.0,.31,-r.y)*caustic(q,id==3?1:0);
    }
    vec3 reflectance = id==0 ? vec3(.132,.164,.193) : vec3(.54,.598,.683);
    vec3 f = mix(reflectance,vec3(1.),pow(1.-clamp(-dot(d,n),0.,1.),5.));
    return f*c + vec3(.0015,.002,.004);
}
vec3 outside(vec3 o,vec3 d) {
    float t = 100.;
    int hit = -1;
    for(int i=0;i<4;i++) {
        vec3 a = o-orb[i].xyz;
        float b = dot(a,d);
        if(b<0.) {
            float s = b*b-dot(a,a)+orbR2[i];
            if(s>0.) {
                float ti = -b-sqrt(s);
                if(ti>.001 && ti<t){ t=ti; hit=i; }
            }
        }
    }
    if(hit>=0) {
        vec3 p = o+t*d;
        return mercury(p,d,(p-orb[hit].xyz)*orbInvR[hit],hit);
    }
    return room(o,d);
}

// Convex exits can be solved plane by plane after the exterior march.
// Selecting the first forward plane also handles rays nearly parallel to a face.
void planeExit(vec3 p,vec3 d,vec3 n,float limit,inout float t,inout vec3 normal) {
    float rate = dot(n,d);
    if(rate>0.) {
        float dist = (limit-dot(n,p))/max(1e-7,rate);
        if(dist>.0001 && dist<t) { normal=n; t=dist; }
    }
}
float exitPoint(vec3 p,vec3 d,int id,out vec3 normal) {
    float t=20.;
    normal=vec3(0.,0.,1.);
    vec3 facing = mix(vec3(-1.),vec3(1.),greaterThanEqual(d,vec3(0.)));
    if(id==1) {
        planeExit(p,d,vec3(.8660254,.5,0.),.478,t,normal);
        planeExit(p,d,vec3(-.8660254,.5,0.),.478,t,normal);
        planeExit(p,d,vec3(0.,-1.,0.),.478,t,normal);
        planeExit(p,d,vec3(0.,0.,facing.z),.38,t,normal);
    } else {
        vec3 size = id==0 ? vec3(.528,1.29,.463) : vec3(.319,.994,.298);
        planeExit(p,d,vec3(facing.x,0.,0.),size.x,t,normal);
        planeExit(p,d,vec3(0.,facing.y,0.),size.y,t,normal);
        planeExit(p,d,vec3(0.,0.,facing.z),size.z,t,normal);
        if(id==0) planeExit(p,d,vec3(-.408,.913,0.),1.042,t,normal);
        else planeExit(p,d,vec3(.586,.81,0.),.748,t,normal);
        float bevel = .70710678*(size.x+size.z)-.063;
        planeExit(p,d,vec3(.70710678,0.,.70710678),bevel,t,normal);
        planeExit(p,d,vec3(-.70710678,0.,.70710678),bevel,t,normal);
        planeExit(p,d,vec3(.70710678,0.,-.70710678),bevel,t,normal);
        planeExit(p,d,vec3(-.70710678,0.,-.70710678),bevel,t,normal);
    }
    return t;
}

float throughGlass(vec3 p,vec3 d,vec3 n,float ci,int id,int band) {
    // Cauchy dispersion. Wavelengths are in micrometres (.6563,.5461,.4358).
    const vec3 kIor = vec3(1.5190205,1.5319146,1.5558166);
    const vec3 kInvIor = vec3(.6583190,.6527779,.6427493);
    const vec3 kAbsorption = vec3(.32,.139,.069);
    const vec3 kTail = vec3(.014,.055,.095);
    float ior = kIor[band];
    float absorption = kAbsorption[band];
    vec3 beam = refract(d,n,kInvIor[band]);
    float reflection = fresnel(ci,max(0.,-dot(beam,n)),ior);
    float energy = 1.-reflection;
    float light = 0.;
    for(int bounce=0;bounce<5;bounce++) {
        float travel = exitPoint(p,beam,id,n);
        p += travel*beam;
        energy *= exp(-absorption*travel);
        vec3 exitDir = refract(beam,-n,ior);
        if(dot(exitDir,exitDir)>.0) {
            float fr = fresnel(max(0.,dot(n,exitDir)),max(0.,dot(n,beam)),ior);
            vec3 ray = exitDir*cut[id];
            vec3 origin = center[id]+p*cut[id];
            light += outside(origin,ray)[band]*energy*(1.-fr);
            energy *= fr;
            if (energy<.042) break;
        }
        if (bounce<4) beam = reflect(beam,n);
    }
    return light+energy*kTail[band];
}

vec3 render(vec3 ro,vec3 rd) {
    float t = 2.86;
    int id = -1;
    for(int i=0;i<85;i++) {
        vec3 p = ro+t*rd;
        float d = scene(p,id);
        if(d<.00046) {
            if(id>=3) return mercury(p,rd,normalize(p-orb[id-3].xyz),id-3);
            vec3 local = cut[id]*(p-center[id]);
            vec3 n = normalAt(local,id);
            vec3 incoming = cut[id]*rd;
            vec3 r = reflect(rd,n*cut[id]);
            float ci = max(0.,-dot(incoming,n));
            vec3 color = vec3(0.);
            for(int j=0;j<3;j++) color[j] = throughGlass(local,incoming,n,ci,id,j);
            float ct = sqrt(1.-(1.-ci*ci)/sq(1.535));
            return color + fresnel(ci,ct,1.535)*outside(p,r);
        }
        t += d;
        if(t>10. || p.y<0.) break;
    }
    vec3 background = backdrop(rd);
    if(rd.y<-.001) {
        float depth = -ro.y/rd.y;
        if(depth<15.) background = mix(slate(ro.xz+rd.xz*depth),background,smoothstep(7.,14.8,depth));
    }
    return background;
}
void main() {
    arrange();
    vec3 ro = vec3(.29*u_Parallax.x+.095*sin(.087*u_Time),2.69+ .16*u_Parallax.y,-6.21);
    vec3 f = normalize(vec3(.0,1.39,0.)-ro);
    vec3 right = normalize(cross(vec3(0,1,0),f));
    vec3 up = cross(f,right);
    vec2 uv = (v_UV-.5)*u_Resolution/u_Resolution.y;
    vec3 rd = normalize(f*1.45+right*uv.x+up*uv.y);
    vec3 col = render(ro,rd);

    // Classic Refractive Crystal-Etched Spectral Timepiece (upper-left obsidian studio)
    if (u_ClassicClock > .5) {
        vec2 sc = vec2(v_UV.x * u_Resolution.x / u_Resolution.y, v_UV.y);
        vec2 org = vec2(0.064, 0.872) + u_Parallax * vec2(-0.003, -0.002);
        vec2 lp = sc - org;
        float aa = 1.15 / u_Resolution.y;
        float pres = mix(1.0, 0.62, u_ClockSubtle);

        /* Subtle micro-prismatic RGB chromatic dispersion on optical numerals */
        float tH = 0.060;
        float shift = 0.0012;
        float dR = fun_clock_time_d((lp - vec2(shift, 0.0)) / tH, true, 0) * tH;
        float dG = fun_clock_time_d(lp / tH, true, 0) * tH;
        float dB = fun_clock_time_d((lp + vec2(shift, 0.0)) / tH, true, 0) * tH;
        vec3 mDisp = vec3(
            1.0 - smoothstep(0.0020 - aa, 0.0020 + aa, dR),
            1.0 - smoothstep(0.0020 - aa, 0.0020 + aa, dG),
            1.0 - smoothstep(0.0020 - aa, 0.0020 + aa, dB)
        );

        /* Continuous spectral caustic hairline bar beneath time */
        float barW = 0.245;
        float dBar = max(abs(lp.y + 0.043) - 0.00095, max(-lp.x, lp.x - barW));
        float mBar = 1.0 - smoothstep(-aa, aa, dBar);
        float uBar = clamp(lp.x / barW, 0.0, 1.0);
        vec3 spectrum = mix(mix(vec3(0.42, 0.78, 1.00), vec3(0.98, 0.96, 0.94), smoothstep(0.0, 0.5, uBar)),
                            vec3(1.00, 0.68, 0.36), smoothstep(0.5, 1.0, uBar));
        float specGlow = exp(-pow((lp.y + 0.043) * 85.0, 2.0)) * step(0.0, lp.x) * step(lp.x, barW) * 0.22;

        float dH = 0.015;
        float dDate = fun_clock_date_d((lp - vec2(0.0, -0.066)) / dH, 0) * dH;
        float mDate = 1.0 - smoothstep(0.00095 - aa, 0.00095 + aa, dDate);

        col += spectrum * specGlow * pres;
        col = mix(col, spectrum, mBar * 0.88 * pres);
        col = mix(col, vec3(0.95, 0.97, 1.00), mDisp.g * 0.92 * pres);
        col += vec3(0.95, 0.45, 0.25) * max(0.0, mDisp.r - mDisp.g) * 0.55 * pres;
        col += vec3(0.30, 0.72, 1.00) * max(0.0, mDisp.b - mDisp.g) * 0.55 * pres;
        col = mix(col, vec3(0.84, 0.88, 0.96), mDate * 0.82 * pres);
    }

    FragColor = vec4(col,1.);
}
