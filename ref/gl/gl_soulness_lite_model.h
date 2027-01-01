/*
 * gl_soulness_lite_model.h
 *
 * Independent, bounds-checked access to GoldSrc studio model geometry.
 * This module does not depend on the legacy studio renderer.
 */
#ifndef GL_SOULNESS_LITE_MODEL_H
#define GL_SOULNESS_LITE_MODEL_H

#include <stddef.h>
#include "studio.h"

typedef struct soulness_lite_vertex_ref_s
{
	uint16_t vertex_index;
	uint16_t normal_index;
	float texcoord[2];
} soulness_lite_vertex_ref_t;

typedef struct soulness_lite_model_s
{
	const byte *data;
	size_t size;
	const studiohdr_t *header;
} soulness_lite_model_t;

qboolean SoulnessLiteModel_Init( soulness_lite_model_t *model, const void *data, size_t size );
const mstudiobodyparts_t *SoulnessLiteModel_GetBodyPart( const soulness_lite_model_t *model, int index );
const mstudiomodel_t *SoulnessLiteModel_GetSubModel( const soulness_lite_model_t *model, const mstudiobodyparts_t *bodypart, int index );
const mstudiomesh_t *SoulnessLiteModel_GetMesh( const soulness_lite_model_t *model, const mstudiomodel_t *submodel, int index );
qboolean SoulnessLiteModel_DecodeMesh( const soulness_lite_model_t *model, const mstudiomodel_t *submodel,
	const mstudiomesh_t *mesh, int texture_width, int texture_height, qboolean use_uv,
	soulness_lite_vertex_ref_t *output, size_t output_capacity, size_t *output_count );


typedef struct soulness_lite_skinned_vertex_s
{
	float position[3];
	float normal[3];
	float texcoord[2];
} soulness_lite_skinned_vertex_t;

/*
 * Build a triangle-list vertex stream using caller-supplied bone matrices.
 * Matrices are rigid 3x4 transforms in model space. Weighted-bone MDLs are
 * rejected until their extended blend records are implemented.
 */
qboolean SoulnessLiteModel_SkinMesh( const soulness_lite_model_t *model,
	const mstudiomodel_t *submodel, const soulness_lite_vertex_ref_t *vertices,
	size_t vertex_count, const float (*bone_matrices)[3][4], size_t bone_count,
	soulness_lite_skinned_vertex_t *output, size_t output_capacity );

#endif /* GL_SOULNESS_LITE_MODEL_H */
