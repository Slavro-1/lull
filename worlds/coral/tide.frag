// Compute the slowly shifting chemical environment once per eight substeps.
void main() {
    vec2 p = (v_UV-.5)*u_Resolution/u_Resolution.y;
    float t = u_Time*.115;
    float tide = fun_fbm(p*2.9 + vec2(.24*t,.32*sin(t)));
    float band = p.y-.23*sin(5.*p.x+.67*t)-.115*cos(7.*p.y-1.1*t);
    float habitat = smoothstep(.14,.485,tide-.47*abs(band)+.03);
    float feed = .035+.018*fun_noise2(p*3.9-vec2(.34*t,.12*t));
    float kill = .0602+.0016*sin(8.*p.x+4.*p.y+t)+.008*(1.-habitat);

    // Staggered short pulses in jittered cells replenish clear water.
    vec2 grid = gl_FragCoord.xy/37.;
    vec2 cell = floor(grid);
    float phase = u_Time*.063 + fun_hash12(cell);
    vec2 seed = .17+.66*fun_hash22(cell+floor(phase)*11.34);
    float d = length(fract(grid)-seed);
    float spawn = (1.-smoothstep(.07,.14,d))*(1.-smoothstep(.004,.013,fract(phase)));
    if (u_TouchEnergy > .001) {
        // Feed existing folds and let the current carry spores into gaps.
        vec2 offset = (v_UV-u_TouchUV)*u_Resolution/u_Resolution.y;
        float nutrient = u_TouchEnergy*exp(-48.*dot(offset,offset));
        feed += .004*nutrient;
        kill -= .003*nutrient;
        spawn = max(spawn,.48*nutrient*(1.-smoothstep(.045,.125,d)));
    }
    FragColor = vec4(feed,kill,spawn,habitat);
}
