/*
 * Independent Soulness Studio draw pipeline.
 *
 * Consumes already-skinned, triangle-expanded vertices. This module does
 * not decode MDL animation, access legacy Studio state, or install hooks.
 */
#ifndef SOULNESS_STUDIO_DRAW_H
#define SOULNESS_STUDIO_DRAW_H

#include "gl_local.h"
#include "soulness_studio_geometry.h"
#include "soulness_studio_buffer.h"

#if XASH_GL4ES

typedef struct soulness_studio_draw_s
{
	soulness_studio_buffer_t vertex_buffer;
} soulness_studio_draw_t;

typedef struct soulness_studio_draw_textures_s
{
	GLuint base;
	GLuint normal;
	GLuint roughness;
	GLuint metalness;
	GLuint ao;
	GLuint emissive;
	GLuint environment;
} soulness_studio_draw_textures_t;

typedef struct soulness_studio_draw_params_s
{
	const float *modelview;
	const float *projection;
		const float *view_to_world; /* column-major inverse view rotation */
soulness_studio_draw_textures_t textures;
	vec3_t light_direction;
	vec3_t light_color;
	vec3_t ambient_color;
	vec3_t emissive_color;
} soulness_studio_draw_params_t;

qboolean SoulnessStudioDraw_Init( soulness_studio_draw_t *draw, size_t initial_capacity );
void SoulnessStudioDraw_Shutdown( soulness_studio_draw_t *draw );
qboolean SoulnessStudioDraw_Draw(
	soulness_studio_draw_t *draw,
	const soulness_studio_vertex_t *vertices, size_t vertex_count,
	const soulness_studio_draw_params_t *params );

#endif /* XASH_GL4ES */
#endif /* SOULNESS_STUDIO_DRAW_H */
