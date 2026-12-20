// A shallow stage. The bottom strip reuses the same geometry in the
// foreshortened, slightly broken reflection of a black lacquer shelf.
float gauss(float x) { return exp2(-x*x); }
float mask(float d, float aa) { return 1.-smoothstep(-aa,aa,d); }

vec3 lamp(vec3 c, vec2 p, vec2 center, vec2 scale, float power,
          float sway, float aa, float seed) {
    p.x += (9.-p.y)*sway;
    p -= center;
    vec2 q = p/scale;
    float rr = length(q);
    vec3 warm = vec3(1.,.314,.058);
    c += warm*power*(.058*gauss(rr*.84)+.092*gauss((rr-1.)*3.));
    vec3 iron = vec3(.009,.005,.004);
    float cable = max(abs(p.x)-.014,-p.y);
    float cap = fun_sd_rounded_box(vec2(p.x,abs(p.y)-scale.y*.975),vec2(.23,.059),.015);
    c = mix(c,iron,mask(min(cap,cable),aa));
    c += vec3(.093,.046,.012)*mask(cap,aa)*gauss((p.x+.12)*19.);

    // Slightly pinched shoulders and a convex rib profile. Compress spacing
    // close to the poles as bamboo winds around the form.
    float y = q.y;
    float bulge = mix(.035,.18,seed);
    float width = 1.-bulge*y*y+.014*cos(y*5.+seed);
    vec2 surface = vec2(q.x/width, y);
    float radius = length(surface);
    float z = sqrt(max(0.,1.-radius*radius));
    float edge = (radius-1.)*min(scale.x,scale.y);
    float pitch = (p.y+.069*scale.y*z+.008*sin(q.x*4.+seed))
                 *mix(12.2,15.3,seed);
    float filterWidth = aa*15./max(z,.18);
    float rib = fract(pitch)-.5;
    float line = gauss(rib/(.084+.36*filterWidth))*.084/(.084+.36*filterWidth);
    float fold = cos(6.2831853*rib);
    float relief = mix(.94,1.-.41*line-.071*fold,1.-smoothstep(.19,.56,filterWidth));
    edge += .008*fold*(1.-smoothstep(.19,.56,filterWidth));

    float fibers = fun_noise2(p*vec2(103.,34.))-.5;
    float cloud = fun_noise2(p*vec2(5.,8.))+.48*fun_noise2(19.*p)-.74;
    float seam = gauss((abs(q.x+.044*y)-.62)*134.);
    float light = (.21+.79*pow(z,1.39))*(1.-.19*y);
    vec3 shade = mix(vec3(.92,.24,.043),vec3(1.52,.91,.421),light)
               * light*power*(1.+.134*fibers+.135*cloud-.085*seam)*relief;
    shade += vec3(.078,.035,.014);
    return mix(c,shade,mask(max(edge,abs(p.y)-scale.y*.969),aa));
}

float segment(vec2 p, vec2 a, vec2 b, float r1, float r2) {
    vec2 ba = b-a;
    float h = clamp(dot(p-a,ba)/dot(ba,ba),0.,1.);
    return length(p-a-h*ba)-mix(r1,r2,h);
}

// The cut stem splits into slender, arching sprays. Leaf pairs rotate
// independently and show the lighter undersides as they turn.
vec3 spray(vec3 c, vec2 p, vec2 root, vec2 extent, float t, float aa, float seed) {
    vec2 last = root;
    for (int j=1;j<=8;++j) {
        float f = float(j)/8.;
        vec2 tip = root+extent*f;
        tip.x += .096*f*sin(8.*f+seed)+.104*f*f*sin(t+seed);
        tip.y += .54*sin(3.14159*f);
        float stem = segment(p,last,tip,.023-.016*f,.021-.016*f);
        c = mix(c,vec3(.022,.011,.005),mask(stem,aa));
        if (j>=3) {
            float a = seed+float(j)*4.37;
            float side = j%2==0 ? 1. : -1.;
            float wind = sin(t*1.34+a);
            vec2 axis = normalize(tip-last);
            axis = normalize(axis*.67+vec2(axis.y,-axis.x)*side+vec2(.18*wind,-.53));
            float len = .42+.145*cos(a);
            vec2 q = p-tip;
            float x = dot(q,axis)/len;
            float arch = 4.*x*(1.-x);
            float y = dot(q,vec2(-axis.y,axis.x))-.066*arch*side;
            float leaf = abs(y)-(.068+.025*wind)*arch;
            vec3 tea = mix(vec3(.013,.014,.006),vec3(.094,.073,.024),
                           .38+.25*wind+.18*sin(a)+.13*sign(y));
            c = mix(c,tea,mask(max(leaf,len*max(-x,x-1.)),aa));
        }
        last = tip;
    }
    return c;
}

