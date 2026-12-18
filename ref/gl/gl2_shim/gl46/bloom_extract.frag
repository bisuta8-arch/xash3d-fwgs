#version 460 core

layout(location = 0) out vec4 outColor;
in vec2 vTexCoord;

layout(binding = 0) uniform sampler2D uSceneHDR;
uniform float uThreshold;
uniform float uSoftKnee;

void main()
{
    vec3 color = max(texture(uSceneHDR, vTexCoord).rgb, vec3(0.0));
    float brightness = max(max(color.r, color.g), color.b);
    float knee = max(uThreshold * clamp(uSoftKnee, 0.0, 1.0), 1e-4);
    float soft = clamp(brightness - uThreshold + knee, 0.0, 2.0 * knee);
    soft = soft * soft / (4.0 * knee);
    float contribution = max(brightness - uThreshold, soft) /
                         max(brightness, 1e-4);
    outColor = vec4(color * contribution, 1.0);
}
