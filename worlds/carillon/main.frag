// Axonometric projection of a staggered array of hexagonal pistons.
// Heights are in projected row pitches. Only rows within reach of a
// pixel need to be tested, and only the visible key needs shading.
float sq(float x) { return x*x; }
float line(float x, float w) { return exp2(-sq(x/w)); }
float envelope(vec2 p, float t) {
    vec2 q = p*(.94-.60*u_Param0.y);
    float a = length(q-vec2(4.*sin(.13*t),-2.5+1.4*cos(.18*t)));
    float b = length(q+vec2(7.,3.*sin(.15*t)));
    float drive = .62*cos(a-.415*t)+.26*cos(b+.27*t)+.12*sin(q.x+q.y+.45*t);
    return .5+.5*drive;
}

// Per-key height & material role for the Built-in Porcelain Mechanical Key Dial.
// Returns vec3(height_amp, gilt_amt, ivory_amt).
vec3 clockKey(vec2 center, float t) {
    float wave = envelope(center, t);
    if (u_BuiltinClock < .5) return vec3(wave, 0.0, 0.0);

    // Compensate for .54 vertical axonometric compression so the dial is circular on screen.
    vec2 dp = vec2(center.x, center.y * .54) - vec2(0.0, -0.35);
    float dr = length(dp);
    float pres = mix(1.0, 0.72, u_ClockSubtle);

    // Calm porcelain basin inside the dial radius; full waves ripple around the outer garden.
    float basin = mix(0.09 + 0.12 * wave, wave, smoothstep(3.95, 5.8, dr));
    if (dr > 5.0) return vec3(basin, 0.0, 0.0);

    float hrP = fract((mod(u_Clock.x, 12.0) + u_Clock.y / 60.0) / 12.0);
    float mnP = fract((u_Clock.y + u_Clock.z / 60.0) / 60.0);

    // 12 perimeter hour keys at r = 4.20 (all 12 comfortably inside frame)
    float aUp = atan(dp.x, dp.y);
    float stepA = 6.2831853 / 12.0;
    float k = round(aUp / stepA);
    float aK = k * stepA;
    bool isCard = mod(abs(k), 3.0) < 0.5;
    vec2 pipPos = vec2(sin(aK), cos(aK)) * 4.20;
    float pipM = smoothstep(isCard ? 0.68 : 0.52, 0.12, length(dp - pipPos));

    // Proportional neighboring-key actuation for crisp continuous hand angle
    float dHr = fun_clock_hand(dp, hrP, 2.50, 0.42, 0.35, 0.23);
    float hrM = smoothstep(0.44, -0.12, dHr);

    float dMn = fun_clock_hand(dp, mnP, 3.68, 0.50, 0.29, 0.17);
    float mnM = smoothstep(0.40, -0.10, dMn);

    float hubM = smoothstep(0.68, 0.18, dr);

    float liftAdd = max(max(hrM * 0.74, mnM * 0.62), max(pipM * (isCard ? 0.58 : 0.40), hubM * 0.88));
    float amp = min(1.08, basin + liftAdd * pres);
    float giltAmt = clamp(max(hrM, max(hubM, pipM * (isCard ? 0.95 : 0.55))) * pres, 0.0, 1.0);
    float ivoryAmt = clamp(mnM * (1.0 - hrM * 0.65) * (1.0 - hubM) * pres, 0.0, 1.0);
    return vec3(amp, giltAmt, ivoryAmt);
}

vec3 enamel(vec2 hit, vec2 id, vec3 keyInfo, float lift, float aa, float t) {
    float level = keyInfo.x;
    float hue = u_Param0.z;
    float gap = .5-abs(hit.x);
    float top = .536-.5*abs(hit.x)-.8660254*hit.y;
    float border = .536-.5*abs(hit.x)-.8660254*abs(hit.y);
    // Recessed joints and a narrow fired bevel with a rolled gilt edge.
    float d = min(gap-.023,border-.059);
    float face = smoothstep(-aa,aa,d);
    float left = smoothstep(-aa,aa,-hit.x);
    float sideDepth = max(0.,-border);
    float grain = fun_hash12(id+14.);
    float value = smoothstep(.04,1.02,level+.08*(grain-.5));
    vec3 deep = mix(vec3(.033,.011,.059),vec3(.005,.035,.052),hue);
    vec3 mid = mix(vec3(.25,.091,.142),vec3(.033,.33,.328),hue);
    vec3 milk = mix(vec3(.94,.65,.44),vec3(.81,.93,.86),hue);
    vec3 glaze = mix(deep,mid,smoothstep(.13,.71,value));
    glaze = mix(glaze,milk,smoothstep(.46,1.,value));
    float gilt = (u_BuiltinClock > .5)
        ? max(keyInfo.y, smoothstep(.985,.994,grain) * (1.0 - step(0.05, keyInfo.z)))
        : smoothstep(.958,.974,grain);
    vec3 gold = vec3(1.,.535,.16);
    vec3 pearl = vec3(.98,.96,.92);
    glaze = mix(glaze, pearl, keyInfo.z * 0.92);
    vec3 cap = mix(glaze,gold*.64,gilt);
    float slope = clockKey(id+vec2(-1.,.866),t).x-level;
    float shade = exp2(-max(0.,slope*lift)*3.);
    float light = .34+.38*value-.32*hit.x+.29*hit.y;
    float sheen = line(.42*hit.x+.67*hit.y-.51*sin(.29*t+.2*id.x+.1*id.y),.24);
    vec3 tile = cap*light+vec3(.93,.97,1.)*(.009+.088*value)*sheen;
    tile += gold*gilt*(1.6*line(hit.x+.53*hit.y+.26,.082)+.42*sheen);
    tile += pearl*keyInfo.z*(.38 + .25*sheen);
    float rim = line(d-.027,aa+.009);
    tile *= 1.-.33*rim;
    tile += rim*(.044+.78*max(0.,hit.y-hit.x))*mix(milk,gold,gilt);
    float shine = line(abs(hit.x)-.29,.058);
    vec3 wall = mix(glaze*.56,gold*.52,gilt)*(.29+.66*left+.29*shine);
    wall += gold*(.27+.54*shine+.35*left)*line(sideDepth-.122,aa+.02);
    wall *= exp2(-sideDepth*2.8);
    wall *= .29+.71*smoothstep(.0,.06,gap);
    vec3 color = mix(wall,tile,face)*(.29+.71*shade);
    color *= .12+.88*smoothstep(-aa,aa,min(top-.023,gap-.006));
    // Light from a long window reflected by the slightly crowned glaze.
    float arc = hit.y-.26*sq(hit.x+.12)+.18*hit.x+.34*sin(.37*id.y+.13*t);
    color += face*vec3(.75,.89,1.)*line(arc-.17,.087)*(.012+.091*value);
    return color*(.90+.12*grain);
}

