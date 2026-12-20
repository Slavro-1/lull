// Winter cherries in transmitted light. The berry and the papery calyx
// share a moving stem, but have independent surfaces and lighting.
float sq(float x) { return x*x; }
float glow(vec2 p) { return exp2(-dot(p,p)); }
float cover(float d, float w) { return 1.-smoothstep(-w,w,d); }

// Two nearest cell distances approximate the branching secondary veins.
float lace(vec2 p, float w) {
    vec2 f = fract(p);
    vec2 base = floor(p);
    float a = 4., b = 4.;
    for(int y=-1;y<=1;y++) for(int x=-1;x<=1;x++) {
        vec2 k = vec2(x,y);
        vec2 h = k+.11+.78*fun_hash22(base+k)-f;
        float d = dot(h,h);
        b = min(b,max(a,d));
        a = min(a,d);
    }
    return cover(sqrt(b)-sqrt(a)-.046,w)*min(1.,.12/w);
}

void leaf(inout vec3 col, vec2 p, vec2 end, float size, float px) {
    float x = dot(p,end)/dot(end,end);
    float y = dot(p,normalize(vec2(-end.y,end.x)));
    float bend = sin(3.14159*clamp(x,0.,1.));
    y -= size*.56*bend*(1.35-x+.14*sin(7.5*x));
    float dist = abs(y)-size*bend*(1.23-.5*x);
    float veins = x*13.-abs(y)/size*2.4+1.2*sq(y/size);
    float striae = cos(6.283*veins)*(1.-smoothstep(.18,.49,fwidth(veins)));
    float fold = smoothstep(-px,px,y);
    vec3 green = mix(vec3(.006,.022,.019),vec3(.024,.079,.048),fold);
    green *= .49+.48*bend+.077*striae+.29*fun_noise2(p*114.);
    green += vec3(.107,.125,.052)*exp2(-sq(y/(px+.0006)))*bend;
    green += vec3(.09,.132,.067)*exp2(-sq(dist/(px+.001)))*fold;
    col = mix(col,green,cover(max(dist,max(-x,x-1.)*size),px)*step(.0001,bend));
}

float tilt(float phase) {
    float breeze = .024+.127*u_Param0.y;
    return .115*cos(phase)+breeze*(sin(.37*u_Time+phase)+.38*cos(.59*u_Time+phase));
}

float stalkX(float y, float phase) {
    return y*tilt(phase)+.063*sin(4.1*y)*cos(phase);
}

vec2 node(float size, float phase, float h) {
    return vec2(size*stalkX(-h/size,phase),h);
}

