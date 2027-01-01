/*
 * gl_soulness_studio.c
 *
 * Self-contained GLSL ES 1.00 Studio renderer. Owns Studio geometry expansion,
 * tangent basis generation, shader program, material maps and GL state.
 * It does not use the legacy DrawElements staging buffers.
 */
#include "gl_local.h"
#include "gl_soulness.h"
#include "studio.h"
#include "xash3d_mathlib.h"

#if XASH_GL4ES
CVAR_DEFINE_AUTO( r_soulness_envmap, "1", FCVAR_GLCONFIG, "enable Soulness environment mapping" );
CVAR_DEFINE_AUTO( r_soulness_fabric, "1", FCVAR_GLCONFIG, "enable Soulness fabric material effect" );
CVAR_DEFINE_AUTO( r_soulness_normal, "1", FCVAR_GLCONFIG, "enable Soulness normal mapping" );
CVAR_DEFINE_AUTO( r_soulness_studio, "0", FCVAR_GLCONFIG, "enable Soulness GLSL path for supported Studio meshes" );

static qboolean gl_soulness_initialized;
static GLhandleARB gl_soulness_program;
static GLint gl_soulness_modelview_location = -1, gl_soulness_projection_location = -1, gl_soulness_base_location = -1;
static GLint gl_soulness_normal_location = -1, gl_soulness_envmap_location = -1, gl_soulness_fabric_location = -1;
static GLint gl_soulness_has_normal_location = -1, gl_soulness_has_envmap_location = -1, gl_soulness_has_fabric_location = -1;
static GLint gl_soulness_use_normal_location = -1, gl_soulness_use_envmap_location = -1, gl_soulness_use_fabric_location = -1;
static GLint gl_soulness_attrib[6] = { -1, -1, -1, -1, -1, -1 };

/* Optional Studio material maps, indexed by the base GL texture ID. */
typedef struct soulness_studio_material_s
{
	int normal;
	int envmap;
	int fabric;
} soulness_studio_material_t;

static soulness_studio_material_t gl_soulness_studio_materials[MAX_TEXTURES];
static unsigned short gl_soulness_material_refs[MAX_TEXTURES];

static void GL_SoulnessReleaseMaterialTexture( int texnum )
{
	if( texnum <= 0 || texnum >= MAX_TEXTURES || !gl_soulness_material_refs[texnum] )
		return;
	if( --gl_soulness_material_refs[texnum] == 0 )
		GL_FreeTexture( texnum );
}

void GL_SoulnessStudioLoadMaterial( int base_texture, const char *modelname, const char *texturename )
{
	char path[256];
	const char *suffixes[3] = { "_normal.tga", "_envmap.tga", "_fabric.tga" };
	int *slots[3];
	int i;

	if( base_texture <= 0 || base_texture >= MAX_TEXTURES || !modelname || !texturename )
		return;

	slots[0] = &gl_soulness_studio_materials[base_texture].normal;
	slots[1] = &gl_soulness_studio_materials[base_texture].envmap;
	slots[2] = &gl_soulness_studio_materials[base_texture].fabric;

	for( i = 0; i < 3; i++ )
	{
		if( *slots[i] )
		{
			GL_SoulnessReleaseMaterialTexture( *slots[i] );
			*slots[i] = 0;
		}
		if( !R_SearchForTextureReplacement( path, sizeof( path ), modelname,
			"materials/%s/%s%s", modelname, texturename, suffixes[i] ))
			continue;
		*slots[i] = GL_LoadTexture( path, NULL, 0, 0 );
		if( *slots[i] > 0 && *slots[i] < MAX_TEXTURES && gl_soulness_material_refs[*slots[i]] < 65535 )
			gl_soulness_material_refs[*slots[i]]++;
	}
}

void GL_SoulnessStudioFreeMaterial( int base_texture )
{
	soulness_studio_material_t *material;

	if( base_texture <= 0 || base_texture >= MAX_TEXTURES )
		return;

	material = &gl_soulness_studio_materials[base_texture];
	GL_SoulnessReleaseMaterialTexture( material->normal );
	GL_SoulnessReleaseMaterialTexture( material->envmap );
	GL_SoulnessReleaseMaterialTexture( material->fabric );
	memset( material, 0, sizeof( *material ));
}

