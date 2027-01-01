/*
 * gl_soulness_lite_draw.h
 *
 * Independent OpenGL draw backend for Soulness Lite studio geometry.
 */
#ifndef GL_SOULNESS_LITE_DRAW_H
#define GL_SOULNESS_LITE_DRAW_H

#include "gl_soulness_lite_model.h"

/* Initialize the GLSL ES 1.00 / VBO backend after GL extensions are loaded. */
qboolean SoulnessLiteDraw_Init( void );
void SoulnessLiteDraw_Shutdown( void );

/*
 * Upload one CPU-skinned frame to a dynamic VBO and draw its mesh batches.
 * texture_ids maps MDL texture indices to engine GL texture numbers.
 * model_view and projection are column-major 4x4 matrices.
 */
qboolean SoulnessLiteDraw_Draw(
	const soulness_lite_skinned_vertex_t *vertices, size_t vertex_count,
	const soulness_lite_mesh_batch_t *batches, size_t batch_count,
	const int *texture_ids, size_t texture_count,
	const float model_view[16], const float projection[16] );

#endif /* GL_SOULNESS_LITE_DRAW_H */
