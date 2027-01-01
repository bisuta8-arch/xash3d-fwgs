/*
gl_soulness.c - full-scene Soulness atmospheric post-processing
*/

#include "gl_local.h"

#ifndef GL_VIEWPORT
#define GL_VIEWPORT 0x0BA2
#endif
#ifndef GL_CURRENT_PROGRAM
#define GL_CURRENT_PROGRAM 0x8B8D
#endif

typedef GLuint (APIENTRY *soul_create_shader_t)( GLenum type );
typedef void (APIENTRY *soul_shader_source_t)( GLuint shader, GLsizei count, const GLcharARB **source, const GLint *length );
typedef void (APIENTRY *soul_compile_shader_t)( GLuint shader );
typedef void (APIENTRY *soul_get_shader_iv_t)( GLuint shader, GLenum pname, GLint *params );
typedef void (APIENTRY *soul_delete_shader_t)( GLuint shader );
typedef GLuint (APIENTRY *soul_create_program_t)( void );
typedef void (APIENTRY *soul_attach_shader_t)( GLuint program, GLuint shader );
typedef void (APIENTRY *soul_bind_attrib_t)( GLuint program, GLuint index, const GLcharARB *name );
typedef void (APIENTRY *soul_link_program_t)( GLuint program );
typedef void (APIENTRY *soul_get_program_iv_t)( GLuint program, GLenum pname, GLint *params );
typedef void (APIENTRY *soul_delete_program_t)( GLuint program );
typedef void (APIENTRY *soul_use_program_t)( GLuint program );
typedef GLint (APIENTRY *soul_get_uniform_t)( GLuint program, const GLcharARB *name );
typedef void (APIENTRY *soul_uniform_1i_t)( GLint location, GLint value );
typedef void (APIENTRY *soul_uniform_1f_t)( GLint location, GLfloat value );
typedef void (APIENTRY *soul_uniform_2f_t)( GLint location, GLfloat x, GLfloat y );
typedef void (APIENTRY *soul_enable_attrib_t)( GLuint index );
typedef void (APIENTRY *soul_disable_attrib_t)( GLuint index );
typedef void (APIENTRY *soul_attrib_pointer_t)( GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const GLvoid *pointer );
typedef void (APIENTRY *soul_draw_arrays_t)( GLenum mode, GLint first, GLsizei count );
typedef void (APIENTRY *soul_active_texture_t)( GLenum texture );
typedef void (APIENTRY *soul_bind_buffer_t)( GLenum target, GLuint buffer );

static soul_create_shader_t      soulCreateShader;
static soul_shader_source_t      soulShaderSource;
static soul_compile_shader_t     soulCompileShader;
static soul_get_shader_iv_t      soulGetShaderiv;
static soul_delete_shader_t      soulDeleteShader;
static soul_create_program_t     soulCreateProgram;
static soul_attach_shader_t      soulAttachShader;
static soul_bind_attrib_t        soulBindAttribLocation;
static soul_link_program_t       soulLinkProgram;
static soul_get_program_iv_t     soulGetProgramiv;
static soul_delete_program_t     soulDeleteProgram;
static soul_use_program_t        soulUseProgram;
static soul_get_uniform_t        soulGetUniformLocation;
static soul_uniform_1i_t         soulUniform1i;
static soul_uniform_1f_t         soulUniform1f;
static soul_uniform_2f_t         soulUniform2f;
static soul_enable_attrib_t      soulEnableVertexAttribArray;
static soul_disable_attrib_t     soulDisableVertexAttribArray;
static soul_attrib_pointer_t     soulVertexAttribPointer;
static soul_draw_arrays_t        soulDrawArrays;
static soul_active_texture_t     soulActiveTexture;
static soul_bind_buffer_t        soulBindBuffer;

static GLuint soulProgram;
static GLuint soulTexture;
static GLuint soulDepthTexture;
static int soulTextureWidth;
static int soulTextureHeight;
static int soulDepthTextureWidth;
static int soulDepthTextureHeight;
static qboolean soulCopyErrorReported;
static qboolean soulDrawErrorReported;
static GLint soulSceneSampler = -1;
static GLint soulTimeUniform = -1;
static GLint soulResolutionUniform = -1;
static GLint soulDepthSampler = -1;
static GLint soulHasDepthUniform = -1;
static GLint soulBloomUniform = -1;
static GLint soulSSRUniform = -1;
static GLint soulSSRIntensityUniform = -1;
static GLint soulReflectionThicknessUniform = -1;
static GLint soulSunShaftsUniform = -1;
static GLint soulGIUniform = -1;
#if XASH_WIN32 && !XASH_GLES
static GLint soulGodRaysUniform = -1;
static GLint soulGodRaysIntensityUniform = -1;
static GLint soulGodRaysDensityUniform = -1;
static GLint soulGodRaysDecayUniform = -1;
static GLint soulGodRaysWeightUniform = -1;
#endif
static qboolean soulAPIReady;
static qboolean soulTriedInit;

