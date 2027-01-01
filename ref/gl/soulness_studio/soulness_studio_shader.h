/*
 * Independent Soulness Studio shader program lifecycle.
 */
#ifndef SOULNESS_STUDIO_SHADER_H
#define SOULNESS_STUDIO_SHADER_H

#include "gl_local.h"

#if XASH_GL4ES
#include "soulness_studio_shading.h"

typedef struct soulness_studio_shader_interface_s
{
 GLhandleARB program;
 GLint modelview;
 GLint projection;
 GLint view_to_world;
 GLint base_texture;
 GLint normal_map;
 GLint roughness_map;
 GLint metalness_map;
 GLint ao_map;
 GLint emissive_map;
 GLint env_map;
 GLint has_normal_map;
 GLint has_roughness_map;
 GLint has_metalness_map;
 GLint has_ao_map;
 GLint has_emissive_map;
 GLint has_env_map;
 GLint light_direction;
 GLint light_color;
 GLint ambient_color;
 GLint emissive_color;
 soulness_studio_shading_uniforms_t shading;
} soulness_studio_shader_interface_t;

extern const char soulness_studio_vertex_shader[];
extern const char soulness_studio_fragment_shader[];

enum
{
 SOULNESS_STUDIO_ATTR_POSITION = 0,
 SOULNESS_STUDIO_ATTR_NORMAL = 1,
 SOULNESS_STUDIO_ATTR_TEXCOORD = 2,
 SOULNESS_STUDIO_ATTR_TANGENT = 3,
 SOULNESS_STUDIO_ATTR_BITANGENT = 4,
 SOULNESS_STUDIO_ATTR_COLOR = 5
};

qboolean SoulnessStudioShader_Init( void );
void SoulnessStudioShader_Shutdown( void );
qboolean SoulnessStudioShader_IsReady( void );
GLhandleARB SoulnessStudioShader_GetProgram( void );
const soulness_studio_shader_interface_t *SoulnessStudioShader_GetInterface( void );
void SoulnessStudioShader_Bind( void );
void SoulnessStudioShader_UploadShading( void );
void SoulnessStudioShader_Unbind( void );
#endif

#endif /* SOULNESS_STUDIO_SHADER_H */
