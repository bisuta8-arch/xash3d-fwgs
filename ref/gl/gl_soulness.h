#ifndef GL_SOULNESS_H
#define GL_SOULNESS_H

void GL_SoulnessInit( void );
void GL_SoulnessShutdown( void );
qboolean GL_SoulnessStudioBegin( const float *positions, const float *texcoords, const byte *colors, const float *normals, const float *tangents, const float *bitangents, const float *modelview, const float *projection );
void GL_SoulnessStudioEnd( void );

#endif /* GL_SOULNESS_H */
