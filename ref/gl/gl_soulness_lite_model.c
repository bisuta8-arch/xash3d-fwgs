/*
 * gl_soulness_lite_model.c
 *
 * Bounds-checked GoldSrc MDL 10 model adapter.
 * It only exposes validated model records; animation and draw submission
 * are deliberately handled by separate Soulness Lite modules.
 */

#include "gl_local.h"
#include "gl_soulness_lite_model.h"

#include <math.h>

static qboolean SoulnessLiteModel_RangeValid( const soulness_lite_model_t *model, int offset, size_t count, size_t stride )
{
	size_t start;

	if( !model || !model->data || offset < 0 || !stride )
		return false;

	start = (size_t)offset;
	if( count && start < sizeof( studiohdr_t ) )
		return false;
	if( start > model->size )
		return false;
	if( count > ( model->size - start ) / stride )
		return false;

	return true;
}

qboolean SoulnessLiteModel_Init( soulness_lite_model_t *model, const void *data, size_t size )
{
	const studiohdr_t *header;

	if( !model )
		return false;

	memset( model, 0, sizeof( *model ) );

	if( !data || size < sizeof( studiohdr_t ) )
		return false;

	header = (const studiohdr_t *)data;

	if( header->ident != IDSTUDIOHEADER || header->version != STUDIO_VERSION )
		return false;
	if( header->length < (int32_t)sizeof( studiohdr_t ) || (size_t)header->length > size )
		return false;
	if( header->numbones < 0 || header->numbones > MAXSTUDIOBONES )
		return false;
	if( header->numbodyparts < 0 || header->numbodyparts > MAXSTUDIOBODYPARTS )
		return false;
	if( header->numtextures < 0 || header->numtextures > MAXSTUDIOSKINS )
		return false;

	model->data = (const byte *)data;
	model->size = (size_t)header->length;
	model->header = header;

	if( !SoulnessLiteModel_RangeValid( model, header->bodypartindex,
		header->numbodyparts, sizeof( mstudiobodyparts_t ) ))
	{
		memset( model, 0, sizeof( *model ) );
		return false;
	}

	return true;
}

const mstudiobodyparts_t *SoulnessLiteModel_GetBodyPart( const soulness_lite_model_t *model, int index )
{
	const mstudiobodyparts_t *bodyparts;

	if( !model || !model->header || index < 0 || index >= model->header->numbodyparts )
		return NULL;

	bodyparts = (const mstudiobodyparts_t *)( model->data + model->header->bodypartindex );
	return &bodyparts[index];
}

const mstudiomodel_t *SoulnessLiteModel_GetSubModel( const soulness_lite_model_t *model, const mstudiobodyparts_t *bodypart, int index )
{
	const mstudiomodel_t *submodels;

	if( !model || !bodypart || index < 0 || index >= bodypart->nummodels )
		return NULL;
	if( bodypart->nummodels < 0 || bodypart->nummodels > MAXSTUDIOMODELS )
		return NULL;
	if( !SoulnessLiteModel_RangeValid( model, bodypart->modelindex,
		bodypart->nummodels, sizeof( mstudiomodel_t ) ))
		return NULL;

	submodels = (const mstudiomodel_t *)( model->data + bodypart->modelindex );
	return &submodels[index];
}

const mstudiomesh_t *SoulnessLiteModel_GetMesh( const soulness_lite_model_t *model, const mstudiomodel_t *submodel, int index )
{
	const mstudiomesh_t *meshes;

	if( !model || !submodel || index < 0 || index >= submodel->nummesh )
		return NULL;
	if( submodel->nummesh < 0 || submodel->nummesh > MAXSTUDIOMESHES )
		return NULL;
	if( submodel->numverts < 0 || submodel->numverts > MAXSTUDIOVERTS )
		return NULL;
	if( submodel->numnorms < 0 || submodel->numnorms > MAXSTUDIOVERTS )
		return NULL;

	if( !SoulnessLiteModel_RangeValid( model, submodel->meshindex,
		submodel->nummesh, sizeof( mstudiomesh_t ) ))
		return NULL;
	if( !SoulnessLiteModel_RangeValid( model, submodel->vertindex,
		submodel->numverts, sizeof( vec3_t ) ))
		return NULL;
	if( !SoulnessLiteModel_RangeValid( model, submodel->normindex,
		submodel->numnorms, sizeof( vec3_t ) ))
		return NULL;
	if( !SoulnessLiteModel_RangeValid( model, submodel->vertinfoindex,
		submodel->numverts, sizeof( byte ) ))
		return NULL;
	if( !SoulnessLiteModel_RangeValid( model, submodel->norminfoindex,
		submodel->numnorms, sizeof( byte ) ))
		return NULL;

	meshes = (const mstudiomesh_t *)( model->data + submodel->meshindex );
	if( meshes[index].numtris < 0 )
		return NULL;

	/*
	 * GoldSrc mesh triangle data is a signed-short command stream, not a
	 * flat mstudiotrivert_t array. Decode and validate it in the geometry
	 * builder rather than guessing its size here.
	 */
	return &meshes[index];
}


