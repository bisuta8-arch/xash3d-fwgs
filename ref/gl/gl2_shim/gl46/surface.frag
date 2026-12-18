#version 460 core

layout(location = 0) out vec4 outColor;

in VS_OUT
{
    vec3 worldPosition;
    vec2 texCoord;
    mat3 tangentBasis;
} fsIn;

layout(binding = 0) uniform sampler2D uAlbedoMap;
layout(binding = 1) uniform sampler2D uNormalMap;
layout(binding = 2) uniform sampler2D uGlossMap;
layout(binding = 3) uniform sampler2D uAoMap;
layout(binding = 4) uniform sampler2D uHeightMap;

uniform vec3 uCameraPosition;
uniform vec3 uLightDirection; // Direction from the surface toward the light.
uniform vec3 uLightColor;
uniform vec3 uAmbientColor;
uniform float uExposure;
uniform float uNormalScale;
uniform float uGlossScale;
uniform float uParallaxScale;
uniform int uParallaxMinLayers;
uniform int uParallaxMaxLayers;

const float PI = 3.14159265359;
const float MIN_ROUGHNESS = 0.045;

vec3 fresnelSchlick(float cosTheta, vec3 F0)
{
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

float distributionGGX(vec3 N, vec3 H, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float NdotH2 = NdotH * NdotH;
    float denominator = NdotH2 * (a2 - 1.0) + 1.0;
    return a2 / max(PI * denominator * denominator, 1e-6);
}

float geometrySchlickGGX(float NdotV, float roughness)
{
    float r = roughness + 1.0;
    float k = (r * r) * 0.125;
    return NdotV / max(NdotV * (1.0 - k) + k, 1e-6);
}

float geometrySmith(vec3 N, vec3 V, vec3 L, float roughness)
{
    return geometrySchlickGGX(max(dot(N, V), 0.0), roughness) *
           geometrySchlickGGX(max(dot(N, L), 0.0), roughness);
}

void main()
{
    vec3 V = normalize(uCameraPosition - fsIn.worldPosition);\n    vec3 viewTS = transpose(fsIn.tangentBasis) * V;\n    vec2 materialUV = parallaxOcclusionUV(fsIn.texCoord, viewTS);\n\n    vec4 albedoSample = texture(uAlbedoMap, materialUV);
    vec3 albedo = max(albedoSample.rgb, vec3(0.0));

    vec3 tangentNormal = texture(uNormalMap, materialUV).xyz * 2.0 - 1.0;
    tangentNormal.xy *= uNormalScale;
    tangentNormal = normalize(tangentNormal);
    vec3 N = normalize(fsIn.tangentBasis * tangentNormal);

    float gloss = clamp(texture(uGlossMap, materialUV).r * uGlossScale, 0.0, 1.0);
    float roughness = clamp(1.0 - gloss, MIN_ROUGHNESS, 1.0);
    float ao = clamp(texture(uAoMap, materialUV).r, 0.0, 1.0);

    vec3 V = normalize(uCameraPosition - fsIn.worldPosition);
    vec3 L = normalize(uLightDirection);
    vec3 H = normalize(V + L);

    float NdotL = max(dot(N, L), 0.0);
    float NdotV = max(dot(N, V), 0.0);

    // Dielectric baseline; metallic workflow can be added with a dedicated map.
    vec3 F0 = vec3(0.04);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
    float D = distributionGGX(N, H, roughness);
    float G = geometrySmith(N, V, L, roughness);
    vec3 specular = (D * G * F) / max(4.0 * NdotV * NdotL, 1e-5);

    vec3 kD = (vec3(1.0) - F);
    vec3 diffuse = kD * albedo / PI;
    vec3 directLighting = (diffuse + specular) * uLightColor * NdotL;

    vec3 ambientLighting = uAmbientColor * albedo * ao;
    vec3 linearColor = (ambientLighting + directLighting) * max(uExposure, 0.0);

    // Keep output linear HDR. Tone mapping and display gamma belong in a
    // separate post-processing stage.
    outColor = vec4(linearColor, albedoSample.a);
}
