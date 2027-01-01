/*
 * Independent Soulness Studio draw pipeline.
 *
 * Copyright (C) 2027
 * This file is part of Xash3D FWGS.
 */

#include "gl_local.h"
#include "soulness_studio_draw.h"
#include "soulness_studio_shader.h"

#include <limits.h>

#if XASH_GL4ES

static void SoulnessStudioDraw_BindTexture( int unit, GLenum target, GLuint texture )
{
	pglActiveTextureARB( GL_TEXTURE0_ARB + unit );
	pglBindTexture( target, texture );
}

static void SoulnessStudioDraw_SetUniform1f( GLint location, float value )
{
	if( location >= 0 )
		pglUniform1fARB( location, value );
}

static void SoulnessStudioDraw_SetUniform3fv( GLint location, const float *value )
{
	if( location >= 0 )
		pglUniform3fvARB( location, 1, value );
}

static void SoulnessStudioDraw_SetAttribute(
	GLuint index, GLint components, GLsizei stride, size_t offset )
{
	pglEnableVertexAttribArrayARB( index );
	pglVertexAttribPointerARB( index, components, GL_FLOAT, GL_FALSE,
		stride, (const void *)offset );
}

qboolean SoulnessStudioDraw_Init( soulness_studio_draw_t *draw, size_t initial_capacity )
{
	if( !draw || !initial_capacity || !SoulnessStudioShader_IsReady() ||
		glConfig.max_teximage_units < 7 || glConfig.max_vertex_attribs < 6 )
		return false;

	memset( draw, 0, sizeof( *draw ));
	return SoulnessStudioBuffer_Init( &draw->vertex_buffer, initial_capacity, NULL );
}

void SoulnessStudioDraw_Shutdown( soulness_studio_draw_t *draw )
{
	if( !draw )
		return;

	SoulnessStudioBuffer_Shutdown( &draw->vertex_buffer );
}

qboolean SoulnessStudioDraw_Draw(
	soulness_studio_draw_t *draw,
	const soulness_studio_vertex_t *vertices, size_t vertex_count,
	const soulness_studio_draw_params_t *params )
{
	const soulness_studio_shader_interface_t *shader;
	size_t vertex_bytes;
	GLsizei stride = (GLsizei)sizeof( soulness_studio_vertex_t );

	if( !draw || !draw->vertex_buffer.id || !vertices || !vertex_count ||
		!params || !params->textures.base ||
		!params->modelview || !params->projection || !params->view_to_world ||
		vertex_count > (size_t)INT_MAX / sizeof( soulness_studio_vertex_t ) ||
		vertex_count > (size_t)INT_MAX )
		return false;

	if( !SoulnessStudioShader_IsReady() )
		return false;

	shader = SoulnessStudioShader_GetInterface();
	if( !shader )
		return false;

	vertex_bytes = vertex_count * sizeof( soulness_studio_vertex_t );
	if( !SoulnessStudioBuffer_Update( &draw->vertex_buffer, vertex_bytes, vertices ))
		return false;
	if( !SoulnessStudioBuffer_Bind( &draw->vertex_buffer ))
		return false;

	SoulnessStudioShader_Bind();

	if( shader->modelview >= 0 )
		pglUniformMatrix4fvARB( shader->modelview, 1, GL_FALSE, params->modelview );
	if( shader->projection >= 0 )
		pglUniformMatrix4fvARB( shader->projection, 1, GL_FALSE, params->projection );
	if( shader->view_to_world >= 0 )
		pglUniformMatrix3fvARB( shader->view_to_world, 1, GL_FALSE, params->view_to_world );

	SoulnessStudioDraw_SetUniform3fv( shader->light_direction, params->light_direction );
	SoulnessStudioDraw_SetUniform3fv( shader->light_color, params->light_color );
	SoulnessStudioDraw_SetUniform3fv( shader->ambient_color, params->ambient_color );
	SoulnessStudioDraw_SetUniform3fv( shader->emissive_color, params->emissive_color );

	SoulnessStudioDraw_SetUniform1f( shader->has_normal_map, params->textures.normal != 0 );
	SoulnessStudioDraw_SetUniform1f( shader->has_roughness_map, params->textures.roughness != 0 );
	SoulnessStudioDraw_SetUniform1f( shader->has_metalness_map, params->textures.metalness != 0 );
	SoulnessStudioDraw_SetUniform1f( shader->has_ao_map, params->textures.ao != 0 );
	SoulnessStudioDraw_SetUniform1f( shader->has_emissive_map, params->textures.emissive != 0 );
	SoulnessStudioDraw_SetUniform1f( shader->has_env_map, params->textures.environment != 0 );

	SoulnessStudioDraw_BindTexture( 0, GL_TEXTURE_2D, params->textures.base );
	SoulnessStudioDraw_BindTexture( 1, GL_TEXTURE_2D, params->textures.normal );
	SoulnessStudioDraw_BindTexture( 2, GL_TEXTURE_2D, params->textures.roughness );
	SoulnessStudioDraw_BindTexture( 3, GL_TEXTURE_2D, params->textures.metalness );
	SoulnessStudioDraw_BindTexture( 4, GL_TEXTURE_2D, params->textures.ao );
	SoulnessStudioDraw_BindTexture( 5, GL_TEXTURE_2D, params->textures.emissive );
	SoulnessStudioDraw_BindTexture( 6, GL_TEXTURE_CUBE_MAP_ARB, params->textures.environment );

	SoulnessStudioDraw_SetAttribute( SOULNESS_STUDIO_ATTR_POSITION, 3, stride,
		offsetof( soulness_studio_vertex_t, position ));
	SoulnessStudioDraw_SetAttribute( SOULNESS_STUDIO_ATTR_NORMAL, 3, stride,
		offsetof( soulness_studio_vertex_t, normal ));
	SoulnessStudioDraw_SetAttribute( SOULNESS_STUDIO_ATTR_TEXCOORD, 2, stride,
		offsetof( soulness_studio_vertex_t, texcoord ));
	SoulnessStudioDraw_SetAttribute( SOULNESS_STUDIO_ATTR_TANGENT, 3, stride,
		offsetof( soulness_studio_vertex_t, tangent ));
	SoulnessStudioDraw_SetAttribute( SOULNESS_STUDIO_ATTR_BITANGENT, 3, stride,
		offsetof( soulness_studio_vertex_t, bitangent ));
	SoulnessStudioDraw_SetAttribute( SOULNESS_STUDIO_ATTR_COLOR, 4, stride,
		offsetof( soulness_studio_vertex_t, color ));

	SoulnessStudioShader_UploadShading();
	pglDrawArrays( GL_TRIANGLES, 0, (GLsizei)vertex_count );

	pglDisableVertexAttribArrayARB( SOULNESS_STUDIO_ATTR_POSITION );
	pglDisableVertexAttribArrayARB( SOULNESS_STUDIO_ATTR_NORMAL );
	pglDisableVertexAttribArrayARB( SOULNESS_STUDIO_ATTR_TEXCOORD );
	pglDisableVertexAttribArrayARB( SOULNESS_STUDIO_ATTR_TANGENT );
	pglDisableVertexAttribArrayARB( SOULNESS_STUDIO_ATTR_BITANGENT );
	pglDisableVertexAttribArrayARB( SOULNESS_STUDIO_ATTR_COLOR );

	SoulnessStudioShader_Unbind();
	SoulnessStudioBuffer_Unbind();
	pglActiveTextureARB( GL_TEXTURE0_ARB );
	return true;
}

#endif /* XASH_GL4ES */
