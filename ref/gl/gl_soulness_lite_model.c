/*
 * gl_soulness_lite_model.c
 *
 * Bounds-checked GoldSrc MDL 10 model adapter.
 * It only exposes validated model records; animation and draw submission
 * are deliberately handled by separate Soulness Lite modules.
 */

#include "gl_local.h"
#include "gl_soulness_lite_model.h"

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
