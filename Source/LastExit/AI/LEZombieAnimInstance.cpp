#include "AI/LEZombieAnimInstance.h"

#include "Animation/AnimSequenceBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Player/LECharacter.h"

namespace
{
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
	UAnimSequenceBase* Next, float NextRate, float EndTime, float NextDelay, float HalfLife, float Delay)
{
	if (!Sequence)
	{
		return;
	}
	OneShotSequence = Sequence;
	OneShotRate = FMath::Max(PlayRate, 0.1f);
	OneShotEnd = EndTime > 0.f ? FMath::Min(EndTime, Sequence->GetPlayLength()) : Sequence->GetPlayLength();
	OneShotStart = FMath::Clamp(StartTime, 0.f, OneShotEnd);
	OneShotTime = OneShotStart;
	OneShotLength = FMath::Max(OneShotEnd - OneShotStart, 0.05f) / OneShotRate;
	if (Next)
	{
		OneShotLength += FMath::Max(0.f, NextDelay); // lies in the last pose until the next clip starts
	}
	OneShotElapsed = 0.f;
	OneShotBegan = (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0) + Delay; // holds its first pose until then
	bOneShotHold = bHoldLastFrame && !Next;
	QueuedSequence = Next;
	QueuedRate = NextRate;
	ActionAlpha = 1.f;
	UpperSequence = nullptr; // the whole body has something else to do
	UpperAlpha = 0.f;
	++OneShotSerial;
	SwingInto(HalfLife);
}

void ULEZombieAnimInstance::StopOneShot(float BlendOut)
{
	if (IsPlayingOneShot())
	{
		OneShotSequence = nullptr;
		QueuedSequence = nullptr;
		bOneShotHold = false;
		ActionAlpha = 0.f;
		SwingInto(FMath::Max(BlendOut, 0.05f) * 0.6f);
	}
}

