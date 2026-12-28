#version 460 core
const vec2 size=vec2(1920,1080);
const float tau=6.283185307;

float clockHand(vec2 p,float phase,float extent,float back,float w0,float w1) {
    vec2 d=vec2(sin(phase*tau),-cos(phase*tau));
    float t=clamp(dot(p,d),-back,extent);
    float f=clamp((t+back)/max(extent+back,1e-4),0.,1.);
    return length(p-d*t)-mix(w0,w1,f);
}

// Victorian Kew-style cast-iron & aged-brass conservatory clock mounted on the
// central roof-arch suspension rod above the hanging lantern.
vec3 conservatoryClock(vec3 col,vec2 p,float day,float lamps,vec3 ambient,vec3 direct) {
    vec2 ctr=vec2(960.,152.);
    vec2 q=p-ctr;
    float r=length(q);
    float R=49.;
    if(abs(q.x)>68. || abs(q.y)>80.) return col;

    // Subtle cast-iron mounting collars gripping the central vertical lantern rod.
    float topFinial=fun_sd_rounded_box(q-vec2(0.,-55.),vec2(5.2,8.5),2.4);
    float botFinial=fun_sd_rounded_box(q-vec2(0.,55.),vec2(5.2,8.5),2.4);
    float bracketMask=1.-smoothstep(-0.7,0.8,min(topFinial,botFinial));
    vec3 ironCol=vec3(0.036,0.044,0.048)*(0.75+0.65*day)
                +vec3(0.24,0.11,0.03)*lamps*smoothstep(-40.,65.,q.y)*0.6;
    col=mix(col,ironCol,bracketMask);

    // Soft atmospheric drop halo behind the iron bezel.
    col*=1.-0.28*(1.-smoothstep(R-2.,R+11.,r));

    float outerMask=1.-smoothstep(R-0.8,R+0.8,r);
    if(outerMask<=0.001) return col;

    vec2 nrm=q/max(r,1e-4);
    float topSky=max(0.,-nrm.y*0.85-nrm.x*0.35);
    float botLamp=max(0.,nrm.y*0.92);

    // Outer cast-iron housing (43.5..49) + stepped antique-brass bezel (39.5..44).
    vec3 housing=vec3(0.028,0.036,0.040)*(0.72+0.68*day)
                +direct*topSky*0.20
                +vec3(0.38,0.16,0.04)*lamps*botLamp*0.72;
    vec3 brass=vec3(0.46,0.32,0.14)*(0.44+0.58*day)
              +vec3(0.42,0.26,0.09)*direct*topSky*0.52
              +vec3(0.56,0.26,0.06)*lamps*(0.32+0.82*botLamp);

    float brassMask=1.-smoothstep(43.2,44.4,r);
    float dialMask=1.-smoothstep(39.0,40.2,r);

    // Milk-glass enamel dial: warmly honey-backlit at dusk/night, crisp ivory in daylight.
    vec3 dayFace=vec3(0.84,0.82,0.75)*(ambient*0.85+direct*0.48+vec3(0.12));
    vec3 nightFace=vec3(0.92,0.68,0.35)*(0.30+0.26*exp(-dot(q,q)/1900.));
    vec3 dial=mix(nightFace,dayFace,day*0.78+0.08);
    // Curved glass shading + inner bezel ambient occlusion.
    dial*=1.-0.24*smoothstep(27.,40.,r);
    float glassGlint=smoothstep(0.55,0.92,-q.x/40.*0.65-q.y/40.*0.75)*smoothstep(20.,38.,r);
    dial+=mix(vec3(0.14,0.20,0.26),vec3(0.28,0.26,0.20),day)*glassGlint*0.26;

    // Fine railway minute track & 12 Victorian hour batons.
    float rail=1.-smoothstep(0.45,1.15,abs(r-35.2));
    float ang=atan(q.x,-q.y);
    float s60=tau/60.;
    float rel60=ang-round(ang/s60)*s60;
    float mTick=max(abs(rel60)*r-0.45,abs(r-33.1)-1.6);
    float mTickMask=(1.-smoothstep(-0.4,0.6,mTick))*step(30.,r);

    float s12=tau/12.;
    float idx12=round(ang/s12);
    float rel12=ang-idx12*s12;
    bool card=(mod(idx12+12.,3.)<0.5);
    float hLen=card?5.6:3.7;
    float hW=card?1.30:0.85;
    float hTick=max(abs(rel12)*r-hW,abs(r-(34.0-hLen*0.5))-hLen*0.5);
    float hTickMask=(1.-smoothstep(-0.4,0.6,hTick))*step(25.,r);

    vec3 ink=vec3(0.045,0.040,0.036);
    dial=mix(dial,ink,max(rail*0.58,max(mTickMask*0.44,hTickMask*0.95)));

    // Live Victorian tapered hands driven by u_Clock.
    float sec=u_Clock.z;
    float minute=u_Clock.y+sec/60.;
    float hour=mod(u_Clock.x,12.)+minute/60.;
    float hSh=min(clockHand(q-vec2(1.0,1.3),hour/12.,20.5,5.0,2.45,1.15),
                  clockHand(q-vec2(1.0,1.3),minute/60.,30.0,7.0,1.85,0.85));
    dial*=1.-0.24*(1.-smoothstep(-0.8,1.8,hSh));

    float hM=1.-smoothstep(-0.45,0.55,clockHand(q,hour/12.,20.5,5.0,2.40,1.08));
    float mM=1.-smoothstep(-0.45,0.55,clockHand(q,minute/60.,30.0,7.0,1.80,0.80));
    dial=mix(dial,ink,max(hM,mM));

    float sM=1.-smoothstep(-0.35,0.55,clockHand(q,sec/60.,31.5,8.2,0.56,0.40));
    dial=mix(dial,vec3(0.56,0.22,0.07),sM*0.90);
    dial=mix(dial,ink,1.-smoothstep(2.4,3.2,r));
    dial=mix(dial,brass*1.2,1.-smoothstep(1.1,1.8,r));

    vec3 face=mix(housing,brass,brassMask);
    face=mix(face,dial,dialMask);
    return mix(col,face,outerMask);
}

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
    float night=1.-day;
    float moonIllum=.5-.5*cos(u_MoonPhase*tau);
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
    // Gentle real-sky lunar arc through the upper-right glass dome arch (framed clear of clock & palms)
    float nightPhase=fract(u_Clock.w+.5)-.5;
    float moonArc=clamp((nightPhase-(u_MoonPhase-.5)*.35)*1.25,-1.,1.);
    vec2 moonPos=vec2(1135.+moonArc*68.,148.+moonArc*moonArc*18.);
    vec2 source=mix(moonPos+vec2(180.,-210.),vec2(1730.-545.*sun,-347.-160.*sun),day);
    vec2 delta=source-p;
    vec3 L=normalize(vec3(delta,436.));
    float cloud=fun_noise2(vec2((p.x+p.y*.69)*.0026-u_Time*.026,p.y*.0016));
    float transmission=.28+.72*smoothstep(.19,.71,cloud);
    float lit=max(0.,dot(n,L));
    float wax=pow(max(0.,dot(n,normalize(L+vec3(0,0,1)))),26.);
    float through=leaf*max(0.,-dot(n,L));
    vec3 solar=mix(vec3(.94,.77,.46),vec3(1.2,.61,.23),twilight);
    vec3 ambient=mix(vec3(.13,.30,.46)*(.84+.24*moonIllum),vec3(.49,.63,.69),day);
    vec3 direct=mix(vec3(.16,.34,.56)*(.68+.48*moonIllum),solar,day)*transmission;
    vec3 col=base*(ambient+direct*(lit*1.35+.24+through*1.2));
    col+=direct*wax*(1.-m.g)*.18;
    col+=glass*base*mix(vec3(-.084,-.15,-.08),vec3(.52,.46,.34),day);

    // Real-location astronomical Moon & delicate night stars visible behind the conservatory glass roof
    if (night > .02 && glass > .01) {
        float skyBand = smoothstep(520., 160., p.y);
        // Deepen upper glass panes into a clear twilight-indigo night sky so the Moon reads cleanly
        vec3 nightSkyTint = mix(vec3(.028, .056, .112), vec3(.012, .026, .062), smoothstep(440., 40., p.y));
        col = mix(col, mix(col, nightSkyTint, .62 * skyBand), night * glass);

        // Soft stars twinkling through the upper conservatory glass
        if (skyBand > .01) {
            float starBoost = mix(1.22, .82, moonIllum);
            vec2 sp = p + u_Parallax * vec2(8., 4.);
            vec2 sCell = floor(sp * (1. / 46.));
            vec2 sSeed = fun_hash22(sCell + vec2(9.1, 4.7));
            if (sSeed.x > .64) {
                vec2 sq = (fract(sp * (1. / 46.)) - .18 - .64 * sSeed) * 46.;
                float sd = length(sq);
                float tw = .65 + .35 * sin(u_Time * .85 + sSeed.y * 71.);
                float st = exp(-sd * sd * .42) * smoothstep(.64, .99, sSeed.x) * tw;
                vec3 sTint = mix(vec3(.76, .88, 1.08), vec3(1.06, .92, .74), sSeed.y);
                col += sTint * st * skyBand * night * glass * starBoost * (1. - u_Precip * .55) * .68;
            }
        }

        // Real-location 3D spherical Moon phase seen through the glass dome (ribs & ferns silhouette in front!)
        float moonVis = smoothstep(.18, .72, night) * (1. - u_Precip * .28);
        if (moonVis > .01) {
            vec2 mq = p - moonPos;
            float md2 = dot(mq, mq);
            if (md2 < 220000.) {
                float md = sqrt(md2);
                float coronaPow = (.20 + .80 * moonIllum) * moonVis * glass;
                col += vec3(.22, .36, .60) * (.22 * exp(-md * md / 28000.) + .24 * exp(-md * md / 5600.)) * coronaPow;
                col += vec3(.52, .48, .38) * .20 * exp(-md * md / 2400.) * coronaPow;

                float mR = 44.;
                float aa = max(.7, 1080. / max(u_Resolution.y, 1.));
                if (md < mR + aa + 1.) {
                    float diskM = 1. - smoothstep(mR - aa, mR + aa, md);
                    if (diskM > .001) {
                        vec2 mn = mq / mR;
                        float mz = sqrt(max(0., 1. - dot(mn, mn)));
                        vec3 nM = vec3(mn.x, -mn.y, mz);
                        float phaseAng = u_MoonPhase * tau;
                        vec3 moonSunDir = normalize(vec3(sin(phaseAng), .14 * sin(phaseAng), -cos(phaseAng)));
                        float ndl = dot(nM, moonSunDir);
                        float litM = smoothstep(-.04, .14, ndl);

                        float mare = smoothstep(.42, .76, fun_noise2(mn * 2.5 + vec2(1.8, 1.1))) * .18
                                   + smoothstep(.48, .80, fun_noise2(mn * 4.5 - vec2(.8, 1.4))) * .09;
                        float softAlb = 1. - mare;
                        float limb = .82 + .18 * pow(mz, .45);

                        vec3 earthshine = col * .32 + vec3(.012, .022, .046) * softAlb;
                        vec3 litMoon = mix(vec3(.96, .98, 1.06), vec3(1.56, 1.48, 1.28), smoothstep(0., .65, ndl))
                                     * softAlb * limb;
                        col = mix(col, mix(earthshine, litMoon, litM), diskM * moonVis * glass * .96);
                    }
                }
            }
        }
    }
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
    float lamps=1.-.78*day;
    vec2 clkP=(vec2(v_UV.x,1.-v_UV.y)+u_Parallax*(.28-.42)*3./size)*size;
    if(u_BuiltinClock>.5) col=conservatoryClock(col,clkP,day,lamps,ambient,direct);
    col+=beam*mix(vec3(.046,.095,.154),solar*.55,day);
    col+=vec3(.165,.069,.017)*pool*floorMask*(1.-day)*(.92-.48*bars);
    col+=mix(vec3(.042,.103,.17),solar*.43,day)*veil*(.46+.78*transmission);
    vec2 pair=vec2(abs(p.x-960.),p.y);
    vec3 glow=lampLight(pair,vec2(0,289),184.)+lampLight(pair,vec2(355,342),144.)+
              lampLight(pair,vec2(159,476),127.);
    col+=lamps*(emit*3.5+glow);
    col+=vec3(1.,.64,.16)*(pollen(p,107.,6.)+pollen(p+327.,165.,11.))*(.39+.57*shaft);
    FragColor=vec4(max(vec3(.0005),col),1.);
}
