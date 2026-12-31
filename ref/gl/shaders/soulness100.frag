#version 100
precision mediump float;

uniform sampler2D uBaseTexture;
varying vec2 vTexCoord;

void main( void )
{
	gl_FragColor = texture2D( uBaseTexture, vTexCoord );
}
