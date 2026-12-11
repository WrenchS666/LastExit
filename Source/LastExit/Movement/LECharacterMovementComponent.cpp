#include "Movement/LECharacterMovementComponent.h"

#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/RootMotionSource.h"
#include "Movement/LEParkourComponent.h"
#include "Movement/LETraversalRootMotion.h"

// ------------------------------------------------------------------------------------------------
// Saved move: carries sprint input so the server re-simulates exactly what the client predicted.
// ------------------------------------------------------------------------------------------------
class FLESavedMove : public FSavedMove_Character
{
public:
	typedef FSavedMove_Character Super;

	uint8 bSavedWantsToSprint : 1;

	FLESavedMove() : bSavedWantsToSprint(0) {}

	virtual void Clear() override
	{
		Super::Clear();
		bSavedWantsToSprint = 0;
	}

	virtual uint8 GetCompressedFlags() const override
	{
		uint8 Result = Super::GetCompressedFlags();
		if (bSavedWantsToSprint)
		{
			Result |= FLAG_Custom_0;
		}
		return Result;
	}

	virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const override
	{
		const FLESavedMove* Other = static_cast<const FLESavedMove*>(NewMove.Get());
		if (bSavedWantsToSprint != Other->bSavedWantsToSprint)
		{
			return false;
		}
		return Super::CanCombineWith(NewMove, InCharacter, MaxDelta);
	}

	virtual void SetMoveFor(ACharacter* C, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData) override
	{
		Super::SetMoveFor(C, InDeltaTime, NewAccel, ClientData);
		if (const ULECharacterMovementComponent* Move = Cast<ULECharacterMovementComponent>(C->GetCharacterMovement()))
		{
			bSavedWantsToSprint = Move->bWantsToSprint;
		}
	}

	virtual void PrepMoveFor(ACharacter* C) override
	{
		Super::PrepMoveFor(C);
		if (ULECharacterMovementComponent* Move = Cast<ULECharacterMovementComponent>(C->GetCharacterMovement()))
		{
			Move->bWantsToSprint = bSavedWantsToSprint;
		}
	}
};

class FLENetworkPredictionData_Client : public FNetworkPredictionData_Client_Character
{
public:
	explicit FLENetworkPredictionData_Client(const UCharacterMovementComponent& ClientMovement)
		: FNetworkPredictionData_Client_Character(ClientMovement)
	{
	}

	virtual FSavedMovePtr AllocateNewMove() override
	{
		return FSavedMovePtr(new FLESavedMove());
	}
};

// ------------------------------------------------------------------------------------------------

ULECharacterMovementComponent::ULECharacterMovementComponent()
{
	MaxWalkSpeed = 420.f;
	MaxWalkSpeedCrouched = 220.f;
	JumpZVelocity = 520.f;
	AirControl = 0.35f;
	BrakingDecelerationFalling = 1500.f;
	GroundFriction = 8.f;
	MaxStepHeight = 40.f;
	SetWalkableFloorAngle(46.f);
	NavAgentProps.bCanCrouch = true;
	NavAgentProps.bCanJump = true;
	bCanWalkOffLedgesWhenCrouching = true;
	SetCrouchedHalfHeight(55.f);
}

bool ULECharacterMovementComponent::IsCustomMovementMode(ELECustomMovementMode Mode) const
{
	return MovementMode == MOVE_Custom && CustomMovementMode == static_cast<uint8>(Mode);
}

bool ULECharacterMovementComponent::IsSprinting() const
{
	if (!bWantsToSprint || MovementMode != MOVE_Walking || IsCrouching() || !UpdatedComponent)
	{
		return false;
	}
	const FVector InputDir = Acceleration.GetSafeNormal2D();
	return !InputDir.IsNearlyZero() && FVector::DotProduct(InputDir, UpdatedComponent->GetForwardVector()) >= SprintForwardDotThreshold;
}

