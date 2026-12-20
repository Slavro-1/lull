// Thin kozo fibres laminated at different angles in the mould.
float strands(vec2 p) {
    vec2 q = p + vec2(2.6,1.8)*fun_noise2(p*.032);
    float a = fun_noise2(q*vec2(.052,.62));
    q = mat2(.67,.742,-.742,.67)*q;
    float b = fun_noise2(q*vec2(.083,.63));
    q = mat2(.64,.768,-.768,.64)*q;
    return a+.82*b+.73*fun_noise2(q*vec2(.073,.58));
}

float thread(float val, float width) {
    float grad = max(fwidth(val),.000012);
    return 1.-smoothstep(width-.48,width+.48,abs(val)/grad);
}

void main() {
    vec2 px = gl_FragCoord.xy;
    vec2 p = (px-.5*u_Resolution)/u_Resolution.y;
    vec2 r = fun_hash22(floor(px));
    float fibre = strands(px);
    vec3 normal = normalize(vec3(-.27*dFdx(fibre),-.27*dFdy(fibre),1.));
    float grain = fun_noise2(px*.42);
    float tooth = fun_fbm(p*28.+vec2(.6,2.9));
    float pool = fun_fbm(p*5.2+38.);
    float shade = dot(normal,normalize(vec3(-.48,.71,.54)));
    vec3 sheet = vec3(.98,.765,.53)*(.82+.19*tooth+.14*pool);
    sheet *= .76+.42*shade+.13*(r.y-.5)+.12*(grain-.5);
    sheet *= 1.+.13*max(0.,fibre-1.68)-.16*max(.73-fibre,0.);

    vec2 uv = v_UV+(vec2(tooth,pool)-.5)*.0024 + (r-.5)*.72/u_Resolution;
    vec3 ink = texture(u_Pass3,uv).rgb;
    float wood = (grain-.5)*.16+(r.x-.5)*.12+(fibre-1.3)*.09;
    float density = (.97*ink.x+.39*ink.y)*(1.+wood+.57*(tooth-.485));
    float stain = smoothstep(.019,.082,density);
    float black = smoothstep(.32,1.45,density);
    vec3 carbon = mix(vec3(.016,.038,.064),vec3(.004,.006,.010),black);
    carbon *= .64+.67*shade+wood+tooth*.27;
    vec3 transmittance = exp(-pow(max(0.,density),1.3)*vec3(10.2,8.7,7.13));
    vec3 col = mix(carbon,sheet,transmittance);
    // Granulated pigment banks build up on the advancing wet front.
    float lip = thread(ink.x+.4*ink.y-.115,1.8);
    col *= 1.-.25*lip*(.6+tooth);

    float leaf = fun_noise2(px*.091);
    float glint = fun_noise2(px*.29);
    float vein = thread(texture(u_Pass3,v_UV).z,.41+.91*leaf)*stain;
    float offshoot = thread(ink.x-.35,.79)*smoothstep(.39,.69,pool);
    float foil = max(vein,offshoot)*smoothstep(.25,.48,tooth+.18*wood);
    float dust = smoothstep(.73,.93,glint)*smoothstep(.71,.94,leaf);
    foil = max(foil,dust*stain);
    vec3 gold = vec3(1.24,.573,.084)*(.42+.7*glint+.63*wood);
    gold += vec3(1.4,.88,.26)*pow(leaf,4.)*(.58+.42*sin(7.*p.x+u_Time*.37));
    col = mix(col,gold,foil);

    vec2 edges = min(px,u_Resolution-px);
    float edge = min(edges.x,edges.y)-11.-11.*(tooth-.5)-3.8*(grain-.5)-5.*(pool-.5)-3.*wood;
    vec3 backing = vec3(.058,.039,.027)*(.78+.34*r.x);
    col *= 1.+.34*exp(-abs(edge)*.41);
    col = mix(backing,col,smoothstep(-.9,.9,edge));
    FragColor = vec4(col,1.);
}
