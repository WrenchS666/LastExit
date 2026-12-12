#include "Animation/LERetargetAnimInstance.h"

#include "Retargeter/IKRetargeter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Player/LECharacter.h"

TSoftObjectPtr<UIKRetargeter> ULERetargetAnimInstance::GetDefaultRetargeter()
{
	return TSoftObjectPtr<UIKRetargeter>(FSoftObjectPath(TEXT("/Game/Characters/UE5_Mannequins/Rigs/RTG_UEFN_to_UE5_Mannequin.RTG_UEFN_to_UE5_Mannequin")));
}

void ULERetargetAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	if (!Retargeter)
	{
		Retargeter = GetDefaultRetargeter().LoadSynchronous();
	}
}

void FLERetargetAnimInstanceProxy::Initialize(UAnimInstance* InAnimInstance)
{
	ULERetargetAnimInstance* Instance = Cast<ULERetargetAnimInstance>(InAnimInstance);
	// The character decides which retargeter fits its visible body (player character or the Manny fallback).
	if (Instance && Instance->GetOwningComponent())
	{
		if (const ALECharacter* Character = Cast<ALECharacter>(Instance->GetOwningComponent()->GetOwner()))
		{
			if (UIKRetargeter* FromCharacter = Character->GetBodyRetargeter())
			{
				Instance->Retargeter = FromCharacter;
			}
		}
	}
	if (Instance && !Instance->Retargeter)
	{
		Instance->Retargeter = ULERetargetAnimInstance::GetDefaultRetargeter().LoadSynchronous();
	}
	RetargetNode.RetargetFrom = ERetargetSourceMode::ParentSkeletalMeshComponent;
	RetargetNode.IKRetargeterAsset = Instance ? Instance->Retargeter.Get() : nullptr;
	RetargetNode.bSuppressWarnings = false;
	FAnimInstanceProxy::Initialize(InAnimInstance);
}
