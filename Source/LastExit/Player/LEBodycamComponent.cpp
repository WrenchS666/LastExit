#include "Player/LEBodycamComponent.h"

#include "Camera/CameraComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Movement/LECharacterMovementComponent.h"
#include "Animation/AnimInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Player/LECharacter.h"
#include "Weapon/LEPistolComponent.h"

ULEBodycamComponent::ULEBodycamComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics; // after movement, before the camera is evaluated
	SetIsReplicatedByDefault(false);
	LensMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/LastExit/PostProcess/M_BodycamLens.M_BodycamLens")));
}

void ULEBodycamComponent::Initialise(UCameraComponent* InCamera, USceneComponent* InArms)
{
	Camera = InCamera;
	Arms = InArms;
	if (Camera)
	{
		CameraBaseLocation = Camera->GetRelativeLocation();
		CurrentEyeHeight = TargetEyeHeight = DefaultEyeHeight = CameraBaseLocation.Z;
	}
	if (Arms)
	{
		ArmsBaseLocation = Arms->GetRelativeLocation();
		ArmsBaseRotation = Arms->GetRelativeRotation();
	}
}

void ULEBodycamComponent::BeginPlay()
{
	Super::BeginPlay();
	ApplyLensSettings();
}

void ULEBodycamComponent::ApplyLensSettings()
{
	if (!Camera)
	{
		return;
	}

	Camera->SetFieldOfView(FieldOfView);

	FPostProcessSettings& PP = Camera->PostProcessSettings;
	PP.bOverride_VignetteIntensity = true;
	PP.VignetteIntensity = Vignette;
	PP.bOverride_SceneFringeIntensity = true;
	PP.SceneFringeIntensity = ChromaticAberration;
	PP.bOverride_FilmGrainIntensity = true;
	PP.FilmGrainIntensity = FilmGrain;
	PP.bOverride_MotionBlurAmount = true;
	PP.MotionBlurAmount = 0.25f * MotionIntensity; // low motion blur keeps fast parkour readable
	Camera->PostProcessBlendWeight = 1.f;

	if (!LensMID && !LensMaterial.IsNull())
	{
		if (UMaterialInterface* Material = LensMaterial.LoadSynchronous())
		{
			LensMID = UMaterialInstanceDynamic::Create(Material, this);
			PP.AddBlendable(LensMID, 1.f);
		}
		else
		{
			UE_LOG(LogLastExitGame, Log, TEXT("Bodycam lens material not found (%s). Run Tools/make_lens_material.py to create it."), *LensMaterial.ToString());
		}
	}
	if (LensMID)
	{
		LensMID->SetScalarParameterValue(TEXT("Distortion"), LensDistortion);
	}
}

void ULEBodycamComponent::AddLandingImpact(float ImpactSpeed)
{
	const float Drop = LandingKick * (ImpactSpeed / 1300.f); // impact speeds are ~1.3x higher since gravity scale 1.7
	LandingVelocity -= Drop * FMath::Sqrt(LandingSpringStiffness);
}

void ULEBodycamComponent::SetTargetEyeHeight(float NewEyeHeight, float HeightAdjust)
{
	// The capsule centre just moved by HeightAdjust; shift the current value so the view stays put, then ease.
	CurrentEyeHeight += HeightAdjust;
	FollowedEye.Z += HeightAdjust;
	TargetEyeHeight = NewEyeHeight;
}

void ULEBodycamComponent::AddTraversalJolt(float Strength)
{
	JoltPitch += Strength;
}

void ULEBodycamComponent::AddWeaponJolt(float Strength)
{
	// The camera sits on the chest: the shoulder comes back into it, sharp and gone within a tenth of a second.
	ShotPitch += 0.8f * Strength;
	ShotRoll += (FMath::RandBool() ? 1.f : -1.f) * FMath::FRandRange(0.45f, 0.95f) * Strength;
	ShotBack += 0.95f * Strength;
}

void ULEBodycamComponent::OnTraversalStarted(ELETraversalType Type, float ObstacleHeight)
{
	switch (Type)
	{
	case ELETraversalType::LowVault:
	case ELETraversalType::Vault:
	case ELETraversalType::HighVault:
		ActionHeadWeight = VaultHeadWeight;
		JoltPitch += 2.f;
		JoltRoll += (FMath::RandBool() ? 1.f : -1.f) * VaultRollKick;
		break;
	case ELETraversalType::Climb:
		ActionHeadWeight = ClimbHeadWeight;
		JoltPitch += 4.5f;
		break;
	default: // mantle
		ActionHeadWeight = MantleHeadWeight;
		JoltPitch += 2.5f + FMath::Clamp(ObstacleHeight / 100.f, 0.f, 2.f);
		break;
	}
}

