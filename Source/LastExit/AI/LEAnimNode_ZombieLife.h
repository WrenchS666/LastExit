// LAST EXIT - what makes each zombie its own: posture, twitches, looking and reaching at its prey, smooth pose changes.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNodeBase.h"

class UAnimSequenceBase;

/** Where a gait clip's steps are: strides in the clip, and the share of a stride before the left foot passes the right one. */
struct FLEGaitClip
{
	float Strides = 1.f;
	float Offset = 0.f;
	/** Measured from the clip's own foot movement, once per clip. */
	static FLEGaitClip Measure(const UAnimSequenceBase* Clip);
};

/**
 * Root of the zombie graph, on top of clips, lean and flinch. Angles in radians, vectors in component space (Mixamo bodies
 * face +Y, +X is their left). Written by the proxy before the update.
 */
struct FLEAnimNode_ZombieLife : public FAnimNode_Base
{
	FPoseLink Source;

	/** A higher serial freezes the pose shown last and fades it out over BlendTime: no pops between unrelated clips. */
	uint32 BlendSerial = 0;
	float BlendTime = 0.25f;

	float Weight = 1.f;        // everything below; 0 far away, lying down or dead
	float Hunch = 0.f;         // spine forward
	float Slant = 0.f;         // spine to its left
	FVector Head = FVector::ZeroVector; // roll to the left, pitch down, yaw to the left
	FVector LookAt = FVector::ZeroVector;
	float LookWeight = 0.f;
	FVector ReachAt = FVector::ZeroVector;
	float Reach[2] = { 0.f, 0.f }; // left, right arm

	virtual void Initialize_AnyThread(const FAnimationInitializeContext& Context) override;
	virtual void CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) override;
	virtual void Update_AnyThread(const FAnimationUpdateContext& Context) override;
	virtual void Evaluate_AnyThread(FPoseContext& Output) override;

private:
	struct FBone
	{
		FCompactPoseBoneIndex Index = FCompactPoseBoneIndex(INDEX_NONE);
		FVector Child = FVector::ForwardVector;
		bool IsValid() const { return Index.GetInt() != INDEX_NONE; }
	};
	FBone Spine[3], Neck, HeadBone, Upper[2], Fore[2];
	FVector FaceLocal = FVector::ForwardVector; // the face's direction in the head bone's space
	TArray<FTransform> Last, Snapshot;
	uint32 SeenSerial = 0;
	float Elapsed = 100.f;
	bool bTake = false;
};