void ULEZombieAnimInstance::Wound(ELEHitRegion Region)
{
	if (LEZombie::IsLeg(Region))
	{
		Limp = 0.2f;
		LimpSide = Region == ELEHitRegion::LegLeft ? 1.f : -1.f;
	}
	else if (LEZombie::IsArm(Region))
	{
		DeadArms[Region == ELEHitRegion::ArmLeft ? 0 : 1] = 1.f;
	}
	else if (Region == ELEHitRegion::Head)
	{
		BaseHead.X = FMath::FRandRange(0.24f, 0.36f) * (BaseHead.X < 0.f ? -1.f : 1.f);
	}
	else if (Region == ELEHitRegion::Belly)
	{
		BaseHunch = FMath::Max(BaseHunch, FMath::DegreesToRadians(13.f));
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
	UpperBegan = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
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
	// Zombies out of view are not animated: the one-shots run on the world's clock, so a fall nobody saw is over when it is.
	const double WorldNow = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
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
	GaitWeights = FVector((1.f - WalkJogAlpha) * (1.f - GaitAlpha), WalkJogAlpha * (1.f - GaitAlpha), GaitAlpha);
	// One stride clock for all three clips. A stride covers the blended clips' ground, so the feet stay where they are put;
	// below 55 % of the blend's own pace the steps stop slowing down (a creep) and the blend fades towards idle.
	auto StrideLength = [](const UAnimSequenceBase* Clip, const FLEGaitClip& Gait, float ClipSpeed)
	{
		return Clip ? ClipSpeed * Clip->GetPlayLength() / FMath::Max(Gait.Strides, 1.f) : ClipSpeed;
	};
	const float LW = StrideLength(WalkSequence, WalkGait, W), LJ = JogSequence ? StrideLength(JogSequence, JogGait, J) : LW, LR = StrideLength(RunSequence, RunGait, R);
	const float Stride = FMath::Max(20.f, static_cast<float>(GaitWeights.X) * LW + static_cast<float>(GaitWeights.Y) * LJ + static_cast<float>(GaitWeights.Z) * LR);
	const float Own = static_cast<float>(GaitWeights.X) * W / LW + static_cast<float>(GaitWeights.Y) * J / LJ + static_cast<float>(GaitWeights.Z) * R / LR;
	const float Pace = FMath::Clamp(Speed / Stride, 0.55f * Own, 1.5f * Own);
	// A bad leg: one step quicker than the other.
	const float Uneven = 1.f + Limp * static_cast<float>(GaitWeights.X) * FMath::Sin(static_cast<float>(FMath::Frac(StrideClock)) * UE_TWO_PI);
	StrideClock += Pace * Uneven * DeltaSeconds;
	WalkRate = Pace * LW / W;
	JogRate = Pace * LJ / J;
	RunRate = Pace * LR / R;
	AnimatedGroundSpeed = Pace * Stride * LocoAlpha;
	DominantRate = GaitWeights.Z >= GaitWeights.X && GaitWeights.Z >= GaitWeights.Y ? RunRate : (GaitWeights.Y > GaitWeights.X ? JogRate : WalkRate);

	// ---- Turn in place: standing still and rotating -> turn clip (right) / shuffle (left) at the turn speed ----
	const float AbsYaw = FMath::Abs(YawRate);
	const float TargetTurn = Speed < 40.f ? FMath::Clamp((AbsYaw - 25.f) / 50.f, 0.f, 1.f) : 0.f;
	TurnAlpha = Approach(TurnAlpha, TargetTurn, 5.f, Dt);
	if (AbsYaw > 30.f && bTurnLeft != (YawRate < 0.f))
	{
		bTurnLeft = YawRate < 0.f;
		if (TurnAlpha > 0.2f)
		{
			SwingInto(0.09f);
		}
	}
	TurnRate = FMath::Clamp(AbsYaw / FMath::Max(TurnAnimYawRate, 10.f), 0.6f, 1.8f);

	// ---- Lean: into turns (roll) and accelerations (pitch), small ----
	const FVector MeshForward(0.f, 1.f, 0.f), MeshRight(1.f, 0.f, 0.f);
	const float Roll = FMath::Clamp(FMath::DegreesToRadians(YawRate) * Speed / 600.f * 9.f, -10.f, 10.f);
	const float Pitch = FMath::Clamp(SmoothedAccel / 1500.f * 6.f, -5.f, 7.f);
	// (+X is the body's left: turning about -Y tips it to the right, about -X forward.)
	const FVector LeanVec = MeshForward * -Roll + MeshRight * -Pitch;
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

	// ---- Full-body one-shot: a clip, the one that follows it, and back to the legs ----
	if (OneShotSequence)
	{
		OneShotElapsed = static_cast<float>(WorldNow - OneShotBegan);
		if (!bOneShotHold && OneShotElapsed >= OneShotLength)
		{
			const float Over = OneShotElapsed - OneShotLength;
			if (UAnimSequenceBase* Next = QueuedSequence)
			{
				PlayOneShot(Next, false, QueuedRate, 0.f, nullptr, 1.f, -1.f, 0.f, 0.12f); // fall -> get up: the pose it lies in
				OneShotBegan -= Over;
				OneShotElapsed = Over;
			}
			if (OneShotElapsed >= OneShotLength)
			{
				OneShotSequence = nullptr;
				QueuedSequence = nullptr;
				ActionAlpha = 0.f;
				SwingInto(0.13f);
			}
		}
		if (OneShotSequence)
		{
			OneShotTime = FMath::Clamp(OneShotStart + OneShotElapsed * OneShotRate, OneShotStart, OneShotEnd);
		}
	}

	// ---- Upper-body hit clip ----
	float UpperTarget = 0.f;
	if (UpperSequence)
	{
		UpperElapsed = static_cast<float>(WorldNow - UpperBegan);
		if (UpperElapsed < UpperLength)
		{
			UpperTarget = FMath::Min(UpperElapsed / UpperBlendIn, (UpperLength - UpperElapsed) / UpperBlendOut);
		}
	}
	UpperAlpha = FMath::Clamp(UpperTarget, 0.f, 1.f);

	UpdateLife(Dt);
}

void ULEZombieAnimInstance::SetPersonality(FRandomStream& Rng, float InHuntSpeed)
{
	HuntSpeed = InHuntSpeed;
	BaseHunch = FMath::DegreesToRadians(Rng.FRandRange(-4.f, 9.f));
	BaseSlant = FMath::DegreesToRadians(Rng.FRandRange(-5.f, 5.f));
	BaseHead = FVector(FMath::DegreesToRadians(Rng.FRandRange(-17.f, 17.f)), FMath::DegreesToRadians(Rng.FRandRange(-4.f, 10.f)), FMath::DegreesToRadians(Rng.FRandRange(-9.f, 9.f)));
	Limp = Rng.FRand() < 0.4f ? Rng.FRandRange(0.05f, 0.14f) : 0.f; // the recorded walks limp by themselves
	TwitchEvery = Rng.FRandRange(2.2f, 9.f);
	TwitchTimer = Rng.FRandRange(0.5f, TwitchEvery);
	LifeTime = Rng.FRandRange(0.f, 100.f);
	// Most go for the throat with both arms, some with one that still works.
	const float Arms = Rng.FRand();
	ReachArms[0] = Arms < 0.2f ? 0.25f : Rng.FRandRange(0.75f, 1.f);
	ReachArms[1] = Arms > 0.8f ? 0.25f : Rng.FRandRange(0.75f, 1.f);
	WalkGait = FLEGaitClip::Measure(WalkSequence);
	JogGait = FLEGaitClip::Measure(JogSequence);
	RunGait = FLEGaitClip::Measure(RunSequence);
	StrideClock = PhaseOffset;
}

void ULEZombieAnimInstance::UpdateLife(float Dt)
{
	LifeTime += Dt;
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	// Lying, falling, getting up: the clips alone. (Those are the long one-shots; attacks and screams keep the posture.)
	const bool bDown = IsPlayingOneShot() && (bOneShotHold || QueuedSequence || OneShotSequence->GetName().Contains(TEXT("GetUp")));
	LifeWeight = Approach(LifeWeight, bDown ? 0.f : 1.f, bDown ? 7.f : 2.5f, Dt);

	// Breath, the sway of the limp, and the posture itself.
	const float Step = static_cast<float>(FMath::Frac(StrideClock)) * UE_TWO_PI;
	const float Walking = LocoAlpha * static_cast<float>(GaitWeights.X);
	Hunch = BaseHunch * (1.f - 0.5f * static_cast<float>(GaitWeights.Z)) + 0.02f * FMath::Sin(LifeTime * 1.7f) * (1.f - LocoAlpha);
	Slant = BaseSlant + LimpSide * Limp * 0.32f * FMath::Sin(Step + 0.6f) * Walking;

	// Twitches: the head jerks somewhere, stays a moment, comes back.
	TwitchTimer -= Dt;
	TwitchHold -= Dt;
	if (TwitchTimer <= 0.f)
	{
		TwitchTimer = TwitchEvery * FMath::FRandRange(0.5f, 1.6f);
		TwitchHold = FMath::FRandRange(0.06f, 0.35f);
		TwitchAim = FVector(FMath::FRandRange(-0.38f, 0.38f), FMath::FRandRange(-0.16f, 0.12f), FMath::FRandRange(-0.42f, 0.42f)) * (1.f - 0.6f * LookAlpha);
	}
	Twitch = FMath::VInterpTo(Twitch, TwitchHold > 0.f ? TwitchAim : FVector::ZeroVector, Dt, TwitchHold > 0.f ? 26.f : 7.f);
	HeadTurn = BaseHead * (1.f - 0.6f * LookAlpha) + Twitch;

	// Eyes and hands on whoever it is after. Local and cosmetic: the nearest player ahead of a zombie that hunts.
	SearchTimer -= Dt;
	const bool bHunting = Speed > HuntSpeed || (IsPlayingOneShot() && !bDown);
	if (SearchTimer <= 0.f && Mesh)
	{
		SearchTimer = 0.2f;
		Prey.Reset();
		if (bHunting || LookAlpha > 0.05f)
		{
			double Best = FMath::Square(1400.0);
			const FVector From = Mesh->GetComponentLocation();
			for (TActorIterator<ALECharacter> It(GetWorld()); It; ++It)
			{
				const FVector Way = It->GetActorLocation() - From;
				const double D = Way.SizeSquared2D();
				if (D < Best && FMath::Abs(Way.Z) < 400.0 && FVector::DotProduct(Way.GetSafeNormal2D(), Mesh->GetRightVector()) > 0.1) // component +Y = ahead
				{
					Best = D;
					Prey = *It;
				}
			}
		}
	}
	const AActor* Target = Prey.Get();
	const bool bLook = Target && !bDown && bHunting;
	float WantReach = 0.f;
	if (Target && Mesh)
	{
		const ALECharacter* Player = Cast<ALECharacter>(Target);
		const FVector Eyes = Target->GetActorLocation() + FVector(0.0, 0.0, Player && Player->IsDowned() ? -30.0 : 62.0);
		const FTransform& ToWorld = Mesh->GetComponentTransform();
		const FVector Look = ToWorld.InverseTransformPosition(Eyes);
		const FVector Chest = ToWorld.InverseTransformPosition(Eyes - FVector(0.0, 0.0, 22.0));
		LookPoint = LookAlpha < 0.02f ? Look : FMath::VInterpTo(LookPoint, Look, Dt, 10.f);
		ReachPoint = ReachAlpha < 0.02f ? Chest : FMath::VInterpTo(ReachPoint, Chest, Dt, 8.f);
		const float Distance = static_cast<float>(FVector::Dist2D(Target->GetActorLocation(), Mesh->GetComponentLocation()));
		// The attack clips swing the arms themselves.
		WantReach = bLook ? (1.f - FMath::SmoothStep(170.f, 430.f, Distance)) * (1.f - ActionAlpha) : 0.f;
	}
	LookAlpha = Approach(LookAlpha, bLook ? 0.85f : 0.f, bLook ? 3.f : 1.8f, Dt);
	const float Grope = 0.82f + 0.18f * FMath::PerlinNoise1D(LifeTime * 1.9f);
	ReachAlpha = Approach(ReachAlpha, WantReach * Grope * 0.85f, 2.6f, Dt);
}

void FLEZombieAnimInstanceProxy::GetCustomNodes(TArray<FAnimNode_Base*>& OutNodes)
{
	OutNodes.Add(&Life);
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
	Life.Source.SetLinkNode(&Flinch);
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
	ULEZombieAnimInstance* Instance = Cast<ULEZombieAnimInstance>(InAnimInstance);
	if (!Instance)
	{
		return;
	}
	if (Instance->TakenPose.Num() > 0)
	{
		Life.Taken = MoveTemp(Instance->TakenPose);
		Instance->TakenPose.Reset();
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
		Idle.SetPlayRate(Instance->RateScale);
		bPhaseApplied = true;
	}
	if (Walk.GetSequence() != Instance->WalkSequence) { Walk.SetSequence(Instance->WalkSequence); }
	if (Jog.GetSequence() != Instance->JogSequence) { Jog.SetSequence(Instance->JogSequence ? Instance->JogSequence.Get() : Instance->WalkSequence.Get()); }
	if (Run.GetSequence() != Instance->RunSequence) { Run.SetSequence(Instance->RunSequence); }
	// Without a clip for it: a slow shuffle of the walk.
	UAnimSequenceBase* TurnSeq = Instance->bTurnLeft ? Instance->TurnLeftSequence.Get() : Instance->TurnSequence.Get();
	const bool bTurnClip = TurnSeq != nullptr;
	if (!bTurnClip) { TurnSeq = Instance->WalkSequence.Get(); }
	if (Turn.GetSequence() != TurnSeq) { Turn.SetSequence(TurnSeq); }

	if (Instance->OneShotSerial != PlayedOneShotSerial)
	{
		PlayedOneShotSerial = Instance->OneShotSerial;
		OneShot.SetSequence(Instance->OneShotSequence);
		OneShot.SetPlayRate(0.f);
	}
	if (Instance->OneShotSequence)
	{
		OneShot.SetAccumulatedTime(Instance->OneShotTime);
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
	// The gaits do not run on their own: the stride clock says where each one is.
	auto Place = [Instance](FAnimNode_SequencePlayer_Standalone& Player, const FLEGaitClip& Gait)
	{
		if (const UAnimSequenceBase* Clip = Player.GetSequence())
		{
			const double Strides = FMath::Max(1.0, static_cast<double>(Gait.Strides));
			Player.SetPlayRate(0.f);
			Player.SetAccumulatedTime(static_cast<float>(FMath::Frac((Instance->StrideClock + Gait.Offset) / Strides)) * Clip->GetPlayLength());
		}
	};
	Place(Walk, Instance->WalkGait);
	Place(Jog, Instance->JogSequence ? Instance->JogGait : Instance->WalkGait);
	Place(Run, Instance->RunGait);
	Life.BlendSerial = Instance->PoseSwingSerial;
	Life.HalfLife = Instance->PoseHalfLife;
	Life.Weight = Instance->LifeWeight;
	Life.Hunch = Instance->Hunch;
	Life.Slant = Instance->Slant;
	Life.Head = Instance->HeadTurn;
	Life.LookAt = Instance->LookPoint;
	Life.LookWeight = Instance->LookAlpha;
	Life.ReachAt = Instance->ReachPoint;
	Life.Reach[0] = Instance->ReachAlpha * Instance->ReachArms[0] * (1.f - Instance->DeadArms[0]);
	Life.Reach[1] = Instance->ReachAlpha * Instance->ReachArms[1] * (1.f - Instance->DeadArms[1]);
	Turn.SetPlayRate(bTurnClip ? Instance->TurnRate : 0.7f * Instance->TurnRate);
	Lean.Axis = Instance->LeanAxis;
	Lean.Angle = Instance->LeanAngle;
	Lean.Twist = 0.f;
	Lean.HeadBias = 0.f;
	Flinch.Axis = Instance->FlinchAxis;
	Flinch.Angle = Instance->FlinchAngle;
	Flinch.Twist = Instance->FlinchTwist;
	Flinch.HeadBias = Instance->FlinchHeadBias;
}
