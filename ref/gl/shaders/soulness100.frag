#version 100
precision mediump float;
uniform sampler2D uBaseTexture;
uniform sampler2D uNormalMap;
uniform sampler2D uEnvMap;
uniform sampler2D uFabricMap;
uniform float uHasNormal;
uniform float uHasEnvMap;
uniform float uHasFabric;
uniform float uUseNormal;
uniform float uUseEnvMap;
uniform float uUseFabric;
uniform float uFabricStrength;
varying vec2 vTexCoord;
varying vec4 vColor;
varying vec3 vNormal;
varying vec3 vTangent;
varying vec3 vBitangent;
varying vec3 vViewDir;
void main(void)
{
 vec4 base = texture2D(uBaseTexture, vTexCoord) * vColor;
 vec3 N = normalize(vNormal);
 if (uHasNormal > 0.5 && uUseNormal > 0.5) {
  vec3 mapN = texture2D(uNormalMap, vTexCoord).xyz * 2.0 - 1.0;
  mat3 tbn = mat3(normalize(vTangent), normalize(vBitangent), N);
  N = normalize(tbn * mapN);
 }
 if (uHasFabric > 0.5 && uUseFabric > 0.5) {
  vec3 fabric = texture2D(uFabricMap, vTexCoord).rgb;
  float weave = 0.5 + 0.5 * sin(vTexCoord.x * 420.0) * sin(vTexCoord.y * 420.0);
  base.rgb *= mix(vec3(0.88), fabric * (0.92 + weave * 0.08), clamp(0.35 * uFabricStrength, 0.0, 1.0));
 }
 if (uHasEnvMap > 0.5 && uUseEnvMap > 0.5) {
  vec3 V = normalize(vViewDir);
  vec3 R = reflect(-V, N);
  vec2 envUV = vec2(atan(R.z, R.x) * 0.1591549 + 0.5, asin(clamp(R.y, -1.0, 1.0)) * 0.3183099 + 0.5);
  vec3 env = texture2D(uEnvMap, envUV).rgb;
  float fresnel = pow(1.0 - max(dot(N, V), 0.0), 5.0);
  base.rgb = mix(base.rgb, env, clamp(0.12 + fresnel * 0.58, 0.0, 0.75));
 }
 gl_FragColor = base;
}