static qboolean GL_SoulnessLoadAPI( void )
{
	if( soulAPIReady )
		return true;

	soulCreateShader = (soul_create_shader_t)GL_GetProcAddress( "glCreateShader" );
	soulShaderSource = (soul_shader_source_t)GL_GetProcAddress( "glShaderSource" );
	soulCompileShader = (soul_compile_shader_t)GL_GetProcAddress( "glCompileShader" );
	soulGetShaderiv = (soul_get_shader_iv_t)GL_GetProcAddress( "glGetShaderiv" );
	soulDeleteShader = (soul_delete_shader_t)GL_GetProcAddress( "glDeleteShader" );
	soulCreateProgram = (soul_create_program_t)GL_GetProcAddress( "glCreateProgram" );
	soulAttachShader = (soul_attach_shader_t)GL_GetProcAddress( "glAttachShader" );
	soulBindAttribLocation = (soul_bind_attrib_t)GL_GetProcAddress( "glBindAttribLocation" );
	soulLinkProgram = (soul_link_program_t)GL_GetProcAddress( "glLinkProgram" );
	soulGetProgramiv = (soul_get_program_iv_t)GL_GetProcAddress( "glGetProgramiv" );
	soulDeleteProgram = (soul_delete_program_t)GL_GetProcAddress( "glDeleteProgram" );
	soulUseProgram = (soul_use_program_t)GL_GetProcAddress( "glUseProgram" );
	soulGetUniformLocation = (soul_get_uniform_t)GL_GetProcAddress( "glGetUniformLocation" );
	soulUniform1i = (soul_uniform_1i_t)GL_GetProcAddress( "glUniform1i" );
	soulUniform1f = (soul_uniform_1f_t)GL_GetProcAddress( "glUniform1f" );
	soulUniform2f = (soul_uniform_2f_t)GL_GetProcAddress( "glUniform2f" );
	soulEnableVertexAttribArray = (soul_enable_attrib_t)GL_GetProcAddress( "glEnableVertexAttribArray" );
	soulDisableVertexAttribArray = (soul_disable_attrib_t)GL_GetProcAddress( "glDisableVertexAttribArray" );
	soulVertexAttribPointer = (soul_attrib_pointer_t)GL_GetProcAddress( "glVertexAttribPointer" );
	soulDrawArrays = (soul_draw_arrays_t)GL_GetProcAddress( "glDrawArrays" );
	soulActiveTexture = (soul_active_texture_t)GL_GetProcAddress( "glActiveTexture" );
	soulBindBuffer = (soul_bind_buffer_t)GL_GetProcAddress( "glBindBuffer" );

	if( !soulCreateShader || !soulShaderSource || !soulCompileShader || !soulGetShaderiv
		|| !soulDeleteShader || !soulCreateProgram || !soulAttachShader || !soulBindAttribLocation
		|| !soulLinkProgram || !soulGetProgramiv || !soulDeleteProgram || !soulUseProgram
		|| !soulGetUniformLocation || !soulUniform1i || !soulUniform1f || !soulUniform2f
		|| !soulEnableVertexAttribArray || !soulDisableVertexAttribArray || !soulVertexAttribPointer
		|| !soulDrawArrays || !soulActiveTexture || !soulBindBuffer )
		return false;

	soulAPIReady = true;
	return true;
}

static GLuint GL_SoulnessCompile( GLenum type, const GLcharARB *source )
{
	GLuint shader = soulCreateShader( type );
	GLint compiled = GL_FALSE;

	if( !shader )
		return 0;

	soulShaderSource( shader, 1, &source, NULL );
	soulCompileShader( shader );
	soulGetShaderiv( shader, GL_OBJECT_COMPILE_STATUS_ARB, &compiled );

	if( !compiled )
	{
		soulDeleteShader( shader );
		return 0;
	}

	return shader;
}

