#ifndef GL_SOULNESS_H
#define GL_SOULNESS_H

#if XASH_GL4ES
extern convar_t r_soulness_envmap;
extern convar_t r_soulness_fabric;
extern convar_t r_soulness_normal;
extern convar_t r_soulness_studio;
#endif

void GL_SoulnessInit( void );
void GL_SoulnessShutdown( void );
void GL_SoulnessLoadStudioMaterial( int base_texture, const char *modelname, const char *texturename );
void GL_SoulnessFreeStudioMaterial( int base_texture );
void GL_SoulnessCopyStudioMaterial( int source_texture, int destination_texture );
qboolean GL_SoulnessStudioBegin( int base_texture, const float *positions, const float *texcoords, const byte *colors, const float *normals, const float *tangents, const float *bitangents, const float *modelview, const float *projection );
void GL_SoulnessStudioEnd( void );

#endif /* GL_SOULNESS_H */