void GL_SoulnessStudioCopyMaterial( int source_texture, int destination_texture )
{
	soulness_studio_material_t *source, *destination;
	int maps[3];

	if( source_texture <= 0 || source_texture >= MAX_TEXTURES ||
		destination_texture <= 0 || destination_texture >= MAX_TEXTURES ||
		source_texture == destination_texture )
		return;

	source = &gl_soulness_studio_materials[source_texture];
	destination = &gl_soulness_studio_materials[destination_texture];
	GL_SoulnessStudioFreeMaterial( destination_texture );
	*destination = *source;

	maps[0] = destination->normal;
	maps[1] = destination->envmap;
	maps[2] = destination->fabric;
	for( int i = 0; i < 3; i++ )
	{
		int texnum = maps[i];
		if( texnum > 0 && texnum < MAX_TEXTURES && gl_soulness_material_refs[texnum] < 65535 )
			gl_soulness_material_refs[texnum]++;
	}
}

void GL_SoulnessCopyStudioMaterial( int source_texture, int destination_texture )
{
	GL_SoulnessStudioCopyMaterial( source_texture, destination_texture );
}

void GL_SoulnessFreeStudioMaterial( int base_texture )
{
	GL_SoulnessStudioFreeMaterial( base_texture );
}


/* GLSL ES 1.00 Studio material shader. Standalone shader files mirror it. */
static const GLcharARB gl_soulness_vertex_source[] =
	"#version 100\n"
	"attribute vec3 aPosition;\n"
	"attribute vec2 aTexCoord;\n"
	"attribute vec4 aColor;\n"
	"attribute vec3 aNormal;\n"
	"attribute vec3 aTangent;\n"
	"attribute vec3 aBitangent;\n"
	"uniform mat4 uModelView;\n"
	"uniform mat4 uProjection;\n"
	"varying vec2 vTexCoord;\n"
	"varying vec4 vColor;\n"
	"varying vec3 vNormal;\n"
	"varying vec3 vTangent;\n"
	"varying vec3 vBitangent;\n"
	"varying vec3 vViewDir;\n"
	"void main(void)\n"
	"{\n"
	"    vec4 eyePosition = uModelView * vec4(aPosition, 1.0);\n"
	"    vViewDir = -eyePosition.xyz;\n"
	"    gl_Position = uProjection * eyePosition;\n"
	"    vTexCoord = aTexCoord;\n"
	"    vColor = aColor;\n"
	"    vNormal = mat3(uModelView) * aNormal;\n"
	"    vTangent = mat3(uModelView) * aTangent;\n"
	"    vBitangent = mat3(uModelView) * aBitangent;\n"
	"}\n";

static const GLcharARB gl_soulness_fragment_source[] =
	"#version 100\n"
	"precision mediump float;\n"
	"uniform sampler2D uBaseTexture;\n"
	"uniform sampler2D uNormalMap;\n"
	"uniform sampler2D uEnvMap;\n"
	"uniform sampler2D uFabricMap;\n"
	"uniform float uHasNormal;\n"
	"uniform float uHasEnvMap;\n"
	"uniform float uHasFabric;\n"
	"uniform float uUseNormal;\n"
	"uniform float uUseEnvMap;\n"
	"uniform float uUseFabric;\n"
	"varying vec2 vTexCoord;\n"
	"varying vec4 vColor;\n"
	"varying vec3 vNormal;\n"
	"varying vec3 vTangent;\n"
	"varying vec3 vBitangent;\n"
	"varying vec3 vViewDir;\n"
	"void main(void)\n"
	"{\n"
	" vec4 base = texture2D(uBaseTexture, vTexCoord) * vColor;\n"
	" vec3 N = normalize(vNormal);\n"
	" if (uHasNormal > 0.5 && uUseNormal > 0.5) {\n"
	"  vec3 mapN = texture2D(uNormalMap, vTexCoord).xyz * 2.0 - 1.0;\n"
	"  mat3 tbn = mat3(normalize(vTangent), normalize(vBitangent), N);\n"
	"  N = normalize(tbn * mapN);\n"
	" }\n"
	" if (uHasFabric > 0.5 && uUseFabric > 0.5) {\n"
	"  vec3 fabric = texture2D(uFabricMap, vTexCoord).rgb;\n"
	"  float weave = 0.5 + 0.5 * sin(vTexCoord.x * 420.0) * sin(vTexCoord.y * 420.0);\n"
	"  base.rgb *= mix(vec3(0.88), fabric * (0.92 + weave * 0.08), 0.35);\n"
	" }\n"
	" if (uHasEnvMap > 0.5 && uUseEnvMap > 0.5) {\n"
	"  vec3 V = normalize(vViewDir);\n"
	"  vec3 R = reflect(-V, N);\n"
	"  vec2 envUV = vec2(atan(R.z, R.x) * 0.1591549 + 0.5, asin(clamp(R.y, -1.0, 1.0)) * 0.3183099 + 0.5);\n"
	"  vec3 env = texture2D(uEnvMap, envUV).rgb;\n"
	"  float fresnel = pow(1.0 - max(dot(N, V), 0.0), 5.0);\n"
	"  base.rgb = mix(base.rgb, env, clamp(0.12 + fresnel * 0.58, 0.0, 0.75));\n"
	" }\n"
	" gl_FragColor = base;\n"
	"}\n";

