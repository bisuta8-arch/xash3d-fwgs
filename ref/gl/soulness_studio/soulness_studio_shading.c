/*
 * soulness_studio_shading.c
 *
 * Runtime shading controls for the independent Soulness Studio renderer.
 * No legacy Studio renderer globals or callbacks are used here.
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
