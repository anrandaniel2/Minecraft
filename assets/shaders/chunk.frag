#version 450 core
layout(set = 0, binding = 1) uniform sampler2D atlasSampler;

layout(location = 0) in vec2 vUV;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec3 vLight;
layout(location = 3) in float vDistance;

layout(location = 0) out vec4 outColor;

layout(std140, binding = 0) uniform CameraUBO {
    mat4 viewProj;
    vec4 cameraPos;
    vec4 fogColor;
    vec4 fogParams;
};

void main() {
    vec4 tex = texture(atlasSampler, vUV);
    if (tex.a < 0.5) discard;
    float ambient = max(vLight.r, vLight.g * 1.15);
    vec3 lit = tex.rgb * clamp(ambient, 0.12, 1.0);
    // Subtle block-light warm tint
    lit += tex.rgb * vec3(0.28, 0.22, 0.12) * vLight.g;
    float fog = clamp((vDistance - fogParams.x) / max(1.0, fogParams.y - fogParams.x), 0.0, 1.0);
    fog = fog * fog;
    outColor = vec4(mix(lit, fogColor.rgb, fog), tex.a);
}
