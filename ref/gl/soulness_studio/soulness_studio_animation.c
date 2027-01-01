/*
 * Soulness Studio animation primitives.
 *
 * The frame timing and pose blend order follow the GoldSrc Studio renderer.
 * This module owns no renderer globals and has no dependency on g_studio.
 */
#include "soulness_studio_animation.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

static float SoulnessStudio_ClampFloat( float value, float minimum, float maximum )
{
	if( value < minimum ) return minimum;
	if( value > maximum ) return maximum;
	return value;
}

float SoulnessStudio_AnimationEstimateFrame(
	int numframes, int sequence_flags, float entity_frame,
	float frame_rate, float sequence_fps,
	double animation_time, double current_time, qboolean interpolate )
{
	double delta_frames = 0.0;
	double frame;

	if( interpolate && current_time >= animation_time )
		delta_frames = ( current_time - animation_time ) * frame_rate * sequence_fps;

	if( numframes <= 1 )
		frame = 0.0;
	else
		frame = ( entity_frame * ( numframes - 1 )) / 256.0;

	frame += delta_frames;

	if( sequence_flags & STUDIO_LOOPING )
	{
		if( numframes > 1 )
			frame -= (int)( frame / ( numframes - 1 )) * ( numframes - 1 );
		if( frame < 0.0 )
			frame += numframes - 1;
	}
	else
	{
		if( frame >= numframes - 1.001 )
			frame = numframes - 1.001;
		if( frame < 0.0 )
			frame = 0.0;
	}

	return (float)frame;
}

float SoulnessStudio_AnimationEstimateInterpolant(
	double current_time, double animation_time, double previous_animation_time,
	qboolean interpolate )
{
	float fraction = 1.0f;

	if( interpolate && animation_time >= previous_animation_time + 0.01 )
	{
		fraction = (float)(( current_time - animation_time ) / 0.1);
		if( fraction > 2.0f )
			fraction = 2.0f;
	}

	return fraction;
}

static void SoulnessStudio_QuaternionNormalize( const vec4_t input, vec4_t output )
{
	float length = sqrtf( input[0] * input[0] + input[1] * input[1] +
		input[2] * input[2] + input[3] * input[3] );

	if( length <= 0.000001f )
	{
		output[0] = output[1] = output[2] = 0.0f;
		output[3] = 1.0f;
		return;
	}

	output[0] = input[0] / length;
	output[1] = input[1] / length;
	output[2] = input[2] / length;
	output[3] = input[3] / length;
}

static void SoulnessStudio_QuaternionSlerp(
	const vec4_t from, const vec4_t to, float fraction, vec4_t output )
{
	vec4_t a, b;
	float cosine, scale_a, scale_b;

	SoulnessStudio_QuaternionNormalize( from, a );
	SoulnessStudio_QuaternionNormalize( to, b );

	cosine = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];

	/* q and -q represent the same rotation: choose the shortest arc. */
	if( cosine < 0.0f )
	{
		cosine = -cosine;
		b[0] = -b[0]; b[1] = -b[1]; b[2] = -b[2]; b[3] = -b[3];
	}

	cosine = SoulnessStudio_ClampFloat( cosine, -1.0f, 1.0f );

	if( cosine > 0.9995f )
	{
		output[0] = a[0] + fraction * ( b[0] - a[0] );
		output[1] = a[1] + fraction * ( b[1] - a[1] );
		output[2] = a[2] + fraction * ( b[2] - a[2] );
		output[3] = a[3] + fraction * ( b[3] - a[3] );
		SoulnessStudio_QuaternionNormalize( output, output );
		return;
	}

	{
		float angle = acosf( cosine );
		float sine = sinf( angle );

		if( fabsf( sine ) <= 0.000001f )
		{
			SoulnessStudio_QuaternionNormalize( a, output );
			return;
		}

		scale_a = sinf(( 1.0f - fraction ) * angle ) / sine;
		scale_b = sinf( fraction * angle ) / sine;
	}

	output[0] = scale_a * a[0] + scale_b * b[0];
	output[1] = scale_a * a[1] + scale_b * b[1];
	output[2] = scale_a * a[2] + scale_b * b[2];
	output[3] = scale_a * a[3] + scale_b * b[3];
	SoulnessStudio_QuaternionNormalize( output, output );
}