void cherry(inout vec3 col, vec2 p, vec2 attach, float size, float phase, float focus) {
    float t = u_Time;
    float px = (1./u_Resolution.y+focus)/size;
    vec2 a = (p-attach)/size;
    a.y = -a.y;
    float stem = a.x-stalkX(a.y,phase);
    a.x -= a.y*tilt(phase);
    float stalk = abs(stem)-.007-.009*exp(-sq(a.y*14.));
    vec3 fibre = vec3(.054,.061,.022)+vec3(.186,.127,.039)*exp2(-sq((stem+.004)*245.));
    col = mix(col,fibre,cover(max(a.y-.034,stalk),px));
    if(abs(a.x)>.83 || a.y<-.37 || a.y>1.25) return;
    float beat = .82+.13*sin(.62*t+phase)+.05*cos(t*.93+phase);
    float energy = (.16+1.25*u_Param0.x)*beat;
    col += vec3(.137,.029,.003)*glow((a-vec2(0,.41))*vec2(3.7,3.))*energy;
    if(abs(a.x)>.44 || a.y<-.03 || a.y>1.055) return;

    // Flatten the shoulders and taper into a twisted, five-lobed point.
    float y = clamp(a.y,.0001,.9999);
    float width = .795*pow(y,.37)*pow(1.-y,1.13)*(.94+.055*sin(7.*y));
    float x = a.x-.036*sin(phase+6.*y)*y;
    float u = x/max(width,.002);
    float angle = asin(clamp(u,-.999,.999));
    float fold = 10.*angle+.52*sin(phase+4.*y)+.23*sin(t*.37+phase);
    float rib = cos(fold);
    float d = abs(x)-width*(1.+.034*rib);
    d = max(d,max(-a.y,a.y-1.));
    float aa = max(px,.56*fwidth(d));
    vec2 uv = vec2(angle*.335,y+.016*rib);
    float grain = fun_noise2(a*196.);
    float stain = fun_noise2(uv*23.+phase);
    vec2 cells = uv*vec2(27.,39.)+phase;
    cells += .34*vec2(sin(33.*y),cos(25.*angle))+.47*stain;
    float threads = lace(cells,max(.021,px*39.));
    float ridge = exp2(-18.*(1.-rib));
    float side = sqrt(max(0.,1.-u*u));
    vec2 berry = (a-vec2(.015,.411))*vec2(5.35,5.09);
    float r = length(berry);
    float heart = glow(berry*1.23);
    float shell = .54+.19*rib+.17*side+.18*stain+.09*grain;
    vec3 red = mix(vec3(.135,.009,.005),vec3(.93,.117,.014),shell*.81);
    red *= (.26+.82*sin(3.14159*y))*(.44+.62*side);
    red += vec3(.31,.052,.003)*cover(r-.96,.076)*(.24+side);
    bool isClockFruit = (u_BuiltinClock > .5 && size > .325 && size < .365);
    float dialEnergy = isClockFruit ? max(energy, 1.05) : energy;
    vec3 glowCore = vec3(2.3,.706,.058)*heart*dialEnergy;

    // Built-in Backlit Botanical Stamen Silhouette inside the smaller left lantern berry
    if (isClockFruit && r < 1.25) {
        vec2 dq = vec2(berry.x, -berry.y) * 0.92; // Y-up inside the smaller berry, slightly wider window
        float dr = length(dq);
        float daa = max(0.022, 1.35 * fwidth(dr));
        float pres = mix(1.0, 0.65, u_ClockSubtle);
        float hrP = fract((mod(u_Clock.x, 12.0) + u_Clock.y / 60.0) / 12.0);
        float mnP = fract((u_Clock.y + u_Clock.z / 60.0) / 60.0);

        // Warm translucent inner halo ensures strong contrast behind the dark stamen shadows
        glowCore += vec3(1.38, 0.54, 0.08) * exp2(-dr * dr * 1.25) * 0.92 * pres;

        // 12 botanical seed-nodes ringing the berry rim
        float aUp = atan(dq.x, dq.y);
        float stepA = 6.2831853 / 12.0;
        float k = round(aUp / stepA);
        float aNode = k * stepA;
        bool isCard = mod(abs(k), 3.0) < 0.5;
        vec2 nodePos = vec2(sin(aNode), cos(aNode)) * 0.86;
        float dNode = length(dq - nodePos) - (isCard ? 0.078 : 0.050);
        float mNode = 1.0 - smoothstep(-daa, daa, dNode);

        // Hour stamen: bold organic botanical pistil with rounded anther head
        float dHr = fun_clock_hand(dq, hrP, 0.54, 0.12, 0.104, 0.052);
        vec2 hrTip = vec2(sin(hrP * 6.2831853), cos(hrP * 6.2831853)) * 0.54;
        dHr = min(dHr, length(dq - hrTip) - 0.064);
        float mHr = 1.0 - smoothstep(-daa, daa, dHr);

        // Minute filament: slender, longer botanical stamen reaching the rim nodes
        float dMn = fun_clock_hand(dq, mnP, 0.80, 0.16, 0.066, 0.032);
        float mMn = 1.0 - smoothstep(-daa, daa, dMn);

        // Center botanical ovary core
        float mHub = 1.0 - smoothstep(-daa, daa, dr - 0.128);
        float mPin = 1.0 - smoothstep(-daa, daa, dr - 0.048);

        float silhouette = max(max(mHr, mMn), max(mNode * 0.92, mHub));
        vec3 darkStem = vec3(0.022, 0.002, 0.001);
        red = mix(red + glowCore, darkStem, silhouette * 0.96 * pres);
        red = mix(red, vec3(1.42, 0.62, 0.12), mPin * 0.88 * pres);
    } else {
        red += glowCore;
    }

    red *= 1.-.51*ridge-.48*threads;
    red += vec3(.93,.347,.056)*(.39*ridge+.095*threads)*(.3+.66*side);
    red += vec3(1.,.44,.065)*exp2(-sq(d/(.003+aa)))*(.17+.67*y);
    red *= .68+.26*stain+.13*grain;
    col = mix(col,red,cover(d,aa));
}

