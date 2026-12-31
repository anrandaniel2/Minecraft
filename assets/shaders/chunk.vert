#version 450 core
layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec4 inLight; // r=sky, g=block, b=ao, a=unused (normalized u8)

layout(std140, binding = 0) uniform CameraUBO {
    mat4 viewProj;
    vec4 cameraPos;
    vec4 fogColor;
    vec4 fogParams; // x=near, y=far, z=daylight, w=time
};

layout(location = 0) out vec2 vUV;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec3 vLight;
layout(location = 3) out float vDistance;

void main() {
    vec4 wp = vec4(inPos, 1.0);
    gl_Position = viewProj * wp;
    vUV = inUV;
    vNormal = inNormal;
    float sky = max(inLight.r, 0.14) * fogParams.z;
    float blockLight = inLight.g;
    vLight = vec3(sky, blockLight, inLight.b) * inLight.b;
    vDistance = distance(inPos, cameraPos.xyz);
}
