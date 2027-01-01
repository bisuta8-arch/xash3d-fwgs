/*
 * Independent Soulness Studio MDL mesh expansion and CPU skinning.
 *
 * This module deliberately does not use g_studio, legacy vertex arrays,
 * callbacks, or the legacy Studio draw pipeline.
 */
#include "soulness_studio_geometry.h"

#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

static qboolean SoulnessStudioGeometry_Range(
	size_t data_size, int32_t offset, size_t count, size_t element_size )
{
	size_t start;

	if( offset < 0 )
		return false;
	start = (size_t)offset;
	if( start > data_size || element_size == 0 )
		return false;
	if( count > ( data_size - start ) / element_size )
		return false;
	return true;
}

static qboolean SoulnessStudioGeometry_PointerRange(
	const byte *base, size_t data_size, const void *pointer, size_t bytes )
{
	uintptr_t b, p;

	if( !base || !pointer )
		return false;
	b = (uintptr_t)base;
	p = (uintptr_t)pointer;
	if( p < b || p - b > data_size )
		return false;
	return bytes <= data_size - (size_t)( p - b );
}

static void SoulnessStudioGeometry_TransformPoint(
	const float matrix[3][4], const vec3_t input, vec3_t output )
{
	for( int axis = 0; axis < 3; axis++ )
		output[axis] = matrix[axis][0] * input[0] +
			matrix[axis][1] * input[1] +
			matrix[axis][2] * input[2] + matrix[axis][3];
}

static void SoulnessStudioGeometry_TransformVector(
	const float matrix[3][4], const vec3_t input, vec3_t output )
{
	for( int axis = 0; axis < 3; axis++ )
		output[axis] = matrix[axis][0] * input[0] +
			matrix[axis][1] * input[1] + matrix[axis][2] * input[2];
}

static void SoulnessStudioGeometry_Normalize( vec3_t vector )
{
	float length = sqrtf( vector[0] * vector[0] +
		vector[1] * vector[1] + vector[2] * vector[2] );

	if( length > 0.000001f )
	{
		vector[0] /= length;
		vector[1] /= length;
		vector[2] /= length;
	}
	else
	{
		vector[0] = 0.0f;
		vector[1] = 0.0f;
		vector[2] = 1.0f;
	}
}

static qboolean SoulnessStudioGeometry_Skin(
	const studiohdr_t *header, const mstudiomodel_t *model,
	const float bone_matrices[][3][4], qboolean weighted,
	const vec3_t source, int index, qboolean is_normal,
	vec3_t destination )
{
	const byte *studio_data = (const byte *)header;
	const int32_t info_offset = is_normal ?
		model->norminfoindex : model->vertinfoindex;
	const int32_t weight_offset = is_normal ?
		model->blendnorminfoindex : model->blendvertinfoindex;

	if( weighted )
	{
		const mstudioboneweight_t *weights =
			(const mstudioboneweight_t *)( studio_data + weight_offset );
		const mstudioboneweight_t *entry = &weights[index];
		float skin_matrix[3][4] = {{ 0.0f }};
		float blend_weights[MAXSTUDIOBONEWEIGHTS];
		int num_bones = 0;
		float total = 0.0f;

		/*
		 * Match R_StudioComputeSkinMatrix: the number of influences is
		 * determined by bone != -1, and a rounding deficit is added to
		 * the first influence. Do not renormalize sums greater than one.
		 */
		for( int i = 0; i < MAXSTUDIOBONEWEIGHTS; i++ )
		{
			if( entry->bone[i] != -1 )
				num_bones++;
		}
		if( num_bones <= 0 )
			return false;

		if( num_bones == 1 )
		{
			int bone = entry->bone[0];
			if( bone < 0 || bone >= header->numbones )
				return false;
			if( is_normal )
				SoulnessStudioGeometry_TransformVector(
					bone_matrices[bone], source, destination );
			else
				SoulnessStudioGeometry_TransformPoint(
					bone_matrices[bone], source, destination );
		}
		else
		{
			for( int i = 0; i < num_bones; i++ )
			{
				int bone = entry->bone[i];
				if( bone < 0 || bone >= header->numbones )
					return false;
				blend_weights[i] = (float)entry->weight[i] / 255.0f;
				total += blend_weights[i];
			}
			if( total < 1.0f )
				blend_weights[0] += 1.0f - total;

			for( int row = 0; row < 3; row++ )
			{
				for( int column = 0; column < 4; column++ )
				{
					for( int i = 0; i < num_bones; i++ )
					{
						int bone = entry->bone[i];
						skin_matrix[row][column] +=
							bone_matrices[bone][row][column] * blend_weights[i];
					}
				}
			}

			if( is_normal )
				SoulnessStudioGeometry_TransformVector(
					skin_matrix, source, destination );
			else
				SoulnessStudioGeometry_TransformPoint(
					skin_matrix, source, destination );
		}
	}
	else
	{
		const byte *bone_indices = studio_data + info_offset;
		int bone = bone_indices[index];

		if( bone >= header->numbones )
			return false;
		if( is_normal )
			SoulnessStudioGeometry_TransformVector(
				bone_matrices[bone], source, destination );
		else
			SoulnessStudioGeometry_TransformPoint(
				bone_matrices[bone], source, destination );
	}

	if( is_normal )
		SoulnessStudioGeometry_Normalize( destination );
	return true;
}

