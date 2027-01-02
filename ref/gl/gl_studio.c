/*
gl_studio.c - studio model renderer
Copyright (C) 2010 Uncle Mike

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "gl_local.h"
#include "xash3d_mathlib.h"
#include "const.h"
#include "r_studioint.h"
#include "triangleapi.h"
#include "studio.h"
#include "pm_local.h"

/* ARB_vertex_shader enum; keep builds working with older GL headers. */
#ifndef GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS_ARB
#define GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS_ARB 0x8B4C
#endif


#define EVENT_CLIENT	5000	// less than this value it's a server-side studio events
#define MAX_LOCALLIGHTS	4

typedef struct
{
	char		name[MAX_OSPATH];
	char		modelname[MAX_OSPATH];
	model_t		*model;
} player_model_t;

// never gonna change, just shut up const warning
CVAR_DEFINE_AUTO( r_shadows, "0", 0, "draw ugly shadows" );
CVAR_DEFINE_AUTO( r_soulness_fabric, "1", FCVAR_GLCONFIG, "enable tactile fabric shading for studio models" );
CVAR_DEFINE_AUTO( r_lighting_environment, "1", FCVAR_GLCONFIG, "use BSP environment lighting for first-person studio models" );
CVAR_DEFINE_AUTO( r_soulness_fabric_type, "-1", FCVAR_GLCONFIG, "fabric profile override: -1 uses each fabric map, 0 cotton, 1 wool, 2 silk, 3 denim, 4 leather, 5 synthetic, 6 knit" );
CVAR_DEFINE_AUTO( r_soulness_fabric_intensity, "1", FCVAR_GLCONFIG, "fabric surface effect intensity" );
CVAR_DEFINE_AUTO( r_soulness_fabric_strength, "1", FCVAR_GLCONFIG, "overall Soulness fabric material strength (0-2)" );
CVAR_DEFINE_AUTO( r_soulness_fabric_detail, "1", FCVAR_GLCONFIG, "fabric weave microdetail intensity" );
CVAR_DEFINE_AUTO( r_soulness_fabric_sheen, "1", FCVAR_GLCONFIG, "fabric anisotropic sheen intensity" );
CVAR_DEFINE_AUTO( r_soulness_fabric_sss, "0.35", FCVAR_GLCONFIG, "fabric soft back-scattering intensity" );
CVAR_DEFINE_AUTO( r_soulness_fabric_wind, "0.25", FCVAR_GLCONFIG, "animated fabric fold response to wind" );
CVAR_DEFINE_AUTO( r_soulness_fabric_wind_speed, "1", FCVAR_GLCONFIG, "fabric wind animation speed" );
CVAR_DEFINE_AUTO( r_soulness_fabric_motion, "0.25", FCVAR_GLCONFIG, "additional fabric motion and fold intensity" );
CVAR_DEFINE_AUTO( r_soulness_fabric_water, "0", FCVAR_GLCONFIG, "fabric wetness response from 0 dry to 1 soaked" );
CVAR_DEFINE_AUTO( r_soulness_fabric_deform, "1", FCVAR_GLCONFIG, "enable GPU vertex deformation for fabric studio meshes" );
CVAR_DEFINE_AUTO( r_soulness_fabric_amplitude, "0.35", FCVAR_GLCONFIG, "maximum fabric vertex displacement in model units" );
CVAR_DEFINE_AUTO( r_soulness_reflection_flatshade, "0", FCVAR_GLCONFIG, "additional reflections on flat-shaded studio surfaces (0 off, 1 normal, 2 strong)" );

static const vec3_t hullcolor[8] =
{
{ 1.0f, 1.0f, 1.0f },
{ 1.0f, 0.5f, 0.5f },
{ 0.5f, 1.0f, 0.5f },
{ 1.0f, 1.0f, 0.5f },
{ 0.5f, 0.5f, 1.0f },
{ 1.0f, 0.5f, 1.0f },
{ 0.5f, 1.0f, 1.0f },
{ 1.0f, 1.0f, 1.0f },
};

typedef struct sortedmesh_s
{
	mstudiomesh_t	*mesh;
	int		flags;			// face flags
} sortedmesh_t;

typedef struct
{
	double		time;
	double		frametime;
	int		framecount;		// studio framecount
	qboolean		interpolate;
	int		rendermode;
	float		blend;			// blend value

	// bones
	matrix3x4		rotationmatrix;
	matrix3x4		bonestransform[MAXSTUDIOBONES];
	matrix3x4		lighttransform[MAXSTUDIOBONES];

	// boneweighting stuff
	matrix3x4		worldtransform[MAXSTUDIOBONES];

	// cached bones
	matrix3x4		cached_bonestransform[MAXSTUDIOBONES];
	matrix3x4		cached_lighttransform[MAXSTUDIOBONES];
	char		cached_bonenames[MAXSTUDIOBONES][32];
	int		cached_numbones;		// number of bones in cache

	sortedmesh_t	meshes[MAXSTUDIOMESHES];	// sorted meshes
	vec3_t		verts[MAXSTUDIOVERTS];
	vec3_t		norms[MAXSTUDIOVERTS];

	// lighting state
	float		ambientlight;
	float		shadelight;
	vec3_t		lightvec;			// averaging light direction
	vec3_t		lightspot;		// shadow spot
	vec3_t		lightcolor;		// averaging lightcolor
	vec3_t		blightvec[MAXSTUDIOBONES];	// bone light vecs
	vec3_t		lightvalues[MAXSTUDIOVERTS];	// precomputed lightvalues per each shared vertex of submodel

	// chrome stuff
	vec3_t		chrome_origin;
	vec2_t		chrome[MAXSTUDIOVERTS];	// texture coords for surface normals
	vec3_t		chromeright[MAXSTUDIOBONES];	// chrome vector "right" in bone reference frames
	vec3_t		chromeup[MAXSTUDIOBONES];	// chrome vector "up" in bone reference frames
	int		chromeage[MAXSTUDIOBONES];	// last time chrome vectors were updated

	// glowshell stuff
	int		normaltable[MAXSTUDIOVERTS];	// glowshell uses this

	// elights cache
	int		numlocallights;
	int		lightage[MAXSTUDIOBONES];
	dlight_t		*locallight[MAX_LOCALLIGHTS];
	int		locallightcolor[MAX_LOCALLIGHTS][3];
	vec4_t		lightpos[MAXSTUDIOVERTS][MAX_LOCALLIGHTS];
	vec3_t		lightbonepos[MAXSTUDIOBONES][MAX_LOCALLIGHTS];
	float		locallightR2[MAX_LOCALLIGHTS];

	// playermodels
	player_model_t  player_models[MAX_CLIENTS];

	// drawelements renderer
	vec3_t			arrayverts[MAXSTUDIOVERTS];
	vec3_t		arraynorms[MAXSTUDIOVERTS];
	vec2_t			arraycoord[MAXSTUDIOVERTS];
	unsigned short	arrayelems[MAXSTUDIOVERTS*6];
	GLubyte			arraycolor[MAXSTUDIOVERTS][4];
	uint			numverts;
	uint			numelems;
} studio_draw_state_t;

// studio-related cvars
CVAR_DEFINE_AUTO( r_studio_sort_textures, "0", FCVAR_GLCONFIG, "change draw order for additive meshes" );
CVAR_DEFINE_AUTO( r_studio_drawelements, "1", FCVAR_GLCONFIG, "use glDrawElements for studiomodels" );
CVAR_DEFINE_AUTO( r_studio_builtin_renderer, "0", 0, "use built-in studio model renderer instead of the one provided by client library (debugging)" );
static cvar_t			*cl_righthand = NULL;

static r_studio_interface_t	*pStudioDraw;
static studio_draw_state_t	g_studio;		// global studio state

// global variables
static qboolean m_fDoRemap;
static mstudiomodel_t *m_pSubModel;
static mstudiobodyparts_t *m_pBodyPart;
static player_info_t *m_pPlayerInfo;
static studiohdr_t *m_pStudioHeader;
static float m_flGaitMovement;
static int g_nTopColor, g_nBottomColor;	// remap colors
static int g_nFaceFlags, g_nForceFaceFlags;

#ifndef GL_CURRENT_PROGRAM
#define GL_CURRENT_PROGRAM 0x8B8D
#endif
typedef GLuint (APIENTRY *studio_pbr_create_shader_t)( GLenum );
typedef void (APIENTRY *studio_pbr_shader_source_t)( GLuint, GLsizei, const GLcharARB **, const GLint * );
typedef void (APIENTRY *studio_pbr_compile_shader_t)( GLuint );
typedef void (APIENTRY *studio_pbr_get_shader_iv_t)( GLuint, GLenum, GLint * );
typedef void (APIENTRY *studio_pbr_delete_shader_t)( GLuint );
typedef GLuint (APIENTRY *studio_pbr_create_program_t)( void );
typedef void (APIENTRY *studio_pbr_attach_shader_t)( GLuint, GLuint );
typedef void (APIENTRY *studio_pbr_link_program_t)( GLuint );
typedef void (APIENTRY *studio_pbr_get_program_iv_t)( GLuint, GLenum, GLint * );
typedef void (APIENTRY *studio_pbr_delete_program_t)( GLuint );
typedef void (APIENTRY *studio_pbr_use_program_t)( GLuint );
typedef GLint (APIENTRY *studio_pbr_get_uniform_t)( GLuint, const GLcharARB * );
typedef void (APIENTRY *studio_pbr_uniform_1i_t)( GLint, GLint );
typedef void (APIENTRY *studio_pbr_uniform_1f_t)( GLint, GLfloat );
typedef void (APIENTRY *studio_pbr_uniform_3f_t)( GLint, GLfloat, GLfloat, GLfloat );
typedef void (APIENTRY *studio_pbr_uniform_matrix_4fv_t)( GLint, GLsizei, GLboolean, const GLfloat * );
static studio_pbr_create_shader_t studioPBRCreateShader;
static studio_pbr_shader_source_t studioPBRShaderSource;
static studio_pbr_compile_shader_t studioPBRCompileShader;
static studio_pbr_get_shader_iv_t studioPBRGetShaderiv;
static studio_pbr_delete_shader_t studioPBRDeleteShader;
static studio_pbr_create_program_t studioPBRCreateProgram;
static studio_pbr_attach_shader_t studioPBRAttachShader;
static studio_pbr_link_program_t studioPBRLinkProgram;
static studio_pbr_get_program_iv_t studioPBRGetProgramiv;
static studio_pbr_delete_program_t studioPBRDeleteProgram;
static studio_pbr_use_program_t studioPBRUseProgram;
static studio_pbr_get_uniform_t studioPBRGetUniformLocation;
static studio_pbr_uniform_1i_t studioPBRUniform1i;
static studio_pbr_uniform_1f_t studioPBRUniform1f;
static studio_pbr_uniform_3f_t studioPBRUniform3f;
static studio_pbr_uniform_matrix_4fv_t studioPBRUniformMatrix4fv;
static GLuint studioPBRProgram;
static GLint studioPBRAlbedoSampler=-1, studioPBRNormalSampler=-1;
static GLint studioPBRRoughnessSampler=-1, studioPBRMetalnessSampler=-1, studioPBRAOSampler=-1, studioPBRORMSampler=-1;
static GLint studioPBRSpecularSampler=-1, studioPBRGlossinessSampler=-1, studioPBREmissiveSampler=-1;
static GLint studioPBRHasEmissive=-1;
static GLint studioPBRHasNormal=-1, studioPBRHasRoughness=-1, studioPBRHasMetalness=-1, studioPBRHasAO=-1, studioPBRHasORM=-1;
static GLint studioPBRHasSpecular=-1, studioPBRHasGlossiness=-1;
static GLint studioPBREnvMapSampler=-1, studioPBRHasEnvMap=-1, studioPBREnvMapStrength=-1, studioPBREnvMapAmbient=-1, studioPBREnvMapExtended=-1;
static GLint studioPBRLightDir=-1, studioPBRSunStrength=-1, studioPBRSunLight=-1;
static GLint studioPBRViewRight=-1, studioPBRViewUp=-1, studioPBRViewForward=-1;
static GLint studioPBRGI=-1, studioPBRSkyColor=-1, studioPBRGroundColor=-1;
static GLint studioPBRSunColor=-1, studioPBRSunIntensity=-1, studioPBRSunReflections=-1;
static GLint studioPBRGodRaysLight=-1;
static GLint studioPBRSceneColorSampler=-1, studioPBRSceneDepthSampler=-1;
static GLint studioPBRSSRStrength=-1, studioPBRProjection=-1;
static GLint studioPBRVolumetricReflection=-1, studioPBRVolumetricIntensity=-1;
static GLint studioPBRVolumetricDistance=-1, studioPBRVolumetricQuality=-1, studioPBRVolumetricThickness=-1;
static GLint studioPBRReflectionFlatshade=-1;
static GLint studioPBRFabricSampler=-1, studioPBRHasFabricMap=-1;
static GLint studioPBRFabricType=-1, studioPBRFabricIntensity=-1, studioPBRFabricStrength=-1, studioPBRFabricDetail=-1;
static GLint studioPBRFabricSheen=-1, studioPBRFabricSSS=-1;
static GLint studioPBRFabricTime=-1, studioPBRFabricWind=-1, studioPBRFabricMotion=-1, studioPBRFabricWater=-1;
static GLint studioPBRFabricDeform=-1, studioPBRFabricAmplitude=-1;
static qboolean studioPBRVertexTextureSupport=false;
static qboolean studioPBRAPIReady, studioPBRTriedInit;
static GLint studioPBROldProgram;