void main() {
    float t = u_Time;
    vec2 uv = (v_UV-.5)*vec2(u_Resolution.x/u_Resolution.y,1.);
    vec2 p = (uv-vec2(.015,.012)*u_Parallax)*11.6;
    p.y /= .54;
    float w = fwidth(p.x);
    float lift = .79+3.31*u_Param0.x;
    float row = floor((p.y-lift-.58)/.8660254);
    float blur = (u_BuiltinClock > .5)
        ? smoothstep(.24,.74,uv.y-.49*uv.x)*0.42
        : smoothstep(.02,.58,uv.y-.49*uv.x);
    float aa = w*(.73+blur*1.9);
    vec3 color = vec3(0.);
    float remaining = 1.;
    for(int i=0;i<9;i++) {
        float j = row+float(i);
        float offset = .5*mod(j,2.);
        vec2 center = vec2(floor(p.x-offset+.5)+offset,j*.8660254);
        vec3 keyInfo = clockKey(center,t);
        float amp = keyInfo.x;
        vec2 local = p-center-vec2(0.,lift*amp);
        float d = .536-.5*abs(local.x)-.8660254*local.y;
        // A partially covered silhouette also reveals the next row.
        float coverage = smoothstep(-aa,aa,d);
        if(coverage>0.) {
            color += remaining*coverage*enamel(local,center,keyInfo,lift,aa,t);
            remaining *= 1.-coverage;
            if(remaining<.001) break;
        }
    }
    color *= .982+.036*fun_noise2(p*31.);
    color = mix(color,vec3(.004,.008,.017),.98*blur);

    // Classic Glazed Celadon & Gilt Porcelain Plaque (upper-right)
    if (u_ClassicClock > .5) {
        float asp = u_Resolution.x / u_Resolution.y;
        vec2 sc = vec2(v_UV.x * asp, v_UV.y);
        vec2 org = vec2(asp - 0.192, 0.858) + u_Parallax * vec2(-0.003, -0.002);
        vec2 lp = sc - org;
        float aa = 1.15 / u_Resolution.y;
        float pres = mix(1.0, 0.64, u_ClockSubtle);

        vec2 box = vec2(0.146, 0.068);
        float dPlaque = fun_sd_rounded_box(lp, box, 0.014);
        float mPlaque = 1.0 - smoothstep(-aa, aa, dPlaque);
        float mRim = 1.0 - smoothstep(-aa, aa, abs(dPlaque) - 0.0010);
        float drop = (1.0 - smoothstep(0.0, 0.024, fun_sd_rounded_box(lp - vec2(0.003, -0.006), box, 0.014))) * 0.48;

        vec3 glaze = mix(vec3(0.018, 0.036, 0.048), vec3(0.032, 0.068, 0.074), 0.5 + 0.5 * lp.y / box.y);
        vec3 celadon = vec3(0.88, 0.96, 0.94);
        vec3 gilt = vec3(0.95, 0.78, 0.42);

        float tH = 0.050;
        float dTime = fun_clock_time_d((lp - vec2(0.0, 0.014)) / tH, true, 1) * tH;
        float mTime = 1.0 - smoothstep(0.0019 - aa, 0.0019 + aa, dTime);

        float dH = 0.0135;
        float dDate = fun_clock_date_d((lp - vec2(0.0, -0.032)) / dH, 1) * dH;
        float mDate = 1.0 - smoothstep(0.0009 - aa, 0.0009 + aa, dDate);

        /* Twin hexagonal gold inlay rivets at left & right plaque edges */
        vec2 hp = abs(lp) - vec2(box.x - 0.014, 0.0);
        float dHex = max(abs(hp.x) * 0.866025 + abs(hp.y) * 0.5, abs(hp.y)) - 0.0042;
        float mHex = 1.0 - smoothstep(-aa, aa, dHex);

        color *= 1.0 - drop * pres;
        vec3 plaqueCol = mix(color, glaze, 0.76);
        plaqueCol = mix(plaqueCol, gilt, max(mRim * 0.48, mHex * 0.90));
        plaqueCol = mix(plaqueCol, celadon, mTime * 0.96);
        plaqueCol = mix(plaqueCol, mix(celadon, gilt, 0.35), mDate * 0.84);
        color = mix(color, plaqueCol, mPlaque * pres);
    }

    FragColor = vec4(color,1.);
}