static void SoulnessStudioGeometry_BuildTangent(
	soulness_studio_vertex_t *a,
	soulness_studio_vertex_t *b,
	soulness_studio_vertex_t *c )
{
	vec3_t edge1, edge2, tangent, bitangent;
	float du1, dv1, du2, dv2;
	float determinant;

	VectorSubtract( b->position, a->position, edge1 );
	VectorSubtract( c->position, a->position, edge2 );
	du1 = b->texcoord[0] - a->texcoord[0];
	dv1 = b->texcoord[1] - a->texcoord[1];
	du2 = c->texcoord[0] - a->texcoord[0];
	dv2 = c->texcoord[1] - a->texcoord[1];
	determinant = du1 * dv2 - du2 * dv1;

	if( fabsf( determinant ) > 0.000001f )
	{
		float inverse = 1.0f / determinant;
		for( int axis = 0; axis < 3; axis++ )
		{
			tangent[axis] = ( edge1[axis] * dv2 - edge2[axis] * dv1 ) * inverse;
			bitangent[axis] = ( edge2[axis] * du1 - edge1[axis] * du2 ) * inverse;
		}
	}
	else
	{
		/* Stable fallback for degenerate UV triangles. */
		VectorCopy( a->normal, tangent );
		if( fabsf( tangent[2] ) < 0.9f )
		{
			tangent[0] = -a->normal[1];
			tangent[1] = a->normal[0];
			tangent[2] = 0.0f;
		}
		else
		{
			tangent[0] = 1.0f;
			tangent[1] = 0.0f;
			tangent[2] = 0.0f;
		}
		CrossProduct( a->normal, tangent, bitangent );
	}

	/*
	 * Build a per-vertex orthonormal frame. Preserve UV mirroring by
	 * deriving handedness before reconstructing B = cross(N, T) * sign.
	 * This also avoids independently normalizing a nearly parallel
	 * bitangent, which can produce a non-orthogonal or unstable TBN frame.
	 */
	for( int vertex = 0; vertex < 3; vertex++ )
	{
		soulness_studio_vertex_t *v = &a[vertex];
		vec3_t projected, cross_nt;
		float handedness = 1.0f;
		float dot = DotProduct( tangent, v->normal );

		VectorMA( tangent, -dot, v->normal, projected );
		VectorCopy( projected, v->tangent );

		if( DotProduct( v->tangent, v->tangent ) <= 0.000001f )
		{
			vec3_t reference;
			if( fabsf( v->normal[2] ) < 0.9f )
				VectorSet( reference, 0.0f, 0.0f, 1.0f );
			else
				VectorSet( reference, 0.0f, 1.0f, 0.0f );
			CrossProduct( reference, v->normal, v->tangent );
		}
		SoulnessStudioGeometry_Normalize( v->tangent );

		CrossProduct( v->normal, v->tangent, cross_nt );
		if( fabsf( determinant ) > 0.000001f &&
			DotProduct( cross_nt, bitangent ) < 0.0f )
			handedness = -1.0f;

		VectorScale( cross_nt, handedness, v->bitangent );
		SoulnessStudioGeometry_Normalize( v->bitangent );
	}
}

