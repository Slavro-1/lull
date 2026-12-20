vec3 transport(vec2 uv, float dt) {
    vec2 cells = vec2(textureSize(u_Pass2,0));
    vec2 mid = uv-.5*dt*texture(u_Pass2,uv).xy/cells;
    vec2 origin = uv-dt*texture(u_Pass2,mid).xy/cells;
    vec2 dx = vec2(1./u_Resolution.x,0.), dy = vec2(0.,1./u_Resolution.y);
    vec3 c = texture(u_Pass3,origin).rgb;
    vec3 l = texture(u_Pass3,origin-dx).rgb, r = texture(u_Pass3,origin+dx).rgb;
    vec3 b = texture(u_Pass3,origin-dy).rgb, t = texture(u_Pass3,origin+dy).rgb;
    // Compensate the variance of bilinear transport while bounding extrema
    // to keep fine calligraphic edges without negative concentrations.
    vec2 f = fract(origin*u_Resolution-.5);
    vec2 diffusion = vec2(.008*dt)-.43*f*(1.-f);
    vec3 corrected = c+diffusion.x*(l+r-2.*c)+diffusion.y*(b+t-2.*c);
    return clamp(corrected,min(c,min(min(l,r),min(b,t))),max(c,max(max(l,r),max(b,t))));
}

void main() {
    vec2 uv = v_UV;
    float dt = clamp(u_Delta*60.,0.,1.7);
    float t = .185*u_Time;
    vec2 p = (uv-.5)*u_Resolution/u_Resolution.y;
    vec2 q = p+vec2(-.17*t,.08*sin(t));
    float wet = fun_fbm(q*3.7+vec2(5.,9.));
    float dry = fun_fbm(q*9.7-vec2(3.1,7.8));
    float stroke = p.y-.28*p.x-.105*sin(5.1*p.x-1.4*t)
                   -.09*cos(4.6*p.x+1.7*t)-.35*(wet-.5)-.13*(dry-.48);
    float bristle = fun_noise2(vec2(p.x*17.+t,stroke*128.));
    float width = .031+.063*wet+.025*cos(8.2*p.x+t);
    float brush = exp(-pow(abs(stroke)/width,2.0));
    float wash = exp(-pow(abs(stroke+.16*sin(3.*p.x+t))/.104,2.0));
    float fleck = smoothstep(.39,.76,dry*.68+bristle*.32);
    float pools = .42+.38*cos(9.4*p.x-1.13*t)+.44*dry;
    vec3 source = vec3(brush*pools*(.43+1.37*fleck), wash*(.39+dry), brush*(wet-.49)+.38*wash*(dry-.5));
    vec3 c = transport(uv,dt);
    vec3 rate = vec3(.0125,.0051,.014);
    c = c*exp(-dt*vec3(.0049,.0057,.0072))+dt*rate*source;
    if (texture(u_Pass3,uv).a == 0.) c = source*vec3(1.46,1.06,1.);
    FragColor = vec4(c,1.);
}
