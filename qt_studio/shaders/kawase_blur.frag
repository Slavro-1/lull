#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 u_TexelSize;
    float u_Radius;
};

layout(binding = 1) uniform sampler2D u_Source;

void main() {
    vec2 uv = qt_TexCoord0;
    vec2 d = u_TexelSize * u_Radius;

    vec4 sum = texture(u_Source, uv) * 4.0;
    sum += texture(u_Source, uv + vec2(-d.x, -d.y));
    sum += texture(u_Source, uv + vec2( d.x, -d.y));
    sum += texture(u_Source, uv + vec2(-d.x,  d.y));
    sum += texture(u_Source, uv + vec2( d.x,  d.y));
    sum += texture(u_Source, uv + vec2( 0.0, -d.y * 1.6)) * 0.5;
    sum += texture(u_Source, uv + vec2( 0.0,  d.y * 1.6)) * 0.5;
    sum += texture(u_Source, uv + vec2(-d.x * 1.6, 0.0)) * 0.5;
    sum += texture(u_Source, uv + vec2( d.x * 1.6, 0.0)) * 0.5;

    fragColor = (sum / 10.0) * qt_Opacity;
}
