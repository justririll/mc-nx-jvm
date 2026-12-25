#version 460

layout (location = 0) in vec2 vUV;
layout (location = 1) in float vShade;

layout (binding = 0) uniform sampler2D tex0;
layout (location = 0) out vec4 outColor;

void main()
{
    vec4 c = texture(tex0, vUV);
    if (c.a < 0.5) discard; // alpha cutout (leaves)
    outColor = vec4(c.rgb * vShade, 1.0);
}
