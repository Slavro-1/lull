// Brass orrery. Design space is y-down, with the right ascension index at noon.
const float tau = 6.28318530718;
const vec3 brass = vec3(1.,.554,.193);
float sq(float x) { return x*x; }
float disk(float d) {
    float w = max(.45, .58*fwidth(d));
    return 1. - smoothstep(-w, w, d);
}
vec2 polar(float a) { return vec2(sin(a), -cos(a)); }
mat2 rotate(float a) { return mat2(cos(a), sin(a), -sin(a), cos(a)); }

// A new shallow chord on each passage. The envelope reaches zero
// before the seed changes, including at the ends of the plate.
vec3 meteor(vec2 p) {
    float cycle = (u_Time+15.)/mix(19.,7.,u_MeteorPeak);
    vec2 seed = fun_hash22(vec2(floor(cycle), 31.));
    float f = fract(cycle)*(mix(19.,7.,u_MeteorPeak)/19.)*6.8;
    vec2 q = rotate(.33+.46*seed.x)*p;
    float x = q.x - mix(360.,-350.,f);
    float y = q.y - (seed.y-.5)*470. + .00018*q.x*q.x;
    float spark = exp(-.19*(x*x+y*y));
    float wake = exp(-.016*abs(x)-.8*y*y)*smoothstep(-2.,1.,x);
    return vec3(1.25,1.5,1.8)*(spark+.54*wake)
         * smoothstep(0.,.18,f)*(1.-smoothstep(.58,1.,f));
}

// Eccentric rete carried on a bowed, pierced meridian. The true sky
// stays fixed to sidereal time underneath this independent mechanism.
vec3 rete(vec3 sky, vec2 p, float r, float burnish) {
    vec2 q = rotate(-.044*u_Time-.42)*p;
    vec2 v = q - vec2(0.,-91.);
    float rail = length(v)-302.;
    float rim = abs(abs(rail)-3.4)-1.;
    float a = atan(v.y,v.x+.001);
    float tick = abs(sin(72.*a))*4.2;
    float marks = max(abs(rail)-3.,tick-.65);
    // Fold the two halves of a bow about the pivot.
    vec2 b = q * (q.y < 0. ? -1. : 1.);
    float arc = length(b-vec2(536.,207.))-574.65;
    float bridge = min(abs(arc)-1.6, abs(abs(arc)-5.)-.69);
    float finial = length(vec2(arc,b.y-397.));
    float ring = min(abs(finial-9.)-1.8,abs(r-12.)-2.);
    float d = min(min(rim,marks),min(ring,min(bridge,r-5.)));
    float gem = min(finial-3.6,r-4.);
    vec3 alloy = brass*(.35+1.35*burnish)*(.35+1.14*u_Param0.z);
    vec3 col = sky*(1.-.68*disk(d-1.6));
    col = mix(col,alloy*(.65+.42*smoothstep(-1.,.3,d)),disk(d));
    col = mix(col,vec3(1.9,.48,.08),disk(gem));
    return mix(sky,col,disk(r-416.));
}

