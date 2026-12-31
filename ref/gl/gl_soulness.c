#include "gl_local.h"
#include "gl_soulness.h"

#if XASH_GLES && XASH_GL4ES
CVAR_DEFINE_AUTO( r_soulness_envmap, "1", FCVAR_GLCONFIG, "enable Soulness environment mapping" );
CVAR_DEFINE_AUTO( r_soulness_fabric, "1", FCVAR_GLCONFIG, "enable Soulness fabric material effect" );
CVAR_DEFINE_AUTO( r_soulness_normal, "1", FCVAR_GLCONFIG, "enable Soulness normal mapping" );
CVAR_DEFINE_AUTO( r_soulness_studio, "0", FCVAR_GLCONFIG, "enable Soulness GLSL path for supported Studio meshes" );

static qboolean gl_soulness_initialized;
static GLhandleARB gl_soulness_program;
static GLint gl_soulness_modelview_location = -1, gl_soulness_projection_location = -1, gl_soulness_base_location = -1, gl_soulness_normal_mapping_location = -1;
static GLint gl_soulness_attrib[6] = { -1, -1, -1, -1, -1, -1 };

/*
 * Keep this first program deliberately minimal. It validates the complete
 * GLSL ES 1.00 compile/link path before material effects are introduced.
 * The standalone .vert/.frag files mirror these sources for readability.
 */
static const GLcharARB gl_soulness_vertex_source[] =
	"#version 100\n"
	"attribute vec3 aPosition;\n"
	"attribute vec2 aTexCoord;\n"
	"attribute vec4 aColor;\n"
	"attribute vec3 aNormal;\n"
	"attribute vec3 aTangent;\n"
	"attribute vec3 aBitangent;\n"
	"uniform mat4 uModelView;\n"
	"uniform mat4 uProjection;\n"
	"varying vec2 vTexCoord;\n"
	"varying vec4 vColor;\n"
	"varying vec3 vNormal;\n"
	"varying vec3 vTangent;\n"
	"varying vec3 vBitangent;\n"
	"void main(void)\n"
	"{\n"
	"    vec4 eyePosition = uModelView * vec4(aPosition, 1.0);\n"
	"    gl_Position = uProjection * eyePosition;\n"
	"    vTexCoord = aTexCoord;\n"
	"    vColor = aColor;\n"
	"    vNormal = mat3(uModelView) * aNormal;\n"
	"    vTangent = mat3(uModelView) * aTangent;\n"
	"    vBitangent = mat3(uModelView) * aBitangent;\n"
	"}\n";

static const GLcharARB gl_soulness_fragment_source[] =
	"#version 100\n"
	"precision mediump float;\n"
	"uniform sampler2D uBaseTexture;\n"
	"uniform float uNormalMapping;\n"
	"varying vec2 vTexCoord;\n"
	"varying vec4 vColor;\n"
	"varying vec3 vNormal;\n"
	"varying vec3 vTangent;\n"
	"varying vec3 vBitangent;\n"
	"void main(void)\n"
	"{\n"
	"    vec3 N = normalize(vNormal);\n"
	"    vec3 T = normalize(vTangent);\n"
	"    vec3 B = normalize(vBitangent);\n"
	"    vec3 mappedNormal = normalize(mat3(T, B, N) * vec3(0.0, 0.0, 1.0));\n"
	"    float normalFactor = mix(1.0, max(mappedNormal.z, 0.0), uNormalMapping);\n"
	"    gl_FragColor = texture2D(uBaseTexture, vTexCoord) * vColor * normalFactor;\n"
	"}\n";

static void GL_SoulnessPrintObjectLog( GLhandleARB object, const char *label )
{
	GLint log_length = 0;
	GLsizei written = 0;
	char log[1024];

	pglGetObjectParameterivARB( object, GL_OBJECT_INFO_LOG_LENGTH_ARB, &log_length );
	if( log_length <= 1 )
		return;

	if( log_length > (GLint)sizeof( log ))
		log_length = sizeof( log );

	pglGetInfoLogARB( object, log_length, &written, log );
	if( written > 0 )
	{
		log[written < (GLsizei)sizeof( log ) ? written : sizeof( log ) - 1] = '\0';
		gEngfuncs.Con_Printf( "Soulness: %s log:\n%s\n", label, log );
	}
}

