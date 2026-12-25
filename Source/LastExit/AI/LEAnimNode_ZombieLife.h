// LAST EXIT - what makes each zombie its own: posture, twitches, looking and reaching at its prey, and movements that run into each other.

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

	/** A higher serial: the clip under it has just changed. The difference between the pose on screen and the new one is
	 *  taken over with its momentum and dies away on a critically damped spring (inertialization): the body swings into the
	 *  new movement instead of fading, and nothing pops. HalfLife: seconds until half of the difference is gone. */
	uint32 BlendSerial = 0;
	float HalfLife = 0.1f;
	/** A pose from outside (local, by mesh bone): counts as the one on screen, at rest. Used up by the next evaluation. */
	TArray<FTransform> Taken;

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
	/** What is left of the difference to the pose shown before: rotation vector and offset per bone, and their speeds. */
	struct FOffset
	{
		FVector3f Turn = FVector3f::ZeroVector, TurnSpeed = FVector3f::ZeroVector;
		FVector3f Move = FVector3f::ZeroVector, MoveSpeed = FVector3f::ZeroVector;
	};
	void Inertialize(FCompactPose& P);
	TArray<FOffset> Offsets;
	TArray<FTransform> Last, Before; // the poses of the last two evaluations
	uint32 SeenSerial = 0;
	float SinceEvaluated = 0.f; // seconds, summed by the updates in between
	float LastStep = 0.f;
	float Settling = 0.f;       // seconds until the offsets are too small to see
	bool bTake = false;
};