float ULECharacterMovementComponent::GetMaxSpeed() const
{
	float Speed = Super::GetMaxSpeed();

	if (IsSliding())
	{
		// Slide speed is limited by friction, not by a cap. Use a generous value so CalcVelocity does not clamp it.
		Speed = SprintSpeed * 2.f;
	}
	else if (IsSprinting())
	{
		Speed = SprintSpeed;
	}

	if (IsRecoveringFromLanding())
	{
		Speed *= HardLandingSpeedMultiplier;
	}
	return Speed;
}

float ULECharacterMovementComponent::GetMaxBrakingDeceleration() const
{
	if (IsSliding())
	{
		return SlideBrakingDeceleration;
	}
	return Super::GetMaxBrakingDeceleration();
}

bool ULECharacterMovementComponent::IsMovingOnGround() const
{
	return Super::IsMovingOnGround() || IsSliding();
}

bool ULECharacterMovementComponent::CanCrouchInCurrentState() const
{
	// Allow the crouched capsule to persist while sliding (custom mode).
	return Super::CanCrouchInCurrentState() || (IsSliding() && CanEverCrouch());
}

bool ULECharacterMovementComponent::CanAttemptJump() const
{
	if (IsTraversing())
	{
		return false;
	}
	return Super::CanAttemptJump() || (IsSliding() && IsJumpAllowed());
}

void ULECharacterMovementComponent::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);
	bWantsToSprint = (Flags & FSavedMove_Character::FLAG_Custom_0) != 0;
}

FNetworkPredictionData_Client* ULECharacterMovementComponent::GetPredictionData_Client() const
{
	check(PawnOwner != nullptr);
	if (ClientPredictionData == nullptr)
	{
		ULECharacterMovementComponent* MutableThis = const_cast<ULECharacterMovementComponent*>(this);
		MutableThis->ClientPredictionData = new FLENetworkPredictionData_Client(*this);
	}
	return ClientPredictionData;
}

void ULECharacterMovementComponent::UpdateCharacterStateBeforeMovement(float DeltaSeconds)
{
	Super::UpdateCharacterStateBeforeMovement(DeltaSeconds);

	// Crouch pressed while moving fast on the ground starts a slide.
	if (MovementMode == MOVE_Walking && bWantsToCrouch && !IsTraversing() && SlideCooldownRemaining <= 0.f
		&& Velocity.Size2D() >= SlideEnterMinSpeed)
	{
		EnterSlide();
	}
}

void ULECharacterMovementComponent::OnMovementUpdated(float DeltaSeconds, const FVector& OldLocation, const FVector& OldVelocity)
{
	Super::OnMovementUpdated(DeltaSeconds, OldLocation, OldVelocity);

	SlideCooldownRemaining = FMath::Max(0.f, SlideCooldownRemaining - DeltaSeconds);
	LandingRecoveryRemaining = FMath::Max(0.f, LandingRecoveryRemaining - DeltaSeconds);

	if (IsTraversing() && !GetRootMotionSourceByID(TraversalRootMotionId).IsValid())
	{
		FinishTraversal();
	}
}

void ULECharacterMovementComponent::ProcessLanded(const FHitResult& Hit, float RemainingTime, int32 Iterations)
{
	const float ImpactSpeed = FMath::Max(0.f, -Velocity.Z);
	LastLandingImpactSpeed = ImpactSpeed;

	if (ImpactSpeed >= HardLandingSpeed && HardLandingSpeed > 0.f)
	{
		LandingRecoveryRemaining = FMath::Min(MaxHardLandingRecoveryTime, HardLandingRecoveryTime * (ImpactSpeed / HardLandingSpeed));
		if (CharacterOwner && !CharacterOwner->bClientUpdating)
		{
			OnHardLanding.Broadcast(ImpactSpeed);
		}
	}

	Super::ProcessLanded(Hit, RemainingTime, Iterations);
}