vec3 glints(vec2 p, float scale, float t, float blur) {
    vec2 st = p*scale;
    vec2 cell = floor(st);
    vec2 r = fun_hash22(cell+scale);
    vec2 q = fract(st)-.5-(.49-.28*blur)*(r-.5)-(.17-.12*blur)*sin(t*vec2(.29,.37)+r*34.);
    float radius = (.052+.17*r.x)*blur+.009;
    float d = length(q)/radius;
    float pulse = .57+.42*sin(t*.59+r.y*45.);
    vec3 light = mix(vec3(.21,.59,.46),vec3(1.,.61,.114),r.y);
    return light*pulse*cover(length(q)-.25,.074)*(cover(d-.94,.24)+.28*exp2(-sq(d*.43)));
}

void main() {
    float t = u_Time;
    vec2 p = (v_UV-.5)*vec2(u_Resolution.x/u_Resolution.y,1.);
    vec2 q = p+.021*u_Parallax;
    float canopy = fun_fbm(q*3.8+vec2(.033*t,0.));
    vec3 col = mix(vec3(.0013,.005,.009),vec3(.021,.11,.087),sq(canopy));
    col *= .39+.93*glow((p-vec2(.26,.18))*1.9);
    col += .061*glints(q,5.,.32*t,1.)+.019*glints(q,8.,.41*t,.82);
    col *= 1.-.76*smoothstep(.2,.77,p.y-p.x);
    float px = 1./u_Resolution.y;
    vec2 wind = vec2(.019,.009)*sin(.37*t)*u_Param0.y;
    vec2 b = vec2(-.372,.061)+wind;
    vec2 c = vec2(.66,.326)-wind;
    vec2 a = vec2(.135,.263)+wind;
    cherry(col,p,b,.339,2.6,(u_BuiltinClock > .5) ? .00025 : .0011);
    cherry(col,p,c,.313,5.1,.0014);
    leaf(col,p-b-node(.339,2.6,.073),vec2(-.258,-.071)+wind,.054,px);
    leaf(col,p-c-node(.313,5.1,.069),vec2(-.242,-.109)-wind,.056,px);
    leaf(col,p-a-node(.593,.51,.092),vec2(.29,-.135)+wind,.067,px);
    leaf(col,p-a-node(.593,.51,.169),vec2(-.312,-.144)-wind,.074,px);
    cherry(col,p,a,.593,.51,0.);
    col += u_Param0.z*(1.6*glints(p,5.7,t,.023)+.1*glints(p,3.8,.63*t,.27));

    // Classic Firefly-Lit Botanical Glass Timepiece (upper-left twilight canopy)
    if (u_ClassicClock > .5) {
        vec2 sc = vec2(v_UV.x * u_Resolution.x / u_Resolution.y, v_UV.y);
        vec2 org = vec2(0.066, 0.870) + u_Parallax * vec2(-0.004, -0.002);
        vec2 lp = sc - org;
        float aa = 1.15 / u_Resolution.y;
        float pres = mix(1.0, 0.62, u_ClockSubtle);
        vec3 cream = vec3(1.00, 0.95, 0.86);
        vec3 lantern = vec3(1.00, 0.66, 0.24);

        float tH = 0.058;
        float dTime = fun_clock_time_d(lp / tH, true, 0) * tH;
        float mTime = 1.0 - smoothstep(0.0021 - aa, 0.0021 + aa, dTime);

        /* Delicate botanical stem line with a drifting firefly second-ember */
        float barW = 0.242;
        float barY = -0.042 + 0.004 * sin(lp.x * 13.0);
        float dStem = max(abs(lp.y - barY) - 0.00075, max(-lp.x, lp.x - barW));
        float mStem = 1.0 - smoothstep(-aa, aa, dStem);
        float fx = (u_Clock.z / 60.0) * barW;
        float fy = -0.042 + 0.004 * sin(fx * 13.0);
        float dFly = length(lp - vec2(fx, fy));
        float mFly = 1.0 - smoothstep(0.0034 - aa, 0.0034 + aa, dFly);
        float flyGlow = exp(-dFly * dFly * 9500.0) * (0.55 + 0.22 * sin(t * 2.4));

        float dH = 0.015;
        float dDate = fun_clock_date_d((lp - vec2(0.0, -0.068)) / dH, 0) * dH;
        float mDate = 1.0 - smoothstep(0.00095 - aa, 0.00095 + aa, dDate);

        col = mix(col, lantern, mStem * 0.45 * pres);
        col += lantern * flyGlow * pres;
        col = mix(col, cream, mTime * 0.95 * pres);
        col = mix(col, mix(cream, lantern, 0.42), mDate * 0.82 * pres);
        col = mix(col, vec3(1.0, 0.88, 0.56), mFly * 0.96 * pres);
    }

    FragColor = vec4(col,1.);
}
