#include "Animation/LERetargetAnimInstance.h"

#include "Animation/AnimSequenceBase.h"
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

void ULERetargetAnimInstance::PlayKnockdown(UAnimSequenceBase* Fall, const FVector2D& FallPart, float FallRate, float HoldTime,
	UAnimSequenceBase* GetUp, const FVector2D& GetUpPart, float GetUpRate)
{
	if (!Fall || !GetUp)
	{
		return;
	}
	ClipSequence = Fall;
	ClipRate = FMath::Max(FallRate, 0.1f);
	ClipStart = static_cast<float>(FallPart.X);
	GetUpSequence = GetUp;
	GetUpPlayRate = FMath::Max(GetUpRate, 0.1f);
	GetUpClipStart = static_cast<float>(GetUpPart.X);
	++ClipSerial;
	ActionTime = 0.f;
	bGettingUp = false;
	// (The fall clip runs on past its used part while lying: its last pose holds.)
	GetUpStart = static_cast<float>(FallPart.Y - FallPart.X) / ClipRate + FMath::Max(0.f, HoldTime);
	ActionEnd = GetUpStart + static_cast<float>(GetUpPart.Y - GetUpPart.X) / GetUpPlayRate;
}

FString ULERetargetAnimInstance::GetActionName() const
{
	return ActionTime >= 0.f && ClipSequence ? ClipSequence->GetName() : FString();
}

void ULERetargetAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	if (ActionTime < 0.f)
	{
		ActionAlpha = 0.f;
		return;
	}
	ActionTime += DeltaSeconds;
	if (!bGettingUp && ActionTime >= GetUpStart)
	{
		bGettingUp = true;
		ClipSequence = GetUpSequence;
		ClipRate = GetUpPlayRate;
		ClipStart = GetUpClipStart;
		++ClipSerial;
	}
	constexpr float BlendIn = 0.12f, BlendOut = 0.45f;
	ActionAlpha = FMath::Clamp(FMath::Min(ActionTime / BlendIn, (ActionEnd - ActionTime) / BlendOut), 0.f, 1.f);
	if (ActionTime >= ActionEnd)
	{
		ActionTime = -1.f;
		ActionAlpha = 0.f;
	}
}

void FLERetargetAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	const ULERetargetAnimInstance* Instance = Cast<ULERetargetAnimInstance>(InAnimInstance);
	if (!Instance)
	{
		return;
	}
	ArmsNode.Pose = Instance->WeaponPose;
	ActionNode.Alpha = Instance->ActionAlpha;
	if (Instance->ClipSerial != PlayedClipSerial)
	{
		PlayedClipSerial = Instance->ClipSerial;
		ClipPlayer.SetSequence(Instance->ClipSequence);
		ClipPlayer.SetPlayRate(Instance->ClipRate);
		ClipPlayer.SetAccumulatedTime(Instance->ClipStart);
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
	ArmsNode.Source.SetLinkNode(&ActionNode);
	ActionNode.Base.SetLinkNode(&RetargetNode);
	ActionNode.Clip.SetLinkNode(&ClipPlayer);
	ClipPlayer.SetLoopAnimation(false);
	FAnimInstanceProxy::Initialize(InAnimInstance);
}
