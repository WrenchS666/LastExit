#include "AI/LEZombieAnimInstance.h"

#include "Animation/AnimSequenceBase.h"
#include "Components/SkeletalMeshComponent.h"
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

void ULEZombieAnimInstance::TriggerFlinch(const FVector& TravelDirection, bool bHead, bool bHeavy)
{
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	if (!Mesh)
	{
		return;
	}
	// Component space (the Mixamo mesh is turned -90 inside the capsule; up stays up).
	FVector P = Mesh->GetComponentTransform().InverseTransformVectorNoScale(TravelDirection);
	P.Z = 0.f;
	if (!P.Normalize())
	{
		P = FVector::ForwardVector;
	}
	// Rotating the up axis towards P (about Up x P) leans the body the way the hit pushes it.
	FlinchAxis = FVector::CrossProduct(FVector::UpVector, P).GetSafeNormal();
	const FVector MeshForward(0.f, 1.f, 0.f); // Mixamo characters face +Y in component space
	const float Lateral = FVector::CrossProduct(MeshForward, P).Z; // + when pushed towards the character's left
	FlinchHeadBias = bHead ? 1.f : 0.f;
	FlinchMaxAngle = FMath::DegreesToRadians(bHeavy ? 26.f : (bHead ? 24.f : 15.f));
	FlinchMaxTwist = FMath::DegreesToRadians((bHeavy ? 16.f : 9.f) * Lateral);
	FlinchRise = bHeavy ? 0.09f : 0.06f;
	FlinchDecay = bHeavy ? 0.65f : (bHead ? 0.45f : 0.35f);
	FlinchTime = 0.f;
}

void ULEZombieAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	const APawn* Pawn = TryGetPawnOwner();
	Speed = Pawn ? static_cast<float>(Pawn->GetVelocity().Size2D()) : 0.f;

	// Flinch envelope: fast ease-in to the peak, quadratic fall-off back to the untouched pose.
	FlinchTime += DeltaSeconds;
	float Envelope = 0.f;
	if (FlinchTime < FlinchRise)
	{
		Envelope = FMath::SmoothStep(0.f, 1.f, FlinchTime / FlinchRise);
	}
	else if (FlinchTime < FlinchRise + FlinchDecay)
	{
		Envelope = FMath::Square(1.f - (FlinchTime - FlinchRise) / FlinchDecay);
	}
	FlinchAngle = FlinchMaxAngle * Envelope;
	FlinchTwist = FlinchMaxTwist * Envelope;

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
	OutNodes.Add(&Flinch);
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
	Flinch.Source.SetLinkNode(&ActionBlend);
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
	if (Idle.GetSequence() != Instance->IdleSequence)
	{
		Idle.SetSequence(Instance->IdleSequence);
		bPhaseApplied = false;
	}
	if (!bPhaseApplied && Instance->IdleSequence)
	{
		// Zombies spawned together must not breathe / sway in sync.
		Idle.SetAccumulatedTime(Instance->PhaseOffset * Instance->IdleSequence->GetPlayLength());
		Walk.SetAccumulatedTime(Instance->PhaseOffset * (Instance->WalkSequence ? Instance->WalkSequence->GetPlayLength() : 0.f));
		Idle.SetPlayRate(Instance->RateScale);
		bPhaseApplied = true;
	}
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
	Walk.SetPlayRate(FMath::Clamp(Speed / WalkRef, 0.6f, 2.2f) * Instance->RateScale);
	Run.SetPlayRate(FMath::Clamp(Speed / RunRef, 0.6f, 1.6f));
	Flinch.Axis = Instance->FlinchAxis;
	Flinch.Angle = Instance->FlinchAngle;
	Flinch.Twist = Instance->FlinchTwist;
	Flinch.HeadBias = Instance->FlinchHeadBias;
}
