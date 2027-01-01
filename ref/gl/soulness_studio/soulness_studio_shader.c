/*
 * soulness_studio_shader.c
 *
 * Standalone GLSL ES 3.20 shader source and program lifecycle. This module
 * owns only its program; geometry submission and texture loading belong to
 * the independent Studio backend.
 */
#include "soulness_studio_shader.h"

#if XASH_GL4ES
static soulness_studio_shader_interface_t s_shader;
static qboolean s_shader_ready;

static void SoulnessStudioShader_PrintLog( GLhandleARB object, const char *label )
{
 GLint length = 0;
 GLsizei written = 0;
 char log[1024];

 pglGetObjectParameterivARB( object, GL_OBJECT_INFO_LOG_LENGTH_ARB, &length );
 if( length <= 1 )
  return;
 if( length > (GLint)sizeof( log ))
  length = sizeof( log );
 pglGetInfoLogARB( object, length, &written, log );
 if( written > 0 )
 {
  log[written < (GLsizei)sizeof( log ) ? written : sizeof( log ) - 1] = '\0';
  gEngfuncs.Con_Printf( "Soulness Studio shader: %s log:\n%s\n", label, log );
 }
}

static GLhandleARB SoulnessStudioShader_Compile( GLenum type, const char *source, const char *label )
{
 GLhandleARB shader;
 GLint compiled = GL_FALSE;

 shader = pglCreateShaderObjectARB( type );
 if( !shader )
 {
  gEngfuncs.Con_Printf( "Soulness Studio shader: failed to create %s\n", label );
  return 0;
 }
 pglShaderSourceARB( shader, 1, (const GLcharARB **)&source, NULL );
 pglCompileShaderARB( shader );
 pglGetObjectParameterivARB( shader, GL_OBJECT_COMPILE_STATUS_ARB, &compiled );
 if( compiled != GL_TRUE )
 {
  SoulnessStudioShader_PrintLog( shader, label );
  pglDeleteObjectARB( shader );
  return 0;
 }
 return shader;
}

static void SoulnessStudioShader_ResetInterface( void )
{
 memset( &s_shader, 0, sizeof( s_shader ));
 s_shader.program = 0;
 s_shader.modelview = -1;
 s_shader.projection = -1;
 s_shader.view_to_world = -1;
 s_shader.base_texture = -1;
 s_shader.normal_map = -1;
 s_shader.roughness_map = -1;
 s_shader.metalness_map = -1;
 s_shader.ao_map = -1;
 s_shader.emissive_map = -1;
 s_shader.env_map = -1;
 s_shader.has_normal_map = -1;
 s_shader.has_roughness_map = -1;
 s_shader.has_metalness_map = -1;
 s_shader.has_ao_map = -1;
 s_shader.has_emissive_map = -1;
 s_shader.has_env_map = -1;
 s_shader.light_direction = -1;
 s_shader.light_color = -1;
 s_shader.ambient_color = -1;
 s_shader.emissive_color = -1;
 s_shader.shading.enabled = -1;
 s_shader.shading.diffuse = -1;
 s_shader.shading.specular = -1;
 s_shader.shading.roughness = -1;
 s_shader.shading.metalness = -1;
 s_shader.shading.normal_strength = -1;
 s_shader.shading.ao_strength = -1;
 s_shader.shading.envmap_strength = -1;
 s_shader.shading.fresnel = -1;
 s_shader.shading.emissive = -1;
}

