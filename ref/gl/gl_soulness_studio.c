/*
 * gl_soulness_studio.c
 *
 * Independent GLSL ES 1.00 Studio mesh path. This backend expands Studio
 * triangle commands into its own non-indexed arrays and never touches the
 * standard DrawElements staging buffers.
 */
#include "gl_local.h"
#include "gl_soulness.h"
#include "studio.h"
#include "xash3d_mathlib.h"

#if XASH_GL4ES

#define SOULNESS_STUDIO_MAX_VERTS ( MAXSTUDIOVERTS * 6 )

typedef struct soulness_studio_source_vertex_s
{
	vec3_t position;
	vec3_t normal;
	vec2_t texcoord;
	byte color[4];
	short command[4];
} soulness_studio_source_vertex_t;

static soulness_studio_source_vertex_t s_soulness_command[MAXSTUDIOVERTS];
static vec3_t s_soulness_positions[SOULNESS_STUDIO_MAX_VERTS];
static vec3_t s_soulness_normals[SOULNESS_STUDIO_MAX_VERTS];
static vec3_t s_soulness_tangents[SOULNESS_STUDIO_MAX_VERTS];
static vec3_t s_soulness_bitangents[SOULNESS_STUDIO_MAX_VERTS];
static vec2_t s_soulness_texcoords[SOULNESS_STUDIO_MAX_VERTS];
static byte s_soulness_colors[SOULNESS_STUDIO_MAX_VERTS][4];

static void GL_SoulnessStudioBuildBasis( unsigned int first, unsigned int count )
{
	unsigned int i;

	for( i = first; i + 2 < first + count; i += 3 )
	{
		vec3_t edge1, edge2, tangent, bitangent;
		float du1, dv1, du2, dv2, determinant;

		VectorSubtract( s_soulness_positions[i + 1], s_soulness_positions[i], edge1 );
		VectorSubtract( s_soulness_positions[i + 2], s_soulness_positions[i], edge2 );
		du1 = s_soulness_texcoords[i + 1][0] - s_soulness_texcoords[i][0];
		dv1 = s_soulness_texcoords[i + 1][1] - s_soulness_texcoords[i][1];
		du2 = s_soulness_texcoords[i + 2][0] - s_soulness_texcoords[i][0];
		dv2 = s_soulness_texcoords[i + 2][1] - s_soulness_texcoords[i][1];
		determinant = du1 * dv2 - du2 * dv1;

		if( determinant > -0.000001f && determinant < 0.000001f )
		{
			VectorSet( tangent, 1.0f, 0.0f, 0.0f );
			VectorSet( bitangent, 0.0f, 1.0f, 0.0f );
		}
		else
		{
			float invdet = 1.0f / determinant;
			VectorScale( edge1, dv2, tangent );
			VectorMA( tangent, -dv1, edge2, tangent );
			VectorScale( tangent, invdet, tangent );
			VectorScale( edge2, du1, bitangent );
			VectorMA( bitangent, -du2, edge1, bitangent );
			VectorScale( bitangent, invdet, bitangent );
		}

		{
			unsigned int j;
			for( j = 0; j < 3; j++ )
			{
				vec3_t normal, axis, t;

				VectorCopy( s_soulness_normals[i + j], normal );
				VectorNormalize( normal );
				VectorCopy( tangent, t );
				VectorMA( t, -DotProduct( t, normal ), normal, t );
				if( DotProduct( t, t ) < 0.000001f )
				{
					if( fabs( normal[2] ) < 0.999f )
						VectorSet( axis, 0.0f, 0.0f, 1.0f );
					else
						VectorSet( axis, 0.0f, 1.0f, 0.0f );
					CrossProduct( axis, normal, t );
				}
				VectorNormalize( t );
				VectorCopy( t, s_soulness_tangents[i + j] );
				CrossProduct( normal, t, axis );
				if( DotProduct( axis, bitangent ) < 0.0f )
					VectorScale( axis, -1.0f, axis );
				VectorCopy( axis, s_soulness_bitangents[i + j] );
				VectorNormalize( s_soulness_bitangents[i + j] );
				VectorCopy( normal, s_soulness_normals[i + j] );
			}
		}
	}
}

static void GL_SoulnessStudioEmitVertex( unsigned int output,
	const soulness_studio_source_vertex_t *source )
{
	VectorCopy( source->position, s_soulness_positions[output] );
	VectorCopy( source->normal, s_soulness_normals[output] );
	VectorClear( s_soulness_tangents[output] );
	VectorClear( s_soulness_bitangents[output] );
	s_soulness_texcoords[output][0] = source->texcoord[0];
	s_soulness_texcoords[output][1] = source->texcoord[1];
	memcpy( s_soulness_colors[output], source->color, sizeof( source->color ));
}

qboolean GL_SoulnessStudioDrawMesh( int base_texture, short *commands,
	vec3_t *source_normals, const vec3_t *positions, const vec3_t *normals,
	float s, float t, soulness_studio_color_callback_t color_callback,
	const float *modelview, const float *projection )
{
	unsigned int output = 0;

	if( !commands || !source_normals || !positions || !normals || !color_callback )
		return false;

	while( *commands )
	{
		int count = *commands++;
		qboolean fan = ( count < 0 );
		int i;

		if( fan )
			count = -count;
		if( count <= 0 || count > MAXSTUDIOVERTS )
			return false;

		for( i = 0; i < count; i++, commands += 4 )
		{
			soulness_studio_source_vertex_t *v = &s_soulness_command[i];
			if( commands[0] < 0 || commands[1] < 0 )
				return false;
			VectorCopy( positions[commands[0]], v->position );
			VectorCopy( normals[commands[1]], v->normal );
			v->texcoord[0] = commands[2] * s;
			v->texcoord[1] = commands[3] * t;
			memcpy( v->command, commands, sizeof( v->command ));
			color_callback( commands, source_normals, v->color );
		}

		for( i = 2; i < count; i++ )
		{
			const soulness_studio_source_vertex_t *a, *b, *c;
			if( output + 3 > SOULNESS_STUDIO_MAX_VERTS )
				return false;

			if( fan )
			{
				a = &s_soulness_command[0];
				b = &s_soulness_command[i - 1];
				c = &s_soulness_command[i];
			}
			else if( i & 1 )
			{
				a = &s_soulness_command[i - 1];
				b = &s_soulness_command[i - 2];
				c = &s_soulness_command[i];
			}
			else
			{
				a = &s_soulness_command[i - 2];
				b = &s_soulness_command[i - 1];
				c = &s_soulness_command[i];
			}

			GL_SoulnessStudioEmitVertex( output++, a );
			GL_SoulnessStudioEmitVertex( output++, b );
			GL_SoulnessStudioEmitVertex( output++, c );
		}
	}

	if( output == 0 )
		return false;

	GL_SoulnessStudioBuildBasis( 0, output );
	if( !GL_SoulnessStudioBegin( base_texture,
		(const float *)s_soulness_positions, (const float *)s_soulness_texcoords,
		(const byte *)s_soulness_colors, (const float *)s_soulness_normals,
		(const float *)s_soulness_tangents, (const float *)s_soulness_bitangents,
		modelview, projection ))
		return false;

	pglDrawArrays( GL_TRIANGLES, 0, (GLsizei)output );
	GL_SoulnessStudioEnd();
	return true;
}

#else
qboolean GL_SoulnessStudioDrawMesh( int base_texture, short *commands,
	vec3_t *source_normals, const vec3_t *positions, const vec3_t *normals,
	float s, float t, soulness_studio_color_callback_t color_callback,
	const float *modelview, const float *projection )
{
	return false;
}
#endif
