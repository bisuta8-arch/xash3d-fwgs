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


static void SoulnessLiteAnim_BuildControllerAdjustments(
	const soulness_lite_model_t *model,
	const byte controller_values[MAXSTUDIOCONTROLLERS],
	float adjustments[MAXSTUDIOCONTROLLERS] )
{
	const mstudiobonecontroller_t *controllers;
	int i;

	memset( adjustments, 0, sizeof( float ) * MAXSTUDIOCONTROLLERS );
	if( !model->header->numbonecontrollers )
		return;

	controllers = (const mstudiobonecontroller_t *)( model->data +
		model->header->bonecontrollerindex );

	for( i = 0; i < model->header->numbonecontrollers; ++i )
	{
		const mstudiobonecontroller_t *controller = &controllers[i];
		float value;
		int channel = controller->index;
		int type = controller->type & STUDIO_TYPES;

		if( channel == STUDIO_MOUTH || channel < 0 ||
			channel >= MAXSTUDIOCONTROLLERS )
			continue;

		if( controller->type & STUDIO_RLOOP )
			value = (float)controller_values[channel] * (360.0f / 256.0f) +
				controller->start;
		else
		{
			float fraction = (float)controller_values[channel] / 255.0f;
			if( fraction < 0.0f ) fraction = 0.0f;
			if( fraction > 1.0f ) fraction = 1.0f;
			value = (1.0f - fraction) * controller->start +
				fraction * controller->end;
		}

		switch( type )
		{
		case STUDIO_XR:
		case STUDIO_YR:
		case STUDIO_ZR:
			adjustments[i] = value * (3.14159265358979323846f / 180.0f);
			break;
		case STUDIO_X:
		case STUDIO_Y:
		case STUDIO_Z:
			adjustments[i] = value;
			break;
		default:
			break;
		}
	}
}

static void SoulnessLiteAnim_BlendPose( int numbones,
	vec3_t dst_positions[MAXSTUDIOBONES], vec4_t dst_quaternions[MAXSTUDIOBONES],
	vec3_t src_positions[MAXSTUDIOBONES], vec4_t src_quaternions[MAXSTUDIOBONES],
	float fraction )
{
	int i;
	if( fraction < 0.0f ) fraction = 0.0f;
	if( fraction > 1.0f ) fraction = 1.0f;

	for( i = 0; i < numbones; ++i )
	{
		vec3_t position;
		vec4_t quaternion;
		VectorLerp( dst_positions[i], fraction, src_positions[i], position );
		QuaternionSlerp( dst_quaternions[i], src_quaternions[i], fraction, quaternion );
		VectorCopy( position, dst_positions[i] );
		Vector4Copy( quaternion, dst_quaternions[i] );
	}
}