void ULECharacterMovementComponent::HandleImpact(const FHitResult& Hit, float TimeSlice, const FVector& MoveDelta)
{
	Super::HandleImpact(Hit, TimeSlice, MoveDelta);
	if (CharacterOwner && !IsTraversing())
	{
		if (ULEParkourComponent* Parkour = CharacterOwner->FindComponentByClass<ULEParkourComponent>())
		{
			Parkour->NotifyMovementBlocked(Hit);
		}
	}
}

// ------------------------------------------------------------------------------------------------
// Slide
// ------------------------------------------------------------------------------------------------

void ULECharacterMovementComponent::EnterSlide()
{
	bWantsToCrouch = true;
	Velocity += Velocity.GetSafeNormal2D() * SlideEnterImpulse;
	SetMovementMode(MOVE_Custom, static_cast<uint8>(ELECustomMovementMode::Slide));
}

void ULECharacterMovementComponent::ExitSlide()
{
	SlideCooldownRemaining = SlideCooldown;
	SetMovementMode(MOVE_Walking);
}

bool ULECharacterMovementComponent::FindSlideSurface(FHitResult& OutHit) const
{
	if (!CharacterOwner || !UpdatedComponent)
	{
		return false;
	}
	const float HalfHeight = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Start = UpdatedComponent->GetComponentLocation();
	const FVector End = Start + FVector::DownVector * (HalfHeight + 20.f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LESlideSurface), false, CharacterOwner);
	return GetWorld()->LineTraceSingleByChannel(OutHit, Start, End, UpdatedComponent->GetCollisionObjectType(), Params)
		&& OutHit.ImpactNormal.Z >= GetWalkableFloorZ();
}

void ULECharacterMovementComponent::PhysCustom(float DeltaTime, int32 Iterations)
{
	Super::PhysCustom(DeltaTime, Iterations);

	if (IsSliding())
	{
		PhysSlide(DeltaTime, Iterations);
	}
}

void ULECharacterMovementComponent::PhysSlide(float DeltaTime, int32 Iterations)
{
	if (DeltaTime < MIN_TICK_TIME)
	{
		return;
	}

	RestorePreAdditiveRootMotionVelocity();

	FHitResult SurfaceHit;
	if (!bWantsToCrouch || !FindSlideSurface(SurfaceHit) || Velocity.SizeSquared2D() < FMath::Square(SlideExitSpeed))
	{
		ExitSlide();
		StartNewPhysics(DeltaTime, Iterations);
		return;
	}

	// Gravity pulls along the slope so downhill slides keep speed and uphill slides stop quickly.
	const FVector SlopeGravity = FVector::VectorPlaneProject(FVector::DownVector * SlideGravityForce, SurfaceHit.ImpactNormal);
	Velocity += SlopeGravity * DeltaTime;

	// Only allow light steering left/right while sliding.
	const FVector Right = UpdatedComponent->GetRightVector();
	if (FMath::Abs(FVector::DotProduct(Acceleration.GetSafeNormal(), Right)) > 0.5f)
	{
		Acceleration = Acceleration.ProjectOnTo(Right);
	}
	else
	{
		Acceleration = FVector::ZeroVector;
	}

	if (!HasAnimRootMotion() && !CurrentRootMotion.HasOverrideVelocity())
	{
		CalcVelocity(DeltaTime, SlideFriction, false, GetMaxBrakingDeceleration());
	}
	ApplyRootMotionToVelocity(DeltaTime);

	Iterations++;
	bJustTeleported = false;

	const FVector OldLocation = UpdatedComponent->GetComponentLocation();
	const FVector Delta = Velocity * DeltaTime;

	FHitResult Hit(1.f);
	SafeMoveUpdatedComponent(Delta, UpdatedComponent->GetComponentQuat(), true, Hit);
	if (Hit.Time < 1.f)
	{
		HandleImpact(Hit, DeltaTime, Delta);
		SlideAlongSurface(Delta, 1.f - Hit.Time, Hit.Normal, Hit, true);
	}

	// Keep the capsule glued to the slope.
	FHitResult NewSurface;
	if (FindSlideSurface(NewSurface))
	{
		const float HalfHeight = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const float Gap = (UpdatedComponent->GetComponentLocation().Z - HalfHeight) - NewSurface.ImpactPoint.Z;
		if (Gap > 1.f)
		{
			FHitResult SnapHit;
			SafeMoveUpdatedComponent(FVector(0.f, 0.f, -Gap + 1.f), UpdatedComponent->GetComponentQuat(), true, SnapHit);
		}
	}
	else
	{
		ExitSlide();
	}

	if (!bJustTeleported && !HasAnimRootMotion() && !CurrentRootMotion.HasOverrideVelocity())
	{
		const FVector NewVelocity = (UpdatedComponent->GetComponentLocation() - OldLocation) / DeltaTime;
		Velocity = FVector(NewVelocity.X, NewVelocity.Y, 0.f);
	}
}

