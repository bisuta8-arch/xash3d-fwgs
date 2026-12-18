#version 460 core

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec2 inTexCoord;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProjection;

out WATER_VS_OUT
{
    vec3 worldPosition;
    vec2 texCoord;
} vsOut;

void main()
{
    vec4 worldPosition = uModel * vec4(inPosition, 1.0);
    vsOut.worldPosition = worldPosition.xyz;
    vsOut.texCoord = inTexCoord;
    gl_Position = uProjection * uView * worldPosition;
}
