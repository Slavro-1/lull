float relief(vec2 uv) {
    return dot(texture(u_Pass0,uv).rgb,vec3(.41,.66,.38));
}

// The Sobel stencil preserves very fine relief in the moving tips.
vec2 sobel(vec2 uv, vec2 d) {
    float tl = relief(uv+vec2(-d.x,d.y)), tr = relief(uv+d);
    float bl = relief(uv-d), br = relief(uv+vec2(d.x,-d.y));
    float l = relief(uv-vec2(d.x,0)), r = relief(uv+vec2(d.x,0));
    float b = relief(uv-vec2(0,d.y)), t = relief(uv+vec2(0,d.y));
    return .125*vec2(tr+2.*r+br-tl-2.*l-bl, tr+2.*t+tl-br-2.*b-bl);
}

float occlusion(vec2 uv, vec2 stepUV, float h) {
    vec2 o = vec2(stepUV.x,-stepUV.y);
    vec4 rim = vec4(relief(uv+stepUV),relief(uv-stepUV),relief(uv+o),relief(uv-o));
    return dot(max(rim-h,vec4(0.)),vec4(.25));
}

// Stateless organic gilded vascular clock relief in local normalized space (never contaminates forage/diffuse buffers).
float vascularClockH(vec2 q) {
    float r = length(q);
    if (r > 0.44) return 0.0;
    float hrP = fract((mod(u_Clock.x, 12.0) + u_Clock.y / 60.0) / 12.0);
    float mnP = fract((u_Clock.y + u_Clock.z / 60.0) / 60.0);

    // Subtle organic vascular ring + 12 swollen golden spore nodes
    float aUp = atan(q.x, q.y);
    float ringR = 0.365 + 0.006 * sin(aUp * 12.0) + 0.003 * sin(aUp * 24.0 + 1.2);
    float dRing = abs(r - ringR) - 0.0062;
    float hRing = smoothstep(0.014, -0.004, dRing) * 0.58;

    float stepA = 6.2831853 / 12.0;
    float k = round(aUp / stepA);
    float aK = k * stepA;
    bool isCard = mod(abs(k), 3.0) < 0.5;
    vec2 nPos = vec2(sin(aK), cos(aK)) * 0.365;
    float dNode = length(q - nPos) - (isCard ? 0.022 : 0.014);
    float hNode = smoothstep(0.015, -0.006, dNode) * (isCard ? 1.00 : 0.78);

    // Organic tapered vascular hour trunk & minute hypha
    float gnarl = 0.0038 * sin(r * 38.0 + aUp * 3.0);
    float dHr = fun_clock_hand(q, hrP, 0.228, 0.048, 0.021, 0.0088) + gnarl;
    float hHr = smoothstep(0.015, -0.006, dHr) * 1.02;

    float dMn = fun_clock_hand(q, mnP, 0.326, 0.060, 0.0135, 0.0055) + gnarl * 0.7;
    float hMn = smoothstep(0.013, -0.005, dMn) * 0.92;

    float hHub = smoothstep(0.038, 0.008, r) * 1.08;
    return max(max(hHr, hMn), max(max(hRing, hNode), hHub));
}

