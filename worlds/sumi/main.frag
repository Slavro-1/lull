// Thin kozo fibres laminated at different angles in the mould.
float strands(vec2 p) {
    vec2 q = p + vec2(2.6,1.8)*fun_noise2(p*.032);
    float a = fun_noise2(q*vec2(.052,.62));
    q = mat2(.67,.742,-.742,.67)*q;
    float b = fun_noise2(q*vec2(.083,.63));
    q = mat2(.64,.768,-.768,.64)*q;
    return a+.82*b+.73*fun_noise2(q*vec2(.073,.58));
}

float thread(float val, float width) {
    float grad = max(fwidth(val),.000012);
    return 1.-smoothstep(width-.48,width+.48,abs(val)/grad);
}

void main() {
    vec2 px = gl_FragCoord.xy;
    vec2 p = (px-.5*u_Resolution)/u_Resolution.y;
    vec2 r = fun_hash22(floor(px));
    float fibre = strands(px);
    vec3 normal = normalize(vec3(-.27*dFdx(fibre),-.27*dFdy(fibre),1.));
    float grain = fun_noise2(px*.42);
    float tooth = fun_fbm(p*28.+vec2(.6,2.9));
    float pool = fun_fbm(p*5.2+38.);
    float shade = dot(normal,normalize(vec3(-.48,.71,.54)));
    vec3 sheet = vec3(.98,.765,.53)*(.82+.19*tooth+.14*pool);
    sheet *= .76+.42*shade+.13*(r.y-.5)+.12*(grain-.5);
    sheet *= 1.+.13*max(0.,fibre-1.68)-.16*max(.73-fibre,0.);

    vec2 uv = v_UV+(vec2(tooth,pool)-.5)*.0024 + (r-.5)*.72/u_Resolution;
    vec3 ink = texture(u_Pass3,uv).rgb;
    float wood = (grain-.5)*.16+(r.x-.5)*.12+(fibre-1.3)*.09;

    // Built-in Wet Calligraphic Sumi Brushwork tucked into the lower-right ma space (authentic scroll colophon)
    float calligDensity = 0.0;
    float sealMask = 0.0;
    if (u_BuiltinClock > .5) {
        float asp = u_Resolution.x / u_Resolution.y;
        vec2 org = vec2(0.5 * asp - 0.30, -0.34);
        vec2 cp = (p - org) / 0.106;
        if (abs(cp.x) < 3.1 && abs(cp.y) < 1.25) {
            float pres = mix(1.0, 0.65, u_ClockSubtle);
            // Calm local ma breathing space strictly in the lower-right corner; center ink river flows untouched
            float boxFade = smoothstep(3.05, 2.15, abs(cp.x)) * smoothstep(1.22, 0.78, abs(cp.y));
            float clearZone = exp(-dot(cp * vec2(0.45, 0.92), cp * vec2(0.45, 0.92))) * boxFade;
            ink.xy *= mix(1.0, 0.18, clearZone * pres);
            if (abs(cp.x) < 2.35 && abs(cp.y) < 0.85) {
                vec2 bw = cp + vec2(tooth - 0.5, pool - 0.5) * 0.044;
                float dBrush = fun_clock_time_d(bw, false, 1);
                // Organic loaded-fude stroke modulation + dry-brush kozo fiber bleed
                float brushW = 0.068 + 0.015 * sin(cp.x * 4.8 + cp.y * 3.4) + 0.011 * (tooth - 0.5);
                float stroke = 1.0 - smoothstep(brushW - 0.022, brushW + 0.026, dBrush);
                float bleed = exp(-max(0.0, dBrush - brushW) * 20.0) * 0.24 * (0.45 + 0.55 * grain);
                float kasure = clamp(0.84 + 0.30 * (tooth - 0.45) + 0.14 * (fibre - 1.3), 0.55, 1.15);
                calligDensity = (stroke * 1.58 * kasure + bleed) * pres;
            }
            // Restrained single vermilion artist hanko seal tucked to the lower-right of the brushwork
            vec2 sp = cp - vec2(2.08, -0.30);
            if (abs(sp.x) < 0.24 && abs(sp.y) < 0.24) {
                float sAA = 0.016;
                float dOut = fun_sd_rounded_box(sp, vec2(0.125, 0.125), 0.018);
                float dIn = fun_sd_rounded_box(sp, vec2(0.078, 0.078), 0.008);
                float dCross = min(abs(sp.x) - 0.014, abs(sp.y) - 0.014);
                float rawSeal = max(1.0 - smoothstep(-sAA, sAA, max(dOut, -dIn)),
                                    (1.0 - smoothstep(-sAA, sAA, max(dOut, dCross))) * 0.85);
                sealMask = rawSeal * clamp(0.82 + 0.28 * (tooth - 0.45), 0.60, 1.0) * pres;
            }
        }
    }

    float density = (.97*ink.x+.39*ink.y)*(1.+wood+.57*(tooth-.485)) + calligDensity;
    float stain = smoothstep(.019,.082,density);
    float black = smoothstep(.32,1.45,density);
    vec3 carbon = mix(vec3(.016,.038,.064),vec3(.004,.006,.010),black);
    carbon *= .64+.67*shade+wood+tooth*.27;
    vec3 transmittance = exp(-pow(max(0.,density),1.3)*vec3(10.2,8.7,7.13));
    vec3 col = mix(carbon,sheet,transmittance);
    if (sealMask > 0.001) {
        vec3 cinnabar = vec3(0.66, 0.10, 0.07) * (0.82 + 0.34 * shade + 0.18 * tooth);
        col = mix(col, cinnabar, sealMask * 0.90);
    }
    // Granulated pigment banks build up on the advancing wet front.
    float lip = thread(ink.x+.4*ink.y-.115,1.8);
    col *= 1.-.25*lip*(.6+tooth);

    float leaf = fun_noise2(px*.091);
    float glint = fun_noise2(px*.29);
    float vein = thread(texture(u_Pass3,v_UV).z,.41+.91*leaf)*stain;
    float offshoot = thread(ink.x-.35,.79)*smoothstep(.39,.69,pool);
    float foil = max(vein,offshoot)*smoothstep(.25,.48,tooth+.18*wood);
    float dust = smoothstep(.73,.93,glint)*smoothstep(.71,.94,leaf);
    foil = max(foil,dust*stain);
    vec3 gold = vec3(1.24,.573,.084)*(.42+.7*glint+.63*wood);
    gold += vec3(1.4,.88,.26)*pow(leaf,4.)*(.58+.42*sin(7.*p.x+u_Time*.37));
    col = mix(col,gold,foil);

    vec2 edges = min(px,u_Resolution-px);
    float edge = min(edges.x,edges.y)-11.-11.*(tooth-.5)-3.8*(grain-.5)-5.*(pool-.5)-3.*wood;
    vec3 backing = vec3(.058,.039,.027)*(.78+.34*r.x);
    col *= 1.+.34*exp(-abs(edge)*.41);
    col = mix(backing,col,smoothstep(-.9,.9,edge));

    // Classic Vermilion Hanko Chop & Sumi Colophon stamped directly into the washi paper
    if (u_ClassicClock > .5) {
        float asp = u_Resolution.x / u_Resolution.y;
        vec2 sc = vec2(v_UV.x * asp, v_UV.y);
        vec2 org = vec2(asp - 0.115, 0.815);
        vec2 lp = sc - org;
        float aa = 1.15 / u_Resolution.y;
        float pres = mix(1.0, 0.64, u_ClockSubtle);

        /* Absorb handmade washi paper tooth so the ink sits physically inside the fibers */
        float paperAbsorb = clamp(0.84 + 0.24 * (tooth - 0.5) + 0.12 * (grain - 0.5), 0.70, 1.0);
        vec3 sumiInk = vec3(0.045, 0.058, 0.088) * (0.90 + 0.16 * tooth);
        vec3 cinnabar = vec3(0.68, 0.11, 0.08) * (0.88 + 0.22 * tooth);

        float tH = 0.056;
        float dStack = fun_clock_stack_d(lp / tH) * tH;
        float mStack = (1.0 - smoothstep(0.0024 - aa, 0.0024 + aa, dStack)) * paperAbsorb;

        /* Vertical cinnabar seal rule + carved square artist chop stamp */
        float ruleX = 0.058;
        float dRule = max(abs(lp.x - ruleX) - 0.0010, abs(lp.y - 0.006) - 0.062);
        float mRule = (1.0 - smoothstep(-aa, aa, dRule)) * paperAbsorb;

        vec2 cp = lp - vec2(ruleX, -0.068);
        float dChopOuter = fun_sd_rounded_box(cp, vec2(0.0115, 0.0115), 0.0015);
        float dChopInner = fun_sd_rounded_box(cp, vec2(0.0068, 0.0068), 0.0008);
        float dChopMark = min(abs(cp.x) - 0.0011, abs(cp.y) - 0.0011);
        float chopInk = max(1.0 - smoothstep(-aa, aa, max(dChopOuter, -dChopInner)),
                            (1.0 - smoothstep(-aa, aa, max(dChopOuter, dChopMark))) * 0.88) * paperAbsorb;

        float dH = 0.0135;
        float dDate = fun_clock_date_d((lp - vec2(0.064, -0.100)) / dH, 2) * dH;
        float mDate = (1.0 - smoothstep(0.0010 - aa, 0.0010 + aa, dDate)) * paperAbsorb;

        /* Subtle paper lightening only if dark ink current passes behind numerals */
        float bgLuma = dot(col, vec3(0.2126, 0.7152, 0.0722));
        float darkBehind = 1.0 - smoothstep(0.22, 0.52, bgLuma);
        vec3 effInk = mix(sumiInk, vec3(0.95, 0.90, 0.80), darkBehind * 0.85);

        col = mix(col, effInk, mStack * 0.92 * pres);
        col = mix(col, cinnabar, max(mRule * 0.86, chopInk * 0.92) * pres);
        col = mix(col, effInk, mDate * 0.78 * pres);
    }

    FragColor = vec4(col,1.);
}
