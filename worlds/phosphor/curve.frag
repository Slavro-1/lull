// Phosphor — Conservative per-tile curve distance lower-bound precompute.
// Renders into u_Pass0 (RGBA16F, scale = 0.03125 -> ~32x32 px tiles).
// Each channel stores a guaranteed conservative lower bound on the distance
// from ANY pixel in the tile to one quarter (40 segments) of the 160-segment
// 3D Lissajous curve: R=[0..39], G=[40..79], B=[80..119], A=[120..159].
// Pure GLSL 330.

const float PI  = 3.14159265359;
const float TAU = 6.28318530718;

vec2 ph_tilePhosP(vec2 uv, float aspect) {
    vec2 p = (uv - 0.5) * vec2(aspect, 1.0);
    vec2 ndc = uv * 2.0 - 1.0;
    float r2Norm = dot(ndc * vec2(0.88, 1.0), ndc * vec2(0.88, 1.0));
    float barrel = 1.0 + 0.072 * r2Norm;
    vec2 glassP = p * barrel;
    vec3 glassN = normalize(vec3(ndc.x * 0.31, ndc.y * 0.24, 1.0));
    return glassP + glassN.xy * 0.018 + u_Parallax * vec2(0.016, 0.012);
}

void main() {
    // When magnetic touch deflection is active, return 0.0 so all quarters stay enabled.
    if (u_TouchEnergy > 0.002) {
        FragColor = vec4(0.0);
        return;
    }

    float t = u_Time;
    float aspect = u_Resolution.x / max(u_Resolution.y, 1.0);
    vec2 invSize = 1.0 / max(vec2(textureSize(u_Pass0, 0)), vec2(1.0));
    vec2 tilePx = floor(gl_FragCoord.xy);

    vec2 pc = ph_tilePhosP((tilePx + 0.5) * invSize, aspect);
    float r00 = length(ph_tilePhosP(tilePx * invSize, aspect) - pc);
    float r10 = length(ph_tilePhosP((tilePx + vec2(1.0, 0.0)) * invSize, aspect) - pc);
    float r01 = length(ph_tilePhosP((tilePx + vec2(0.0, 1.0)) * invSize, aspect) - pc);
    float r11 = length(ph_tilePhosP((tilePx + vec2(1.0, 1.0)) * invSize, aspect) - pc);
    // Extra 0.008 margin covers FP16 quantization, barrel concavity, and quadratic arc sag.
    float tileMargin = max(max(r00, r10), max(r01, r11)) + 0.008;

    float driftP = clamp(u_Param0.x, 0.0, 1.0);
    float persP  = clamp(u_Param0.z, 0.0, 1.0);
    float audioLive = clamp(u_AudioActive, 0.0, 1.0);
    float audioAmp  = audioLive * clamp((u_Bass * 0.55 + u_Mid * 0.35 + u_Treble * 0.15) * u_AudioGain, 0.0, 1.25);

    float fitScale = min(1.0, aspect / 1.48);
    vec2 traceCenter = vec2(0.065 * fitScale, -0.024);
    float traceRadius = 0.315 * fitScale;
    float spanRad = mix(2.1, 4.35, persP) * PI;
    float dTheta = spanRad * (1.0 / 160.0);

    float theta0 = t * (0.58 + 0.32 * driftP);
    float slow   = t * (0.068 + 0.048 * driftP);
    float mWave  = 0.5 - 0.5 * cos(t * 0.052);
    float morph  = smoothstep(0.14, 0.86, mWave) * (0.30 + 0.70 * driftP);
    float oneMm  = 1.0 - morph;

    float breathe = 0.93 + 0.06 * sin(t * 0.22) + audioAmp * 0.085;
    float yaw     = t * 0.082 + u_Parallax.x * 0.22;
    float pitch   = 0.26 * sin(t * 0.060 + 0.75) + u_Parallax.y * 0.15;
    float cy = cos(yaw),   sy = sin(yaw);
    float cp = cos(pitch), sp = sin(pitch);

    vec2 bA3x = vec2(sin(slow * 1.10),  cos(slow * 1.10)) * oneMm;
    vec2 bA2y = vec2(sin(0.48),         cos(0.48)) * oneMm;
    vec2 bA3z = vec2(cos(-slow * 0.72), -sin(-slow * 0.72)) * oneMm;

    vec2 bB4x = vec2(sin(slow * 0.86),  cos(slow * 0.86)) * (0.82 * morph);
    vec2 bB5x = vec2(sin(-slow * 0.90), cos(-slow * 0.90)) * (0.18 * morph)
              + vec2(sin(slow * 1.65),  cos(slow * 1.65)) * (0.075 * driftP);
    vec2 bB3y = vec2(sin(1.04),         cos(1.04)) * (0.84 * morph);
    vec2 bB2y = vec2(cos(slow * 1.25),  -sin(slow * 1.25)) * (0.16 * morph);
    vec2 bB4z = vec2(cos(0.38),         -sin(0.38)) * morph;
    vec2 bD5y = vec2(cos(-slow * 1.35), -sin(-slow * 1.35)) * (0.065 * driftP);

    vec2 qx2 = vec2(0.0);  vec2 qy2 = bA2y + bB2y;  vec2 qz2 = vec2(0.0);
    vec2 qx3 = bA3x;       vec2 qy3 = bB3y;         vec2 qz3 = bA3z;
    vec2 qx4 = bB4x;       vec2 qy4 = vec2(0.0);    vec2 qz4 = bB4z;
    vec2 qx5 = bB5x;       vec2 qy5 = bD5y;         vec2 qz5 = vec2(0.0);

    float projScale = traceRadius * 2.45 * breathe;
    float pxScale = 1.24 * projScale;
    float pyScale = 0.92 * projScale;

    vec2 rx2 = (cy * qx2 + sy * qz2) * pxScale;
    vec2 ry2 = (sp * sy * qx2 + cp * qy2 - sp * cy * qz2) * pyScale;
    vec2 rz2 = (-cp * sy * qx2 + sp * qy2 + cp * cy * qz2) * breathe;

    vec2 rx3 = (cy * qx3 + sy * qz3) * pxScale;
    vec2 ry3 = (sp * sy * qx3 + cp * qy3 - sp * cy * qz3) * pyScale;
    vec2 rz3 = (-cp * sy * qx3 + sp * qy3 + cp * cy * qz3) * breathe;

    vec2 rx4 = (cy * qx4 + sy * qz4) * pxScale;
    vec2 ry4 = (sp * sy * qx4 + cp * qy4 - sp * cy * qz4) * pyScale;
    vec2 rz4 = (-cp * sy * qx4 + sp * qy4 + cp * cy * qz4) * breathe;

    vec2 rx5 = (cy * qx5 + sy * qz5) * pxScale;
    vec2 ry5 = (sp * sy * qx5 + cp * qy5 - sp * cy * qz5) * pyScale;
    vec2 rz5 = (-cp * sy * qx5 + sp * qy5 + cp * cy * qz5) * breathe;

    vec2 z1 = vec2(cos(theta0), sin(theta0));
    vec2 z2 = vec2(z1.x * z1.x - z1.y * z1.y, 2.0 * z1.x * z1.y);
    vec2 z3 = vec2(z2.x * z1.x - z2.y * z1.y, z2.x * z1.y + z2.y * z1.x);
    vec2 z4 = vec2(z2.x * z2.x - z2.y * z2.y, 2.0 * z2.x * z2.y);
    vec2 z5 = vec2(z4.x * z1.x - z4.y * z1.y, z4.x * z1.y + z4.y * z1.x);

    vec2 w1 = vec2(cos(dTheta), -sin(dTheta));
    vec2 w2 = vec2(w1.x * w1.x - w1.y * w1.y, 2.0 * w1.x * w1.y);
    vec2 w3 = vec2(w2.x * w1.x - w2.y * w1.y, w2.x * w1.y + w2.y * w1.x);
    vec2 w4 = vec2(w2.x * w2.x - w2.y * w2.y, 2.0 * w2.x * w2.y);
    vec2 w5 = vec2(w4.x * w1.x - w4.y * w1.y, w4.x * w1.y + w4.y * w1.x);

    float hrz = dot(rz2, z2) + dot(rz3, z3) + dot(rz4, z4) + dot(rz5, z5);
    vec2 prevPt = traceCenter + vec2(
        dot(rx2, z2) + dot(rx3, z3) + dot(rx4, z4) + dot(rx5, z5),
        dot(ry2, z2) + dot(ry3, z3) + dot(ry4, z4) + dot(ry5, z5)
    ) / (2.75 - 0.38 * hrz);

    float qMin[4];
    for (int q = 0; q < 4; ++q) {
        float minD2 = 1e6;
        for (int j = 0; j < 40; ++j) {
            z2 = vec2(z2.x * w2.x - z2.y * w2.y, z2.x * w2.y + z2.y * w2.x);
            z3 = vec2(z3.x * w3.x - z3.y * w3.y, z3.x * w3.y + z3.y * w3.x);
            z4 = vec2(z4.x * w4.x - z4.y * w4.y, z4.x * w4.y + z4.y * w4.x);
            z5 = vec2(z5.x * w5.x - z5.y * w5.y, z5.x * w5.y + z5.y * w5.x);

            float nrz = dot(rz2, z2) + dot(rz3, z3) + dot(rz4, z4) + dot(rz5, z5);
            vec2 nextPt = traceCenter + vec2(
                dot(rx2, z2) + dot(rx3, z3) + dot(rx4, z4) + dot(rx5, z5),
                dot(ry2, z2) + dot(ry3, z3) + dot(ry4, z4) + dot(ry5, z5)
            ) / (2.75 - 0.38 * nrz);

            vec2 ab = nextPt - prevPt;
            float ab2 = dot(ab, ab);
            float u = clamp(dot(pc - prevPt, ab) / max(ab2, 1e-7), 0.0, 1.0);
            vec2 diff = pc - (prevPt + ab * u);
            minD2 = min(minD2, dot(diff, diff));
            prevPt = nextPt;
        }
        qMin[q] = max(0.0, sqrt(minD2) - tileMargin);
    }

    FragColor = vec4(qMin[0], qMin[1], qMin[2], qMin[3]);
}
