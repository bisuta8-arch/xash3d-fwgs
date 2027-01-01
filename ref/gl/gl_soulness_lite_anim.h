/*
 * gl_soulness_lite_anim.h
 *
 * Independent GoldSrc animation sampling and hierarchical bone transforms.
 */
#ifndef GL_SOULNESS_LITE_ANIM_H
#define GL_SOULNESS_LITE_ANIM_H

#include "gl_soulness_lite_model.h"

/*
 * Sample one GoldSrc animation blend.
 *
 * anim_data must point to the first mstudiоanim_t record for this blend;
 * anim_size is the available byte count from that pointer. Controller
 * adjustments are expressed in radians for rotation channels and model
 * units for translation channels, matching R_StudioCalcBones().
 *
 * This function intentionally does not resolve sequence groups, perform
 * sequence blending, gait, or entity transforms. Those remain caller-owned.
 */
qboolean SoulnessLiteAnim_BuildBoneMatrices( const soulness_lite_model_t *model,
	const void *anim_data, size_t anim_size, int numframes, float frame,
	const float controller_adjustments[MAXSTUDIOCONTROLLERS],
	float (*bone_matrices)[3][4], size_t matrix_capacity );



/* Local-space pose, before parent hierarchy and entity transforms. */
typedef struct soulness_lite_pose_s
{
	int numbones;
	vec3_t positions[MAXSTUDIOBONES];
	vec4_t quaternions[MAXSTUDIOBONES];
} soulness_lite_pose_t;

qboolean SoulnessLiteAnim_BuildSequencePose(
	const soulness_lite_model_t *model, const mstudioseqdesc_t *sequence,
	const void *anim_data, size_t anim_size, float frame,
	const byte controller_values[MAXSTUDIOCONTROLLERS],
	const byte blend_values[2], soulness_lite_pose_t *pose );

qboolean SoulnessLiteAnim_BlendPoses( const soulness_lite_model_t *model,
	const soulness_lite_pose_t *from_pose, const soulness_lite_pose_t *to_pose,
	float fraction, soulness_lite_pose_t *output );

qboolean SoulnessLiteAnim_ApplyGaitPose( const soulness_lite_model_t *model,
	const soulness_lite_pose_t *base_pose, const soulness_lite_pose_t *gait_pose,
	soulness_lite_pose_t *output );

qboolean SoulnessLiteAnim_BuildBoneMatricesFromPose(
	const soulness_lite_model_t *model, const soulness_lite_pose_t *pose,
	float (*bone_matrices)[3][4], size_t matrix_capacity );

/*
 * Build a GoldSrc 1/2/4-way sequence blend. blend_values are the two
 * GoldSrc byte blend controls (0..255); controller_values are the
 * 32 network controller bytes. anim_data contains blend-major arrays
 * of numbones mstudioanim_t records.
 */
qboolean SoulnessLiteAnim_BuildSequenceBoneMatrices(
	const soulness_lite_model_t *model, const mstudioseqdesc_t *sequence,
	const void *anim_data, size_t anim_size, float frame,
	const byte controller_values[MAXSTUDIOCONTROLLERS],
	const byte blend_values[2], float (*bone_matrices)[3][4],
	size_t matrix_capacity );

#endif /* GL_SOULNESS_LITE_ANIM_H */
