#version 140

in vec3 vNormal;
in vec2 vTexCoord;

uniform sampler2D uAlbedoMap;
uniform vec3 uAmbientColor;

out vec4 fragColor;

void main()
{
    vec4 albedo = texture(uAlbedoMap, vTexCoord);
    vec3 normal = normalize(vNormal);

    // Deliberately neutral foundation: no invented lighting model yet.
    float normalValidity = max(dot(normal, normal), 0.0);
    vec3 color = albedo.rgb * uAmbientColor * normalValidity;

    fragColor = vec4(color, albedo.a);
}