static qboolean GL_SoulnessInit( void )
{
	static const GLcharARB vertexSource[] =
		"#version 140\n"
		"in vec2 aPosition;\n"
		"in vec2 aTexCoord;\n"
		"out vec2 vTexCoord;\n"
		"void main() {\n"
		" gl_Position = vec4(aPosition, 0.0, 1.0);\n"
		" vTexCoord = aTexCoord;\n"
		"}\n";
	static const GLcharARB fragmentSource[] =
		"#version 140\n"
		"#ifdef GL_ES\n"
		"precision mediump float;\n"
		"#endif\n"
		"out vec4 fragColor;\n"
		"uniform sampler2D uScene;\n"
		"uniform sampler2D uDepth;\n"
		"uniform vec2 uResolution;\n"
		"uniform float uTime;\n"
		"uniform float uHasDepth;\n"
		"uniform float uBloom;\n"
		"uniform float uSSR;\n"
		"uniform float uSSRIntensity;\n"
		"uniform float uReflectionThickness;\n"
		"uniform float uSunShafts;\n"
		"uniform float uGI;\n"
		"uniform float uGodRays;\n"
		"uniform float uGodRaysIntensity;\n"
		"uniform float uGodRaysDensity;\n"
		"uniform float uGodRaysDecay;\n"
		"uniform float uGodRaysWeight;\n"
		"in vec2 vTexCoord;\n"
		"vec3 bloomSample(vec2 uv) {\n"
		" vec3 c = texture(uScene, uv).rgb;\n"
		" float peak = max(max(c.r, c.g), c.b);\n"
		" float contribution = clamp((peak - 0.72) / max(peak, 0.0001), 0.0, 1.0);\n"
		" return c * contribution;\n"
		"}\n"
		"void main() {\n"
		" vec4 src = texture(uScene, vTexCoord);\n"
		" float luma = dot(src.rgb, vec3(0.299, 0.587, 0.114));\n"
		" vec3 cold = mix(src.rgb, vec3(luma * 0.76, luma * 0.88, luma * 0.94), 0.28);\n"
		" cold = (cold - vec3(0.5)) * 1.08 + vec3(0.5);\n"
		" vec2 p = vTexCoord * 2.0 - 1.0;\n"
		" float vignette = 1.0 - smoothstep(0.35, 1.55, dot(p, p)) * 0.30;\n"
		" float ao = 1.0;\n"
		" vec3 gi = vec3(0.0);\n"
		" vec3 bloom = vec3(0.0);\n"
		" vec3 reflection = vec3(0.0);\n"
		" float sunShafts = 0.0;\n"
		" vec3 godRays = vec3(0.0);\n"
		" if (uBloom > 0.001) {\n"
		"  vec2 bloomStep = 2.0 / max(uResolution, vec2(1.0));\n"
		"  bloom = bloomSample(vTexCoord) * 0.20;\n"
		"  bloom += bloomSample(vTexCoord + vec2(bloomStep.x, 0.0)) * 0.10;\n"
		"  bloom += bloomSample(vTexCoord - vec2(bloomStep.x, 0.0)) * 0.10;\n"
		"  bloom += bloomSample(vTexCoord + vec2(0.0, bloomStep.y)) * 0.10;\n"
		"  bloom += bloomSample(vTexCoord - vec2(0.0, bloomStep.y)) * 0.10;\n"
		"  bloom += bloomSample(vTexCoord + bloomStep) * 0.075;\n"
		"  bloom += bloomSample(vTexCoord - bloomStep) * 0.075;\n"
		"  bloom += bloomSample(vTexCoord + vec2(bloomStep.x, -bloomStep.y)) * 0.075;\n"
		"  bloom += bloomSample(vTexCoord + vec2(-bloomStep.x, bloomStep.y)) * 0.075;\n"
		" }\n"
		" if (uHasDepth > 0.5) {\n"
		"  float depth = texture(uDepth, vTexCoord).r;\n"
		"  vec2 px = 1.0 / max(uResolution, vec2(1.0));\n"
		"  float occ = 0.0;\n"
		"  float bias = max(0.00035, depth * 0.0015);\n"
		"  if (uGI > 0.001) {\n"
		"   vec2 giStep = px * 6.0;\n"
		"   vec2 giOffsets[4];\n"
		"   giOffsets[0] = vec2(giStep.x, 0.0);\n"
		"   giOffsets[1] = vec2(-giStep.x, 0.0);\n"
		"   giOffsets[2] = vec2(0.0, giStep.y);\n"
		"   giOffsets[3] = vec2(0.0, -giStep.y);\n"
		"   float giWeight = 0.0;\n"
		"   for (int giIndex = 0; giIndex < 4; giIndex++) {\n"
		"    vec2 giUV = vTexCoord + giOffsets[giIndex];\n"
		"    float giDepth = texture(uDepth, giUV).r;\n"
		"    float depthMatch = 1.0 - smoothstep(0.002, 0.075, abs(giDepth - depth));\n"
		"    float foregroundReject = step(depth - 0.015, giDepth);\n"
		"    float weight = depthMatch * foregroundReject;\n"
		"    gi += texture(uScene, giUV).rgb * weight;\n"
		"    giWeight += weight;\n"
		"   }\n"
		"   gi = gi / max(giWeight, 1.0) * clamp(uGI, 0.0, 1.5) * 0.22;\n"
		"   gi *= 1.0 - smoothstep(0.94, 1.0, depth);\n"
		"  }\n"
		"  occ += max(depth - texture(uDepth, vTexCoord + vec2(px.x, 0.0)).r - bias, 0.0);\n"
		"  occ += max(depth - texture(uDepth, vTexCoord - vec2(px.x, 0.0)).r - bias, 0.0);\n"
		"  occ += max(depth - texture(uDepth, vTexCoord + vec2(0.0, px.y)).r - bias, 0.0);\n"
		"  occ += max(depth - texture(uDepth, vTexCoord - vec2(0.0, px.y)).r - bias, 0.0);\n"
		"  vec2 diag = px * 1.5;\n"
		"  occ += 0.75 * max(depth - texture(uDepth, vTexCoord + diag).r - bias, 0.0);\n"
		"  occ += 0.75 * max(depth - texture(uDepth, vTexCoord - diag).r - bias, 0.0);\n"
		"  occ += 0.75 * max(depth - texture(uDepth, vTexCoord + vec2(diag.x, -diag.y)).r - bias, 0.0);\n"
		"  occ += 0.75 * max(depth - texture(uDepth, vTexCoord + vec2(-diag.x, diag.y)).r - bias, 0.0);\n"
		"  vec2 wide = px * 2.5;\n"
		"  occ += 0.5 * max(depth - texture(uDepth, vTexCoord + vec2(wide.x, 0.0)).r - bias, 0.0);\n"
		"  occ += 0.5 * max(depth - texture(uDepth, vTexCoord - vec2(wide.x, 0.0)).r - bias, 0.0);\n"
		"  occ += 0.5 * max(depth - texture(uDepth, vTexCoord + vec2(0.0, wide.y)).r - bias, 0.0);\n"
		"  occ += 0.5 * max(depth - texture(uDepth, vTexCoord - vec2(0.0, wide.y)).r - bias, 0.0);\n"
		"  float depthFade = 1.0 - smoothstep(0.92, 0.9995, depth);\n"
		"  float aoAmount = clamp((occ / max(depth, 0.15)) * 5.0, 0.0, 0.34);\n"
		"  ao = 1.0 - depthFade * aoAmount;\n"
		"  if (uSSR > 0.001) {\n"
		"   vec2 px = 1.0 / max(uResolution, vec2(1.0));\n"
		"   float dl = texture(uDepth, vTexCoord - vec2(px.x, 0.0)).r;\n"
		"   float dr = texture(uDepth, vTexCoord + vec2(px.x, 0.0)).r;\n"
		"   float du = texture(uDepth, vTexCoord - vec2(0.0, px.y)).r;\n"
		"   float dd = texture(uDepth, vTexCoord + vec2(0.0, px.y)).r;\n"
		"   vec2 gradient = vec2(dr - dl, dd - du);\n"
		"   float edge = length(gradient);\n"
		"   vec3 tangentX = vec3(2.0 * px.x, 0.0, dr - dl);\n"
		"   vec3 tangentY = vec3(0.0, 2.0 * px.y, dd - du);\n"
		"   vec3 viewNormal = normalize(cross(tangentX, tangentY));\n"
		"   if (viewNormal.z < 0.0) viewNormal = -viewNormal;\n"
		"   vec3 viewIncident = vec3(0.0, 0.0, -1.0);\n"
		"   vec2 reflectedDir = reflect(viewIncident, viewNormal).xy;\n"
		"   if (length(reflectedDir) < 0.0001) reflectedDir = vec2(gradient.x, -gradient.y);\n"
		"   vec2 rayDir = normalize(reflectedDir + vec2(0.00001, 0.00001));\n"
		"   float maxDistance = mix(0.018, 0.085, clamp(1.0 - depth, 0.0, 1.0));\n"
		"   vec2 hitUV = vTexCoord;\n"
		"   float hitConfidence = 0.0;\n"
		"   float hitDistance = 0.0;\n"
		"   float travel = 0.0;\n"
		"   for (int i = 1; i <= 12; i++) {\n"
		"    travel = maxDistance * (float(i) / 12.0);\n"
		"    vec2 sampleUV = vTexCoord + rayDir * travel;\n"
		"    if (sampleUV.x > px.x && sampleUV.y > px.y && sampleUV.x < 1.0 - px.x && sampleUV.y < 1.0 - px.y) {\n"
		"     float sampleDepth = texture(uDepth, sampleUV).r;\n"
		"     float depthDelta = abs(sampleDepth - depth);\n"
		"     float thickness = clamp(uReflectionThickness, 0.001, 0.08);\n"
		"     float candidate = 1.0 - smoothstep(max(0.0001, thickness * 0.075), thickness, depthDelta);\n"
		"     if (candidate > hitConfidence) { hitConfidence = candidate; hitUV = sampleUV; hitDistance = travel; }\n"
		"    }\n"
		"   }\n"
		"   float edgeMask = smoothstep(0.00015, 0.008, edge);\n"
		"   float distanceFade = 1.0 - smoothstep(maxDistance * 0.75, maxDistance, hitDistance);\n"
		"   float reflectionStrength = clamp(uSSR, 0.0, 1.0) * clamp(uSSRIntensity, 0.0, 3.0) * 0.54;\n"
		"   reflection = texture(uScene, hitUV).rgb * edgeMask * hitConfidence * distanceFade * reflectionStrength;\n"
		"  }\n"
		" }\n"
		" if (uGodRays > 0.001 && uHasDepth > 0.5) {\n"
		"  vec2 lightPositionSum = vec2(0.0);\n"
		"  float lightWeightSum = 0.0;\n"
		"  for (int y = 0; y < 6; y++) {\n"
		"   for (int x = 0; x < 6; x++) {\n"
		"    vec2 sourceUV = (vec2(float(x), float(y)) + vec2(0.5)) / 6.0;\n"
		"    float sourceDepth = texture(uDepth, sourceUV).r;\n"
		"    vec3 sourceColor = texture(uScene, sourceUV).rgb;\n"
		"    float sourceLuma = dot(sourceColor, vec3(0.299, 0.587, 0.114));\n"
		"    float sky = smoothstep(0.985, 0.9995, sourceDepth);\n"
		"    float bright = smoothstep(0.62, 0.92, sourceLuma);\n"
		"    float sourceWeight = sky * bright * sourceLuma;\n"
		"    lightPositionSum += sourceUV * sourceWeight;\n"
		"    lightWeightSum += sourceWeight;\n"
		"   }\n"
		"  }\n"
		"  if (lightWeightSum > 0.0001) {\n"
		"   vec2 lightPosition = lightPositionSum / lightWeightSum;\n"
		"   vec2 rayStep = (vTexCoord - lightPosition) * (clamp(uGodRaysDensity, 0.1, 2.0) / 24.0);\n"
		"   vec2 rayUV = vTexCoord;\n"
		"   float illuminationDecay = 1.0;\n"
		"   vec3 rayAccum = vec3(0.0);\n"
		"   for (int rayIndex = 0; rayIndex < 24; rayIndex++) {\n"
		"    rayUV -= rayStep;\n"
		"    vec2 safeUV = clamp(rayUV, vec2(0.001), vec2(0.999));\n"
		"    float rayDepth = texture(uDepth, safeUV).r;\n"
		"    vec3 raySample = texture(uScene, safeUV).rgb;\n"
		"    float rayLuma = dot(raySample, vec3(0.299, 0.587, 0.114));\n"
		"    float skyVisibility = smoothstep(0.985, 0.9995, rayDepth);\n"
		"    float brightPass = smoothstep(0.62, 0.92, rayLuma);\n"
		"    rayAccum += raySample * (skyVisibility * brightPass * illuminationDecay);\n"
		"    illuminationDecay *= clamp(uGodRaysDecay, 0.80, 0.99);\n"
		"   }\n"
		"   godRays = rayAccum * (clamp(uGodRaysIntensity, 0.0, 2.0) * clamp(uGodRaysWeight, 0.0, 2.0) / 24.0);\n"
		"  }\n"
		" }\n"
		" if (uSunShafts > 0.001 && uHasDepth > 0.5) {\n"
		"  vec2 toLight = vec2(0.5, 0.5) - vTexCoord;\n"
		"  float shaftSum = 0.0;\n"
		"  for (int i = 1; i <= 10; i++) {\n"
		"   float t = float(i) / 10.0;\n"
		"   vec2 sampleUV = vTexCoord + toLight * t;\n"
		"   float sampleDepth = texture(uDepth, sampleUV).r;\n"
		"   vec3 sampleColor = texture(uScene, sampleUV).rgb;\n"
		"   float sampleLuma = dot(sampleColor, vec3(0.299, 0.587, 0.114));\n"
		"   float skyMask = smoothstep(0.985, 0.9995, sampleDepth);\n"
		"   float brightMask = smoothstep(0.62, 0.92, sampleLuma);\n"
		"   shaftSum += skyMask * brightMask * (1.0 - t * 0.35);\n"
		"  }\n"
		"  sunShafts = shaftSum * 0.1 * clamp(uSunShafts, 0.0, 1.5);\n"
		" }\n"
		" float grain = fract(sin(dot(gl_FragCoord.xy + uResolution * (uTime * 0.0001), vec2(12.9898, 78.233))) * 43758.5453) - 0.5;\n"
		" vec3 color = cold * vignette * ao + bloom * clamp(uBloom, 0.0, 1.5) + gi + reflection + vec3(0.92, 0.84, 0.68) * sunShafts + godRays + vec3(grain * 0.012);\n"
		" fragColor = vec4(color, src.a);\n"
		"}\n";
	GLuint vertex, fragment;
	GLint linked = GL_FALSE;

	if( soulTriedInit )
		return soulProgram != 0;

	soulTriedInit = true;

	// GLSL 1.40 is part of OpenGL 3.1 and newer.
	if( glConfig.version_major < 3 || ( glConfig.version_major == 3 && glConfig.version_minor < 1 ))
	{
		gEngfuncs.Con_Printf( S_WARN "Soulness GLSL 1.40 requires OpenGL 3.1 or newer\n" );
		return false;
	}

	if( !GL_SoulnessLoadAPI() || !GL_Support( GL_SHADER_GLSL100_EXT ))
		return false;

	vertex = GL_SoulnessCompile( GL_VERTEX_SHADER_ARB, vertexSource );
	if( !vertex )
		return false;

	fragment = GL_SoulnessCompile( GL_FRAGMENT_SHADER_ARB, fragmentSource );
	if( !fragment )
	{
		soulDeleteShader( vertex );
		return false;
	}

	soulProgram = soulCreateProgram();
	if( !soulProgram )
	{
		soulDeleteShader( vertex );
		soulDeleteShader( fragment );
		return false;
	}

	soulAttachShader( soulProgram, vertex );
	soulAttachShader( soulProgram, fragment );
	soulBindAttribLocation( soulProgram, 0, "aPosition" );
	soulBindAttribLocation( soulProgram, 1, "aTexCoord" );
	soulLinkProgram( soulProgram );
	soulGetProgramiv( soulProgram, GL_OBJECT_LINK_STATUS_ARB, &linked );
	soulDeleteShader( vertex );
	soulDeleteShader( fragment );

	if( !linked )
	{
		soulDeleteProgram( soulProgram );
		soulProgram = 0;
		return false;
	}

	soulSceneSampler = soulGetUniformLocation( soulProgram, "uScene" );
	soulTimeUniform = soulGetUniformLocation( soulProgram, "uTime" );
	soulResolutionUniform = soulGetUniformLocation( soulProgram, "uResolution" );
	soulDepthSampler = soulGetUniformLocation( soulProgram, "uDepth" );
	soulHasDepthUniform = soulGetUniformLocation( soulProgram, "uHasDepth" );
	soulBloomUniform = soulGetUniformLocation( soulProgram, "uBloom" );
	soulSSRUniform = soulGetUniformLocation( soulProgram, "uSSR" );
	soulSSRIntensityUniform = soulGetUniformLocation( soulProgram, "uSSRIntensity" );
	soulReflectionThicknessUniform = soulGetUniformLocation( soulProgram, "uReflectionThickness" );
	soulSunShaftsUniform = soulGetUniformLocation( soulProgram, "uSunShafts" );
	soulGIUniform = soulGetUniformLocation( soulProgram, "uGI" );
#if XASH_WIN32 && !XASH_GLES
	soulGodRaysUniform = soulGetUniformLocation( soulProgram, "uGodRays" );
	soulGodRaysIntensityUniform = soulGetUniformLocation( soulProgram, "uGodRaysIntensity" );
	soulGodRaysDensityUniform = soulGetUniformLocation( soulProgram, "uGodRaysDensity" );
	soulGodRaysDecayUniform = soulGetUniformLocation( soulProgram, "uGodRaysDecay" );
	soulGodRaysWeightUniform = soulGetUniformLocation( soulProgram, "uGodRaysWeight" );
#endif
	return true;
}

