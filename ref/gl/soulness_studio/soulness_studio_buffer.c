/*
 * Soulness Studio dynamic vertex buffer helpers.
 *
 * Copyright (C) 2027
 * This file is part of Xash3D FWGS.
 */

#include "gl_local.h"
#include "soulness_studio_buffer.h"

/*
 * Buffer objects are optional on some GLES implementations. Soulness must
 * fail cleanly rather than falling back to legacy Studio renderer buffers.
 */
static qboolean SoulnessStudioBuffer_Supported( void )
{
	return GL_Support( GL_ARB_VERTEX_BUFFER_OBJECT_EXT );
}

qboolean SoulnessStudioBuffer_Init( soulness_studio_buffer_t *buffer, size_t size, const void *data )
{
	if( !buffer || !size || !SoulnessStudioBuffer_Supported() )
		return false;

	memset( buffer, 0, sizeof( *buffer ));

	/* Do not silently truncate a size that cannot be represented by GL. */
	if( (size_t)(GLsizeiptrARB)size != size )
		return false;

	pglGenBuffersARB( 1, &buffer->id );
	if( !buffer->id )
		return false;

	pglBindBufferARB( GL_ARRAY_BUFFER_ARB, buffer->id );
	pglBufferDataARB( GL_ARRAY_BUFFER_ARB, (GLsizeiptrARB)size, data, GL_DYNAMIC_DRAW_ARB );
	pglBindBufferARB( GL_ARRAY_BUFFER_ARB, 0 );

	buffer->capacity = size;
	return true;
}

qboolean SoulnessStudioBuffer_Update( soulness_studio_buffer_t *buffer, size_t size, const void *data )
{
	if( !buffer || !buffer->id || !size || !data || !SoulnessStudioBuffer_Supported() )
		return false;

	if( (size_t)(GLsizeiptrARB)size != size )
		return false;

	pglBindBufferARB( GL_ARRAY_BUFFER_ARB, buffer->id );

	if( size > buffer->capacity )
	{
		pglBufferDataARB( GL_ARRAY_BUFFER_ARB, (GLsizeiptrARB)size, data, GL_DYNAMIC_DRAW_ARB );
		buffer->capacity = size;
	}
	else
	{
		pglBufferSubDataARB( GL_ARRAY_BUFFER_ARB, 0, (GLsizeiptrARB)size, data );
	}

	pglBindBufferARB( GL_ARRAY_BUFFER_ARB, 0 );
	return true;
}

qboolean SoulnessStudioBuffer_Bind( const soulness_studio_buffer_t *buffer )
{
	if( !buffer || !buffer->id || !SoulnessStudioBuffer_Supported() )
		return false;

	pglBindBufferARB( GL_ARRAY_BUFFER_ARB, buffer->id );
	return true;
}

void SoulnessStudioBuffer_Unbind( void )
{
	if( SoulnessStudioBuffer_Supported() )
		pglBindBufferARB( GL_ARRAY_BUFFER_ARB, 0 );
}

void SoulnessStudioBuffer_Shutdown( soulness_studio_buffer_t *buffer )
{
	if( !buffer )
		return;

	if( buffer->id && SoulnessStudioBuffer_Supported() )
		pglDeleteBuffersARB( 1, &buffer->id );

	memset( buffer, 0, sizeof( *buffer ));
}
