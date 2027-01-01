#version 100
precision highp float;

attribute vec3 aPosition;
attribute vec2 aTexCoord;
attribute vec4 aColor;
attribute vec3 aNormal;
attribute vec3 aTangent;
attribute vec3 aBitangent;

uniform mat4 uModelView;
uniform mat4 uProjection;

varying vec2 vTexCoord;
varying vec4 vColor;
varying vec3 vNormal;
varying vec3 vTangent;
varying vec3 vBitangent;
varying vec3 vViewDir;

void main( void )
{
	vec4 eyePosition = uModelView * vec4( aPosition, 1.0 );
	vViewDir = -eyePosition.xyz;
	gl_Position = uProjection * eyePosition;
	vTexCoord = aTexCoord;
	vColor = aColor;
	vNormal = mat3( uModelView ) * aNormal;
	vTangent = mat3( uModelView ) * aTangent;
	vBitangent = mat3( uModelView ) * aBitangent;
}