static void GL_SoulnessPrintObjectLog( GLhandleARB object, const char *label )
{
	GLint log_length = 0;
	GLsizei written = 0;
	char log[1024];

	pglGetObjectParameterivARB( object, GL_OBJECT_INFO_LOG_LENGTH_ARB, &log_length );
	if( log_length <= 1 )
		return;

	if( log_length > (GLint)sizeof( log ))
		log_length = sizeof( log );

	pglGetInfoLogARB( object, log_length, &written, log );
	if( written > 0 )
	{
		log[written < (GLsizei)sizeof( log ) ? written : sizeof( log ) - 1] = '\0';
		gEngfuncs.Con_Printf( "Soulness: %s log:\n%s\n", label, log );
	}
}

static GLhandleARB GL_SoulnessCompileShader( GLenum type, const GLcharARB *source, const char *label )
{
	GLhandleARB shader;
	GLint compiled = GL_FALSE;

	shader = pglCreateShaderObjectARB( type );
	if( !shader )
	{
		gEngfuncs.Con_Printf( "Soulness: could not create %s shader\n", label );
		return 0;
	}

	pglShaderSourceARB( shader, 1, &source, NULL );
	pglCompileShaderARB( shader );
	pglGetObjectParameterivARB( shader, GL_OBJECT_COMPILE_STATUS_ARB, &compiled );
	if( compiled != GL_TRUE )
	{
		GL_SoulnessPrintObjectLog( shader, label );
		pglDeleteObjectARB( shader );
		return 0;
	}

	return shader;
}

