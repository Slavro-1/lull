// Integrate packed height and a broader footprint for contact shadows.
void main() {
    vec2 inv = 1.0/u_Resolution;
    vec2 mass = vec2(0);
    for (int y=-1; y<=1; ++y)
        for (int x=-1; x<=1; ++x) {
            vec2 d = vec2(x,y)*inv;
            mass += vec2(texture(u_Pass0,v_UV+d*1.5).r, texture(u_Pass0,v_UV+d*3.5).r);
        }
    FragColor = vec4(mass/9.,0,1);
}
