// LAST EXIT - native animation nodes of the visible player body: full-body action layer and procedural weapon arms.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNodeBase.h"

struct FReferenceSkeleton;

/** Which hand of a Mixamo-style skeleton. */
enum class ELEHand : uint8 { Right, Left };

/**
 * How a hand bone sits in the "hand frame": X = wrist to middle knuckle, Z = out of the palm. Measured from the reference
 * pose, so the grip data below fits any Mixamo-style skeleton without knowing its bone axes.
 */
struct FLEHandRig
{
	bool bValid = false;
	FQuat FrameToBone = FQuat::Identity; // hand-frame rotation * FrameToBone = bone rotation
	float WristToKnuckle = 10.f;

	static FLEHandRig Measure(const FReferenceSkeleton& Ref, ELEHand Hand);
};

/** Grip of one hand in weapon space (X muzzle, Y right, Z up, cm). */
struct FLEGripPose
{
	FVector Knuckle;       // where the middle knuckle sits
	FVector Fingers;       // wrist -> knuckles
	FVector Across;        // little finger -> index finger
	FVector Pole;          // elbow direction
	float Curl[4][3];      // index, middle, ring, little: angle of each segment against the back of the hand (degrees)
	FVector Thumb[3];      // thumb segment directions: along the fingers, towards the index finger, out of the palm

	static const FLEGripPose& Pistol(ELEHand Hand);
	/** Rotation of the hand frame in weapon space. */
	FQuat FrameRotation(ELEHand Hand) const;
	/** Hand bone in weapon space. */
	FTransform HandInWeapon(const FLEHandRig& Rig, ELEHand Hand, float BodyScale) const;
};

/** What the weapon component asks of the body this frame (component space of the visible body). */
struct FLEWeaponBodyPose
{
	/** The weapon the right hand should hold. */
	FTransform Weapon = FTransform::Identity;
	/** The weapon-space frame the left hand works in (the weapon, or a magazine on its way during a reload). */
	FTransform LeftWeapon = FTransform::Identity;
	float RightArm = 0.f;   // 0 = the animation's arm, 1 = on target
	float LeftArm = 0.f;
	float RightFingers = 0.f;
	float LeftFingers = 0.f;
	float Trigger = 0.f;    // index finger: 0 along the frame, 1 on the trigger
	float SpineAim = 0.f;   // share of the aim pitch the torso takes
};

/** Blends a full-body clip (knock-down, get-up) over the retargeted pose. The clip's proportions are not copied. */
struct FLEAnimNode_BodyAction : public FAnimNode_Base
{
	FPoseLink Base;
	FPoseLink Clip;
	float Alpha = 0.f;

	virtual void Initialize_AnyThread(const FAnimationInitializeContext& Context) override;
	virtual void CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) override;
	virtual void Update_AnyThread(const FAnimationUpdateContext& Context) override;
	virtual void Evaluate_AnyThread(FPoseContext& Output) override;

private:
	FCompactPoseBoneIndex Hips = FCompactPoseBoneIndex(INDEX_NONE);
};

/** Puts both hands on the weapon: shoulder, two-bone arm, wrist and every finger, for any weapon position. */
struct FLEAnimNode_WeaponArms : public FAnimNode_Base
{
	FPoseLink Source;
	FLEWeaponBodyPose Pose;

	virtual void Initialize_AnyThread(const FAnimationInitializeContext& Context) override;
	virtual void CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) override;
	virtual void Update_AnyThread(const FAnimationUpdateContext& Context) override;
	virtual void Evaluate_AnyThread(FPoseContext& Output) override;

private:
	struct FBone
	{
		FCompactPoseBoneIndex Index = FCompactPoseBoneIndex(INDEX_NONE);
		FVector ChildOffset = FVector::ForwardVector; // next bone of the chain in this bone's space
		bool IsValid() const { return Index.GetInt() != INDEX_NONE; }
	};
	struct FArm
	{
		FBone Shoulder, Upper, Fore, Hand;
		FBone Fingers[5][3]; // thumb, index, middle, ring, little
		FLEHandRig Rig;
		bool bValid = false;
	};
	FArm Arms[2];
	FBone Spine[2];

	void SolveArm(FCompactPose& P, const FArm& Arm, ELEHand Hand, const FTransform& Weapon, float ArmWeight, float FingerWeight) const;
};