void GL_SoulnessStudioInit( void )
{
	GLhandleARB vertex_shader, fragment_shader;
	GLint linked = GL_FALSE;

	if( gl_soulness_initialized )
		return;

	if( GL_MaxTextureUnits() < 4 )
	{
		gEngfuncs.Con_Printf( "Soulness: four texture units are required; Studio effects disabled\n" );
		return;
	}

	if( !GL_Support( GL_SHADER_GLSL100_EXT ))
	{
		gEngfuncs.Con_Printf( "Soulness: GLSL ES 1.00 is unavailable; renderer features disabled\n" );
		return;
	}
#if !XASH_GL_STATIC
	if( !GL_Support( GL_SHADER_OBJECTS_EXT ))
	{
		gEngfuncs.Con_Printf( "Soulness: shader object functions are unavailable; renderer features disabled\n" );
		return;
	}
#endif

	vertex_shader = GL_SoulnessCompileShader( GL_VERTEX_SHADER_ARB, gl_soulness_vertex_source, "vertex shader" );
	if( !vertex_shader )
		return;

	fragment_shader = GL_SoulnessCompileShader( GL_FRAGMENT_SHADER_ARB, gl_soulness_fragment_source, "fragment shader" );
	if( !fragment_shader )
	{
		pglDeleteObjectARB( vertex_shader );
		return;
	}

	gl_soulness_program = pglCreateProgramObjectARB();
	if( !gl_soulness_program )
	{
		gEngfuncs.Con_Printf( "Soulness: could not create shader program\n" );
		pglDeleteObjectARB( vertex_shader );
		pglDeleteObjectARB( fragment_shader );
		return;
	}

	pglAttachObjectARB( gl_soulness_program, vertex_shader );
	pglAttachObjectARB( gl_soulness_program, fragment_shader );
	pglBindAttribLocationARB( gl_soulness_program, 0, "aPosition" );
	pglBindAttribLocationARB( gl_soulness_program, 1, "aTexCoord" );
	pglBindAttribLocationARB( gl_soulness_program, 2, "aColor" );
	pglBindAttribLocationARB( gl_soulness_program, 3, "aNormal" );
	pglBindAttribLocationARB( gl_soulness_program, 4, "aTangent" );
	pglBindAttribLocationARB( gl_soulness_program, 5, "aBitangent" );
	pglLinkProgramARB( gl_soulness_program );
	pglGetObjectParameterivARB( gl_soulness_program, GL_OBJECT_LINK_STATUS_ARB, &linked );

	/* The program retains its attached shaders after linking. */
	pglDeleteObjectARB( vertex_shader );
	pglDeleteObjectARB( fragment_shader );

	if( linked != GL_TRUE )
	{
		GL_SoulnessPrintObjectLog( gl_soulness_program, "program link" );
		pglDeleteObjectARB( gl_soulness_program );
		gl_soulness_program = 0;
		return;
	}

	gl_soulness_attrib[0] = pglGetAttribLocationARB( gl_soulness_program, "aPosition" );
	gl_soulness_attrib[1] = pglGetAttribLocationARB( gl_soulness_program, "aTexCoord" );
	gl_soulness_attrib[2] = pglGetAttribLocationARB( gl_soulness_program, "aColor" );
	gl_soulness_attrib[3] = pglGetAttribLocationARB( gl_soulness_program, "aNormal" );
	gl_soulness_attrib[4] = pglGetAttribLocationARB( gl_soulness_program, "aTangent" );
	gl_soulness_attrib[5] = pglGetAttribLocationARB( gl_soulness_program, "aBitangent" );
	gl_soulness_modelview_location = pglGetUniformLocationARB( gl_soulness_program, "uModelView" );
	gl_soulness_projection_location = pglGetUniformLocationARB( gl_soulness_program, "uProjection" );
	gl_soulness_base_location = pglGetUniformLocationARB( gl_soulness_program, "uBaseTexture" );
	gl_soulness_normal_location = pglGetUniformLocationARB( gl_soulness_program, "uNormalMap" );
	gl_soulness_envmap_location = pglGetUniformLocationARB( gl_soulness_program, "uEnvMap" );
	gl_soulness_fabric_location = pglGetUniformLocationARB( gl_soulness_program, "uFabricMap" );
	gl_soulness_has_normal_location = pglGetUniformLocationARB( gl_soulness_program, "uHasNormal" );
	gl_soulness_has_envmap_location = pglGetUniformLocationARB( gl_soulness_program, "uHasEnvMap" );
	gl_soulness_has_fabric_location = pglGetUniformLocationARB( gl_soulness_program, "uHasFabric" );
	gl_soulness_use_normal_location = pglGetUniformLocationARB( gl_soulness_program, "uUseNormal" );
	gl_soulness_use_envmap_location = pglGetUniformLocationARB( gl_soulness_program, "uUseEnvMap" );
	gl_soulness_use_fabric_location = pglGetUniformLocationARB( gl_soulness_program, "uUseFabric" );

	gl_soulness_initialized = true;
	gEngfuncs.Con_Printf( "Soulness: Android GL4ES foundation initialized (GLSL ES 1.00 program linked)\n" );
}