/*
 * Decode the run-length encoded animation values used by GoldSrc MDL.
 * Each run stores { valid, total }, followed by 'valid' signed samples.
 * A run may cover more frames than it stores; the last valid sample is held
 * until the next run begins. At the boundary, the next run's first sample
 * supplies the interpolation endpoint, matching the original Studio code.
 */
static qboolean SoulnessStudio_AnimationReadShort(
	const byte *data, size_t data_size, size_t offset, int16_t *value )
{
	if( !data || !value || offset > data_size || data_size - offset < sizeof( int16_t ))
		return false;

	memcpy( value, data + offset, sizeof( *value ));
	return true;
}

static qboolean SoulnessStudio_AnimationReadRunValue(
	const byte *data, size_t data_size, size_t run_offset,
	int sample_index, int16_t *value )
{
	uint8_t valid, total;
	size_t sample_offset;

	if( run_offset > data_size || data_size - run_offset < 2 )
		return false;

	valid = data[run_offset];
	total = data[run_offset + 1];
	if( !total || !valid || sample_index < 0 || sample_index >= valid )
		return false;

	sample_offset = run_offset + 2 + (size_t)sample_index * sizeof( int16_t );
	return SoulnessStudio_AnimationReadShort( data, data_size, sample_offset, value );
}

qboolean SoulnessStudio_AnimationDecodeChannel(
	const byte *studio_data, size_t data_size,
	const mstudioanim_t *animation, int axis, int frame, float fraction,
	float base_value, float scale, float *out_value )
{
	const byte *anim_bytes = (const byte *)animation;
	size_t anim_offset, run_offset, next_offset;
	int remaining, guard = 0;
	uint8_t valid, total;
	int16_t first, second;

	if( !studio_data || !animation || !out_value || axis < 0 || axis >= 6 || frame < 0 )
		return false;

	if( (uintptr_t)anim_bytes < (uintptr_t)studio_data ||
		(uintptr_t)anim_bytes - (uintptr_t)studio_data > data_size )
		return false;

	anim_offset = (size_t)((uintptr_t)anim_bytes - (uintptr_t)studio_data );
	if( data_size - anim_offset < sizeof( *animation ))
		return false;

	if( animation->offset[axis] == 0 )
	{
		*out_value = base_value;
		return true;
	}

	run_offset = anim_offset + animation->offset[axis];
	if( run_offset < anim_offset || run_offset >= data_size )
		return false;

	remaining = frame;
	for( ;; )
	{
		if( run_offset > data_size || data_size - run_offset < 2 || ++guard > 256 )
			return false;

		valid = studio_data[run_offset];
		total = studio_data[run_offset + 1];

		if( !valid || !total )
			return false;

		/* GoldSrc treats malformed/short runs (total < valid) as frame zero. */
		if( total < valid )
			remaining = 0;

		if( remaining < total )
			break;

		remaining -= total;
		next_offset = run_offset + 2 + (size_t)valid * sizeof( int16_t );
		if( next_offset <= run_offset || next_offset >= data_size )
			return false;
		run_offset = next_offset;
	}

	if( remaining < valid )
	{
		if( !SoulnessStudio_AnimationReadRunValue(
			studio_data, data_size, run_offset, remaining, &first ))
			return false;

		if( remaining + 1 < valid )
		{
			if( !SoulnessStudio_AnimationReadRunValue(
				studio_data, data_size, run_offset, remaining + 1, &second ))
				return false;
		}
		else if( remaining + 1 < total )
		{
			second = first;
		}
		else
		{
			next_offset = run_offset + 2 + (size_t)( valid + 1 ) * sizeof( int16_t );
			if( !SoulnessStudio_AnimationReadShort(
				studio_data, data_size, next_offset, &second ))
				return false;
		}
	}
	else
	{
		if( !SoulnessStudio_AnimationReadRunValue(
			studio_data, data_size, run_offset, valid - 1, &first ))
			return false;

		if( remaining + 1 < total )
		{
			second = first;
		}
		else
		{
			next_offset = run_offset + 2 + (size_t)( valid + 1 ) * sizeof( int16_t );
			if( !SoulnessStudio_AnimationReadShort(
				studio_data, data_size, next_offset, &second ))
				return false;
		}
	}

	fraction = SoulnessStudio_ClampFloat( fraction, 0.0f, 1.0f );
	*out_value = base_value + ( (float)first +
		( (float)second - (float)first ) * fraction ) * scale;
	return true;
}



