/*
 * gl_soulness_lite_anim.c
 *
 * Bounds-checked GoldSrc v10 compressed animation sampling. Uses the shared
 * stateless math primitive R_StudioCalcBones(), not the legacy studio renderer.
 */
#include "gl_local.h"
#include "gl_soulness_lite_anim.h"

#include <limits.h>
#include <math.h>

static qboolean SoulnessLiteAnim_RangeValid( const soulness_lite_model_t *model,
	int offset, size_t count, size_t stride )
{
	size_t start;

	if( !model || !model->data || offset < 0 || !stride )
		return false;
	start = (size_t)offset;
	if( count && start < sizeof( studiohdr_t ) )
		return false;
	if( start > model->size || count > ( model->size - start ) / stride )
		return false;
	return true;
}

/*
 * Validate the run-length encoded samples used by one animation channel.
 * Each block contains valid samples and a total frame span. GoldSrc keeps
 * one look-ahead short after the valid samples; the shared sampler may read
 * it at the end of a block.
 */
static qboolean SoulnessLiteAnim_ValidateChannel( const mstudioanim_t *animation,
	size_t animation_size, int channel, int numframes )
{
	size_t offset;
	int covered = 0;

	if( channel < 0 || channel >= 6 )
		return false;
	if( animation->offset[channel] == 0 )
		return true;

	offset = animation->offset[channel];
	while( covered < numframes )
	{
		uint8_t valid, total;
		size_t required;

		if( offset > animation_size || animation_size - offset < sizeof( mstudioanimvalue_t ) )
			return false;

		valid = ((const mstudioanimvalue_t *)((const byte *)animation + offset))->num.valid;
		total = ((const mstudioanimvalue_t *)((const byte *)animation + offset))->num.total;
		if( total == 0 || valid == 0 || valid > total )
			return false;

		/* Header + valid samples + GoldSrc look-ahead sample. */
		required = sizeof( mstudioanimvalue_t ) + ((size_t)valid + 2) * sizeof( int16_t );
		if( required > animation_size - offset )
			return false;

		if( covered > INT_MAX - total )
			return false;
		covered += total;
		offset += sizeof( mstudioanimvalue_t ) + ( (size_t)valid + 1 ) * sizeof( int16_t );
	}
	return true;
}

static void SoulnessLiteAnim_QuaternionToMatrix( const vec4_t q, float matrix[3][4],
	const vec3_t position )
{
	const float x = q[0], y = q[1], z = q[2], w = q[3];
	const float xx = x * x, yy = y * y, zz = z * z;
	const float xy = x * y, xz = x * z, yz = y * z;
	const float wx = w * x, wy = w * y, wz = w * z;

	matrix[0][0] = 1.0f - 2.0f * ( yy + zz );
	matrix[0][1] = 2.0f * ( xy - wz );
	matrix[0][2] = 2.0f * ( xz + wy );
	matrix[0][3] = position[0];

	matrix[1][0] = 2.0f * ( xy + wz );
	matrix[1][1] = 1.0f - 2.0f * ( xx + zz );
	matrix[1][2] = 2.0f * ( yz - wx );
	matrix[1][3] = position[1];

	matrix[2][0] = 2.0f * ( xz - wy );
	matrix[2][1] = 2.0f * ( yz + wx );
	matrix[2][2] = 1.0f - 2.0f * ( xx + yy );
	matrix[2][3] = position[2];
}

static void SoulnessLiteAnim_Concat( float out[3][4], const float parent[3][4],
	const float local[3][4] )
{
	int row, column;

	for( row = 0; row < 3; ++row )
	{
		for( column = 0; column < 3; ++column )
			out[row][column] = parent[row][0] * local[0][column] +
				parent[row][1] * local[1][column] + parent[row][2] * local[2][column];
		out[row][3] = parent[row][0] * local[0][3] +
			parent[row][1] * local[1][3] + parent[row][2] * local[2][3] +
			parent[row][3];
	}
}

qboolean SoulnessLiteAnim_BuildBoneMatrices( const soulness_lite_model_t *model,
	const void *anim_data, size_t anim_size, int numframes, float frame,
	const float controller_adjustments[MAXSTUDIOCONTROLLERS],
	float (*bone_matrices)[3][4], size_t matrix_capacity )
{
	const mstudiobone_t *bones;
	const mstudioanim_t *animations = (const mstudioanim_t *)anim_data;
	vec3_t positions[MAXSTUDIOBONES];
	vec4_t quaternions[MAXSTUDIOBONES];
	float local_matrices[MAXSTUDIOBONES][3][4];
	int i, integer_frame;
	float fraction;

	if( !model || !model->header || !anim_data || !bone_matrices ||
		model->header->numbones <= 0 || model->header->numbones > MAXSTUDIOBONES ||
		matrix_capacity < (size_t)model->header->numbones ||
		numframes <= 0 || !isfinite( frame ) )
		return false;

	if( !SoulnessLiteAnim_RangeValid( model, model->header->boneindex,
		(size_t)model->header->numbones, sizeof( mstudiobone_t ) ))
		return false;

	if( (size_t)model->header->numbones > anim_size / sizeof( mstudioanim_t ) )
		return false;

	if( frame < 0.0f ) frame = 0.0f;
	if( frame > (float)( numframes - 1 )) frame = (float)( numframes - 1 );
	integer_frame = (int)frame;
	fraction = frame - (float)integer_frame;
	bones = (const mstudiobone_t *)( model->data + model->header->boneindex );

	/* Validate the complete blend before sampling any bone. */
	for( i = 0; i < model->header->numbones; ++i )
	{
		int channel;
		if( bones[i].parent < -1 || bones[i].parent >= i )
			return false;
		for( channel = 0; channel < 6; ++channel )
		{
			int controller = bones[i].bonecontroller[channel];
			if( controller < -1 || controller >= MAXSTUDIOCONTROLLERS )
				return false;
			if( !SoulnessLiteAnim_ValidateChannel( &animations[i],
				anim_size - (size_t)i * sizeof( mstudioanim_t ), channel, numframes ))
				return false;
		}
	}

	for( i = 0; i < model->header->numbones; ++i )
	{
		R_StudioCalcBones( integer_frame, fraction, &bones[i], &animations[i],
			controller_adjustments, positions[i], quaternions[i] );
		SoulnessLiteAnim_QuaternionToMatrix( quaternions[i], local_matrices[i], positions[i] );

		if( bones[i].parent == -1 )
			memcpy( bone_matrices[i], local_matrices[i], sizeof( local_matrices[i] ));
		else
			SoulnessLiteAnim_Concat( bone_matrices[i],
				(const float (*)[4])bone_matrices[bones[i].parent],
				(const float (*)[4])local_matrices[i] );
	}

	return true;
}