/*
 * Capture the framebuffer before a Studio mesh is submitted. The same scene
 * textures are used by the fullscreen Soulness pass; this helper only copies
 * and never samples from the framebuffer while it is attached for drawing.
 */
qboolean GL_SoulnessCaptureStudioScene( GLuint *colorTexture, GLuint *depthTexture, GLint viewport[4] )
{
	GLint oldActiveTexture, oldColorBinding, oldDepthBinding;
	GLenum error = GL_NO_ERROR, depthError = GL_NO_ERROR;
	qboolean haveDepth = false;

	if( colorTexture ) *colorTexture = 0;
	if( depthTexture ) *depthTexture = 0;
	if( !colorTexture || !depthTexture || !viewport || !GL_SoulnessLoadAPI() || !GL_Support( GL_DEPTH_TEXTURE ) ||
		glConfig.max_teximage_units < 2 ||
		(GL_RenderTargetsActive() ? (!GL_Support( GL_FRAMEBUFFER_BLIT_EXT ) ||
		 tr.targets.scene.width != tr.targets.screen.width || tr.targets.scene.height != tr.targets.screen.height) :
		 glConfig.msaasamples > 0) )
		return false;

	pglGetIntegerv( GL_VIEWPORT, viewport );
	if( viewport[2] <= 0 || viewport[3] <= 0 )
		return false;

	pglGetIntegerv( GL_ACTIVE_TEXTURE_ARB, &oldActiveTexture );
	soulActiveTexture( GL_TEXTURE0_ARB );
	pglGetIntegerv( GL_TEXTURE_BINDING_2D, &oldColorBinding );
	if( !soulTexture ) pglGenTextures( 1, &soulTexture );
	pglBindTexture( GL_TEXTURE_2D, soulTexture );
	pglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
	pglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
	pglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
	pglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
	while( pglGetError() != GL_NO_ERROR ) {}
#if XASH_WES
	pglCopyTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA, viewport[0], viewport[1], viewport[2], viewport[3], 0 );
	error = pglGetError();
	if( error == GL_NO_ERROR )
	{
		soulTextureWidth = viewport[2];
		soulTextureHeight = viewport[3];
	}
