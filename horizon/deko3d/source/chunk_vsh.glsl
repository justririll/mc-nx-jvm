#version 460

layout (location = 0) in vec3 inPos;
layout (location = 1) in vec2 inUV;
layout (location = 2) in float inShade;

layout (location = 0) out vec2 vUV;
layout (location = 1) out float vShade;

layout (std140, binding = 0) uniform Transform
{
    mat4 mvp;
} u;

void main()
{
    gl_Position = u.mvp * vec4(inPos, 1.0);
    vUV = inUV;
    vShade = inShade;
}