qboolean SoulnessStudioShader_Init( void )
{
 GLhandleARB vertex_shader = 0;
 GLhandleARB fragment_shader = 0;
 GLint linked = GL_FALSE;

 if( s_shader_ready )
  return true;

 SoulnessStudioShader_ResetInterface();

 if( !glConfig.version_string ||
     Q_strnicmp( glConfig.version_string, "OpenGL ES", 9 ) ||
     glConfig.version_major < 3 ||
     ( glConfig.version_major == 3 && glConfig.version_minor < 2 ))
 {
  gEngfuncs.Con_Printf( "Soulness Studio shader: OpenGL ES 3.2 context is required (got %s)\n",
   glConfig.version_string ? glConfig.version_string : "unknown" );
  return false;
 }
#if !XASH_GL_STATIC
 if( !GL_Support( GL_SHADER_OBJECTS_EXT ))
 {
  gEngfuncs.Con_Printf( "Soulness Studio shader: shader object functions are unavailable\n" );
  return false;
 }
#endif

 vertex_shader = SoulnessStudioShader_Compile( GL_VERTEX_SHADER_ARB,
  soulness_studio_vertex_shader, "vertex" );
 if( !vertex_shader )
  return false;

 fragment_shader = SoulnessStudioShader_Compile( GL_FRAGMENT_SHADER_ARB,
  soulness_studio_fragment_shader, "fragment" );
 if( !fragment_shader )
 {
  pglDeleteObjectARB( vertex_shader );
  return false;
 }

 s_shader.program = pglCreateProgramObjectARB();
 if( !s_shader.program )
 {
  gEngfuncs.Con_Printf( "Soulness Studio shader: failed to create program\n" );
  pglDeleteObjectARB( vertex_shader );
  pglDeleteObjectARB( fragment_shader );
  return false;
 }

 pglAttachObjectARB( s_shader.program, vertex_shader );
 pglAttachObjectARB( s_shader.program, fragment_shader );
 pglBindAttribLocationARB( s_shader.program, SOULNESS_STUDIO_ATTR_POSITION, "aPosition" );
 pglBindAttribLocationARB( s_shader.program, SOULNESS_STUDIO_ATTR_NORMAL, "aNormal" );
 pglBindAttribLocationARB( s_shader.program, SOULNESS_STUDIO_ATTR_TEXCOORD, "aTexCoord" );
 pglBindAttribLocationARB( s_shader.program, SOULNESS_STUDIO_ATTR_TANGENT, "aTangent" );
 pglBindAttribLocationARB( s_shader.program, SOULNESS_STUDIO_ATTR_BITANGENT, "aBitangent" );
 pglBindAttribLocationARB( s_shader.program, SOULNESS_STUDIO_ATTR_COLOR, "aColor" );
 pglLinkProgramARB( s_shader.program );
 pglGetObjectParameterivARB( s_shader.program, GL_OBJECT_LINK_STATUS_ARB, &linked );

 pglDeleteObjectARB( vertex_shader );
 pglDeleteObjectARB( fragment_shader );

 if( linked != GL_TRUE )
 {
  SoulnessStudioShader_PrintLog( s_shader.program, "link" );
  pglDeleteObjectARB( s_shader.program );
  SoulnessStudioShader_ResetInterface();
  return false;
 }

 s_shader.modelview = pglGetUniformLocationARB( s_shader.program, "uModelView" );
 s_shader.projection = pglGetUniformLocationARB( s_shader.program, "uProjection" );
 s_shader.view_to_world = pglGetUniformLocationARB( s_shader.program, "uViewToWorld" );
 s_shader.base_texture = pglGetUniformLocationARB( s_shader.program, "uBaseTexture" );
 s_shader.normal_map = pglGetUniformLocationARB( s_shader.program, "uNormalMap" );
 s_shader.roughness_map = pglGetUniformLocationARB( s_shader.program, "uRoughnessMap" );
 s_shader.metalness_map = pglGetUniformLocationARB( s_shader.program, "uMetalnessMap" );
 s_shader.ao_map = pglGetUniformLocationARB( s_shader.program, "uAOMap" );
 s_shader.emissive_map = pglGetUniformLocationARB( s_shader.program, "uEmissiveMap" );
 s_shader.env_map = pglGetUniformLocationARB( s_shader.program, "uEnvMap" );
 s_shader.has_normal_map = pglGetUniformLocationARB( s_shader.program, "uHasNormalMap" );
 s_shader.has_roughness_map = pglGetUniformLocationARB( s_shader.program, "uHasRoughnessMap" );
 s_shader.has_metalness_map = pglGetUniformLocationARB( s_shader.program, "uHasMetalnessMap" );
 s_shader.has_ao_map = pglGetUniformLocationARB( s_shader.program, "uHasAOMap" );
 s_shader.has_emissive_map = pglGetUniformLocationARB( s_shader.program, "uHasEmissiveMap" );
 s_shader.has_env_map = pglGetUniformLocationARB( s_shader.program, "uHasEnvMap" );
 s_shader.light_direction = pglGetUniformLocationARB( s_shader.program, "uLightDirection" );
 s_shader.light_color = pglGetUniformLocationARB( s_shader.program, "uLightColor" );
 s_shader.ambient_color = pglGetUniformLocationARB( s_shader.program, "uAmbientColor" );
 s_shader.emissive_color = pglGetUniformLocationARB( s_shader.program, "uEmissiveColor" );
 SoulnessStudioShading_GetUniforms( (GLuint)s_shader.program, &s_shader.shading );

 s_shader_ready = true;
 gEngfuncs.Con_Printf( "Soulness Studio shader: independent GLSL ES 3.20 program linked\n" );
 return true;
}

