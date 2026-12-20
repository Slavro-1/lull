#version 460 core
const vec2 size=vec2(1920,1080);
const float tau=6.283185307;

float wire(vec2 p,vec2 b) {
    return length(p-b*clamp(dot(p,b)/dot(b,b),0.,1.));
}

// Seven-segment orange phosphor tubes, built in local faceplate coordinates.
float digit(vec2 p,int n) {
    const int bits[10]=int[10](63,6,91,79,102,109,125,7,127,111);
    int code=bits[n];
    float d=100.;
    int row=int(clamp(round(p.y/22.),-1.,1.));
    int hbit=row==0?64:(row==1?8:1);
    if((code & hbit)!=0) d=length(vec2(max(abs(p.x)-7.6,0.),p.y-22.*row));
    int vbit=p.x<0.?(p.y<0.?32:16):(p.y<0.?2:4);
    if((code & vbit)!=0) d=min(d,length(vec2(abs(p.x)-10.,max(abs(abs(p.y)-11.)-8.,0.))));
    return 1.-smoothstep(1.38,2.42,d)+.34*exp(-d*.31);
}

float display(vec2 p) {
    int i=int(clamp(floor((p.x+105.)/70.),0.,2.));
    vec2 q=p-vec2(70.*(i-1),0.);
    int val=int(u_Clock[i]);
    float led=digit(q-vec2(sign(q.x)*15.,0.),q.x<0.?val/10:val%10);
    float colon=length(abs(p)-vec2(35.,10.));
    return led+1.-smoothstep(1.5,2.65,colon);
}

vec3 deflect(vec3 color,vec2 q,float inputLevel,float k) {
    float idle=.085+.035*sin(1.43*u_Time+k)+.019*sin(2.07*u_Time+k*2.);
    float level=mix(idle,sqrt(clamp(inputLevel,0.,1.)),smoothstep(.04,.9,u_AudioActive));
    float a=mix(-.83,.82,level);
    vec2 tip=vec2(sin(a),-cos(a))*112.;
    color*=.67+.33*smoothstep(.4,4.,wire(q-vec2(3.,1.),tip));
    float needle=1.-smoothstep(.65,1.75,wire(q,tip));
    float pivot=1.-smoothstep(7.,8.,length(q));
    return mix(color,vec3(.035,.009,.004),max(needle,pivot))+
           vec3(.5,.23,.04)*(1.-smoothstep(2.,3.,length(q)));
}

vec3 disc(vec3 base,vec2 p) {
    vec2 center=vec2(557.,324.);
    vec2 plane=vec2(1.,.557);
    vec2 q=(p-center)/plane;
    float r=length(q);
    float spin=u_Time*tau*(100./180.);
    vec2 dir=q/max(.1,r);
    mat2 rot=mat2(cos(spin),-sin(spin),sin(spin),cos(spin));
    if(r<126.){
        vec2 samplePos=(center+(rot*q)*plane)/size;
        // The spindle remains fixed while the pressed label rotates.
        base=textureLod(u_PlateAlbedo,samplePos,0.).rgb;
        if(r<37.) base=mix(textureLod(u_PlateAlbedo,(center+q*plane)/size,0.).rgb,
                          vec3(.46,.36,.22),smoothstep(26.,36.,r)*.1);
        return base*1.23;
    }
    vec2 tangent=vec2(-dir.y,dir.x);
    vec2 light=normalize(vec2(.63,.69)+u_Parallax*.075+vec2(.18,-.13)*(rot*dir).x);
    float rough=dot(tangent,light);
    float band=exp(-rough*rough*14.)+.53*exp(-rough*rough*390.);
    float groove=sin(r*2.11+dot(rot*dir,vec2(1.47,1.21)));
    float track=.64+.22*groove+.14*sin(.34*r);
    float reflection=pow(abs(dot(dir,normalize(vec2(-.91,.46)))),25.);
    float scratch=fun_noise2((rot*q)*.78);
    return base+mix(vec3(.14,.17,.2),vec3(.29,.18,.105),.5+.5*dir.y)
            *band*track+vec3(.05,.058,.07)*reflection*track+scratch*.005;
}

void main() {
    vec2 uv=vec2(v_UV.x,1.-v_UV.y);
    float depth=textureLod(u_PlateDepth,uv,2.).r;
    uv+=u_Parallax*(depth-.4)*3./size;
    vec2 p=uv*size;
    vec3 m=textureLod(u_PlateDepth,uv,0.).rgb;
    vec3 n=normalize(textureLod(u_PlateNormal,uv,0.).rgb*2.-1.);
    vec3 base=textureLod(u_PlateAlbedo,uv,0.).rgb;
    vec3 emit=textureLod(u_PlateEmissive,uv,0.).rgb;
    vec3 L=normalize(vec3(vec2(713,18)-p,590.));
    float glint=pow(max(0.,dot(n,normalize(L+vec3(0,0,1)))),43.);
    vec3 col=base*(vec3(.31,.30,.31)+vec3(.78,.65,.51)*max(0.,dot(n,L)));
    col+=vec3(.21,.16,.11)*glint*(1.-m.g);
    col*=mix(.46,1.,smoothstep(.24,.63,m.r));
    if(m.b>.001) col=mix(col,disc(base,p),m.b);
    if(p.x>1200.){
        float pulse=1.+.1*sin(u_Time*2.+.015*p.x)+.18*u_Bass*u_AudioActive;
        col+=emit*3.9*pulse;
        vec2 fil=vec2(mod(p.x-1256.,140.)-70.,p.y-788.);
        if(abs(p.x-1536.)<282.)
            col+=vec3(.38,.049,.004)*pulse*exp(-length(fil*vec2(1.,.44))*.046);
        vec2 album=(p-vec2(1300,128))/472.;
        if(u_HasAlbumArt>.5 && all(greaterThanEqual(album,vec2(0))) && all(lessThanEqual(album,vec2(1)))) {
            vec2 edge=min(album,1.-album);
            vec3 printColor=textureLod(u_AlbumArt,album,max(0.,log2(textureSize(u_AlbumArt,0).x/472.))).rgb;
            col=mix(col,printColor*vec3(.88,.8,.72),smoothstep(0.,.004,min(edge.x,edge.y)));
        }
    } else {
        col+=emit*.63;
        vec2 face=p-vec2(1016,790);
        if(u_BuiltinClock>.5 && abs(face.x)<108. && abs(face.y)<40.)
            col+=vec3(2.85,.58,.036)*display(face);
        vec2 meter=p-vec2(p.x<594.?453.:735.,853.);
        if(abs(meter.x)<115. && abs(meter.y+61.)<70.) {
            bool left=p.x<594.;
            float level=left?.68*u_Bass+.22*u_Mid+.1*fun_fft(.13):
                             .29*u_Bass+.4*u_Mid+.22*u_Treble+.09*fun_fft(.62);
            col=deflect(col,meter,level,left?0.:1.4);
        }
    }
    FragColor=vec4(col,1.);
}
