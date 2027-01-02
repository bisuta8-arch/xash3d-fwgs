#ifndef GL_SOULNESS_H
#define GL_SOULNESS_H

#if XASH_GL4ES
extern convar_t r_soulness_envmap;
extern convar_t r_soulness_fabric;
extern convar_t r_soulness_fabric_strength;
extern convar_t r_soulness_normal;
extern convar_t r_soulness_studio;
#endif

void GL_SoulnessStudioInit( void );
void GL_SoulnessStudioShutdown( void );
void GL_SoulnessStudioLoadMaterial( int base_texture, const char *modelname, const char *texturename );
void GL_SoulnessStudioFreeMaterial( int base_texture );
void GL_SoulnessStudioCopyMaterial( int source_texture, int destination_texture );
/* Names used by the renderer interface callback table. */
void GL_SoulnessCopyStudioMaterial( int source_texture, int destination_texture );
void GL_SoulnessFreeStudioMaterial( int base_texture );
typedef void (*soulness_studio_color_callback_t)( const short *commands, vec3_t *source_normals, byte *color );
qboolean GL_SoulnessStudioDrawMesh( int base_texture, short *commands, vec3_t *source_normals, const vec3_t *positions, const vec3_t *normals, float s, float t, soulness_studio_color_callback_t color_callback, const float *modelview, const float *projection );
qboolean GL_SoulnessStudioBegin( int base_texture, const float *positions, const float *texcoords, const byte *colors, const float *normals, const float *tangents, const float *bitangents, const float *modelview, const float *projection );
void GL_SoulnessStudioEnd( void );

#endif /* GL_SOULNESS_H */