qboolean GL_SoulnessStudioBegin( int base_texture, const float *positions, const float *texcoords, const byte *colors,
	const float *normals, const float *tangents, const float *bitangents,
	const float *modelview, const float *projection )
{
	const GLint sizes[6] = { 3, 2, 4, 3, 3, 3 };
	const GLenum types[6] = { GL_FLOAT, GL_FLOAT, GL_UNSIGNED_BYTE, GL_FLOAT, GL_FLOAT, GL_FLOAT };
	const GLvoid *data[6] = { positions, texcoords, colors, normals, tangents, bitangents };
	int i;
	soulness_studio_material_t *material = ( base_texture > 0 && base_texture < MAX_TEXTURES ) ? &gl_soulness_studio_materials[base_texture] : NULL;

	if( !gl_soulness_initialized || !r_soulness_studio.value )
		return false;

	/*
	 * Studio arrays are client-memory pointers. The world VBO renderer may
	 * have left buffer bindings behind, in which case these pointers would
	 * be interpreted as offsets into a buffer instead of CPU addresses.
	 */
	pglBindBufferARB( GL_ARRAY_BUFFER_ARB, 0 );
	pglBindBufferARB( GL_ELEMENT_ARRAY_BUFFER_ARB, 0 );

	pglUseProgramObjectARB( gl_soulness_program );
	pglUniformMatrix4fvARB( gl_soulness_modelview_location, 1, GL_FALSE, modelview );
	pglUniformMatrix4fvARB( gl_soulness_projection_location, 1, GL_FALSE, projection );
	pglUniform1iARB( gl_soulness_base_location, 0 );
	pglUniform1iARB( gl_soulness_normal_location, 1 );
	pglUniform1iARB( gl_soulness_envmap_location, 2 );
	pglUniform1iARB( gl_soulness_fabric_location, 3 );
	pglUniform1fARB( gl_soulness_has_normal_location, material && material->normal ? 1.0f : 0.0f );
	pglUniform1fARB( gl_soulness_has_envmap_location, material && material->envmap ? 1.0f : 0.0f );
	pglUniform1fARB( gl_soulness_has_fabric_location, material && material->fabric ? 1.0f : 0.0f );
	pglUniform1fARB( gl_soulness_use_normal_location, r_soulness_normal.value ? 1.0f : 0.0f );
	pglUniform1fARB( gl_soulness_use_envmap_location, r_soulness_envmap.value ? 1.0f : 0.0f );
	pglUniform1fARB( gl_soulness_use_fabric_location, r_soulness_fabric.value ? 1.0f : 0.0f );
	GL_Bind( 1, material && material->normal ? material->normal : tr.defaultTexture );
	GL_Bind( 2, material && material->envmap ? material->envmap : tr.defaultTexture );
	GL_Bind( 3, material && material->fabric ? material->fabric : tr.defaultTexture );
	GL_Bind( 0, base_texture );

	for( i = 0; i < 6; i++ )
	{
		if( gl_soulness_attrib[i] < 0 )
			continue;
		pglEnableVertexAttribArrayARB( gl_soulness_attrib[i] );
		pglVertexAttribPointerARB( gl_soulness_attrib[i], sizes[i], types[i],
			i == 2 ? GL_TRUE : GL_FALSE, 0, data[i] );
	}
	return true;
}

void GL_SoulnessStudioEnd( void )
{
	int i;

	if( !gl_soulness_initialized )
		return;
	for( i = 0; i < 6; i++ )
	{
		if( gl_soulness_attrib[i] >= 0 )
			pglDisableVertexAttribArrayARB( gl_soulness_attrib[i] );
	}
	GL_SelectTexture( 3 );
	GL_CleanUpTextureUnits( 1 );
	GL_SelectTexture( 0 );

	/* Do not leak buffer bindings into the next renderer pass. */
	pglBindBufferARB( GL_ARRAY_BUFFER_ARB, 0 );
	pglBindBufferARB( GL_ELEMENT_ARRAY_BUFFER_ARB, 0 );
	pglUseProgramObjectARB( 0 );
}

void GL_SoulnessStudioShutdown( void )
{
	if( gl_soulness_program )
	{
		pglUseProgramObjectARB( 0 );
		pglDeleteObjectARB( gl_soulness_program );
		gl_soulness_program = 0;
	}

	memset( gl_soulness_attrib, -1, sizeof( gl_soulness_attrib ));
	gl_soulness_modelview_location = gl_soulness_projection_location = gl_soulness_base_location = -1;
	gl_soulness_normal_location = gl_soulness_envmap_location = gl_soulness_fabric_location = -1;
	gl_soulness_has_normal_location = gl_soulness_has_envmap_location = gl_soulness_has_fabric_location = -1;
	gl_soulness_use_normal_location = gl_soulness_use_envmap_location = gl_soulness_use_fabric_location = -1;
	gl_soulness_initialized = false;
}

