#version 100
precision mediump float;

uniform sampler2D uBaseTexture;
varying vec2 vTexCoord;
varying vec4 vColor;

void main( void )
{
	gl_FragColor = texture2D( uBaseTexture, vTexCoord ) * vColor;
}
