// Orthographic tabletop, x across the bowl, z away from the lens.
// The three wave vectors sum to zero, so their maxima form a triangular
// lattice. Slowly shear the lattice as the field maxima exchange strength.
float sq(float x) { return x*x; }
mat2 rot(float a) { return mat2(cos(a),sin(a),-sin(a),cos(a)); }

void main() {
    vec2 p = (v_UV-.5)*4.2;
    float r = length(p);
    float t = u_Time;
    float pulse = clamp(u_Energy*u_AudioGain*u_AudioActive,0.,1.);
    float flux = .63+.60*u_Param0.x+.05*pulse;
    vec2 a = vec2(.27*sin(.117*t), .23*cos(.101*t));
    vec2 b = vec2(-.88+.19*sin(.078*t), .38*sin(.126*t+.63));
    vec2 c = vec2(.97+.17*cos(.135*t), -.39*cos(.098*t-.7));
    float da = length(p-a), db = length(p-b), dc = length(p-c);
    float field = exp(-1.88*da*da)*(.96+.19*sin(.225*t))
                + exp(-3.12*db*db)*(.66+.26*cos(.183*t))
                + exp(-3.4*dc*dc)*(.69+.22*sin(.159*t-.7));
    vec2 latticePos = p;
    if (u_TouchEnergy > .001) {
        // Project the shoulders of the undisturbed crowns into the camera
        // used by main.frag. Keep the pole round in the plane of the oil.
        float baseSlope = (u_BuiltinClock > .5) ? .82 : .377;
        float slope = baseSlope + .019*sin(.074*t) + .033*u_Parallax.y;
        float scale = (u_BuiltinClock > .5)
            ? max(3.68/u_Resolution.y, 5.50/u_Resolution.x)
            : max(3.04/u_Resolution.y, 5.12/u_Resolution.x);
        float yOff = (u_BuiltinClock > .5) ? .06 : .272;
        vec2 pole = (u_TouchUV-.5)*u_Resolution*scale;
        pole.y = (pole.y*sqrt(1.+slope*slope)+yOff-.48*field*flux)/slope;
        vec2 offset = p-pole;
        float induction = u_TouchEnergy*exp(-4.8*dot(offset,offset));
        field += .29*induction;
        // Inverse displacement pulls lattice peaks towards the pole.
        latticePos += .17*induction*offset;
    }
    field *= (1.-smoothstep(1.38,1.87,r))*flux;
    if (u_BuiltinClock > .5) {
        // Calm central magnetic basin so sculpted ferrofluid hands read in mirror-black negative space
        field *= mix(0.08, 0.72, smoothstep(1.52, 1.92, r));
    }

    vec2 q = rot(.28+.023*t+.10*u_Parallax.x)*latticePos;
    q += .056*sin(q.yx*2.4+vec2(.16,-.118)*t)
       + .055*vec2(cos(t*.19),sin(t*.103));
    vec2 phase = q*16.95;
    float lattice = (cos(phase.x)+2.*cos(.5*phase.x)*cos(.8660254*phase.y))/3.;
    // Rounded tips above deeply scooped saddles, with broad shoulders
    // at weak poles. The square root controls the radius of the apex.
    float rho = sqrt(max(0.,(1.-lattice)*.666667)+.052);
    float cone = pow(max(0.,1.205-rho),1.72);
    float strength = field*smoothstep(.065,.39,field);
    float h = .31*field + (.88+.105*cos(q.y*4.+t*.24))*strength*cone;

    // Outgoing dispersive wave trains, attenuated on the steep parts
    // and phase-reversed where the return wave meets the contact line.
    float ripple = .0039*sin(32.*da-2.94*t+.5*sin(9.*da-.93*t))
                 + .0015*sin(39.*db-3.78*t+1.2)
                 + .0012*sin(43.*dc-4.26*t)
                 + .0014*sin(36.*r+3.25*t);
    float wall = max(0.,2.02-r);
    h *= inversesqrt(1.+sq(h/1.91));
    h += .46*ripple*exp(-4.3*field)*smoothstep(0.,.12,wall);
    h += .035*exp(-wall*22.);

    // Built-in Sculpted Liquid-Metal Magnetic Ridge Clock (stateless height field before packing)
    if (u_BuiltinClock > .5 && r < 1.96) {
        float pres = mix(1.0, 0.72, u_ClockSubtle);
        float hrP = fract((mod(u_Clock.x, 12.0) + u_Clock.y / 60.0) / 12.0);
        float mnP = fract((u_Clock.y + u_Clock.z / 60.0) / 60.0);

        // 12 perimeter ferrofluid crown spikes around r = 1.66
        float aUp = atan(p.x, p.y);
        float stepA = 6.2831853 / 12.0;
        float k = round(aUp / stepA);
        float aK = k * stepA;
        bool isCard = mod(abs(k), 3.0) < 0.5;
        vec2 spPos = vec2(sin(aK), cos(aK)) * 1.66;
        float dSp = length(p - spPos);
        float spR = isCard ? 0.16 : 0.115;
        float spH = (isCard ? 0.34 : 0.22) * pow(max(0.0, 1.0 - dSp / spR), 1.65);

        // Tapered liquid-metal ridge hands with crisp curved crest profiles
        float dHr = fun_clock_hand(p, hrP, 1.02, 0.22, 0.135, 0.058);
        float hrH = 0.36 * pow(smoothstep(0.075, -0.055, dHr), 1.25);

        float dMn = fun_clock_hand(p, mnP, 1.46, 0.28, 0.092, 0.038);
        float mnH = 0.30 * pow(smoothstep(0.065, -0.045, dMn), 1.25);

        // Central magnetic dome hub + subtle concentric surface-tension shimmer
        float hubH = 0.42 * pow(max(0.0, 1.0 - r / 0.22), 1.5);
        float ridgeH = max(max(hrH, mnH), max(spH, hubH));
        float tension = 0.014 * sin(r * 18.0 - t * 2.1) * smoothstep(0.05, 0.25, ridgeH);
        h = max(h, (ridgeH + tension) * pres);
    }

    // Carry the rounding residual through the half-float render target.
    // Differencing half precision alone leaves stipple in the softboxes.
    float hi = unpackHalf2x16(packHalf2x16(vec2(h,0.))).x;
    FragColor = vec4(hi, (h-hi)*4096., 0., 1.);
}
