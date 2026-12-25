#version 450

layout(location = 0) in vec2 v_UV;
layout(location = 0) out vec4 FragColor;

layout(std140, binding = 0) uniform KawaseParams {
    vec2  u_HalfPixel;
    float u_Offset;
    float u_Threshold;
};

layout(binding = 1) uniform sampler2D u_Src;

vec3 prefilter(vec3 c) {
    if (u_Threshold <= 0.0) return c;
    float br = max(c.r, max(c.g, c.b));
    float knee = u_Threshold * 0.45 + 1e-4;
    float soft = clamp(br - u_Threshold + knee, 0.0, 2.0 * knee);
    soft = (soft * soft) / (4.0 * knee + 1e-5);
    float contrib = max(soft, br - u_Threshold) / max(br, 1e-4);
    return min(c * contrib, vec3(12.0));
}

void main() {
    vec2 hp = u_HalfPixel * u_Offset;
    vec3 sum = prefilter(texture(u_Src, v_UV).rgb) * 4.0;
    sum += prefilter(texture(u_Src, v_UV - hp).rgb);
    sum += prefilter(texture(u_Src, v_UV + hp).rgb);
    sum += prefilter(texture(u_Src, v_UV + vec2(hp.x, -hp.y)).rgb);
    sum += prefilter(texture(u_Src, v_UV - vec2(hp.x, -hp.y)).rgb);
    FragColor = vec4(sum / 8.0, 1.0);
}