vec3 atlas(vec2 p, float r) {
    vec2 q = rotate(u_Sidereal) * p;
    vec2 uv = .5 + q/960.;
    vec3 stars = texture(u_PlateEmissive, uv).rgb;
    vec3 scatter = texture(u_PlateDepth, uv).rgb;
    vec3 lines = texture(u_PlateNormal, uv).rgb;

    // Invert the polar projection and measure distance to the galactic plane.
    float theta = r*tau/1200.;
    vec3 equatorial = vec3(vec2(-q.y,q.x)*sin(theta)/max(r,.001), cos(theta));
    float lat = dot(equatorial, vec3(-.867666,-.198076,.455984));
    vec2 stream = q + vec2(17.,10.)*sin(.078*u_Time+.007*q.yx)
                + vec2(.71,-.48)*u_Time;
    float cloud = fun_fbm(.014*stream);
    float dust = fun_fbm(.063*stream + 3.*cloud);
    float lane = lat + .19*(cloud-.5) + .075*(dust-.5);
    float halo = exp(-5.*lat*lat);
    float band = exp(-20.*lane*lane) * (1. - .78*exp(-390.*sq(lane-.023)));
    float glitter = fun_noise2(.29*stream);
    vec3 nebula = mix(vec3(.07,.26,.49),vec3(.57,.24,.14),smoothstep(.38,.79,cloud));
    float drift = .92 + .08*sin(.167*u_Time + cloud*7. + .012*q.y);
    vec3 col = vec3(.002,.006,.019) + vec3(.002,.012,.018)*halo;
    col *= mix(vec3(1.),vec3(.55,.67,1.52),u_NightDepth);
    col += u_Param0.x * drift * nebula * (band + .26*halo)
         * sq(dust)*(.4 + 1.32*glitter);
    col *= 1.-.55*smoothstep(352.,423.,r);
    col = mix(col,vec3(.006,.012,.021),smoothstep(419.,421.,r));
    col += lines.x * mix(vec3(.055,.094,.14), brass*.88, smoothstep(419.,423.,r));
    col += u_Param0.y * (lines.y*vec3(.22,.42,.61) + lines.z*brass*.78);

    float bloom = smoothstep(.33,1.,u_Stillness);
    float ecliptic = dot(equatorial,vec3(0.,-.39778,.91748));
    float zodiac = (1.-smoothstep(.10,.29,abs(ecliptic)))*bloom;
    col += brass * u_Param0.y * (lines.y*zodiac + .56*lines.z*bloom);
    float twinkle = 1. + .19*sin(.81*u_Time + q.x*.09 + q.y*.04)
                       + .11*sin(1.22*u_Time - q.y*.19);
    vec3 light = stars * (2.05 + stars*1.7)
               + vec3(.49,.7,1.) * dot(scatter, vec3(.48,.36,.25));
    light *= 1. + .34*bloom + .14*sin(.056*q.y-.089*q.x+2.1*u_Time);
    vec3 transients = meteor(p);
    if (u_IssProx > .15) {
        vec2 direction = vec2(.96,-.28);
        vec2 offset = p - vec2(0.,-90.) - direction*(fract(u_Time/70.)-.5)*940.;
        float tail = clamp(-dot(offset,direction),0.,8.);
        vec2 wake = offset + tail*direction;
        float transit = exp(-.36*dot(offset,offset))
                      + .22*exp(-.9*dot(wake,wake)-.28*tail);
        transients += vec3(1.75,1.48,.99)*transit*smoothstep(.15,.65,u_IssProx);
    }
    return col + (light*twinkle + transients)*disk(r-419.);
}

vec3 lunar(vec2 p, vec3 base) {
    vec2 q = p/101.;
    float r = length(q);
    vec3 n = vec3(q, sqrt(max(0.,1.-r*r)));
    float phase = tau*u_MoonPhase;
    float light = dot(n,vec3(sin(phase),0.,-cos(phase)));
    float mare = fun_fbm(q*3.7 + vec2(.4,2.));
    float rock = fun_fbm(q*26.);
    float soil = (.63 + .55*rock) * (.55 + .52*smoothstep(.34,.59,mare+.19*(q.y+.1)));
    vec3 body = vec3(.034,.068,.115) + vec3(1.55,1.32,.92)
              * smoothstep(-.018,.025,light) * (.24+.76*sqrt(max(light,0.)));
    base += vec3(.032,.06,.11)*exp(-9.*abs(r-1.));
    base = mix(base, soil*body, disk(r-1.));
    base += brass * 1.45 * disk(length(p-146.*polar(phase))-5.2);
    return base;
}

float hand(vec2 p, float angle, float len, float width) {
    vec2 q = rotate(-angle)*p;
    float taper = 1. - .87*smoothstep(.39,1.,-q.y/len);
    return disk(max(abs(q.x)-width*taper,abs(q.y+.5*len-8.)-.5*len-8.));
}