// ------------------------------------------------------------------------------------------------
// Traversal (vault / mantle / climb) via root-motion source
// ------------------------------------------------------------------------------------------------

bool ULECharacterMovementComponent::StartTraversal(const FLETraversalData& Data, float Duration, float RiseFraction)
{
	if (!CharacterOwner || !UpdatedComponent || !Data.IsValid() || IsTraversing() || Duration <= 0.f)
	{
		return false;
	}

	const FVector Start = UpdatedComponent->GetComponentLocation();
	const FVector End = Data.EndLocation;

	// Waypoints: rise straight up near the face, (vault) cross over the far edge, then settle at End.
	TSharedPtr<FLERootMotionSource_Traversal> Move = MakeShared<FLERootMotionSource_Traversal>();
	const float Rise = FMath::Clamp(RiseFraction, 0.1f, 0.8f);
	Move->Points.Add(Start);
	Move->Fractions.Add(0.f);
	Move->Points.Add(Data.RiseLocation);
	Move->Fractions.Add(Rise);
	if (Data.Type == ELETraversalType::Vault)
	{
		Move->Points.Add(Data.CrossLocation);
		Move->Fractions.Add(FMath::Clamp(Rise + 0.3f, Rise + 0.05f, 0.9f));
	}
	Move->Points.Add(End);
	Move->Fractions.Add(1.f);

	Move->InstanceName = TEXT("LETraversal");
	Move->AccumulateMode = ERootMotionAccumulateMode::Override;
	Move->Priority = 500;
	Move->Duration = Duration;
	if (Data.Type == ELETraversalType::Vault)
	{
		// Keep momentum after a vault so it flows into the next stride.
		Move->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::SetVelocity;
		Move->FinishVelocityParams.SetVelocity = (End - Start).GetSafeNormal2D() * FMath::Max(Velocity.Size2D(), MaxWalkSpeed);
	}
	else
	{
		Move->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::ClampVelocity;
		Move->FinishVelocityParams.ClampVelocity = 150.f;
	}

	if (IsSliding())
	{
		SlideCooldownRemaining = SlideCooldown;
	}
	bWantsToCrouch = false;
	SetMovementMode(MOVE_Flying);
	TraversalRootMotionId = ApplyRootMotionSource(Move);
	ActiveTraversalType = Data.Type;
	TraversalEndLocation = End;

	if (!CharacterOwner->bClientUpdating)
	{
		OnTraversalStarted.Broadcast(Data.Type, Data.ObstacleHeight);
	}
	return true;
}

void ULECharacterMovementComponent::FinishTraversal()
{
	const ELETraversalType Finished = ActiveTraversalType;
	ActiveTraversalType = ELETraversalType::None;
	TraversalRootMotionId = 0;
	SetMovementMode(Finished == ELETraversalType::Vault ? MOVE_Falling : MOVE_Walking);
}