static qboolean R_StudioPBRLoadAPI( void )
{
	if( studioPBRAPIReady ) return true;
	studioPBRCreateShader=(studio_pbr_create_shader_t)GL_GetProcAddress("glCreateShader");
	studioPBRShaderSource=(studio_pbr_shader_source_t)GL_GetProcAddress("glShaderSource");
	studioPBRCompileShader=(studio_pbr_compile_shader_t)GL_GetProcAddress("glCompileShader");
	studioPBRGetShaderiv=(studio_pbr_get_shader_iv_t)GL_GetProcAddress("glGetShaderiv");
	studioPBRDeleteShader=(studio_pbr_delete_shader_t)GL_GetProcAddress("glDeleteShader");
	studioPBRCreateProgram=(studio_pbr_create_program_t)GL_GetProcAddress("glCreateProgram");
	studioPBRAttachShader=(studio_pbr_attach_shader_t)GL_GetProcAddress("glAttachShader");
	studioPBRLinkProgram=(studio_pbr_link_program_t)GL_GetProcAddress("glLinkProgram");
	studioPBRGetProgramiv=(studio_pbr_get_program_iv_t)GL_GetProcAddress("glGetProgramiv");
	studioPBRDeleteProgram=(studio_pbr_delete_program_t)GL_GetProcAddress("glDeleteProgram");
	studioPBRUseProgram=(studio_pbr_use_program_t)GL_GetProcAddress("glUseProgram");
	studioPBRGetUniformLocation=(studio_pbr_get_uniform_t)GL_GetProcAddress("glGetUniformLocation");
	studioPBRUniform1i=(studio_pbr_uniform_1i_t)GL_GetProcAddress("glUniform1i");
	studioPBRUniform1f=(studio_pbr_uniform_1f_t)GL_GetProcAddress("glUniform1f");
	studioPBRUniform3f=(studio_pbr_uniform_3f_t)GL_GetProcAddress("glUniform3f");
		studioPBRUniformMatrix4fv=(studio_pbr_uniform_matrix_4fv_t)GL_GetProcAddress("glUniformMatrix4fv");
	if(!studioPBRCreateShader||!studioPBRShaderSource||!studioPBRCompileShader||!studioPBRGetShaderiv||
		!studioPBRDeleteShader||!studioPBRCreateProgram||!studioPBRAttachShader||!studioPBRLinkProgram||
		!studioPBRGetProgramiv||!studioPBRDeleteProgram||!studioPBRUseProgram||
		!studioPBRGetUniformLocation||!studioPBRUniform1i||!studioPBRUniform1f||!studioPBRUniform3f||!studioPBRUniformMatrix4fv) return false;
	studioPBRAPIReady=true;
	return true;
}
static GLuint R_StudioPBRCompile( GLenum type, const GLcharARB *source )
{
	GLuint shader=studioPBRCreateShader(type); GLint compiled=GL_FALSE;
	if(!shader) return 0;
	studioPBRShaderSource(shader,1,&source,NULL); studioPBRCompileShader(shader);
	studioPBRGetShaderiv(shader,GL_OBJECT_COMPILE_STATUS_ARB,&compiled);
	if(!compiled){studioPBRDeleteShader(shader);return 0;}
	return shader;
}
static qboolean R_StudioPBRInit( void )
{
	GLint oldProgram = 0;
	static const GLcharARB vertexSource[]=
		"varying vec2 vTexCoord;\n"
		"varying vec3 vViewPosition;\n"
		"varying vec3 vViewNormal;\n"
		"varying vec4 vLighting;\n"
		"varying vec3 vLightDir;uniform vec3 uLightDir;\n"
		"uniform sampler2D uFabric;uniform float uHasFabricMap;uniform float uFabricStrength;uniform float uFabricTime;uniform vec3 uFabricWind;uniform float uFabricMotion;uniform float uFabricWater;uniform float uFabricDeform;uniform float uFabricAmplitude;\n"
		"void main(){vec4 vertex=gl_Vertex;"
		"float fabricVertexMask=texture2D(uFabric,gl_MultiTexCoord0.xy).r; if(uHasFabricMap>0.5&&uFabricDeform>0.5&&fabricVertexMask>0.001){"
		"float fabricVertexStrength=clamp(fabricVertexMask,0.0,1.0)*clamp(uFabricStrength,0.0,2.0);\n"
		"vec2 windDir=normalize(uFabricWind.xy+vec2(0.0001,0.0001));"
		"float phase=dot(gl_MultiTexCoord0.xy,windDir)*20.0-uFabricTime*max(uFabricWind.z,0.0)*2.0;"
		"float wave=sin(phase+sin(gl_MultiTexCoord0.y*8.0+uFabricTime*0.65)*0.55);"
		"float secondary=sin(phase*0.53+gl_MultiTexCoord0.x*13.0-uFabricTime*0.3);"
		"float wetStiffness=1.0-clamp(uFabricWater,0.0,1.0)*0.72;"
		"float strength=clamp(uFabricMotion+uFabricWind.z,0.0,2.0)*wetStiffness;"
		"float displacement=(wave*0.7+secondary*0.3)*uFabricAmplitude*strength*fabricVertexStrength;"
		"vertex.xyz+=normalize(gl_Normal)*displacement;"
		"vertex.xyz+=vec3(windDir,0.0)*abs(wave)*uFabricAmplitude*strength*fabricVertexStrength*0.22;}"
		"vec4 p=gl_ModelViewMatrix*vertex;gl_Position=gl_ProjectionMatrix*p;"
		"vTexCoord=gl_MultiTexCoord0.xy;vViewPosition=p.xyz;"
		"vViewNormal=normalize(gl_NormalMatrix*gl_Normal);vLightDir=normalize(gl_NormalMatrix*uLightDir);vLighting=gl_Color;}\n";
	static const GLcharARB fragmentSource[]=
		"uniform sampler2D uAlbedo;uniform sampler2D uNormal;uniform sampler2D uRoughness;"
		"uniform sampler2D uMetalness;uniform sampler2D uAO;uniform sampler2D uORM;"
		"uniform sampler2D uSpecular;uniform sampler2D uGlossiness;uniform sampler2D uEmissive;uniform sampler2D uEnvMap;uniform sampler2D uFabric;"
		"uniform float uHasFabricMap;uniform float uFabricType;uniform float uFabricIntensity;uniform float uFabricStrength;uniform float uFabricDetail;uniform float uFabricSheen;uniform float uFabricSSS;uniform float uFabricTime;uniform vec3 uFabricWind;uniform float uFabricMotion;uniform float uFabricWater;"
		"uniform sampler2D uSceneColor;uniform sampler2D uSceneDepth;uniform float uSSRStrength;uniform mat4 uProjection;"
		"uniform float uVolumetricReflection;uniform float uVolumetricIntensity;uniform float uVolumetricDistance;uniform float uVolumetricQuality;uniform float uVolumetricThickness;uniform float uReflectionFlatshade;"
		"uniform float uHasNormal;uniform float uHasRoughness;uniform float uHasMetalness;uniform float uHasAO;uniform float uHasORM;"
		"uniform float uHasSpecular;uniform float uHasGlossiness;uniform float uHasEmissive;uniform float uHasEnvMap;uniform float uEnvMapStrength;uniform float uEnvMapAmbient;uniform float uEnvMapExtended;"
		"uniform vec3 uLightDir;uniform vec3 uSkyColor;uniform vec3 uGroundColor;uniform float uGI;uniform vec3 uSunColor;uniform float uSunStrength;uniform float uSunLight;uniform float uSunIntensity;uniform float uSunReflections;uniform float uGodRaysLight;"
		"uniform vec3 uViewRight;uniform vec3 uViewUp;uniform vec3 uViewForward;"
		"varying vec2 vTexCoord;varying vec3 vViewPosition;varying vec3 vViewNormal;varying vec4 vLighting;varying vec3 vLightDir;"
		"void main(){vec4 a=texture2D(uAlbedo,vTexCoord);vec3 N=normalize(vViewNormal);"
		"vec3 dp1=dFdx(vViewPosition),dp2=dFdy(vViewPosition);"
		"vec2 du1=dFdx(vTexCoord),du2=dFdy(vTexCoord);"
		"vec3 T=normalize(dp1*du2.y-dp2*du1.y);T=normalize(T-N*dot(N,T));"
		"float h=(du1.x*du2.y-du1.y*du2.x)<0.0?-1.0:1.0;vec3 B=normalize(cross(N,T))*h;"
		"if(uHasNormal>0.5){vec3 m=texture2D(uNormal,vTexCoord).xyz*2.0-1.0;N=normalize(mat3(T,B,N)*m);}"
		"vec3 orm=texture2D(uORM,vTexCoord).rgb;float r=mix(0.68,texture2D(uRoughness,vTexCoord).r,uHasRoughness);r=mix(r,orm.g,uHasORM);r=mix(r,1.0-texture2D(uGlossiness,vTexCoord).r,uHasGlossiness);"
		"float metal=texture2D(uMetalness,vTexCoord).r*uHasMetalness;metal=mix(metal,orm.b,uHasORM);"
		"float ao=mix(1.0,texture2D(uAO,vTexCoord).r,uHasAO);ao=mix(ao,orm.r,uHasORM);"
		"vec3 diffuse=a.rgb*vLighting.rgb*(1.0-metal*0.65);"
		"vec4 fabricData=texture2D(uFabric,vTexCoord);float fabricMask=uFabricIntensity*uFabricStrength*fabricData.r*uHasFabricMap;"
		"float fabricWeave=mix(0.55,fabricData.g,uHasFabricMap);float fabricFiberSheen=mix(0.65,fabricData.b,uHasFabricMap);"
		"float fabricThickness=0.65;float fabricType=uFabricType<0.0?floor(fabricData.a*6.0+0.5):uFabricType;"
		"float fabricDynamic=fabricMask*clamp(uFabricMotion+uFabricWind.z,0.0,2.0);"
		"vec2 windDir=normalize(uFabricWind.xy+vec2(0.0001,0.0001));"
		"float windPhase=dot(vTexCoord,windDir)*24.0-uFabricTime*max(uFabricWind.z,0.0)*2.0;"
		"float foldA=sin(windPhase+sin(vTexCoord.y*11.0+uFabricTime*0.7)*0.8);"
		"float foldB=sin(windPhase*0.47+vTexCoord.y*19.0-uFabricTime*0.35);"
		"float dynamicFold=(foldA*0.65+foldB*0.35)*fabricDynamic*0.035;"
		"float wetness=clamp(uFabricWater,0.0,1.0)*fabricMask;"
		"float profileRough=0.82;float profileSheen=0.22;float profileSSS=0.12;"
		"if(fabricType>0.5&&fabricType<1.5){profileRough=0.94;profileSheen=0.10;profileSSS=0.22;}"
		"else if(fabricType>1.5&&fabricType<2.5){profileRough=0.38;profileSheen=0.92;profileSSS=0.08;}"
		"else if(fabricType>2.5&&fabricType<3.5){profileRough=0.90;profileSheen=0.16;profileSSS=0.06;}"
		"else if(fabricType>3.5&&fabricType<4.5){profileRough=0.58;profileSheen=0.32;profileSSS=0.04;}"
		"else if(fabricType>4.5&&fabricType<5.5){profileRough=0.62;profileSheen=0.58;profileSSS=0.05;}"
		"else if(fabricType>5.5){profileRough=0.88;profileSheen=0.28;profileSSS=0.18;}"
		"r=mix(r,profileRough,fabricMask*0.72);"
		"r=mix(r,max(0.08,r*(1.0-wetness*0.72)),wetness);"
		"diffuse*=1.0-wetness*0.22;"
		"N=normalize(N+(T*foldA+B*foldB)*dynamicFold);"
		"float weaveSignal=sin(vTexCoord.x*420.0)*sin(vTexCoord.y*420.0);"
		"diffuse*=1.0+weaveSignal*fabricWeave*uFabricDetail*fabricMask*0.025;"
		"vec3 worldN=normalize(uViewRight*N.x+uViewUp*N.y-uViewForward*N.z);"
		"float hemiFactor=clamp(worldN.z*0.5+0.5,0.0,1.0);vec3 hemiGI=mix(uGroundColor,uSkyColor,hemiFactor);"
		"vec3 hemiDiffuse=a.rgb*hemiGI*clamp(uGI,0.0,1.5)*0.22;vec3 V=normalize(-vViewPosition);"
		"float f=pow(1.0-max(dot(N,V),0.0),2.0);vec3 F0=mix(vec3(0.04),a.rgb,metal);F0*=mix(vec3(1.0),texture2D(uSpecular,vTexCoord).rgb,uHasSpecular);"
		"vec3 sheen=F0*f*(0.10+(1.0-r)*0.55);"
		"vec3 envReflection=vec3(0.0);if(uHasEnvMap>0.5){vec3 R=reflect(normalize(vViewPosition),N);"
		"vec2 envUV=vec2(atan(R.z,R.x)*0.15915494+0.5,asin(clamp(R.y,-1.0,1.0))*0.31830989+0.5);"
		"float envBlur=r*0.035;vec3 envColor=texture2D(uEnvMap,envUV).rgb;"
		"envColor+=texture2D(uEnvMap,vec2(fract(envUV.x+envBlur),clamp(envUV.y,0.0,1.0))).rgb;"
		"envColor+=texture2D(uEnvMap,vec2(fract(envUV.x-envBlur),clamp(envUV.y,0.0,1.0))).rgb;"
		"envColor+=texture2D(uEnvMap,vec2(envUV.x,clamp(envUV.y+envBlur,0.0,1.0))).rgb;"
		"envColor+=texture2D(uEnvMap,vec2(envUV.x,clamp(envUV.y-envBlur,0.0,1.0))).rgb;envColor*=0.2;envColor+=vec3(uEnvMapAmbient*0.05);envColor*=1.0+clamp(uEnvMapExtended,0.0,2.0)*0.25;"
		"float envFresnel=pow(1.0-max(dot(N,V),0.0),2.0);"
		"envReflection=envColor*F0*(0.15+envFresnel*0.85)*(1.0-r*0.35)*uEnvMapStrength;}"
		"vec3 L=normalize(vLightDir);vec3 H=normalize(L+V);float ndotl=max(dot(N,L),0.0);"
		"float fiberPower=mix(12.0,96.0,profileSheen);"
		"float fiberHighlight=pow(max(abs(dot(H,T)),0.0),fiberPower)*ndotl*profileSheen*fabricFiberSheen*fabricMask*uFabricSheen*(1.0+wetness*1.8);"
		"fiberHighlight+=pow(max(dot(N,H),0.0),mix(24.0,110.0,wetness))*ndotl*wetness*0.22;"
		"vec3 fabricHighlight=a.rgb*fiberHighlight*(0.08+0.32*(1.0-r));"
		"float fabricBacklight=max(dot(-N,L),0.0);"
		"vec3 fabricSubsurface=a.rgb*fabricBacklight*profileSSS*fabricThickness*fabricMask*uFabricSSS;"
		"float sunPower=mix(96.0,6.0,r*r);float sunSpec=pow(max(dot(N,H),0.0),sunPower)*ndotl;"
		"vec3 sunF=F0+(1.0-F0)*pow(1.0-max(dot(V,H),0.0),5.0);"
		"vec3 sun=sunF*sunSpec*uSunStrength*uSunLight*uSunIntensity*uSunReflections*uSunColor;"
		"vec3 godRaySun=a.rgb*ndotl*uGodRaysLight*uSunLight*uSunIntensity*uSunColor;"
		"vec3 emissive=texture2D(uEmissive,vTexCoord).rgb*uHasEmissive;"
		"vec3 ssrColor=vec3(0.0);if(uSSRStrength>0.001){vec3 ray=reflect(normalize(vViewPosition),N);"
		"for(int i=1;i<=16;i++){vec3 q=vViewPosition+ray*(float(i)*1.5);vec4 cp=uProjection*vec4(q,1.0);"
		"if(cp.w<=0.0)break;vec3 ndc=cp.xyz/cp.w;vec2 suv=ndc.xy*0.5+0.5;"
		"if(suv.x<0.0||suv.y<0.0||suv.x>1.0||suv.y>1.0)break;"
		"float sceneDepth=texture2D(uSceneDepth,suv).r;float rayDepth=ndc.z*0.5+0.5;float depthDiff=rayDepth-sceneDepth;"
		"if(sceneDepth>0.0001&&depthDiff>0.0&&depthDiff<0.02){vec2 edgeFade=smoothstep(vec2(0.0),vec2(0.1),suv)*(1.0-smoothstep(vec2(0.9),vec2(1.0),suv));"
		"ssrColor=texture2D(uSceneColor,suv).rgb*edgeFade.x*edgeFade.y;break;}}}"
		"float ssrFresnel=pow(1.0-max(dot(N,V),0.0),5.0);ssrColor*=F0*(0.15+ssrFresnel*0.85)*(1.0-r*0.75)*uSSRStrength;"
		"vec3 volumetricReflection=vec3(0.0);if(uVolumetricReflection>0.5&&uVolumetricIntensity>0.001){"
		"vec3 volumeRay=reflect(normalize(vViewPosition),N);float maxDistance=clamp(uVolumetricDistance,1.0,256.0);"
		"float raySteps=clamp(uVolumetricQuality,1.0,4.0)*8.0;float hitConfidence=0.0;vec2 hitUV=vec2(0.0);float hitTravel=0.0;"
		"for(int i=1;i<=32;i++){if(float(i)>raySteps)break;float travel=maxDistance*(float(i)/raySteps);"
		"vec3 q=vViewPosition+volumeRay*travel;vec4 cp=uProjection*vec4(q,1.0);if(cp.w<=0.0)break;"
		"vec3 ndc=cp.xyz/cp.w;vec2 suv=ndc.xy*0.5+0.5;if(suv.x<0.002||suv.y<0.002||suv.x>0.998||suv.y>0.998)break;"
		"float sceneDepth=texture2D(uSceneDepth,suv).r;float rayDepth=ndc.z*0.5+0.5;float depthDiff=rayDepth-sceneDepth;"
		"float thickness=clamp(uVolumetricThickness,0.001,0.08)*(1.0+travel/maxDistance);"
		"if(sceneDepth>0.0001&&depthDiff>0.0&&depthDiff<thickness){hitConfidence=1.0-smoothstep(thickness*0.25,thickness,depthDiff);hitUV=suv;hitTravel=travel;break;}}"
		"if(hitConfidence>0.0){vec3 volumeColor=texture2D(uSceneColor,hitUV).rgb*0.4;"
		"volumeColor+=texture2D(uSceneColor,hitUV+vec2(0.0015,0.0)).rgb*0.15;"
		"volumeColor+=texture2D(uSceneColor,hitUV-vec2(0.0015,0.0)).rgb*0.15;"
		"volumeColor+=texture2D(uSceneColor,hitUV+vec2(0.0,0.0015)).rgb*0.15;"
		"volumeColor+=texture2D(uSceneColor,hitUV-vec2(0.0,0.0015)).rgb*0.15;"
		"float volumeDistanceFade=1.0-smoothstep(maxDistance*0.65,maxDistance,hitTravel);"
		"vec2 volumeEdgeFade=smoothstep(vec2(0.0),vec2(0.08),hitUV)*(1.0-smoothstep(vec2(0.92),vec2(1.0),hitUV));"
		"float volumeFresnel=pow(1.0-max(dot(N,V),0.0),5.0);"
		"volumetricReflection=volumeColor*F0*(0.15+volumeFresnel*0.85)*(1.0-r*0.75)*uVolumetricIntensity*hitConfidence*volumeDistanceFade*volumeEdgeFade.x*volumeEdgeFade.y;}}"

		"gl_FragColor=vec4(diffuse*mix(1.0,ao,0.75)+hemiDiffuse+sheen+fabricHighlight+fabricSubsurface+sun+godRaySun+(envReflection+ssrColor+volumetricReflection)*uReflectionFlatshade+emissive,a.a*vLighting.a);}";
	GLuint vs,fs; GLint linked=GL_FALSE;
	if(studioPBRTriedInit) return studioPBRProgram!=0;
	studioPBRTriedInit=true;
	if(!GL_Support(GL_SHADER_GLSL100_EXT)||GL_MaxTextureUnits()<8||!R_StudioPBRLoadAPI()) return false;
	GLint maxVertexTextureUnits=0;
	pglGetIntegerv(GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS_ARB,&maxVertexTextureUnits);
	studioPBRVertexTextureSupport=maxVertexTextureUnits>0;
	vs=R_StudioPBRCompile(GL_VERTEX_SHADER_ARB,vertexSource); if(!vs) return false;
	fs=R_StudioPBRCompile(GL_FRAGMENT_SHADER_ARB,fragmentSource);
	if(!fs){studioPBRDeleteShader(vs);return false;}
	studioPBRProgram=studioPBRCreateProgram();
	if(!studioPBRProgram){studioPBRDeleteShader(vs);studioPBRDeleteShader(fs);return false;}
	studioPBRAttachShader(studioPBRProgram,vs);studioPBRAttachShader(studioPBRProgram,fs);
	studioPBRLinkProgram(studioPBRProgram);studioPBRGetProgramiv(studioPBRProgram,GL_OBJECT_LINK_STATUS_ARB,&linked);
	studioPBRDeleteShader(vs);studioPBRDeleteShader(fs);
	if(!linked){studioPBRDeleteProgram(studioPBRProgram);studioPBRProgram=0;return false;}
	studioPBRAlbedoSampler=studioPBRGetUniformLocation(studioPBRProgram,"uAlbedo");
	studioPBRNormalSampler=studioPBRGetUniformLocation(studioPBRProgram,"uNormal");
	studioPBRRoughnessSampler=studioPBRGetUniformLocation(studioPBRProgram,"uRoughness");
	studioPBRMetalnessSampler=studioPBRGetUniformLocation(studioPBRProgram,"uMetalness");
	studioPBRAOSampler=studioPBRGetUniformLocation(studioPBRProgram,"uAO");
	studioPBRORMSampler=studioPBRGetUniformLocation(studioPBRProgram,"uORM");
	studioPBRSpecularSampler=studioPBRGetUniformLocation(studioPBRProgram,"uSpecular");
	studioPBRGlossinessSampler=studioPBRGetUniformLocation(studioPBRProgram,"uGlossiness");
	studioPBREnvMapSampler=studioPBRGetUniformLocation(studioPBRProgram,"uEnvMap");
	studioPBRHasEnvMap=studioPBRGetUniformLocation(studioPBRProgram,"uHasEnvMap");
	studioPBREnvMapStrength=studioPBRGetUniformLocation(studioPBRProgram,"uEnvMapStrength");
	studioPBREnvMapAmbient=studioPBRGetUniformLocation(studioPBRProgram,"uEnvMapAmbient");
	studioPBREnvMapExtended=studioPBRGetUniformLocation(studioPBRProgram,"uEnvMapExtended");
	studioPBREmissiveSampler=studioPBRGetUniformLocation(studioPBRProgram,"uEmissive");
	studioPBRHasNormal=studioPBRGetUniformLocation(studioPBRProgram,"uHasNormal");
	studioPBRHasRoughness=studioPBRGetUniformLocation(studioPBRProgram,"uHasRoughness");
	studioPBRHasMetalness=studioPBRGetUniformLocation(studioPBRProgram,"uHasMetalness");
	studioPBRHasAO=studioPBRGetUniformLocation(studioPBRProgram,"uHasAO");
	studioPBRHasORM=studioPBRGetUniformLocation(studioPBRProgram,"uHasORM");
	studioPBRHasSpecular=studioPBRGetUniformLocation(studioPBRProgram,"uHasSpecular");
	studioPBRHasGlossiness=studioPBRGetUniformLocation(studioPBRProgram,"uHasGlossiness");
	studioPBRHasEmissive=studioPBRGetUniformLocation(studioPBRProgram,"uHasEmissive");
	studioPBRSceneColorSampler=studioPBRGetUniformLocation(studioPBRProgram,"uSceneColor");
	studioPBRSceneDepthSampler=studioPBRGetUniformLocation(studioPBRProgram,"uSceneDepth");
	studioPBRSSRStrength=studioPBRGetUniformLocation(studioPBRProgram,"uSSRStrength");
	studioPBRVolumetricReflection=studioPBRGetUniformLocation(studioPBRProgram,"uVolumetricReflection");
	studioPBRVolumetricIntensity=studioPBRGetUniformLocation(studioPBRProgram,"uVolumetricIntensity");
	studioPBRVolumetricDistance=studioPBRGetUniformLocation(studioPBRProgram,"uVolumetricDistance");
	studioPBRVolumetricQuality=studioPBRGetUniformLocation(studioPBRProgram,"uVolumetricQuality");
	studioPBRVolumetricThickness=studioPBRGetUniformLocation(studioPBRProgram,"uVolumetricThickness");
	studioPBRReflectionFlatshade=studioPBRGetUniformLocation(studioPBRProgram,"uReflectionFlatshade");
		studioPBRProjection=studioPBRGetUniformLocation(studioPBRProgram,"uProjection");
	studioPBRFabricSampler=studioPBRGetUniformLocation(studioPBRProgram,"uFabric");
	studioPBRHasFabricMap=studioPBRGetUniformLocation(studioPBRProgram,"uHasFabricMap");
	studioPBRFabricType=studioPBRGetUniformLocation(studioPBRProgram,"uFabricType");
	studioPBRFabricIntensity=studioPBRGetUniformLocation(studioPBRProgram,"uFabricIntensity");
	studioPBRFabricStrength=studioPBRGetUniformLocation(studioPBRProgram,"uFabricStrength");
	studioPBRFabricDetail=studioPBRGetUniformLocation(studioPBRProgram,"uFabricDetail");
	studioPBRFabricSheen=studioPBRGetUniformLocation(studioPBRProgram,"uFabricSheen");
	studioPBRFabricSSS=studioPBRGetUniformLocation(studioPBRProgram,"uFabricSSS");
	studioPBRFabricTime=studioPBRGetUniformLocation(studioPBRProgram,"uFabricTime");
	studioPBRFabricWind=studioPBRGetUniformLocation(studioPBRProgram,"uFabricWind");
	studioPBRFabricMotion=studioPBRGetUniformLocation(studioPBRProgram,"uFabricMotion");
	studioPBRFabricWater=studioPBRGetUniformLocation(studioPBRProgram,"uFabricWater");
	studioPBRFabricDeform=studioPBRGetUniformLocation(studioPBRProgram,"uFabricDeform");
	studioPBRFabricAmplitude=studioPBRGetUniformLocation(studioPBRProgram,"uFabricAmplitude");
	studioPBRLightDir=studioPBRGetUniformLocation(studioPBRProgram,"uLightDir");
	studioPBRViewRight=studioPBRGetUniformLocation(studioPBRProgram,"uViewRight");
	studioPBRViewUp=studioPBRGetUniformLocation(studioPBRProgram,"uViewUp");
	studioPBRViewForward=studioPBRGetUniformLocation(studioPBRProgram,"uViewForward");
	studioPBRSunStrength=studioPBRGetUniformLocation(studioPBRProgram,"uSunStrength");
	studioPBRSunLight=studioPBRGetUniformLocation(studioPBRProgram,"uSunLight");
	studioPBRGodRaysLight=studioPBRGetUniformLocation(studioPBRProgram,"uGodRaysLight");
	studioPBRGI=studioPBRGetUniformLocation(studioPBRProgram,"uGI");
	studioPBRSkyColor=studioPBRGetUniformLocation(studioPBRProgram,"uSkyColor");
	studioPBRGroundColor=studioPBRGetUniformLocation(studioPBRProgram,"uGroundColor");
	studioPBRSunColor=studioPBRGetUniformLocation(studioPBRProgram,"uSunColor");
	studioPBRSunIntensity=studioPBRGetUniformLocation(studioPBRProgram,"uSunIntensity");
	studioPBRSunReflections=studioPBRGetUniformLocation(studioPBRProgram,"uSunReflections");
	pglGetIntegerv(GL_CURRENT_PROGRAM,&oldProgram);
	studioPBRUseProgram(studioPBRProgram);
	studioPBRUniform1i(studioPBRAlbedoSampler,0);studioPBRUniform1i(studioPBRNormalSampler,1);
	studioPBRUniform1i(studioPBRRoughnessSampler,2);studioPBRUniform1i(studioPBRMetalnessSampler,3);
	studioPBRUniform1i(studioPBRAOSampler,4);studioPBRUniform1i(studioPBRORMSampler,5);
	studioPBRUniform1i(studioPBRSpecularSampler,6);studioPBRUniform1i(studioPBRGlossinessSampler,7);
	studioPBRUniform1i(studioPBREnvMapSampler,8);
	studioPBRUniform1i(studioPBREmissiveSampler,7);
	studioPBRUniform1i(studioPBRFabricSampler,GL_MaxTextureUnits()>12?12:0);
	studioPBRUniform1i(studioPBRSceneColorSampler,10);studioPBRUniform1i(studioPBRSceneDepthSampler,11);
	studioPBRUseProgram(oldProgram);
	return true;
}
static qboolean R_StudioPBRBegin( int basetex, int flags )
{
	int n,r,m,ao,orm,spec,gloss,emissive,envmap,fabric,envmapUnit=-1,emissiveUnit=-1,fabricUnit=-1;
	vec3_t sunDirection, sunColor;
	float sunIntensity = 1.0f;
	int units=GL_MaxTextureUnits();
	GLuint studioSceneColor=0, studioSceneDepth=0;
	GLint studioViewport[4]={0,0,0,0};
	GLfloat studioProjection[16];
	qboolean studioSSR=false;
	qboolean godRaysLight = false;
#if XASH_WIN32 && !XASH_GLES
	godRaysLight = r_soulness_godrays.value > 0.001f;
#endif

	if(gl_renderer.value <= 0.0f || (!r_soulness_pbr.value&&!r_soulness_glossiness.value&&!r_soulness_studio_sun.value&&!r_studio_sun.value&&!r_soulness_reflection.value&&!r_soulness_gi.value&&!godRaysLight&&!r_soulness_studio_ssr.value&&!r_soulness_studio_volumetric_reflections.value&&!r_soulness_fabric.value
#if XASH_WIN32 && !XASH_GLES
#endif
		)||basetex<=0||!R_StudioPBRInit())
		return false;

	n=R_StudioGetPBRTexture(basetex,STUDIO_PBR_NORMAL);
	r=R_StudioGetPBRTexture(basetex,STUDIO_PBR_ROUGHNESS);
	m=R_StudioGetPBRTexture(basetex,STUDIO_PBR_METALNESS);
	ao=R_StudioGetPBRTexture(basetex,STUDIO_PBR_AO);
	orm=R_StudioGetPBRTexture(basetex,STUDIO_PBR_ORM);
	spec=R_StudioGetPBRTexture(basetex,STUDIO_PBR_SPECULAR);
	gloss=r_soulness_glossiness.value>0.0f?R_StudioGetPBRTexture(basetex,STUDIO_PBR_GLOSSINESS):0;
	emissive=R_StudioGetPBRTexture(basetex,STUDIO_PBR_EMISSIVE);
	fabric=r_soulness_fabric.value>0.0f?R_StudioGetPBRTexture(basetex,STUDIO_PBR_FABRIC):0;
	if((r_soulness_studio_ssr.value>3.0f || r_soulness_studio_volumetric_reflections.value>0.001f) && units>11 && GL_SoulnessCaptureStudioScene(&studioSceneColor,&studioSceneDepth,studioViewport))
		studioSSR=true;

	/* Unit 8 is preferred; fall back to unit 7 on hardware with 8 units.
	 * In that fallback, glossiness is temporarily omitted to avoid a sampler conflict. */
	envmap=0;
	if(r_soulness_reflection.value>0.0f&&units>7)
	{
		envmap=R_StudioGetPBRTexture(basetex,STUDIO_PBR_ENVMAP);
		if(envmap)
			envmapUnit=(units>8)?8:7;
	}
	if(envmapUnit==7)
		gloss=0;

	if(!n&&!r&&!m&&!ao&&!orm&&!spec&&!gloss&&!emissive&&!envmap&&!r_soulness_studio_sun.value&&!r_studio_sun.value&&!r_soulness_reflection.value&&!r_soulness_gi.value&&!godRaysLight&&!r_soulness_studio_ssr.value&&!r_soulness_studio_volumetric_reflections.value&&!fabric
#if XASH_WIN32 && !XASH_GLES
#endif
		)
		return false;

	/* Keep emissive on a genuinely unused unit; never overwrite envmap or another map. */
	if(emissive)
	{
		if(units>9)
			emissiveUnit=9;
		else
		{
			for(int i=1;i<units;i++)
			{
				qboolean used=false;
				if(i==envmapUnit) used=true;
				else if(i==1&&n) used=true;
				else if(i==2&&r) used=true;
				else if(i==3&&m) used=true;
				else if(i==4&&ao) used=true;
				else if(i==5&&orm) used=true;
				else if(i==6&&spec) used=true;
				else if(i==7&&gloss) used=true;
				else if(i==8&&envmapUnit==8) used=true;
				if(!used)
				{
					emissiveUnit=i;
					break;
				}
			}
		}
	}
	if(fabric)
	{
		for(int i=units-1;i>=9;i--)
		{
			if(i==envmapUnit||i==emissiveUnit||(studioSSR&&(i==10||i==11)))
				continue;
			fabricUnit=i;
			break;
		}
	}

	GL_Bind(1,n?n:tr.whiteTexture);
	GL_Bind(2,r?r:tr.whiteTexture);
	GL_Bind(3,m?m:tr.whiteTexture);
	GL_Bind(4,ao?ao:tr.whiteTexture);
	GL_Bind(5,orm?orm:tr.whiteTexture);
	GL_Bind(6,spec?spec:tr.whiteTexture);
	if(envmapUnit!=7)
		GL_Bind(7,gloss?gloss:tr.whiteTexture);
	if(envmapUnit>=0)
		GL_Bind(envmapUnit,envmap);
	if(emissiveUnit>=0)
		GL_Bind(emissiveUnit,emissive);
	if(fabricUnit>=0) GL_Bind(fabricUnit,fabric);
	if(studioSSR)
	{
		GL_Bind(10,studioSceneColor);
		GL_Bind(11,studioSceneDepth);
		pglGetFloatv(GL_PROJECTION_MATRIX,studioProjection);
	}

	pglGetIntegerv(GL_CURRENT_PROGRAM,&studioPBROldProgram);
	studioPBRUseProgram(studioPBRProgram);
	studioPBRUniform3f(studioPBRViewRight,RI.vright[0],RI.vright[1],RI.vright[2]);
	studioPBRUniform3f(studioPBRViewUp,RI.vup[0],RI.vup[1],RI.vup[2]);
	studioPBRUniform3f(studioPBRViewForward,RI.vforward[0],RI.vforward[1],RI.vforward[2]);
	studioPBRUniform1f(studioPBRHasNormal,n?1.0f:0.0f);
	studioPBRUniform1f(studioPBRHasFabricMap,fabricUnit>=0?1.0f:0.0f);
	studioPBRUniform1i(studioPBRFabricSampler,fabricUnit>=0?fabricUnit:0);
	studioPBRUniform1f(studioPBRFabricType,bound(-1.0f,r_soulness_fabric_type.value,6.0f));
	studioPBRUniform1f(studioPBRFabricIntensity,bound(0.0f,r_soulness_fabric_intensity.value,2.0f));
	studioPBRUniform1f(studioPBRFabricStrength,bound(0.0f,r_soulness_fabric_strength.value,2.0f));
	studioPBRUniform1f(studioPBRFabricDetail,bound(0.0f,r_soulness_fabric_detail.value,2.0f));
	studioPBRUniform1f(studioPBRFabricSheen,bound(0.0f,r_soulness_fabric_sheen.value,2.0f));
	studioPBRUniform1f(studioPBRFabricSSS,bound(0.0f,r_soulness_fabric_sss.value,2.0f));
	studioPBRUniform1f(studioPBRFabricTime,(float)g_studio.time);
	studioPBRUniform3f(studioPBRFabricWind,1.0f,0.35f,bound(0.0f,r_soulness_fabric_wind.value,2.0f)*bound(0.0f,r_soulness_fabric_wind_speed.value,4.0f));
	studioPBRUniform1f(studioPBRFabricMotion,bound(0.0f,r_soulness_fabric_motion.value,2.0f));
	studioPBRUniform1f(studioPBRFabricWater,bound(0.0f,r_soulness_fabric_water.value,1.0f));
	studioPBRUniform1f(studioPBRFabricDeform,(r_soulness_fabric_deform.value>0.0f&&studioPBRVertexTextureSupport)?1.0f:0.0f);
	studioPBRUniform1f(studioPBRFabricAmplitude,bound(0.0f,r_soulness_fabric_amplitude.value,2.0f));
	studioPBRUniform1f(studioPBRHasRoughness,r?1.0f:0.0f);
	studioPBRUniform1f(studioPBRHasMetalness,m?1.0f:0.0f);
	studioPBRUniform1f(studioPBRHasAO,ao?1.0f:0.0f);
	studioPBRUniform1f(studioPBRHasORM,orm?1.0f:0.0f);
	studioPBRUniform1f(studioPBRHasSpecular,spec?1.0f:0.0f);
	studioPBRUniform1f(studioPBRHasGlossiness,gloss?1.0f:0.0f);
	studioPBRUniform1f(studioPBRHasEnvMap,envmap?2.0f:0.0f);
	studioPBRUniform1i(studioPBREnvMapSampler,envmapUnit>=0?envmapUnit:8);
	studioPBRUniform1f(studioPBREnvMapStrength,bound(0.0f,r_soulness_reflection.value,6.0f)*bound(0.0f,r_soulness_reflection_intensity.value,4.0f));
	studioPBRUniform1f(studioPBREnvMapAmbient,bound(0.0f,r_soulness_reflection_ambient.value,4.0f));
	studioPBRUniform1f(studioPBREnvMapExtended,bound(0.0f,r_soulness_reflection_extended.value,2.0f));
	studioPBRUniform1i(studioPBREmissiveSampler,emissiveUnit>=0?emissiveUnit:7);
	studioPBRUniform1f(studioPBRHasEmissive,emissiveUnit>=0?1.0f:0.0f);
	studioPBRUniform1f(studioPBRSSRStrength,studioSSR&&r_soulness_studio_ssr.value>3.0f?bound(0.0f,r_soulness_studio_ssr_intensity.value,3.0f):0.0f);
	studioPBRUniform1f(studioPBRVolumetricReflection,studioSSR&&r_soulness_studio_volumetric_reflections.value>0.001f?1.0f:0.0f);
	studioPBRUniform1f(studioPBRVolumetricIntensity,bound(0.0f,r_soulness_studio_volumetric_reflections_intensity.value,3.0f));
	studioPBRUniform1f(studioPBRVolumetricDistance,bound(1.0f,r_soulness_studio_volumetric_reflections_distance.value,256.0f));
	studioPBRUniform1f(studioPBRVolumetricQuality,bound(1.0f,r_soulness_studio_volumetric_reflections_quality.value,4.0f));
	studioPBRUniform1f(studioPBRVolumetricThickness,bound(0.001f,r_soulness_studio_volumetric_reflections_thickness.value,0.08f));
	studioPBRUniform1f(studioPBRReflectionFlatshade,FBitSet(flags,STUDIO_NF_FLATSHADE)?(1.0f+bound(0.0f,r_soulness_reflection_flatshade.value,2.0f)):1.0f);
	if(studioSSR)
	{
		studioPBRUniformMatrix4fv(studioPBRProjection,1,GL_FALSE,studioProjection);
	}
	#if XASH_WIN32 && !XASH_GLES
	R_SunDaytimeGet( sunDirection, sunColor, &sunIntensity, NULL );
#else
	VectorSet( sunDirection, -g_studio.lightvec[0], -g_studio.lightvec[1], -g_studio.lightvec[2] );
	VectorSet( sunColor, 1.0f, 0.94f, 0.82f );
#endif
	studioPBRUniform3f(studioPBRLightDir,sunDirection[0],sunDirection[1],sunDirection[2]);
	studioPBRUniform3f(studioPBRSunColor,sunColor[0],sunColor[1],sunColor[2]);
	studioPBRUniform1f(studioPBRSunIntensity,sunIntensity);
	studioPBRUniform1f(studioPBRSunStrength,bound(0.0f,(r_studio_sun.value>r_soulness_studio_sun.value?r_studio_sun.value:r_soulness_studio_sun.value),1.0f));
#if XASH_WIN32 && !XASH_GLES
	studioPBRUniform1f(studioPBRSunReflections,(r_studio_sun.value>4.0f||r_soulness_studio_sun.value>0.0f)?1.0f:0.0f);
#else
	studioPBRUniform1f(studioPBRSunReflections,0.0f);
#endif
	studioPBRUniform1f(studioPBRSunLight,bound(0.0f,g_studio.shadelight/255.0f,1.0f));
#if XASH_WIN32 && !XASH_GLES
	studioPBRUniform1f(studioPBRGodRaysLight,godRaysLight?bound(0.0f,r_soulness_godrays_intensity.value*r_soulness_godrays_weight.value,1.5f):0.0f);
	studioPBRUniform1f(studioPBRGI,bound(1.0f,r_soulness_gi.value,1.5f));
	studioPBRUniform3f(studioPBRSkyColor,0.45f,0.55f,0.70f);
	studioPBRUniform3f(studioPBRGroundColor,0.25f,0.20f,0.16f);
#else
	studioPBRUniform1f(studioPBRGodRaysLight,0.0f);
#endif
	GL_SelectTexture(0);
	return true;
}
static void R_StudioPBREnd( void )
{
	studioPBRUseProgram(studioPBROldProgram);
	GL_SelectTexture(GL_MaxTextureUnits()-1);GL_CleanUpTextureUnits(1);
}
void R_StudioPBRShutdown( void )
{
	if(studioPBRProgram&&studioPBRDeleteProgram) studioPBRDeleteProgram(studioPBRProgram);
	studioPBRProgram=0;studioPBRAlbedoSampler=studioPBRNormalSampler=-1;
	studioPBRRoughnessSampler=studioPBRMetalnessSampler=studioPBRAOSampler=-1;
	studioPBRHasNormal=studioPBRHasRoughness=studioPBRHasMetalness=studioPBRHasAO=studioPBRHasORM=-1;
	studioPBREnvMapSampler=studioPBRHasEnvMap=studioPBREnvMapStrength=studioPBREnvMapAmbient=studioPBREnvMapExtended=-1;
	studioPBRHasSpecular=studioPBRHasGlossiness=studioPBRHasEmissive=-1;
	studioPBRLightDir=studioPBRSunStrength=studioPBRSunLight=-1;
	studioPBRViewRight=studioPBRViewUp=studioPBRViewForward=-1;
	studioPBRSunColor=studioPBRSunIntensity=studioPBRSunReflections=-1;
	studioPBRGodRaysLight=-1;
	studioPBRGI=studioPBRSkyColor=studioPBRGroundColor=-1;
	studioPBRSceneColorSampler=studioPBRSceneDepthSampler=studioPBRSSRStrength=studioPBRProjection=-1;
	studioPBRVolumetricReflection=studioPBRVolumetricIntensity=studioPBRVolumetricDistance=-1;
	studioPBRVolumetricQuality=studioPBRVolumetricThickness=-1;
	studioPBRFabricSampler=studioPBRHasFabricMap=studioPBRFabricType=studioPBRFabricIntensity=-1;
	studioPBRFabricDetail=studioPBRFabricSheen=studioPBRFabricSSS=-1;
	studioPBRFabricTime=studioPBRFabricWind=studioPBRFabricMotion=studioPBRFabricWater=-1;
	studioPBRFabricDeform=studioPBRFabricAmplitude=-1;
	studioPBRVertexTextureSupport=false;
	studioPBREmissiveSampler=-1;
	studioPBRAPIReady=false;studioPBRTriedInit=false;
}
static int R_StudioPBRBaseTexture( int index )
{
	mstudiotexture_t *textures=NULL;int count=m_pStudioHeader?m_pStudioHeader->numtextures:0;
	if(!m_pStudioHeader)return 0;
	if(m_fDoRemap){const remap_info_t *info=gEngfuncs.CL_GetRemapInfoForEntity(RI.currententity);
		if(info&&info->ptexture){textures=info->ptexture;count=info->numtextures;}}
	if(!textures)textures=(mstudiotexture_t *)((byte *)m_pStudioHeader+m_pStudioHeader->textureindex);
	if(index<0||index>=count)return 0;
	return textures[index].index;
}