vec3 solar(vec2 p, vec3 base) {
    float r = length(p);
    float day = smoothstep(-.25,.5,u_SunElev);
    float a = atan(p.y,p.x+.0001);
    vec3 sun = mix(vec3(.78,.156,.054),vec3(2.6,1.37,.46),day);
    base += sun * (.48*exp(-sq(.023*r)) + .11*exp(-sq(.008*r)))
          * (.89 + .11*cos(13.*a + .32*u_Time)*smoothstep(12.,36.,r));
    base = mix(base,sun*(.71+.3*fun_fbm(p*.085)),disk(r-32.));
    float minute = (u_Clock.y+u_Clock.z/60.)/60.;
    float h = tau*(u_Clock.x+minute)/12.;
    float m = tau*minute;
    float shadow = max(hand(p,h,69.,6.5),hand(p,m,109.,4.6));
    base *= 1.-.94*shadow;
    base = mix(base,brass*1.62,max(hand(p,h,68.,4.),hand(p,m,108.,2.4)));
    vec2 sweep = texelFetch(u_Pass0,ivec2(0),0).xy;
    float seconds = tau*(sweep.x+sweep.y)/60.;
    vec2 tail = p+27.*polar(seconds);
    base *= 1. - .89*hand(p,seconds,118.,4.);
    float needle = max(hand(p,seconds,115.,2.),hand(-p,seconds,27.,1.65));
    needle = max(needle,disk(abs(length(tail)-5.)-1.4));
    base = mix(base,vec3(2.6,.73,.12),needle);
    base = mix(base,vec3(.019,.026,.044),disk(r-8.));
    return mix(base,brass*2.,disk(r-4.));
}

void main() {
    vec2 size = vec2(1920.,1080.);
    vec2 p = (v_UV-.5)*vec2(1.,-1.)*u_Resolution * max(size.x/u_Resolution.x,size.y/u_Resolution.y);
    vec2 uv = p/size + .5;
    float r = length(p);
    // Rotate just the engraved annuli. Explicit gradients avoid false
    // mip transitions at the boundaries between independent rings.
    vec2 sub = vec2(abs(p.x)-701.,p.y);
    float sr = length(sub);
    vec2 samplePos = p;
    if (r > 474. && r < 498.) samplePos = rotate(.012*u_Time)*p;
    if (r > 456. && r < 471.) {
        samplePos = rotate(-.018*u_Time)*p;
        // The tick scale repeats every ten degrees. Substitute the
        // opposite arc wherever the source includes the fixed index.
        if (samplePos.y < 0. && abs(samplePos.x) < 10.) samplePos *= -1.;
        if (p.y < 0. && abs(p.x) < 8. - .62*abs(p.y+456.)) samplePos = p;
    }
    if (sr>165. && sr<201. && r>509.)
        // The inward edge of the source bezel is partly occluded
        // by the chart. Sample its symmetric outer half throughout.
        samplePos = abs(rotate(.029*u_Time)*sub) + vec2(701.,0.);
    vec3 enamel = textureGrad(u_PlateAlbedo,samplePos/size+.5,dFdx(uv),dFdy(uv)).rgb;
    vec2 border = abs(p) - .5*size;
    enamel *= 1.-smoothstep(-12.,0.,max(border.x,border.y));
    vec2 metal = r < 518. ? p : sub;
    float sheen = dot(metal,polar(.86+.135*u_Time+.23*sin(.12*u_Time))) / max(1.,length(metal));
    float burnish = .31+.65*sq(sheen)+.56*exp(-sq(5.*(sheen+.58)));
    burnish += 1.1*exp(-sq(14.*(sheen-.65)));
    float grit = fun_noise2(p*.34);
    vec3 col = enamel * (.45 + 1.08*u_Param0.z) * burnish * (.83+.34*grit);
    col += vec3(.002,.006,.012)*(.55+fun_fbm(.008*p));
    float quiet = smoothstep(470.,760.,-p.x)*smoothstep(205.,370.,p.y);
    col *= 1.-.67*quiet;
    if (r < 451.) {
        vec3 map = rete(atlas(p,r),p,r,burnish);
        float needle = disk(abs(p.x) + .53*abs(p.y+458.) - 7.);
        col = mix(col, map, disk(r-448.)*(1.-needle));
    } else if (length(sub)<220.) {
        col = p.x<0. ? solar(vec2(-sub.x,sub.y),col) : lunar(sub,col);
    }
    FragColor = vec4(col,1.);
}
