#include "gl_local.h"
#include "gl_soulness.h"

#if XASH_GLES && XASH_GL4ES
CVAR_DEFINE_AUTO( r_soulness_envmap, "1", FCVAR_GLCONFIG, "enable Soulness environment mapping" );
CVAR_DEFINE_AUTO( r_soulness_fabric, "1", FCVAR_GLCONFIG, "enable Soulness fabric material effect" );
CVAR_DEFINE_AUTO( r_soulness_normal, "1", FCVAR_GLCONFIG, "enable Soulness normal mapping" );

static qboolean gl_soulness_initialized;

void GL_SoulnessInit( void )
{
	if( gl_soulness_initialized )
		return;

	if( !GL_Support( GL_SHADER_GLSL100_EXT ))
	{
		gEngfuncs.Con_Printf( "Soulness: GLSL ES 1.00 is not available; renderer features disabled\n" );
		return;
	}

	gl_soulness_initialized = true;
	gEngfuncs.Con_Printf( "Soulness: Android GL4ES foundation initialized (GLSL ES 1.00)\n" );
}

void GL_SoulnessShutdown( void )
{
	gl_soulness_initialized = false;
}
#else
void GL_SoulnessInit( void ) { }
void GL_SoulnessShutdown( void ) { }
#endif
