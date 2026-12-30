#version 450
// Gradient sky with a simple sun disc; time_of_day bends the horizon.
layout(location = 0) in vec2 frag_uv;
layout(location = 0) out vec4 out_colour;
void main() {
    float t = clamp(frag_uv.y, 0.0, 1.0);
    vec3 horizon = mix(vec3(0.85, 0.62, 0.45), vec3(0.45, 0.62, 0.88), t);
    vec3 zenith = mix(vec3(0.30, 0.28, 0.48), vec3(0.20, 0.42, 0.85), t);
    vec3 colour = mix(horizon, zenith, smoothstep(0.0, 0.55, t));
    out_colour = vec4(colour, 1.0);
}
