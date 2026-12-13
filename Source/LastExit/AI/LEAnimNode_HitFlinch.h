// LAST EXIT - procedural directional hit flinch for the native zombie graph.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNodeBase.h"

/**
 * Bends the spine chain (Spine, Spine1, Spine2, Neck, Head) away from a hit, on top of whatever the input pose is
 * (idle, walk, run, attack, scream). Because it is additive on the live pose it never interrupts locomotion or an
 * attack, works for any direction with one code path (the bend axis is built from the hit direction, so front, back,
 * left, right and everything in between blend continuously) and needs no animation asset.
 *
 * Inputs (written by the proxy on the worker thread, component space):
 *   Axis     unit rotation axis of the bend
 *   Angle    current bend angle in radians (the anim instance drives the envelope)
 *   HeadBias 0 = bend spread over the torso, 1 = mostly neck and head (head shots)
 *   Twist    extra rotation about the up axis in radians (side hits turn the shoulders)
 */
struct FLEAnimNode_HitFlinch : public FAnimNode_Base
{
	FPoseLink Source;

	FVector Axis = FVector::RightVector;
	float Angle = 0.f;
	float HeadBias = 0.f;
	float Twist = 0.f;

	virtual void Initialize_AnyThread(const FAnimationInitializeContext& Context) override;
	virtual void CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) override;
	virtual void Update_AnyThread(const FAnimationUpdateContext& Context) override;
	virtual void Evaluate_AnyThread(FPoseContext& Output) override;

	/** Number of chain bones found on the current skeleton (0 = node does nothing). */
	int32 GetChainLength() const { return Chain.Num(); }

private:
	enum class EChainBone : uint8 { Spine, Spine1, Spine2, Neck, Head };
	struct FChainEntry
	{
		FCompactPoseBoneIndex Index = FCompactPoseBoneIndex(INDEX_NONE);
		EChainBone Kind = EChainBone::Spine;
	};
	TArray<FChainEntry> Chain;
};