/*
 * Decode procedural GoldSrc bone controllers.
 *
 * The wrapping interpolation and mouth controller behavior mirror
 * R_StudioCalcBoneAdj. Output values are indexed by controller record,
 * matching mstudiobone_t::bonecontroller[].
 */
qboolean SoulnessStudio_AnimationBuildControllerAdjustments(
	const mstudiobonecontroller_t *controllers, int num_controllers,
	const byte current[4], const byte previous[4], byte mouth_open,
	float interpolant, float *out_adjustments )
{
	if( num_controllers < 0 || num_controllers > MAXSTUDIOCONTROLLERS ||
		( num_controllers > 0 && ( !controllers || !out_adjustments )) ||
		!current || !previous )
		return false;

	for( int j = 0; j < num_controllers; j++ )
	{
		const mstudiobonecontroller_t *controller = &controllers[j];
		float value = 0.0f;
		int channel = controller->index;
		int type = controller->type & STUDIO_TYPES;

		if( channel == STUDIO_MOUTH )
		{
			value = (float)mouth_open / 64.0f;
			if( value < 0.0f ) value = 0.0f;
			if( value > 1.0f ) value = 1.0f;
			value = ( 1.0f - value ) * controller->start +
				value * controller->end;
		}
		else if( channel >= 0 && channel < 4 )
		{
			if( controller->type & STUDIO_RLOOP )
			{
				int difference = (int)current[channel] - (int)previous[channel];
				if( difference < 0 ) difference = -difference;

				if( difference > 128 )
				{
					int a = ( current[channel] + 128 ) % 256;
					int b = ( previous[channel] + 128 ) % 256;
					value = (( a * interpolant ) +
						( b * ( 1.0f - interpolant )) - 128 ) *
						( 360.0f / 256.0f ) + controller->start;
				}
				else
				{
					value = (( current[channel] * interpolant ) +
						( previous[channel] * ( 1.0f - interpolant ))) *
						( 360.0f / 256.0f ) + controller->start;
				}
			}
			else
			{
				value = ( current[channel] * interpolant +
					previous[channel] * ( 1.0f - interpolant )) / 255.0f;
				if( value < 0.0f ) value = 0.0f;
				if( value > 1.0f ) value = 1.0f;
				value = ( 1.0f - value ) * controller->start +
					value * controller->end;
			}
		}

		switch( type )
		{
		case STUDIO_XR:
		case STUDIO_YR:
		case STUDIO_ZR:
			out_adjustments[j] = value * 0.01745329251994329577f;
			break;
		case STUDIO_X:
		case STUDIO_Y:
		case STUDIO_Z:
			out_adjustments[j] = value;
			break;
		default:
			out_adjustments[j] = 0.0f;
			break;
		}
	}

	return true;
}


qboolean SoulnessStudio_AnimationDecodeBone(
	const byte *studio_data, size_t data_size,
	const mstudiobone_t *bone, const mstudioanim_t *animation,
	int frame, float fraction, const float *controller_adjustments,
	soulness_studio_bone_pose_t *out_pose )
{
	float first[6], second[6];
	vec3_t first_angles, second_angles;
	vec4_t first_quaternion, second_quaternion;
	int i;

	if( !studio_data || !bone || !animation || !out_pose || frame < 0 )
		return false;

	for( i = 0; i < 6; i++ )
	{
		float adjustment = 0.0f;
		int controller = bone->bonecontroller[i];

		if( controller >= 0 && controller < MAXSTUDIOCONTROLLERS &&
			controller_adjustments != NULL )
			adjustment = controller_adjustments[controller];

		/* Decode both samples independently. GoldSrc interpolates Euler
		 * rotations by converting each endpoint to a quaternion first.
		 */
		if( !SoulnessStudio_AnimationDecodeChannel(
			studio_data, data_size, animation, i, frame, 0.0f,
			bone->value[i] + adjustment, bone->scale[i], &first[i] ) ||
			!SoulnessStudio_AnimationDecodeChannel(
			studio_data, data_size, animation, i, frame, 1.0f,
			bone->value[i] + adjustment, bone->scale[i], &second[i] ))
			return false;
	}

	for( i = 0; i < 3; i++ )
		out_pose->position[i] = first[i] + ( second[i] - first[i] ) * fraction;

	first_angles[0] = first[3];
	first_angles[1] = first[4];
	first_angles[2] = first[5];
	second_angles[0] = second[3];
	second_angles[1] = second[4];
	second_angles[2] = second[5];

	/* Studio MDL rotations are stored in radians. */
	AngleQuaternion( first_angles, first_quaternion, true );
	AngleQuaternion( second_angles, second_quaternion, true );
	SoulnessStudio_QuaternionSlerp(
		first_quaternion, second_quaternion, fraction, out_pose->quaternion );

	return true;
}

