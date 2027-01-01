/*
 * Independent Soulness Studio MDL mesh expansion and CPU skinning.
 */
#ifndef SOULNESS_STUDIO_GEOMETRY_H
#define SOULNESS_STUDIO_GEOMETRY_H

#include "gl_local.h"
#include "studio.h"

typedef struct soulness_studio_vertex_s
{
	vec3_t position;
	vec3_t normal;
	vec2_t texcoord;
	vec3_t tangent;
	vec3_t bitangent;
	vec4_t color;
} soulness_studio_vertex_t;

/*
 * Expand one GoldSrc mesh's triangle commands into non-indexed triangles.
 * The caller selects the bodypart submodel and resolved skin texture.
 * half_float_uv must be true when the resolved mesh texture has
 * STUDIO_NF_UV_COORDS set. bone_matrices contains model-space 3x4 transforms
 * for header->numbones. Vertex color is initialized to white.
 *
 * Returns false for malformed/out-of-range MDL data, unsupported/missing
 * skinning data, or insufficient output capacity. No renderer globals or
 * legacy Studio renderer state are accessed.
 */
qboolean SoulnessStudioGeometry_BuildMesh(
	const byte *studio_data, size_t data_size,
	const studiohdr_t *header, const mstudiomodel_t *model,
	int mesh_index, const float bone_matrices[][3][4],
	int texture_width, int texture_height, qboolean half_float_uv,
	soulness_studio_vertex_t *output, size_t output_capacity,
	size_t *output_count );

#endif /* SOULNESS_STUDIO_GEOMETRY_H */