#define SOULNESS_STUDIO_MAX_VERTS ( MAXSTUDIOVERTS * 6 )

typedef struct soulness_studio_source_vertex_s
{
	vec3_t position;
	vec3_t normal;
	vec2_t texcoord;
	byte color[4];
} soulness_studio_source_vertex_t;

static soulness_studio_source_vertex_t s_soulness_command[MAXSTUDIOVERTS];
static vec3_t s_soulness_positions[SOULNESS_STUDIO_MAX_VERTS];
static vec3_t s_soulness_normals[SOULNESS_STUDIO_MAX_VERTS];
static vec3_t s_soulness_tangents[SOULNESS_STUDIO_MAX_VERTS];
static vec3_t s_soulness_bitangents[SOULNESS_STUDIO_MAX_VERTS];
static vec2_t s_soulness_texcoords[SOULNESS_STUDIO_MAX_VERTS];
static byte s_soulness_colors[SOULNESS_STUDIO_MAX_VERTS][4];

static void GL_SoulnessStudioBuildBasis( unsigned int first, unsigned int count )
{
	unsigned int i;

	for( i = first; i + 2 < first + count; i += 3 )
	{
		vec3_t edge1, edge2, tangent, bitangent;
		float du1, dv1, du2, dv2, determinant;

		VectorSubtract( s_soulness_positions[i + 1], s_soulness_positions[i], edge1 );
		VectorSubtract( s_soulness_positions[i + 2], s_soulness_positions[i], edge2 );
		du1 = s_soulness_texcoords[i + 1][0] - s_soulness_texcoords[i][0];
		dv1 = s_soulness_texcoords[i + 1][1] - s_soulness_texcoords[i][1];
		du2 = s_soulness_texcoords[i + 2][0] - s_soulness_texcoords[i][0];
		dv2 = s_soulness_texcoords[i + 2][1] - s_soulness_texcoords[i][1];
		determinant = du1 * dv2 - du2 * dv1;

		if( determinant > -0.000001f && determinant < 0.000001f )
		{
			VectorSet( tangent, 1.0f, 0.0f, 0.0f );
			VectorSet( bitangent, 0.0f, 1.0f, 0.0f );
		}
		else
		{
			float invdet = 1.0f / determinant;
			VectorScale( edge1, dv2, tangent );
			VectorMA( tangent, -dv1, edge2, tangent );
			VectorScale( tangent, invdet, tangent );
			VectorScale( edge2, du1, bitangent );
			VectorMA( bitangent, -du2, edge1, bitangent );
			VectorScale( bitangent, invdet, bitangent );
		}

		{
			unsigned int j;
			for( j = 0; j < 3; j++ )
			{
				vec3_t normal, axis, t;

				VectorCopy( s_soulness_normals[i + j], normal );
				VectorNormalize( normal );
				VectorCopy( tangent, t );
				VectorMA( t, -DotProduct( t, normal ), normal, t );
				if( DotProduct( t, t ) < 0.000001f )
				{
					if( fabs( normal[2] ) < 0.999f )
						VectorSet( axis, 0.0f, 0.0f, 1.0f );
					else
						VectorSet( axis, 0.0f, 1.0f, 0.0f );
					CrossProduct( axis, normal, t );
				}
				VectorNormalize( t );
				VectorCopy( t, s_soulness_tangents[i + j] );
				CrossProduct( normal, t, axis );
				if( DotProduct( axis, bitangent ) < 0.0f )
					VectorScale( axis, -1.0f, axis );
				VectorCopy( axis, s_soulness_bitangents[i + j] );
				VectorNormalize( s_soulness_bitangents[i + j] );
				VectorCopy( normal, s_soulness_normals[i + j] );
			}
		}
	}
}

