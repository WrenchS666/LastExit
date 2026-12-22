// LAST EXIT - runtime retargeting of the GASP driver skeleton onto the visible player body (native, no Anim Blueprint).

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNode_SequencePlayer.h"
#include "AnimNodes/AnimNode_RetargetPoseFromMesh.h"
#include "Weapon/LEAnimNodesWeapon.h"
#include "LERetargetAnimInstance.generated.h"

class UIKRetargeter;
class UAnimSequenceBase;

/** WeaponArms( BodyAction( Retarget Pose From Mesh (source: the parent skeletal mesh component), knock-down clip ) ) */
struct FLERetargetAnimInstanceProxy : public FAnimInstanceProxy
{
	FLERetargetAnimInstanceProxy() = default;
	explicit FLERetargetAnimInstanceProxy(UAnimInstance* InAnimInstance) : FAnimInstanceProxy(InAnimInstance) {}

	virtual void Initialize(UAnimInstance* InAnimInstance) override;
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual FAnimNode_Base* GetCustomRootNode() override { return &ArmsNode; }
	virtual void GetCustomNodes(TArray<FAnimNode_Base*>& OutNodes) override
	{
		OutNodes.Add(&ArmsNode);
		OutNodes.Add(&ActionNode);
		OutNodes.Add(&RetargetNode);
		OutNodes.Add(&ClipPlayer);
	}

	FAnimNode_RetargetPoseFromMesh RetargetNode;
	FAnimNode_SequencePlayer_Standalone ClipPlayer;
	FLEAnimNode_BodyAction ActionNode;
	FLEAnimNode_WeaponArms ArmsNode;
	uint32 PlayedClipSerial = 0;
};

/**
 * Anim instance of the visible player body. The character's hidden driver mesh (the Game Animation Sample's UEFN
 * mannequin running the motion-matching Anim Blueprint) is its attach parent; every frame its pose is retargeted
 * onto this mesh with an IK Retargeter (RTG_UEFN_to_UE5_Mannequin from the sample: same approach as the sample's
 * ABP_GenericRetarget, here as a native node so no Anim Blueprint is needed). On top: a full-body clip layer
 * (knock-down and get-up) and the procedural weapon arms (ULEPistolComponent fills WeaponPose every frame).
 */
UCLASS(Transient, NotBlueprintable)
class LASTEXIT_API ULERetargetAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** IK Retargeter from the driver skeleton to this mesh's skeleton. Set before the anim instance initialises. */
	UPROPERTY(Transient)
	TObjectPtr<UIKRetargeter> Retargeter;

	static TSoftObjectPtr<UIKRetargeter> GetDefaultRetargeter();

	/** Written by the weapon component before this instance updates. */
	FLEWeaponBodyPose WeaponPose;

	/** Fall, lie still for HoldTime, get up. Start / End pick the used part of each clip (s). */
	void PlayKnockdown(UAnimSequenceBase* Fall, const FVector2D& FallPart, float FallRate, float HoldTime,
		UAnimSequenceBase* GetUp, const FVector2D& GetUpPart, float GetUpRate);

	UFUNCTION(BlueprintPure, Category = "LastExit|Animation")
	FString GetActionName() const;

	/** Read by the proxy. */
	float ActionAlpha = 0.f;
	uint32 ClipSerial = 0;
	float ClipRate = 1.f;
	float ClipStart = 0.f;
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> ClipSequence;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FLERetargetAnimInstanceProxy(this); }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override { delete InProxy; }
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> GetUpSequence;
	float ActionTime = -1.f;
	float GetUpStart = 0.f;
	float ActionEnd = 0.f;
	float GetUpPlayRate = 1.f;
	float GetUpClipStart = 0.f;
	bool bGettingUp = false;
};
