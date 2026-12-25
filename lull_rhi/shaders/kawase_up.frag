#version 450

layout(location = 0) in vec2 v_UV;
layout(location = 0) out vec4 FragColor;

layout(std140, binding = 0) uniform KawaseParams {
    vec2  u_HalfPixel;
    float u_Offset;
    float u_Threshold;
};

layout(binding = 1) uniform sampler2D u_Src;

void main() {
    vec2 hp = u_HalfPixel * u_Offset;
    vec3 sum = vec3(0.0);
    sum += texture(u_Src, v_UV + vec2(-hp.x * 2.0, 0.0)).rgb;
    sum += texture(u_Src, v_UV + vec2(-hp.x,  hp.y)).rgb * 2.0;
    sum += texture(u_Src, v_UV + vec2( 0.0,   hp.y * 2.0)).rgb;
    sum += texture(u_Src, v_UV + vec2( hp.x,  hp.y)).rgb * 2.0;
    sum += texture(u_Src, v_UV + vec2( hp.x * 2.0, 0.0)).rgb;
    sum += texture(u_Src, v_UV + vec2( hp.x, -hp.y)).rgb * 2.0;
    sum += texture(u_Src, v_UV + vec2( 0.0,  -hp.y * 2.0)).rgb;
    sum += texture(u_Src, v_UV + vec2(-hp.x, -hp.y)).rgb * 2.0;
    FragColor = vec4(sum / 12.0, 1.0);
}
