#version 460 core

layout(location = 0) out vec4 outColor;
in vec2 vTexCoord;

layout(binding = 0) uniform sampler2D uBloomSource;
uniform vec2 uTexelSize;
uniform vec2 uBlurDirection;

void main()
{
    // Separable 9-tap Gaussian approximation. Run horizontally then vertically.
    const float weights[5] = float[5](
        0.2270270270,
        0.1945945946,
        0.1216216216,
        0.0540540541,
        0.0162162162
    );

    vec2 stepUV = uTexelSize * uBlurDirection;
    vec3 result = texture(uBloomSource, vTexCoord).rgb * weights[0];

    for (int i = 1; i < 5; ++i)
    {
        vec2 offset = stepUV * float(i);
        result += texture(uBloomSource, vTexCoord + offset).rgb * weights[i];
        result += texture(uBloomSource, vTexCoord - offset).rgb * weights[i];
    }

    outColor = vec4(result, 1.0);
}