#else
	if( soulTextureWidth != viewport[2] || soulTextureHeight != viewport[3] )
	{
		pglTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA, viewport[2], viewport[3], 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL );
		error = pglGetError();
		if( error == GL_NO_ERROR )
		{
			soulTextureWidth = viewport[2];
			soulTextureHeight = viewport[3];
		}
	}
	if( error == GL_NO_ERROR )
	{
		pglCopyTexSubImage2D( GL_TEXTURE_2D, 0, 0, 0, viewport[0], viewport[1], viewport[2], viewport[3] );
		error = pglGetError();
	}
#endif
	if( error == GL_NO_ERROR )
	{
		soulActiveTexture( GL_TEXTURE1_ARB );
		pglGetIntegerv( GL_TEXTURE_BINDING_2D, &oldDepthBinding );
#if !XASH_WES
		if( !soulDepthTexture ) pglGenTextures( 1, &soulDepthTexture );
		pglBindTexture( GL_TEXTURE_2D, soulDepthTexture );
		pglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
		pglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
		pglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
		pglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
		if( soulDepthTextureWidth != viewport[2] || soulDepthTextureHeight != viewport[3] )
		{
			pglTexImage2D( GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, viewport[2], viewport[3], 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL );
			depthError = pglGetError();
			if( depthError == GL_NO_ERROR )
			{
				soulDepthTextureWidth = viewport[2];
				soulDepthTextureHeight = viewport[3];
			}
		}
		if( depthError == GL_NO_ERROR )
		{
			pglCopyTexSubImage2D( GL_TEXTURE_2D, 0, 0, 0, viewport[0], viewport[1], viewport[2], viewport[3] );
			depthError = pglGetError();
		}
		haveDepth = depthError == GL_NO_ERROR;
#else
		depthError = GL_INVALID_OPERATION;
#endif
		pglBindTexture( GL_TEXTURE_2D, oldDepthBinding );
	}
	soulActiveTexture( GL_TEXTURE0_ARB );
	pglBindTexture( GL_TEXTURE_2D, oldColorBinding );
	soulActiveTexture( oldActiveTexture );

	if( error != GL_NO_ERROR || !haveDepth )
		return false;
	*colorTexture = soulTexture;
	*depthTexture = soulDepthTexture;
	return true;
}