qboolean SoulnessStudio_AnimationBlendPoses(
	int num_bones,
	const soulness_studio_bone_pose_t *pose_a,
	const soulness_studio_bone_pose_t *pose_b,
	float fraction,
	soulness_studio_bone_pose_t *out )
{
	if( !pose_a || !pose_b || !out || num_bones < 0 || num_bones > MAXSTUDIOBONES )
		return false;

	fraction = SoulnessStudio_ClampFloat( fraction, 0.0f, 1.0f );

	for( int i = 0; i < num_bones; i++ )
	{
		for( int axis = 0; axis < 3; axis++ )
			out[i].position[axis] = pose_a[i].position[axis] +
				( pose_b[i].position[axis] - pose_a[i].position[axis] ) * fraction;

		SoulnessStudio_QuaternionSlerp(
			pose_a[i].quaternion, pose_b[i].quaternion,
			fraction, out[i].quaternion );
	}

	return true;
}

static void SoulnessStudio_QuaternionMatrix(
	const vec4_t quaternion, const vec3_t position, float matrix[3][4] )
{
	vec4_t q;
	float xx, yy, zz, xy, xz, yz, wx, wy, wz;

	SoulnessStudio_QuaternionNormalize( quaternion, q );
	xx = q[0] * q[0]; yy = q[1] * q[1]; zz = q[2] * q[2];
	xy = q[0] * q[1]; xz = q[0] * q[2]; yz = q[1] * q[2];
	wx = q[3] * q[0]; wy = q[3] * q[1]; wz = q[3] * q[2];

	matrix[0][0] = 1.0f - 2.0f * ( yy + zz );
	matrix[0][1] = 2.0f * ( xy - wz );
	matrix[0][2] = 2.0f * ( xz + wy );
	matrix[1][0] = 2.0f * ( xy + wz );
	matrix[1][1] = 1.0f - 2.0f * ( xx + zz );
	matrix[1][2] = 2.0f * ( yz - wx );
	matrix[2][0] = 2.0f * ( xz - wy );
	matrix[2][1] = 2.0f * ( yz + wx );
	matrix[2][2] = 1.0f - 2.0f * ( xx + yy );

	matrix[0][3] = position[0];
	matrix[1][3] = position[1];
	matrix[2][3] = position[2];
}

static void SoulnessStudio_ConcatMatrix(
	const float parent[3][4], const float local[3][4], float output[3][4] )
{
	float result[3][4];

	for( int row = 0; row < 3; row++ )
	{
		for( int column = 0; column < 3; column++ )
			result[row][column] = parent[row][0] * local[0][column] +
				parent[row][1] * local[1][column] +
				parent[row][2] * local[2][column];

		result[row][3] = parent[row][0] * local[0][3] +
			parent[row][1] * local[1][3] +
			parent[row][2] * local[2][3] + parent[row][3];
	}

	memcpy( output, result, sizeof( result ));
}

qboolean SoulnessStudio_AnimationBuildMatrices(
	const mstudiobone_t *bones, int num_bones,
	const soulness_studio_bone_pose_t *poses,
	const float root_transform[3][4],
	float out_matrices[][3][4] )
{
	if( !bones || !poses || !out_matrices || num_bones < 0 || num_bones > MAXSTUDIOBONES )
		return false;

	for( int i = 0; i < num_bones; i++ )
	{
		float local[3][4];
		int parent = bones[i].parent;

		if( parent < -1 || parent >= i )
			return false;

		SoulnessStudio_QuaternionMatrix( poses[i].quaternion, poses[i].position, local );

		if( parent == -1 )
		{
			if( root_transform )
				SoulnessStudio_ConcatMatrix( root_transform, local, out_matrices[i] );
			else
				memcpy( out_matrices[i], local, sizeof( local ));
		}
		else
		{
			SoulnessStudio_ConcatMatrix(
				(const float (*)[4])out_matrices[parent], local, out_matrices[i] );
		}
	}

	return true;
}
