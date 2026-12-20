float relief(vec2 uv) {
    return dot(texture(u_Pass0,uv).rgb,vec3(.41,.66,.38));
}

// The Sobel stencil preserves very fine relief in the moving tips.
vec2 sobel(vec2 uv, vec2 d) {
    float tl = relief(uv+vec2(-d.x,d.y)), tr = relief(uv+d);
    float bl = relief(uv-d), br = relief(uv+vec2(d.x,-d.y));
    float l = relief(uv-vec2(d.x,0)), r = relief(uv+vec2(d.x,0));
    float b = relief(uv-vec2(0,d.y)), t = relief(uv+vec2(0,d.y));
    return .125*vec2(tr+2.*r+br-tl-2.*l-bl, tr+2.*t+tl-br-2.*b-bl);
}

float occlusion(vec2 uv, vec2 stepUV, float h) {
    vec2 o = vec2(stepUV.x,-stepUV.y);
    vec4 rim = vec4(relief(uv+stepUV),relief(uv-stepUV),relief(uv+o),relief(uv-o));
    return dot(max(rim-h,vec4(0.)),vec4(.25));
}

void main() {
    vec2 uv = v_UV;
    vec2 d = 1./u_Resolution;
    vec2 p = (gl_FragCoord.xy-.5*u_Resolution)/u_Resolution.y;
    vec4 field = texture(u_Pass0,uv);
    float h = relief(uv);
    vec2 g = sobel(uv,d);
    float ao = exp(-3.8*occlusion(uv,3.*d,h) - 1.75*occlusion(uv,10.*d,h));
    vec2 seed = fun_hash22(floor(gl_FragCoord.xy));
    float brush = fun_noise2(gl_FragCoord.xy*vec2(.034,.85))-.5;
    vec3 n = normalize(vec3(-g*18.+.075*(seed-.5)+vec2(.0,brush*.14),1.));
    vec2 lamp = vec2(.52,.38)*vec2(cos(.16*u_Time+1.9),sin(.16*u_Time+1.9));
    vec3 l = normalize(vec3(lamp-p,.52));
    vec3 v = vec3(0,0,1), halfV = normalize(l+v);
    float nl = max(0.,dot(n,l)), nh = max(0.,dot(n,halfV));
    float spot = .37+1.1*exp(-2.85*dot(lamp-p,lamp-p));
    float mineral = smoothstep(.04,.48,h-.25*field.z);
    float gold = smoothstep(.48,1.0,field.x + .23*field.y);
    float patina = fun_fbm(p*6.8);
    vec3 bronze = mix(vec3(.008,.012,.012),vec3(.064,.034,.016),patina*patina);
    bronze *= .87 + brush*.32 + .21*seed.x;
    vec3 base = mix(bronze,mix(vec3(.60,.49,.33),vec3(.51,.196,.026),gold),mineral);
    // GGX distribution, Schlick Fresnel and Smith masking for the three materials.
    float a = mix(.41,.26,mineral)-.11*gold;
    float den = nh*nh*(a*a-1.)+1.;
    float D = a*a / (3.14159*den*den);
    float k = .5*a;
    vec3 f0 = mix(vec3(.036),vec3(.91,.54,.14),gold);
    vec3 F = f0+(1.-f0)*pow(1.-max(dot(halfV,v),0.),5.);
    float vis = .25/(mix(nl,1.,k)*mix(n.z,1.,k));
    vec3 color = base*(.095+.85*spot*nl) + F*D*vis*spot*nl*.53;
    color += vec3(.28,.36,.4)*pow(1.-n.z,3.)*mineral;
    color += vec3(.61,.221,.024)*gold*(.06+field.x*field.x);
    if (u_TouchEnergy > .001) {
        // Only living tips and their fresh deposits catch the amber light.
        vec2 offset = (uv-u_TouchUV)*u_Resolution/u_Resolution.y;
        float warmth = u_TouchEnergy*exp(-46.*dot(offset,offset));
        color += vec3(.45,.19,.033)*warmth*(field.x+.25*field.w);
    }
    color *= ao*(.94+.12*seed.y);
    FragColor = vec4(color,1.);
}
