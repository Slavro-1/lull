// Axonometric projection of a staggered array of hexagonal pistons.
// Heights are in projected row pitches. Only rows within reach of a
// pixel need to be tested, and only the visible key needs shading.
float sq(float x) { return x*x; }
float line(float x, float w) { return exp2(-sq(x/w)); }
float envelope(vec2 p, float t) {
    vec2 q = p*(.94-.60*u_Param0.y);
    float a = length(q-vec2(4.*sin(.13*t),-2.5+1.4*cos(.18*t)));
    float b = length(q+vec2(7.,3.*sin(.15*t)));
    float drive = .62*cos(a-.415*t)+.26*cos(b+.27*t)+.12*sin(q.x+q.y+.45*t);
    return .5+.5*drive;
}

vec3 enamel(vec2 hit, vec2 id, float level, float lift, float aa, float t) {
    float hue = u_Param0.z;
    float gap = .5-abs(hit.x);
    float top = .536-.5*abs(hit.x)-.8660254*hit.y;
    float border = .536-.5*abs(hit.x)-.8660254*abs(hit.y);
    // Recessed joints and a narrow fired bevel with a rolled gilt edge.
    float d = min(gap-.023,border-.059);
    float face = smoothstep(-aa,aa,d);
    float left = smoothstep(-aa,aa,-hit.x);
    float sideDepth = max(0.,-border);
    float grain = fun_hash12(id+14.);
    float value = smoothstep(.04,1.02,level+.08*(grain-.5));
    vec3 deep = mix(vec3(.033,.011,.059),vec3(.005,.035,.052),hue);
    vec3 mid = mix(vec3(.25,.091,.142),vec3(.033,.33,.328),hue);
    vec3 milk = mix(vec3(.94,.65,.44),vec3(.81,.93,.86),hue);
    vec3 glaze = mix(deep,mid,smoothstep(.13,.71,value));
    glaze = mix(glaze,milk,smoothstep(.46,1.,value));
    float gilt = smoothstep(.958,.974,grain);
    vec3 gold = vec3(1.,.535,.16);
    vec3 cap = mix(glaze,gold*.58,gilt);
    float slope = envelope(id+vec2(-1.,.866),t)-level;
    float shade = exp2(-max(0.,slope*lift)*3.);
    float light = .34+.38*value-.32*hit.x+.29*hit.y;
    float sheen = line(.42*hit.x+.67*hit.y-.51*sin(.29*t+.2*id.x+.1*id.y),.24);
    vec3 tile = cap*light+vec3(.93,.97,1.)*(.009+.088*value)*sheen;
    tile += gold*gilt*(1.6*line(hit.x+.53*hit.y+.26,.082)+.42*sheen);
    float rim = line(d-.027,aa+.009);
    tile *= 1.-.33*rim;
    tile += rim*(.044+.78*max(0.,hit.y-hit.x))*mix(milk,gold,gilt);
    float shine = line(abs(hit.x)-.29,.058);
    vec3 wall = mix(glaze*.56,gold*.52,gilt)*(.29+.66*left+.29*shine);
    wall += gold*(.27+.54*shine+.35*left)*line(sideDepth-.122,aa+.02);
    wall *= exp2(-sideDepth*2.8);
    wall *= .29+.71*smoothstep(.0,.06,gap);
    vec3 color = mix(wall,tile,face)*(.29+.71*shade);
    color *= .12+.88*smoothstep(-aa,aa,min(top-.023,gap-.006));
    // Light from a long window reflected by the slightly crowned glaze.
    float arc = hit.y-.26*sq(hit.x+.12)+.18*hit.x+.34*sin(.37*id.y+.13*t);
    color += face*vec3(.75,.89,1.)*line(arc-.17,.087)*(.012+.091*value);
    return color*(.90+.12*grain);
}

void main() {
    float t = u_Time;
    vec2 uv = (v_UV-.5)*vec2(u_Resolution.x/u_Resolution.y,1.);
    vec2 p = (uv-vec2(.015,.012)*u_Parallax)*11.6;
    p.y /= .54;
    float w = fwidth(p.x);
    float lift = .79+3.31*u_Param0.x;
    float row = floor((p.y-lift-.58)/.8660254);
    float blur = smoothstep(.02,.58,uv.y-.49*uv.x);
    float aa = w*(.73+blur*1.9);
    vec3 color = vec3(0.);
    float remaining = 1.;
    for(int i=0;i<9;i++) {
        float j = row+float(i);
        float offset = .5*mod(j,2.);
        vec2 center = vec2(floor(p.x-offset+.5)+offset,j*.8660254);
        float amp = envelope(center,t);
        vec2 local = p-center-vec2(0.,lift*amp);
        float d = .536-.5*abs(local.x)-.8660254*local.y;
        // A partially covered silhouette also reveals the next row.
        float coverage = smoothstep(-aa,aa,d);
        if(coverage>0.) {
            color += remaining*coverage*enamel(local,center,amp,lift,aa,t);
            remaining *= 1.-coverage;
            if(remaining<.001) break;
        }
    }
    color *= .982+.036*fun_noise2(p*31.);
    color = mix(color,vec3(.004,.008,.017),.98*blur);
    FragColor = vec4(color,1.);
}