void GL_SoulnessApply( void )
{
	static const GLfloat quad[] = {
		-1.0f, -1.0f, 0.0f, 0.0f,
		 1.0f, -1.0f, 1.0f, 0.0f,
		-1.0f,  1.0f, 0.0f, 1.0f,
		 1.0f,  1.0f, 1.0f, 1.0f
	};
	GLint viewport[4], oldProgram, oldActiveTexture, oldTexture, oldDepthTextureBinding, oldArrayBuffer;
	GLfloat hasDepth = 0.0f;
	GLint oldDepthMask;
	GLenum glError, depthError;
	GLboolean depthTest, blend, cull, scissor;

	if( gl_renderer.value <= 0.0f || !r_soulness.value || !GL_SoulnessInit() )
		return;

	pglGetIntegerv( GL_VIEWPORT, viewport );
	if( viewport[2] <= 0 || viewport[3] <= 0 )
		return;

	pglGetIntegerv( GL_CURRENT_PROGRAM, &oldProgram );
	pglGetIntegerv( GL_ACTIVE_TEXTURE_ARB, &oldActiveTexture );
	pglGetIntegerv( GL_DEPTH_WRITEMASK, &oldDepthMask );
	pglGetIntegerv( GL_ARRAY_BUFFER_BINDING_ARB, &oldArrayBuffer );
	depthTest = pglIsEnabled( GL_DEPTH_TEST );
	blend = pglIsEnabled( GL_BLEND );
	cull = pglIsEnabled( GL_CULL_FACE );
	scissor = pglIsEnabled( GL_SCISSOR_TEST );

	soulActiveTexture( GL_TEXTURE0_ARB );
	pglGetIntegerv( GL_TEXTURE_BINDING_2D, &oldTexture );
	if( !soulTexture )
		pglGenTextures( 1, &soulTexture );

	pglBindTexture( GL_TEXTURE_2D, soulTexture );
	pglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
	pglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
	pglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
	pglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );

	while( pglGetError() != GL_NO_ERROR ) {}
