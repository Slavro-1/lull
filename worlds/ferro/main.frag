// Black magnetic oil in a turned bronze coupe. The orthographic camera
// shares its elevation with the visibility scan in horizon.comp.
const float inner = 2.02;
const float outer = 2.215;
const float lip = .084;
const vec3 copper = vec3(1.,.419,.138);
const vec3 sky = vec3(.39,.68,1.);
float sq(float x) { return x*x; }
float bell(float x) { return exp(-x*x); }
float aa, slope, heat;

float cover(float d) { return 1.-smoothstep(-aa,aa,d); }

// Curved strip lights in a dark cyclorama. Reflecting the actual direction
// keeps the long studio highlights continuous from peak to pool.
vec3 studio(vec3 d, float blur) {
    float left = max(0.,-d.x), right = max(0.,d.x);
    float back = smoothstep(.32,.91,d.z);
    float w = .045+blur;
    float key = bell((d.z-.33*d.y+.19)/(.19+blur))*left;
    float edge = bell((d.z-.33*d.y-.085)/w)*left;
    float rim = bell((d.z+.36*d.y-.24)/(.115+blur))*right;
    float hair = bell((d.z+.36*d.y-.49)/w)*right;
    vec3 col = vec3(.011,.017,.029);
    col += sky*(.29*left + .18*back*bell((d.y-.59)/.32));
    col += vec3(.68,.85,1.)*(4.7*key + 7.3*edge);
    col += vec3(1.,.56,.26)*(4.4*rim+2.6*hair+.28*right);
    col += vec3(.92,.97,1.)*5.6*bell((d.y-.89)/(.061+blur))*smoothstep(-.46,.27,d.x);
    col += back*(sky*.86*bell((d.y-.54)/(.115+blur))+
                 copper*.41*bell((d.y-.195)/(.064+blur))*heat);
    return col;
}

vec4 sampleOil(vec2 p) { return textureLod(u_Pass1,p/4.2+.5,0.); }

// Search the monotone projected heights, then intersect the linear facet
// in unprojected height space for sub-texel position and shading normals.
vec3 contact(vec2 p) {
    int rows = textureSize(u_Pass1,0).y;
    int a = 0, b = rows-1;
    while (a+1 < b) {
        int mid = (a+b)/2;
        float top = textureLod(u_Pass1,vec2(.5+p.x/4.2,(mid+.5)/rows),0.).a;
        if (top < p.y) a = mid;
        else b = mid;
    }
    float dz = 4.2/rows;
    float z = (a+.5)*dz-2.1;
    vec4 l = sampleOil(vec2(p.x,z)), h = sampleOil(vec2(p.x,z+dz));
    float f = clamp((p.y-slope*z-l.x)/max(.00001,h.x-l.x+slope*dz),0.,1.);
    return vec3(z+f*dz,mix(l.yz,h.yz,f));
}

vec3 oil(vec2 p) {
    vec3 hit = contact(p);
    vec3 pos = vec3(p.x,p.y-slope*hit.x,hit.x);
    vec3 n = normalize(vec3(-hit.y,1.,-hit.z));
    vec3 view = normalize(vec3(0.,slope,-1.));
    vec3 d = reflect(-view,n);
    float facing = clamp(dot(n,view),0.,1.);
    float grazing = pow(1.-facing,5.);
    // Soft cone sampling of neighbouring peaks in the reflected direction.
    float visibility = 1.;
    float t = .032;
    for (int i=0; i<9; i++) {
        vec3 v = pos+d*t;
        float gap = v.y-sampleOil(v.xz).x;
        visibility = min(visibility,smoothstep(-.019-.31*t,.017+.33*t,gap));
        t *= 1.62;
    }
    float spread = .019;
    vec3 env = studio(d,spread);
    float wall = inner-length(pos.xz);
    float edge = exp(-max(0.,wall)*10.);
    float nearWall = smoothstep(.1,.72,dot(pos.xz,d.xz));
    vec3 bounce = vec3(.013,.022,.041) + vec3(.06,.041,.021)*smoothstep(-.7,.9,d.x);
    env = mix(bounce,env,.021+.979*visibility);
    env += heat*copper*edge*(.46 + nearWall*bell(5.*(d.y-.24))*2.);
    // Two-interface oil film. The round trip varies with incidence and
    // the thickness drains continuously towards each magnetic tip.
    float thickness = 408. - 155.*pos.y + 41.*sin(.23*u_Time+2.6*pos.x-1.4*pos.z);
    float path = 2.*thickness*sqrt(1.48*1.48-1.+facing*facing);
    vec3 film = cos(6.283185*path/vec3(635.,532.,455.));
    vec3 F = vec3(.086,.091,.102) * (1.+.7*u_Param0.y*film);
    F = mix(F,vec3(.83),grazing);
    vec3 col = vec3(.0015,.0024,.004) + F*env;
    col += sky*.094*pow(1.-facing,2.)*smoothstep(.035,.41,pos.y);
    return col;
}

