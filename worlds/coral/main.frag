// Cubic B-spline basis and its analytic derivative. A single stencil
// reconstructs both relief layers and smooth normals at display resolution.
vec4 spline(float f) {
    float g = 1.-f;
    return vec4(g*g*g,4.-6.*f*f+3.*f*f*f,4.-6.*g*g+3.*g*g*g,f*f*f)/6.;
}
vec4 derivative(float f) {
    float g = 1.-f;
    return .5*vec4(-g*g,3.*f*f-4.*f,4.*g-3.*g*g,f*f);
}
void surface(vec2 uv, out vec2 height, out vec2 dx, out vec2 dy) {
    ivec2 size = textureSize(u_Pass0,0);
    vec2 pos = uv*vec2(size)-.5;
    ivec2 origin = ivec2(floor(pos))-1;
    vec2 f = fract(pos);
    vec4 bx = spline(f.x), by = spline(f.y);
    vec4 sx = derivative(f.x), sy = derivative(f.y);
    height = dx = dy = vec2(0.);
    for (int y=0; y<4; y++) {
        vec2 row = vec2(0), slope = vec2(0);
        for (int x=0; x<4; x++) {
            ivec2 coord = clamp(origin+ivec2(x,y),ivec2(0),size-1);
            vec2 h = texelFetch(u_Pass0,coord,0).yw;
            row += bx[x]*h;
            slope += sx[x]*h;
        }
        height += by[y]*row;
        dx += by[y]*slope;
        dy += sy[y]*row;
    }
}

float relief(vec2 p) {
    vec2 c = texture(u_Pass0,p).yw;
    return c.x+.24*c.y*(1.-smoothstep(.0,.20,c.x));
}

float horizon(vec2 uv, vec2 d, float h) {
    vec2 q = vec2(d.x,-d.y);
    vec4 occluders = vec4(relief(uv+d),relief(uv-d),relief(uv+q),relief(uv-q));
    return dot(max(occluders-h,0.),vec4(.25));
}

float ribbon(vec2 p, float t) {
    p += .47*sin(p.yx*1.8+t)+.26*sin(p.yx*2.7-t*.65);
    float crest = abs(sin(p.x+.47*sin(2.*p.y+t))+.82*cos(p.y+.58*sin(1.9*p.x-t)));
    return exp(-10.*crest)+.24*exp(-2.9*crest);
}

// Stateless calcified reef ridge distance (never contaminates Gray-Scott chemistry).
float coralClockD(vec2 q) {
    float organic = (fun_noise2(q * 6.5) - 0.5) * 0.024;
    return fun_clock_time_d(q, false, 1) + organic;
}

