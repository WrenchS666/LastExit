#include "AI/LEZombieAnimInstance.h"

#include "Animation/AnimSequenceBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Pawn.h"

namespace
{
	constexpr float OneShotBlendIn = 0.18f;
	constexpr float UpperBlendIn = 0.1f;
	constexpr float UpperBlendOut = 0.3f;

	/** Moves Current towards Target at Rate per second (frame-rate independent smoothing for blend weights). */
	float Approach(float Current, float Target, float Rate, float Dt)
	{
		return Current + FMath::Clamp(Target - Current, -Rate * Dt, Rate * Dt);
	}
}

void ULEZombieAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	if (const USkeletalMeshComponent* Mesh = GetSkelMeshComponent())
	{
		if (const USkeletalMesh* Asset = Mesh->GetSkeletalMeshAsset())
		{
			const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
			for (int32 i = 0; i < Ref.GetNum(); ++i)
			{
				FString N = Ref.GetBoneName(i).ToString();
				int32 Colon;
				if (N.FindLastChar(TEXT(':'), Colon)) { N = N.Mid(Colon + 1); }
				N.RemoveFromStart(TEXT("mixamorig_"));
				if (N.Equals(TEXT("Spine"), ESearchCase::IgnoreCase))
				{
					SpineBone = Ref.GetBoneName(i);
					break;
				}
			}
		}
	}
}

void ULEZombieAnimInstance::PlayOneShot(UAnimSequenceBase* Sequence, bool bHoldLastFrame, float PlayRate, float StartTime,
	UAnimSequenceBase* Next, float NextRate, float EndTime, float NextDelay)
{
	if (!Sequence)
	{
		return;
	}
	OneShotSequence = Sequence;
	OneShotRate = FMath::Max(PlayRate, 0.1f);
	OneShotStart = FMath::Clamp(StartTime, 0.f, Sequence->GetPlayLength());
	const float End = EndTime > 0.f ? FMath::Min(EndTime, Sequence->GetPlayLength()) : Sequence->GetPlayLength();
	OneShotLength = FMath::Max(End - OneShotStart, 0.05f) / OneShotRate;
	if (Next)
	{
		OneShotLength += FMath::Max(0.f, NextDelay); // lies in the last pose until the next clip starts
	}
	OneShotElapsed = 0.f;
	bOneShotHold = bHoldLastFrame && !Next;
	bOneShotStopping = false;
	QueuedSequence = Next;
	QueuedRate = NextRate;
	OneShotBlendOutTime = 0.25f;
	++OneShotSerial;
}

void ULEZombieAnimInstance::StopOneShot(float BlendOut)
{
	if (IsPlayingOneShot() && !bOneShotStopping)
	{
		bOneShotStopping = true;
		StopElapsed = 0.f;
		StopDuration = FMath::Max(BlendOut, 0.05f);
		QueuedSequence = nullptr;
	}
}

void ULEZombieAnimInstance::PlayUpperBody(UAnimSequenceBase* Sequence, float PlayRate)
{
	if (!Sequence)
	{
		return;
	}
	UpperSequence = Sequence;
	UpperRate = FMath::Max(PlayRate, 0.1f);
	UpperLength = Sequence->GetPlayLength() / UpperRate;
	UpperElapsed = 0.f;
	++UpperSerial;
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
	const float Lateral = FVector::CrossProduct(MeshForward, P).Z;
	FlinchHeadBias = bHead ? 1.f : 0.f;
	// Secondary to the clips now: smaller than when the flinch was the whole reaction.
	FlinchMaxAngle = FMath::DegreesToRadians(bHeavy ? 18.f : (bHead ? 18.f : 10.f));
	FlinchMaxTwist = FMath::DegreesToRadians((bHeavy ? 12.f : 7.f) * Lateral);
	FlinchRise = bHeavy ? 0.08f : 0.05f;
	FlinchDecay = bHeavy ? 0.55f : (bHead ? 0.4f : 0.3f);
	FlinchTime = 0.f;
}

void ULEZombieAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	const float Dt = FMath::Max(DeltaSeconds, 1e-4f);
	const APawn* Pawn = TryGetPawnOwner();
	const FVector Velocity = Pawn ? Pawn->GetVelocity() : FVector::ZeroVector;
	Speed = static_cast<float>(Velocity.Size2D());

	// Yaw rate (turn in place / lean), smoothed.
	const float Yaw = Pawn ? static_cast<float>(Pawn->GetActorRotation().Yaw) : 0.f;
	if (bHasLastYaw)
	{
		const float Raw = FMath::FindDeltaAngleDegrees(LastYaw, Yaw) / Dt;
		YawRate = FMath::FInterpTo(YawRate, Raw, Dt, 12.f);
	}
	LastYaw = Yaw;
	bHasLastYaw = true;
	const float Accel = static_cast<float>(FVector::DotProduct((Velocity - LastVelocity) / Dt, Velocity.GetSafeNormal2D()));
	SmoothedAccel = FMath::FInterpTo(SmoothedAccel, Accel, Dt, 6.f);
	LastVelocity = Velocity;

	// ---- Gaits: weights by speed between the authored speeds, each clip at its stride-matched rate ----
	const float W = FMath::Max(WalkAnimSpeed, 20.f);
	const float J = JogSequence ? FMath::Max(JogAnimSpeed, W + 20.f) : W;
	const float R = FMath::Max(RunAnimSpeed, J + 20.f);
	float TargetWalkJog = 0.f, TargetGait = 0.f;
	if (JogSequence && Speed > W)
	{
		TargetWalkJog = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((Speed - W) / (J - W), 0.f, 1.f));
	}
	if (Speed > J)
	{
		TargetGait = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((Speed - J) / (R - J), 0.f, 1.f));
	}
	// Weights move at most 4 / s: a chase start blends from walk to jog to run instead of popping.
	WalkJogAlpha = Approach(WalkJogAlpha, TargetWalkJog, 4.f, Dt);
	GaitAlpha = Approach(GaitAlpha, TargetGait, 4.f, Dt);
	LocoAlpha = Approach(LocoAlpha, FMath::GetMappedRangeValueClamped(FVector2f(5.f, 45.f), FVector2f(0.f, 1.f), Speed), 6.f, Dt);
	// Play rates follow the real speed (stride-matched; no per-zombie scale here or the feet would slide). Below 55 %
	// of the authored walk speed the walk stops slowing down (a creep) and the locomotion blend fades towards idle.
	WalkRate = FMath::Clamp(Speed / W, 0.55f, 1.5f);
	JogRate = FMath::Clamp(Speed / J, 0.7f, 1.4f);
	RunRate = FMath::Clamp(Speed / R, 0.7f, 1.35f);
	GaitWeights = FVector((1.f - WalkJogAlpha) * (1.f - GaitAlpha), WalkJogAlpha * (1.f - GaitAlpha), GaitAlpha);
	AnimatedGroundSpeed = (GaitWeights.X * WalkRate * W + GaitWeights.Y * JogRate * J + GaitWeights.Z * RunRate * R) * LocoAlpha;
	DominantRate = GaitWeights.Z >= GaitWeights.X && GaitWeights.Z >= GaitWeights.Y ? RunRate : (GaitWeights.Y > GaitWeights.X ? JogRate : WalkRate);

	// ---- Turn in place: standing still and rotating -> turn clip (right) / shuffle (left) at the turn speed ----
	const float AbsYaw = FMath::Abs(YawRate);
	const float TargetTurn = Speed < 40.f ? FMath::Clamp((AbsYaw - 25.f) / 50.f, 0.f, 1.f) : 0.f;
	TurnAlpha = Approach(TurnAlpha, TargetTurn, 5.f, Dt);
	if (AbsYaw > 30.f)
	{
		bTurnLeft = YawRate < 0.f;
	}
	TurnRate = FMath::Clamp(AbsYaw / FMath::Max(TurnAnimYawRate, 10.f), 0.6f, 1.8f);

	// ---- Lean: into turns (roll) and accelerations (pitch), small ----
	const FVector MeshForward(0.f, 1.f, 0.f), MeshRight(1.f, 0.f, 0.f);
	const float Roll = FMath::Clamp(FMath::DegreesToRadians(YawRate) * Speed / 600.f * 9.f, -10.f, 10.f);
	const float Pitch = FMath::Clamp(SmoothedAccel / 1500.f * 6.f, -5.f, 7.f);
	const FVector LeanVec = MeshForward * Roll + MeshRight * Pitch;
	LeanAngle = FMath::DegreesToRadians(static_cast<float>(LeanVec.Size()));
	LeanAxis = LeanVec.IsNearlyZero() ? MeshRight : LeanVec.GetSafeNormal();

	// ---- Flinch envelope ----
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

	// ---- Full-body one-shot (with chain and early stop) ----
	float Target = 0.f;
	if (OneShotSequence)
	{
		OneShotElapsed += DeltaSeconds;
		if (bOneShotStopping)
		{
			StopElapsed += DeltaSeconds;
			Target = FMath::Max(0.f, 1.f - StopElapsed / StopDuration) * ActionAlpha;
			if (StopElapsed >= StopDuration)
			{
				OneShotSequence = nullptr;
				bOneShotStopping = false;
				bOneShotHold = false;
			}
		}
		else if (QueuedSequence && OneShotElapsed >= OneShotLength)
		{
			// Chain (fall -> get up): the next clip starts at full weight, the proxy cross-fades the two players' pose
			// through the restart blend-in below.
			UAnimSequenceBase* Next = QueuedSequence;
			QueuedSequence = nullptr;
			PlayOneShot(Next, false, QueuedRate);
			OneShotElapsed = OneShotBlendIn; // already fully blended in
			Target = 1.f;
		}
		else if (bOneShotHold || QueuedSequence)
		{
			Target = FMath::Min(1.f, OneShotElapsed / OneShotBlendIn);
		}
		else if (OneShotElapsed < OneShotLength)
		{
			Target = FMath::Min(OneShotElapsed / OneShotBlendIn, (OneShotLength - OneShotElapsed) / OneShotBlendOutTime);
		}
	}
	ActionAlpha = FMath::Clamp(Target, 0.f, 1.f);

	// ---- Upper-body hit clip ----
	float UpperTarget = 0.f;
	if (UpperSequence)
	{
		UpperElapsed += DeltaSeconds;
		if (UpperElapsed < UpperLength)
		{
			UpperTarget = FMath::Min(UpperElapsed / UpperBlendIn, (UpperLength - UpperElapsed) / UpperBlendOut);
		}
	}
	UpperAlpha = FMath::Clamp(UpperTarget, 0.f, 1.f);
}

