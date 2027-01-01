/*
 * Soulness Studio dynamic vertex buffer helpers.
 *
 * This module owns only Soulness buffer objects. It does not depend on the
 * legacy Studio renderer or its vertex/index arrays.
 */

#ifndef SOULNESS_STUDIO_BUFFER_H
#define SOULNESS_STUDIO_BUFFER_H

#include <stddef.h>
#include "xash3d_types.h"
#include "gl_export.h"

typedef struct soulness_studio_buffer_s
{
	GLuint id;
	size_t capacity;
} soulness_studio_buffer_t;

qboolean SoulnessStudioBuffer_Init( soulness_studio_buffer_t *buffer, size_t size, const void *data );
qboolean SoulnessStudioBuffer_Update( soulness_studio_buffer_t *buffer, size_t size, const void *data );
qboolean SoulnessStudioBuffer_Bind( const soulness_studio_buffer_t *buffer );
void SoulnessStudioBuffer_Unbind( void );
void SoulnessStudioBuffer_Shutdown( soulness_studio_buffer_t *buffer );

#endif /* SOULNESS_STUDIO_BUFFER_H */