void SoulnessStudioShader_Shutdown( void )
{
 if( s_shader.program )
 {
  pglUseProgramObjectARB( 0 );
  pglDeleteObjectARB( s_shader.program );
 }
 SoulnessStudioShader_ResetInterface();
 s_shader_ready = false;
}

qboolean SoulnessStudioShader_IsReady( void )
{
 return s_shader_ready;
}

GLhandleARB SoulnessStudioShader_GetProgram( void )
{
 return s_shader_ready ? s_shader.program : 0;
}

const soulness_studio_shader_interface_t *SoulnessStudioShader_GetInterface( void )
{
 return s_shader_ready ? &s_shader : NULL;
}

void SoulnessStudioShader_Bind( void )
{
 if( !s_shader_ready )
  return;
 pglUseProgramObjectARB( s_shader.program );
 if( s_shader.base_texture >= 0 ) pglUniform1iARB( s_shader.base_texture, 0 );
 if( s_shader.normal_map >= 0 ) pglUniform1iARB( s_shader.normal_map, 1 );
 if( s_shader.roughness_map >= 0 ) pglUniform1iARB( s_shader.roughness_map, 2 );
 if( s_shader.metalness_map >= 0 ) pglUniform1iARB( s_shader.metalness_map, 3 );
 if( s_shader.ao_map >= 0 ) pglUniform1iARB( s_shader.ao_map, 4 );
 if( s_shader.emissive_map >= 0 ) pglUniform1iARB( s_shader.emissive_map, 5 );
 if( s_shader.env_map >= 0 ) pglUniform1iARB( s_shader.env_map, 6 );
}

void SoulnessStudioShader_UploadShading( void )
{
 soulness_studio_shading_params_t params;
 if( !s_shader_ready )
  return;
 SoulnessStudioShading_GetParams( &params );
 SoulnessStudioShading_UploadUniforms( &s_shader.shading, &params );
}

void SoulnessStudioShader_Unbind( void )
{
 if( s_shader_ready )
  pglUseProgramObjectARB( 0 );
}
#endif

#if XASH_GL4ES
const char soulness_studio_vertex_shader[] =
 "#version 320 es\n"
 "precision highp float;\n"
 "in vec3 aPosition;\n"
 "in vec3 aNormal;\n"
 "in vec2 aTexCoord;\n"
 "in vec3 aTangent;\n"
 "in vec3 aBitangent;\n"
 "in vec4 aColor;\n"
 "uniform mat4 uModelView;\n"
 "uniform mat4 uProjection;\n"
 "uniform mat3 uViewToWorld;\n"
 "out vec2 vTexCoord;\n"
 "out vec4 vColor;\n"
 "out vec3 vViewPosition;\n"
 "out mat3 vTBN;\n"
 "void main(void)\n"
 "{\n"
 " vec4 viewPosition = uModelView * vec4(aPosition, 1.0);\n"
 " mat3 normalMatrix = mat3(uModelView);\n"
 " vec3 N = normalize(normalMatrix * aNormal);\n"
 " vec3 T = normalize(normalMatrix * aTangent);\n"
 " vec3 B = normalize(normalMatrix * aBitangent);\n"
 " T = normalize(T - N * dot(N, T));\n"
 " B = normalize(cross(N, T)) * sign(dot(cross(N, T), B));\n"
 " vTBN = mat3(T, B, N);\n"
 " vViewPosition = viewPosition.xyz;\n"
 " vTexCoord = aTexCoord;\n"
 " vColor = aColor;\n"
 " gl_Position = uProjection * viewPosition;\n"
 "}\n";

