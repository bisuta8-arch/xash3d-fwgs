#version 460 core

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec4 inTangent;
layout(location = 3) in vec2 inTexCoord;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProjection;
uniform mat3 uNormalMatrix;

out VS_OUT
{
    vec3 worldPosition;
    vec2 texCoord;
    mat3 tangentBasis;
} vsOut;

void main()
{
    vec4 worldPosition = uModel * vec4(inPosition, 1.0);
    vec3 N = normalize(uNormalMatrix * inNormal);
    vec3 T = normalize(mat3(uModel) * inTangent.xyz);

    // Gram-Schmidt orthogonalization keeps the tangent frame stable under
    // non-uniform model transforms when uNormalMatrix is inverse-transpose.
    T = normalize(T - N * dot(N, T));
    vec3 B = normalize(cross(N, T)) * inTangent.w;

    vsOut.worldPosition = worldPosition.xyz;
    vsOut.texCoord = inTexCoord;
    vsOut.tangentBasis = mat3(T, B, N);

    gl_Position = uProjection * uView * worldPosition;
}
