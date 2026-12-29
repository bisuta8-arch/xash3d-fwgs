#include "soulness_core.h"

static qboolean soulness_available = false;

static void Soulness_PrintShaderLog( GLhandleARB object, const char *label )
{
	GLint length = 0;
	char *log;

	pglGetObjectParameterivARB( object, GL_OBJECT_INFO_LOG_LENGTH_ARB, &length );
	if( length <= 1 )
		return;

	log = Mem_Alloc( r_temppool, length );
	if( !log )
		return;

	pglGetInfoLogARB( object, length, NULL, log );
	gEngfuncs.Con_Printf( "^3Soulness^7: %s: %s\n", label, log );
	Mem_Free( log );
}

static GLhandleARB Soulness_CompileShader( GLenum type, const char *source, const char *label )
{
	GLhandleARB shader;
	GLint status = 0;

	if( !source || !*source )
		return 0;

	shader = pglCreateShaderObjectARB( type );
	if( !shader )
		return 0;

	pglShaderSourceARB( shader, 1, &source, NULL );
	pglCompileShaderARB( shader );
	pglGetObjectParameterivARB( shader, GL_OBJECT_COMPILE_STATUS_ARB, &status );

	if( !status )
	{
		Soulness_PrintShaderLog( shader, label );
		pglDeleteObjectARB( shader );
		return 0;
	}

	return shader;
}

qboolean GL_SoulnessInit( void )
{
	GLint major = glConfig.version_major;
	GLint minor = glConfig.version_minor;

	soulness_available = false;

	if( glConfig.context == CONTEXT_TYPE_GL_CORE || glConfig.context == CONTEXT_TYPE_GLES_2_X ||
		glConfig.context == CONTEXT_TYPE_GLES_1_X )
	{
		gEngfuncs.Con_Printf( "^3Soulness^7: desktop OpenGL context required; module disabled.\n" );
		return false;
	}

	if( major < 3 || ( major == 3 && minor < 1 ))
	{
		gEngfuncs.Con_Printf( "^3Soulness^7: OpenGL 3.1 / GLSL 1.40 required (detected %d.%d); module disabled.\n", major, minor );
		return false;
	}

	if( !GL_Support( GL_SHADER_OBJECTS_EXT ) || !GL_Support( GL_SHADER_GLSL100_EXT ))
	{
		gEngfuncs.Con_Printf( "^3Soulness^7: shader object support unavailable; module disabled.\n" );
		return false;
	}

	soulness_available = true;
	gEngfuncs.Con_Printf( "^3Soulness^7: Core ready (OpenGL %d.%d, GLSL 1.40 baseline).\n", major, minor );
	return true;
}

void GL_SoulnessShutdown( void )
{
	soulness_available = false;
}

GLhandleARB GL_SoulnessBuildProgram( const char *vertex_source, const char *fragment_source )
{
	GLhandleARB vertex, fragment, program;
	GLint status = 0;

	if( !soulness_available )
		return 0;

	vertex = Soulness_CompileShader( GL_VERTEX_SHADER_ARB, vertex_source, "vertex shader compile failed" );
	if( !vertex )
		return 0;

	fragment = Soulness_CompileShader( GL_FRAGMENT_SHADER_ARB, fragment_source, "fragment shader compile failed" );
	if( !fragment )
	{
		pglDeleteObjectARB( vertex );
		return 0;
	}

	program = pglCreateProgramObjectARB();
	if( !program )
	{
		pglDeleteObjectARB( vertex );
		pglDeleteObjectARB( fragment );
		return 0;
	}

	pglAttachObjectARB( program, vertex );
	pglAttachObjectARB( program, fragment );
	pglLinkProgramARB( program );
	pglGetObjectParameterivARB( program, GL_OBJECT_LINK_STATUS_ARB, &status );

	pglDeleteObjectARB( vertex );
	pglDeleteObjectARB( fragment );

	if( !status )
	{
		Soulness_PrintShaderLog( program, "program link failed" );
		pglDeleteObjectARB( program );
		return 0;
	}

	return program;
}

void GL_SoulnessDestroyProgram( GLhandleARB program )
{
	if( program && soulness_available )
		pglDeleteObjectARB( program );
}
