// Two split fountains and a key plate. Layout units are ninths of the sheet.
const float PI = 3.14159265;

float cover(float d, float px) {
    return 1. - smoothstep(-px, px, d);
}

// Unroll a double bend into (signed distance, arc length). The cut between
// the circles follows their common tangent, including as the bend travels.
vec2 bend(vec2 p, float radius) {
    float side = p.y > 0. ? 1. : -1.;
    vec2 q = vec2(radius, 0.) + side * p;
    if (q.x < 0.)
        return vec2(side * (q.y - radius), side * (q.x - PI*.5*radius));
    return vec2(side * (length(q) - radius),
                side * radius * (atan(q.x, q.y) - PI*.5));
}

void main() {
    float t = u_Time * (.21 + 1.04*u_Param0.x);
    float still = smoothstep(.15, 1., u_Stillness);
    vec2 p = (v_UV-.5) * vec2(u_Resolution.x/u_Resolution.y, -1.) * 9.;
    p *= 1.+.18*(1.-smoothstep(.56,1.77,u_Resolution.x/u_Resolution.y));
    p += vec2(8.,4.5);
    float px = .64 * fwidth(p.y);
    float grain = fun_hash12(floor(gl_FragCoord.xy))-.5;
    float tooth = fun_noise2(46.*p)-.5;
    float wash = fun_noise2(p*vec2(8.,1.3))-.5;
    vec2 reg = (.002 + .014*u_Param0.y) *
               vec2(sin(.17*t) + tooth, cos(.135*t) + .41*grain);
    vec3 paper = vec3(1.18, 1.01, .729);
    vec3 blue = vec3(.011,.047,.664);
    vec3 scarlet = vec3(1.13,.055,.014);
    vec3 yellow = vec3(1.42,.43,.018);
    vec3 carbon = vec3(.008,.015,.024);
    vec3 c = paper;

    // The coloured plate is the vertical counterpart of the black one.
    vec2 origin = vec2(9.27+.34*sin(.089*t),4.5+.44*sin(.137*t));
    vec2 q = p-origin+reg;
    float side = q.y < 0. ? 1. : -1.;
    vec2 arc = vec2(2.48,0.) + side*q;
    vec2 vertical = side*vec2(length(arc)-2.48, 2.48*atan(arc.y,arc.x));
    // Continue both free ends past the trim instead of following the circle.
    if (q.x < -2.48 && q.y >= 0.) vertical = vec2(-q.x-4.96, -PI*2.48-q.y);
    if (q.x > 2.48 && q.y < 0.) vertical = vec2(4.96-q.x, PI*2.48-q.y);
    float d = abs(vertical.x) - 1.23;
    float boundary = vertical.y + 1.7*sin(.107*t) + .48*vertical.x;
    vec3 pigment = mix(blue, scarlet, smoothstep(-px,px,boundary));
    float rim = cover(abs(vertical.x-.91)-.028,px);
    pigment = mix(pigment, paper, rim*(.16+.72*still));

    vec2 center = vec2(8.36+.51*cos(.093*t),4.45+.41*cos(.119*t));
    vec2 run = bend(p-center-reg, 2.13);
    float track = run.x * 5.3;
    float line = floor(track+.5);
    float gap = .335 + .066*sin(.22*t + .48*line);
    float width = max(px*5.3, .0001);
    float stripes = cover(abs(track-line)-gap,width) * cover(abs(track)-5.5,width);
    stripes = mix(stripes, .66*cover(abs(track)-5.5,width), smoothstep(.23,.58,width));
    // Short gaps move continuously through the type, like rests in a score.
    float s = run.y + .68*sin(.12*t+line*.33) - t*.38 - .27*line;
    float rest = cover(abs(mod(s+6.,12.)-6.)-.66,px);
    vec3 key = mix(carbon, yellow, rest);
    float under = 1.-smoothstep(2.65,5.14,abs(vertical.y));
    // Composite once per pixel. Splitting stripe coverage across two blends
    // would leave a hairline at the switch between over and under.
    float ink = cover(d,px);
    vec3 overprint = pigment * mix(vec3(1.),key,.69*u_Param0.y*stripes*under);
    c = mix(c,overprint,ink);
    c = mix(c,key,stripes*(1.-ink*under));

    vec2 dotPos = p - vec2(1.78+.15*sin(.12*t),3.92+.25*cos(.161*t));
    c = mix(c,scarlet,cover(length(dotPos)-1.08,px));
    vec2 sun = q+vec2(2.48,.03);
    float circle = cover(length(sun)-1.15,px);
    c = mix(c,yellow,circle);
    vec2 moon = q-vec2(2.48,.0);
    float disc = length(moon);
    float rings = 2.*PI*(disc*6. - .19*t);
    float density = 1. - smoothstep(.9,3., fwidth(rings));
    float tone = mix(.54, smoothstep(-.3,.13,cos(rings)),density);
    if (u_BuiltinClock > .5) {
        // Built-in Swiss Screenprint Kinetic Disc Clock inside the moving moon disc
        float pres = mix(1.0, 0.68, u_ClockSubtle);
        float outerM = cover(disc - 1.12, px);
        float innerM = cover(disc - 0.90, px);
        // Kinetic concentric rings restricted to the outer bezel annulus
        c = mix(c, mix(paper, carbon, tone), outerM);
        // Crisp cream paper face inside the annulus + fine carbon inner border
        c = mix(c, paper, innerM);
        c = mix(c, carbon, cover(abs(disc - 0.90) - 0.016, px));

        if (disc < 0.96) {
            vec2 dm = vec2(moon.x, -moon.y); // Y-up in poster coordinates
            float hrP = fract((mod(u_Clock.x, 12.0) + u_Clock.y / 60.0) / 12.0);
            float mnP = fract((u_Clock.y + u_Clock.z / 60.0) / 60.0);

            // 12 Swiss modernist baton indices around the paper dial
            float aUp = atan(dm.x, dm.y);
            float stepA = 2.0 * PI / 12.0;
            float k = round(aUp / stepA);
            float modA = aUp - k * stepA;
            bool is12 = abs(k) < 0.5;
            bool isCard = mod(abs(k), 3.0) < 0.5;
            float rIn = isCard ? 0.72 : 0.77;
            float hw = isCard ? 0.028 : 0.015;
            float dTick = max(abs(modA) * disc - hw, max(rIn - disc, disc - 0.855));
            c = mix(c, is12 ? scarlet : carbon, cover(dTick, px) * pres);

            // Hour hand: bold cobalt Bauhaus baton
            float dHr = fun_clock_hand(dm, hrP, 0.52, 0.13, 0.058, 0.044);
            c = mix(c, blue, cover(dHr, px) * pres);

            // Minute hand: long vermilion Swiss graphic blade
            float dMn = fun_clock_hand(dm, mnP, 0.76, 0.17, 0.036, 0.022);
            c = mix(c, scarlet, cover(dMn, px) * pres);

            // Compact pulsing cobalt hub with paper pinhole
            float hubR = 0.105 + 0.015 * sin(.23 * t);
            c = mix(c, carbon, cover(disc - hubR - 0.015, px) * pres);
            c = mix(c, blue, cover(disc - hubR, px) * pres);
            c = mix(c, paper, cover(disc - 0.034, px) * pres);
        }
    } else {
        c = mix(c,mix(paper,carbon,tone),cover(disc-1.12,px));
        c = mix(c,blue,cover(disc-.39-.12*sin(.23*t),px));
    }

    // Small islands of foil appear in the unprinted margin after settling.
    vec2 marks = (p-vec2(1.05,8.03))*vec2(6.,1.);
    float tick = floor(marks.x+.5);
    float foil = cover(length(vec2((marks.x-tick)/6.,marks.y))-.048,px);
    c = mix(c,yellow,foil*step(0.,tick)*smoothstep(tick,tick+1.,still*10.));

    // Classic Swiss Screenprint Poster Colophon (overprinted on cream stock before paper tooth)
    if (u_ClassicClock > .5) {
        vec2 sc = vec2(v_UV.x * u_Resolution.x / u_Resolution.y, v_UV.y);
        vec2 org = vec2(0.062, 0.875);
        vec2 lp = sc - org;
        float aa = 1.15 / u_Resolution.y;
        float pres = mix(1.0, 0.66, u_ClockSubtle);

        float tH = 0.064;
        float dTime = fun_clock_time_d(lp / tH, true, 0) * tH;
        float mTime = 1.0 - smoothstep(0.0028 - aa, 0.0028 + aa, dTime);

        /* Crisp Bauhaus vermilion index bar + hairline grid rule */
        float dRedBar = max(abs(lp.y + 0.044) - 0.0022, max(-lp.x, lp.x - 0.056));
        float mRedBar = 1.0 - smoothstep(-aa, aa, dRedBar);
        float dGridRule = max(abs(lp.y + 0.044) - 0.0007, max(-(lp.x - 0.064), lp.x - 0.248));
        float mGridRule = 1.0 - smoothstep(-aa, aa, dGridRule);

        float dH = 0.0155;
        float dDate = fun_clock_date_d((lp - vec2(0.0, -0.068)) / dH, 0) * dH;
        float mDate = 1.0 - smoothstep(0.0011 - aa, 0.0011 + aa, dDate);

        /* Adaptive ink if cobalt/red ink travels underneath */
        float bgLuma = dot(c, vec3(0.2126, 0.7152, 0.0722));
        vec3 inkCol = mix(paper * 0.96, carbon, smoothstep(0.25, 0.55, bgLuma));
        c = mix(c, inkCol, mTime * 0.96 * pres);
        c = mix(c, scarlet, mRedBar * 0.95 * pres);
        c = mix(c, inkCol, mGridRule * 0.35 * pres);
        c = mix(c, inkCol, mDate * 0.86 * pres);
    }

    c *= (1. + (.27*grain+.26*tooth+.09*wash)*(.28+u_Param0.z));
    FragColor = vec4(c,1.);
}
