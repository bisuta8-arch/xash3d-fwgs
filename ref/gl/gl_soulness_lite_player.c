/*
 * gl_soulness_lite_player.c
 *
 * Independent GoldSrc player animation composition. This module does not
 * access cl_entity_t, g_studio, renderer callbacks, or legacy studio state.
 */
#include "gl_local.h"
#include "gl_soulness_lite_player.h"

#include <math.h>
#include <string.h>


static qboolean SoulnessLitePlayerAnim_SequenceMatchesIndex(
	const soulness_lite_model_t *model, const mstudioseqdesc_t *sequence,
	int sequence_index )
{
	uintptr_t base, address;
	size_t table_size, offset;

	if( !model || !model->header || !model->data || !sequence ||
		sequence_index < 0 || model->header->numseq <= 0 ||
		sequence_index >= model->header->numseq ||
		model->header->seqindex < 0 )
		return false;

	table_size = (size_t)model->header->numseq * sizeof( mstudioseqdesc_t );
	if( (size_t)model->header->seqindex > model->size ||
		table_size > model->size - (size_t)model->header->seqindex )
		return false;

	base = (uintptr_t)( model->data + model->header->seqindex );
	address = (uintptr_t)sequence;
	if( address < base )
		return false;
	offset = (size_t)( address - base );
	if( offset >= table_size || offset % sizeof( mstudioseqdesc_t ) != 0 )
		return false;

	return offset / sizeof( mstudioseqdesc_t ) == (size_t)sequence_index;
}

void SoulnessLitePlayerAnim_Reset( soulness_lite_player_anim_state_t *state )
{
	if( state )
		memset( state, 0, sizeof( *state ) );
}

float SoulnessLitePlayerAnim_EstimateFrame(
	const mstudioseqdesc_t *sequence, float network_frame,
	float anim_time, float frame_rate, float time )
{
	double frame, elapsed, span;

	if( !sequence || sequence->numframes <= 1 ||
		!isfinite( network_frame ) || !isfinite( anim_time ) ||
		!isfinite( frame_rate ) || !isfinite( time ) ||
		!isfinite( sequence->fps ) )
		return 0.0f;

	span = (double)( sequence->numframes - 1 );
	frame = (double)network_frame * span / 256.0;

	if( time >= anim_time )
	{
		elapsed = (double)( time - anim_time ) *
			(double)frame_rate * (double)sequence->fps;
		frame += elapsed;
	}

	if( sequence->flags & STUDIO_LOOPING )
	{
		frame = fmod( frame, span );
		if( frame < 0.0 )
			frame += span;
	}
	else
	{
		if( frame >= span - 0.001 )
			frame = span - 0.001;
		if( frame < 0.0 )
			frame = 0.0;
	}

	return (float)frame;
}

qboolean SoulnessLitePlayerAnim_Evaluate(
	const soulness_lite_model_t *model,
	const soulness_lite_player_anim_input_t *input,
	soulness_lite_player_anim_state_t *state,
	soulness_lite_pose_t *output )
{
	soulness_lite_pose_t base_pose, gait_pose, composed_pose, final_pose;
	float frame, transition_fraction, transition_duration;
	qboolean sequence_changed;

	if( !model || !model->header || !input || !state || !output ||
		!input->sequence_desc || !input->sequence_anim_data ||
		!isfinite( input->time ) || !isfinite( input->frame ) ||
		!isfinite( input->anim_time ) || !isfinite( input->frame_rate ) )
		return false;

	if( !SoulnessLitePlayerAnim_SequenceMatchesIndex( model,
		input->sequence_desc, input->sequence ))
		return false;

	frame = SoulnessLitePlayerAnim_EstimateFrame( input->sequence_desc,
		input->frame, input->anim_time, input->frame_rate, input->time );

	if( !SoulnessLiteAnim_BuildSequencePose( model, input->sequence_desc,
		input->sequence_anim_data, input->sequence_anim_size, frame,
		input->controllers, input->blending, &base_pose ))
		return false;

	composed_pose = base_pose;
	if( input->gait_sequence != 0 )
	{
		if( !SoulnessLitePlayerAnim_SequenceMatchesIndex( model,
			input->gait_desc, input->gait_sequence ) ||
			!input->gait_anim_data ||
			!isfinite( input->gait_frame ))
			return false;

		if( !SoulnessLiteAnim_BuildSequencePose( model, input->gait_desc,
			input->gait_anim_data, input->gait_anim_size, input->gait_frame,
			input->controllers, input->blending, &gait_pose ) ||
			!SoulnessLiteAnim_ApplyGaitPose( model, &base_pose, &gait_pose,
				&composed_pose ))
			return false;
	}

	sequence_changed = state->initialized &&
		state->sequence != input->sequence;

	if( sequence_changed && !( input->sequence_desc->flags & STUDIO_SNAP ))
	{
		/* Snapshot the last rendered pose exactly once at sequence change. */
		state->transition_pose = state->last_pose;
		state->transition_start = input->time;
		transition_duration = input->sequence_desc->fadeintime > 0 ?
			(float)input->sequence_desc->fadeintime / 100.0f : 0.2f;
		state->transition_duration = transition_duration;
		state->transition_active = transition_duration > 0.0f;
	}
	else if( !state->initialized ||
		( input->sequence_desc->flags & STUDIO_SNAP ))
	{
		state->transition_active = false;
	}

	final_pose = composed_pose;
	if( state->transition_active )
	{
		if( state->transition_duration <= 0.0f )
			state->transition_active = false;
		else
		{
			transition_fraction = ( input->time - state->transition_start ) /
				state->transition_duration;
			if( transition_fraction >= 1.0f )
				state->transition_active = false;
			else if( transition_fraction < 0.0f )
				transition_fraction = 0.0f;

			if( state->transition_active &&
				!SoulnessLiteAnim_BlendPoses( model, &state->transition_pose,
					&composed_pose, transition_fraction, &final_pose ))
				return false;
		}
	}

	*output = final_pose;
	state->last_pose = final_pose;
	state->sequence = input->sequence;
	state->initialized = true;
	return true;
}