static GLhandleARB GL_SoulnessCompileShader( GLenum type, const GLcharARB *source, const char *label )
{
	GLhandleARB shader;
	GLint compiled = GL_FALSE;

	shader = pglCreateShaderObjectARB( type );
	if( !shader )
	{
		gEngfuncs.Con_Printf( "Soulness: could not create %s shader\n", label );
		return 0;
	}

	pglShaderSourceARB( shader, 1, &source, NULL );
	pglCompileShaderARB( shader );
	pglGetObjectParameterivARB( shader, GL_OBJECT_COMPILE_STATUS_ARB, &compiled );
	if( compiled != GL_TRUE )
	{
		GL_SoulnessPrintObjectLog( shader, label );
		pglDeleteObjectARB( shader );
		return 0;
	}

	return shader;
}

void GL_SoulnessInit( void )
{
	GLhandleARB vertex_shader, fragment_shader;
	GLint linked = GL_FALSE;

	if( gl_soulness_initialized )
		return;

	if( !GL_Support( GL_SHADER_GLSL100_EXT ))
	{
		gEngfuncs.Con_Printf( "Soulness: GLSL ES 1.00 is unavailable; renderer features disabled\n" );
		return;
	}
#if !XASH_GL_STATIC
	if( !GL_Support( GL_SHADER_OBJECTS_EXT ))
	{
		gEngfuncs.Con_Printf( "Soulness: shader object functions are unavailable; renderer features disabled\n" );
		return;
	}
#endif

	vertex_shader = GL_SoulnessCompileShader( GL_VERTEX_SHADER_ARB, gl_soulness_vertex_source, "vertex shader" );
	if( !vertex_shader )
		return;

	fragment_shader = GL_SoulnessCompileShader( GL_FRAGMENT_SHADER_ARB, gl_soulness_fragment_source, "fragment shader" );
	if( !fragment_shader )
	{
		pglDeleteObjectARB( vertex_shader );
		return;
	}

	gl_soulness_program = pglCreateProgramObjectARB();
	if( !gl_soulness_program )
	{
		gEngfuncs.Con_Printf( "Soulness: could not create shader program\n" );
		pglDeleteObjectARB( vertex_shader );
		pglDeleteObjectARB( fragment_shader );
		return;
	}

	pglAttachObjectARB( gl_soulness_program, vertex_shader );
	pglAttachObjectARB( gl_soulness_program, fragment_shader );
	pglBindAttribLocationARB( gl_soulness_program, 0, "aPosition" );
	pglBindAttribLocationARB( gl_soulness_program, 1, "aTexCoord" );
	pglBindAttribLocationARB( gl_soulness_program, 2, "aColor" );
	pglBindAttribLocationARB( gl_soulness_program, 3, "aNormal" );
	pglBindAttribLocationARB( gl_soulness_program, 4, "aTangent" );
	pglBindAttribLocationARB( gl_soulness_program, 5, "aBitangent" );
	pglLinkProgramARB( gl_soulness_program );
	pglGetObjectParameterivARB( gl_soulness_program, GL_OBJECT_LINK_STATUS_ARB, &linked );

	/* The program retains its attached shaders after linking. */
	pglDeleteObjectARB( vertex_shader );
	pglDeleteObjectARB( fragment_shader );

	if( linked != GL_TRUE )
	{
		GL_SoulnessPrintObjectLog( gl_soulness_program, "program link" );
		pglDeleteObjectARB( gl_soulness_program );
		gl_soulness_program = 0;
		return;
	}

	gl_soulness_attrib[0] = pglGetAttribLocationARB( gl_soulness_program, "aPosition" );
	gl_soulness_attrib[1] = pglGetAttribLocationARB( gl_soulness_program, "aTexCoord" );
	gl_soulness_attrib[2] = pglGetAttribLocationARB( gl_soulness_program, "aColor" );
	gl_soulness_attrib[3] = pglGetAttribLocationARB( gl_soulness_program, "aNormal" );
	gl_soulness_attrib[4] = pglGetAttribLocationARB( gl_soulness_program, "aTangent" );
	gl_soulness_attrib[5] = pglGetAttribLocationARB( gl_soulness_program, "aBitangent" );
	gl_soulness_modelview_location = pglGetUniformLocationARB( gl_soulness_program, "uModelView" );
	gl_soulness_projection_location = pglGetUniformLocationARB( gl_soulness_program, "uProjection" );
	gl_soulness_base_location = pglGetUniformLocationARB( gl_soulness_program, "uBaseTexture" );
	gl_soulness_normal_mapping_location = pglGetUniformLocationARB( gl_soulness_program, "uNormalMapping" );

	gl_soulness_initialized = true;
	gEngfuncs.Con_Printf( "Soulness: Android GL4ES foundation initialized (GLSL ES 1.00 program linked)\n" );
}

