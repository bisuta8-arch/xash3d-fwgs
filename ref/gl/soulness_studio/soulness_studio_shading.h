/*
 * Independent Soulness Studio shading controls.
 *
 * These settings are consumed by the standalone Soulness Studio renderer.
 * They intentionally do not depend on the legacy Studio renderer state.
 */
#ifndef SOULNESS_STUDIO_SHADING_H
#define SOULNESS_STUDIO_SHADING_H

#include "gl_local.h"

typedef struct soulness_studio_shading_params_s
{
	qboolean enabled;
	float diffuse;
	float specular;
	float roughness;
	float metalness;
	float normal_strength;
	float ao_strength;
	float envmap_strength;
	float fresnel;
	float emissive;
} soulness_studio_shading_params_t;

/* Read and sanitize the current console settings for one model draw. */
void SoulnessStudioShading_GetParams( soulness_studio_shading_params_t *params );

#endif /* SOULNESS_STUDIO_SHADING_H */
