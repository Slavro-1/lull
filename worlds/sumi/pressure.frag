// Backward divergence and forward gradient compose to the same five-point
// Laplacian used by the warm-started Jacobi pressure solve.
void main() {
    vec2 dx = vec2(1./u_Resolution.x,0.), dy = vec2(0.,1./u_Resolution.y);
    vec2 p = v_UV;
    vec2 v = texture(u_Pass0,p).xy;
    float divergence = v.x-texture(u_Pass0,p-dx).x+v.y-texture(u_Pass0,p-dy).y;
    float sum = texture(u_Pass1,p+dx).r + texture(u_Pass1,p-dx).r
              + texture(u_Pass1,p+dy).r + texture(u_Pass1,p-dy).r;
    FragColor = vec4((sum-divergence)*.25,0,0,1);
}