void main() {
    vec2 uv = v_UV;
    vec2 p = (gl_FragCoord.xy-.5*u_Resolution)/u_Resolution.y;
    vec2 c, dx, dy;
    surface(uv,c,dx,dy);

    // Built-in Calcified Reef Numerals tucked onto the lower-right reef shelf (center coral garden untouched)
    float coralClockMask = 0.0;
    if (u_BuiltinClock > .5) {
        float asp = u_Resolution.x / u_Resolution.y;
        vec2 org = vec2(0.5 * asp - 0.290, -0.320);
        vec2 cp = (p - org) / 0.098;
        if (abs(cp.x) < 2.50 && abs(cp.y) < 0.94) {
            float pres = mix(1.0, 0.68, u_ClockSubtle);
            float d0 = coralClockD(cp);
            // Dark abyssal reef moat around the calcified letters + raised carbonate ridge inside
            float moat = smoothstep(0.25, 0.12, d0);
            float ridge = smoothstep(0.115, 0.024, d0);
            if (moat > 0.001) {
                float eps = 0.014;
                float rX = smoothstep(0.115, 0.024, coralClockD(cp + vec2(eps, 0.0)))
                         - smoothstep(0.115, 0.024, coralClockD(cp - vec2(eps, 0.0)));
                float rY = smoothstep(0.115, 0.024, coralClockD(cp + vec2(0.0, eps)))
                         - smoothstep(0.115, 0.024, coralClockD(cp - vec2(0.0, eps)));
                // Depress competing coral plates in the surrounding trough
                float clearFactor = mix(1.0, 0.10, moat * (1.0 - ridge) * pres);
                c.x *= clearFactor;
                dx.x *= clearFactor;
                dy.x *= clearFactor;
                // Raise terraced calcified skeleton along the numerals, keeping live polyps (c.y) active!
                float targetH = 0.36 + 0.12 * c.y;
                c.x = mix(c.x, max(c.x, targetH), ridge * pres);
                dx.x += (rX / (2.0 * eps)) * 0.011 * pres;
                dy.x += (rY / (2.0 * eps)) * 0.011 * pres;
                coralClockMask = ridge * pres;
            }
        }
    }
    float flesh = smoothstep(.035,.215,c.x);
    float polyps = smoothstep(.063,.257,c.y);
    float h = c.x+.24*c.y*(1.-flesh);
    // Narrow mineral terraces on the outer folds and sunken polyp mouths.
    float rib = 108.*c.x + 1.55*fun_noise2(p*114.);
    float wave = 1.+.37*cos(rib)*flesh;
    float cup = smoothstep(.25,.39,c.y);
    vec2 slope = vec2(dx.x,dy.x)*22.*wave
               + vec2(dx.y,dy.y)*7.*(1.-flesh)*(1.-2.75*cup);
    vec2 grain = fun_hash22(floor(gl_FragCoord.xy))-.5;
    vec3 n = normalize(vec3(-slope+grain*.105,1.));
    vec2 d = 1./u_Resolution;
    float ao = exp(-7.5*horizon(uv,6.*d,h)-5.1*horizon(uv,17.*d,h)-3.4*horizon(uv,40.*d,h));
    float t = u_Time*.19;
    // Refract the moving light above the reef while the skeleton stays fixed.
    vec2 current = p;
    if (u_TouchEnergy > .001) {
        vec2 offset = (uv-u_TouchUV)*u_Resolution/u_Resolution.y;
        float front = (length(offset)-u_Touch.z)*12.;
        current += .095*u_TouchEnergy*exp(-front*front)*vec2(-offset.y,offset.x);
    }
    float caustic = ribbon(14.*current+.08*n.xy,t) + .38*ribbon(23.*current.yx-.13*n.xy,-.8*t);
    vec3 l = normalize(vec3(-.53+.14*sin(t),.71,.62));
    vec3 view = vec3(0,0,1);
    float diffuse = max(0.,.26+.74*dot(l,n));
    float spec = max(0.,dot(n,normalize(l+view)));
    float scatter = pow(1.-n.z,2.);
    float light = .63+.68*exp(-2.*dot(p-vec2(-.28,.25),p-vec2(-.28,.25)));
    float stain = fun_fbm(3.7*p+vec2(.06*t,.3));
    float rose = smoothstep(.475,.64,stain+.06*sin(9.*p.x+t*.24));
    vec3 bed = mix(vec3(.003,.012,.029),vec3(.009,.059,.072),stain);
    bed = mix(bed,vec3(.042,.34,.29),.61*polyps);
    bed *= 1.-.78*cup;
    vec3 enamel = mix(vec3(.023,.33,.27),vec3(.87,.138,.087),rose);
    float pearl = smoothstep(.29,.448,c.x+.28*(stain-.46));
    enamel = mix(enamel,vec3(.89,.89,.73),max(pearl*(1.-.73*rose), coralClockMask * 0.62));
    enamel *= .79+.14*cos(rib)+.25*fun_noise2(258.*p);
    vec3 base = mix(bed,enamel,flesh);
    float gloss = .12+.88*max(flesh,polyps*.67);
    vec3 col = base*(vec3(.073,.16,.22)+light*diffuse*(.84+.77*caustic));
    col += vec3(.25,.61,.63)*scatter*gloss*.24;
    col += vec3(.76,1.,1.)*(pow(spec,112.)*.88+pow(spec,16.)*.105)*gloss*(.8+caustic);
    col *= ao*(1.+grain.x*.11);
    col += vec3(.006,.019,.027)*(.6+caustic)*(.58+p.y);

    // Classic Caustic-Lit Deep Reef Tide Chronometer (upper-left)
    if (u_ClassicClock > .5) {
        vec2 sc = vec2(v_UV.x * u_Resolution.x / u_Resolution.y, v_UV.y);
        vec2 org = vec2(0.072, 0.874);
        vec2 lp = sc - org;
        float aa = 1.15 / u_Resolution.y;
        float pres = mix(1.0, 0.64, u_ClockSubtle);

        float dRec = fun_sd_rounded_box(lp - vec2(0.118, -0.023), vec2(0.144, 0.068), 0.016);
        float mRec = 1.0 - smoothstep(-aa, 0.018, dRec);
        float mRim = 1.0 - smoothstep(-aa, aa, abs(dRec) - 0.0008);
        col = mix(col, vec3(0.008, 0.028, 0.044), mRec * 0.78 * pres);

        float cShm = 0.88 + 0.20 * caustic;
        vec3 pearlInk = vec3(0.94, 0.96, 0.92) * cShm;
        vec3 reefCoral = vec3(0.98, 0.54, 0.44);
        vec3 seafoam = vec3(0.46, 0.92, 0.84);

        float tH = 0.054;
        float dTime = fun_clock_time_d(lp / tH, true, 0) * tH;
        float mTime = 1.0 - smoothstep(0.0020 - aa, 0.0020 + aa, dTime);

        /* Dual-tone tide line (coral + seafoam) */
        float barW = 0.236;
        float dBar = max(abs(lp.y + 0.041) - 0.0009, max(-lp.x, lp.x - barW));
        float mBar = 1.0 - smoothstep(-aa, aa, dBar);
        float tideFill = smoothstep(0.0, barW, lp.x);
        vec3 barCol = mix(reefCoral, seafoam, tideFill);

        float dH = 0.0145;
        float dDate = fun_clock_date_d((lp - vec2(0.0, -0.063)) / dH, 0) * dH;
        float mDate = 1.0 - smoothstep(0.00095 - aa, 0.00095 + aa, dDate);

        col = mix(col, seafoam, mRim * 0.28 * pres);
        col = mix(col, barCol, mBar * 0.85 * pres);
        col = mix(col, pearlInk, mTime * 0.96 * pres);
        col = mix(col, mix(pearlInk, seafoam, 0.35), mDate * 0.84 * pres);
    }

    FragColor = vec4(col,1.);
}