/* Decode GoldSrc signed-short triangle strips (positive) and fans (negative). */
static qboolean SoulnessLiteModel_DecodeCommands( const soulness_lite_model_t *model,
	const mstudiomodel_t *submodel, const mstudiomesh_t *mesh,
	int texture_width, int texture_height, qboolean use_uv,
	soulness_lite_vertex_ref_t *output, size_t output_capacity, size_t *written )
{
	size_t offset, limit, total = 0;
	qboolean terminated = false;

	if( !model || !submodel || !mesh || !written || mesh->triindex < 0 ||
		texture_width <= 0 || texture_height <= 0 )
		return false;
	if( !SoulnessLiteModel_RangeValid( model, mesh->triindex, 1, sizeof( int16_t ) ))
		return false;

	offset = (size_t)mesh->triindex;
	limit = model->size;

	while( offset <= limit && limit - offset >= sizeof( int16_t ))
	{
		int16_t command;
		size_t vertices, i;

		memcpy( &command, model->data + offset, sizeof( command ));
		offset += sizeof( command );
		if( command == 0 ) { terminated = true; break; }

		vertices = (size_t)( command < 0 ? -(int)command : (int)command );
		if( vertices < 3 || vertices > MAXSTUDIOVERTS ||
			vertices > ( limit - offset ) / ( sizeof( int16_t ) * 4 ))
			return false;

		for( i = 0; i < vertices; ++i )
		{
			int16_t record[4];
			memcpy( record, model->data + offset + i * sizeof( record ), sizeof( record ));
			if( record[0] < 0 || record[0] >= submodel->numverts ||
				record[1] < 0 || record[1] >= submodel->numnorms )
				return false;
		}

		if( vertices - 2 > ( SIZE_MAX - total ) / 3 )
			return false;
		total += ( vertices - 2 ) * 3;
		if( output && total > output_capacity )
			return false;

		if( output )
		{
			for( i = 0; i < vertices - 2; ++i )
			{
				size_t indices[3];
				int k;

				if( command > 0 )
				{
					if( i & 1 ) { indices[0] = i + 1; indices[1] = i; indices[2] = i + 2; }
					else        { indices[0] = i; indices[1] = i + 1; indices[2] = i + 2; }
				}
				else
				{
					indices[0] = 0; indices[1] = i + 1; indices[2] = i + 2;
				}

				for( k = 0; k < 3; ++k )
				{
					int16_t record[4];
					soulness_lite_vertex_ref_t *dst = &output[total - ( vertices - 2 ) * 3 + i * 3 + k];
					memcpy( record, model->data + offset + indices[k] * sizeof( record ), sizeof( record ));
					dst->vertex_index = (uint16_t)record[0];
					dst->normal_index = (uint16_t)record[1];
					if( use_uv )
					{
						dst->texcoord[0] = (float)record[2] / (float)texture_width;
						dst->texcoord[1] = (float)record[3] / (float)texture_height;
					}
					else dst->texcoord[0] = dst->texcoord[1] = 0.0f;
				}
			}
		}
		offset += vertices * sizeof( int16_t ) * 4;
	}

	if( !terminated ) return false;
	*written = total;
	return true;
}

qboolean SoulnessLiteModel_DecodeMesh( const soulness_lite_model_t *model, const mstudiomodel_t *submodel,
	const mstudiomesh_t *mesh, int texture_width, int texture_height, qboolean use_uv,
	soulness_lite_vertex_ref_t *output, size_t output_capacity, size_t *output_count )
{
	size_t required = 0;
	if( !output_count ) return false;
	*output_count = 0;
	if( !SoulnessLiteModel_DecodeCommands( model, submodel, mesh, texture_width, texture_height,
		use_uv, NULL, 0, &required ))
		return false;
	if( !output ) { *output_count = required; return true; }
	if( output_capacity < required ) return false;
	return SoulnessLiteModel_DecodeCommands( model, submodel, mesh, texture_width, texture_height,
		use_uv, output, output_capacity, output_count );
}


/*
 * CPU skinning stage. GoldSrc v10 stores one byte-sized bone index per
 * source vertex and normal. The pose is deliberately supplied by the caller
 * so this module has no dependency on g_studio or the legacy renderer.
 */
