#version 100
precision mediump float;

uniform sampler2D uBaseTexture;
uniform float uNormalMapping;

varying vec2 vTexCoord;
varying vec4 vColor;
varying vec3 vNormal;
varying vec3 vTangent;
varying vec3 vBitangent;

void main( void )
{
	vec3 N = normalize( vNormal );
	vec3 T = normalize( vTangent );
	vec3 B = normalize( vBitangent );
	vec3 mappedNormal = normalize( mat3( T, B, N ) * vec3( 0.0, 0.0, 1.0 ) );
	float normalFactor = mix( 1.0, max( mappedNormal.z, 0.0 ), uNormalMapping );
	gl_FragColor = texture2D( uBaseTexture, vTexCoord ) * vColor * normalFactor;
}
