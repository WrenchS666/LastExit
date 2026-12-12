#include "AI/LEZombieAnimInstance.h"

#include "Animation/AnimSequenceBase.h"
#include "GameFramework/Pawn.h"

namespace
{
	constexpr float OneShotBlendIn = 0.15f;
	constexpr float OneShotBlendOut = 0.25f;
}

void ULEZombieAnimInstance::PlayOneShot(UAnimSequenceBase* Sequence, bool bHoldLastFrame, float PlayRate)
{
	if (!Sequence)
	{
		return;
	}
	OneShotSequence = Sequence;
	OneShotRate = FMath::Max(PlayRate, 0.1f);
	OneShotLength = Sequence->GetPlayLength() / OneShotRate;
	OneShotElapsed = 0.f;
	bOneShotHold = bHoldLastFrame;
	++OneShotSerial;
}

void ULEZombieAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	const APawn* Pawn = TryGetPawnOwner();
	Speed = Pawn ? static_cast<float>(Pawn->GetVelocity().Size2D()) : 0.f;

	float Target = 0.f;
	if (OneShotSequence)
	{
		OneShotElapsed += DeltaSeconds;
		if (bOneShotHold)
		{
			Target = 1.f;
		}
		else if (OneShotElapsed < OneShotLength)
		{
			// Fade in at the start, fade out over the last OneShotBlendOut seconds.
			Target = FMath::Min(OneShotElapsed / OneShotBlendIn, (OneShotLength - OneShotElapsed) / OneShotBlendOut);
		}
	}
	ActionAlpha = FMath::Clamp(Target, 0.f, 1.f);
}

void FLEZombieAnimInstanceProxy::GetCustomNodes(TArray<FAnimNode_Base*>& OutNodes)
{
	OutNodes.Add(&ActionBlend);
	OutNodes.Add(&IdleBlend);
	OutNodes.Add(&MoveBlend);
	OutNodes.Add(&Idle);
	OutNodes.Add(&Walk);
	OutNodes.Add(&Run);
	OutNodes.Add(&OneShot);
}

void FLEZombieAnimInstanceProxy::Initialize(UAnimInstance* InAnimInstance)
{
	ActionBlend.A.SetLinkNode(&IdleBlend);
	ActionBlend.B.SetLinkNode(&OneShot);
	IdleBlend.A.SetLinkNode(&Idle);
	IdleBlend.B.SetLinkNode(&MoveBlend);
	MoveBlend.A.SetLinkNode(&Walk);
	MoveBlend.B.SetLinkNode(&Run);
	for (FAnimNode_SequencePlayer_Standalone* Player : { &Idle, &Walk, &Run })
	{
		Player->SetLoopAnimation(true);
	}
	OneShot.SetLoopAnimation(false);
	FAnimInstanceProxy::Initialize(InAnimInstance);
}

void FLEZombieAnimInstanceProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	const ULEZombieAnimInstance* Instance = Cast<ULEZombieAnimInstance>(InAnimInstance);
	if (!Instance)
	{
		return;
	}
	// The character fills the sequences after spawning: pick them up here (cheap pointer compares).
	if (Idle.GetSequence() != Instance->IdleSequence) { Idle.SetSequence(Instance->IdleSequence); }
	if (Walk.GetSequence() != Instance->WalkSequence) { Walk.SetSequence(Instance->WalkSequence); }
	if (Run.GetSequence() != Instance->RunSequence) { Run.SetSequence(Instance->RunSequence); }

	// A new one-shot restarts the action player from its first frame.
	if (Instance->OneShotSerial != PlayedOneShotSerial)
	{
		PlayedOneShotSerial = Instance->OneShotSerial;
		OneShot.SetSequence(Instance->OneShotSequence);
		OneShot.SetPlayRate(Instance->OneShotRate);
		OneShot.SetAccumulatedTime(0.f);
	}

	const float Speed = Instance->Speed;
	const float WalkRef = FMath::Max(Instance->WalkAnimSpeed, 1.f);
	const float RunRef = FMath::Max(Instance->RunAnimSpeed, WalkRef + 1.f);
	IdleBlend.Alpha = FMath::GetMappedRangeValueClamped(FVector2f(8.f, 60.f), FVector2f(0.f, 1.f), Speed);
	MoveBlend.Alpha = FMath::GetMappedRangeValueClamped(FVector2f(WalkRef * 1.4f, RunRef * 0.7f), FVector2f(0.f, 1.f), Speed);
	ActionBlend.Alpha = Instance->ActionAlpha;
	Walk.SetPlayRate(FMath::Clamp(Speed / WalkRef, 0.6f, 2.2f));
	Run.SetPlayRate(FMath::Clamp(Speed / RunRef, 0.6f, 1.6f));
}