static void GL_SoulnessStudioEmitVertex( unsigned int output,
	const soulness_studio_source_vertex_t *source )
{
	VectorCopy( source->position, s_soulness_positions[output] );
	VectorCopy( source->normal, s_soulness_normals[output] );
	VectorClear( s_soulness_tangents[output] );
	VectorClear( s_soulness_bitangents[output] );
	s_soulness_texcoords[output][0] = source->texcoord[0];
	s_soulness_texcoords[output][1] = source->texcoord[1];
	memcpy( s_soulness_colors[output], source->color, sizeof( source->color ));
}

qboolean GL_SoulnessStudioDrawMesh( int base_texture, short *commands,
	vec3_t *source_normals, const vec3_t *positions, const vec3_t *normals,
	float s, float t, soulness_studio_color_callback_t color_callback,
	const float *modelview, const float *projection )
{
	unsigned int output = 0;

	if( !commands || !source_normals || !positions || !normals || !color_callback )
		return false;

	while( *commands )
	{
		int count = *commands++;
		qboolean fan = ( count < 0 );
		int i;

		if( fan )
			count = -count;
		if( count <= 0 || count > MAXSTUDIOVERTS )
			return false;

		for( i = 0; i < count; i++, commands += 4 )
		{
			soulness_studio_source_vertex_t *v = &s_soulness_command[i];
			if( commands[0] < 0 || commands[1] < 0 )
				return false;
			VectorCopy( positions[commands[0]], v->position );
			VectorCopy( normals[commands[1]], v->normal );
			v->texcoord[0] = commands[2] * s;
			v->texcoord[1] = commands[3] * t;
			color_callback( commands, source_normals, v->color );
		}

		for( i = 2; i < count; i++ )
		{
			const soulness_studio_source_vertex_t *a, *b, *c;
			if( output + 3 > SOULNESS_STUDIO_MAX_VERTS )
				return false;

			if( fan )
			{
				a = &s_soulness_command[0];
				b = &s_soulness_command[i - 1];
				c = &s_soulness_command[i];
			}
			else if( i & 1 )
			{
				a = &s_soulness_command[i - 1];
				b = &s_soulness_command[i - 2];
				c = &s_soulness_command[i];
			}
			else
			{
				a = &s_soulness_command[i - 2];
				b = &s_soulness_command[i - 1];
				c = &s_soulness_command[i];
			}

			GL_SoulnessStudioEmitVertex( output++, a );
			GL_SoulnessStudioEmitVertex( output++, b );
			GL_SoulnessStudioEmitVertex( output++, c );
		}
	}

	if( output == 0 )
		return false;

	GL_SoulnessStudioBuildBasis( 0, output );
	if( !GL_SoulnessStudioBegin( base_texture,
		(const float *)s_soulness_positions, (const float *)s_soulness_texcoords,
		(const byte *)s_soulness_colors, (const float *)s_soulness_normals,
		(const float *)s_soulness_tangents, (const float *)s_soulness_bitangents,
		modelview, projection ))
		return false;

	pglDrawArrays( GL_TRIANGLES, 0, (GLsizei)output );
	GL_SoulnessStudioEnd();
	return true;
}
#else
void GL_SoulnessStudioInit( void ) { }
void GL_SoulnessStudioShutdown( void ) { }
void GL_SoulnessStudioLoadMaterial( int base_texture, const char *modelname, const char *texturename ) { }
void GL_SoulnessStudioFreeMaterial( int base_texture ) { }
void GL_SoulnessStudioCopyMaterial( int source_texture, int destination_texture ) { }
void GL_SoulnessCopyStudioMaterial( int source_texture, int destination_texture ) { }
void GL_SoulnessFreeStudioMaterial( int base_texture ) { }
qboolean GL_SoulnessStudioBegin( int base_texture, const float *p, const float *t, const byte *c, const float *n, const float *a, const float *b, const float *m, const float *o ) { return false; }
void GL_SoulnessStudioEnd( void ) { }
qboolean GL_SoulnessStudioDrawMesh( int base_texture, short *commands,
 vec3_t *source_normals, const vec3_t *positions, const vec3_t *normals,
 float s, float t, soulness_studio_color_callback_t color_callback,
 const float *modelview, const float *projection )
{
 return false;
}
#endif
