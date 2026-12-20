// A small phase-locked sweep. Keep whole and fractional seconds separate
// because the feedback texture is half precision. The clock ticks in integers.
void main() {
    vec4 last = texelFetch(u_Pass0, ivec2(0), 0);
    float s = u_Clock.z;
    float dt = u_Delta / max(.001, u_Speed);
    float phase = last.y + dt;
    float whole = last.x;
    float error = last.w - 2.;
    if (last.w < .5 || u_Frame < .5) {
        whole = s;
        phase = 0.;
        error = 0.;
    } else if (s != last.z) {
        float err = mod(whole + phase - s + 30., 60.) - 30.;
        whole = s;
        error = abs(err) > 1.1 ? 0. : err;
        phase = error;
    }
    // Approach the tick gradually, never snapping backward at rollover.
    float correction = error * min(.95, .85*dt);
    phase -= correction;
    whole = mod(whole + floor(phase), 60.);
    FragColor = vec4(whole, fract(phase), s, 2. + error - correction);
}
