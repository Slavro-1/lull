// Velocity is measured in cells per 60 Hz step. The previous projected
// field lives in slot 2 with its signed vorticity in the third channel.
vec2 perp(vec2 v) { return vec2(-v.y,v.x); }
vec2 swirl(vec2 v, float radius) {
    vec2 q = v/radius;
    return perp(q)*exp(-dot(q,q)*.5);
}

// Curl of a scalar potential with cubic interpolation.
vec2 eddies(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f*f*(3.-2.*f);
    vec4 h = vec4(fun_hash12(i),fun_hash12(i+vec2(1,0)),fun_hash12(i+vec2(0,1)),fun_hash12(i+1.));
    vec2 grad = mix(h.yz-h.xx,h.ww-h.zy,u.yx);
    return perp(6.*f*(1.-f)*grad);
}

void main() {
    vec2 uv = v_UV;
    vec2 p = (uv-.5)*u_Resolution/u_Resolution.y;
    float t = u_Time;
    float dt = clamp(u_Delta*60.,0.,1.7);
    vec2 dx = vec2(1./u_Resolution.x,0), dy = vec2(0,1./u_Resolution.y);
    vec4 v = texture(u_Pass2,uv);
    vec2 halfStep = uv-.5*dt*v.xy/u_Resolution;
    vec2 back = uv-dt*texture(u_Pass2,halfStep).xy/u_Resolution;
    vec3 l = texture(u_Pass2,back-dx).xyz, r = texture(u_Pass2,back+dx).xyz;
    vec3 b = texture(u_Pass2,back-dy).xyz, a = texture(u_Pass2,back+dy).xyz;
    vec3 advected = mix(texture(u_Pass2,back).xyz,.25*(l+r+b+a),.086*dt);
    vec2 grad = abs(vec2(r.z,a.z))-abs(vec2(l.z,b.z));
    vec2 confinement = -perp(grad)*advected.z / (length(grad)+.002);

    vec2 current = 1.31*swirl(p-vec2(-.39+.12*sin(t*.19),.03+.11*cos(.25*t)),.187)
                 - 1.44*swirl(p-vec2(.26+.16*cos(.14*t),.06+.13*sin(.33*t)),.158)
                 + .74*swirl(p-vec2(.06*sin(.31*t),-.12),.074);
    current += .52*eddies(p*5.7+vec2(.087*t,-.079*t))
             + .39*eddies(p*12.1+vec2(-.13*t,.073*t))
             + .21*eddies(p*25.3+vec2(.12*t,.15*t));
    float bass = min(1.,u_Bass*u_AudioActive*u_AudioGain);
    current += (.37+1.15*bass)*swirl((uv-u_MouseUV)*u_Resolution/u_Resolution.y,.091);
    if (u_TouchEnergy > .001) {
        // Broaden the brush curl as the impulse diffuses into the wash.
        vec2 offset = (uv-u_TouchUV)*u_Resolution/u_Resolution.y;
        current += 2.15*u_TouchEnergy*swirl(offset,.057+.16*u_Touch.z);
    }
    vec2 velocity = mix(advected.xy,current,v.w==0. ? 1. : .030*dt);
    velocity += .151*dt*confinement;
    vec2 edge = min(uv,1.-uv)*u_Resolution;
    velocity *= smoothstep(vec2(.5),vec2(8.),edge);
    velocity /= max(1.,length(velocity)/1.72);
    FragColor = vec4(velocity,1.,1.);
}
