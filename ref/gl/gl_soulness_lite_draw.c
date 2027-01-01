/*
 * gl_soulness_lite_draw.c
 *
 * Standalone GLSL ES 1.00 and dynamic-VBO draw backend.
 * No legacy studio renderer callbacks or globals are used.
 */
#include "gl_local.h"
#include "gl_soulness_lite_draw.h"

#include <limits.h>
#include <stddef.h>

#define SOULNESS_LITE_ATTR_POSITION 0
#define SOULNESS_LITE_ATTR_NORMAL   1
#define SOULNESS_LITE_ATTR_TEXCOORD 2

typedef struct soulness_lite_draw_state_s
{
	GLuint vbo;
	GLhandleARB program;
	GLint model_view_uniform;
	GLint projection_uniform;
	GLint sampler_uniform;
	qboolean initialized;
} soulness_lite_draw_state_t;

static soulness_lite_draw_state_t s_soulness_lite_draw;

static const GLcharARB *soulness_lite_vertex_shader =
	"#version 100\n"
	"attribute vec3 aPosition;\n"
	"attribute vec3 aNormal;\n"
	"attribute vec2 aTexCoord;\n"
	"uniform mat4 uModelView;\n"
	"uniform mat4 uProjection;\n"
	"varying vec3 vNormal;\n"
	"varying vec2 vTexCoord;\n"
	"void main() {\n"
	"  vec4 viewPosition = uModelView * vec4(aPosition, 1.0);\n"
	"  gl_Position = uProjection * viewPosition;\n"
	"  vNormal = mat3(uModelView) * aNormal;\n"
	"  vTexCoord = aTexCoord;\n"
	"}\n";

static const GLcharARB *soulness_lite_fragment_shader =
	"#version 100\n"
	"precision mediump float;\n"
	"uniform sampler2D uBaseTexture;\n"
	"varying vec3 vNormal;\n"
	"varying vec2 vTexCoord;\n"
	"void main() {\n"
	"  vec3 n = normalize(vNormal);\n"
	"  vec3 l = normalize(vec3(0.35, 0.65, 0.68));\n"
	"  float diffuse = max(dot(n, l), 0.0);\n"
	"  float lighting = 0.28 + diffuse * 0.72;\n"
	"  vec4 albedo = texture2D(uBaseTexture, vTexCoord);\n"
	"  gl_FragColor = vec4(albedo.rgb * lighting, albedo.a);\n"
	"}\n";

static qboolean SoulnessLiteDraw_CompileShader( GLenum type, const GLcharARB *source, GLhandleARB *shader_out )
{
	GLhandleARB shader;
	GLint compiled = 0;

	if( !source || !shader_out )
		return false;

	shader = pglCreateShaderObjectARB( type );
	if( !shader )
		return false;

	pglShaderSourceARB( shader, 1, &source, NULL );
	pglCompileShaderARB( shader );
	pglGetObjectParameterivARB( shader, GL_OBJECT_COMPILE_STATUS_ARB, &compiled );

	if( !compiled )
	{
		char log[1024];
		GLsizei length = 0;
		pglGetInfoLogARB( shader, sizeof( log ), &length, log );
		log[Q_min( (int)length, (int)sizeof( log ) - 1 )] = '\0';
		gEngfuncs.Con_Printf( S_ERROR "Soulness Lite: shader compile failed: %s\n", log );
		pglDeleteObjectARB( shader );
		return false;
	}

	*shader_out = shader;
	return true;
}

qboolean SoulnessLiteDraw_Init( void )
{
	GLhandleARB vertex_shader = 0, fragment_shader = 0, program = 0;
	GLint linked = 0;

	if( s_soulness_lite_draw.initialized )
		return true;

	if( !GL_Support( GL_SHADER_GLSL100_EXT ) ||
		!GL_Support( GL_SHADER_OBJECTS_EXT ) ||
		!GL_Support( GL_ARB_VERTEX_BUFFER_OBJECT_EXT ) )
	{
		gEngfuncs.Con_Printf( S_WARN "Soulness Lite: GLSL 1.00, shader objects and VBO support are required\n" );
		return false;
	}

	if( !SoulnessLiteDraw_CompileShader( GL_VERTEX_SHADER_ARB, soulness_lite_vertex_shader, &vertex_shader ) ||
		!SoulnessLiteDraw_CompileShader( GL_FRAGMENT_SHADER_ARB, soulness_lite_fragment_shader, &fragment_shader ) )
		goto failed;

	program = pglCreateProgramObjectARB();
	if( !program )
		goto failed;

	pglAttachObjectARB( program, vertex_shader );
	pglAttachObjectARB( program, fragment_shader );
	pglBindAttribLocationARB( program, SOULNESS_LITE_ATTR_POSITION, "aPosition" );
	pglBindAttribLocationARB( program, SOULNESS_LITE_ATTR_NORMAL, "aNormal" );
	pglBindAttribLocationARB( program, SOULNESS_LITE_ATTR_TEXCOORD, "aTexCoord" );
	pglLinkProgramARB( program );
	pglGetObjectParameterivARB( program, GL_OBJECT_LINK_STATUS_ARB, &linked );
	if( !linked )
	{
		char log[1024];
		GLsizei length = 0;
		pglGetInfoLogARB( program, sizeof( log ), &length, log );
		log[Q_min( (int)length, (int)sizeof( log ) - 1 )] = '\0';
		gEngfuncs.Con_Printf( S_ERROR "Soulness Lite: program link failed: %s\n", log );
		goto failed;
	}

	s_soulness_lite_draw.model_view_uniform = pglGetUniformLocationARB( program, "uModelView" );
	s_soulness_lite_draw.projection_uniform = pglGetUniformLocationARB( program, "uProjection" );
	s_soulness_lite_draw.sampler_uniform = pglGetUniformLocationARB( program, "uBaseTexture" );
	if( s_soulness_lite_draw.model_view_uniform < 0 ||
		s_soulness_lite_draw.projection_uniform < 0 ||
		s_soulness_lite_draw.sampler_uniform < 0 )
		goto failed;

	pglGenBuffersARB( 1, &s_soulness_lite_draw.vbo );
	if( !s_soulness_lite_draw.vbo )
		goto failed;

	s_soulness_lite_draw.program = program;
	s_soulness_lite_draw.initialized = true;
	pglDeleteObjectARB( vertex_shader );
	pglDeleteObjectARB( fragment_shader );
	return true;

failed:
	if( s_soulness_lite_draw.vbo )
		pglDeleteBuffersARB( 1, &s_soulness_lite_draw.vbo );
	s_soulness_lite_draw.vbo = 0;
	if( program )
		pglDeleteObjectARB( program );
	if( vertex_shader )
		pglDeleteObjectARB( vertex_shader );
	if( fragment_shader )
		pglDeleteObjectARB( fragment_shader );
	memset( &s_soulness_lite_draw, 0, sizeof( s_soulness_lite_draw ));
	return false;
}

