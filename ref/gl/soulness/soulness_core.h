#ifndef SOULNESS_CORE_H
#define SOULNESS_CORE_H

#include "../gl_local.h"

qboolean GL_SoulnessInit( void );
void GL_SoulnessShutdown( void );
GLhandleARB GL_SoulnessBuildProgram( const char *vertex_source, const char *fragment_source );
void GL_SoulnessDestroyProgram( GLhandleARB program );

#endif
