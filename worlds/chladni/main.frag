float height(vec2 uv) {
    return dot(texture(u_Pass1,uv).rg,vec2(.35,.65));
}

void main() {
    vec2 p = (gl_FragCoord.xy-.5*u_Resolution)/u_Resolution.y;
    vec2 uv = v_UV, inv = 1.0/u_Resolution;
    vec2 st = mat2(.96,.28,-.28,.96)*p;
    vec2 r = fun_hash22(floor(gl_FragCoord.xy));
    float layers = fun_fbm(st*vec2(7.,22.));
    float grit = fun_noise2(st*vec2(210.,430.) + 6.0*layers);
    float mica = fun_noise2(st*vec2(86.,780.) + 12.0*layers);
    float light = exp(-1.8*dot(p+vec2(.28,-.31),p+vec2(.28,-.31)));
    float rim = exp(-abs(st.y-.56)*8.);
    vec3 stone = mix(vec3(.005,.008,.012), vec3(.025,.033,.042),light)
               + vec3(.024,.015,.008)*rim;
    stone *= (.55+.49*layers+.29*grit+.16*mica) * (.74+.49*r.x);
    stone += .035*smoothstep(.88,1.,grit)*r.y;

    vec2 key = normalize(vec2(-.75+.32*sin(.22*u_Time),.89));
    float hill = height(uv);
    float shadow = height(uv+inv*key*3.5);
    float ao = texture(u_Pass1,uv).x;
    stone *= exp(-3.5*shadow-1.2*ao);
    float sand = texture(u_Pass0,uv).r;
    vec2 dx = vec2(inv.x*2.,0.);
    vec2 dy = vec2(0.,inv.y*2.);
    vec2 slope = vec2(height(uv-dx)-height(uv+dx),height(uv-dy)-height(uv+dy));
    float gleam = clamp(.56 + dot(slope,key)*1.2,.05,1.);
    vec2 facet = fun_hash22(floor(gl_FragCoord.xy)+81.3)-.5;
    vec3 n = normalize(vec3(1.8*slope + 2.35*facet,1.));
    vec3 l = normalize(vec3(key,.78));
    float flash = pow(max(dot(n,normalize(l+vec3(0,0,1))),0.),46.);
    vec3 brass = mix(vec3(.38,.144,.029),vec3(1.,.666,.263),r.y);
    float keyPower = (.56+light*.8+.29*rim);
    brass *= (.17+.82*gleam) * (.21+.96*max(0.,dot(n,l))) * keyPower;
    brass += vec3(3.9,2.56,1.10)*flash*keyPower;
    brass += vec3(.18,.113,.065) * pow(max(0.,dot(n,normalize(vec3(-key,.56)))),8.);
    vec3 col = mix(stone+vec3(.084,.042,.012)*ao*gleam,brass,sand);
    FragColor = vec4(col,1);
}
