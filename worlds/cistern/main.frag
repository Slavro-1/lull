// The arcade is built back to front, in projected coordinates. The water
// samples the same elevation through a second, reflected view.
float sq(float x) { return x*x; }
float mask(float x, float w) { return smoothstep(-w,w,x); }
float arch(vec2 p, float r) { return length(vec2(p.x,max(p.y,0.)))-r; }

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
