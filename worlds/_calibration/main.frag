/* Minimal technical calibration test shader (not user-facing). */
void main() {
    vec2 uv = v_UV;
    vec2 p = (gl_FragCoord.xy - 0.5 * u_Resolution) / u_Resolution.y;
    float r = length(p);
    float ring = exp(-pow((r - 0.28) * 18.0, 2.0));
    float wave = 0.5 + 0.5 * sin(p.x * 4.0 + u_Time * 0.7 + fun_fbm(p * 3.0 + u_Time * 0.1) * 3.0);
    vec3 base = mix(vec3(0.015, 0.022, 0.045), vec3(0.06, 0.10, 0.18), uv.y);
    vec3 glow = mix(vec3(1.8, 0.85, 0.35), vec3(0.35, 1.15, 1.9), wave) * ring * 1.4;
    FragColor = vec4(base + glow, 1.0);
}
