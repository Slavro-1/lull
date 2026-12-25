#version 450

layout(location = 0) out vec2 v_UV;

void main() {
    /* Oversized triangle with Y flipped in NDC for Y-down clip/framebuffer alignment. */
    vec2 pos = vec2((gl_VertexIndex == 1) ? 3.0 : -1.0,
                    (gl_VertexIndex == 2) ? 3.0 : -1.0);
    v_UV = pos * 0.5 + 0.5;
    gl_Position = vec4(pos.x, -pos.y, 0.0, 1.0);
}