qboolean GL_SoulnessStudioBegin( const float *positions, const float *texcoords, const byte *colors,
	const float *normals, const float *tangents, const float *bitangents,
	const float *modelview, const float *projection )
{
	const GLint sizes[6] = { 3, 2, 4, 3, 3, 3 };
	const GLenum types[6] = { GL_FLOAT, GL_FLOAT, GL_UNSIGNED_BYTE, GL_FLOAT, GL_FLOAT, GL_FLOAT };
	const GLvoid *data[6] = { positions, texcoords, colors, normals, tangents, bitangents };
	int i;

	if( !gl_soulness_initialized || !r_soulness_studio.value )
		return false;

	pglUseProgramObjectARB( gl_soulness_program );
	pglUniformMatrix4fvARB( gl_soulness_modelview_location, 1, GL_FALSE, modelview );
	pglUniformMatrix4fvARB( gl_soulness_projection_location, 1, GL_FALSE, projection );
	pglUniform1iARB( gl_soulness_base_location, 0 );
	pglUniform1fARB( gl_soulness_normal_mapping_location, 0.0f );

	for( i = 0; i < 6; i++ )
	{
		if( gl_soulness_attrib[i] < 0 )
			continue;
		pglEnableVertexAttribArrayARB( gl_soulness_attrib[i] );
		pglVertexAttribPointerARB( gl_soulness_attrib[i], sizes[i], types[i],
			i == 2 ? GL_TRUE : GL_FALSE, 0, data[i] );
	}
	return true;
}

void GL_SoulnessStudioEnd( void )
{
	int i;

	if( !gl_soulness_initialized )
		return;
	for( i = 0; i < 6; i++ )
	{
		if( gl_soulness_attrib[i] >= 0 )
			pglDisableVertexAttribArrayARB( gl_soulness_attrib[i] );
	}
	pglUseProgramObjectARB( 0 );
}

void GL_SoulnessShutdown( void )
{
	if( gl_soulness_program )
	{
		pglUseProgramObjectARB( 0 );
		pglDeleteObjectARB( gl_soulness_program );
		gl_soulness_program = 0;
	}

	memset( gl_soulness_attrib, -1, sizeof( gl_soulness_attrib ));
	gl_soulness_modelview_location = gl_soulness_projection_location = gl_soulness_base_location = -1;
	gl_soulness_normal_mapping_location = -1;
	gl_soulness_initialized = false;
}
#else
void GL_SoulnessInit( void ) { }
qboolean GL_SoulnessStudioBegin( const float *p, const float *t, const byte *c, const float *n, const float *a, const float *b, const float *m, const float *o ) { return false; }
void GL_SoulnessStudioEnd( void ) { }
void GL_SoulnessShutdown( void ) { }
#endif
