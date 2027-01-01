/*
 * Soulness Studio animation primitives.
 *
 * These routines intentionally operate on explicit input/output buffers.
 * They do not access the legacy Studio renderer state or callbacks.
 */
#ifndef SOULNESS_STUDIO_ANIMATION_H
#define SOULNESS_STUDIO_ANIMATION_H

#include "gl_local.h"
#include "studio.h"

typedef struct soulness_studio_bone_pose_s
{
	vec3_t position;
	vec4_t quaternion;
} soulness_studio_bone_pose_t;

/* GoldSrc sequence frame and controller interpolation timing. */
float SoulnessStudio_AnimationEstimateFrame(
	int numframes, int sequence_flags, float entity_frame,
	float frame_rate, float sequence_fps,
	double animation_time, double current_time, qboolean interpolate );

float SoulnessStudio_AnimationEstimateInterpolant(
	double current_time, double animation_time, double previous_animation_time,
	qboolean interpolate );

/* Decode one GoldSrc compressed animation channel.
 * data_size is the readable byte length beginning at studio_data.
 * axis is 0..5: X/Y/Z position, then X/Y/Z rotation.
 */
qboolean SoulnessStudio_AnimationDecodeChannel(
	const byte *studio_data, size_t data_size,
	const mstudioanim_t *animation, int axis, int frame, float fraction,
	float base_value, float scale, float *out_value );


/*
 * Build controller adjustments exactly as GoldSrc's R_StudioCalcBoneAdj.
 * current/previous contain the four entity controller channels; output is
 * indexed by controller record and can be passed to DecodeBone().
 */
qboolean SoulnessStudio_AnimationBuildControllerAdjustments(
	const mstudiobonecontroller_t *controllers, int num_controllers,
	const byte current[4], const byte previous[4], byte mouth_open,
	float interpolant, float *out_adjustments );

/* Decode one bone's six GoldSrc channels, apply base values/scales/controllers,
 * then perform the engine-compatible position lerp and quaternion slerp.
 * controller_adjustments may be NULL when no controllers are applied.
 */
qboolean SoulnessStudio_AnimationDecodeBone(
	const byte *studio_data, size_t data_size,
	const mstudiobone_t *bone, const mstudioanim_t *animation,
	int frame, float fraction, const float *controller_adjustments,
	soulness_studio_bone_pose_t *out_pose );

/* Blend pose B into pose A; quaternion interpolation uses the shortest arc. */
qboolean SoulnessStudio_AnimationBlendPoses(
	int num_bones,
	const soulness_studio_bone_pose_t *pose_a,
	const soulness_studio_bone_pose_t *pose_b,
	float fraction,
	soulness_studio_bone_pose_t *out );

/* Build hierarchical model-space bone matrices from local poses. */
qboolean SoulnessStudio_AnimationBuildMatrices(
	const mstudiobone_t *bones, int num_bones,
	const soulness_studio_bone_pose_t *poses,
	const float root_transform[3][4],
	float out_matrices[][3][4] );

#endif /* SOULNESS_STUDIO_ANIMATION_H */
