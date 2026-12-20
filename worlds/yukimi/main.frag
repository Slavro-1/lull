// Two registered woodblocks with a moving veil of valley fog between them.
// All coordinates below are in the print's 1920 x 1080 top-down design space.
float flurry(vec2 p, float cell, float speed, float radius, float blur, float seed) {
    float t = u_Time;
    vec2 q = (p - vec2(.16, 1.) * speed * t) / cell + seed;
    q.x += .44 * sin(.29 * t + .0026 * p.y + seed);
    float lane = fun_hash12(vec2(floor(q.x), seed));
    q.y += 43. * lane - t * speed * (.32 * lane - .16) / cell;
    vec2 id = floor(q);
    vec2 h = fun_hash22(id);
    float roll = t * (.6 + .45 * h.y) + 39. * h.x;
    vec2 d = fract(q) - .5 - .55 * (h - .5)
           - vec2(.114 * sin(roll), .06 * cos(roll));
    float r = radius * (.54 + .6 * lane + .22 * cos(roll));
    float aa = max(blur, .48 * fwidth(p.y));
    float coverage = 1. - smoothstep(r - aa, r + aa, length(d) * cell);
    float density = smoothstep(h.y, h.y + .13, 1.13 * u_Param0.x);
    return coverage * density * (.58 + .42 * h.x);
}

void main() {
    vec2 size = vec2(1920., 1080.);
    vec2 p = (v_UV - .5) * u_Resolution * vec2(1., -1.)
           * min(1920. / u_Resolution.x, 1080. / u_Resolution.y);
    vec2 drift = vec2(sin(.043 * u_Time), cos(.033 * u_Time)) + 1.9 * u_Parallax;
    vec2 uv = .5 + .981 * p / size;
    uv.x += .18 * max(0., 1.-1.3*u_Resolution.x/u_Resolution.y);
    vec2 valley = uv + 1.35 * drift / size;
    vec2 near = uv + vec2(5.4, 3.4) * drift / size;
    vec3 sky = texture(u_PlateAlbedo, valley).rgb;
    vec4 print = texture(u_PlateNormal, near);
    float z = texture(u_PlateDepth, valley).r;
    float frontZ = texture(u_PlateDepth, near).g;
    vec3 glow = sqrt(texture(u_PlateEmissive, near).rgb);
    vec2 paper = valley * size;
    float sun = length(paper - vec2(754., 312.));
    sky += vec3(.32,.056,.009) * exp(-sun * sun / 40800.);

    vec2 wind = vec2(.042 * u_Time, 0.);
    vec2 q = paper * vec2(.0025,.012);
    float bank = fun_fbm(q - wind + .42 * fun_noise2(q * .62));
    float wisp = fun_fbm(q * vec2(1.85, 3.) - wind * 2.52);
    float mist = smoothstep(.13, .39, z) * smoothstep(.24,.81, .68*bank + .32*wisp);
    sky = mix(sky, vec3(.82,.85,.78), mist * u_Param0.y * .94);

    float distant = .6 * flurry(p, 34., 13., .99, .79, 14.)
                  + .54 * flurry(p, 47., 21., 1.38, .97, 33.);
    sky = mix(sky, vec3(1.23,1.28,1.34), distant * (.46 + z));
    float flame = u_Param0.z * (1. + .09*sin(.8*u_Time) + .04*sin(2.3*u_Time)
                + .17 * clamp(u_AudioActive * u_AudioGain * u_Energy, 0., 1.));
    print.rgb *= mix(vec3(.77,.89,1.), vec3(.99,.97,.94), 1. - frontZ);
    print.rgb += vec3(1.75,.54,.065) * glow.x * flame;
    vec3 col = mix(sky, print.rgb, print.a);
    col += vec3(1.25,.39,.05) * flame * (.55 * glow.y + .81 * glow.z);

    float snow = .68 * flurry(p, 68., 34., 1.74, 1., 61.)
               + .60 * flurry(p, 97., 47., 2.46, 1.65, 90.)
               + .31 * flurry(p, 154., 72., 3.89, 4.4, 73.)
               + .14 * flurry(p, 215., 101., 6.3, 8., 29.);
    col = mix(col, vec3(1.13,1.18,1.2), min(1., snow));
    float fiber = fun_noise2(p * vec2(.19,.62)) - .5;
    col = pow(max(col, vec3(0.)), vec3(1.18));
    col *= .79 + .067 * fiber + .07 * (fun_noise2(.056*p) - .5);
    FragColor = vec4(col, 1.);
}