FVector ULEBodycamComponent::ComputeHeadOffset(const ACharacter& Character, float DeltaTime)
{
	if (!Body || Body->GetBoneIndex(HeadBoneName) == INDEX_NONE)
	{
		return FVector::ZeroVector;
	}

	const ULECharacterMovementComponent* Move = Cast<ULECharacterMovementComponent>(Character.GetCharacterMovement());
	const bool bTraversing = Move && Move->IsTraversing();
	// Landing reaction: the GASP land animation (heavy landings lock movement briefly) moves the head.
	const bool bLandingReaction = Move && Move->IsRecoveringFromLanding();
	const float TargetWeight = bTraversing ? ActionHeadWeight : (bLandingReaction ? LandingHeadWeight : 0.f);
	HeadWeight = FMath::FInterpTo(HeadWeight, TargetWeight, DeltaTime, HeadWeightBlendSpeed);

	// Head position in mesh space (stable across crouch capsule changes, which move the mesh with the feet).
	const FVector HeadWorld = Body->GetBoneLocation(HeadBoneName, EBoneSpaces::WorldSpace);
	const FVector HeadMesh = Body->GetComponentTransform().InverseTransformPosition(HeadWorld);

	// While moving normally, learn the head's rest position slowly; traversal offsets are measured against it.
	if (!bHasHeadRest)
	{
		HeadRestMeshSpace = HeadMesh;
		bHasHeadRest = true;
	}
	if (TargetWeight <= 0.f && HeadWeight < 0.05f)
	{
		HeadRestMeshSpace = FMath::VInterpTo(HeadRestMeshSpace, HeadMesh, DeltaTime, 3.f);
	}
	if (HeadWeight <= KINDA_SMALL_NUMBER)
	{
		return FVector::ZeroVector;
	}

	const FVector DeltaWorld = Body->GetComponentTransform().TransformVector(HeadMesh - HeadRestMeshSpace);
	const FVector DeltaActor = Character.GetActorTransform().InverseTransformVector(DeltaWorld);
	return (DeltaActor * HeadWeight * MotionIntensity).GetClampedToMaxSize(MaxHeadOffset);
}

void ULEBodycamComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!Camera || !Character || !Character->IsLocallyControlled() || DeltaTime <= 0.f)
	{
		return;
	}

	const UCharacterMovementComponent* Move = Character->GetCharacterMovement();
	const ULECharacterMovementComponent* LEMove = Cast<ULECharacterMovementComponent>(Move);
	const FVector Velocity = Character->GetVelocity();
	const float Speed2D = Velocity.Size2D();
	const bool bSliding = LEMove && LEMove->IsSliding();
	const bool bGrounded = Move && Move->IsMovingOnGround() && !bSliding;

	// ---- Head bob (stride cycle) ----
	// With head-follow the stride comes from the animation itself: no synthetic bob on top.
	const bool bHeadFollow = bFollowHead && Body && Body->GetBoneIndex(HeadBoneName) != INDEX_NONE;
	const float TargetBlend = !bHeadFollow && bGrounded && Speed2D > 50.f ? FMath::Clamp(Speed2D / 600.f, 0.f, 1.f) : 0.f;
	BobBlend = FMath::FInterpTo(BobBlend, TargetBlend, DeltaTime, 8.f);
	const float SprintAlpha = FMath::Clamp((Speed2D - 420.f) / 300.f, 0.f, 1.f);
	const float Frequency = FMath::Lerp(BobFrequencyWalk, BobFrequencySprint, SprintAlpha);
	BobPhase = FMath::Fmod(BobPhase + DeltaTime * Frequency * UE_TWO_PI, UE_TWO_PI * 2.f);

	const float BobZ = FMath::Sin(BobPhase * 2.f) * BobVertical * BobBlend;
	const float BobY = FMath::Sin(BobPhase) * BobHorizontal * BobBlend;
	const float StepRoll = FMath::Sin(BobPhase) * BobRoll * BobBlend;

	// ---- Strafe roll ----
	const float RightSpeed = FVector::DotProduct(Velocity, Character->GetActorRightVector());
	const float TargetRoll = FMath::Clamp(RightSpeed / 600.f, -1.f, 1.f) * StrafeRoll + (bSliding ? SlideRoll : 0.f);
	CurrentRoll = FMath::FInterpTo(CurrentRoll, TargetRoll, DeltaTime, 6.f);

	// ---- Landing spring ----
	// Sub-stepped: one explicit step over a long frame (hitch, background window, teleport) diverges to infinity and
	// the non-finite camera location then breaks ServerUpdateCamera every frame. Same result at normal frame rates.
	for (float Remaining = FMath::Min(DeltaTime, 0.25f); Remaining > 0.f; Remaining -= 1.f / 120.f)
	{
		const float Step = FMath::Min(Remaining, 1.f / 120.f);
		const float SpringAccel = -LandingSpringStiffness * LandingOffset - LandingSpringDamping * LandingVelocity;
		LandingVelocity += SpringAccel * Step;
		LandingOffset += LandingVelocity * Step;
	}
	if (!FMath::IsFinite(LandingOffset) || !FMath::IsFinite(LandingVelocity))
	{
		LandingOffset = 0.f;
		LandingVelocity = 0.f;
	}

	JoltPitch = FMath::FInterpTo(JoltPitch, 0.f, DeltaTime, 6.f);
	JoltRoll = FMath::FInterpTo(JoltRoll, 0.f, DeltaTime, 5.f);
	ShotPitch = FMath::FInterpTo(ShotPitch, 0.f, DeltaTime, 16.f);
	ShotRoll = FMath::FInterpTo(ShotRoll, 0.f, DeltaTime, 13.f);
	ShotBack = FMath::FInterpTo(ShotBack, 0.f, DeltaTime, 11.f);

	// ---- Sprint: lean into the run and widen the view a little ----
	const bool bSprinting = LEMove && LEMove->IsSprinting() && bGrounded;
	const float SprintTarget = bSprinting ? FMath::Clamp((Speed2D - 420.f) / 280.f, 0.f, 1.f) : 0.f;
	CurrentFOVBoost = FMath::FInterpTo(CurrentFOVBoost, SprintTarget * SprintFOVBoost, DeltaTime, 4.f);
	CurrentLean = FMath::FInterpTo(CurrentLean, SprintTarget * SprintLeanPitch, DeltaTime, 4.f);
	Camera->SetFieldOfView(FieldOfView + CurrentFOVBoost * MotionIntensity);

	// ---- Hand-held noise ----
	NoiseTime += DeltaTime;
	const float NoisePitch = FMath::PerlinNoise1D(NoiseTime * 0.6f) * IdleNoise;
	const float NoiseYaw = FMath::PerlinNoise1D(NoiseTime * 0.45f + 37.f) * IdleNoise;

	// ---- Eye height (crouch / slide) ----
	CurrentEyeHeight = FMath::FInterpTo(CurrentEyeHeight, TargetEyeHeight, DeltaTime, EyeHeightInterpSpeed);
	SlideDrop = FMath::FInterpTo(SlideDrop, bSliding ? SlideExtraDrop : 0.f, DeltaTime, 8.f);

	// ---- Body motion ----
	FVector CameraLocation;
	FVector HeadOffset = FVector::ZeroVector;
	if (bHeadFollow)
	{
		// The eye rides on the animated head (actor space), limited around the capsule axis and lightly smoothed.
		const FTransform ActorTransform = Character->GetActorTransform();
		const FVector HeadActor = ActorTransform.InverseTransformPosition(Body->GetBoneLocation(HeadBoneName, EBoneSpaces::WorldSpace));
		FVector Target = HeadActor + HeadEyeOffset;
		// Knocked down: the camera goes to the ground with the head, no limits.
		const ALECharacter* LECharacter = Cast<ALECharacter>(Character);
		const bool bKnocked = LECharacter && LECharacter->IsKnockedDown();
		KnockdownBlend = FMath::FInterpTo(KnockdownBlend, bKnocked ? 1.f : 0.f, DeltaTime, bKnocked ? 9.f : 4.f);
		const FVector Unlimited = HeadActor + FVector(0.0, 0.0, 9.0);
		Target.X = FMath::Clamp(Target.X, -HeadFollowLimit.Z, HeadFollowLimit.X);
		Target.Y = FMath::Clamp(Target.Y, -HeadFollowLimit.Y, HeadFollowLimit.Y);

		// Vertical: learn the standing head height (still, flat, not crouched), then keep the eye near it on the
		// ground (stairs, slopes, foot placement) and limit how far it follows the head down during traversals.
		const bool bTraversing = LEMove && LEMove->IsTraversing();
		// Short airborne moments on stairs and kerbs count as ground for the eye.
		const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		if (bGrounded)
		{
			LastGroundedTime = Now;
		}
		const bool bGroundedEye = bGrounded || (Now - LastGroundedTime < 0.25 && Velocity.Z > -350.f);
		const bool bStandingTall = FMath::IsNearlyEqual(TargetEyeHeight, DefaultEyeHeight, 1.f) && FMath::IsNearlyEqual(CurrentEyeHeight, DefaultEyeHeight, 2.f);
		if (bGrounded && !bTraversing && bStandingTall && Speed2D < 60.f && KnockdownBlend < 0.02f)
		{
			StandingHeadZ = bHasStandingHead ? FMath::FInterpTo(StandingHeadZ, Target.Z, DeltaTime, 1.5f) : Target.Z;
			const FQuat HeadNow = Body->GetComponentQuat().Inverse() * Body->GetBoneQuaternion(HeadBoneName);
			StandingHeadRotation = bHasStandingHead ? FQuat::Slerp(StandingHeadRotation, HeadNow, FMath::Min(1.f, DeltaTime * 2.f)) : HeadNow;
			bHasStandingHead = true;
		}
		if (bHasStandingHead)
		{
			const float RefZ = StandingHeadZ + (CurrentEyeHeight - DefaultEyeHeight);
			if (bTraversing)
			{
				Target.Z = FMath::Max(Target.Z, RefZ - TraversalHeadDip);
			}
			else if (bGroundedEye)
			{
				// Crouching: the capsule drops at once, the body takes a moment. Stay with the head until it is down, or
				// the camera looks out of the player's own chest.
				// (Heights are relative to the capsule centre, which moves down with the capsule.)
				const ACharacter* Defaults = GetDefault<ACharacter>(Character->GetClass());
				const float CapsuleDrop = Defaults->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
				const float HeadCap = FMath::Min(Target.Z, StandingHeadZ + FMath::Max(0.f, CapsuleDrop) + GroundedHeadRise);
				Target.Z = FMath::Clamp(Target.Z, RefZ - GroundedHeadDip, FMath::Max(RefZ + GroundedHeadRise, HeadCap));
			}
		}
		Target = FMath::Lerp(Target, Unlimited, KnockdownBlend);
		if (!bHasFollowedEye || DeltaTime > 0.25f)
		{
			FollowedEye = Target;
			bHasFollowedEye = true;
		}
		FollowedEye.X = FMath::FInterpTo(FollowedEye.X, Target.X, DeltaTime, HeadFollowSpeedXY);
		FollowedEye.Y = FMath::FInterpTo(FollowedEye.Y, Target.Y, DeltaTime, HeadFollowSpeedXY);
		FollowedEye.Z = FMath::FInterpTo(FollowedEye.Z, Target.Z, DeltaTime, HeadFollowSpeedZ);
		CameraLocation = FollowedEye;
		HeadOffset = FVector(1.f); // always sweep (the head can lean into walls)
	}
	else
	{
		// Legacy capsule camera: during traversal the camera follows the animated head (hands-on-ledge dip, pull-up).
		HeadOffset = ComputeHeadOffset(*Character, DeltaTime);
		CameraLocation = FVector(CameraBaseLocation.X, CameraBaseLocation.Y, CurrentEyeHeight - SlideDrop) + HeadOffset;
	}

	// Steps: hold the view where it was and let it catch up.
	{
		const float FeetZ = static_cast<float>(Character->GetActorLocation().Z) - Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const bool bOnFeet = Move && Move->IsMovingOnGround();
		const bool bStepping = LEMove && !LEMove->IsTraversing() && (bOnFeet || Move->IsFalling());
		if (bHasLastFeet && bStepping)
		{
			const float Moved = FeetZ - LastFeetZ - (bOnFeet ? 0.f : static_cast<float>(Velocity.Z) * DeltaTime);
			const float Smooth = bOnFeet ? Speed2D * DeltaTime * 0.7f + 400.f * DeltaTime + 2.f : 10.f;
			if (FMath::Abs(Moved) > Smooth && FMath::Abs(Moved) < 60.f && (bOnFeet || Moved > 0.f))
			{
				StepOffset = FMath::Clamp(StepOffset - Moved, -50.f, 50.f);
			}
		}
		LastFeetZ = FeetZ;
		bHasLastFeet = true;
		StepOffset = FMath::FInterpTo(StepOffset, 0.f, DeltaTime, 13.f);
		CameraLocation.Z += StepOffset;
	}

	// Keep the lens out of walls when the body pushes it forward.
	if (HeadOffset.SizeSquared() > 1.f && GetWorld())
	{
		const FTransform ActorTransform = Character->GetActorTransform();
		// From the capsule centre: it is always in free space (during a window dive it is inside the opening,
		// so the lens stays under the lintel and above the sill).
		const FVector SafeOrigin = Character->GetActorLocation();
		const FVector Desired = ActorTransform.TransformPosition(CameraLocation);
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LEBodycamClip), false, Character);
		// Walls only: a zombie at arm's length must not push the lens back into the player's own chest.
		FCollisionResponseParams WallsOnly(ECR_Block);
		WallsOnly.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
		if (GetWorld()->SweepSingleByChannel(Hit, SafeOrigin, Desired, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(CameraCollisionRadius), Params, WallsOnly)
			&& !Hit.bStartPenetrating) // the body is crossing an edge: no free point to pull the lens back to
		{
			CameraLocation = ActorTransform.InverseTransformPosition(Hit.Location);
		}
	}
	Camera->SetRelativeLocation(CameraLocation);

	const float K = MotionIntensity;
	const float LandingScale = bHeadFollow ? 0.35f : 1.f; // the land animation already moves the head
	const FVector OffsetLocation(-FMath::Min(ShotBack, 2.4f) * K, BobY * K, (BobZ + LandingOffset * LandingScale) * K);
	const FRotator OffsetRotation((NoisePitch - JoltPitch - CurrentLean + LandingOffset * 0.25f * LandingScale) * K, NoiseYaw * K, (StepRoll + CurrentRoll + JoltRoll) * K);

	// Free aim: the view trails behind the gun (ULEPistolComponent), a shot shakes it.
	FRotator ViewOffset = FRotator::ZeroRotator;
	if (const ALECharacter* LECharacter = Cast<ALECharacter>(Character); LECharacter && LECharacter->GetPistol())
	{
		ViewOffset = LECharacter->GetPistol()->GetViewOffset();
	}
	FQuat Extra = OffsetRotation.Quaternion() * FRotator(ViewOffset.Pitch + ShotPitch * K, ViewOffset.Yaw, ShotRoll * K).Quaternion();
	if (KnockdownBlend > 0.01f && bHeadFollow && bHasStandingHead && Character->GetController())
	{
		// How the head has turned against standing upright, applied to the view.
		const FQuat BodyQuat = Body->GetComponentQuat();
		const FQuat HeadNow = BodyQuat.Inverse() * Body->GetBoneQuaternion(HeadBoneName);
		const FQuat Tumble = BodyQuat * (HeadNow * StandingHeadRotation.Inverse()) * BodyQuat.Inverse();
		const FQuat View = Character->GetController()->GetControlRotation().Quaternion();
		const FQuat Local = View.Inverse() * Tumble * View;
		Extra = FQuat::Slerp(FQuat::Identity, Local, KnockdownBlend * KnockdownViewWeight) * Extra;
	}

	Camera->ClearAdditiveOffset();
	Camera->AddAdditiveOffset(FTransform(Extra, OffsetLocation), 0.f);

	// ---- Arms / weapon sway (lags behind look input) ----
	if (Arms && Character->GetController())
	{
		const FRotator Control = Character->GetController()->GetControlRotation();
		if (bHasLastControlRotation)
		{
			const FRotator Delta = (Control - LastControlRotation).GetNormalized();
			SwayRotation.Yaw = FMath::Clamp(SwayRotation.Yaw - Delta.Yaw * SwayAmount * 10.f, -SwayMax, SwayMax);
			SwayRotation.Pitch = FMath::Clamp(SwayRotation.Pitch + Delta.Pitch * SwayAmount * 10.f, -SwayMax, SwayMax);
		}
		LastControlRotation = Control;
		bHasLastControlRotation = true;
		SwayRotation = FMath::RInterpTo(SwayRotation, FRotator::ZeroRotator, DeltaTime, SwayReturnSpeed);

		const FVector ArmsBob(0.f, -BobY * 0.4f, -BobZ * 0.4f);
		Arms->SetRelativeLocationAndRotation(ArmsBaseLocation + ArmsBob * K, ArmsBaseRotation + SwayRotation * K);
	}
}
