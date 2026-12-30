#version 450
// Terrain vertex shader. The mesher emits world-space positions, so the
// view-projection transform is the only matrix needed. Colour is packed
// ABGR in a uint attribute and unpacked here; light nibbles combine
// sky+block light in the fragment shader.
layout(location = 0) in vec3 in_position;
layout(location = 1) in vec2 in_uv;
layout(location = 2) in uvec4 in_colour;
layout(location = 3) in uint in_sky_light;
layout(location = 4) in uint in_block_light;
layout(location = 5) in uint in_tile;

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
layout(location = 1) out vec4 frag_colour;
layout(location = 2) out vec2 frag_light;
layout(location = 3) out float frag_distance;
layout(location = 4) out uint frag_tile;

void main() {
    vec4 world = vec4(in_position, 1.0);
    vec4 clip = uniforms.view_projection * world;
    gl_Position = clip;
    frag_uv = in_uv;
    frag_colour = vec4(float(in_colour.x) / 255.0,
                       float(in_colour.y) / 255.0,
                       float(in_colour.z) / 255.0,
                       float(in_colour.w) / 255.0);
    frag_light = vec2(float(in_sky_light) / 15.0, float(in_block_light) / 15.0);
    // Approximate view distance for fog from clip-space w (perspective).
    frag_distance = clip.w;
    frag_tile = in_tile;
}
