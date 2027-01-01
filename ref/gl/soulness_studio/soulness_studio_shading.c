/*
 * soulness_studio_shading.c
 *
 * Runtime shading controls and uniform upload helpers for the independent
 * Soulness Studio renderer. No legacy Studio renderer globals or callbacks.
 */
#include "soulness_studio_shading.h"

#if XASH_GL4ES
CVAR_DEFINE_AUTO( r_soulness_shading, "1", FCVAR_GLCONFIG, "enable Soulness Studio material shading" );
CVAR_DEFINE_AUTO( r_soulness_diffuse, "1.0", FCVAR_GLCONFIG, "Soulness Studio diffuse lighting scale" );
CVAR_DEFINE_AUTO( r_soulness_specular, "1.0", FCVAR_GLCONFIG, "Soulness Studio specular intensity" );
CVAR_DEFINE_AUTO( r_soulness_roughness, "1.0", FCVAR_GLCONFIG, "Soulness Studio roughness multiplier" );
CVAR_DEFINE_AUTO( r_soulness_metalness, "1.0", FCVAR_GLCONFIG, "Soulness Studio metalness multiplier" );
CVAR_DEFINE_AUTO( r_soulness_normal_strength, "1.0", FCVAR_GLCONFIG, "Soulness Studio normal map strength" );
CVAR_DEFINE_AUTO( r_soulness_ao_strength, "1.0", FCVAR_GLCONFIG, "Soulness Studio ambient occlusion strength" );
CVAR_DEFINE_AUTO( r_soulness_envmap_strength, "1.0", FCVAR_GLCONFIG, "Soulness Studio environment map intensity" );
CVAR_DEFINE_AUTO( r_soulness_fresnel, "1.0", FCVAR_GLCONFIG, "Soulness Studio Fresnel intensity" );
CVAR_DEFINE_AUTO( r_soulness_emissive, "1.0", FCVAR_GLCONFIG, "Soulness Studio emissive intensity" );

static float SoulnessStudioShading_Clamp( float value, float minimum, float maximum )
{
	if( value < minimum )
		return minimum;
	if( value > maximum )
		return maximum;
	return value;
}

void SoulnessStudioShading_GetUniforms( GLuint program, soulness_studio_shading_uniforms_t *uniforms )
{
	if( !uniforms )
		return;

	uniforms->enabled = pglGetUniformLocationARB( program, "uSoulnessShadingEnabled" );
	uniforms->diffuse = pglGetUniformLocationARB( program, "uSoulnessDiffuse" );
	uniforms->specular = pglGetUniformLocationARB( program, "uSoulnessSpecular" );
	uniforms->roughness = pglGetUniformLocationARB( program, "uSoulnessRoughness" );
	uniforms->metalness = pglGetUniformLocationARB( program, "uSoulnessMetalness" );
	uniforms->normal_strength = pglGetUniformLocationARB( program, "uSoulnessNormalStrength" );
	uniforms->ao_strength = pglGetUniformLocationARB( program, "uSoulnessAOStrength" );
	uniforms->envmap_strength = pglGetUniformLocationARB( program, "uSoulnessEnvmapStrength" );
	uniforms->fresnel = pglGetUniformLocationARB( program, "uSoulnessFresnel" );
	uniforms->emissive = pglGetUniformLocationARB( program, "uSoulnessEmissive" );
}

void SoulnessStudioShading_UploadUniforms( const soulness_studio_shading_uniforms_t *uniforms,
	const soulness_studio_shading_params_t *params )
{
	if( !uniforms || !params )
		return;

	if( uniforms->enabled >= 0 )
		pglUniform1fARB( uniforms->enabled, params->enabled ? 1.0f : 0.0f );
	if( uniforms->diffuse >= 0 )
		pglUniform1fARB( uniforms->diffuse, params->diffuse );
	if( uniforms->specular >= 0 )
		pglUniform1fARB( uniforms->specular, params->specular );
	if( uniforms->roughness >= 0 )
		pglUniform1fARB( uniforms->roughness, params->roughness );
	if( uniforms->metalness >= 0 )
		pglUniform1fARB( uniforms->metalness, params->metalness );
	if( uniforms->normal_strength >= 0 )
		pglUniform1fARB( uniforms->normal_strength, params->normal_strength );
	if( uniforms->ao_strength >= 0 )
		pglUniform1fARB( uniforms->ao_strength, params->ao_strength );
	if( uniforms->envmap_strength >= 0 )
		pglUniform1fARB( uniforms->envmap_strength, params->envmap_strength );
	if( uniforms->fresnel >= 0 )
		pglUniform1fARB( uniforms->fresnel, params->fresnel );
	if( uniforms->emissive >= 0 )
		pglUniform1fARB( uniforms->emissive, params->emissive );
}
#endif

void SoulnessStudioShading_GetParams( soulness_studio_shading_params_t *params )
{
	if( !params )
		return;

	memset( params, 0, sizeof( *params ));

#if XASH_GL4ES
	params->enabled = r_soulness_shading.value != 0.0f;
	params->diffuse = SoulnessStudioShading_Clamp( r_soulness_diffuse.value, 0.0f, 4.0f );
	params->specular = SoulnessStudioShading_Clamp( r_soulness_specular.value, 0.0f, 4.0f );
	params->roughness = SoulnessStudioShading_Clamp( r_soulness_roughness.value, 0.0f, 4.0f );
	params->metalness = SoulnessStudioShading_Clamp( r_soulness_metalness.value, 0.0f, 4.0f );
	params->normal_strength = SoulnessStudioShading_Clamp( r_soulness_normal_strength.value, 0.0f, 4.0f );
	params->ao_strength = SoulnessStudioShading_Clamp( r_soulness_ao_strength.value, 0.0f, 4.0f );
	params->envmap_strength = SoulnessStudioShading_Clamp( r_soulness_envmap_strength.value, 0.0f, 4.0f );
	params->fresnel = SoulnessStudioShading_Clamp( r_soulness_fresnel.value, 0.0f, 4.0f );
	params->emissive = SoulnessStudioShading_Clamp( r_soulness_emissive.value, 0.0f, 4.0f );
#endif
}
