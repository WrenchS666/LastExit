// LAST EXIT - native animation graph for zombies (Mixamo skeleton): locomotion blend by speed plus one-shot actions.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNode_SequencePlayer.h"
#include "AnimNodes/AnimNode_TwoWayBlend.h"
#include "LEZombieAnimInstance.generated.h"

class UAnimSequenceBase;

/**
 * Graph: Blend(Locomotion, OneShot, ActionAlpha), Locomotion = Blend(Idle, Blend(Walk, Run, RunAlpha), MoveAlpha).
 * Walk/run playback rates follow the real ground speed so the feet do not slide. One-shot actions (attack, scream,
 * hit, death) play through their own sequence player and blend over the locomotion; death holds its last frame.
 * No Slot node: montage slots need Anim Blueprint subsystems (MovieSceneAnimMixer) that a native graph does not have.
 */
struct FLEZombieAnimInstanceProxy : public FAnimInstanceProxy
{
	FLEZombieAnimInstanceProxy() = default;
	explicit FLEZombieAnimInstanceProxy(UAnimInstance* InAnimInstance) : FAnimInstanceProxy(InAnimInstance) {}

	virtual void Initialize(UAnimInstance* InAnimInstance) override;
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual FAnimNode_Base* GetCustomRootNode() override { return &ActionBlend; }
	virtual void GetCustomNodes(TArray<FAnimNode_Base*>& OutNodes) override;

	FAnimNode_SequencePlayer_Standalone Idle;
	FAnimNode_SequencePlayer_Standalone Walk;
	FAnimNode_SequencePlayer_Standalone Run;
	FAnimNode_SequencePlayer_Standalone OneShot;
	FAnimNode_TwoWayBlend MoveBlend;   // A = walk, B = run
	FAnimNode_TwoWayBlend IdleBlend;   // A = idle, B = MoveBlend
	FAnimNode_TwoWayBlend ActionBlend; // A = IdleBlend (locomotion), B = OneShot
	uint32 PlayedOneShotSerial = 0;
};

UCLASS(Transient, NotBlueprintable)
class LASTEXIT_API ULEZombieAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> IdleSequence;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> WalkSequence;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> RunSequence;

	float WalkAnimSpeed = 110.f;
	float RunAnimSpeed = 450.f;

	/** Plays a one-shot action over the locomotion. bHoldLastFrame keeps it at full weight on its last frame (death). */
	void PlayOneShot(UAnimSequenceBase* Sequence, bool bHoldLastFrame, float PlayRate = 1.f);
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	bool IsPlayingOneShot() const { return OneShotSequence != nullptr && (bOneShotHold || OneShotElapsed < OneShotLength); }

	/** Name of the one-shot action playing now (empty when none). */
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	FString GetOneShotName() const { return IsPlayingOneShot() ? OneShotSequence->GetName() : FString(); }

	// Read by the proxy (game thread -> worker thread copy in PreUpdate).
	float Speed = 0.f;
	float ActionAlpha = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> OneShotSequence;

	float OneShotRate = 1.f;
	uint32 OneShotSerial = 0;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FLEZombieAnimInstanceProxy(this); }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override { delete InProxy; }
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	float OneShotElapsed = 0.f;
	float OneShotLength = 0.f;
	bool bOneShotHold = false;
};
