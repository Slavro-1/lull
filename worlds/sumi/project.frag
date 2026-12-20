void main() {
    vec2 dx = vec2(1./u_Resolution.x,0.), dy = vec2(0.,1./u_Resolution.y);
    vec2 p = v_UV;
    vec2 grad = vec2(texture(u_Pass1,p+dx).x,texture(u_Pass1,p+dy).x)-texture(u_Pass1,p).x;
    vec2 v = texture(u_Pass0,p).xy-grad;
    // Forward curl annihilates the pressure gradient.
    float curl = texture(u_Pass0,p+dx).y-texture(u_Pass0,p).y
               - texture(u_Pass0,p+dy).x+texture(u_Pass0,p).x;
    FragColor = vec4(v,curl,1.);
}
