#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 u_Size;
    float u_Radius;
};

layout(binding = 1) uniform sampler2D source;

float sdRoundedBox(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + r;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

void main() {
    vec2 halfSize = max(vec2(1.0), u_Size * 0.5);
    vec2 rel = (qt_TexCoord0 - 0.5) * u_Size;
    float r = clamp(u_Radius, 0.0, min(halfSize.x, halfSize.y));
    float d = sdRoundedBox(rel, halfSize, r);
    float aa = max(fwidth(d), 0.75);
    float mask = clamp(0.5 - d / aa, 0.0, 1.0);
    vec4 src = texture(source, qt_TexCoord0);
    fragColor = src * (mask * qt_Opacity);
}
