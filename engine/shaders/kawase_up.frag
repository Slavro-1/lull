#version 460 core
in vec2 v_UV;
out vec4 FragColor;

layout(binding = 0) uniform sampler2D u_Src;
uniform vec2  u_HalfPixel;
uniform float u_Offset;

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