#if XASH_WES
	/* gl-wes-v2 does not implement CopyTexSubImage2D; CopyTexImage2D is available. */
	pglCopyTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA, viewport[0], viewport[1], viewport[2], viewport[3], 0 );
	glError = pglGetError();
	if( glError == GL_NO_ERROR )
	{
		soulTextureWidth = viewport[2];
		soulTextureHeight = viewport[3];
	}
#else
	if( soulTextureWidth != viewport[2] || soulTextureHeight != viewport[3] )
	{
		pglTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA, viewport[2], viewport[3], 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL );
		glError = pglGetError();
		if( glError == GL_NO_ERROR )
		{
			soulTextureWidth = viewport[2];
			soulTextureHeight = viewport[3];
		}
	}
	else
	{
		glError = GL_NO_ERROR;
	}

	if( glError == GL_NO_ERROR )
	{
		pglCopyTexSubImage2D( GL_TEXTURE_2D, 0, 0, 0, viewport[0], viewport[1], viewport[2], viewport[3] );
		glError = pglGetError();
	}
#endif

	soulActiveTexture( GL_TEXTURE1_ARB );
	pglGetIntegerv( GL_TEXTURE_BINDING_2D, &oldDepthTextureBinding );
#if !XASH_WES
	if( glError == GL_NO_ERROR && GL_Support( GL_DEPTH_TEXTURE ) && glConfig.max_teximage_units > 1 && (GL_RenderTargetsActive() ? (GL_Support( GL_FRAMEBUFFER_BLIT_EXT ) && tr.targets.scene.width == tr.targets.screen.width && tr.targets.scene.height == tr.targets.screen.height) : glConfig.msaasamples <= 0))
	{
		if( !soulDepthTexture )
			pglGenTextures( 1, &soulDepthTexture );
		pglBindTexture( GL_TEXTURE_2D, soulDepthTexture );
		pglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
		pglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
		pglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
		pglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
		depthError = GL_NO_ERROR;
		if( soulDepthTextureWidth != viewport[2] || soulDepthTextureHeight != viewport[3] )
		{
			pglTexImage2D( GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, viewport[2], viewport[3], 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL );
			depthError = pglGetError();
			if( depthError == GL_NO_ERROR )
			{
				soulDepthTextureWidth = viewport[2];
				soulDepthTextureHeight = viewport[3];
			}
		}
		if( depthError == GL_NO_ERROR && soulDepthTextureWidth == viewport[2] && soulDepthTextureHeight == viewport[3] )
		{
			pglCopyTexSubImage2D( GL_TEXTURE_2D, 0, 0, 0, viewport[0], viewport[1], viewport[2], viewport[3] );
			depthError = pglGetError();
			if( depthError == GL_NO_ERROR )
				hasDepth = 1.0f;
		}
	}
	else
	{
		pglBindTexture( GL_TEXTURE_2D, oldDepthTextureBinding );
	}
#else
	/* WES has no CopyTexSubImage2D entry point, so leave depth AO disabled. */
	pglBindTexture( GL_TEXTURE_2D, oldDepthTextureBinding );
