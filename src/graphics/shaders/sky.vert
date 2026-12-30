#version 450
// Fullscreen sky triangle (positions generated from vertex index).
layout(binding = 0) uniform FrameUniforms {
    mat4 view_projection;
    vec4 fog_colour;
    vec2 fog_near_far;
    float time_of_day;
    float pad0;
    float pad1;
    float pad2;
} uniforms;
layout(location = 0) out vec2 frag_uv;
void main() {
    float x = float((gl_VertexIndex << 1) & 2);
    float y = float(gl_VertexIndex & 2);
    frag_uv = vec2(x, y);
    gl_Position = vec4(x * 2.0 - 1.0, y * 2.0 - 1.0, 1.0, 1.0);
}