const char soulness_studio_fragment_shader[] =
 "#version 320 es\n"
 "precision mediump float;\n"
 "layout(location = 0) out vec4 fragColor;\n"
 "uniform sampler2D uBaseTexture;\n"
 "uniform sampler2D uNormalMap;\n"
 "uniform sampler2D uRoughnessMap;\n"
 "uniform sampler2D uMetalnessMap;\n"
 "uniform sampler2D uAOMap;\n"
 "uniform sampler2D uEmissiveMap;\n"
 "uniform samplerCube uEnvMap;\n"
 "uniform mat3 uViewToWorld;\n"
 "uniform float uHasNormalMap;\n"
 "uniform float uHasRoughnessMap;\n"
 "uniform float uHasMetalnessMap;\n"
 "uniform float uHasAOMap;\n"
 "uniform float uHasEmissiveMap;\n"
 "uniform float uHasEnvMap;\n"
 "uniform vec3 uLightDirection;\n"
 "uniform vec3 uLightColor;\n"
 "uniform vec3 uAmbientColor;\n"
 "uniform vec3 uEmissiveColor;\n"
 "uniform float uSoulnessShadingEnabled;\n"
 "uniform float uSoulnessDiffuse;\n"
 "uniform float uSoulnessSpecular;\n"
 "uniform float uSoulnessRoughness;\n"
 "uniform float uSoulnessMetalness;\n"
 "uniform float uSoulnessNormalStrength;\n"
 "uniform float uSoulnessAOStrength;\n"
 "uniform float uSoulnessEnvmapStrength;\n"
 "uniform float uSoulnessFresnel;\n"
 "uniform float uSoulnessEmissive;\n"
 "in vec2 vTexCoord;\n"
 "in vec4 vColor;\n"
 "in vec3 vViewPosition;\n"
 "in mat3 vTBN;\n"
 "void main(void)\n"
 "{\n"
 " vec4 base = texture(uBaseTexture, vTexCoord) * vColor;\n"
 " vec3 N = normalize(vTBN[2]);\n"
 " if (uHasNormalMap > 0.5) {\n"
 "  vec3 mapN = texture(uNormalMap, vTexCoord).xyz * 2.0 - 1.0;\n"
 "  mapN.xy *= uSoulnessNormalStrength;\n"
 "  N = normalize(vTBN * normalize(mapN));\n"
 " }\n"
 " vec3 L = normalize(uLightDirection);\n"
 " vec3 V = normalize(-vViewPosition);\n"
 " vec3 H = normalize(L + V);\n"
 " float ndotl = max(dot(N, L), 0.0);\n"
 " float roughSample = uHasRoughnessMap > 0.5 ? texture(uRoughnessMap, vTexCoord).r : 0.5;\n"
 " float metalSample = uHasMetalnessMap > 0.5 ? texture(uMetalnessMap, vTexCoord).r : 0.0;\n"
 " float aoSample = uHasAOMap > 0.5 ? texture(uAOMap, vTexCoord).r : 1.0;\n"
 " float roughness = clamp(roughSample * uSoulnessRoughness, 0.04, 1.0);\n"
 " float metalness = clamp(metalSample * uSoulnessMetalness, 0.0, 1.0);\n"
 " float ao = mix(1.0, aoSample, clamp(uSoulnessAOStrength, 0.0, 1.0));\n"
 " float specPower = mix(128.0, 4.0, roughness);\n"
 " float specTerm = pow(max(dot(N, H), 0.0), specPower) * uSoulnessSpecular;\n"
 " vec3 f0 = mix(vec3(0.04), base.rgb, metalness);\n"
 " vec3 diffuse = base.rgb * uLightColor * ndotl * uSoulnessDiffuse * (1.0 - metalness);\n"
 " vec3 specular = f0 * uLightColor * specTerm;\n"
 " vec3 color = (uAmbientColor * base.rgb + diffuse + specular) * ao;\n"
 " if (uHasEnvMap > 0.5) {\n"
 "  vec3 reflectedView = reflect(-V, N);\n"
 "  vec3 reflectedWorld = normalize(uViewToWorld * reflectedView);\n"
 "  vec3 axisA = normalize(abs(reflectedWorld.y) < 0.9 ? cross(reflectedWorld, vec3(0.0, 1.0, 0.0)) : cross(reflectedWorld, vec3(1.0, 0.0, 0.0)));\n"
 "  vec3 axisB = normalize(cross(reflectedWorld, axisA));\n"
 "  float spread = roughness * roughness * 0.30;\n"
 "  vec3 env = texture(uEnvMap, reflectedWorld).rgb * 0.40;\n"
 "  env += texture(uEnvMap, normalize(reflectedWorld + axisA * spread)).rgb * 0.15;\n"
 "  env += texture(uEnvMap, normalize(reflectedWorld - axisA * spread)).rgb * 0.15;\n"
 "  env += texture(uEnvMap, normalize(reflectedWorld + axisB * spread)).rgb * 0.15;\n"
 "  env += texture(uEnvMap, normalize(reflectedWorld - axisB * spread)).rgb * 0.15;\n"
 "  float fresnel = pow(1.0 - max(dot(N, V), 0.0), 5.0) * uSoulnessFresnel;\n"
 "  vec3 envFresnel = mix(f0, vec3(1.0), clamp(fresnel, 0.0, 1.0));\n"
 "  color += env * envFresnel * uSoulnessEnvmapStrength;\n"
 " }\n"
 " if (uHasEmissiveMap > 0.5)\n"
 "  color += texture(uEmissiveMap, vTexCoord).rgb * uEmissiveColor * uSoulnessEmissive;\n"
 " if (uSoulnessShadingEnabled < 0.5) color = base.rgb;\n"
 " fragColor = vec4(color, base.a);\n"
 "}\n";
#endif