#endif

	if( glError != GL_NO_ERROR )
	{
		if( !soulCopyErrorReported )
		{
			gEngfuncs.Con_Printf( S_ERROR "Soulness: framebuffer copy failed (OpenGL error 0x%04X); effect skipped.\n", glError );
			soulCopyErrorReported = true;
		}
		soulActiveTexture( GL_TEXTURE0_ARB );
		pglBindTexture( GL_TEXTURE_2D, oldTexture );
		soulActiveTexture( GL_TEXTURE1_ARB );
		pglBindTexture( GL_TEXTURE_2D, oldDepthTextureBinding );
		soulActiveTexture( oldActiveTexture );
		return;
	}

	soulActiveTexture( GL_TEXTURE0_ARB );
	soulBindBuffer( GL_ARRAY_BUFFER_ARB, 0 );
	pglDisable( GL_DEPTH_TEST );
	pglDisable( GL_BLEND );
	pglDisable( GL_CULL_FACE );
	pglDisable( GL_SCISSOR_TEST );
	pglDepthMask( GL_FALSE );

	soulUseProgram( soulProgram );
	soulUniform1i( soulSceneSampler, 0 );
	soulUniform1i( soulDepthSampler, 1 );
	soulUniform1f( soulHasDepthUniform, hasDepth );
	soulUniform1f( soulBloomUniform, bound( 0.0f, r_soulness_bloom.value, 1.5f ));
	soulUniform1f( soulSSRUniform, bound( 0.0f, r_soulness_ssr.value, 1.0f ));
	soulUniform1f( soulSSRIntensityUniform, bound( 0.0f, r_soulness_ssr_intensity.value, 3.0f ));
	soulUniform1f( soulReflectionThicknessUniform, bound( 0.001f, r_soulness_reflection_thickness.value, 0.08f ));
	soulUniform1f( soulSunShaftsUniform, bound( 0.0f, r_soulness_sunshafts.value, 1.5f ));
	soulUniform1f( soulGIUniform, bound( 0.0f, r_soulness_gi.value, 1.5f ));
#if XASH_WIN32 && !XASH_GLES
	soulUniform1f( soulGodRaysUniform, bound( 0.0f, r_soulness_godrays.value, 1.0f ));
	soulUniform1f( soulGodRaysIntensityUniform, bound( 0.0f, r_soulness_godrays_intensity.value, 2.0f ));
	soulUniform1f( soulGodRaysDensityUniform, bound( 0.1f, r_soulness_godrays_density.value, 2.0f ));
	soulUniform1f( soulGodRaysDecayUniform, bound( 0.80f, r_soulness_godrays_decay.value, 0.99f ));
	soulUniform1f( soulGodRaysWeightUniform, bound( 0.0f, r_soulness_godrays_weight.value, 2.0f ));
#endif
	soulUniform1f( soulTimeUniform, gp_cl ? gp_cl->time : 0.0f );
	soulUniform2f( soulResolutionUniform, (float)viewport[2], (float)viewport[3] );

	soulEnableVertexAttribArray( 0 );
	soulEnableVertexAttribArray( 1 );
	soulVertexAttribPointer( 0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof( GLfloat ), quad );
	soulVertexAttribPointer( 1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof( GLfloat ), quad + 2 );
	soulDrawArrays( GL_TRIANGLE_STRIP, 0, 4 );
	glError = pglGetError();
	if( glError != GL_NO_ERROR && !soulDrawErrorReported )
	{
		gEngfuncs.Con_Printf( S_ERROR "Soulness: fullscreen pass failed (OpenGL error 0x%04X).\n", glError );
		soulDrawErrorReported = true;
	}
	soulDisableVertexAttribArray( 0 );
	soulDisableVertexAttribArray( 1 );

	soulBindBuffer( GL_ARRAY_BUFFER_ARB, oldArrayBuffer );
	soulUseProgram( oldProgram );
	pglBindTexture( GL_TEXTURE_2D, oldTexture );
	soulActiveTexture( GL_TEXTURE1_ARB );
	pglBindTexture( GL_TEXTURE_2D, oldDepthTextureBinding );
	soulActiveTexture( oldActiveTexture );

	pglDepthMask( oldDepthMask );
	if( depthTest ) pglEnable( GL_DEPTH_TEST ); else pglDisable( GL_DEPTH_TEST );
	if( blend ) pglEnable( GL_BLEND ); else pglDisable( GL_BLEND );
	if( cull ) pglEnable( GL_CULL_FACE ); else pglDisable( GL_CULL_FACE );
	if( scissor ) pglEnable( GL_SCISSOR_TEST ); else pglDisable( GL_SCISSOR_TEST );
}

void GL_SoulnessShutdown( void )
{
	if( soulProgram && soulDeleteProgram )
		soulDeleteProgram( soulProgram );
	if( soulTexture )
		pglDeleteTextures( 1, &soulTexture );
	if( soulDepthTexture )
		pglDeleteTextures( 1, &soulDepthTexture );

	soulProgram = 0;
	soulTexture = 0;
	soulDepthTexture = 0;
	soulTextureWidth = 0;
	soulTextureHeight = 0;
	soulDepthTextureWidth = 0;
	soulDepthTextureHeight = 0;
	soulCopyErrorReported = false;
	soulDrawErrorReported = false;
	soulSceneSampler = -1;
	soulTimeUniform = -1;
	soulResolutionUniform = -1;
	soulDepthSampler = -1;
	soulHasDepthUniform = -1;
	soulBloomUniform = -1;
	soulSSRUniform = -1;
	soulSSRIntensityUniform = -1;
	soulReflectionThicknessUniform = -1;
	soulSunShaftsUniform = -1;
	soulAPIReady = false;
	soulTriedInit = false;
}
