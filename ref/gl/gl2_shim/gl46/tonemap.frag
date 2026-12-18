#version 460 core

layout(location = 0) out vec4 outColor;
in vec2 vTexCoord;

layout(binding = 0) uniform sampler2D uSceneHDR;
layout(binding = 1) uniform sampler2D uBloom;
uniform float uExposure;
uniform float uBloomStrength;
uniform float uGamma;

vec3 acesFitted(vec3 x)
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) /
                 (x * (c * x + d) + e), 0.0, 1.0);
}

void main()
{
    vec3 hdr = max(texture(uSceneHDR, vTexCoord).rgb, vec3(0.0));
    vec3 bloom = max(texture(uBloom, vTexCoord).rgb, vec3(0.0));
    vec3 exposed = (hdr + bloom * max(uBloomStrength, 0.0)) *
                   max(uExposure, 0.0);
    vec3 mapped = acesFitted(exposed);

    // Set gamma to 2.2 for a conventional gamma-encoded target, or 1.0
    // when the target framebuffer performs sRGB conversion.
    float safeGamma = max(uGamma, 0.1);
    vec3 displayColor = pow(mapped, vec3(1.0 / safeGamma));
    outColor = vec4(displayColor, 1.0);
}