qboolean SoulnessLiteModel_SkinMesh( const soulness_lite_model_t *model,
	const mstudiomodel_t *submodel, const soulness_lite_vertex_ref_t *vertices,
	size_t vertex_count, const float (*bone_matrices)[3][4], size_t bone_count,
	soulness_lite_skinned_vertex_t *output, size_t output_capacity )
{
	const vec3_t *source_positions, *source_normals;
	const byte *vertex_bones, *normal_bones;
	size_t i;

	if( !model || !model->header || !submodel || !vertices || !vertex_count ||
		!bone_matrices || !output || vertex_count > output_capacity || vertex_count % 3 != 0 )
		return false;

	if( model->header->numbones <= 0 || model->header->numbones > MAXSTUDIOBONES ||
		bone_count < (size_t)model->header->numbones )
		return false;

	/* Do not silently mis-skin models that use the extended weighted format. */
	if( ( (uint32_t)model->header->flags & STUDIO_HAS_BONEWEIGHTS ) != 0 )
		return false;

	if( submodel->numverts < 0 || submodel->numverts > MAXSTUDIOVERTS ||
		submodel->numnorms < 0 || submodel->numnorms > MAXSTUDIOVERTS )
		return false;

	if( !SoulnessLiteModel_RangeValid( model, submodel->vertindex,
		submodel->numverts, sizeof( vec3_t ) ) ||
		!SoulnessLiteModel_RangeValid( model, submodel->normindex,
		submodel->numnorms, sizeof( vec3_t ) ) ||
		!SoulnessLiteModel_RangeValid( model, submodel->vertinfoindex,
		submodel->numverts, sizeof( byte ) ) ||
		!SoulnessLiteModel_RangeValid( model, submodel->norminfoindex,
		submodel->numnorms, sizeof( byte ) ) )
		return false;

	source_positions = (const vec3_t *)( model->data + submodel->vertindex );
	source_normals = (const vec3_t *)( model->data + submodel->normindex );
	vertex_bones = model->data + submodel->vertinfoindex;
	normal_bones = model->data + submodel->norminfoindex;

	for( i = 0; i < vertex_count; i++ )
	{
		const soulness_lite_vertex_ref_t *ref = &vertices[i];
		soulness_lite_skinned_vertex_t *dst = &output[i];
		const float (*matrix)[4];
		const vec3_t *position, *normal;
		byte vertex_bone, normal_bone;
		float nx, ny, nz, length;

		if( ref->vertex_index >= submodel->numverts ||
			ref->normal_index >= submodel->numnorms )
			return false;

		vertex_bone = vertex_bones[ref->vertex_index];
		normal_bone = normal_bones[ref->normal_index];
		if( vertex_bone >= model->header->numbones ||
			normal_bone >= model->header->numbones )
			return false;

		position = &source_positions[ref->vertex_index];
		normal = &source_normals[ref->normal_index];
		matrix = bone_matrices[vertex_bone];

		dst->position[0] = matrix[0][0] * (*position)[0] + matrix[0][1] * (*position)[1] + matrix[0][2] * (*position)[2] + matrix[0][3];
		dst->position[1] = matrix[1][0] * (*position)[0] + matrix[1][1] * (*position)[1] + matrix[1][2] * (*position)[2] + matrix[1][3];
		dst->position[2] = matrix[2][0] * (*position)[0] + matrix[2][1] * (*position)[1] + matrix[2][2] * (*position)[2] + matrix[2][3];

		/* Normals use the rotation part of their own bone transform. */
		matrix = bone_matrices[normal_bone];
		nx = matrix[0][0] * (*normal)[0] + matrix[0][1] * (*normal)[1] + matrix[0][2] * (*normal)[2];
		ny = matrix[1][0] * (*normal)[0] + matrix[1][1] * (*normal)[1] + matrix[1][2] * (*normal)[2];
		nz = matrix[2][0] * (*normal)[0] + matrix[2][1] * (*normal)[1] + matrix[2][2] * (*normal)[2];

		length = nx * nx + ny * ny + nz * nz;
		if( length > 1.0e-20f )
		{
			float inverse_length = 1.0f / sqrtf( length );
			nx *= inverse_length;
			ny *= inverse_length;
			nz *= inverse_length;
		}
		else
		{
			nx = ny = 0.0f;
			nz = 1.0f;
		}

		dst->normal[0] = nx;
		dst->normal[1] = ny;
		dst->normal[2] = nz;
		dst->texcoord[0] = ref->texcoord[0];
		dst->texcoord[1] = ref->texcoord[1];
	}

	return true;
}
