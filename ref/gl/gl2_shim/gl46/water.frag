#version 460 core

layout(location = 0) out vec4 outColor;

in WATER_VS_OUT
{
    vec3 worldPosition;
    vec2 texCoord;
} fsIn;

layout(binding = 0) uniform sampler2D uSceneColor;
layout(binding = 1) uniform sampler2D uSceneDepth;
layout(binding = 2) uniform sampler2D uWaterNormal;
layout(binding = 3) uniform samplerCube uEnvironmentMap;

uniform vec3 uCameraPosition;
uniform mat4 uView;
uniform vec2 uViewportSize;
uniform float uTime;
uniform float uNearPlane;
uniform float uFarPlane;
uniform float uWaveScale;
uniform float uWaveSpeed;
uniform float uRefractionStrength;
uniform float uWaterOpacity;
uniform vec3 uWaterColor;
uniform vec3 uAbsorptionColor;

const float PI = 3.14159265359;

float linearizeDepth(float depth)
{
    float z = depth * 2.0 - 1.0;
    return (2.0 * uNearPlane * uFarPlane) /
           max(uFarPlane + uNearPlane - z * (uFarPlane - uNearPlane), 1e-5);
}

void main()
{
    vec2 screenUV = gl_FragCoord.xy / max(uViewportSize, vec2(1.0));
    vec2 flowA = fsIn.texCoord * uWaveScale + vec2(uTime * uWaveSpeed, 0.0);
    vec2 flowB = fsIn.texCoord * (uWaveScale * 1.37) +
                 vec2(-uTime * uWaveSpeed * 0.73, uTime * uWaveSpeed * 0.41);

    vec3 nA = texture(uWaterNormal, flowA).xyz * 2.0 - 1.0;
    vec3 nB = texture(uWaterNormal, flowB).xyz * 2.0 - 1.0;
    vec3 tangentNormal = normalize(vec3(nA.xy + nB.xy, max(nA.z + nB.z, 0.1)));

    // Water mesh UVs define the normal-map flow; the world-space normal is
    // approximated from the combined tangent normal for a horizontal water plane.
    vec3 N = normalize(vec3(tangentNormal.x, max(tangentNormal.z, 0.2), tangentNormal.y));
    vec3 V = normalize(uCameraPosition - fsIn.worldPosition);

    float sceneDepth = linearizeDepth(texture(uSceneDepth, screenUV).r);
    float waterDepth = max(-(uView * vec4(fsIn.worldPosition, 1.0)).z, 0.0);
    float thickness = max(sceneDepth - waterDepth, 0.0);

    vec2 distortion = tangentNormal.xy * uRefractionStrength;
    vec2 refractedUV = clamp(screenUV + distortion, vec2(0.001), vec2(0.999));
    vec3 refracted = texture(uSceneColor, refractedUV).rgb;

    // Beer-Lambert-style absorption: distant underwater color shifts toward
    // the configured absorption tint.
    vec3 transmission = exp(-max(uAbsorptionColor, vec3(0.0)) * thickness);
    vec3 transmittedColor = mix(uWaterColor, refracted, transmission);

    float fresnel = 0.02 + 0.98 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    vec3 reflected = texture(uEnvironmentMap, reflect(-V, N)).rgb;
    vec3 waterColor = mix(transmittedColor, reflected, fresnel);

    float alpha = clamp(uWaterOpacity + (1.0 - exp(-thickness * 0.08)) * 0.35,
                        0.0, 0.96);
    outColor = vec4(waterColor, alpha);
}