qboolean SoulnessLiteAnim_BuildSequencePose(
	const soulness_lite_model_t *model, const mstudioseqdesc_t *sequence,
	const void *anim_data, size_t anim_size, float frame,
	const byte controller_values[MAXSTUDIOCONTROLLERS],
	const byte blend_values[2], soulness_lite_pose_t *pose )
{
	const mstudiobone_t *bones;
		const mstudioanim_t *animations = (const mstudioanim_t *)anim_data;
	vec3_t positions[4][MAXSTUDIOBONES];
	vec4_t quaternions[4][MAXSTUDIOBONES];
	float adjustments[MAXSTUDIOCONTROLLERS];
	int numbones, numblends, integer_frame, blend, i;
	float fraction;

	if( !model || !model->header || !sequence || !anim_data ||
		!controller_values || !blend_values || !pose ||
		!isfinite( frame ) || model->header->numseq <= 0 ||
		model->header->numseq > MAXSTUDIOSEQUENCES )
		return false;

	numbones = model->header->numbones;
	numblends = sequence->numblends;
	if( numbones <= 0 || numbones > MAXSTUDIOBONES ||
		(numblends != 1 && numblends != 2 && numblends != 4) ||
		sequence->numframes <= 0 )
		return false;

	/* Require the sequence descriptor to belong to this validated MDL. */
	if( !SoulnessLiteAnim_RangeValid( model, model->header->seqindex,
		(size_t)model->header->numseq, sizeof( mstudioseqdesc_t ) ) ||
		((uintptr_t)sequence < (uintptr_t)( model->data + model->header->seqindex ) ||
		(uintptr_t)sequence - (uintptr_t)( model->data + model->header->seqindex ) >
			(size_t)model->header->numseq * sizeof( mstudioseqdesc_t ) - sizeof( mstudioseqdesc_t ) ||
		((uintptr_t)sequence - (uintptr_t)( model->data + model->header->seqindex )) %
			sizeof( mstudioseqdesc_t ) != 0 ))
		return false;

	if( !SoulnessLiteAnim_RangeValid( model, model->header->boneindex,
		(size_t)numbones, sizeof( mstudiobone_t ) ) )
		return false;

	if( model->header->numbonecontrollers < 0 ||
		model->header->numbonecontrollers > MAXSTUDIOCONTROLLERS )
		return false;
	if( model->header->numbonecontrollers > 0 )
	{
		if( !SoulnessLiteAnim_RangeValid( model, model->header->bonecontrollerindex,
			(size_t)model->header->numbonecontrollers,
			sizeof( mstudiobonecontroller_t ) ))
			return false;
	}

	if( (size_t)numbones > anim_size / ( sizeof( mstudioanim_t ) * (size_t)numblends ))
		return false;

	if( frame < 0.0f ) frame = 0.0f;
	if( frame > (float)( sequence->numframes - 1 ))
		frame = (float)( sequence->numframes - 1 );
	integer_frame = (int)frame;
	fraction = frame - (float)integer_frame;

	bones = (const mstudiobone_t *)( model->data + model->header->boneindex );
	SoulnessLiteAnim_BuildControllerAdjustments( model, controller_values, adjustments );

	/* Validate all animation streams before sampling or writing output. */
	for( blend = 0; blend < numblends; ++blend )
	{
		const mstudioanim_t *blend_anim = animations + (size_t)blend * numbones;
		size_t blend_offset = (size_t)blend * numbones * sizeof( mstudioanim_t );

		for( i = 0; i < numbones; ++i )
		{
			int channel;
			if( bones[i].parent < -1 || bones[i].parent >= i )
				return false;
			for( channel = 0; channel < 6; ++channel )
			{
				int controller = bones[i].bonecontroller[channel];
				if( controller < -1 || controller >= MAXSTUDIOCONTROLLERS )
					return false;
				if( !SoulnessLiteAnim_ValidateChannel( &blend_anim[i],
					anim_size - blend_offset - (size_t)i * sizeof( mstudioanim_t ),
					channel, sequence->numframes ))
					return false;
			}
		}
	}

	for( blend = 0; blend < numblends; ++blend )
	{
		const mstudioanim_t *blend_anim = animations + (size_t)blend * numbones;
		for( i = 0; i < numbones; ++i )
			R_StudioCalcBones( integer_frame, fraction, &bones[i], &blend_anim[i],
				adjustments, positions[blend][i], quaternions[blend][i] );
	}

	if( numblends >= 2 )
		SoulnessLiteAnim_BlendPose( numbones, positions[0], quaternions[0],
			positions[1], quaternions[1], (float)blend_values[0] / 255.0f );

	if( numblends == 4 )
	{
		SoulnessLiteAnim_BlendPose( numbones, positions[2], quaternions[2],
			positions[3], quaternions[3], (float)blend_values[0] / 255.0f );
		SoulnessLiteAnim_BlendPose( numbones, positions[0], quaternions[0],
			positions[2], quaternions[2], (float)blend_values[1] / 255.0f );
	}

	if( sequence->motionbone < 0 || sequence->motionbone >= numbones )
	{
		if( sequence->motiontype & (STUDIO_X | STUDIO_Y | STUDIO_Z) )
			return false;
	}
	else
	{
		if( sequence->motiontype & STUDIO_X ) positions[0][sequence->motionbone][0] = 0.0f;
		if( sequence->motiontype & STUDIO_Y ) positions[0][sequence->motionbone][1] = 0.0f;
		if( sequence->motiontype & STUDIO_Z ) positions[0][sequence->motionbone][2] = 0.0f;
	}

	pose->numbones = numbones;
	for( i = 0; i < numbones; ++i )
	{
		VectorCopy( positions[0][i], pose->positions[i] );
		Vector4Copy( quaternions[0][i], pose->quaternions[i] );
	}

	return true;
}


qboolean SoulnessLiteAnim_BlendPoses( const soulness_lite_model_t *model,
	const soulness_lite_pose_t *from_pose, const soulness_lite_pose_t *to_pose,
	float fraction, soulness_lite_pose_t *output )
{
	int i;
	if( !model || !model->header || !from_pose || !to_pose || !output ||
		from_pose->numbones != model->header->numbones ||
		to_pose->numbones != model->header->numbones ||
		!isfinite( fraction ) )
		return false;

	if( fraction < 0.0f ) fraction = 0.0f;
	if( fraction > 1.0f ) fraction = 1.0f;
	output->numbones = from_pose->numbones;
	for( i = 0; i < output->numbones; ++i )
	{
		VectorLerp( from_pose->positions[i], fraction, to_pose->positions[i],
			output->positions[i] );
		QuaternionSlerp( from_pose->quaternions[i], to_pose->quaternions[i],
			fraction, output->quaternions[i] );
	}
	return true;
}

