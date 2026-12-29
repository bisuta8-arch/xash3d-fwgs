#version 140

in vec2 vTexCoord;
out vec4 fragColor;

uniform sampler2D uSceneColor;
uniform sampler2D uDepth;
uniform sampler2D uNormal;

uniform mat4 uProjection;
uniform mat4 uInverseProjection;

uniform vec2 uResolution;
uniform float uSSRIntensity;
uniform float uSSRMaxDistance;
uniform float uSSRThickness;

uniform int uMaxSteps;

vec3 ReconstructViewPosition(vec2 uv, float depth)
{
    vec4 clip = vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec4 view = uInverseProjection * clip;
    return view.xyz / max(abs(view.w), 0.00001) * sign(view.w);
}

bool IsInsideScreen(vec2 uv)
{
    return uv.x > 0.001 && uv.x < 0.999 &&
           uv.y > 0.001 && uv.y < 0.999;
}

void main()
{
    vec3 sourceColor = texture(uSceneColor, vTexCoord).rgb;
    float depth = texture(uDepth, vTexCoord).r;

    if (depth >= 0.99999 || uSSRIntensity <= 0.0)
    {
        fragColor = vec4(sourceColor, 1.0);
        return;
    }

    vec3 viewPosition = ReconstructViewPosition(vTexCoord, depth);
    vec3 viewNormal = normalize(texture(uNormal, vTexCoord).xyz * 2.0 - 1.0);
    vec3 viewDirection = normalize(-viewPosition);
    vec3 rayDirection = normalize(reflect(-viewDirection, viewNormal));

    // Avoid tracing rays that point away from the visible scene.
    if (rayDirection.z >= -0.0001)
    {
        fragColor = vec4(sourceColor, 1.0);
        return;
    }

    float maxDistance = max(uSSRMaxDistance, 0.1);
    float thickness = max(uSSRThickness, 0.001);
    int steps = clamp(uMaxSteps, 8, 96);
    float stepLength = maxDistance / float(steps);

    vec3 rayPosition = viewPosition + viewNormal * thickness * 2.0;
    vec2 hitUV = vTexCoord;
    float hitConfidence = 0.0;

    for (int i = 0; i < 96; ++i)
    {
        if (i >= steps)
            break;

        rayPosition += rayDirection * stepLength;

        vec4 projected = uProjection * vec4(rayPosition, 1.0);
        if (projected.w <= 0.0001)
            break;

        vec2 rayUV = projected.xy / projected.w * 0.5 + 0.5;
        if (!IsInsideScreen(rayUV))
            break;

        float sceneDepth = texture(uDepth, rayUV).r;
        if (sceneDepth >= 0.99999)
            continue;

        vec3 scenePosition = ReconstructViewPosition(rayUV, sceneDepth);
        float rayDepth = -rayPosition.z;
        float sceneLinearDepth = -scenePosition.z;
        float delta = rayDepth - sceneLinearDepth;

        if (delta >= 0.0 && delta <= thickness)
        {
            hitUV = rayUV;
            hitConfidence = 1.0 - float(i) / float(steps);
            break;
        }
    }

    if (hitConfidence <= 0.0)
    {
        fragColor = vec4(sourceColor, 1.0);
        return;
    }

    vec3 reflectedColor = texture(uSceneColor, hitUV).rgb;
    float edgeFade = clamp(min(min(hitUV.x, 1.0 - hitUV.x),
                               min(hitUV.y, 1.0 - hitUV.y)) * 12.0, 0.0, 1.0);
    float fresnel = 0.04 + 0.96 * pow(1.0 - max(dot(viewDirection, viewNormal), 0.0), 5.0);
    float blendAmount = clamp(uSSRIntensity * fresnel * hitConfidence * edgeFade, 0.0, 1.0);

    fragColor = vec4(mix(sourceColor, reflectedColor, blendAmount), 1.0);
}