static float SoulnessStudioGeometry_HalfToFloat( int16_t value )
{
	uint16_t bits = (uint16_t)value;
	unsigned int sign = ( bits >> 15 ) & 1U;
	unsigned int exponent = ( bits >> 10 ) & 0x1FU;
	unsigned int mantissa = bits & 0x3FFU;
	float result;

	if( exponent == 0 )
		result = mantissa ? ldexpf( (float)mantissa, -24 ) : 0.0f;
	else if( exponent == 31 )
		result = mantissa ? NAN : HUGE_VALF;
	else
		result = ldexpf( 1.0f + (float)mantissa / 1024.0f,
			(int)exponent - 15 );

	return sign ? -result : result;
}

static qboolean SoulnessStudioGeometry_Emit(
	const mstudiotrivert_t *command_vertex,
	const mstudiomodel_t *model,
	const studiohdr_t *header,
	const float bone_matrices[][3][4], qboolean weighted,
	int texture_width, int texture_height, qboolean half_float_uv,
	soulness_studio_vertex_t *output )
{
	const vec3_t *positions = (const vec3_t *)((const byte *)header + model->vertindex);
	const vec3_t *normals = (const vec3_t *)((const byte *)header + model->normindex);
	int vertex = command_vertex->vertindex;
	int normal = command_vertex->normindex;

	if( vertex < 0 || vertex >= model->numverts ||
		normal < 0 || normal >= model->numnorms )
		return false;

	if( !SoulnessStudioGeometry_Skin( header, model, bone_matrices,
		weighted, positions[vertex], vertex, false, output->position ) ||
		!SoulnessStudioGeometry_Skin( header, model, bone_matrices,
		weighted, normals[normal], normal, true, output->normal ))
		return false;

	if( half_float_uv )
	{
		output->texcoord[0] = SoulnessStudioGeometry_HalfToFloat( command_vertex->s );
		output->texcoord[1] = SoulnessStudioGeometry_HalfToFloat( command_vertex->t );
		if( !isfinite( output->texcoord[0] ) || !isfinite( output->texcoord[1] ))
			return false;
	}
	else
	{
		output->texcoord[0] = (float)command_vertex->s / (float)texture_width;
		output->texcoord[1] = (float)command_vertex->t / (float)texture_height;
	}
	VectorClear( output->tangent );
	VectorClear( output->bitangent );
	output->color[0] = 1.0f;
	output->color[1] = 1.0f;
	output->color[2] = 1.0f;
	output->color[3] = 1.0f;
	return true;
}