/*
 * Apply the GoldSrc player gait split: retain the upper spine/torso from the
 * base sequence and copy gait-local transforms for the legs. The legacy
 * renderer uses the "Bip01 Spine" and "Bip01 Pelvis" bone names for this.
 */
qboolean SoulnessLiteAnim_ApplyGaitPose( const soulness_lite_model_t *model,
	const soulness_lite_pose_t *base_pose, const soulness_lite_pose_t *gait_pose,
	soulness_lite_pose_t *output )
{
	const mstudiobone_t *bones;
	qboolean copy_bones = true;
	int i, numbones;

	if( !model || !model->header || !base_pose || !gait_pose || !output )
		return false;
	numbones = model->header->numbones;
	if( numbones <= 0 || numbones > MAXSTUDIOBONES ||
		base_pose->numbones != numbones || gait_pose->numbones != numbones ||
		!SoulnessLiteAnim_RangeValid( model, model->header->boneindex,
			(size_t)numbones, sizeof( mstudiobone_t ) ) )
		return false;

	bones = (const mstudiobone_t *)( model->data + model->header->boneindex );
	output->numbones = numbones;
	for( i = 0; i < numbones; ++i )
	{
		int parent = bones[i].parent;
		if( parent < -1 || parent >= i )
			return false;

		if( strncmp( bones[i].name, "Bip01 Spine", MAXSTUDIONAME ) == 0 )
			copy_bones = false;
		else if( parent >= 0 &&
			strncmp( bones[parent].name, "Bip01 Pelvis", MAXSTUDIONAME ) == 0 )
			copy_bones = true;

		if( copy_bones )
		{
			VectorCopy( gait_pose->positions[i], output->positions[i] );
			Vector4Copy( gait_pose->quaternions[i], output->quaternions[i] );
		}
		else
		{
			VectorCopy( base_pose->positions[i], output->positions[i] );
			Vector4Copy( base_pose->quaternions[i], output->quaternions[i] );
		}
	}
	return true;
}

qboolean SoulnessLiteAnim_BuildBoneMatricesFromPose(
	const soulness_lite_model_t *model, const soulness_lite_pose_t *pose,
	float (*bone_matrices)[3][4], size_t matrix_capacity )
{
	const mstudiobone_t *bones;
	float local[3][4];
	int i, numbones;

	if( !model || !model->header || !pose || !bone_matrices )
		return false;
	numbones = model->header->numbones;
	if( numbones <= 0 || numbones > MAXSTUDIOBONES ||
		pose->numbones != numbones || matrix_capacity < (size_t)numbones ||
		!SoulnessLiteAnim_RangeValid( model, model->header->boneindex,
			(size_t)numbones, sizeof( mstudiobone_t ) ) )
		return false;

	bones = (const mstudiobone_t *)( model->data + model->header->boneindex );
	for( i = 0; i < numbones; ++i )
	{
		if( bones[i].parent < -1 || bones[i].parent >= i )
			return false;
		SoulnessLiteAnim_QuaternionToMatrix( pose->quaternions[i], local,
			pose->positions[i] );
		if( bones[i].parent == -1 )
			memcpy( bone_matrices[i], local, sizeof( local ) );
		else
			SoulnessLiteAnim_Concat( bone_matrices[i],
				(const float (*)[4])bone_matrices[bones[i].parent],
				(const float (*)[4])local );
	}
	return true;
}

qboolean SoulnessLiteAnim_BuildSequenceBoneMatrices(
	const soulness_lite_model_t *model, const mstudioseqdesc_t *sequence,
	const void *anim_data, size_t anim_size, float frame,
	const byte controller_values[MAXSTUDIOCONTROLLERS],
	const byte blend_values[2], float (*bone_matrices)[3][4],
	size_t matrix_capacity )
{
	soulness_lite_pose_t pose;
	if( !bone_matrices || !SoulnessLiteAnim_BuildSequencePose( model,
		sequence, anim_data, anim_size, frame, controller_values,
		blend_values, &pose ))
		return false;
	return SoulnessLiteAnim_BuildBoneMatricesFromPose( model, &pose,
		bone_matrices, matrix_capacity );
}