/*
====================
R_StudioInit

====================
*/
void R_StudioInit( void )
{

#if XASH_PSVITA
	// don't do the same array-building work twice since that's what our FFP shim does anyway
	gEngfuncs.Cvar_FullSet( "r_studio_drawelements", "0", FCVAR_READ_ONLY );
#endif

	Matrix3x4_LoadIdentity( g_studio.rotationmatrix );
	gEngfuncs.Cvar_RegisterVariable( &r_soulness_fabric );
	gEngfuncs.Cvar_RegisterVariable( &r_soulness_fabric_type );
	gEngfuncs.Cvar_RegisterVariable( &r_soulness_fabric_intensity );
	gEngfuncs.Cvar_RegisterVariable( &r_soulness_fabric_strength );
	gEngfuncs.Cvar_RegisterVariable( &r_soulness_fabric_detail );
	gEngfuncs.Cvar_RegisterVariable( &r_soulness_fabric_sheen );
	gEngfuncs.Cvar_RegisterVariable( &r_soulness_fabric_sss );
	gEngfuncs.Cvar_RegisterVariable( &r_soulness_fabric_wind );
	gEngfuncs.Cvar_RegisterVariable( &r_soulness_fabric_wind_speed );
	gEngfuncs.Cvar_RegisterVariable( &r_soulness_fabric_motion );
	gEngfuncs.Cvar_RegisterVariable( &r_soulness_fabric_water );
	gEngfuncs.Cvar_RegisterVariable( &r_soulness_fabric_deform );
	gEngfuncs.Cvar_RegisterVariable( &r_soulness_fabric_amplitude );

	g_studio.interpolate = true;
	g_studio.framecount = 0;
	m_fDoRemap = false;
}

/*
================
R_StudioSetupTimings

init current time for a given model
================
*/
static void R_StudioSetupTimings( void )
{
	if( FBitSet( RI.rvp.flags, RF_DRAW_WORLD ))
	{
		// synchronize with server time
		g_studio.time = gp_cl->time;
		g_studio.frametime = gp_cl->time - gp_cl->oldtime;
	}
	else
	{
		// menu stuff
		g_studio.time = gp_host->realtime;
		g_studio.frametime = gp_host->frametime;
	}
}

/*
================
R_AllowFlipViewModel

should a flip the viewmodel if cl_righthand is set to 1
================
*/
static qboolean R_AllowFlipViewModel( cl_entity_t *e )
{
	if( cl_righthand && cl_righthand->value > 0 )
	{
		if( e == tr.viewent )
			return true;
	}

	return false;
}

/*
================
R_StudioComputeBBox

Compute a full bounding box for current sequence
================
*/
static qboolean R_StudioComputeBBox( vec3_t bbox[8] )
{
	cl_entity_t	*e = RI.currententity;

	if( !m_pStudioHeader )
		return false;

	vec3_t mins, maxs;
	// check if we have valid mins\maxs
	if( !VectorIsNull( RI.currentmodel->mins ) && !VectorIsNull( RI.currentmodel->maxs ))
	{
		// clipping bounding box
		VectorCopy( RI.currentmodel->mins, mins );
		VectorCopy( RI.currentmodel->maxs, maxs );
	}
	else
	{
		ClearBounds( mins, maxs );
	}

	// check sequence range
	if( e->curstate.sequence < 0 || e->curstate.sequence >= m_pStudioHeader->numseq )
		e->curstate.sequence = 0;

	mstudioseqdesc_t *pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + e->curstate.sequence;

	// add sequence box to the model box
	AddPointToBounds( pseqdesc->bbmin, mins, maxs );
	AddPointToBounds( pseqdesc->bbmax, mins, maxs );
	vec3_t studio_mins, studio_maxs;
	ClearBounds( studio_mins, studio_maxs );

	// compute a full bounding box
	for( int i = 0; i < 8; i++ )
	{
		vec3_t p1, p2;
  		p1[0] = ( i & 1 ) ? mins[0] : maxs[0];
  		p1[1] = ( i & 2 ) ? mins[1] : maxs[1];
  		p1[2] = ( i & 4 ) ? mins[2] : maxs[2];

		Matrix3x4_VectorTransform( g_studio.rotationmatrix, p1, p2 );
		AddPointToBounds( p2, studio_mins, studio_maxs );
		if( bbox ) VectorCopy( p2, bbox[i] );
	}

	if( !bbox && R_CullModel( e, studio_mins, studio_maxs ))
		return false; // model culled
	return true; // visible
}

static void R_StudioComputeSkinMatrix( mstudioboneweight_t *boneweights, matrix3x4 result )
{
	int	numbones = 0;

	for( int i = 0; i < MAXSTUDIOBONEWEIGHTS; i++ )
	{
		if( boneweights->bone[i] != -1 )
			numbones++;
	}

	if( numbones == 4 )
	{
		vec4_t *boneMat0 = (vec4_t *)g_studio.worldtransform[boneweights->bone[0]];
		vec4_t *boneMat1 = (vec4_t *)g_studio.worldtransform[boneweights->bone[1]];
		vec4_t *boneMat2 = (vec4_t *)g_studio.worldtransform[boneweights->bone[2]];
		vec4_t *boneMat3 = (vec4_t *)g_studio.worldtransform[boneweights->bone[3]];
		float flWeight0 = boneweights->weight[0] / 255.0f;
		float flWeight1 = boneweights->weight[1] / 255.0f;
		float flWeight2 = boneweights->weight[2] / 255.0f;
		float flWeight3 = boneweights->weight[3] / 255.0f;
		float flTotal = flWeight0 + flWeight1 + flWeight2 + flWeight3;

		if( flTotal < 1.0f ) flWeight0 += 1.0f - flTotal;	// compensate rounding error

		result[0][0] = boneMat0[0][0] * flWeight0 + boneMat1[0][0] * flWeight1 + boneMat2[0][0] * flWeight2 + boneMat3[0][0] * flWeight3;
		result[0][1] = boneMat0[0][1] * flWeight0 + boneMat1[0][1] * flWeight1 + boneMat2[0][1] * flWeight2 + boneMat3[0][1] * flWeight3;
		result[0][2] = boneMat0[0][2] * flWeight0 + boneMat1[0][2] * flWeight1 + boneMat2[0][2] * flWeight2 + boneMat3[0][2] * flWeight3;
		result[0][3] = boneMat0[0][3] * flWeight0 + boneMat1[0][3] * flWeight1 + boneMat2[0][3] * flWeight2 + boneMat3[0][3] * flWeight3;
		result[1][0] = boneMat0[1][0] * flWeight0 + boneMat1[1][0] * flWeight1 + boneMat2[1][0] * flWeight2 + boneMat3[1][0] * flWeight3;
		result[1][1] = boneMat0[1][1] * flWeight0 + boneMat1[1][1] * flWeight1 + boneMat2[1][1] * flWeight2 + boneMat3[1][1] * flWeight3;
		result[1][2] = boneMat0[1][2] * flWeight0 + boneMat1[1][2] * flWeight1 + boneMat2[1][2] * flWeight2 + boneMat3[1][2] * flWeight3;
		result[1][3] = boneMat0[1][3] * flWeight0 + boneMat1[1][3] * flWeight1 + boneMat2[1][3] * flWeight2 + boneMat3[1][3] * flWeight3;
		result[2][0] = boneMat0[2][0] * flWeight0 + boneMat1[2][0] * flWeight1 + boneMat2[2][0] * flWeight2 + boneMat3[2][0] * flWeight3;
		result[2][1] = boneMat0[2][1] * flWeight0 + boneMat1[2][1] * flWeight1 + boneMat2[2][1] * flWeight2 + boneMat3[2][1] * flWeight3;
		result[2][2] = boneMat0[2][2] * flWeight0 + boneMat1[2][2] * flWeight1 + boneMat2[2][2] * flWeight2 + boneMat3[2][2] * flWeight3;
		result[2][3] = boneMat0[2][3] * flWeight0 + boneMat1[2][3] * flWeight1 + boneMat2[2][3] * flWeight2 + boneMat3[2][3] * flWeight3;
	}
	else if( numbones == 3 )
	{
		vec4_t *boneMat0 = (vec4_t *)g_studio.worldtransform[boneweights->bone[0]];
		vec4_t *boneMat1 = (vec4_t *)g_studio.worldtransform[boneweights->bone[1]];
		vec4_t *boneMat2 = (vec4_t *)g_studio.worldtransform[boneweights->bone[2]];
		float flWeight0 = boneweights->weight[0] / 255.0f;
		float flWeight1 = boneweights->weight[1] / 255.0f;
		float flWeight2 = boneweights->weight[2] / 255.0f;
		float flTotal = flWeight0 + flWeight1 + flWeight2;

		if( flTotal < 1.0f ) flWeight0 += 1.0f - flTotal;	// compensate rounding error

		result[0][0] = boneMat0[0][0] * flWeight0 + boneMat1[0][0] * flWeight1 + boneMat2[0][0] * flWeight2;
		result[0][1] = boneMat0[0][1] * flWeight0 + boneMat1[0][1] * flWeight1 + boneMat2[0][1] * flWeight2;
		result[0][2] = boneMat0[0][2] * flWeight0 + boneMat1[0][2] * flWeight1 + boneMat2[0][2] * flWeight2;
		result[0][3] = boneMat0[0][3] * flWeight0 + boneMat1[0][3] * flWeight1 + boneMat2[0][3] * flWeight2;
		result[1][0] = boneMat0[1][0] * flWeight0 + boneMat1[1][0] * flWeight1 + boneMat2[1][0] * flWeight2;
		result[1][1] = boneMat0[1][1] * flWeight0 + boneMat1[1][1] * flWeight1 + boneMat2[1][1] * flWeight2;
		result[1][2] = boneMat0[1][2] * flWeight0 + boneMat1[1][2] * flWeight1 + boneMat2[1][2] * flWeight2;
		result[1][3] = boneMat0[1][3] * flWeight0 + boneMat1[1][3] * flWeight1 + boneMat2[1][3] * flWeight2;
		result[2][0] = boneMat0[2][0] * flWeight0 + boneMat1[2][0] * flWeight1 + boneMat2[2][0] * flWeight2;
		result[2][1] = boneMat0[2][1] * flWeight0 + boneMat1[2][1] * flWeight1 + boneMat2[2][1] * flWeight2;
		result[2][2] = boneMat0[2][2] * flWeight0 + boneMat1[2][2] * flWeight1 + boneMat2[2][2] * flWeight2;
		result[2][3] = boneMat0[2][3] * flWeight0 + boneMat1[2][3] * flWeight1 + boneMat2[2][3] * flWeight2;
	}
	else if( numbones == 2 )
	{
		vec4_t *boneMat0 = (vec4_t *)g_studio.worldtransform[boneweights->bone[0]];
		vec4_t *boneMat1 = (vec4_t *)g_studio.worldtransform[boneweights->bone[1]];
		float flWeight0 = boneweights->weight[0] / 255.0f;
		float flWeight1 = boneweights->weight[1] / 255.0f;
		float flTotal = flWeight0 + flWeight1;

		if( flTotal < 1.0f ) flWeight0 += 1.0f - flTotal;	// compensate rounding error

		result[0][0] = boneMat0[0][0] * flWeight0 + boneMat1[0][0] * flWeight1;
		result[0][1] = boneMat0[0][1] * flWeight0 + boneMat1[0][1] * flWeight1;
		result[0][2] = boneMat0[0][2] * flWeight0 + boneMat1[0][2] * flWeight1;
		result[0][3] = boneMat0[0][3] * flWeight0 + boneMat1[0][3] * flWeight1;
		result[1][0] = boneMat0[1][0] * flWeight0 + boneMat1[1][0] * flWeight1;
		result[1][1] = boneMat0[1][1] * flWeight0 + boneMat1[1][1] * flWeight1;
		result[1][2] = boneMat0[1][2] * flWeight0 + boneMat1[1][2] * flWeight1;
		result[1][3] = boneMat0[1][3] * flWeight0 + boneMat1[1][3] * flWeight1;
		result[2][0] = boneMat0[2][0] * flWeight0 + boneMat1[2][0] * flWeight1;
		result[2][1] = boneMat0[2][1] * flWeight0 + boneMat1[2][1] * flWeight1;
		result[2][2] = boneMat0[2][2] * flWeight0 + boneMat1[2][2] * flWeight1;
		result[2][3] = boneMat0[2][3] * flWeight0 + boneMat1[2][3] * flWeight1;
	}
	else
	{
		Matrix3x4_Copy( result, g_studio.worldtransform[boneweights->bone[0]] );
	}
}

