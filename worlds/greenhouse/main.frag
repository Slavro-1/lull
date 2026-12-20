#version 460 core
const vec2 size=vec2(1920,1080);

float pollen(vec2 p,float scale,float speed) {
    p+=vec2(sin(p.y*.013+u_Time*.4)*18.+u_Time*speed*.5,u_Time*speed);
    vec2 cell=floor(p/scale);
    vec2 seed=fun_hash22(cell);
    vec2 offset=(fract(p/scale)-.2-.6*seed)*scale;
    offset+=sin(seed*82.+u_Time*.56)*9.;
    float r=length(offset);
    return (.6+.4*sin(seed.y*151.+u_Time*1.23))*
           (1.9*exp(-r*r/(.53+seed.x*3.))+.13*exp(-r*.34));
}

vec3 lampLight(vec2 p,vec2 pos,float radius) {
    float f=length(p-pos)/radius;
    return vec3(1.,.47,.11)*(.43*exp(-f*3.)+.08*exp(-f));
}

vec3 rain(vec2 uv,vec3 base,float power) {
    vec2 grid=uv*size/vec2(21.,36.);
    vec2 drop=vec2(grid.x,grid.y-u_Time*(.17+.29*fun_hash12(vec2(floor(grid.x),7.))));
    vec2 seed=fun_hash22(floor(drop));
    vec2 q=(fract(drop)-.24-.52*seed)*vec2(9.,11.);
    float wet=(1.-smoothstep(.5,1.,length(q)))*smoothstep(.0,.29,power-seed.x);
    float fog=power*fun_noise2(grid*.11);
    vec3 behind=textureLod(u_PlateAlbedo,uv+q*.009,0.).rgb;
    return mix(base,mix(base,vec3(.58,.74,.8),.36*fog),1.-wet)+
           wet*((behind-base)*.58+q.y*.34+.06);
}

void main() {
    vec2 uv=vec2(v_UV.x,1.-v_UV.y);
    vec2 p=uv*size;
    float sun=clamp(u_SunElev,-1.,1.);
    float day=smoothstep(-.24,.26,sun);
    float twilight=1.-smoothstep(0.,.38,abs(sun));
    vec3 m=textureLod(u_PlateDepth,uv,1.6).rgb;
    float leaf=smoothstep(.18,.44,m.b)*(1.-smoothstep(.58,.84,m.b));
    float sway=sin(p.x*.01+p.y*.004+u_Time*.69)+.43*sin(p.y*.019-u_Time*.94);
    uv+=(u_Parallax*(m.r-.42)*3.+vec2(1.,.52)*leaf*sway*m.r*(1.8+u_Wind*4.))/size;
    m=textureLod(u_PlateDepth,uv,0.).rgb;
    vec3 base=textureLod(u_PlateAlbedo,uv,0.).rgb;
    vec3 n=normalize(textureLod(u_PlateNormal,uv,0.).rgb*2.-1.);
    vec3 emit=textureLod(u_PlateEmissive,uv,0.).rgb;
    float glass=smoothstep(.75,.99,m.b);
    if(u_Precip>.1 && glass>.02)
        base=mix(base,rain(uv,base,u_Precip),glass);
    vec2 source=vec2(1730.-545.*sun,-347.-160.*sun);
    vec2 delta=source-p;
    vec3 L=normalize(vec3(delta,436.));
    float cloud=fun_noise2(vec2((p.x+p.y*.69)*.0026-u_Time*.026,p.y*.0016));
    float transmission=.28+.72*smoothstep(.19,.71,cloud);
    float lit=max(0.,dot(n,L));
    float wax=pow(max(0.,dot(n,normalize(L+vec3(0,0,1)))),26.);
    float through=leaf*max(0.,-dot(n,L));
    vec3 solar=mix(vec3(.94,.77,.46),vec3(1.2,.61,.23),twilight);
    vec3 ambient=mix(vec3(.13,.30,.46),vec3(.49,.63,.69),day);
    vec3 direct=mix(vec3(.16,.34,.56),solar,day)*transmission;
    vec3 col=base*(ambient+direct*(lit*1.35+.24+through*1.2));
    col+=direct*wax*(1.-m.g)*.18;
    col+=glass*base*mix(vec3(-.084,-.15,-.08),vec3(.52,.46,.34),day);
    // Integrate the illuminated haze towards the solar entry point, sampling
    // actual glazing coverage so the ribs and passing foliage break the rays.
    vec2 dir=normalize(delta);
    float dist=min(uv.y/(-dir.y), (1.-uv.x)/max(dir.x,.0001));
    vec2 ray=dir*min(900.,dist*1080.)/size;
    float scatter=0.;
    for(int i=0;i<12;i++){
        vec3 occ=textureLod(u_PlateDepth,uv+ray*((float(i)+.5)/12.),3.).rgb;
        scatter+=smoothstep(.6,.99,occ.b);
    }
    float axis=atan(delta.x,-delta.y);
    float shaft=fun_noise2(vec2(axis*32.,u_Time*.037));
    shaft=.16+shaft*.59+.25*fun_noise2(vec2(axis*158.,u_Time*.03));
    float veil=shaft*shaft*(.1+.9*scatter/12.)*(1.-m.r*.84);
    float fan=pow(smoothstep(.19,.94,shaft),2.);
    float mist=fun_noise2(uv*vec2(5.,7.)+vec2(u_Time*.032,0.));
    // A beam is visible along its path through the humid air, not just at the pane.
    float beam=fan*(.25+mist)*smoothstep(0.,.36,uv.y)*(1.-m.r*.79);
    float pool=exp(-abs(p.x-960.)*.0032);
    float bars=smoothstep(.45,.87,cos((p.x+sun*p.y)*.026));
    float floorMask=smoothstep(685.,715.,p.y)*(1.-smoothstep(.73,.78,m.r));
    col*=1.-floorMask*bars*.38;
    col*=mix(.51,.76,day)*(1.-smoothstep(.7,.97,m.r)*.42);
    col+=beam*mix(vec3(.046,.095,.154),solar*.55,day);
    col+=vec3(.165,.069,.017)*pool*floorMask*(1.-day)*(.92-.48*bars);
    col+=mix(vec3(.042,.103,.17),solar*.43,day)*veil*(.46+.78*transmission);
    float lamps=1.-.78*day;
    vec2 pair=vec2(abs(p.x-960.),p.y);
    vec3 glow=lampLight(pair,vec2(0,289),184.)+lampLight(pair,vec2(355,342),144.)+
              lampLight(pair,vec2(159,476),127.);
    col+=lamps*(emit*3.5+glow);
    col+=vec3(1.,.64,.16)*(pollen(p,107.,6.)+pollen(p+327.,165.,11.))*(.39+.57*shaft);
    FragColor=vec4(max(vec3(.0005),col),1.);
}
