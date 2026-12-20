#version 460 core
const vec2 size = vec2(1920,1080);
const float tau = 6.283185307;

// xy is the optical slope, z the wet footprint, w the cleared wake.
vec4 bead(vec2 q, float r) {
    q /= r;
    float m = 1.-smoothstep(.72,1.,dot(q,q));
    return vec4(q*m, m, 0.);
}

vec4 rivulet(vec2 p,float t,float pitch) {
    float lane=floor(p.x/pitch);
    vec2 seed=fun_hash22(vec2(lane,pitch));
    float travel=t*(21.+seed.x*32.)+seed.y*211.;
    travel+=sin(travel*.04+lane)*17.;
    float period=pitch*4.7;
    float y=mod(p.y-travel,period)-period*.78;
    float x=(fract(p.x/pitch)-.5)*pitch;
    x+=pitch*(.23*(seed.y-.5)+.088*sin(p.y*.043+lane)+.055*sin(p.y*.099+lane));
    float r=pitch*(.064+.064*seed.x);
    float trail=(1.-smoothstep(-6.,1.,y))*smoothstep(-period*.76,-period*.13,y);
    float wake=trail*(1.-smoothstep(r*.47,r*1.27,abs(x)));
    float id=floor(p.y/19.);
    vec2 sp=fun_hash22(vec2(lane,id));
    vec4 front=bead(vec2(x,y*.77),r);
    vec4 tail=bead(vec2(x+sp.x*3.-1.5,mod(p.y,19.)-9.),r*(.11+sp.y*.34));
    return front + trail*tail + vec4(0,0,0,wake);
}

vec4 spray(vec2 p,float pitch) {
    vec2 cell=floor(p/pitch);
    vec2 h=fun_hash22(cell);
    vec2 q=(fract(p/pitch)-.21-.58*h)*pitch;
    float s=.52+.48*sin(u_Time*.44+tau*fract(h.x*25.));
    return bead(q,.65+pitch*.14*s*h.y)*smoothstep(.18,.6,h.x);
}

vec3 glass(vec2 p) {
    vec4 a=rivulet(p,u_Time,79.)+rivulet(p+179.,u_Time*.77,48.);
    vec4 b=spray(p,22.)+spray(p+143.,11.)*.65;
    vec4 f=a+b*(1.-min(1.,a.w+a.z));
    float wet=clamp(f.z,0.,1.);
    float mist=(.66+.34*fun_noise2(p*.017))*(1.-min(1.,wet+f.w*.86));
    vec2 uv=(p+u_Parallax*8.+f.xy*87.)/size;
    vec3 lights=textureLod(u_PlateEmissive,uv,mist*3.12).rgb;
    vec3 sky=lights*vec3(.69,.76,1.08)*(1.-mist*.48)+vec3(.007,.016,.031)*mist;
    sky*=1.+wet*(.25+1.28*f.y);
    sky+=vec3(.46,.67,1.)*wet*smoothstep(.45,.75,dot(f.xy,vec2(-.45,.9)));
    sky+=vec3(1.,.48,.15)*wet*.14*max(0.,-f.x);
    return sky;
}

float hand(vec2 p,float phase,float extent,float w,float back) {
    vec2 d=vec2(sin(phase*tau),-cos(phase*tau));
    float t=clamp(dot(p,d),-back,extent);
    return 1.-smoothstep(w-.55,w+.55,length(p-t*d));
}

void main() {
    vec2 uv=vec2(v_UV.x,1.-v_UV.y);
    float z=textureLod(u_PlateDepth,uv,2.).r;
    uv+=u_Parallax*(z-.38)*5./size;
    vec2 p=uv*size;
    vec3 mat=textureLod(u_PlateDepth,uv,0.).rgb;
    vec3 base=textureLod(u_PlateAlbedo,uv,0.).rgb;
    vec3 n=normalize(textureLod(u_PlateNormal,uv,0.).rgb*2.-1.);
    vec2 q=p-vec2(408,419);
    float bulb=1.+.038*sin(u_Time*1.27)+.023*sin(u_Time*2.47);
    vec3 l=normalize(vec3(-q,175.));
    float diffuse=max(0.,dot(n,l));
    float shine=pow(max(0.,dot(n,normalize(l+vec3(0,0,1)))),39.)*(1.-mat.g);
    vec3 warm=vec3(1.,.61,.29)*bulb;
    float power=1./(1.+dot(q,q)/254000.);
    vec3 col=base*(vec3(.29,.33,.49)+warm*power*(.82+diffuse*1.19))+warm*power*shine*.42;
    if(mat.b>.001) col=mix(col,glass(p),mat.b);
    float aperture=1.-smoothstep(.91,1.,length((q+vec2(0.,2.))/vec2(213.,24.)));
    col+=warm*(aperture*2.65+exp(-length(q*vec2(.57,1.))* .017)*.32*smoothstep(-30.,15.,q.y));
    col+=vec3(1.,.47,.14)*.034*power*smoothstep(0.,260.,q.y);
    vec2 face=p-vec2(1410,588);
    if(length(face)<119.){
        float minute=u_Clock.y+u_Clock.z/60.;
        float marks=max(hand(face,(u_Clock.x+minute/60.)/12.,59.,4.,10.),
                        hand(face,minute/60.,89.,2.7,14.));
        col=mix(col,vec3(.018,.011,.01),marks);
        col=mix(col,vec3(.48,.046,.012),hand(face,u_Clock.z/60.,102.,.93,24.));
        col=mix(col,vec3(.055,.025,.012),1.-smoothstep(6.,7.,length(face)));
        col+=vec3(.7,.38,.13)*(1.-smoothstep(2.,3.,length(face)));
    }
    vec2 steam=vec2(p.x-904.,751.-p.y);
    if(steam.y>0. && steam.y<235. && abs(steam.x)<134.){
        float y=steam.y;
        float drift=fun_noise2(vec2(steam.x*.017,y*.012-u_Time*.51));
        for(int i=0;i<3;i++){
            float k=float(i);
            float x=steam.x+36.*(k-1.)+(sin(y*.044-u_Time*1.52+k*3.)+drift*2.-1.)*(5.+y*.11);
            col+=vec3(1.,.82,.64)*exp(-abs(x)/(4.+.075*y))*.16*
                (1.-smoothstep(8.,224.,y))*smoothstep(0.,17.,y)*(.3+drift);
        }
    }
    FragColor=vec4(col,1.);
}
