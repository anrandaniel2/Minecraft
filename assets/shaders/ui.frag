#version 450 core
layout(set = 0, binding = 1) uniform sampler2D fontSampler;

layout(location = 0) in vec2 vUV;
layout(location = 1) in vec4 vColor;

layout(location = 0) out vec4 outColor;

void main() {
    float a = texture(fontSampler, vUV).a;
    if (a * vColor.a < 0.01) discard;
    outColor = vec4(vColor.rgb, a * vColor.a);
}