qboolean SoulnessStudioGeometry_BuildMesh(
	const byte *studio_data, size_t data_size,
	const studiohdr_t *header, const mstudiomodel_t *model,
	int mesh_index, const float bone_matrices[][3][4],
	int texture_width, int texture_height, qboolean half_float_uv,
	soulness_studio_vertex_t *output, size_t output_capacity,
	size_t *output_count )
{
	const mstudiomesh_t *meshes;
	const mstudiomesh_t *mesh;
	size_t command_offset, written = 0;
	qboolean weighted, terminated = false;
	int triangle_count = 0;
	size_t guard = 0;

	if( output_count )
		*output_count = 0;
	if( !studio_data || !header || !model || !bone_matrices ||
		!output || !output_count || texture_width <= 0 || texture_height <= 0 )
		return false;
	if( header != (const studiohdr_t *)studio_data ||
		!SoulnessStudioGeometry_PointerRange(
		studio_data, data_size, header, sizeof( *header )) ||
		header->ident != IDSTUDIOHEADER || header->version != STUDIO_VERSION ||
		header->length <= 0 || (size_t)header->length > data_size )
		return false;
	data_size = (size_t)header->length;

	if( !SoulnessStudioGeometry_PointerRange(
		studio_data, data_size, model, sizeof( *model )) )
		return false;

	if( header->numbones <= 0 || header->numbones > MAXSTUDIOBONES ||
		model->nummesh <= 0 || model->nummesh > MAXSTUDIOMESHES ||
		model->numverts <= 0 || model->numverts > MAXSTUDIOVERTS ||
		model->numnorms <= 0 || model->numnorms > MAXSTUDIOVERTS ||
		mesh_index < 0 || mesh_index >= model->nummesh )
		return false;

	if( !SoulnessStudioGeometry_Range( data_size, model->meshindex,
			(size_t)model->nummesh, sizeof( mstudiomesh_t )) ||
		!SoulnessStudioGeometry_Range( data_size, model->vertindex,
			(size_t)model->numverts, sizeof( vec3_t )) ||
		!SoulnessStudioGeometry_Range( data_size, model->normindex,
			(size_t)model->numnorms, sizeof( vec3_t )) )
		return false;

	meshes = (const mstudiomesh_t *)( studio_data + model->meshindex );
	mesh = &meshes[mesh_index];
	if( mesh->numtris <= 0 ||
		!SoulnessStudioGeometry_Range( data_size, mesh->triindex, 1, sizeof( int16_t )))
		return false;

	weighted = FBitSet( header->flags, STUDIO_HAS_BONEWEIGHTS ) &&
		model->blendvertinfoindex != 0 && model->blendnorminfoindex != 0;
	if( weighted )
	{
		if( !SoulnessStudioGeometry_Range( data_size, model->blendvertinfoindex,
			(size_t)model->numverts, sizeof( mstudioboneweight_t )) ||
			!SoulnessStudioGeometry_Range( data_size, model->blendnorminfoindex,
			(size_t)model->numnorms, sizeof( mstudioboneweight_t )))
			return false;
	}
	else
	{
		if( !SoulnessStudioGeometry_Range( data_size, model->vertinfoindex,
			(size_t)model->numverts, sizeof( byte )) ||
			!SoulnessStudioGeometry_Range( data_size, model->norminfoindex,
			(size_t)model->numnorms, sizeof( byte )))
			return false;
	}

	command_offset = (size_t)mesh->triindex;

	/* First pass validates command boundaries and computes required output. */
	while( command_offset + sizeof( int16_t ) <= data_size && ++guard < data_size / 2 )
	{
		int16_t count;
		memcpy( &count, studio_data + command_offset, sizeof( count ));
		command_offset += sizeof( count );
		if( count == 0 )
		{
			terminated = true;
			break;
		}
		if( count == INT16_MIN )
			return false;
		{
			size_t vertices = (size_t)( count < 0 ? -count : count );
			if( vertices < 3 || vertices > ( data_size - command_offset ) / sizeof( mstudiotrivert_t ))
				return false;
			if( vertices - 2 > (size_t)( INT_MAX - triangle_count ))
				return false;
			triangle_count += (int)( vertices - 2 );
			command_offset += vertices * sizeof( mstudiotrivert_t );
		}
	}
	if( !terminated || command_offset > data_size || triangle_count != mesh->numtris ||
		(size_t)triangle_count > output_capacity / 3 )
		return false;

	command_offset = (size_t)mesh->triindex;
	for( ;; )
	{
		int16_t signed_count;
		size_t count;
		const mstudiotrivert_t *vertices;

		memcpy( &signed_count, studio_data + command_offset, sizeof( signed_count ));
		command_offset += sizeof( signed_count );
		if( signed_count == 0 )
			break;
		count = (size_t)( signed_count < 0 ? -signed_count : signed_count );
		vertices = (const mstudiotrivert_t *)( studio_data + command_offset );

		for( size_t tri = 0; tri < count - 2; tri++ )
		{
			size_t i0, i1, i2;
			soulness_studio_vertex_t *a = &output[written];
			soulness_studio_vertex_t *b = &output[written + 1];
			soulness_studio_vertex_t *c = &output[written + 2];

			if( signed_count < 0 )
			{
				/* Triangle fan: vertex zero is the shared center. */
				i0 = 0; i1 = tri + 1; i2 = tri + 2;
			}
			else if( tri & 1 )
			{
				/* Alternate strip winding to preserve consistent faces. */
				i0 = tri + 1; i1 = tri; i2 = tri + 2;
			}
			else
			{
				i0 = tri; i1 = tri + 1; i2 = tri + 2;
			}

			if( !SoulnessStudioGeometry_Emit( &vertices[i0], model, header,
				bone_matrices, weighted, texture_width, texture_height, half_float_uv, a ) ||
				!SoulnessStudioGeometry_Emit( &vertices[i1], model, header,
				bone_matrices, weighted, texture_width, texture_height, half_float_uv, b ) ||
				!SoulnessStudioGeometry_Emit( &vertices[i2], model, header,
				bone_matrices, weighted, texture_width, texture_height, half_float_uv, c ))
				return false;

			SoulnessStudioGeometry_BuildTangent( a, b, c );
			written += 3;
		}

		command_offset += count * sizeof( mstudiotrivert_t );
	}

	*output_count = written;
	return true;
}
