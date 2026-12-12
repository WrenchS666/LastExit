// LAST EXIT - runtime retargeting of the GASP driver skeleton onto the visible player body (native, no Anim Blueprint).

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "AnimNodes/AnimNode_RetargetPoseFromMesh.h"
#include "LERetargetAnimInstance.generated.h"

class UIKRetargeter;

/** Proxy that runs a single Retarget Pose From Mesh node (source: the parent skeletal mesh component). */
struct FLERetargetAnimInstanceProxy : public FAnimInstanceProxy
{
	FLERetargetAnimInstanceProxy() = default;
	explicit FLERetargetAnimInstanceProxy(UAnimInstance* InAnimInstance) : FAnimInstanceProxy(InAnimInstance) {}

	virtual void Initialize(UAnimInstance* InAnimInstance) override;
	virtual FAnimNode_Base* GetCustomRootNode() override { return &RetargetNode; }
	virtual void GetCustomNodes(TArray<FAnimNode_Base*>& OutNodes) override { OutNodes.Add(&RetargetNode); }

	FAnimNode_RetargetPoseFromMesh RetargetNode;
};

/**
 * Anim instance of the visible player body. The character's hidden driver mesh (the Game Animation Sample's UEFN
 * mannequin running the motion-matching Anim Blueprint) is its attach parent; every frame its pose is retargeted
 * onto this mesh with an IK Retargeter (RTG_UEFN_to_UE5_Mannequin from the sample: same approach as the sample's
 * ABP_GenericRetarget, here as a native node so no Anim Blueprint is needed).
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

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FLERetargetAnimInstanceProxy(this); }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override { delete InProxy; }
	virtual void NativeInitializeAnimation() override;
};