/*
===============
pfnGetCurrentEntity

===============
*/
static cl_entity_t *pfnGetCurrentEntity( void )
{
	return RI.currententity;
}

/*
===============
pfnPlayerInfo

===============
*/
player_info_t *pfnPlayerInfo( int index )
{
	if( !FBitSet( RI.rvp.flags, RF_DRAW_WORLD ))
		index = -1;

	return gEngfuncs.pfnPlayerInfo( index );
}

/*
===============
pfnGetPlayerState

===============
*/
static entity_state_t *R_StudioGetPlayerState( int index )
{
	if( !FBitSet( RI.rvp.flags, RF_DRAW_WORLD ) && RI.currententity )
		return &RI.currententity->curstate;

	return gEngfuncs.pfnGetPlayerState( index );
}

/*
===============
pfnGetEngineTimes

===============
*/
static void pfnGetEngineTimes( int *framecount, double *current, double *old )
{
	if( framecount ) *framecount = tr.realframecount;
	if( current ) *current = gp_cl->time;
	if( old ) *old =   gp_cl->oldtime;
}

/*
===============
pfnGetViewInfo

===============
*/
static void pfnGetViewInfo( float *origin, float *upv, float *rightv, float *forwardv )
{
	if( origin ) VectorCopy( RI.rvp.vieworigin, origin );
	if( forwardv ) VectorCopy( RI.vforward, forwardv );
	if( rightv ) VectorCopy( RI.vright, rightv );
	if( upv ) VectorCopy( RI.vup, upv );
}

/*
===============
pfnGetModelCounters

===============
*/
static void pfnGetModelCounters( int **s, int **a )
{
	*s = &g_studio.framecount;
	*a = &r_stats.c_studio_models_drawn;
}

/*
===============
pfnStudioGetBoneTransform

===============
*/
static float ****pfnStudioGetBoneTransform( void )
{
	return (float ****)g_studio.bonestransform;
}

/*
===============
pfnStudioGetLightTransform

===============
*/
static float ****pfnStudioGetLightTransform( void )
{
	return (float ****)g_studio.lighttransform;
}

/*
===============
pfnStudioGetRotationMatrix

===============
*/
static float ***pfnStudioGetRotationMatrix( void )
{
	return (float ***)g_studio.rotationmatrix;
}

/*
====================
StudioPlayerBlend

====================
*/
static void R_StudioPlayerBlend( mstudioseqdesc_t *pseqdesc, int *pBlend, float *pPitch )
{
	// calc up/down pointing
	*pBlend = (*pPitch * 3.0f);

	if( *pBlend < pseqdesc->blendstart[0] )
	{
		*pPitch -= pseqdesc->blendstart[0] / 3.0f;
		*pBlend = 0;
	}
	else if( *pBlend > pseqdesc->blendend[0] )
	{
		*pPitch -= pseqdesc->blendend[0] / 3.0f;
		*pBlend = 255;
	}
	else
	{
		if( pseqdesc->blendend[0] - pseqdesc->blendstart[0] < 0.1f ) // catch qc error
			*pBlend = 127;
		else *pBlend = 255 * (*pBlend - pseqdesc->blendstart[0]) / (pseqdesc->blendend[0] - pseqdesc->blendstart[0]);
		*pPitch = 0.0f;
	}
}

/*
====================
R_StudioLerpMovement

====================
*/
void R_StudioLerpMovement( cl_entity_t *e, double time, vec3_t origin, vec3_t angles )
{
	float	f = 1.0f;

	// don't do it if the goalstarttime hasn't updated in a while.
	// NOTE: Because we need to interpolate multiplayer characters, the interpolation time limit
	// was increased to 1.0 s., which is 2x the max lag we are accounting for.
	if( g_studio.interpolate && ( time < e->curstate.animtime + 1.0f ) && ( e->curstate.animtime != e->latched.prevanimtime ))
		f = ( time - e->curstate.animtime ) / ( e->curstate.animtime - e->latched.prevanimtime );

	// Con_Printf( "%4.2f %.2f %.2f\n", f, e->curstate.animtime, g_studio.time );
	VectorLerp( e->latched.prevorigin, f, e->curstate.origin, origin );

	if( !VectorCompareEpsilon( e->curstate.angles, e->latched.prevangles, ON_EPSILON ))
	{
		vec4_t	q, q1, q2;
		AngleQuaternion( e->curstate.angles, q1, false );
		AngleQuaternion( e->latched.prevangles, q2, false );
		QuaternionSlerp( q2, q1, f, q );
		QuaternionAngle( q, angles );
	}
	else VectorCopy( e->curstate.angles, angles );
}

/*
====================
StudioSetUpTransform

====================
*/
static void R_StudioSetUpTransform( cl_entity_t *e )
{
	vec3_t origin = Vec3( e->origin );
	vec3_t angles = Vec3( e->angles );

	// interpolate monsters position (moved into UpdateEntityFields by user request)
	if( e->curstate.movetype == MOVETYPE_STEP && !FBitSet( gp_host->features, ENGINE_COMPUTE_STUDIO_LERP ))
	{
		R_StudioLerpMovement( e, g_studio.time, origin, angles );
	}

	if( !FBitSet( gp_host->features, ENGINE_COMPENSATE_QUAKE_BUG ))
		angles[PITCH] = -angles[PITCH]; // stupid quake bug

	// don't rotate clients, only aim
	if( e->player ) angles[PITCH] = 0.0f;

	Matrix3x4_CreateFromEntity( g_studio.rotationmatrix, angles, origin, 1.0f );

	if( tr.fFlipViewModel )
	{
		g_studio.rotationmatrix[0][1] = -g_studio.rotationmatrix[0][1];
		g_studio.rotationmatrix[1][1] = -g_studio.rotationmatrix[1][1];
		g_studio.rotationmatrix[2][1] = -g_studio.rotationmatrix[2][1];
	}
}

/*
====================
StudioEstimateFrame

====================
*/
float R_StudioEstimateFrame( cl_entity_t *e, mstudioseqdesc_t *pseqdesc, double time )
{
	double	dfdt, f;

	if( g_studio.interpolate )
	{
		if( time < e->curstate.animtime ) dfdt = 0.0;
		else dfdt = (time - e->curstate.animtime) * e->curstate.framerate * pseqdesc->fps;
	}
	else dfdt = 0;

	if( pseqdesc->numframes <= 1 ) f = 0.0;
	else f = (e->curstate.frame * (pseqdesc->numframes - 1)) / 256.0f;

	f += dfdt;

	if( pseqdesc->flags & STUDIO_LOOPING )
	{
		if( pseqdesc->numframes > 1 )
			f -= (int)(f / (pseqdesc->numframes - 1)) *  (pseqdesc->numframes - 1);
		if( f < 0 ) f += (pseqdesc->numframes - 1);
	}
	else
	{
		if( f >= pseqdesc->numframes - 1.001 )
			f = pseqdesc->numframes - 1.001;
		if( f < 0.0 )  f = 0.0;
	}
	return f;
}

/*
====================
StudioEstimateInterpolant

====================
*/
static float R_StudioEstimateInterpolant( cl_entity_t *e )
{
	float	dadt = 1.0f;

	if( g_studio.interpolate && ( e->curstate.animtime >= e->latched.prevanimtime + 0.01f ))
	{
		dadt = ( g_studio.time - e->curstate.animtime ) / 0.1f;
		if( dadt > 2.0f ) dadt = 2.0f;
	}

	return dadt;
}

/*
====================
StudioFxTransform

====================
*/
static void R_StudioFxTransform( cl_entity_t *ent, matrix3x4 transform )
{
	switch( ent->curstate.renderfx )
	{
	case kRenderFxDistort:
	case kRenderFxHologram:
		if( !gEngfuncs.COM_RandomLong( 0, 49 ))
		{
			int	axis = gEngfuncs.COM_RandomLong( 0, 1 );

			if( axis == 1 ) axis = 2; // choose between x & z
			VectorScale( transform[axis], gEngfuncs.COM_RandomFloat( 1.0f, 1.484f ), transform[axis] );
		}
		else if( !gEngfuncs.COM_RandomLong( 0, 49 ))
		{
			int	axis = gEngfuncs.COM_RandomLong( 0, 1 );

			if( axis == 1 ) axis = 2; // choose between x & z
			float offset = gEngfuncs.COM_RandomFloat( -10.0f, 10.0f );
			transform[gEngfuncs.COM_RandomLong( 0, 2 )][3] += offset;
		}
		break;
	case kRenderFxExplode:
		{
			float scale = 1.0f + ( g_studio.time - ent->curstate.animtime ) * 10.0f;
			if( scale > 2.0f ) scale = 2.0f; // don't blow up more than 200%

			transform[0][1] *= scale;
			transform[1][1] *= scale;
			transform[2][1] *= scale;
		}
		break;
	}
}

/*
====================
StudioCalcBoneAdj

====================
*/
static void R_StudioCalcBoneAdj( float dadt, float *adj, const byte *pcontroller1, const byte *pcontroller2, byte mouthopen )
{
	mstudiobonecontroller_t	*pbonecontroller = (mstudiobonecontroller_t *)((byte *)m_pStudioHeader + m_pStudioHeader->bonecontrollerindex);

	for( int j = 0; j < m_pStudioHeader->numbonecontrollers; j++ )
	{
		float value = 0.0f;
		int i = pbonecontroller[j].index;

		if( i == STUDIO_MOUTH )
		{
			// mouth hardcoded at controller 4
			value = (float)mouthopen / 64.0f;
			value = bound( 0.0f, value, 1.0f );
			value = (1.0f - value) * pbonecontroller[j].start + value * pbonecontroller[j].end;
		}
		else if( i < 4 )
		{
			// check for 360% wrapping
			if( FBitSet( pbonecontroller[j].type, STUDIO_RLOOP ))
			{
				if( abs( pcontroller1[i] - pcontroller2[i] ) > 128 )
				{
					int a = (pcontroller1[i] + 128) % 256;
					int b = (pcontroller2[i] + 128) % 256;
					value = (( a * dadt ) + ( b * ( 1.0f - dadt )) - 128) * (360.0f / 256.0f) + pbonecontroller[j].start;
				}
				else
				{
					value = ((pcontroller1[i] * dadt + (pcontroller2[i]) * (1.0f - dadt))) * (360.0f / 256.0f) + pbonecontroller[j].start;
				}
			}
			else
			{
				value = (pcontroller1[i] * dadt + pcontroller2[i] * (1.0f - dadt)) / 255.0f;
				value = bound( 0.0f, value, 1.0f );
				value = (1.0f - value) * pbonecontroller[j].start + value * pbonecontroller[j].end;
			}
		}

		switch( pbonecontroller[j].type & STUDIO_TYPES )
		{
		case STUDIO_XR:
		case STUDIO_YR:
		case STUDIO_ZR:
			adj[j] = DEG2RAD( value );
			break;
		case STUDIO_X:
		case STUDIO_Y:
		case STUDIO_Z:
			adj[j] = value;
			break;
		}
	}
}

/*
====================
StudioCalcRotations

====================
*/
static void R_StudioCalcRotations( cl_entity_t *e, float pos[][3], vec4_t *q, mstudioseqdesc_t *pseqdesc, mstudioanim_t *panim, float f )
{
	float adj[MAXSTUDIOCONTROLLERS];

	// bah, fix this bug with changing sequences too fast
	if( f > pseqdesc->numframes - 1 )
	{
		f = 0.0f;
	}
	else if( f < -0.01f )
	{
		// BUG ( somewhere else ) but this code should validate this data.
		// This could cause a crash if the frame # is negative, so we'll go ahead
		// and clamp it here
		f = -0.01f;
	}

	int frame = (int)f;
	float dadt = R_StudioEstimateInterpolant( e );
	float s = (f - frame);

	// add in programtic controllers
	mstudiobone_t *pbone = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);

	R_StudioCalcBoneAdj( dadt, adj, e->curstate.controller, e->latched.prevcontroller, e->mouth.mouthopen );

	for( int i = 0; i < m_pStudioHeader->numbones; i++, pbone++, panim++ )
		R_StudioCalcBones( frame, s, pbone, panim, adj, pos[i], q[i] );

	if( pseqdesc->motiontype & STUDIO_X ) pos[pseqdesc->motionbone][0] = 0.0f;
	if( pseqdesc->motiontype & STUDIO_Y ) pos[pseqdesc->motionbone][1] = 0.0f;
	if( pseqdesc->motiontype & STUDIO_Z ) pos[pseqdesc->motionbone][2] = 0.0f;
}

/*
====================
StudioMergeBones

====================
*/
static void R_StudioMergeBones( cl_entity_t *e, model_t *m_pSubModel )
{
	static vec4_t	q[MAXSTUDIOBONES];
	static float	pos[MAXSTUDIOBONES][3];

	if( e->curstate.sequence >=  m_pStudioHeader->numseq )
		e->curstate.sequence = 0;

	mstudioseqdesc_t *pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + e->curstate.sequence;
	float f = R_StudioEstimateFrame( e, pseqdesc, g_studio.time );

	mstudioanim_t *panim = gEngfuncs.R_StudioGetAnim( m_pStudioHeader, m_pSubModel, pseqdesc );
	R_StudioCalcRotations( e, pos, q, pseqdesc, panim, f );
	mstudiobone_t *pbones = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);

	for( int i = 0; i < m_pStudioHeader->numbones; i++ )
	{
		int j;
		for( j = 0; j < g_studio.cached_numbones; j++ )
		{
			if( !Q_stricmp( pbones[i].name, g_studio.cached_bonenames[j] ))
			{
				Matrix3x4_Copy( g_studio.bonestransform[i], g_studio.cached_bonestransform[j] );
				Matrix3x4_Copy( g_studio.lighttransform[i], g_studio.cached_lighttransform[j] );
				break;
			}
		}

		if( j >= g_studio.cached_numbones )
		{
			matrix3x4 bonematrix;
			Matrix3x4_FromOriginQuat( bonematrix, q[i], pos[i] );
			if( pbones[i].parent == -1 )
			{
				Matrix3x4_ConcatTransforms( g_studio.bonestransform[i], g_studio.rotationmatrix, bonematrix );
				Matrix3x4_Copy( g_studio.lighttransform[i], g_studio.bonestransform[i] );

				// apply client-side effects to the transformation matrix
				R_StudioFxTransform( e, g_studio.bonestransform[i] );
			}
			else
			{
				Matrix3x4_ConcatTransforms( g_studio.bonestransform[i], g_studio.bonestransform[pbones[i].parent], bonematrix );
				Matrix3x4_ConcatTransforms( g_studio.lighttransform[i], g_studio.lighttransform[pbones[i].parent], bonematrix );
			}
		}
	}
}

/*
====================
StudioSetupBones

====================
*/
static void R_StudioSetupBones( cl_entity_t *e )
{
	static vec3_t	pos[MAXSTUDIOBONES];
	static vec4_t	q[MAXSTUDIOBONES];
	static vec3_t	pos2[MAXSTUDIOBONES];
	static vec4_t	q2[MAXSTUDIOBONES];
	static vec3_t	pos3[MAXSTUDIOBONES];
	static vec4_t	q3[MAXSTUDIOBONES];
	static vec3_t	pos4[MAXSTUDIOBONES];
	static vec4_t	q4[MAXSTUDIOBONES];

	if( e->curstate.sequence >= m_pStudioHeader->numseq )
		e->curstate.sequence = 0;

	mstudioseqdesc_t *pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + e->curstate.sequence;
	float f = R_StudioEstimateFrame( e, pseqdesc, g_studio.time );

	mstudioanim_t *panim = gEngfuncs.R_StudioGetAnim( m_pStudioHeader, RI.currentmodel, pseqdesc );
	R_StudioCalcRotations( e, pos, q, pseqdesc, panim, f );

	if( pseqdesc->numblends > 1 )
	{
		panim += m_pStudioHeader->numbones;
		R_StudioCalcRotations( e, pos2, q2, pseqdesc, panim, f );

		float dadt = R_StudioEstimateInterpolant( e );
		float s = (e->curstate.blending[0] * dadt + e->latched.prevblending[0] * (1.0f - dadt)) / 255.0f;

		R_StudioSlerpBones( m_pStudioHeader->numbones, q, pos, q2, pos2, s );

		if( pseqdesc->numblends == 4 )
		{
			panim += m_pStudioHeader->numbones;
			R_StudioCalcRotations( e, pos3, q3, pseqdesc, panim, f );

			panim += m_pStudioHeader->numbones;
			R_StudioCalcRotations( e, pos4, q4, pseqdesc, panim, f );

			s = (e->curstate.blending[0] * dadt + e->latched.prevblending[0] * (1.0f - dadt)) / 255.0f;
			R_StudioSlerpBones( m_pStudioHeader->numbones, q3, pos3, q4, pos4, s );

			s = (e->curstate.blending[1] * dadt + e->latched.prevblending[1] * (1.0f - dadt)) / 255.0f;
			R_StudioSlerpBones( m_pStudioHeader->numbones, q, pos, q3, pos3, s );
		}
	}

	if( g_studio.interpolate && e->latched.sequencetime && ( e->latched.sequencetime + 0.2f > g_studio.time ) && ( e->latched.prevsequence < m_pStudioHeader->numseq ))
	{
		// blend from last sequence
		static vec3_t	pos1b[MAXSTUDIOBONES];
		static vec4_t	q1b[MAXSTUDIOBONES];

		pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + e->latched.prevsequence;
		panim = gEngfuncs.R_StudioGetAnim( m_pStudioHeader, RI.currentmodel, pseqdesc );

		// clip prevframe
		R_StudioCalcRotations( e, pos1b, q1b, pseqdesc, panim, e->latched.prevframe );

		if( pseqdesc->numblends > 1 )
		{
			panim += m_pStudioHeader->numbones;
			R_StudioCalcRotations( e, pos2, q2, pseqdesc, panim, e->latched.prevframe );

			float s = (e->latched.prevseqblending[0]) / 255.0f;
			R_StudioSlerpBones( m_pStudioHeader->numbones, q1b, pos1b, q2, pos2, s );

			if( pseqdesc->numblends == 4 )
			{
				panim += m_pStudioHeader->numbones;
				R_StudioCalcRotations( e, pos3, q3, pseqdesc, panim, e->latched.prevframe );

				panim += m_pStudioHeader->numbones;
				R_StudioCalcRotations( e, pos4, q4, pseqdesc, panim, e->latched.prevframe );

				s = (e->latched.prevseqblending[0]) / 255.0f;
				R_StudioSlerpBones( m_pStudioHeader->numbones, q3, pos3, q4, pos4, s );

				s = (e->latched.prevseqblending[1]) / 255.0f;
				R_StudioSlerpBones( m_pStudioHeader->numbones, q1b, pos1b, q3, pos3, s );
			}
		}

		float s = 1.0f - ( g_studio.time - e->latched.sequencetime ) / 0.2f;
		R_StudioSlerpBones( m_pStudioHeader->numbones, q, pos, q1b, pos1b, s );
	}
	else
	{
		// store prevframe otherwise
		e->latched.prevframe = f;
	}

	mstudiobone_t *pbones = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);

	// calc gait animation
	if( m_pPlayerInfo && m_pPlayerInfo->gaitsequence != 0 )
	{
		qboolean	copy_bones = true;

		if( m_pPlayerInfo->gaitsequence >= m_pStudioHeader->numseq )
			m_pPlayerInfo->gaitsequence = 0;

		pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + m_pPlayerInfo->gaitsequence;

		panim = gEngfuncs.R_StudioGetAnim( m_pStudioHeader, RI.currentmodel, pseqdesc );
		R_StudioCalcRotations( e, pos2, q2, pseqdesc, panim, m_pPlayerInfo->gaitframe );

		for( int i = 0; i < m_pStudioHeader->numbones; i++ )
		{
			if( !Q_strcmp( pbones[i].name, "Bip01 Spine" ))
				copy_bones = false;
			else if( !Q_strcmp( pbones[pbones[i].parent].name, "Bip01 Pelvis" ))
				copy_bones = true;

			if( !copy_bones ) continue;

			VectorCopy( pos2[i], pos[i] );
			Vector4Copy( q2[i], q[i] );
		}
	}

	for( int i = 0; i < m_pStudioHeader->numbones; i++ )
	{
		matrix3x4 bonematrix;
		Matrix3x4_FromOriginQuat( bonematrix, q[i], pos[i] );

		if( pbones[i].parent == -1 )
		{
			Matrix3x4_ConcatTransforms( g_studio.bonestransform[i], g_studio.rotationmatrix, bonematrix );
			Matrix3x4_Copy( g_studio.lighttransform[i], g_studio.bonestransform[i] );

			// apply client-side effects to the transformation matrix
			R_StudioFxTransform( e, g_studio.bonestransform[i] );
		}
		else
		{
			Matrix3x4_ConcatTransforms( g_studio.bonestransform[i], g_studio.bonestransform[pbones[i].parent], bonematrix );
			Matrix3x4_ConcatTransforms( g_studio.lighttransform[i], g_studio.lighttransform[pbones[i].parent], bonematrix );
		}
	}
}

/*
====================
StudioSaveBones

====================
*/
static void R_StudioSaveBones( void )
{
	mstudiobone_t *pbones = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);
	g_studio.cached_numbones = m_pStudioHeader->numbones;

	for( int i = 0; i < m_pStudioHeader->numbones; i++ )
	{
		Matrix3x4_Copy( g_studio.cached_bonestransform[i], g_studio.bonestransform[i] );
		Matrix3x4_Copy( g_studio.cached_lighttransform[i], g_studio.lighttransform[i] );
		Q_strncpy( g_studio.cached_bonenames[i], pbones[i].name, 32 );
	}
}