void main() {
    vec2 uv = v_UV;
    vec2 d = 1./u_Resolution;
    float asp = u_Resolution.x / u_Resolution.y;
    vec2 p = (gl_FragCoord.xy-.5*u_Resolution)/u_Resolution.y;
    vec4 field = texture(u_Pass0,uv);
    float h = relief(uv);
    vec2 g = sobel(uv,d);
    float ao = exp(-3.8*occlusion(uv,3.*d,h) - 1.75*occlusion(uv,10.*d,h));

    // Built-in Compact Gilded Vascular Hyphae Dial tucked in the lower-right (center mycelium network untouched)
    float clockM = 0.0;
    float clockPres = mix(1.0, 0.68, u_ClockSubtle);
    vec2 clockOrg = vec2(0.5 * asp - 0.245, -0.245);
    float clockScale = 0.42;
    vec2 qClock = (p - clockOrg) / clockScale;
    float rClock = length(qClock);
    if (u_BuiltinClock > .5 && rClock < 0.45) {
        // Softly recess competing Physarum filaments strictly inside the compact corner dial
        float basin = smoothstep(0.42, 0.30, rClock) * clockPres;
        h *= mix(1.0, 0.24, basin);
        g *= mix(1.0, 0.24, basin);
        field.xy *= mix(1.0, 0.28, basin);

        float ch = vascularClockH(qClock);
        if (ch > 0.001) {
            float eps = 0.0045;
            vec2 cg = vec2(vascularClockH(qClock + vec2(eps, 0.0)) - vascularClockH(qClock - vec2(eps, 0.0)),
                           vascularClockH(qClock + vec2(0.0, eps)) - vascularClockH(qClock - vec2(0.0, eps))) / (2.0 * eps);
            // Texture vascular clock relief subtly with live underlying Physarum field
            float liveTex = 0.86 + 0.28 * clamp(field.x + field.y, 0.0, 1.0);
            clockM = clamp(ch * clockPres, 0.0, 1.0);
            h = max(h, ch * 0.88 * liveTex * clockPres);
            g += cg * (0.0022 * clockPres);
            ao = mix(ao, 1.0, clockM * 0.78);
        }
    }

    vec2 seed = fun_hash22(floor(gl_FragCoord.xy));
    float brush = fun_noise2(gl_FragCoord.xy*vec2(.034,.85))-.5;
    vec3 n = normalize(vec3(-g*18.+.075*(seed-.5)+vec2(.0,brush*.14),1.));
    vec2 lamp = vec2(.52,.38)*vec2(cos(.16*u_Time+1.9),sin(.16*u_Time+1.9));
    vec3 l = normalize(vec3(lamp-p,.52));
    vec3 v = vec3(0,0,1), halfV = normalize(l+v);
    float nl = max(0.,dot(n,l)), nh = max(0.,dot(n,halfV));
    float spot = .37+1.1*exp(-2.85*dot(lamp-p,lamp-p));
    float mineral = max(smoothstep(.04,.48,h-.25*field.z), clockM * 0.92);
    float gold = max(smoothstep(.48,1.0,field.x + .23*field.y), smoothstep(0.18, 0.78, clockM));
    float patina = fun_fbm(p*6.8);
    vec3 bronze = mix(vec3(.008,.012,.012),vec3(.064,.034,.016),patina*patina);
    bronze *= .87 + brush*.32 + .21*seed.x;
    vec3 base = mix(bronze,mix(vec3(.60,.49,.33),vec3(.51,.196,.026),gold),mineral);
    // GGX distribution, Schlick Fresnel and Smith masking for the three materials.
    float a = mix(.41,.26,mineral)-.11*gold;
    float den = nh*nh*(a*a-1.)+1.;
    float D = a*a / (3.14159*den*den);
    float k = .5*a;
    vec3 f0 = mix(vec3(.036),vec3(.91,.54,.14),gold);
    vec3 F = f0+(1.-f0)*pow(1.-max(dot(halfV,v),0.),5.);
    float vis = .25/(mix(nl,1.,k)*mix(n.z,1.,k));
    vec3 color = base*(.095+.85*spot*nl) + F*D*vis*spot*nl*.53;
    color += vec3(.28,.36,.4)*pow(1.-n.z,3.)*mineral;
    color += vec3(.61,.221,.024)*gold*(.06+field.x*field.x + clockM * 0.36);
    if (u_TouchEnergy > .001) {
        // Only living tips and their fresh deposits catch the amber light.
        vec2 offset = (uv-u_TouchUV)*u_Resolution/u_Resolution.y;
        float warmth = u_TouchEnergy*exp(-46.*dot(offset,offset));
        color += vec3(.45,.19,.033)*warmth*(field.x+.25*field.w);
    }
    color *= ao*(.94+.12*seed.y);

    // Classic Gilded Kintsugi Bronze Cartouche (upper-left)
    if (u_ClassicClock > .5) {
        vec2 sc = vec2(v_UV.x * u_Resolution.x / u_Resolution.y, v_UV.y);
        vec2 org = vec2(0.072, 0.874);
        vec2 lp = sc - org;
        float aa = 1.15 / u_Resolution.y;
        float pres = mix(1.0, 0.64, u_ClockSubtle);

        float dRec = fun_sd_rounded_box(lp - vec2(0.118, -0.023), vec2(0.144, 0.068), 0.014);
        float mRec = 1.0 - smoothstep(-aa, 0.018, dRec);
        float mRim = 1.0 - smoothstep(-aa, aa, abs(dRec) - 0.0008);
        color = mix(color, vec3(0.022, 0.018, 0.014), mRec * 0.78 * pres);

        float shimmer = 0.86 + 0.22 * sin(lp.x * 28.0 + lp.y * 18.0 + u_Time * 0.35);
        vec3 leafGold = vec3(0.98, 0.79, 0.40) * shimmer;
        vec3 ivory = vec3(0.98, 0.94, 0.86);

        float tH = 0.054;
        float dTime = fun_clock_time_d(lp / tH, true, 0) * tH;
        float mTime = 1.0 - smoothstep(0.0020 - aa, 0.0020 + aa, dTime);

        float barW = 0.236;
        float kintsugiY = -0.041 + 0.0018 * (fun_noise2(vec2(lp.x * 26.0, 3.1)) - 0.5);
        float dVein = max(abs(lp.y - kintsugiY) - 0.00085, max(-lp.x, lp.x - barW));
        float mVein = 1.0 - smoothstep(-aa, aa, dVein);

        float dH = 0.0145;
        float dDate = fun_clock_date_d((lp - vec2(0.0, -0.063)) / dH, 0) * dH;
        float mDate = 1.0 - smoothstep(0.00095 - aa, 0.00095 + aa, dDate);

        color = mix(color, leafGold, max(mRim * 0.36, mVein * 0.82) * pres);
        color = mix(color, ivory, mTime * 0.95 * pres);
        color = mix(color, mix(ivory, leafGold, 0.45), mDate * 0.84 * pres);
    }

    FragColor = vec4(color,1.);
}
