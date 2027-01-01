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

#if XASH_GL4ES
extern convar_t r_soulness_shading;
extern convar_t r_soulness_diffuse;
extern convar_t r_soulness_specular;
extern convar_t r_soulness_roughness;
extern convar_t r_soulness_metalness;
extern convar_t r_soulness_normal_strength;
extern convar_t r_soulness_ao_strength;
extern convar_t r_soulness_envmap_strength;
extern convar_t r_soulness_fresnel;
extern convar_t r_soulness_emissive;

typedef struct soulness_studio_shading_uniforms_s
{
	GLint enabled;
	GLint diffuse;
	GLint specular;
	GLint roughness;
	GLint metalness;
	GLint normal_strength;
	GLint ao_strength;
	GLint envmap_strength;
	GLint fresnel;
	GLint emissive;
} soulness_studio_shading_uniforms_t;

/*
 * Resolve the Soulness-specific uniform names in the independent program.
 * The caller must bind that program before calling UploadUniforms().
 */
void SoulnessStudioShading_GetUniforms( GLuint program, soulness_studio_shading_uniforms_t *uniforms );
void SoulnessStudioShading_UploadUniforms( const soulness_studio_shading_uniforms_t *uniforms,
	const soulness_studio_shading_params_t *params );
#endif

/* Read and sanitize the current console settings for one model draw. */
void SoulnessStudioShading_GetParams( soulness_studio_shading_params_t *params );

#endif /* SOULNESS_STUDIO_SHADING_H */