/*
====================
StudioBuildNormalTable

NOTE: m_pSubModel must be set
====================
*/
static void R_StudioBuildNormalTable( void )
{
	cl_entity_t	*e = RI.currententity;

	// reset chrome cache
	for( int i = 0; i < m_pStudioHeader->numbones; i++ )
		g_studio.chromeage[i] = 0;

	for( int i = 0; i < m_pSubModel->numverts; i++ )
		g_studio.normaltable[i] = -1;

	for( int j = 0; j < m_pSubModel->nummesh; j++ )
	{
		mstudiomesh_t *pmesh = (mstudiomesh_t *)((byte *)m_pStudioHeader + m_pSubModel->meshindex) + j;
		short *ptricmds = (short *)((byte *)m_pStudioHeader + pmesh->triindex);

		int i;
		while(( i = *( ptricmds++ )))
		{
			if( i < 0 ) i = -i;

			for( ; i > 0; i--, ptricmds += 4 )
			{
				if( ptricmds[0] < 0 || ptricmds[0] >= m_pSubModel->numverts )
					continue;

				if( g_studio.normaltable[ptricmds[0]] < 0 )
					g_studio.normaltable[ptricmds[0]] = ptricmds[1];
			}
		}
	}

	g_studio.chrome_origin[0] = cos( r_glowshellfreq->value * g_studio.time ) * 4000.0f;
	g_studio.chrome_origin[1] = sin( r_glowshellfreq->value * g_studio.time ) * 4000.0f;
	g_studio.chrome_origin[2] = cos( r_glowshellfreq->value * g_studio.time * 0.33f ) * 4000.0f;

	if( e->curstate.rendercolor.r || e->curstate.rendercolor.g || e->curstate.rendercolor.b )
		TriColor4ub( e->curstate.rendercolor.r, e->curstate.rendercolor.g, e->curstate.rendercolor.b, 255 );
	else TriColor4ub( 255, 255, 255, 255 );
}

/*
====================
StudioGenerateNormals

NOTE: m_pSubModel must be set
g_studio.verts must be computed
====================
*/
static void R_StudioGenerateNormals( void )
{
	for( int i = 0; i < m_pSubModel->numverts; i++ )
		VectorClear( g_studio.norms[i] );

	for( int j = 0; j < m_pSubModel->nummesh; j++ )
	{
		mstudiomesh_t *pmesh = (mstudiomesh_t *)((byte *)m_pStudioHeader + m_pSubModel->meshindex) + j;
		short *ptricmds = (short *)((byte *)m_pStudioHeader + pmesh->triindex);

		int i;
		while(( i = *( ptricmds++ )))
		{
			if( i < 0 )
			{
				i = -i;

				if( i > 2 )
				{
					vec3_t e0, e1, norm;
					int v0 = ptricmds[0]; ptricmds += 4;
					int v1 = ptricmds[0]; ptricmds += 4;

					for( i -= 2; i > 0; i--, ptricmds += 4 )
					{
						int v2 = ptricmds[0];

						VectorSubtract( g_studio.verts[v1], g_studio.verts[v0], e0 );
						VectorSubtract( g_studio.verts[v2], g_studio.verts[v0], e1 );
						CrossProduct( e1, e0, norm );

						VectorAdd( g_studio.norms[v0], norm, g_studio.norms[v0] );
						VectorAdd( g_studio.norms[v1], norm, g_studio.norms[v1] );
						VectorAdd( g_studio.norms[v2], norm, g_studio.norms[v2] );

						v1 = v2;
					}
				}
				else
				{
					ptricmds += i;
				}
			}
			else
			{
				if( i > 2 )
				{
					qboolean	odd = false;
					vec3_t e0, e1, norm;
					int v0 = ptricmds[0]; ptricmds += 4;
					int v1 = ptricmds[0]; ptricmds += 4;

					for( i -= 2; i > 0; i--, ptricmds += 4 )
					{
						int v2 = ptricmds[0];

						VectorSubtract( g_studio.verts[v1], g_studio.verts[v0], e0 );
						VectorSubtract( g_studio.verts[v2], g_studio.verts[v0], e1 );
						CrossProduct( e1, e0, norm );

						VectorAdd( g_studio.norms[v0], norm, g_studio.norms[v0] );
						VectorAdd( g_studio.norms[v1], norm, g_studio.norms[v1] );
						VectorAdd( g_studio.norms[v2], norm, g_studio.norms[v2] );

						if( odd ) v1 = v2;
						else v0 = v2;

						odd = !odd;
					}
				}
				else
				{
					ptricmds += i;
				}
			}
		}
	}

	for( int i = 0; i < m_pSubModel->numverts; i++ )
		VectorNormalize( g_studio.norms[i] );
}

/*
====================
StudioSetupChrome

====================
*/
static void R_StudioSetupChrome( float *pchrome, int bone, vec3_t normal )
{
	if( g_studio.chromeage[bone] != g_studio.framecount )
	{
		// calculate vectors from the viewer to the bone. This roughly adjusts for position
		vec3_t	chromeupvec;	// g_studio.chrome t vector in world reference frame
		vec3_t	chromerightvec;	// g_studio.chrome s vector in world reference frame
		vec3_t	tmp;		// vector pointing at bone in world reference frame

		VectorNegate( g_studio.chrome_origin, tmp );
		tmp[0] += g_studio.lighttransform[bone][0][3];
		tmp[1] += g_studio.lighttransform[bone][1][3];
		tmp[2] += g_studio.lighttransform[bone][2][3];

		VectorNormalize( tmp );
		CrossProduct( tmp, RI.vright, chromeupvec );
		VectorNormalize( chromeupvec );
		CrossProduct( chromeupvec, tmp, chromerightvec );
		VectorNormalize( chromerightvec );

		Matrix3x4_VectorIRotate( g_studio.lighttransform[bone], chromeupvec, g_studio.chromeup[bone] );
		Matrix3x4_VectorIRotate( g_studio.lighttransform[bone], chromerightvec, g_studio.chromeright[bone] );

		g_studio.chromeage[bone] = g_studio.framecount;
	}

	// calc s coord
	float n = DotProduct( normal, g_studio.chromeright[bone] );
	pchrome[0] = (n + 1.0f) * 32.0f;

	// calc t coord
	n = DotProduct( normal, g_studio.chromeup[bone] );
	pchrome[1] = (n + 1.0f) * 32.0f;
}

/*
====================
StudioCalcAttachments

====================
*/
static void R_StudioCalcAttachments( void )
{
	// calculate attachment points
	mstudioattachment_t *pAtt = (mstudioattachment_t *)((byte *)m_pStudioHeader + m_pStudioHeader->attachmentindex);

	for( int i = 0; i < Q_min( (int)ARRAYSIZE( RI.currententity->attachment ), m_pStudioHeader->numattachments ); i++ )
	{
		Matrix3x4_VectorTransform( g_studio.lighttransform[pAtt[i].bone], pAtt[i].org, RI.currententity->attachment[i] );
	}
}

/*
===============
pfnStudioSetupModel

===============
*/
static void R_StudioSetupModel( int bodypart, void **ppbodypart, void **ppsubmodel )
{
	if( bodypart < 0 || bodypart >= m_pStudioHeader->numbodyparts )
		bodypart = 0;

	m_pBodyPart = (mstudiobodyparts_t *)((byte *)m_pStudioHeader + m_pStudioHeader->bodypartindex) + bodypart;

	int index = 0;

	if( m_pBodyPart->base > 0 && m_pBodyPart->nummodels > 0 )
		index = RI.currententity->curstate.body / m_pBodyPart->base % m_pBodyPart->nummodels;

	m_pSubModel = (mstudiomodel_t *)((byte *)m_pStudioHeader + m_pBodyPart->modelindex) + index;

	if( ppbodypart ) *ppbodypart = m_pBodyPart;
	if( ppsubmodel ) *ppsubmodel = m_pSubModel;
}

/*
===============
R_StudioCheckBBox

===============
*/
static int R_StudioCheckBBox( void )
{
	if( !RI.currententity || !RI.currentmodel )
		return false;

	return R_StudioComputeBBox( NULL );
}

/*
===============
pfnStudioEntityLight

===============
*/
static void R_StudioEntityLight( alight_t *lightinfo )
{
	float		lstrength[MAX_LOCALLIGHTS];
	cl_entity_t	*ent = RI.currententity;

	g_studio.numlocallights = 0;

	if( !ent || !r_dynamic->value )
		return;

	for( int i = 0; i < MAX_LOCALLIGHTS; i++ )
		lstrength[i] = 0;

	vec3_t origin;
	Matrix3x4_OriginFromMatrix( g_studio.rotationmatrix, origin );
	float dist2 = 1000000.0f;
	int k = 0;

	for( int lnum = 0; lnum < MAX_ELIGHTS; lnum++ )
	{
		dlight_t *el = &tr.elights[lnum];

		if( el->die < g_studio.time || el->radius <= 0.0f )
			continue;

		if(( el->key & 0xFFF ) == ent->index )
		{
			int	att = (el->key >> 12) & 0xF;

			if( att ) VectorCopy( ent->attachment[att], el->origin );
			else VectorCopy( ent->origin, el->origin );
		}

		vec3_t mid;
		VectorSubtract( origin, el->origin, mid );

		float f = DotProduct( mid, mid );
		float r2 = el->radius * el->radius;

		float minstrength;
		if( f > r2 ) minstrength = r2 / f;
		else minstrength = 1.0f;

		if( minstrength > 0.05f )
		{
			if( g_studio.numlocallights >= MAX_LOCALLIGHTS )
			{
				k = -1;
				for( int j = 0; j < g_studio.numlocallights; j++ )
				{
					if( lstrength[j] < dist2 && lstrength[j] < minstrength )
					{
						dist2 = lstrength[j];
						k = j;
					}
				}
			}
			else k = g_studio.numlocallights;

			if( k != -1 )
			{
				g_studio.locallightcolor[k][0] = LinearGammaTable( el->color.r << 2 );
				g_studio.locallightcolor[k][1] = LinearGammaTable( el->color.g << 2 );
				g_studio.locallightcolor[k][2] = LinearGammaTable( el->color.b << 2 );
				g_studio.locallightR2[k] = r2;
				g_studio.locallight[k] = el;
				lstrength[k] = minstrength;

				if( k >= g_studio.numlocallights )
					g_studio.numlocallights = k + 1;
			}
		}
	}
}

/*
===============
R_StudioSetupLighting

===============
*/
static void R_StudioSetupLighting( alight_t *plight )
{
	float	scale = 1.0f;

	if( !m_pStudioHeader || !plight )
		return;

	if( RI.currententity != NULL )
		scale = RI.currententity->curstate.scale;
g_studio.ambientlight = plight->ambientlight;

g_studio.ambientlight +=
    32.0f * bound( 0.0f, r_studio_ambient.value, 1.0f );
#if XASH_WIN32 && !XASH_GLES
	// Add a restrained solar ambient fill without replacing the engine light estimate.
	if( gl_renderer.value > 0.0f && r_sun_ambient.value > 0.0f )
	{
		vec3_t sunDirection, sunColor;
		float sunIntensity = 1.0f;
		R_SunDaytimeGet( sunDirection, sunColor, &sunIntensity, NULL );
		g_studio.ambientlight += 12.0f * bound( 0.0f, r_sun_ambient.value, 12.0f ) * sunIntensity;
	}
#endif
	g_studio.shadelight = plight->shadelight;
	VectorCopy( plight->plightvec, g_studio.lightvec );

	for( int i = 0; i < m_pStudioHeader->numbones; i++ )
	{
		Matrix3x4_VectorIRotate( g_studio.lighttransform[i], plight->plightvec, g_studio.blightvec[i] );
		if( scale > 1.0f ) VectorNormalize( g_studio.blightvec[i] ); // in case model may be scaled
	}

	VectorCopy( plight->color, g_studio.lightcolor );
}

/*
===============
R_StudioLighting

===============
*/
static void R_StudioLighting( float *lv, int bone, int flags, vec3_t normal )
{
	if( FBitSet( flags, STUDIO_NF_FULLBRIGHT ))
	{
		*lv = 1.0f;
		return;
	}

	float illum = g_studio.ambientlight;

	if( FBitSet( flags, STUDIO_NF_FLATSHADE ))
	{
		illum += g_studio.shadelight * 0.8f;
	}
	else
	{
		float lightcos;
		if( bone != -1 ) lightcos = DotProduct( normal, g_studio.blightvec[bone] );
		else lightcos = DotProduct( normal, g_studio.lightvec ); // -1 colinear, 1 opposite
		if( lightcos > 1.0f ) lightcos = 1.0f;

		illum += g_studio.shadelight;

		float r = SHADE_LAMBERT;

 		// do modified hemispherical lighting
		if( r <= 1.0f )
		{
			r += 1.0f;
			lightcos = (( r - 1.0f ) - lightcos) / r;
			if( lightcos > 0.0f )
				illum += g_studio.shadelight * lightcos;
		}
		else
		{
			lightcos = (lightcos + ( r - 1.0f )) / r;
			if( lightcos > 0.0f )
				illum -= g_studio.shadelight * lightcos;
		}

		illum = Q_max( illum, 0.0f );
	}

	illum = Q_min( illum, 255.0f );

	*lv = LightToTexGamma( illum * 4 ) / 1023.0f;
}

/*
====================
R_LightLambert

====================
*/
static void R_LightLambert( vec4_t light[MAX_LOCALLIGHTS], const vec3_t normal, const vec3_t color, byte *out )
{
	if( !g_studio.numlocallights )
	{
		VectorScale( color, 255.0f, out );
		return;
	}

	vec3_t finalLight = { 0, 0, 0 };

	for( int i = 0; i < g_studio.numlocallights; i++ )
	{
		float r = DotProduct( normal, light[i] );
		if( likely( !tr.fFlipViewModel ))
			r = -r;

		if( r > 0.0f )
		{
			if( light[i][3] == 0.0f )
			{
				float r2 = DotProduct( light[i], light[i] );

				if( r2 > 0.0f )
					light[i][3] = g_studio.locallightR2[i] / ( r2 * sqrt( r2 ));
				else light[i][3] = 0.0001f;
			}

			float temp = r * light[i][3];

			vec3_t localLight;
			VectorAddScalar( g_studio.locallightcolor[i], temp, localLight );
			VectorAdd( finalLight, localLight, finalLight );
		}
	}

	if( !VectorIsNull( finalLight ))
	{
		for( int i = 0; i < 3; i++ )
		{
			float c = finalLight[i] + LinearGammaTable( color[i] * 1023.0f );

			if( c > 1023.0f )
				out[i] = 255;
			else
				out[i] = ScreenGammaTable( c ) >> 2;
		}
	}
	else
	{
		VectorScale( color, 255.0f, out );
	}
}

static void R_StudioSetColorArray( short *ptricmds, vec3_t *pstudionorms, byte *color )
{
	float	*lv = (float *)g_studio.lightvalues[ptricmds[1]];

	color[3] = tr.blend * 255;
	R_LightLambert( g_studio.lightpos[ptricmds[0]], pstudionorms[ptricmds[1]], lv, color );
}

static void R_StudioSetColorBegin( short *ptricmds, vec3_t *pstudionorms )
{
	rgba_t color;

	R_StudioSetColorArray( ptricmds, pstudionorms, color );
	pglColor4ubv( color );
}

/*
====================
R_LightStrength

====================
*/
static void R_LightStrength( int bone, vec3_t localpos, vec4_t light[MAX_LOCALLIGHTS] )
{
	if( g_studio.lightage[bone] != g_studio.framecount )
	{
		for( int i = 0; i < g_studio.numlocallights; i++ )
		{
			dlight_t *el = g_studio.locallight[i];
			Matrix3x4_VectorITransform( g_studio.lighttransform[bone], el->origin, g_studio.lightbonepos[bone][i] );
		}

		g_studio.lightage[bone] = g_studio.framecount;
	}

	for( int i = 0; i < g_studio.numlocallights; i++ )
	{
		VectorSubtract( localpos, g_studio.lightbonepos[bone][i], light[i] );
		light[i][3] = 0.0f;
	}
}

/*
===============
R_StudioSetupSkin

===============
*/
static void R_StudioSetupSkin( studiohdr_t *ptexturehdr, int index )
{
	mstudiotexture_t	*ptexture = NULL;

	if( FBitSet( g_nForceFaceFlags, STUDIO_NF_CHROME ))
		return;

	if( ptexturehdr == NULL )
		return;

	int numtextures = ptexturehdr->numtextures;

	// NOTE: user may ignore to call StudioRemapColors and remap_info will be unavailable
	if( m_fDoRemap )
	{
		const remap_info_t *info = gEngfuncs.CL_GetRemapInfoForEntity( RI.currententity );

		if( info->ptexture )
		{
			ptexture = info->ptexture;
			numtextures = info->numtextures;
		}
	}

	if( !ptexture ) ptexture = (mstudiotexture_t *)((byte *)ptexturehdr + ptexturehdr->textureindex); // fallback

	if( r_lightmap->value && !r_fullbright->value )
		GL_Bind( XASH_TEXTURE0, tr.whiteTexture );
	else if( index < 0 || index >= numtextures )
		GL_Bind( XASH_TEXTURE0, tr.defaultTexture );
	else GL_Bind( XASH_TEXTURE0, ptexture[index].index );
}

/*
===============
R_StudioGetTexture

Doesn't changes studio global state at all
===============
*/
mstudiotexture_t *R_StudioGetTexture( cl_entity_t *e )
{
	studiohdr_t *phdr;

	if(( phdr = gEngfuncs.Mod_Extradata( mod_studio, e->model )) == NULL )
		return NULL;

	studiohdr_t *thdr = m_pStudioHeader;
	if( !thdr ) return NULL;

	mstudiotexture_t *ptexture;
	if( m_fDoRemap ) ptexture = gEngfuncs.CL_GetRemapInfoForEntity( e )->ptexture;
	else ptexture = (mstudiotexture_t *)((byte *)thdr + thdr->textureindex);

	return ptexture;
}

static void R_StudioSetRenderamt( int iRenderamt )
{
	if( !RI.currententity ) return;

	RI.currententity->curstate.renderamt = iRenderamt;
	tr.blend = CL_FxBlend( RI.currententity ) / 255.0f;
}

/*
===============
R_StudioSetCullState

sets true for enable backculling (for left-hand viewmodel)
===============
*/
static void R_StudioSetCullState( int iCull )
{
	// This function intentionally does nothing
}

/*
===============
R_StudioRenderShadow

just a prefab for render shadow
===============
*/
static void R_StudioRenderShadow( int iSprite, float *p1, float *p2, float *p3, float *p4 )
{
	if( !p1 || !p2 || !p3 || !p4 )
		return;

	if( TriSpriteTexture( CL_ModelHandle( iSprite ), 0 ))
	{
		TriRenderMode( kRenderTransAlpha );
		TriColor4f( 0.0f, 0.0f, 0.0f, 1.0f );

		pglBegin( GL_QUADS );
			pglTexCoord2f( 0.0f, 0.0f );
			pglVertex3fv( p1 );
			pglTexCoord2f( 0.0f, 1.0f );
			pglVertex3fv( p2 );
			pglTexCoord2f( 1.0f, 1.0f );
			pglVertex3fv( p3 );
			pglTexCoord2f( 1.0f, 0.0f );
			pglVertex3fv( p4 );
		pglEnd();

		TriRenderMode( kRenderNormal );
	}
}

/*
===============
R_StudioMeshCompare

Sorting opaque entities by model type
===============
*/
static int R_StudioMeshCompare( const void *a, const void *b )
{
	if( FBitSet( ((const sortedmesh_t*)a)->flags, STUDIO_NF_ADDITIVE ))
		return 1;

	if( FBitSet( ((const sortedmesh_t*)a)->flags, STUDIO_NF_MASKED ))
		return -1;

	return 0;
}

/*
===============
R_StudioDrawNormalMesh

generic path
===============
*/
static void R_StudioDrawNormalMesh( short *ptricmds, vec3_t *pstudionorms, float s, float t )
{
	int	i;

	while(( i = *( ptricmds++ )))
	{
		if( i < 0 )
		{
			pglBegin( GL_TRIANGLE_FAN );
			i = -i;
		}
		else pglBegin( GL_TRIANGLE_STRIP );

		for( ; i > 0; i--, ptricmds += 4 )
		{
			R_StudioSetColorBegin( ptricmds, pstudionorms );

			pglNormal3fv( g_studio.norms[ptricmds[1]] );
			pglTexCoord2f( ptricmds[2] * s, ptricmds[3] * t );
			pglVertex3fv( g_studio.verts[ptricmds[0]] );
		}

		pglEnd();
	}
}

/*
===============
R_StudioDrawNormalMesh

generic path
===============
*/
static void R_StudioDrawFloatMesh( short *ptricmds, vec3_t *pstudionorms )
{
	int	i;

	while(( i = *( ptricmds++ )))
	{
		if( i < 0 )
		{
			pglBegin( GL_TRIANGLE_FAN );
			i = -i;
		}
		else pglBegin( GL_TRIANGLE_STRIP );

		for( ; i > 0; i--, ptricmds += 4 )
		{
			R_StudioSetColorBegin( ptricmds, pstudionorms );
			pglNormal3fv( g_studio.norms[ptricmds[1]] );
			pglTexCoord2f( HalfToFloat( ptricmds[2] ), HalfToFloat( ptricmds[3] ));
			pglVertex3fv( g_studio.verts[ptricmds[0]] );
		}

		pglEnd();
	}
}

/*
===============
R_StudioDrawNormalMesh

generic path
===============
*/
static void R_StudioDrawChromeMesh( short *ptricmds, vec3_t *pstudionorms, float s, float t, float scale )
{
	int	i;
	qboolean	glowShell = (scale > 0.0f) ? true : false;

	while(( i = *( ptricmds++ )))
	{
		if( i < 0 )
		{
			pglBegin( GL_TRIANGLE_FAN );
			i = -i;
		}
		else pglBegin( GL_TRIANGLE_STRIP );

		for( ; i > 0; i--, ptricmds += 4 )
		{
			int idx;
			if( glowShell )
			{
				color24 *clr = &RI.currententity->curstate.rendercolor;

				idx = g_studio.normaltable[ptricmds[0]];
				float *av = g_studio.verts[ptricmds[0]];
				float *lv = g_studio.norms[ptricmds[0]];
				vec3_t vert;
				VectorMA( av, scale, lv, vert );
				pglColor4ub( clr->r, clr->g, clr->b, 255 );
				pglTexCoord2f( g_studio.chrome[idx][0] * s, g_studio.chrome[idx][1] * t );
				pglVertex3fv( vert );
			}
			else
			{
				idx = ptricmds[1];
				R_StudioSetColorBegin( ptricmds, pstudionorms );
				pglTexCoord2f( g_studio.chrome[idx][0] * s, g_studio.chrome[idx][1] * t );
				pglVertex3fv( g_studio.verts[ptricmds[0]] );
			}
		}

		pglEnd();
	}
}