void SoulnessLiteDraw_Shutdown( void )
{
	if( s_soulness_lite_draw.vbo && pglDeleteBuffersARB )
		pglDeleteBuffersARB( 1, &s_soulness_lite_draw.vbo );
	if( s_soulness_lite_draw.program && pglDeleteObjectARB )
		pglDeleteObjectARB( s_soulness_lite_draw.program );
	memset( &s_soulness_lite_draw, 0, sizeof( s_soulness_lite_draw ));
}

qboolean SoulnessLiteDraw_Draw(
	const soulness_lite_skinned_vertex_t *vertices, size_t vertex_count,
	const soulness_lite_mesh_batch_t *batches, size_t batch_count,
	const int *texture_ids, size_t texture_count,
	const float model_view[16], const float projection[16] )
{
	size_t i;
	size_t byte_count;

	if( !s_soulness_lite_draw.initialized || !vertices || !vertex_count ||
		!batches || !batch_count || !texture_ids || !model_view || !projection )
		return false;
	if( vertex_count > (size_t)INT_MAX ||
		vertex_count > SIZE_MAX / sizeof( *vertices ))
		return false;

	byte_count = vertex_count * sizeof( *vertices );
	if( byte_count > (size_t)INT_MAX )
		return false;

	for( i = 0; i < batch_count; ++i )
	{
		const soulness_lite_mesh_batch_t *batch = &batches[i];
		if( !batch->vertex_count || batch->vertex_count > (size_t)INT_MAX ||
			batch->first_vertex > vertex_count ||
			batch->vertex_count > vertex_count - batch->first_vertex ||
			batch->texture_index < 0 || (size_t)batch->texture_index >= texture_count ||
			texture_ids[batch->texture_index] <= 0 ||
			batch->vertex_count % 3 != 0 )
			return false;
	}

	pglUseProgramObjectARB( s_soulness_lite_draw.program );
	pglUniformMatrix4fvARB( s_soulness_lite_draw.model_view_uniform, 1, GL_FALSE, model_view );
	pglUniformMatrix4fvARB( s_soulness_lite_draw.projection_uniform, 1, GL_FALSE, projection );
	pglUniform1iARB( s_soulness_lite_draw.sampler_uniform, 0 );

	pglBindBufferARB( GL_ARRAY_BUFFER_ARB, s_soulness_lite_draw.vbo );
	pglBufferDataARB( GL_ARRAY_BUFFER_ARB, (GLsizeiptrARB)byte_count, vertices, GL_DYNAMIC_DRAW_ARB );

	pglEnableVertexAttribArrayARB( SOULNESS_LITE_ATTR_POSITION );
	pglEnableVertexAttribArrayARB( SOULNESS_LITE_ATTR_NORMAL );
	pglEnableVertexAttribArrayARB( SOULNESS_LITE_ATTR_TEXCOORD );
	pglVertexAttribPointerARB( SOULNESS_LITE_ATTR_POSITION, 3, GL_FLOAT, GL_FALSE,
		sizeof( *vertices ), (const GLvoid *)offsetof( soulness_lite_skinned_vertex_t, position ));
	pglVertexAttribPointerARB( SOULNESS_LITE_ATTR_NORMAL, 3, GL_FLOAT, GL_FALSE,
		sizeof( *vertices ), (const GLvoid *)offsetof( soulness_lite_skinned_vertex_t, normal ));
	pglVertexAttribPointerARB( SOULNESS_LITE_ATTR_TEXCOORD, 2, GL_FLOAT, GL_FALSE,
		sizeof( *vertices ), (const GLvoid *)offsetof( soulness_lite_skinned_vertex_t, texcoord ));

	for( i = 0; i < batch_count; ++i )
	{
		const soulness_lite_mesh_batch_t *batch = &batches[i];
		GL_Bind( 0, texture_ids[batch->texture_index] );
		pglDrawArrays( GL_TRIANGLES, (GLint)batch->first_vertex, (GLsizei)batch->vertex_count );
	}

	pglDisableVertexAttribArrayARB( SOULNESS_LITE_ATTR_POSITION );
	pglDisableVertexAttribArrayARB( SOULNESS_LITE_ATTR_NORMAL );
	pglDisableVertexAttribArrayARB( SOULNESS_LITE_ATTR_TEXCOORD );
	pglBindBufferARB( GL_ARRAY_BUFFER_ARB, 0 );
	pglUseProgramObjectARB( 0 );
	return true;
}