vec3 bronze(vec2 p, float r) {
    vec2 radial = vec2(p.x,(p.y-lip)/slope)/max(r,.01);
    float glint = bell((radial.x+.49)*4.) + .74*bell((radial.x-.76)*7.);
    float phase = (r-inner)*610.;
    float lathe = sin(phase)*(1.-smoothstep(.83,3.1,fwidth(phase)));
    float bevel = bell((r-inner-.016)*97.)+.79*bell((r-outer+.017)*105.);
    float channel = bell((r-inner-.047)*180.);
    vec3 brass = mix(vec3(.57,.34,.21),vec3(.76,.54,.33),glint*.7);
    vec3 col = brass*(.062+.39*glint+.068*radial.x*radial.x)*(1.+.11*lathe);
    col *= 1.-.78*channel;
    col += brass*(.31+1.94*glint)*bevel;
    col += copper*.27*heat*bell((r-inner-.058)*320.);
    return col;
}

vec3 sideWall(vec2 p, float z) {
    float h = p.y+slope*z;
    float stripe = bell((h+.056)/.007);
    float arc = p.x/outer;
    float light = .065+.6*bell((arc+.64)*7.)+.24*bell((arc-.51)*12.);
    float vertical = .3+ .68*smoothstep(-.115,.08,h);
    vec3 col = vec3(.58,.34,.22)*light*vertical;
    col *= 1.-.73*stripe;
    col += copper*light*(bell((h-lip+.012)*118.)+.35*bell((h+.068)*220.));
    return col*smoothstep(-.149,-.091,h);
}

// Each subpixel has its own silhouette. A sample just above a tip
// must not fall through the binary search to the back of the dish.
vec3 compositeOil(vec2 p, vec3 under) {
    float opening = sqrt(max(0.,inner*inner-p.x*p.x));
    float top = sampleOil(vec2(p.x,opening)).a;
    float mask = cover(max(abs(p.x)-inner,max(lip-slope*opening-p.y,p.y-top)));
    if (mask <= 0.) return under;
    p.y = min(p.y,top-.0006);
    return mix(under,oil(p),mask);
}

void main() {
    slope = .377 + .019*sin(.074*u_Time) + .033*u_Parallax.y;
    heat = u_Param0.z*(1.+.21*u_AudioActive*u_Energy);
    float scale = max(3.04/u_Resolution.y,5.12/u_Resolution.x);
    vec2 p = (v_UV-.5)*u_Resolution*scale;
    p.y = p.y*sqrt(1.+slope*slope)+.272;
    aa = scale*.66;
    float z = sqrt(max(0.,outer*outer-p.x*p.x));
    float opening = sqrt(max(0.,inner*inner-p.x*p.x));
    float r = length(vec2(p.x,(p.y-lip)/slope));
    float side = max(abs(p.x)-outer, max(p.y-lip+slope*z,-p.y-.155-slope*z));
    vec2 ground = vec2(p.x,(p.y+.155)/slope);
    float distanceToFoot = max(0.,length(ground)-outer);
    float stone = fun_fbm(ground*vec2(1.1,2.3));
    float light = bell((p.x+1.43)*.45)*bell((p.y-1.)*1.23);
    vec3 col = vec3(.006,.009,.015)+sky*light*mix(.075,.132,.5+.5*u_SunElev);
    col += copper*(.049*bell(p.x-2.)*bell(p.y-.9)+.014*heat);
    col *= (.72+.48*stone)*(.035+.965*smoothstep(0.,1.15,distanceToFoot));
    col = mix(col, sideWall(p,z),cover(side));
    float rim = max(r-outer,inner-r);
    float dr = .57*fwidth(r);
    col = mix(col,bronze(p,r),1.-smoothstep(-dr,dr,rim));
    float wallHeight = p.y-slope*opening;
    vec3 innerWall = vec3(.063,.029,.012)+copper*heat*1.9*bell((wallHeight-.055)*145.);
    col = mix(col,innerWall,1.-smoothstep(-dr,dr,r-inner));
    vec2 dx = vec2(.28,.21)*scale;
    col = .5*(compositeOil(p+dx,col)+compositeOil(p-dx,col));
    FragColor = vec4(col,1.);
}
