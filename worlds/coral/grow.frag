const vec4 water = vec4(1,0,1,0);
void main() {
    vec2 uv = v_UV;
    vec4 env = texture(u_Pass1,uv);
    vec4 c = texture(u_Pass0,uv);
    // A cleared texture is unambiguous even after a scene change or resize.
    if (dot(c,vec4(1)) == 0.) {
        vec2 p = gl_FragCoord.xy;
        float seed = smoothstep(.50,.65,fun_noise2(p/12.)+.14*fun_noise2(p/3.));
        float spores = smoothstep(.55,.75,fun_noise2(p/5.2+77.));
        FragColor = water + vec4(-.65,.53,-.61,.48)*vec4(seed,seed,spores,spores);
        return;
    }
    // Nine-point isotropic Laplacian. RG hosts larger folds and BA the
    // smaller polyps living in the hollows. Both solve Gray-Scott kinetics.
    vec4 axial = textureOffset(u_Pass0,uv,ivec2(-1,0))+textureOffset(u_Pass0,uv,ivec2(1,0))
               + textureOffset(u_Pass0,uv,ivec2(0,-1))+textureOffset(u_Pass0,uv,ivec2(0,1));
    vec4 corners = textureOffset(u_Pass0,uv,ivec2(1,1))+textureOffset(u_Pass0,uv,ivec2(-1,1))
                 + textureOffset(u_Pass0,uv,ivec2(1,-1))+textureOffset(u_Pass0,uv,ivec2(-1,-1));
    vec4 lap = .20*axial+.05*corners-c;
    vec2 rate = c.xz*c.yw*c.yw;
    vec2 feed = vec2(env.x,.033+.005*env.w);
    vec2 kill = vec2(env.y,.0641+.0024*(1.-env.w));
    vec4 rhs = vec4(.98,.49,.34,.163)*lap;
    rhs.xz += feed*(1.-c.xz)-rate;
    rhs.yw += rate-(feed+kill)*c.yw;
    c += rhs*min(u_Delta*41.,.91);
    c = mix(c,vec4(.45,.36,.47,.38),env.z*.044);
    FragColor = clamp(c,0.,1.);
}