vec3 pottery(vec3 c, vec2 p, float t, float aa, float power) {
    p -= vec2(-2.34,1.31);
    if (p.x < -3.6 || p.x > 2.7 || p.y > 5.49) return c;
    vec2 root = vec2(0.,1.56);
    c = spray(c,p,root,vec2(-2.54,2.09),t,aa,1.);
    c = spray(c,p,root,vec2(-.84,3.25),t,aa,4.);
    c = spray(c,p,root,vec2(1.75,1.59),t,aa,7.);
    // Wheel-thrown stoneware, belly clipped at the foot, narrow lip.
    float y = (p.y-.644)/.84;
    float w = .866*sqrt(max(0.,1.-y*y))*(1.-.18*y);
    w = mix(w,.178,smoothstep(.68,1.07,y))+.02*smoothstep(1.55,1.61,p.y);
    float d = max(abs(p.x)-w,p.y-1.66);
    float x = p.x/max(.01,w);
    float z = sqrt(max(0.,1.-x*x));
    float glaze = gauss((x-.75+.14*y)*7.)*gauss((y-.26)*2.8);
    float grooves = sin(149.*p.y+.9*sin(37.*p.x)+5.*z)
                  * (1.-smoothstep(.007,.016,aa));
    float speck = fun_hash12(floor(p*176.));
    vec3 stone = vec3(.009,.011,.012)*(.8+.23*z+.32*y);
    stone += vec3(.061,.031,.011)*power*(.3*max(x+.43*y,0.)+.74*glaze+.36*gauss((x-.94)*18.));
    stone *= 1.+.06*grooves+.19*(speck-.5);
    stone += vec3(.08,.047,.019)*gauss((p.y-1.65)*91.);
    return mix(c,stone,mask(d,aa));
}

void main() {
    vec2 p = vec2((v_UV.x-.5)*u_Resolution.x/u_Resolution.y, v_UV.y)*9.;
    p.x += 1.89*(1.-smoothstep(.56,1.22,u_Resolution.x/u_Resolution.y));
    float px = .67*fwidth(p.y);
    float t = u_Time;
    float still = smoothstep(.08,.95,u_Stillness);
    float wind = (.18+u_Param0.z)*(1.-.64*still);
    float season = cos(6.2831853*(u_Season-.52));
    float day = 1.-u_NightDepth;
    float power = (.42+1.31*u_Param0.x)*(.85+.27*u_NightDepth+.28*still);
    float shelf = 1.31;
    float below = max(0.,shelf-p.y);
    float brushed = fun_noise2(p*vec2(3.,136.))-.5;
    vec2 q = p + vec2(.057,.029)*u_Parallax;
    q.y = shelf + abs(p.y-shelf) + 2.48*below;
    q += below*vec2(.067,.18)*brushed;
    float aa = px+.049*below;
    float plaster = fun_noise2(q*32.)+.55*fun_noise2(q*107.)-.775;
    float haze = fun_noise2(q*1.51)-.5;
    vec3 clay = mix(vec3(.29,.108,.047),vec3(.39,.217,.115),.5+.5*season);
    vec3 c = clay*(.28+.162*day+.046*haze+.047*plaster);
    c += vec3(.013,.015,.027)*u_NightDepth;

    // A row of exterior fins casts angled, widening bars across the plaster.
    float slope = .34+.48*max(u_SunElev,0.)+.1*season;
    float slot = q.x-slope*q.y+1.1*sin(.044*t)+.36*sin(.097*t);
    float penumbra = .13+.033*q.y;
    float sun = smoothstep(-penumbra,penumbra,cos(slot*3.16)-.14);
    sun *= smoothstep(-4.,1.,slot)*(1.-smoothstep(4.,8.,slot));
    c += clay*sun*(.08+.99*day)*(.17+1.17*u_Param0.y)*(1.+.074*plaster);
    c *= .56+.44*smoothstep(0.,1.44,q.y-shelf);
    c *= .63+.37*smoothstep(0.,1.2,min(q.x+4.44,6.29-q.x));
    float woodX = q.x + .08*u_Parallax.x;
    float panel = min(woodX+4.44,6.29-woodX);
    float slat = fract(panel*3.28);
    float wood = fun_noise2(q*vec2(54.,.69))+.37*fun_noise2(q*vec2(115.,3.));
    float bevel = smoothstep(.085,.14,slat)*(1.-smoothstep(.84,.89,slat));
    vec3 cedar = vec3(.113,.045,.017)*(.41+.45*wood)
               *(.19+.81*bevel+.94*gauss((slat-.811)*21.));
    cedar *= (.43+.43*day+.58*sun)*(.6+.4*gauss((q.y-4.)*.38));
    c = mix(c,cedar,mask(panel,aa));

    vec2 small = vec2(.18,5.93);
    vec2 large = vec2(3.43,4.44);
    float pool = .55*gauss(length(q-small)*.48)+gauss(length(q-large)*.36);
    c += vec3(.32,.117,.028)*power*pool;
    c = lamp(c,q,small,vec2(.82,1.78),power*.86,.019*sin(.39*t)*wind,aa,1.);
    c = lamp(c,q,large,vec2(2.13,1.64),power,.026*sin(.31*t+1.)*wind,aa,0.);
    c = pottery(c,q,t*.29*wind,aa,power);
    vec3 lacquer = vec3(.026,.012,.008)*(.78+.33*brushed);
    lacquer += vec3(.046,.017,.004)*gauss((q.x-3.4)*.41)*power;
    vec3 mirror = lacquer+c*(.27-.11*below);
    mirror *= 1.-.89*gauss(length(vec2((p.x+2.34)*.89,below*6.)));
    c = mix(c,mirror,mask(p.y-shelf,px));
    c += vec3(.071,.034,.012)*gauss((p.y-shelf)/px)*smoothstep(-1.,3.,p.x);
    FragColor = vec4(c,1.);
}
