#version 450
// Terrain fragment shader. Samples the tile from the terrain atlas
// (tile-rect table is baked into mesh UVs by the upload layer; the tile
// id rides along for future per-tile effects), applies day/night light
// curves to sky/block nibbles, and blends linear fog.
layout(binding = 1) uniform sampler2D atlas_texture;

layout(set = 0, binding = 0) uniform FrameUniforms {
    mat4 view_projection;
    vec4 fog_colour;
    vec2 fog_near_far;
    float time_of_day;
    float pad0;
    float pad1;
    float pad2;
} uniforms;

layout(location = 0) in vec2 frag_uv;
layout(location = 1) in vec4 frag_colour;
layout(location = 2) in vec2 frag_light;
layout(location = 3) in float frag_distance;
layout(location = 4) in uint frag_tile;

layout(location = 0) out vec4 out_colour;

float light_curve(float level) {
    // Smoothstepped 0..15 light to brightness (avoids banding).
    float x = clamp(level, 0.0, 1.0);
    return mix(0.055, 1.0, x * x * (3.0 - 2.0 * x));
}

void main() {
    vec4 texel = texture(atlas_texture, frag_uv);
    vec4 colour = texel * frag_colour;
    if (colour.a < 0.01 && texel.a > 0.0) discard;

    float daylight = clamp(uniforms.time_of_day, 0.05, 1.0);
    float sky = light_curve(frag_light.x) * daylight;
    float block = light_curve(frag_light.y);
    float light = max(sky, block);
    colour.rgb *= light;

    float fog_factor = smoothstep(uniforms.fog_near_far.x, uniforms.fog_near_far.y,
                                  frag_distance);
    colour.rgb = mix(colour.rgb, uniforms.fog_colour.rgb, fog_factor);
    out_colour = colour;
}
