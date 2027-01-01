/*
 * Independent Soulness Studio GLSL ES 1.00 shader interface.
 *
 * This shader is intentionally separate from gl_soulness_studio.c and the
 * legacy Studio draw path. The future independent draw backend must provide
 * the documented vertex attributes and bind material textures/uniforms.
 */
#ifndef SOULNESS_STUDIO_SHADER_H
#define SOULNESS_STUDIO_SHADER_H

#include "gl_local.h"

#if XASH_GL4ES
extern const char soulness_studio_vertex_shader[];
extern const char soulness_studio_fragment_shader[];

/* Attribute indices expected by the independent dynamic-VBO layout. */
enum
{
 SOULNESS_STUDIO_ATTR_POSITION = 0,
 SOULNESS_STUDIO_ATTR_NORMAL = 1,
 SOULNESS_STUDIO_ATTR_TEXCOORD = 2,
 SOULNESS_STUDIO_ATTR_TANGENT = 3,
 SOULNESS_STUDIO_ATTR_BITANGENT = 4,
 SOULNESS_STUDIO_ATTR_COLOR = 5
};
#endif

#endif /* SOULNESS_STUDIO_SHADER_H */