static int R_StudioBuildIndices( qboolean tri_strip, int vertexState )
{
	// build in indices
	if( vertexState++ < 3 )
	{
		g_studio.arrayelems[g_studio.numelems++] = g_studio.numverts;
	}
	else if( tri_strip )
	{
		// flip triangles between clockwise and counter clockwise
		if( vertexState & 1 )
		{
			// draw triangle [n-2 n-1 n]
			g_studio.arrayelems[g_studio.numelems++] = g_studio.numverts - 2;
			g_studio.arrayelems[g_studio.numelems++] = g_studio.numverts - 1;
			g_studio.arrayelems[g_studio.numelems++] = g_studio.numverts;
		}
		else
		{
			// draw triangle [n-1 n-2 n]
			g_studio.arrayelems[g_studio.numelems++] = g_studio.numverts - 1;
			g_studio.arrayelems[g_studio.numelems++] = g_studio.numverts - 2;
			g_studio.arrayelems[g_studio.numelems++] = g_studio.numverts;
		}
	}
	else
	{
		// draw triangle fan [0 n-1 n]
		g_studio.arrayelems[g_studio.numelems++] = g_studio.numverts - ( vertexState - 1 );
		g_studio.arrayelems[g_studio.numelems++] = g_studio.numverts - 1;
		g_studio.arrayelems[g_studio.numelems++] = g_studio.numverts;
	}

	return vertexState;
}

/*
===============
R_StudioDrawNormalMesh

generic path
===============
*/
static void R_StudioBuildArrayNormalMesh( short *ptricmds, vec3_t *pstudionorms, float s, float t )
{
	int	i;

	while(( i = *( ptricmds++ )))
	{
		int vertexState = 0;
		qboolean tri_strip = true;

		if( i < 0 )
		{
			tri_strip = false;
			i = -i;
		}

		for( ; i > 0; i--, ptricmds += 4 )
		{
			GLubyte *cl = g_studio.arraycolor[g_studio.numverts];

			vertexState = R_StudioBuildIndices( tri_strip, vertexState );

			R_StudioSetColorArray( ptricmds, pstudionorms, cl );

			g_studio.arraycoord[g_studio.numverts][0] = ptricmds[2] * s;
			g_studio.arraycoord[g_studio.numverts][1] = ptricmds[3] * t;
			VectorCopy( g_studio.norms[ptricmds[1]], g_studio.arraynorms[g_studio.numverts] );

			VectorCopy( g_studio.verts[ptricmds[0]], g_studio.arrayverts[g_studio.numverts] );
			g_studio.numverts++;
		}
	}
}

/*
===============
R_StudioDrawNormalMesh

generic path
===============
*/
static void R_StudioBuildArrayFloatMesh( short *ptricmds, vec3_t *pstudionorms )
{
	int	i;

	while(( i = *( ptricmds++ )))
	{
		int vertexState = 0;
		qboolean tri_strip = true;

		if( i < 0 )
		{
			tri_strip = false;
			i = -i;
		}

		for( ; i > 0; i--, ptricmds += 4 )
		{
			GLubyte *cl = g_studio.arraycolor[g_studio.numverts];

			vertexState = R_StudioBuildIndices( tri_strip, vertexState );

			R_StudioSetColorArray( ptricmds, pstudionorms, cl );

			g_studio.arraycoord[g_studio.numverts][0] = HalfToFloat( ptricmds[2] );
			g_studio.arraycoord[g_studio.numverts][1] = HalfToFloat( ptricmds[3] );
			VectorCopy( g_studio.norms[ptricmds[1]], g_studio.arraynorms[g_studio.numverts] );

			VectorCopy( g_studio.verts[ptricmds[0]], g_studio.arrayverts[g_studio.numverts] );
			g_studio.numverts++;
		}
	}
}

/*
===============
R_StudioDrawNormalMesh

generic path
===============
*/
static void R_StudioBuildArrayChromeMesh( short *ptricmds, vec3_t *pstudionorms, float s, float t, float scale )
{
	int	i;
	qboolean	glowShell = (scale > 0.0f) ? true : false;

	while(( i = *( ptricmds++ )))
	{
		int vertexState = 0;
		qboolean tri_strip = true;

		if( i < 0 )
		{
			tri_strip = false;
			i = -i;
		}

		for( ; i > 0; i--, ptricmds += 4 )
		{
			GLubyte *cl = g_studio.arraycolor[g_studio.numverts];

			vertexState = R_StudioBuildIndices( tri_strip, vertexState );

			int idx;
			if( glowShell )
			{
				idx = g_studio.normaltable[ptricmds[0]];
				float *av = g_studio.verts[ptricmds[0]];
				float *lv = g_studio.norms[ptricmds[0]];

				cl[0] = RI.currententity->curstate.rendercolor.r;
				cl[1] = RI.currententity->curstate.rendercolor.g;
				cl[2] = RI.currententity->curstate.rendercolor.b;
				cl[3] = 255;

				vec3_t vert;
				VectorMA( av, scale, lv, vert );
				VectorCopy( vert, g_studio.arrayverts[g_studio.numverts] );
			}
			else
			{
				idx = ptricmds[1];
				R_StudioSetColorArray( ptricmds, pstudionorms, cl );

				VectorCopy( g_studio.verts[ptricmds[0]], g_studio.arrayverts[g_studio.numverts] );
			}

			VectorCopy( g_studio.norms[ptricmds[1]], g_studio.arraynorms[g_studio.numverts] );
			g_studio.arraycoord[g_studio.numverts][0] = g_studio.chrome[idx][0] * s;
			g_studio.arraycoord[g_studio.numverts][1] = g_studio.chrome[idx][1] * t;

			g_studio.numverts++;
		}
	}
}

static void R_StudioDrawArrays( uint startverts, uint startelems )
{
	if( g_studio.numelems == startelems )
		return;

	pglEnableClientState( GL_VERTEX_ARRAY );
	pglVertexPointer( 3, GL_FLOAT, 12, g_studio.arrayverts );

	pglEnableClientState( GL_TEXTURE_COORD_ARRAY );
	pglTexCoordPointer( 2, GL_FLOAT, 0, g_studio.arraycoord );

	pglEnableClientState( GL_NORMAL_ARRAY );
	pglNormalPointer( GL_FLOAT, 0, g_studio.arraynorms );

	if( !( g_nForceFaceFlags & STUDIO_NF_CHROME ) )
	{
		pglEnableClientState( GL_COLOR_ARRAY );
		pglColorPointer( 4, GL_UNSIGNED_BYTE, 0, g_studio.arraycolor );
	}

	GL_DrawRangeElements( GL_TRIANGLES, startverts, g_studio.numverts - 1, g_studio.numelems - startelems, GL_UNSIGNED_SHORT, &g_studio.arrayelems[startelems] );
	pglDisableClientState( GL_VERTEX_ARRAY );
	pglDisableClientState( GL_TEXTURE_COORD_ARRAY );
	pglDisableClientState( GL_NORMAL_ARRAY );
	if( !( g_nForceFaceFlags & STUDIO_NF_CHROME ) )
		pglDisableClientState( GL_COLOR_ARRAY );
}

/*
===============
R_StudioSubmitMesh

===============
*/
static void R_StudioSubmitMesh( short *ptricmds, vec3_t *pstudionorms, float s, float t, float shellscale, int tesslevel )
{
	if( tesslevel > 0 )
	{
		// R_StudioDrawTruformMesh( ptricmds, pstudionorms, s, t, shellscale, tesslevel );
	}
	else if( r_studio_drawelements.value )
	{
		uint startArrayVerts = g_studio.numverts;
		uint startArrayElems = g_studio.numelems;

		if( FBitSet( g_nFaceFlags, STUDIO_NF_CHROME ))
			R_StudioBuildArrayChromeMesh( ptricmds, pstudionorms, s, t, shellscale );
		else if( FBitSet( g_nFaceFlags, STUDIO_NF_UV_COORDS ))
			R_StudioBuildArrayFloatMesh( ptricmds, pstudionorms );
		else
			R_StudioBuildArrayNormalMesh( ptricmds, pstudionorms, s, t );

		R_StudioDrawArrays( startArrayVerts, startArrayElems );
	}
	else
	{
		if( FBitSet( g_nFaceFlags, STUDIO_NF_CHROME ))
			R_StudioDrawChromeMesh( ptricmds, pstudionorms, s, t, shellscale );
		else if( FBitSet( g_nFaceFlags, STUDIO_NF_UV_COORDS ))
			R_StudioDrawFloatMesh( ptricmds, pstudionorms );
		else
			R_StudioDrawNormalMesh( ptricmds, pstudionorms, s, t );
	}
}

/*
===============
R_StudioDrawPoints

===============
*/
static void R_StudioDrawPoints( void )
{
	float		shellscale = 0.0f;
	qboolean		need_sort = false;

	if( !m_pStudioHeader ) return;


	g_studio.numverts = g_studio.numelems = 0;

	int m_skinnum = RI.currententity->curstate.skin;
	mstudiotexture_t *ptexture = (mstudiotexture_t *)((byte *)m_pStudioHeader + m_pStudioHeader->textureindex);
	byte *pvertbone = ((byte *)m_pStudioHeader + m_pSubModel->vertinfoindex);
	byte *pnormbone = ((byte *)m_pStudioHeader + m_pSubModel->norminfoindex);

	mstudiomesh_t *pmesh = (mstudiomesh_t *)((byte *)m_pStudioHeader + m_pSubModel->meshindex);
	vec3_t *pstudioverts = (vec3_t *)((byte *)m_pStudioHeader + m_pSubModel->vertindex);
	vec3_t *pstudionorms = (vec3_t *)((byte *)m_pStudioHeader + m_pSubModel->normindex);

	short *pskinref = (short *)((byte *)m_pStudioHeader + m_pStudioHeader->skinindex);
	if( m_skinnum > 0 && m_skinnum < m_pStudioHeader->numskinfamilies )
		pskinref += (m_skinnum * m_pStudioHeader->numskinref);

	const int numverts = m_pSubModel->numverts;
	const int numnorms = m_pSubModel->numnorms;

	if( FBitSet( m_pStudioHeader->flags, STUDIO_HAS_BONEWEIGHTS ) && m_pSubModel->blendvertinfoindex != 0 && m_pSubModel->blendnorminfoindex != 0 )
	{
		mstudioboneweight_t	*pvertweight = (mstudioboneweight_t *)((byte *)m_pStudioHeader + m_pSubModel->blendvertinfoindex);
		mstudioboneweight_t	*pnormweight = (mstudioboneweight_t *)((byte *)m_pStudioHeader + m_pSubModel->blendnorminfoindex);
		matrix3x4		skinMat;

		for( int i = 0; i < numverts; i++ )
		{
			R_StudioComputeSkinMatrix( &pvertweight[i], skinMat );
			Matrix3x4_VectorTransform( skinMat, pstudioverts[i], g_studio.verts[i] );
			R_LightStrength( pvertbone[i], pstudioverts[i], g_studio.lightpos[i] );
		}

		for( int i = 0; i < numnorms; i++ )
		{
			R_StudioComputeSkinMatrix( &pnormweight[i], skinMat );
			Matrix3x4_VectorRotate( skinMat, pstudionorms[i], g_studio.norms[i] );
		}
	}
	else
	{
		for( int i = 0; i < numverts; i++ )
			Matrix3x4_VectorTransform( g_studio.bonestransform[pvertbone[i]], pstudioverts[i], g_studio.verts[i] );

		for( int i = 0; i < numnorms; i++ )
			Matrix3x4_VectorRotate( g_studio.bonestransform[pnormbone[i]], pstudionorms[i], g_studio.norms[i] );

		for( int i = 0; i < numverts; i++ )
			R_LightStrength( pvertbone[i], pstudioverts[i], g_studio.lightpos[i] );
	}

	// generate shared normals for properly scaling glowing shell
	if( RI.currententity->curstate.renderfx == kRenderFxGlowShell )
	{
		float factor = (1.0f / 128.0f);
		shellscale = Q_max( factor, RI.currententity->curstate.renderamt * factor );
		R_StudioBuildNormalTable();
		R_StudioGenerateNormals();
	}

	int k = 0;
	for( int j = 0; j < m_pSubModel->nummesh; j++ )
	{
		g_nFaceFlags = ptexture[pskinref[pmesh[j].skinref]].flags | g_nForceFaceFlags;

		// fill in sortedmesh info
		g_studio.meshes[j].flags = g_nFaceFlags;
		g_studio.meshes[j].mesh = &pmesh[j];

		if( FBitSet( g_nFaceFlags, STUDIO_NF_MASKED|STUDIO_NF_ADDITIVE ))
			need_sort = true;

		if( RI.currententity->curstate.rendermode == kRenderTransAdd )
		{
			for( int i = 0; i < pmesh[j].numnorms; i++, k++, pstudionorms++, pnormbone++ )
			{
				if( FBitSet( g_nFaceFlags, STUDIO_NF_CHROME ))
					R_StudioSetupChrome( g_studio.chrome[k], *pnormbone, (float *)pstudionorms );
				VectorSet( g_studio.lightvalues[k], tr.blend, tr.blend, tr.blend );
			}
		}
		else
		{
			for( int i = 0; i < pmesh[j].numnorms; i++, k++, pstudionorms++, pnormbone++ )
			{
				float lv_tmp;
				if( FBitSet( m_pStudioHeader->flags, STUDIO_HAS_BONEWEIGHTS ))
					R_StudioLighting( &lv_tmp, -1, g_nFaceFlags, g_studio.norms[k] );
				else R_StudioLighting( &lv_tmp, *pnormbone, g_nFaceFlags, (float *)pstudionorms );

				if( FBitSet( g_nFaceFlags, STUDIO_NF_CHROME ))
					R_StudioSetupChrome( g_studio.chrome[k], *pnormbone, (float *)pstudionorms );
				VectorScale( g_studio.lightcolor, lv_tmp, g_studio.lightvalues[k] );
			}
		}
	}

	if( r_studio_sort_textures.value && need_sort )
	{
		// resort opaque and translucent meshes draw order
		qsort( g_studio.meshes, m_pSubModel->nummesh, sizeof( sortedmesh_t ), R_StudioMeshCompare );
	}

	// NOTE: rewind normals at start
	pstudionorms = (vec3_t *)((byte *)m_pStudioHeader + m_pSubModel->normindex);

	// backface culling for left-handed weapons
	//
	// there is a bug in GoldSrc that sets backface culling to GL_FRONT
	// but doesn't enable OpenGL GL_CULL_FACE. This allows mod developers to disable
	// backface culling through TriAPI call
	//
	// see https://github.com/FWGS/xash3d-fwgs/issues/2517
	if( glState.faceCull != GL_NONE )
	{
		if( R_AllowFlipViewModel( RI.currententity ))
		{
			tr.fFlipViewModel = true;
			GL_Cull( GL_NONE );
		}
		else
		{
			tr.fFlipViewModel = false;
			GL_Cull( GL_FRONT );
		}
	}

	for( int j = 0; j < m_pSubModel->nummesh; j++ )
	{
		float	oldblend = tr.blend;

		pmesh = g_studio.meshes[j].mesh;
		short *ptricmds = (short *)((byte *)m_pStudioHeader + pmesh->triindex);

		g_nFaceFlags = ptexture[pskinref[pmesh->skinref]].flags | g_nForceFaceFlags;

		float s = 1.0f / (float)ptexture[pskinref[pmesh->skinref]].width;
		float t = 1.0f / (float)ptexture[pskinref[pmesh->skinref]].height;

		if( FBitSet( g_nFaceFlags, STUDIO_NF_MASKED ))
		{
			pglEnable( GL_ALPHA_TEST );
			pglAlphaFunc( GL_GREATER, 0.5f );
			pglDepthMask( GL_TRUE );
			if( R_ModelOpaque( RI.currententity->curstate.rendermode ))
				tr.blend = 1.0f;
		}
		else if( FBitSet( g_nFaceFlags, STUDIO_NF_ADDITIVE ))
		{
			if( R_ModelOpaque( RI.currententity->curstate.rendermode ))
			{
				pglBlendFunc( GL_ONE, GL_ONE );
				pglDepthMask( GL_FALSE );
				pglEnable( GL_BLEND );
				R_AllowFog( false );
			}
			else pglBlendFunc( GL_SRC_ALPHA, GL_ONE );
		}

		R_StudioSetupSkin( m_pStudioHeader, pskinref[pmesh->skinref] );

		qboolean pbrActive = false;
		if( !r_lightmap->value && !pglIsEnabled( GL_FOG ) && R_ModelOpaque( RI.currententity->curstate.rendermode )
			&& RI.currententity->curstate.renderfx != kRenderFxGlowShell
			&& !FBitSet( g_nFaceFlags, STUDIO_NF_CHROME|STUDIO_NF_ADDITIVE ))
			pbrActive = R_StudioPBRBegin( R_StudioPBRBaseTexture( pskinref[pmesh->skinref] ), g_nFaceFlags );

		R_StudioSubmitMesh( ptricmds, pstudionorms, s, t, shellscale, 0 );
		if( pbrActive ) R_StudioPBREnd();

		if( FBitSet( g_nFaceFlags, STUDIO_NF_MASKED ))
		{
			pglAlphaFunc( GL_GREATER, DEFAULT_ALPHATEST );
			pglDisable( GL_ALPHA_TEST );
		}
		else if( FBitSet( g_nFaceFlags, STUDIO_NF_ADDITIVE ) && R_ModelOpaque( RI.currententity->curstate.rendermode ))
		{
			pglDepthMask( GL_TRUE );
			pglDisable( GL_BLEND );
			R_AllowFog( true );
		}

		r_stats.c_studio_polys += pmesh->numtris;
		tr.blend = oldblend;
	}
}

/*
===============
R_StudioDrawHulls

===============
*/
static void R_StudioDrawHulls( void )
{
	float alpha = ( r_drawentities->value == 4 ) ? 0.5f : 1.0f;

	GL_Bind( XASH_TEXTURE0, tr.whiteTexture );
	pglTexEnvf( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE );

	for( int i = 0; i < m_pStudioHeader->numhitboxes; i++ )
	{
		mstudiobbox_t	*pbbox = (mstudiobbox_t *)((byte *)m_pStudioHeader + m_pStudioHeader->hitboxindex);
		vec3_t		tmp, p[8];

		for( int j = 0; j < 8; j++ )
		{
			tmp[0] = (j & 1) ? pbbox[i].bbmin[0] : pbbox[i].bbmax[0];
			tmp[1] = (j & 2) ? pbbox[i].bbmin[1] : pbbox[i].bbmax[1];
			tmp[2] = (j & 4) ? pbbox[i].bbmin[2] : pbbox[i].bbmax[2];

			Matrix3x4_VectorTransform( g_studio.bonestransform[pbbox[i].bone], tmp, p[j] );
		}

		int j = (pbbox[i].group % 8);

		TriBegin( TRI_QUADS );
		TriColor4f( hullcolor[j][0], hullcolor[j][1], hullcolor[j][2], alpha );

		for( j = 0; j < 6; j++ )
		{
			float lv;
			VectorClear( tmp );
			tmp[j % 3] = (j < 3) ? 1.0f : -1.0f;
			R_StudioLighting( &lv, pbbox[i].bone, 0, tmp );

			TriBrightness( lv );
			TriVertex3fv( p[boxpnt[j][0]] );
			TriVertex3fv( p[boxpnt[j][1]] );
			TriVertex3fv( p[boxpnt[j][2]] );
			TriVertex3fv( p[boxpnt[j][3]] );
		}
		TriEnd();
	}
}

/*
===============
R_StudioDrawAbsBBox

===============
*/
static void R_StudioDrawAbsBBox( void )
{
	vec3_t	p[8], tmp;

	// looks ugly, skip
	if( RI.currententity == tr.viewent )
		return;

	if( !R_StudioComputeBBox( p ))
		return;

	GL_Bind( XASH_TEXTURE0, tr.whiteTexture );
	TriColor4f( 0.5f, 0.5f, 1.0f, 0.5f );
	TriRenderMode( kRenderTransAdd );

	TriBegin( TRI_QUADS );
	for( int i = 0; i < 6; i++ )
	{
		float lv;
		VectorClear( tmp );
		tmp[i % 3] = (i < 3) ? 1.0f : -1.0f;
		R_StudioLighting( &lv, -1, 0, tmp );

		TriBrightness( lv );
		TriVertex3fv( p[boxpnt[i][0]] );
		TriVertex3fv( p[boxpnt[i][1]] );
		TriVertex3fv( p[boxpnt[i][2]] );
		TriVertex3fv( p[boxpnt[i][3]] );
	}
	TriEnd();
	TriRenderMode( kRenderNormal );
}

