float height(vec2 uv) {
    return dot(texture(u_Pass1,uv).rg,vec2(.35,.65));
}

void main() {
    vec2 p = (gl_FragCoord.xy-.5*u_Resolution)/u_Resolution.y;
    vec2 uv = v_UV, inv = 1.0/u_Resolution;
    vec2 st = mat2(.96,.28,-.28,.96)*p;
    vec2 r = fun_hash22(floor(gl_FragCoord.xy));
    float layers = fun_fbm(st*vec2(7.,22.));
    float grit = fun_noise2(st*vec2(210.,430.) + 6.0*layers);
    float mica = fun_noise2(st*vec2(86.,780.) + 12.0*layers);
    float light = exp(-1.8*dot(p+vec2(.28,-.31),p+vec2(.28,-.31)));
    float rim = exp(-abs(st.y-.56)*8.);
    vec3 stone = mix(vec3(.005,.008,.012), vec3(.025,.033,.042),light)
               + vec3(.024,.015,.008)*rim;
    stone *= (.55+.49*layers+.29*grit+.16*mica) * (.74+.49*r.x);
    stone += .035*smoothstep(.88,1.,grit)*r.y;

    vec2 key = normalize(vec2(-.75+.32*sin(.22*u_Time),.89));
    float hill = height(uv);
    float shadow = height(uv+inv*key*3.5);
    float ao = texture(u_Pass1,uv).x;
    stone *= exp(-3.5*shadow-1.2*ao);
    float sand = texture(u_Pass0,uv).r;
    vec2 dx = vec2(inv.x*2.,0.);
    vec2 dy = vec2(0.,inv.y*2.);
    vec2 slope = vec2(height(uv-dx)-height(uv+dx),height(uv-dy)-height(uv+dy));
    float gleam = clamp(.56 + dot(slope,key)*1.2,.05,1.);
    vec2 facet = fun_hash22(floor(gl_FragCoord.xy)+81.3)-.5;
    vec3 n = normalize(vec3(1.8*slope + 2.35*facet,1.));
    vec3 l = normalize(vec3(key,.78));
    float flash = pow(max(dot(n,normalize(l+vec3(0,0,1))),0.),46.);
    vec3 brass = mix(vec3(.38,.144,.029),vec3(1.,.666,.263),r.y);
    float keyPower = (.56+light*.8+.29*rim);
    brass *= (.17+.82*gleam) * (.21+.96*max(0.,dot(n,l))) * keyPower;
    brass += vec3(3.9,2.56,1.10)*flash*keyPower;
    brass += vec3(.18,.113,.065) * pow(max(0.,dot(n,normalize(vec3(-key,.56)))),8.);
    vec3 col = mix(stone+vec3(.084,.042,.012)*ao*gleam,brass,sand);

    // Built-in Engraved Brass Acoustic Slate Inlay (upper-left corner)
    if (u_BuiltinClock > .5) {
        vec2 sc = vec2(v_UV.x * u_Resolution.x / u_Resolution.y, v_UV.y);
        vec2 org = vec2(0.072, 0.874);
        vec2 lp = sc - org;
        float aa = 1.15 / u_Resolution.y;
        float pres = mix(1.0, 0.64, u_ClockSubtle);

        /* Subtle quiet slate recess so shimmering sand never obscures legibility */
        float dRec = fun_sd_rounded_box(lp - vec2(0.118, -0.023), vec2(0.144, 0.068), 0.014);
        float mRec = 1.0 - smoothstep(-aa, 0.014, dRec);
        float mBevel = 1.0 - smoothstep(-aa, aa, abs(dRec) - 0.0008);
        col = mix(col, stone * 0.72, mRec * 0.76 * pres);

        vec3 inlayGold = vec3(0.96, 0.74, 0.36) * (0.86 + 0.20 * light);
        vec3 warmCream = vec3(0.98, 0.91, 0.76);

        float tH = 0.054;
        float dTime = fun_clock_time_d(lp / tH, true, 0) * tH;
        float mTime = 1.0 - smoothstep(0.0020 - aa, 0.0020 + aa, dTime);

        /* Subtle standing-wave acoustic harmonic line beneath numerals */
        float barW = 0.236;
        float waveY = -0.041 + 0.0022 * sin(lp.x * 84.0) * cos(u_Time * 1.4);
        float dWave = max(abs(lp.y - waveY) - 0.00075, max(-lp.x, lp.x - barW));
        float mWave = 1.0 - smoothstep(-aa, aa, dWave);

        float dH = 0.0145;
        float dDate = fun_clock_date_d((lp - vec2(0.0, -0.063)) / dH, 0) * dH;
        float mDate = 1.0 - smoothstep(0.00095 - aa, 0.00095 + aa, dDate);

        col = mix(col, inlayGold, (mBevel * 0.35 + mWave * 0.78) * pres);
        col = mix(col, warmCream, mTime * 0.95 * pres);
        col = mix(col, inlayGold, mDate * 0.84 * pres);
    }

    FragColor = vec4(col,1);
}
