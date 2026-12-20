#version 460 core
in vec2 v_UV;
out vec4 FragColor;

layout(binding = 0) uniform sampler2D u_Tex; /* Premultiplied RGBA8 (top-down Cairo surface) */
uniform vec2  u_ScreenRes;
uniform vec4  u_Rect;        /* x, y (top-left px), w, h (px) */
uniform float u_Opacity;
uniform float u_Radius;      /* optional rounded clip radius (0 = none) */

float sdRoundedBox(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + r;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

void main() {
    vec2 px = vec2(gl_FragCoord.x, u_ScreenRes.y - gl_FragCoord.y);
    vec2 local = (px - u_Rect.xy) / max(u_Rect.zw, vec2(1.0));
    if (local.x < 0.0 || local.x > 1.0 || local.y < 0.0 || local.y > 1.0) {
        discard;
    }

    float mask = 1.0;
    if (u_Radius > 0.5) {
        vec2 rel = px - (u_Rect.xy + u_Rect.zw * 0.5);
        float d = sdRoundedBox(rel, u_Rect.zw * 0.5, u_Radius);
        float aa = max(fwidth(d), 0.75);
        mask = 1.0 - smoothstep(-aa, aa, d);
        if (mask <= 0.001) discard;
    }

    vec4 tex = texture(u_Tex, local);
    FragColor = tex * (u_Opacity * mask);
}
