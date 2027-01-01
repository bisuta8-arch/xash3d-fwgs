/*
 * gl_soulness_lite_player.h
 *
 * Stateless-input player animation evaluation with caller-owned runtime state.
 */
#ifndef GL_SOULNESS_LITE_PLAYER_H
#define GL_SOULNESS_LITE_PLAYER_H

#include "gl_soulness_lite_anim.h"

typedef struct soulness_lite_player_anim_state_s
{
	int sequence;
	qboolean initialized;
	qboolean transition_active;
	float transition_start;
	float transition_duration;
	soulness_lite_pose_t last_pose;
	soulness_lite_pose_t transition_pose;
} soulness_lite_player_anim_state_t;

typedef struct soulness_lite_player_anim_input_s
{
	int sequence;
	const mstudioseqdesc_t *sequence_desc;
	const void *sequence_anim_data;
	size_t sequence_anim_size;

	/* GoldSrc network frame is normally in the 0..255 range. */
	float frame;
	float anim_time;
	float frame_rate;
	float time;

	byte controllers[MAXSTUDIOCONTROLLERS];
	byte blending[2];

	/* Optional player gait sequence. Animation data must already be resolved. */
	int gait_sequence;
	const mstudioseqdesc_t *gait_desc;
	const void *gait_anim_data;
	size_t gait_anim_size;
	float gait_frame;
} soulness_lite_player_anim_input_t;

void SoulnessLitePlayerAnim_Reset( soulness_lite_player_anim_state_t *state );

float SoulnessLitePlayerAnim_EstimateFrame(
	const mstudioseqdesc_t *sequence, float network_frame,
	float anim_time, float frame_rate, float time );

qboolean SoulnessLitePlayerAnim_Evaluate(
	const soulness_lite_model_t *model,
	const soulness_lite_player_anim_input_t *input,
	soulness_lite_player_anim_state_t *state,
	soulness_lite_pose_t *output );

#endif /* GL_SOULNESS_LITE_PLAYER_H */