/*
===============
R_StudioDrawBones

===============
*/
static void R_StudioDrawBones( void )
{
	mstudiobone_t	*pbones = (mstudiobone_t *) ((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);
	vec3_t		point;

	pglDisable( GL_TEXTURE_2D );

	for( int i = 0; i < m_pStudioHeader->numbones; i++ )
	{
		if( pbones[i].parent >= 0 )
		{
			pglPointSize( 3.0f );
			pglColor3f( 1, 0.7f, 0 );
			pglBegin( GL_LINES );

			Matrix3x4_OriginFromMatrix( g_studio.bonestransform[pbones[i].parent], point );
			pglVertex3fv( point );
			Matrix3x4_OriginFromMatrix( g_studio.bonestransform[i], point );
			pglVertex3fv( point );

			pglEnd();

			pglColor3f( 0, 0, 0.8f );
			pglBegin( GL_POINTS );
			if( pbones[pbones[i].parent].parent != -1 )
			{
				Matrix3x4_OriginFromMatrix( g_studio.bonestransform[pbones[i].parent], point );
				pglVertex3fv( point );
			}
			Matrix3x4_OriginFromMatrix( g_studio.bonestransform[i], point );
			pglVertex3fv( point );
			pglEnd();
		}
		else
		{
			// draw parent bone node
			pglPointSize( 5.0f );
			pglColor3f( 0.8f, 0, 0 );
			pglBegin( GL_POINTS );
			Matrix3x4_OriginFromMatrix( g_studio.bonestransform[i], point );
			pglVertex3fv( point );
			pglEnd();
		}
	}

	pglPointSize( 1.0f );
	pglEnable( GL_TEXTURE_2D );
}

static void R_StudioDrawAttachments( void )
{
	pglDisable( GL_TEXTURE_2D );
	pglDisable( GL_DEPTH_TEST );

	for( int i = 0; i < m_pStudioHeader->numattachments; i++ )
	{
		vec3_t		v[4];

		mstudioattachment_t *pattachments = (mstudioattachment_t *)((byte *)m_pStudioHeader + m_pStudioHeader->attachmentindex);
		Matrix3x4_VectorTransform( g_studio.bonestransform[pattachments[i].bone], pattachments[i].org, v[0] );
		Matrix3x4_VectorTransform( g_studio.bonestransform[pattachments[i].bone], pattachments[i].vectors[0], v[1] );
		Matrix3x4_VectorTransform( g_studio.bonestransform[pattachments[i].bone], pattachments[i].vectors[1], v[2] );
		Matrix3x4_VectorTransform( g_studio.bonestransform[pattachments[i].bone], pattachments[i].vectors[2], v[3] );

		pglBegin( GL_LINES );
		pglColor3f( 1, 0, 0 );
		pglVertex3fv( v[0] );
		pglColor3f( 1, 1, 1 );
		pglVertex3fv (v[1] );
		pglColor3f( 1, 0, 0 );
		pglVertex3fv (v[0] );
		pglColor3f( 1, 1, 1 );
		pglVertex3fv (v[2] );
		pglColor3f( 1, 0, 0 );
		pglVertex3fv (v[0] );
		pglColor3f( 1, 1, 1 );
		pglVertex3fv( v[3] );
		pglEnd();

		pglPointSize( 5.0f );
		pglColor3f( 0, 1, 0 );
		pglBegin( GL_POINTS );
		pglVertex3fv( v[0] );
		pglEnd();
		pglPointSize( 1.0f );
	}

	pglEnable( GL_TEXTURE_2D );
	pglEnable( GL_DEPTH_TEST );
}

/*
===============
R_StudioSetRemapColors

===============
*/
static void R_StudioSetRemapColors( int newTop, int newBottom )
{
	if( gEngfuncs.CL_EntitySetRemapColors( RI.currententity, RI.currentmodel, newTop, newBottom ))
		m_fDoRemap = true;
}

void R_StudioResetPlayerModels( void )
{
	memset( g_studio.player_models, 0, sizeof( g_studio.player_models ));
}

/*
===============
R_StudioSetupPlayerModel

===============
*/
static model_t *R_StudioSetupPlayerModel( int index )
{
	player_info_t  *info = gEngfuncs.pfnPlayerInfo( index );

	if( index < 0 || index >= gp_cl->maxclients )
		return NULL;

	player_model_t *state = &g_studio.player_models[index];

	// g-cont: force for "dev-mode", non-local games and menu preview
	if(( gpGlobals->developer || !ENGINE_GET_PARM( PARM_SINGLEPLAYER_GAME ) || !FBitSet( RI.rvp.flags, RF_DRAW_WORLD ) ) && info->model[0] )
	{
		if( Q_strcmp( state->name, info->model ))
		{
			Q_strncpy( state->name, info->model, sizeof( state->name ));
			state->name[sizeof( state->name ) - 1] = 0;

			Q_snprintf( state->modelname, sizeof( state->modelname ), "models/player/%s/%s.mdl", info->model, info->model );

			if( gEngfuncs.fsapi->FileExists( state->modelname, false ))
				state->model = gEngfuncs.Mod_ForName( state->modelname, false, true );
			else
				state->model = NULL;

			if( !state->model )
				state->model = RI.currententity->model;
		}
	}
	else
	{
		if( state->model != RI.currententity->model )
			state->model = RI.currententity->model;
		state->name[0] = 0;
	}

	return state->model;
}

/*
================
R_GetEntityRenderMode

check for texture flags
================
*/
int R_GetEntityRenderMode( cl_entity_t *ent )
{
	model_t *model = NULL;

	cl_entity_t *oldent = RI.currententity;
	RI.currententity = ent;

	if( ent->player ) // check it for real playermodel
		model = R_StudioSetupPlayerModel( ent->curstate.number - 1 );

	if( !model )
		model = ent->model;

	RI.currententity = oldent;

	studiohdr_t *phdr;
	if(( phdr = gEngfuncs.Mod_Extradata( mod_studio, model )) == NULL )
	{
		if( R_ModelOpaque( ent->curstate.rendermode ))
		{
			// forcing to choose right sorting type
			if(( model && model->type == mod_brush ) && FBitSet( model->flags, MODEL_TRANSPARENT ))
				return kRenderTransAlpha;
		}
		return ent->curstate.rendermode;
	}
	mstudiotexture_t *ptexture = (mstudiotexture_t *)((byte *)phdr + phdr->textureindex);

	int opaque = 0, trans = 0;
	for( int i = 0; i < phdr->numtextures; i++, ptexture++ )
	{
		// ignore chrome & additive it's just a specular-like effect
		if( FBitSet( ptexture->flags, STUDIO_NF_ADDITIVE ) && !FBitSet( ptexture->flags, STUDIO_NF_CHROME ))
			trans++;
		else opaque++;
	}

	// if model is more additive than opaque
	if( trans > opaque )
		return kRenderTransAdd;
	return ent->curstate.rendermode;
}

/*
===============
R_StudioClientEvents

===============
*/
static void R_StudioClientEvents( void )
{
	cl_entity_t	*e = RI.currententity;

	if( g_studio.frametime == 0.0 )
		return; // gamepaused

	// fill attachments with interpolated origin
	if( m_pStudioHeader->numattachments <= 0 )
	{
		Matrix3x4_OriginFromMatrix( g_studio.rotationmatrix, e->attachment[0] );
		Matrix3x4_OriginFromMatrix( g_studio.rotationmatrix, e->attachment[1] );
		Matrix3x4_OriginFromMatrix( g_studio.rotationmatrix, e->attachment[2] );
		Matrix3x4_OriginFromMatrix( g_studio.rotationmatrix, e->attachment[3] );
	}

	if( FBitSet( e->curstate.effects, EF_MUZZLEFLASH ))
	{
		dlight_t	*el = gEngfuncs.CL_AllocElight( 0 );

		ClearBits( e->curstate.effects, EF_MUZZLEFLASH );
		VectorCopy( e->attachment[0], el->origin );
		el->die = gp_cl->time + 0.05f;
		el->color.r = 255;
		el->color.g = 192;
		el->color.b = 64;
		el->decay = 320;
		el->radius = 24;
	}

	int sequence = bound( 0, e->curstate.sequence, m_pStudioHeader->numseq - 1 );
	mstudioseqdesc_t *pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + sequence;

	// no events for this animation
	if( pseqdesc->numevents == 0 )
		return;

	float end = R_StudioEstimateFrame( e, pseqdesc, g_studio.time );
	float start = end - e->curstate.framerate * gp_host->frametime * pseqdesc->fps;
	mstudioevent_t *pevent = (mstudioevent_t *)((byte *)m_pStudioHeader + pseqdesc->eventindex);

	if( e->latched.sequencetime == e->curstate.animtime )
	{
		if( !FBitSet( pseqdesc->flags, STUDIO_LOOPING ))
			start = -0.01f;
	}

	for( int i = 0; i < pseqdesc->numevents; i++ )
	{
		// ignore all non-client-side events
		if( pevent[i].event < EVENT_CLIENT )
			continue;

		if( (float)pevent[i].frame > start && pevent[i].frame <= end )
			gEngfuncs.pfnStudioEvent( &pevent[i], e );
	}
}

/*
===============
R_StudioGetForceFaceFlags

===============
*/
static int R_StudioGetForceFaceFlags( void )
{
	return g_nForceFaceFlags;
}

/*
===============
R_StudioSetForceFaceFlags

===============
*/
static void R_StudioSetForceFaceFlags( int flags )
{
	g_nForceFaceFlags = flags;
}

/*
===============
pfnStudioSetHeader

===============
*/
static void R_StudioSetHeader( studiohdr_t *pheader )
{
	m_pStudioHeader = pheader;
	m_fDoRemap = false;
}

studiohdr_t *R_StudioGetHeader( void )
{
	return m_pStudioHeader;
}

/*
===============
R_StudioSetRenderModel

===============
*/
static void R_StudioSetRenderModel( model_t *model )
{
	RI.currentmodel = model;
}

/*
===============
R_StudioSetupRenderer

===============
*/
static void R_StudioSetupRenderer( int rendermode )
{
	studiohdr_t	*phdr = m_pStudioHeader;

	if( rendermode > kRenderTransAdd ) rendermode = 0;
	g_studio.rendermode = bound( 0, rendermode, kRenderTransAdd );

	if( g_studio.rendermode == kRenderTransAdd || g_studio.rendermode == kRenderGlow )
		R_AllowFog( false );

	pglTexEnvf( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE );
	pglDisable( GL_ALPHA_TEST );
	pglShadeModel( GL_SMOOTH );

	// a point to setup local to world transform for boneweighted models
	if( phdr && FBitSet( phdr->flags, STUDIO_HAS_BONEINFO ))
	{
		// NOTE: extended boneinfo goes immediately after bones
		mstudioboneinfo_t *boneinfo = (mstudioboneinfo_t *)((byte *)phdr + phdr->boneindex + phdr->numbones * sizeof( mstudiobone_t ));

		for( int i = 0; i < phdr->numbones; i++ )
			Matrix3x4_ConcatTransforms( g_studio.worldtransform[i], g_studio.bonestransform[i], boneinfo[i].poseToBone );
	}
}

/*
===============
R_StudioRestoreRenderer

===============
*/
static void R_StudioRestoreRenderer( void )
{
	if( g_studio.rendermode != kRenderNormal )
		pglDisable( GL_BLEND );

	if( g_studio.rendermode == kRenderTransAdd || g_studio.rendermode == kRenderGlow )
		R_AllowFog( true );

	pglTexEnvf( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE );
	pglShadeModel( GL_FLAT );
	m_fDoRemap = false;
}

/*
===============
R_StudioSetChromeOrigin

===============
*/
static void R_StudioSetChromeOrigin( void )
{
	VectorCopy( RI.rvp.vieworigin, g_studio.chrome_origin );
}

/*
===============
R_StudioDrawPointsShadow

===============
*/
static void R_StudioDrawPointsShadow( void )
{
	vec3_t		point;

	if( FBitSet( RI.currententity->curstate.effects, EF_NOSHADOW ))
		return;

	if( glState.stencilEnabled )
		pglEnable( GL_STENCIL_TEST );

	float vec_x = -g_studio.lightvec[0] * 8.0f;
	float vec_y = -g_studio.lightvec[1] * 8.0f;

	for( int k = 0; k < m_pSubModel->nummesh; k++ )
	{
		mstudiomesh_t *pmesh = (mstudiomesh_t *)((byte *)m_pStudioHeader + m_pSubModel->meshindex) + k;
		short *ptricmds = (short *)((byte *)m_pStudioHeader + pmesh->triindex);

		r_stats.c_studio_polys += pmesh->numtris;

		int i;
		while(( i = *( ptricmds++ )))
		{
			if( i < 0 )
			{
				pglBegin( GL_TRIANGLE_FAN );
				i = -i;
			}
			else
			{
				pglBegin( GL_TRIANGLE_STRIP );
			}


			for( ; i > 0; i--, ptricmds += 4 )
			{
				float *av = g_studio.verts[ptricmds[0]];
				point[0] = av[0] - (vec_x * ( av[2] - g_studio.lightspot[2] ));
				point[1] = av[1] - (vec_y * ( av[2] - g_studio.lightspot[2] ));
				point[2] = g_studio.lightspot[2] + 1.0f;

				pglVertex3fv( point );
			}

			pglEnd();
		}
	}

	if( glState.stencilEnabled )
		pglDisable( GL_STENCIL_TEST );
}

/*
===============
GL_StudioSetRenderMode

set rendermode for studiomodel
===============
*/
static void GL_StudioSetRenderMode( int rendermode )
{
	switch( rendermode )
	{
	case kRenderNormal:
		break;
	case kRenderTransColor:
		pglBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
		pglTexEnvi( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE );
		pglEnable( GL_BLEND );
		break;
	case kRenderTransAdd:
		pglTexEnvf( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE );
		pglColor4f( tr.blend, tr.blend, tr.blend, 1.0f );
		pglBlendFunc( GL_ONE, GL_ONE );
		pglDepthMask( GL_FALSE );
		pglEnable( GL_BLEND );
		break;
	default:
		pglTexEnvf( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE );
		pglBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
		pglColor4f( 1.0f, 1.0f, 1.0f, tr.blend );
		pglDepthMask( GL_TRUE );
		pglEnable( GL_BLEND );
		break;
	}
}

/*
===============
GL_StudioDrawShadow

g-cont: don't modify this code it's 100% matched with
original GoldSrc code and used in some mods to enable
studio shadows with some asm tricks
===============
*/
static void GL_StudioDrawShadow( void )
{
	pglDepthMask( GL_TRUE );

	if( r_shadows.value && g_studio.rendermode != kRenderTransAdd && !FBitSet( RI.currentmodel->flags, STUDIO_AMBIENT_LIGHT ))
	{
		float	color = 1.0f - (tr.blend * 0.5f);

		pglDisable( GL_TEXTURE_2D );
		pglBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
		pglEnable( GL_BLEND );
		pglColor4f( 0.0f, 0.0f, 0.0f, 1.0f - color );

		pglDepthFunc( GL_LESS );
		R_StudioDrawPointsShadow();
		pglDepthFunc( GL_LEQUAL );

		pglEnable( GL_TEXTURE_2D );
		pglDisable( GL_BLEND );
		pglColor4f( 1.0f, 1.0f, 1.0f, 1.0f );
		pglShadeModel( GL_SMOOTH );
	}
}

/*
====================
StudioRenderFinal

====================
*/
static void R_StudioRenderFinal( void )
{
	int rendermode = R_StudioGetForceFaceFlags() ? kRenderTransAdd : RI.currententity->curstate.rendermode;
	R_StudioSetupRenderer( rendermode );

	if( r_drawentities->value == 2 )
	{
		R_StudioDrawBones();
	}
	else if( r_drawentities->value == 3 )
	{
		R_StudioDrawHulls();
	}
	else
	{
		for( int i = 0; i < m_pStudioHeader->numbodyparts; i++ )
		{
			R_StudioSetupModel( i, (void**)&m_pBodyPart, (void**)&m_pSubModel );

			GL_StudioSetRenderMode( rendermode );
			R_StudioDrawPoints();
			GL_StudioDrawShadow();
		}
	}

	if( r_drawentities->value == 4 )
	{
		TriRenderMode( kRenderTransAdd );
		R_StudioDrawHulls( );
		TriRenderMode( kRenderNormal );
	}

	if( r_drawentities->value == 5 )
	{
		R_StudioDrawAbsBBox( );
	}

	if( r_drawentities->value == 6 )
	{
		R_StudioDrawAttachments();
	}

	if( r_drawentities->value == 7 )
	{
		vec3_t	origin;

		pglDisable( GL_TEXTURE_2D );
		pglDisable( GL_DEPTH_TEST );

		Matrix3x4_OriginFromMatrix( g_studio.rotationmatrix, origin );

		pglBegin( GL_LINES );
		pglColor3f( 1, 0.5, 0 );
		pglVertex3fv( origin );
		pglVertex3fv( g_studio.lightspot );
		pglEnd();

		pglBegin( GL_LINES );
		pglColor3f( 0, 0.5, 1 );
		VectorMA( g_studio.lightspot, -64.0f, g_studio.lightvec, origin );
		pglVertex3fv( g_studio.lightspot );
		pglVertex3fv( origin );
		pglEnd();

		pglPointSize( 5.0f );
		pglColor3f( 1, 0, 0 );
		pglBegin( GL_POINTS );
		pglVertex3fv( g_studio.lightspot );
		pglEnd();
		pglPointSize( 1.0f );

		pglEnable( GL_DEPTH_TEST );
		pglEnable( GL_TEXTURE_2D );
	}

	R_StudioRestoreRenderer();
}

/*
====================
StudioRenderModel

====================
*/
static void R_StudioRenderModel( void )
{
	R_StudioSetChromeOrigin();
	R_StudioSetForceFaceFlags( 0 );

	if( RI.currententity->curstate.renderfx == kRenderFxGlowShell )
	{
		RI.currententity->curstate.renderfx = kRenderFxNone;

		R_StudioRenderFinal( );

		R_StudioSetForceFaceFlags( STUDIO_NF_CHROME );
		TriSpriteTexture( gEngfuncs.GetDefaultSprite( REF_CHROME_SPRITE ), 0 );
		RI.currententity->curstate.renderfx = kRenderFxGlowShell;

		R_StudioRenderFinal( );
	}
	else
	{
		R_StudioRenderFinal( );
	}
}

/*
====================
StudioEstimateGait

====================
*/
static void R_StudioEstimateGait( entity_state_t *pplayer )
{
	vec3_t	est_velocity;
	float dt = bound( 0.0f, g_studio.frametime, 1.0f );

	if( dt == 0.0f || m_pPlayerInfo->renderframe == tr.realframecount )
	{
		m_flGaitMovement = 0;
		return;
	}

	VectorSubtract( RI.currententity->origin, m_pPlayerInfo->prevgaitorigin, est_velocity );
	VectorCopy( RI.currententity->origin, m_pPlayerInfo->prevgaitorigin );
	m_flGaitMovement = VectorLength( est_velocity );

	if( dt <= 0.0f || m_flGaitMovement / dt < 5.0f )
	{
		m_flGaitMovement = 0.0f;
		est_velocity[0] = 0.0f;
		est_velocity[1] = 0.0f;
	}

	if( est_velocity[1] == 0.0f && est_velocity[0] == 0.0f )
	{
		float	flYawDiff = RI.currententity->angles[YAW] - m_pPlayerInfo->gaityaw;

		flYawDiff = flYawDiff - (int)(flYawDiff / 360) * 360;
		if( flYawDiff > 180.0f ) flYawDiff -= 360.0f;
		if( flYawDiff < -180.0f ) flYawDiff += 360.0f;

		if( dt < 0.25f )
			flYawDiff *= dt * 4.0f;
		else flYawDiff *= dt;

		m_pPlayerInfo->gaityaw += flYawDiff;
		m_pPlayerInfo->gaityaw = m_pPlayerInfo->gaityaw - (int)(m_pPlayerInfo->gaityaw / 360) * 360;

		m_flGaitMovement = 0.0f;
	}
	else
	{
		m_pPlayerInfo->gaityaw = ( atan2( est_velocity[1], est_velocity[0] ) * 180 / M_PI_F );
		if( m_pPlayerInfo->gaityaw > 180.0f ) m_pPlayerInfo->gaityaw = 180.0f;
		if( m_pPlayerInfo->gaityaw < -180.0f ) m_pPlayerInfo->gaityaw = -180.0f;
	}

}

/*
====================
StudioProcessGait

====================
*/
static void R_StudioProcessGait( entity_state_t *pplayer )
{
	if( RI.currententity->curstate.sequence >= m_pStudioHeader->numseq )
		RI.currententity->curstate.sequence = 0;

	float dt = bound( 0.0f, g_studio.frametime, 1.0f );

	mstudioseqdesc_t *pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + RI.currententity->curstate.sequence;

	int iBlend;
	R_StudioPlayerBlend( pseqdesc, &iBlend, &RI.currententity->angles[PITCH] );

	RI.currententity->latched.prevangles[PITCH] = RI.currententity->angles[PITCH];
	RI.currententity->curstate.blending[0] = iBlend;
	RI.currententity->latched.prevblending[0] = RI.currententity->curstate.blending[0];
	RI.currententity->latched.prevseqblending[0] = RI.currententity->curstate.blending[0];
	R_StudioEstimateGait( pplayer );

	// calc side to side turning
	float flYaw = RI.currententity->angles[YAW] - m_pPlayerInfo->gaityaw;
	flYaw = flYaw - (int)(flYaw / 360) * 360;
	if( flYaw < -180.0f ) flYaw = flYaw + 360.0f;
	if( flYaw > 180.0f ) flYaw = flYaw - 360.0f;

	if( flYaw > 120.0f )
	{
		m_pPlayerInfo->gaityaw = m_pPlayerInfo->gaityaw - 180.0f;
		m_flGaitMovement = -m_flGaitMovement;
		flYaw = flYaw - 180.0f;
	}
	else if( flYaw < -120.0f )
	{
		m_pPlayerInfo->gaityaw = m_pPlayerInfo->gaityaw + 180.0f;
		m_flGaitMovement = -m_flGaitMovement;
		flYaw = flYaw + 180.0f;
	}

	// adjust torso
	RI.currententity->curstate.controller[0] = ((flYaw / 4.0f) + 30.0f) / (60.0f / 255.0f);
	RI.currententity->curstate.controller[1] = ((flYaw / 4.0f) + 30.0f) / (60.0f / 255.0f);
	RI.currententity->curstate.controller[2] = ((flYaw / 4.0f) + 30.0f) / (60.0f / 255.0f);
	RI.currententity->curstate.controller[3] = ((flYaw / 4.0f) + 30.0f) / (60.0f / 255.0f);
	RI.currententity->latched.prevcontroller[0] = RI.currententity->curstate.controller[0];
	RI.currententity->latched.prevcontroller[1] = RI.currententity->curstate.controller[1];
	RI.currententity->latched.prevcontroller[2] = RI.currententity->curstate.controller[2];
	RI.currententity->latched.prevcontroller[3] = RI.currententity->curstate.controller[3];

	RI.currententity->angles[YAW] = m_pPlayerInfo->gaityaw;
	if( RI.currententity->angles[YAW] < -0 ) RI.currententity->angles[YAW] += 360.0f;
	RI.currententity->latched.prevangles[YAW] = RI.currententity->angles[YAW];

	if( pplayer->gaitsequence >= m_pStudioHeader->numseq )
		pplayer->gaitsequence = 0;

	pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + pplayer->gaitsequence;

	// calc gait frame
	if( pseqdesc->linearmovement[0] > 0 )
		m_pPlayerInfo->gaitframe += (m_flGaitMovement / pseqdesc->linearmovement[0]) * pseqdesc->numframes;
	else m_pPlayerInfo->gaitframe += pseqdesc->fps * dt;

	// do modulo
	m_pPlayerInfo->gaitframe = m_pPlayerInfo->gaitframe - (int)(m_pPlayerInfo->gaitframe / pseqdesc->numframes) * pseqdesc->numframes;
	if( m_pPlayerInfo->gaitframe < 0 ) m_pPlayerInfo->gaitframe += pseqdesc->numframes;
}

/*
===============
R_StudioDrawPlayer

===============
*/
static int R_StudioDrawPlayer( int flags, entity_state_t *pplayer )
{
	alight_t	lighting;
	vec3_t	dir;

	int m_nPlayerIndex = pplayer->number - 1;

	if( m_nPlayerIndex < 0 || m_nPlayerIndex >= gp_cl->maxclients )
		return 0;

	RI.currentmodel = R_StudioSetupPlayerModel( m_nPlayerIndex );
	if( RI.currentmodel == NULL )
		return 0;

	R_StudioSetHeader((studiohdr_t *)gEngfuncs.Mod_Extradata( mod_studio, RI.currentmodel ));

	if( pplayer->gaitsequence )
	{
		m_pPlayerInfo = pfnPlayerInfo( m_nPlayerIndex );
		vec3_t orig_angles = Vec3( RI.currententity->angles );

		R_StudioProcessGait( pplayer );

		m_pPlayerInfo->gaitsequence = pplayer->gaitsequence;
		m_pPlayerInfo = NULL;

		R_StudioSetUpTransform( RI.currententity );
		VectorCopy( orig_angles, RI.currententity->angles );
	}
	else
	{
		RI.currententity->curstate.controller[0] = 127;
		RI.currententity->curstate.controller[1] = 127;
		RI.currententity->curstate.controller[2] = 127;
		RI.currententity->curstate.controller[3] = 127;
		RI.currententity->latched.prevcontroller[0] = RI.currententity->curstate.controller[0];
		RI.currententity->latched.prevcontroller[1] = RI.currententity->curstate.controller[1];
		RI.currententity->latched.prevcontroller[2] = RI.currententity->curstate.controller[2];
		RI.currententity->latched.prevcontroller[3] = RI.currententity->curstate.controller[3];

		m_pPlayerInfo = pfnPlayerInfo( m_nPlayerIndex );
		m_pPlayerInfo->gaitsequence = 0;

		R_StudioSetUpTransform( RI.currententity );
	}

	if( flags & STUDIO_RENDER )
	{
		// see if the bounding box lets us trivially reject, also sets
		if( !R_StudioCheckBBox( ))
			return 0;

		r_stats.c_studio_models_drawn++;
		g_studio.framecount++; // render data cache cookie

		if( m_pStudioHeader->numbodyparts == 0 )
			return 1;
	}

	m_pPlayerInfo = pfnPlayerInfo( m_nPlayerIndex );
	R_StudioSetupBones( RI.currententity );
	R_StudioSaveBones( );

	m_pPlayerInfo->renderframe = tr.realframecount;
	m_pPlayerInfo = NULL;

	if( flags & STUDIO_EVENTS )
	{
		R_StudioCalcAttachments( );
		R_StudioClientEvents( );

		// copy attachments into global entity array
		if( RI.currententity->index > 0 )
		{
			cl_entity_t *ent = CL_GetEntityByIndex( RI.currententity->index );
			memcpy( ent->attachment, RI.currententity->attachment, sizeof( vec3_t ) * 4 );
		}
	}

	if( flags & STUDIO_RENDER )
	{
		// change body if it's a menu entity
		if( cl_himodels->value && ( RI.currentmodel != RI.currententity->model || !FBitSet( RI.rvp.flags, RF_DRAW_WORLD )))
		{
			// show highest resolution multiplayer model
			RI.currententity->curstate.body = 255;
		}

		if( !( !gpGlobals->developer && gp_cl->maxclients == 1 ) && ( RI.currentmodel == RI.currententity->model ))
			RI.currententity->curstate.body = 1; // force helmet

		lighting.plightvec = dir;
		R_EntityDynamicLight( RI.currententity, &lighting, FBitSet( RI.rvp.flags, RF_DRAW_WORLD ) || ( r_lighting_environment.value && RI.currententity == tr.viewent ), g_studio.time, g_studio.lightspot, g_studio.lightvec );

		R_StudioEntityLight( &lighting );

		// model and frame independant
		R_StudioSetupLighting( &lighting );

		m_pPlayerInfo = pfnPlayerInfo( m_nPlayerIndex );

		// get remap colors
		g_nTopColor = m_pPlayerInfo->topcolor;
		g_nBottomColor = m_pPlayerInfo->bottomcolor;

		if( g_nTopColor < 0 ) g_nTopColor = 0;
		if( g_nTopColor > 360 ) g_nTopColor = 360;
		if( g_nBottomColor < 0 ) g_nBottomColor = 0;
		if( g_nBottomColor > 360 ) g_nBottomColor = 360;

		R_StudioSetRemapColors( g_nTopColor, g_nBottomColor );

		R_StudioRenderModel( );
		m_pPlayerInfo = NULL;

		if( pplayer->weaponmodel )
		{
			cl_entity_t	saveent = *RI.currententity;
			model_t		*pweaponmodel = CL_ModelHandle( pplayer->weaponmodel );

			m_pStudioHeader = (studiohdr_t *)gEngfuncs.Mod_Extradata( mod_studio, pweaponmodel );

			R_StudioMergeBones( RI.currententity, pweaponmodel );
			R_StudioSetupLighting( &lighting );
			R_StudioRenderModel( );
			R_StudioCalcAttachments( );

			*RI.currententity = saveent;
		}
	}

	return 1;
}

/*
===============
R_StudioDrawModel

===============
*/
static int R_StudioDrawModel( int flags )
{
	alight_t	lighting;
	vec3_t	dir;

	if( RI.currententity->curstate.renderfx == kRenderFxDeadPlayer )
	{
		if( RI.currententity->curstate.renderamt <= 0 ||
			RI.currententity->curstate.renderamt > gp_cl->maxclients )
			return 0;

		// get copy of player
		entity_state_t deadplayer = *R_StudioGetPlayerState( RI.currententity->curstate.renderamt - 1 );

		// clear weapon, movement state
		deadplayer.number = RI.currententity->curstate.renderamt;
		deadplayer.weaponmodel = 0;
		deadplayer.gaitsequence = 0;

		deadplayer.movetype = MOVETYPE_NONE;
		VectorCopy( RI.currententity->curstate.angles, deadplayer.angles );
		VectorCopy( RI.currententity->curstate.origin, deadplayer.origin );

		g_studio.interpolate = false;
		int result = R_StudioDrawPlayer( flags, &deadplayer ); // draw as though it were a player
		g_studio.interpolate = true;

		return result;
	}

	R_StudioSetHeader((studiohdr_t *)gEngfuncs.Mod_Extradata( mod_studio, RI.currentmodel ));

	R_StudioSetUpTransform( RI.currententity );

	if( flags & STUDIO_RENDER )
	{
		// see if the bounding box lets us trivially reject, also sets
		if( !R_StudioCheckBBox( ))
			return 0;

		r_stats.c_studio_models_drawn++;
		g_studio.framecount++; // render data cache cookie

		if( m_pStudioHeader->numbodyparts == 0 )
			return 1;
	}

	if( RI.currententity->curstate.movetype == MOVETYPE_FOLLOW )
		R_StudioMergeBones( RI.currententity, RI.currentmodel );
	else R_StudioSetupBones( RI.currententity );

	R_StudioSaveBones();

	if( flags & STUDIO_EVENTS )
	{
		R_StudioCalcAttachments( );
		R_StudioClientEvents( );

		// copy attachments into global entity array
		if( RI.currententity->index > 0 )
		{
			cl_entity_t *ent = CL_GetEntityByIndex( RI.currententity->index );
			memcpy( ent->attachment, RI.currententity->attachment, sizeof( vec3_t ) * 4 );
		}
	}

	if( flags & STUDIO_RENDER )
	{
		lighting.plightvec = dir;
		R_EntityDynamicLight( RI.currententity, &lighting, FBitSet( RI.rvp.flags, RF_DRAW_WORLD ) || ( r_lighting_environment.value && RI.currententity == tr.viewent ), g_studio.time, g_studio.lightspot, g_studio.lightvec );

		R_StudioEntityLight( &lighting );

		// model and frame independant
		R_StudioSetupLighting( &lighting );

		// get remap colors
		g_nTopColor = RI.currententity->curstate.colormap & 0xFF;
		g_nBottomColor = (RI.currententity->curstate.colormap & 0xFF00) >> 8;

		R_StudioSetRemapColors( g_nTopColor, g_nBottomColor );

		R_StudioRenderModel();
	}

	return 1;
}

/*
=================
R_StudioDrawModelInternal
=================
*/
static void R_StudioDrawModelInternal( cl_entity_t *e, int flags )
{
	if( !FBitSet( RI.rvp.flags, RF_DRAW_WORLD ))
	{
		if( e->player )
			R_StudioDrawPlayer( flags, &e->curstate );
		else R_StudioDrawModel( flags );
	}
	else if( unlikely( r_studio_builtin_renderer.value ))
	{
		if( e->player )
			R_StudioDrawPlayer( flags, R_StudioGetPlayerState( e->index - 1 ));
		else R_StudioDrawModel( flags );
	}
	else
	{
		// select the properly method
		if( e->player )
			pStudioDraw->StudioDrawPlayer( flags, R_StudioGetPlayerState( e->index - 1 ));
		else pStudioDraw->StudioDrawModel( flags );
	}
}

static cl_entity_t *R_FindParentEntity( cl_entity_t *e, cl_entity_t **entities, uint num_entities )
{
	for( uint i = 0; i < num_entities; i++ )
	{
		if( entities[i]->index == e->curstate.aiment )
			return entities[i];
	}

	return NULL;
}

/*
=================
R_DrawStudioModel
=================
*/
void R_DrawStudioModel( cl_entity_t *e )
{
	if( FBitSet( RI.rvp.flags, RF_DRAW_CUBEMAP ))
		return;

	R_StudioSetupTimings();

	if( e->player )
	{
		R_StudioDrawModelInternal( e, STUDIO_RENDER|STUDIO_EVENTS );
	}
	else if( e->curstate.movetype == MOVETYPE_FOLLOW )
	{
		cl_entity_t *parent = CL_GetEntityByIndex( e->curstate.aiment );

		if( !parent || !parent->model || parent->model->type != mod_studio )
			return;

		parent = R_FindParentEntity( e, tr.draw_list->solid_entities, tr.draw_list->num_solid_entities );

		if( !parent )
			parent = R_FindParentEntity( e, tr.draw_list->trans_entities, tr.draw_list->num_trans_entities );

		if( parent )
		{
			RI.currententity = parent;
			R_StudioDrawModelInternal( RI.currententity, 0 );
			VectorCopy( RI.currententity->curstate.origin, e->curstate.origin );
			VectorCopy( RI.currententity->origin, e->origin );
			RI.currententity = e;

			R_StudioDrawModelInternal( e, STUDIO_RENDER|STUDIO_EVENTS );
		}
	}
	else
	{
		R_StudioDrawModelInternal( e, STUDIO_RENDER|STUDIO_EVENTS );
	}
}

/*
=================
R_RunViewmodelEvents
=================
*/
void R_RunViewmodelEvents( void )
{
	if( r_drawviewmodel->value == 0 )
		return;

	if( ENGINE_GET_PARM( PARM_THIRDPERSON ))
		return;

	// ignore in thirdperson, camera view or client is died
	if( FBitSet( RI.rvp.flags, RF_DRAW_CUBEMAP ) || ENGINE_GET_PARM( PARM_LOCAL_HEALTH ) <= 0 || !CL_IsViewEntityLocalPlayer())
		return;

	RI.currententity = tr.viewent;

	if( !RI.currententity->model || RI.currententity->model->type != mod_studio )
		return;

	R_StudioSetupTimings();

	vec3_t simorg = Vec3( gp_cl->simorg );
	for( int i = 0; i < 4; i++ )
		VectorCopy( simorg, RI.currententity->attachment[i] );
	RI.currentmodel = RI.currententity->model;

	R_StudioDrawModelInternal( RI.currententity, STUDIO_EVENTS );
}

/*
=================
R_DrawViewModel
=================
*/
void R_DrawViewModel( void )
{
	cl_entity_t	*view = tr.viewent;

	R_GatherPlayerLight( view );

	if( r_drawviewmodel->value == 0 )
		return;

	if( ENGINE_GET_PARM( PARM_THIRDPERSON ))
		return;

	// ignore in thirdperson, camera view or client is died
	if( FBitSet( RI.rvp.flags, RF_DRAW_CUBEMAP ) || ENGINE_GET_PARM( PARM_LOCAL_HEALTH ) <= 0 || !CL_IsViewEntityLocalPlayer())
		return;

	tr.blend = CL_FxBlend( view ) / 255.0f;
	if( !R_ModelOpaque( view->curstate.rendermode ) && tr.blend <= 0.0f )
		return; // invisible ?

	RI.currententity = view;

	if( !RI.currententity->model )
		return;

	// adjust the depth range to prevent view model from poking into walls
	pglDepthRange( gldepthmin, gldepthmin + VIEWMODEL_DEPTH_RANGE * ( gldepthmax - gldepthmin ));
	RI.currentmodel = RI.currententity->model;

	switch( RI.currententity->model->type )
	{
	case mod_alias:
		R_DrawAliasModel( RI.currententity );
		break;
	case mod_studio:
		R_StudioSetupTimings();
		R_StudioDrawModelInternal( RI.currententity, STUDIO_RENDER );
		break;
	}

	// restore depth range
	pglDepthRange( gldepthmin, gldepthmax );
}

/*
====================
R_StudioLoadTexture

load model texture with unique name
====================
*/
static int studio_pbr_maps[MAX_TEXTURES][STUDIO_PBR_MAP_COUNT];
static const char *studio_pbr_suffixes[STUDIO_PBR_MAP_COUNT] =
{
	"ao", "normal", "roughness", "specular",
	"glossiness", "metalness", "emissive", "orm", "envmap", "fabric"
};

static void R_StudioLoadPBRMaps( const char *mdlname, const char *name, int basetex )
{
	char path[128];

	if( basetex <= 0 || basetex >= MAX_TEXTURES )
		return;

	for( int i = 0; i < STUDIO_PBR_MAP_COUNT; i++ )
	{
		if( studio_pbr_maps[basetex][i] )
			continue;

		// DDS material maps are always allowed from textures/<model>/.
		// This keeps Android texture packs independent from host_allow_materials.
		if( R_SearchForTextureReplacement( path, sizeof( path ), mdlname,
			"textures/%s/%s_%s.dds", mdlname, name, studio_pbr_suffixes[i] ))
		{
			int flags = ( i == STUDIO_PBR_NORMAL ) ? TF_NORMALMAP : 0;
			studio_pbr_maps[basetex][i] = GL_LoadTexture( path, NULL, 0, flags );
			continue;
		}

		// Keep legacy TGA material replacements behind the existing cvar.
		if( !Mod_AllowMaterials( ) || !R_SearchForTextureReplacement( path, sizeof( path ), mdlname,
			"materials/%s/%s_%s.tga", mdlname, name, studio_pbr_suffixes[i] ))
			continue;

		int flags = ( i == STUDIO_PBR_NORMAL ) ? TF_NORMALMAP : 0;
		studio_pbr_maps[basetex][i] = GL_LoadTexture( path, NULL, 0, flags );
	}
}

int R_StudioGetPBRTexture( int basetex, int map )
{
	if( basetex <= 0 || basetex >= MAX_TEXTURES || map < 0 || map >= STUDIO_PBR_MAP_COUNT )
		return 0;

	return studio_pbr_maps[basetex][map];
}

static void R_StudioFreePBRMaps( int basetex )
{
	if( basetex <= 0 || basetex >= MAX_TEXTURES )
		return;

	for( int i = 0; i < STUDIO_PBR_MAP_COUNT; i++ )
	{
		if( studio_pbr_maps[basetex][i] )
		{
			GL_FreeTexture( studio_pbr_maps[basetex][i] );
			studio_pbr_maps[basetex][i] = 0;
		}
	}
}

static void R_StudioLoadTexture( model_t *mod, studiohdr_t *phdr, mstudiotexture_t *ptexture )
{
	int		flags = 0;
	char		texname[128], name[128], mdlname[128];
	texture_t		*tx = NULL;
	qboolean load_external = false;

	if( ptexture->flags & STUDIO_NF_NORMALMAP )
		flags |= (TF_NORMALMAP);

	// store some textures for remapping
	if( !Q_strnicmp( ptexture->name, "DM_Base", 7 ) || !Q_strnicmp( ptexture->name, "remap", 5 ))
	{
		char	val[6];

		int i = mod->numtextures;
		mod->textures = (texture_t **)Mem_Realloc( mod->mempool, mod->textures, ( i + 1 ) * sizeof( texture_t* ));
		int size = ptexture->width * ptexture->height + 768;
		tx = Mem_Calloc( mod->mempool, sizeof( *tx ) + size );
		mod->textures[i] = tx;

		// store ranges into anim_min, anim_max etc
		if( !Q_strnicmp( ptexture->name, "DM_Base", 7 ))
		{
			Q_strncpy( tx->name, "DM_Base", sizeof( tx->name ));
			tx->anim_min = PLATE_HUE_START; // topcolor start
			tx->anim_max = PLATE_HUE_END; // topcolor end
			// bottomcolor start always equal is (topcolor end + 1)
			tx->anim_total = SUIT_HUE_END;// bottomcolor end
		}
		else
		{
			Q_strncpy( tx->name, "DM_User", sizeof( tx->name )); // custom remapped
			Q_strncpy( val, ptexture->name + 7, 4 );
			tx->anim_min = bound( 0, Q_atoi( val ), 255 ); // topcolor start
			Q_strncpy( val, ptexture->name + 11, 4 );
			tx->anim_max = bound( 0, Q_atoi( val ), 255 ); // topcolor end
			// bottomcolor start always equal is (topcolor end + 1)
			Q_strncpy( val, ptexture->name + 15, 4 );
			tx->anim_total = bound( 0, Q_atoi( val ), 255 ); // bottomcolor end
		}

		tx->width = ptexture->width;
		tx->height = ptexture->height;

		// the pixels immediately follow the structures
		byte *pixels = (byte *)phdr + ptexture->index;
		memcpy( tx+1, pixels, size );

		ptexture->flags |= STUDIO_NF_COLORMAP;	// yes, this is colormap image
		flags |= TF_FORCE_COLOR;

		mod->numtextures++;	// done
	}

	Q_strncpy( mdlname, mod->name, sizeof( mdlname ));
	COM_FileBase( ptexture->name, name, sizeof( name ));
	COM_StripExtension( mdlname );

	if( FBitSet( ptexture->flags, STUDIO_NF_NOMIPS ))
		SetBits( flags, TF_NOMIPMAP );

	if( FBitSet( gp_host->features, ENGINE_IMPROVED_LINETRACE ) && FBitSet( ptexture->flags, STUDIO_NF_MASKED ))
		flags |= TF_KEEP_SOURCE; // Paranoia2 texture alpha-tracing

	// NOTE: colormaps must have the palette for properly work. Ignore them
	if( !FBitSet( ptexture->flags, STUDIO_NF_COLORMAP ))
	{
		// DDS replacements in textures/<model>/ do not require host_allow_materials.
		if( R_SearchForTextureReplacement( texname, sizeof( texname ), mdlname,
			"textures/%s/%s.dds", mdlname, name ))
		{
			int gl_texturenum = GL_LoadTexture( texname, NULL, 0, flags );
			if(( load_external = gl_texturenum != 0 ))
				ptexture->index = gl_texturenum;
		}

		// Preserve the existing opt-in behavior for TGA replacements.
		if( !load_external && Mod_AllowMaterials( ) &&
			R_SearchForTextureReplacement( texname, sizeof( texname ), mdlname,
				"materials/%s/%s.tga", mdlname, name ))
		{
			int gl_texturenum = GL_LoadTexture( texname, NULL, 0, flags );
			R_TextureReplacementReport( mdlname, gl_texturenum, texname );
			if(( load_external = gl_texturenum != 0 ))
				ptexture->index = gl_texturenum;
		}
	}

	if( !load_external )
	{
		// NOTE: replace index with pointer to start of imagebuffer, ImageLib expected it
		gEngfuncs.Image_SetMDLPointer((byte *)phdr + ptexture->index);
		size_t size = sizeof( mstudiotexture_t ) + ptexture->width * ptexture->height + 768;

		// build the texname
		Q_snprintf( texname, sizeof( texname ), "#%s/%s.mdl", mdlname, name );
		ptexture->index = GL_LoadTexture( texname, (byte *)ptexture, size, flags );
	}

	if( !ptexture->index )
	{
		ptexture->index = tr.defaultTexture;
	}
	else if( tx )
	{
		// duplicate texnum for easy acess
		tx->gl_texturenum = ptexture->index;
	}

	if( ptexture->index != tr.defaultTexture )
		R_StudioLoadPBRMaps( mdlname, name, ptexture->index );
}

/*
=================
Mod_StudioLoadTextures
=================
*/
void Mod_StudioLoadTextures( model_t *mod, void *data )
{
	studiohdr_t	*phdr = (studiohdr_t *)data;

	if( !phdr )
		return;

	mstudiotexture_t *ptexture = (mstudiotexture_t *)(((byte *)phdr) + phdr->textureindex);
	if( phdr->textureindex > 0 )
	{
		for( int i = 0; i < phdr->numtextures; i++ )
			R_StudioLoadTexture( mod, phdr, &ptexture[i] );
	}
}

/*
=================
Mod_StudioUnloadTextures
=================
*/
void Mod_StudioUnloadTextures( void *data )
{
	studiohdr_t	*phdr = (studiohdr_t *)data;

	if( !phdr )
		return;

	mstudiotexture_t *ptexture = (mstudiotexture_t *)(((byte *)phdr) + phdr->textureindex);

	// release all textures
	for( int i = 0; i < phdr->numtextures; i++ )
	{
		R_StudioFreePBRMaps( ptexture[i].index );
		if( ptexture[i].index == tr.defaultTexture )
			continue;
		GL_FreeTexture( ptexture[i].index );
	}
}

static void pfnStudioDynamicLight( cl_entity_t *ent, alight_t *plight )
{
	R_EntityDynamicLight( ent, plight, FBitSet( RI.rvp.flags, RF_DRAW_WORLD ), g_studio.time, g_studio.lightspot, g_studio.lightvec );
}

qboolean R_StudioFillAPI( engine_studio_api_t *api, r_studio_interface_t *pDefaultDraw )
{
	cl_righthand = gEngfuncs.pfnGetCvarPointer( "cl_righthand" );

	api->GetCurrentEntity        = pfnGetCurrentEntity;
	api->PlayerInfo              = pfnPlayerInfo;
	api->GetPlayerState          = R_StudioGetPlayerState;
	api->GetTimes                = pfnGetEngineTimes;
	api->GetViewInfo             = pfnGetViewInfo;
	api->GetModelCounters        = pfnGetModelCounters;
	api->StudioGetBoneTransform  = pfnStudioGetBoneTransform;
	api->StudioGetLightTransform = pfnStudioGetLightTransform;
	api->StudioGetRotationMatrix = pfnStudioGetRotationMatrix;
	api->StudioSetupModel        = R_StudioSetupModel;
	api->StudioCheckBBox         = R_StudioCheckBBox;
	api->StudioDynamicLight      = pfnStudioDynamicLight;
	api->StudioEntityLight       = R_StudioEntityLight;
	api->StudioSetupLighting     = R_StudioSetupLighting;
	api->StudioDrawPoints        = R_StudioDrawPoints;
	api->StudioDrawHulls         = R_StudioDrawHulls;
	api->StudioDrawAbsBBox       = R_StudioDrawAbsBBox;
	api->StudioDrawBones         = R_StudioDrawBones;
	api->StudioSetupSkin         = (void *)R_StudioSetupSkin;
	api->StudioSetRemapColors    = R_StudioSetRemapColors;
	api->SetupPlayerModel        = R_StudioSetupPlayerModel;
	api->StudioClientEvents      = R_StudioClientEvents;
	api->GetForceFaceFlags       = R_StudioGetForceFaceFlags;
	api->SetForceFaceFlags       = R_StudioSetForceFaceFlags;
	api->StudioSetHeader         = (void *)R_StudioSetHeader;
	api->SetRenderModel          = R_StudioSetRenderModel;
	api->SetupRenderer           = R_StudioSetupRenderer;
	api->RestoreRenderer         = R_StudioRestoreRenderer;
	api->SetChromeOrigin         = R_StudioSetChromeOrigin;
	api->GL_StudioDrawShadow     = GL_StudioDrawShadow;
	api->GL_SetRenderMode        = GL_StudioSetRenderMode;
	api->StudioSetRenderamt      = R_StudioSetRenderamt;
	api->StudioSetCullState      = R_StudioSetCullState;
	api->StudioRenderShadow      = R_StudioRenderShadow;

	pDefaultDraw->version         = STUDIO_INTERFACE_VERSION;
	pDefaultDraw->StudioDrawModel  = R_StudioDrawModel;
	pDefaultDraw->StudioDrawPlayer = R_StudioDrawPlayer;

	return true;
}

void R_StudioSetDrawInterface( r_studio_interface_t *pDraw )
{
	pStudioDraw = pDraw;
}
