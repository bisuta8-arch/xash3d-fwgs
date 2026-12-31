#include "gl_local.h"
#include "gl_soulness.h"

#if XASH_GLES && XASH_GL4ES
CVAR_DEFINE_AUTO( r_soulness_envmap, "1", FCVAR_GLCONFIG, "enable Soulness environment mapping" );
CVAR_DEFINE_AUTO( r_soulness_fabric, "1", FCVAR_GLCONFIG, "enable Soulness fabric material effect" );
CVAR_DEFINE_AUTO( r_soulness_normal, "1", FCVAR_GLCONFIG, "enable Soulness normal mapping" );

static qboolean gl_soulness_initialized;
static GLhandleARB gl_soulness_program;

/*
 * Keep this first program deliberately minimal. It validates the complete
 * GLSL ES 1.00 compile/link path before material effects are introduced.
 * The standalone .vert/.frag files mirror these sources for readability.
 */
static const GLcharARB gl_soulness_vertex_source[] =
	"#version 100\n"
	"attribute vec3 aPosition;\n"
	"attribute vec2 aTexCoord;\n"
	"varying vec2 vTexCoord;\n"
	"void main(void)\n"
	"{\n"
	"    gl_Position = vec4(aPosition, 1.0);\n"
	"    vTexCoord = aTexCoord;\n"
	"}\n";

static const GLcharARB gl_soulness_fragment_source[] =
	"#version 100\n"
	"precision mediump float;\n"
	"uniform sampler2D uBaseTexture;\n"
	"varying vec2 vTexCoord;\n"
	"void main(void)\n"
	"{\n"
	"    gl_FragColor = texture2D(uBaseTexture, vTexCoord);\n"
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

\tif( !GL_Support( GL_SHADER_GLSL100_EXT ))
\t{
\t\tgEngfuncs.Con_Printf( "Soulness: GLSL ES 1.00 is unavailable; renderer features disabled\\n" );
\t\treturn;
\t}
#if !XASH_GL_STATIC
\tif( !GL_Support( GL_SHADER_OBJECTS_EXT ))
\t{
\t\tgEngfuncs.Con_Printf( "Soulness: shader object functions are unavailable; renderer features disabled\\n" );
\t\treturn;
\t}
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

	gl_soulness_initialized = true;
	gEngfuncs.Con_Printf( "Soulness: Android GL4ES foundation initialized (GLSL ES 1.00 program linked)\n" );
}

void GL_SoulnessShutdown( void )
{
	if( gl_soulness_program )
	{
		pglUseProgramObjectARB( 0 );
		pglDeleteObjectARB( gl_soulness_program );
		gl_soulness_program = 0;
	}

	gl_soulness_initialized = false;
}
#else
void GL_SoulnessInit( void ) { }
void GL_SoulnessShutdown( void ) { }
#endif