void FLEZombieAnimInstanceProxy::GetCustomNodes(TArray<FAnimNode_Base*>& OutNodes)
{
	OutNodes.Add(&Flinch);
	OutNodes.Add(&Lean);
	OutNodes.Add(&ActionBlend);
	OutNodes.Add(&UpperLayer);
	OutNodes.Add(&LocoBlend);
	OutNodes.Add(&IdleTurnBlend);
	OutNodes.Add(&GaitBlend);
	OutNodes.Add(&WalkJogBlend);
	OutNodes.Add(&Idle);
	OutNodes.Add(&Turn);
	OutNodes.Add(&Walk);
	OutNodes.Add(&Jog);
	OutNodes.Add(&Run);
	OutNodes.Add(&UpperClip);
	OutNodes.Add(&OneShot);
}

void FLEZombieAnimInstanceProxy::Initialize(UAnimInstance* InAnimInstance)
{
	Flinch.Source.SetLinkNode(&Lean);
	Lean.Source.SetLinkNode(&ActionBlend);
	ActionBlend.A.SetLinkNode(&UpperLayer);
	ActionBlend.B.SetLinkNode(&OneShot);
	UpperLayer.BasePose.SetLinkNode(&LocoBlend);
	LocoBlend.A.SetLinkNode(&IdleTurnBlend);
	LocoBlend.B.SetLinkNode(&GaitBlend);
	IdleTurnBlend.A.SetLinkNode(&Idle);
	IdleTurnBlend.B.SetLinkNode(&Turn);
	GaitBlend.A.SetLinkNode(&WalkJogBlend);
	GaitBlend.B.SetLinkNode(&Run);
	WalkJogBlend.A.SetLinkNode(&Walk);
	WalkJogBlend.B.SetLinkNode(&Jog);
	for (FAnimNode_SequencePlayer_Standalone* Player : { &Idle, &Turn, &Walk, &Jog, &Run })
	{
		Player->SetLoopAnimation(true);
	}
	OneShot.SetLoopAnimation(false);
	UpperClip.SetLoopAnimation(false);

	// Upper-body layer: one input, branch from the first spine bone, mesh-space rotation so the torso keeps its
	// orientation over the walking hips.
	const ULEZombieAnimInstance* Instance = Cast<ULEZombieAnimInstance>(InAnimInstance);
	if (UpperLayer.BlendPoses.Num() == 0)
	{
		UpperLayer.AddPose();
	}
	UpperLayer.BlendPoses[0].SetLinkNode(&UpperClip);
	UpperLayer.BlendWeights[0] = 0.f;
	UpperLayer.bMeshSpaceRotationBlend = true;
	bUpperLayerReady = false;
	if (Instance && !Instance->SpineBone.IsNone() && UpperLayer.LayerSetup.Num() > 0)
	{
		FBranchFilter Filter;
		Filter.BoneName = Instance->SpineBone;
		Filter.BlendDepth = 0;
		UpperLayer.LayerSetup[0].BranchFilters.Reset();
		UpperLayer.LayerSetup[0].BranchFilters.Add(Filter);
		UpperLayer.InvalidatePerBoneBlendWeights();
		bUpperLayerReady = true;
	}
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
	// Late spine-bone discovery (mesh assigned after the instance was created).
	if (!bUpperLayerReady && !Instance->SpineBone.IsNone() && UpperLayer.LayerSetup.Num() > 0)
	{
		FBranchFilter Filter;
		Filter.BoneName = Instance->SpineBone;
		Filter.BlendDepth = 0;
		UpperLayer.LayerSetup[0].BranchFilters.Reset();
		UpperLayer.LayerSetup[0].BranchFilters.Add(Filter);
		UpperLayer.InvalidatePerBoneBlendWeights();
		bUpperLayerReady = true;
	}

	// The character fills the sequences after spawning: pick them up here (cheap pointer compares).
	if (Idle.GetSequence() != Instance->IdleSequence)
	{
		Idle.SetSequence(Instance->IdleSequence);
		bPhaseApplied = false;
	}
	if (!bPhaseApplied && Instance->IdleSequence)
	{
		// Zombies spawned together must not breathe / sway / step in sync.
		Idle.SetAccumulatedTime(Instance->PhaseOffset * Instance->IdleSequence->GetPlayLength());
		if (Instance->WalkSequence) { Walk.SetAccumulatedTime(Instance->PhaseOffset * Instance->WalkSequence->GetPlayLength()); }
		if (Instance->JogSequence) { Jog.SetAccumulatedTime(Instance->PhaseOffset * Instance->JogSequence->GetPlayLength()); }
		if (Instance->RunSequence) { Run.SetAccumulatedTime(Instance->PhaseOffset * Instance->RunSequence->GetPlayLength()); }
		Idle.SetPlayRate(Instance->RateScale);
		bPhaseApplied = true;
	}
	if (Walk.GetSequence() != Instance->WalkSequence) { Walk.SetSequence(Instance->WalkSequence); }
	if (Jog.GetSequence() != Instance->JogSequence) { Jog.SetSequence(Instance->JogSequence ? Instance->JogSequence.Get() : Instance->WalkSequence.Get()); }
	if (Run.GetSequence() != Instance->RunSequence) { Run.SetSequence(Instance->RunSequence); }
	// Turning right: the turn clip; turning left (or no clip): a slow shuffle of the walk.
	UAnimSequenceBase* TurnSeq = (!Instance->bTurnLeft && Instance->TurnSequence) ? Instance->TurnSequence.Get() : Instance->WalkSequence.Get();
	if (Turn.GetSequence() != TurnSeq) { Turn.SetSequence(TurnSeq); }

	if (Instance->OneShotSerial != PlayedOneShotSerial)
	{
		PlayedOneShotSerial = Instance->OneShotSerial;
		OneShot.SetSequence(Instance->OneShotSequence);
		OneShot.SetPlayRate(Instance->OneShotRate);
		OneShot.SetAccumulatedTime(Instance->OneShotStart);
	}
	if (Instance->UpperSerial != PlayedUpperSerial)
	{
		PlayedUpperSerial = Instance->UpperSerial;
		UpperClip.SetSequence(Instance->UpperSequence);
		UpperClip.SetPlayRate(Instance->UpperRate);
		UpperClip.SetAccumulatedTime(0.f);
	}

	LocoBlend.Alpha = Instance->LocoAlpha;
	IdleTurnBlend.Alpha = Instance->TurnAlpha;
	WalkJogBlend.Alpha = Instance->WalkJogAlpha;
	GaitBlend.Alpha = Instance->GaitAlpha;
	UpperLayer.BlendWeights[0] = bUpperLayerReady ? Instance->UpperAlpha : 0.f;
	ActionBlend.Alpha = Instance->ActionAlpha;
	Walk.SetPlayRate(Instance->WalkRate);
	Jog.SetPlayRate(Instance->JogSequence ? Instance->JogRate : Instance->WalkRate);
	Run.SetPlayRate(Instance->RunRate);
	Turn.SetPlayRate(TurnSeq == Instance->TurnSequence.Get() && TurnSeq ? Instance->TurnRate : 0.7f * Instance->TurnRate);
	Lean.Axis = Instance->LeanAxis;
	Lean.Angle = Instance->LeanAngle;
	Lean.Twist = 0.f;
	Lean.HeadBias = 0.f;
	Flinch.Axis = Instance->FlinchAxis;
	Flinch.Angle = Instance->FlinchAngle;
	Flinch.Twist = Instance->FlinchTwist;
	Flinch.HeadBias = Instance->FlinchHeadBias;
}
