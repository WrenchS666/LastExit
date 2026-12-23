#include "Movement/LECharacterMovementComponent.h"

#include "Player/LECharacter.h"

#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/RootMotionSource.h"
#include "Movement/LEParkourComponent.h"
#include "Movement/LETraversalRootMotion.h"
#include "World/LEMechanism.h"
#include "HAL/IConsoleManager.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementReplication.h"

static TAutoConsoleVariable<int32> CVarNetDebug(
	TEXT("le.NetDebug"), 0,
	TEXT("1 = log every server movement correction received by the owning client (with movement state)."),
	ECVF_Default);

// ------------------------------------------------------------------------------------------------
// Saved move: carries sprint input so the server re-simulates exactly what the client predicted.
// ------------------------------------------------------------------------------------------------
class FLESavedMove : public FSavedMove_Character
{
public:
	typedef FSavedMove_Character Super;

	uint8 bSavedWantsToSprint : 1;
	uint8 bSavedWantsToSlide : 1;
	uint8 bSavedTraversing : 1;
	uint8 bSavedWantsToGrapple : 1;

	// Timers and the air speed cap as they were when the move started: a replay after a correction must see the same
	// values, or it simulates something else than the first time (and the next correction follows).
	float SavedSlideCooldown = 0.f;
	float SavedSlideBoost = 0.f;
	float SavedLandingRecovery = 0.f;
	float SavedCoyoteTime = 0.f;
	float SavedTakeoffSpeed = 0.f;
	float SavedRecentSpeed = 0.f;
	float SavedGrappleCooldown = 0.f;
	float SavedGrappleTime = 0.f;
	float SavedGrappleBlocked = 0.f;
	FVector SavedGrapplePoint = FVector::ZeroVector;

	FLESavedMove() : bSavedWantsToSprint(0), bSavedWantsToSlide(0), bSavedTraversing(0), bSavedWantsToGrapple(0) {}

	virtual void Clear() override
	{
		Super::Clear();
		bSavedWantsToSprint = 0;
		bSavedWantsToSlide = 0;
		bSavedTraversing = 0;
		bSavedWantsToGrapple = 0;
		SavedGrappleCooldown = SavedGrappleTime = SavedGrappleBlocked = 0.f;
		SavedGrapplePoint = FVector::ZeroVector;
		SavedSlideBoost = SavedSlideCooldown = SavedLandingRecovery = SavedCoyoteTime = SavedTakeoffSpeed = SavedRecentSpeed = 0.f;
	}

	virtual uint8 GetCompressedFlags() const override
	{
		uint8 Result = Super::GetCompressedFlags();
		if (bSavedWantsToSprint)
		{
			Result |= FLAG_Custom_0;
		}
		if (bSavedWantsToSlide)
		{
			Result |= FLAG_Custom_1;
		}
		if (bSavedWantsToGrapple)
		{
			Result |= FLAG_Custom_2;
		}
		return Result;
	}

	virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const override
	{
		const FLESavedMove* Other = static_cast<const FLESavedMove*>(NewMove.Get());
		if (bSavedWantsToSprint != Other->bSavedWantsToSprint || bSavedWantsToSlide != Other->bSavedWantsToSlide
			|| bSavedWantsToGrapple || Other->bSavedWantsToGrapple)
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
			bSavedWantsToSlide = Move->bWantsToSlide;
			bSavedTraversing = Move->bMontageTraversal;
			bSavedWantsToGrapple = Move->bWantsToGrapple;
			SavedGrappleCooldown = Move->GrappleCooldownRemaining;
			SavedGrappleTime = Move->GrappleTime;
			SavedGrappleBlocked = Move->GrappleBlockedTime;
			SavedSlideCooldown = Move->SlideCooldownRemaining;
			SavedSlideBoost = Move->SlideBoostRemaining;
			SavedLandingRecovery = Move->LandingRecoveryRemaining;
			SavedCoyoteTime = Move->CoyoteTimeRemaining;
			SavedTakeoffSpeed = Move->TakeoffSpeed;
			SavedRecentSpeed = Move->RecentSpeed;
		}
	}

	virtual void PostUpdate(ACharacter* C, EPostUpdateMode PostUpdateMode) override
	{
		Super::PostUpdate(C, PostUpdateMode);
		if (PostUpdateMode == PostUpdate_Record)
		{
			if (const ULECharacterMovementComponent* Move = Cast<ULECharacterMovementComponent>(C->GetCharacterMovement()))
			{
				SavedGrapplePoint = Move->GrapplePoint; // found during this move: a replay takes it from here
			}
		}
	}

	virtual void CombineWith(const FSavedMove_Character* OldMove, ACharacter* InCharacter, APlayerController* PC, const FVector& OldStartLocation) override
	{
		Super::CombineWith(OldMove, InCharacter, PC, OldStartLocation);
		// The combined move is simulated again from the old move's start.
		const FLESavedMove* Old = static_cast<const FLESavedMove*>(OldMove);
		SavedSlideCooldown = Old->SavedSlideCooldown;
		SavedSlideBoost = Old->SavedSlideBoost;
		SavedLandingRecovery = Old->SavedLandingRecovery;
		SavedCoyoteTime = Old->SavedCoyoteTime;
		SavedTakeoffSpeed = Old->SavedTakeoffSpeed;
		SavedRecentSpeed = Old->SavedRecentSpeed;
		SavedGrappleCooldown = Old->SavedGrappleCooldown;
		SavedGrappleTime = Old->SavedGrappleTime;
		SavedGrappleBlocked = Old->SavedGrappleBlocked;
		RestoreTimers(InCharacter);
	}

	void RestoreTimers(ACharacter* C) const
	{
		if (ULECharacterMovementComponent* Move = C ? Cast<ULECharacterMovementComponent>(C->GetCharacterMovement()) : nullptr)
		{
			Move->SlideCooldownRemaining = SavedSlideCooldown;
			Move->SlideBoostRemaining = SavedSlideBoost;
			Move->LandingRecoveryRemaining = SavedLandingRecovery;
			Move->CoyoteTimeRemaining = SavedCoyoteTime;
			Move->TakeoffSpeed = SavedTakeoffSpeed;
			Move->RecentSpeed = SavedRecentSpeed;
			Move->GrappleCooldownRemaining = SavedGrappleCooldown;
			Move->GrappleTime = SavedGrappleTime;
			Move->GrappleBlockedTime = SavedGrappleBlocked;
		}
	}

	virtual void PrepMoveFor(ACharacter* C) override
	{
		Super::PrepMoveFor(C);
		if (ULECharacterMovementComponent* Move = Cast<ULECharacterMovementComponent>(C->GetCharacterMovement()))
		{
			Move->bWantsToSprint = bSavedWantsToSprint;
			Move->bWantsToSlide = bSavedWantsToSlide;
			Move->bWantsToGrapple = bSavedWantsToGrapple;
			Move->GrapplePoint = SavedGrapplePoint;
			// A correction for a move from just before the traversal puts the client back into falling / walking: the moves of
			// the traversal are replayed as what they were (otherwise the client reports "not flying" and the server ends it).
			if (bSavedTraversing && Move->bMontageTraversal && Move->MovementMode != MOVE_Flying)
			{
				Move->SetMovementMode(MOVE_Flying);
			}
		}
		RestoreTimers(C);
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
	MaxWalkSpeed = RunSpeedForward;
	MaxWalkSpeedCrouched = CrouchSpeedForward;
	// Heavier than the engine default: a 1.1 m jump that is over in about 0.75 s instead of a floaty second.
	GravityScale = 1.7f;
	JumpZVelocity = 605.f;
	AirControl = 0.5f;
	// Low air braking: letting go of the stick in a jump does not stop the body in mid-air (momentum).
	BrakingDecelerationFalling = 350.f;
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

	// Direction-dependent run/crouch speed like the GASP character (forward > strafe > backward), from the input
	// direction relative to the facing: both are in the saved moves, so this stays deterministic for prediction.
	if (MovementMode == MOVE_Walking && UpdatedComponent && !IsSprinting())
	{
		const FVector InputDir = Acceleration.GetSafeNormal2D();
		if (!InputDir.IsNearlyZero())
		{
			const float Dot = FVector::DotProduct(InputDir, UpdatedComponent->GetForwardVector().GetSafeNormal2D());
			const bool bCrouch = IsCrouching();
			const float Forward = bCrouch ? CrouchSpeedForward : RunSpeedForward;
			const float Strafe = bCrouch ? CrouchSpeedStrafe : RunSpeedStrafe;
			const float Backward = bCrouch ? CrouchSpeedBackward : RunSpeedBackward;
			Speed = Dot >= 0.f ? FMath::Lerp(Strafe, Forward, Dot) : FMath::Lerp(Strafe, Backward, -Dot);
		}
	}

	if (MovementMode == MOVE_Falling && bKeepTakeoffSpeedInAir)
	{
		// A jump or a drop keeps the speed it started with (sprint jumps, slide jumps, running off roofs).
		Speed = FMath::Max(Speed, FMath::Min(TakeoffSpeed, SprintSpeed * 1.3f));
	}

	if (MovementMode == MOVE_Walking && IsCrouching() && SlideCooldownRemaining > SlideCooldown - 0.2f)
	{
		// Getting up out of a slide: the crouch speed must not brake the body for the moment that takes.
		Speed = FMath::Max(Speed, RunSpeedForward);
	}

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
	if (const ALECharacter* Character = Cast<ALECharacter>(CharacterOwner); Character && Character->IsKnockedDown())
	{
		Speed = 0.f; // on the ground, stunned
	}
	else if (Character && Character->IsDowned())
	{
		Speed = FMath::Min(Speed, DownedSpeed); // 0 HP: crawling until revived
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
	return Super::CanAttemptJump() || ((IsSliding() || IsOnLadder() || IsGrappling()) && IsJumpAllowed());
}

bool ULECharacterMovementComponent::DoJump(bool bReplayingMoves, float DeltaTime)
{
	if (IsOnLadder())
	{
		// Push off the ladder, backwards and up.
		const ALELadder* Ladder = CurrentLadder.Get();
		const FVector Inward = Ladder ? Ladder->GetInward() : CharacterOwner->GetActorForwardVector().GetSafeNormal2D();
		CurrentLadder = nullptr;
		Velocity = -Inward * LadderJumpOffSpeed + FVector(0.f, 0.f, JumpZVelocity * 0.7f);
		SetMovementMode(MOVE_Falling);
		return true;
	}
	if (IsGrappling())
	{
		EndGrapple(false); // lets go and keeps the swing
		return true;
	}
	const bool bJumped = Super::DoJump(bReplayingMoves, DeltaTime);
	if (bJumped)
	{
		CoyoteTimeRemaining = 0.f; // one jump per edge
	}
	return bJumped;
}

// ------------------------------------------------------------------------------------------------
// Ladder
// ------------------------------------------------------------------------------------------------

void ULECharacterMovementComponent::TryEnterLadder()
{
	if (!CharacterOwner || !UpdatedComponent || IsTraversing() || IsOnLadder() || !(MovementMode == MOVE_Walking || MovementMode == MOVE_Falling))
	{
		return;
	}
	const float HalfHeight = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	ALELadder* Ladder = ALELadder::FindLadderAt(GetWorld(), UpdatedComponent->GetComponentLocation(), HalfHeight);
	if (!Ladder)
	{
		return;
	}
	// Grab it by pushing towards it (walking up to it, or falling past it while holding forward). Falling past it
	// backwards (stepping off the roof onto the ladder) grabs it too.
	const float Towards = FVector::DotProduct(Acceleration.GetSafeNormal2D(), Ladder->GetInward());
	const bool bGrab = MovementMode == MOVE_Walking ? Towards > 0.6f : (FMath::Abs(Towards) > 0.6f && Velocity.Z < 150.f);
	if (!bGrab)
	{
		return;
	}
	if (IsCrouching())
	{
		bWantsToCrouch = false;
		UnCrouch(false);
	}
	CurrentLadder = Ladder;
	Velocity = FVector::ZeroVector;
	SetMovementMode(MOVE_Custom, static_cast<uint8>(ELECustomMovementMode::Ladder));
}

void ULECharacterMovementComponent::PhysLadder(float DeltaTime, int32 Iterations)
{
	if (DeltaTime < MIN_TICK_TIME || !CharacterOwner)
	{
		return;
	}
	const float HalfHeight = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Radius = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleRadius();
	ALELadder* Ladder = CurrentLadder.Get();
	if (!Ladder)
	{
		// Corrected into ladder mode by the server, or replaying: find the ladder we are on again.
		Ladder = ALELadder::FindLadderAt(GetWorld(), UpdatedComponent->GetComponentLocation(), HalfHeight);
		CurrentLadder = Ladder;
	}
	if (!Ladder)
	{
		SetMovementMode(MOVE_Falling);
		StartNewPhysics(DeltaTime, Iterations);
		return;
	}

	const FVector Inward = Ladder->GetInward();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Inward);
	const FVector Input = Acceleration.GetSafeNormal2D();
	const float Climb = FMath::Abs(FVector::DotProduct(Input, Inward)) > 0.3f ? FMath::Sign(FVector::DotProduct(Input, Inward)) : 0.f;

	const FVector Loc = UpdatedComponent->GetComponentLocation();
	const FVector Local = Ladder->GetActorTransform().InverseTransformPosition(Loc);
	const float FeetLocalZ = Local.Z - HalfHeight;
	if (FMath::Abs(Local.X) > 150.0 || FMath::Abs(Local.Y) > 150.0)
	{
		// Moved away from it by something else (teleport, respawn).
		CurrentLadder = nullptr;
		SetMovementMode(MOVE_Falling);
		StartNewPhysics(DeltaTime, Iterations);
		return;
	}

	// Top: up over the edge, then forward onto the surface behind the ladder. Where the body is says which part comes next,
	// so a replayed or corrected move continues it. Once the feet are nearly up it finishes by itself.
	if (Climb >= 0.f && FeetLocalZ >= Ladder->Height - (Climb > 0.f ? 35.f : 22.f))
	{
		const FVector TopBase = Ladder->GetActorTransform().TransformPosition(FVector(0.f, 0.f, Ladder->Height));
		for (const float Ahead : { Radius + 30.f, Radius + 70.f })
		{
			const FVector Target = TopBase + Inward * Ahead + FVector(0.f, 0.f, HalfHeight + 3.f);
			FCollisionQueryParams Params(SCENE_QUERY_STAT(LELadderTop), false, CharacterOwner);
			if (GetWorld()->OverlapBlockingTestByChannel(Target, FQuat::Identity, UpdatedComponent->GetCollisionObjectType(),
				FCollisionShape::MakeCapsule(Radius * 0.95f, HalfHeight), Params))
			{
				continue;
			}
			const float Rise = Ladder->Height + 3.f - FeetLocalZ;
			const float Way = Ahead - static_cast<float>(Local.X);
			if (Way <= 2.f)
			{
				CurrentLadder = nullptr;
				Velocity = Inward * LadderTopSpeed;
				SetMovementMode(MOVE_Walking);
				StartNewPhysics(DeltaTime, Iterations);
				return;
			}
			// A rounded corner: the way forward opens while the last of the rise is made.
			const float Up = FMath::Clamp(Rise / DeltaTime, 0.f, Ladder->ClimbSpeed);
			const float Forward = LadderTopSpeed * FMath::Clamp(1.f - Rise / 14.f, 0.f, 1.f);
			Velocity = FVector::UpVector * Up + Inward * FMath::Min(Forward, Way / DeltaTime);
			FHitResult Hit;
			// The target is free and the edge itself is in the way: no sweep.
			SafeMoveUpdatedComponent(Velocity * DeltaTime, UpdatedComponent->GetComponentQuat(), false, Hit);
			return;
		}
		// Blocked at the top: hold on.
	}

	// Bottom: stepping down onto the ground ends the climb.
	if (Climb < 0.f)
	{
		FFindFloorResult Floor;
		FindFloor(Loc, Floor, false);
		if (Floor.IsWalkableFloor() && Floor.FloorDist < 6.f)
		{
			CurrentLadder = nullptr;
			SetMovementMode(MOVE_Walking);
			StartNewPhysics(DeltaTime, Iterations);
			return;
		}
	}

	// Stay on the ladder line: centred, StandOff in front of the rails.
	const float PullX = FMath::Clamp((-Ladder->StandOff - Local.X) * 8.f, -200.f, 200.f);
	const float PullY = FMath::Clamp(-Local.Y * 8.f, -200.f, 200.f);
	const float TopLimit = Ladder->Height - 35.f;
	float UpSpeed = Climb * Ladder->ClimbSpeed;
	if (UpSpeed > 0.f && FeetLocalZ >= TopLimit)
	{
		UpSpeed = 0.f;
	}
	Velocity = FVector::UpVector * UpSpeed + Inward * PullX + Right * PullY;

	FHitResult Hit;
	SafeMoveUpdatedComponent(Velocity * DeltaTime, UpdatedComponent->GetComponentQuat(), true, Hit);
	if (Hit.IsValidBlockingHit())
	{
		SlideAlongSurface(Velocity * DeltaTime, 1.f - Hit.Time, Hit.Normal, Hit, true);
	}
}

void ULECharacterMovementComponent::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);
	bWantsToSprint = (Flags & FSavedMove_Character::FLAG_Custom_0) != 0;
	bWantsToSlide = (Flags & FSavedMove_Character::FLAG_Custom_1) != 0;
	bWantsToGrapple = (Flags & FSavedMove_Character::FLAG_Custom_2) != 0;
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

	// GA_Slide sets the slide request; the movement itself is simulated identically on client and server.
	if (bWantsToSlide && !IsSliding() && CanStartSlide())
	{
		EnterSlide();
	}
	TryEnterLadder();
	TryEnterGrapple();
	TryAirStep(DeltaSeconds);
	EndStrayFlying();
}

void ULECharacterMovementComponent::EndStrayFlying()
{
	if (!CharacterOwner || CharacterOwner->bClientUpdating || !GetWorld())
	{
		return;
	}
	if (bMontageTraversal && MovementMode != MOVE_Flying && CharacterOwner->GetLocalRole() == ROLE_AutonomousProxy)
	{
		SetMovementMode(MOVE_Flying); // corrected out of the running traversal: go on with it
	}
	if (MovementMode != MOVE_Flying || IsTraversing() || bCheatFlying)
	{
		StrayFlyingSince = -1.0;
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (StrayFlyingSince < 0.0)
	{
		StrayFlyingSince = Now;
	}
	else if (Now - StrayFlyingSince > 0.15)
	{
		StrayFlyingSince = -1.0;
		UE_LOG(LogLastExitGame, Log, TEXT("[%s] %s: flying without a traversal, falling"), CharacterOwner->HasAuthority() ? TEXT("Server") : TEXT("Client"), *GetNameSafe(CharacterOwner));
		SetMovementMode(MOVE_Falling);
	}
}

void ULECharacterMovementComponent::TryAirStep(float DeltaTime)
{
	// Part of the simulated move (client prediction, server and replays do the same).
	const float Speed = static_cast<float>(Velocity.Size2D());
	if (MovementMode != MOVE_Falling || AirStepHeight <= 0.f || !CharacterOwner || !UpdatedComponent || IsTraversing() || Speed < 250.f || Velocity.Z > 350.0)
	{
		return;
	}
	const UCapsuleComponent* Capsule = CharacterOwner->GetCapsuleComponent();
	const float Radius = Capsule->GetScaledCapsuleRadius(), HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const FVector Location = UpdatedComponent->GetComponentLocation();
	const FVector Direction = Velocity.GetSafeNormal2D();
	const ECollisionChannel Channel = UpdatedComponent->GetCollisionObjectType();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LEAirStep), false, CharacterOwner);
	FHitResult Wall;
	if (!GetWorld()->SweepSingleByChannel(Wall, Location, Location + Direction * (Speed * DeltaTime + 5.f), FQuat::Identity, Channel, FCollisionShape::MakeCapsule(Radius, HalfHeight), Params)
		|| Wall.bStartPenetrating || FVector::DotProduct(-Wall.ImpactNormal.GetSafeNormal2D(), Direction) < 0.35 || Cast<APawn>(Wall.GetActor()))
	{
		return;
	}
	const float Feet = static_cast<float>(Location.Z) - HalfHeight;
	const FVector Over = FVector(Wall.ImpactPoint) + Direction * 8.0;
	FHitResult Top;
	if (!GetWorld()->LineTraceSingleByChannel(Top, FVector(Over.X, Over.Y, Feet + AirStepHeight + 4.f), FVector(Over.X, Over.Y, Feet - 1.f), Channel, Params)
		|| Top.bStartPenetrating || Top.ImpactNormal.Z < GetWalkableFloorZ())
	{
		return;
	}
	const FVector Up(0.0, 0.0, Top.ImpactPoint.Z - Feet + 2.5);
	const FCollisionShape Body = FCollisionShape::MakeCapsule(Radius * 0.98f, HalfHeight);
	if (GetWorld()->OverlapBlockingTestByChannel(Location + Up, FQuat::Identity, Channel, Body, Params)
		|| GetWorld()->OverlapBlockingTestByChannel(Location + Up + Direction * (Radius * 0.8f), FQuat::Identity, Channel, Body, Params))
	{
		return;
	}
	FHitResult Unused;
	SafeMoveUpdatedComponent(Up, UpdatedComponent->GetComponentQuat(), true, Unused);
	Velocity.Z = FMath::Max(Velocity.Z, 0.0);
	bJustTeleported = true;
	if (CVarNetDebug.GetValueOnGameThread() > 0 && !CharacterOwner->bClientUpdating)
	{
		UE_LOG(LogLastExitGame, Display, TEXT("[%s] %s air step: %.0f cm onto %s at %.0f cm/s"), CharacterOwner->HasAuthority() ? TEXT("Server") : TEXT("Client"), *GetNameSafe(CharacterOwner), Up.Z, *GetNameSafe(Top.GetActor()), Speed);
	}
}

bool ULECharacterMovementComponent::CanStartSlide(float SpeedTolerance) const
{
	return MovementMode == MOVE_Walking && !IsTraversing() && SlideCooldownRemaining <= 0.f && !IsRecoveringFromLanding()
		&& Velocity.Size2D() >= SlideEnterMinSpeed * FMath::Clamp(SpeedTolerance, 0.f, 1.f);
}

void ULECharacterMovementComponent::OnMovementUpdated(float DeltaSeconds, const FVector& OldLocation, const FVector& OldVelocity)
{
	Super::OnMovementUpdated(DeltaSeconds, OldLocation, OldVelocity);

	SlideCooldownRemaining = FMath::Max(0.f, SlideCooldownRemaining - DeltaSeconds);
	GrappleCooldownRemaining = FMath::Max(0.f, GrappleCooldownRemaining - DeltaSeconds);
	LandingRecoveryRemaining = FMath::Max(0.f, LandingRecoveryRemaining - DeltaSeconds);
	CoyoteTimeRemaining = FMath::Max(0.f, CoyoteTimeRemaining - DeltaSeconds);
	// Only while the player keeps pushing on; braking on purpose forgets it at once.
	const float SpeedNow = static_cast<float>(Velocity.Size2D());
	RecentSpeed = Acceleration.IsNearlyZero() || IsTraversing() ? SpeedNow : FMath::Max(SpeedNow, RecentSpeed - 900.f * DeltaSeconds);

	if (IsTraversing() && !bMontageTraversal && !GetRootMotionSourceByID(TraversalRootMotionId).IsValid())
	{
		FinishTraversal();
	}

	// Montage traversal ends on the move where the montage reaches its exit time. Montage time advances with the
	// simulated moves on both the predicting client and the server, so both switch Flying -> Walking/Falling on
	// the same move (ending on a wall-clock timer would desynchronise the two simulations).
	// On the server, a remote client's traversal ends when that client's moves say so (see ServerMove_PerformMovement).
	const bool bRemoteOnServer = CharacterOwner && CharacterOwner->HasAuthority() && !CharacterOwner->IsLocallyControlled();
	if (bMontageTraversal && !bRemoteOnServer && CharacterOwner && CharacterOwner->GetMesh())
	{
		const UAnimInstance* Anim = CharacterOwner->GetMesh()->GetAnimInstance();
		const UAnimMontage* Montage = TraversalMontage.Get();
		const bool bPlaying = Anim && Montage && Anim->Montage_IsPlaying(Montage);
		if (!bPlaying || Anim->Montage_GetPosition(Montage) >= TraversalExitTime)
		{
			if (CVarNetDebug.GetValueOnGameThread() > 0 && !CharacterOwner->bClientUpdating && UpdatedComponent)
			{
				const FNetworkPredictionData_Client_Character* CD = CharacterOwner->GetLocalRole() == ROLE_AutonomousProxy ? GetPredictionData_Client_Character() : nullptr;
				UE_LOG(LogLastExitGame, Display, TEXT("[%s] %s traversal end @%.3f at %s vel %.0f (playing %d, pos %.2f, exit %.2f)"), CharacterOwner->HasAuthority() ? TEXT("Server") : TEXT("Client"),
					*GetNameSafe(CharacterOwner), CD ? CD->CurrentTimeStamp : -1.f, *UpdatedComponent->GetComponentLocation().ToCompactString(), Velocity.Size(),
					bPlaying ? 1 : 0, Montage && Anim ? Anim->Montage_GetPosition(Montage) : -1.f, TraversalExitTime);
			}
			EndMontageTraversal(bTraversalEndInFalling);
			if (!CharacterOwner->bClientUpdating)
			{
				OnTraversalFinished.Broadcast();
			}
		}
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
	ALEBreakableGlass::NotifyCharacterImpact(CharacterOwner, Hit, Velocity);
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
	// The slide is ground movement in a custom mode: crouching must lower the capsule onto the floor rather than
	// shrink it around its centre (which would leave it floating and lose the slide surface).
	bCrouchMaintainsBaseLocation = true;
	bWantsToCrouch = true;
	// Faster in, longer slide: the entry speed scales with the speed the slide starts from.
	const float EntrySpeed = FMath::Min(SlideMaxEntrySpeed, Velocity.Size2D() * SlideEntrySpeedScale + SlideEnterImpulse);
	// The boost comes in over the first moments (PhysSlide), so neither the view nor the body jerks.
	SlideBoostRemaining = FMath::Max(0.f, EntrySpeed - static_cast<float>(Velocity.Size2D()));
	SetMovementMode(MOVE_Custom, static_cast<uint8>(ELECustomMovementMode::Slide));
	if (CharacterOwner && !CharacterOwner->bClientUpdating)
	{
		OnSlideStateChanged.Broadcast(true);
	}
}

void ULECharacterMovementComponent::ExitSlide()
{
	SlideCooldownRemaining = SlideCooldown;
	SetMovementMode(MOVE_Walking);
	if (CharacterOwner && !CharacterOwner->bClientUpdating)
	{
		OnSlideStateChanged.Broadcast(false);
	}
}

bool ULECharacterMovementComponent::FindSlideSurface(FHitResult& OutHit) const
{
	if (!CharacterOwner || !UpdatedComponent)
	{
		return false;
	}
	// When the slide crouch shrinks the capsule around its centre (custom movement mode), the capsule bottom is left
	// up to (standing - crouched) half height above the floor until PhysSlide snaps it down: allow for that gap.
	const float HalfHeight = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float CrouchGap = FMath::Max(0.f, CharacterOwner->GetDefaultHalfHeight() - HalfHeight);
	const FVector Start = UpdatedComponent->GetComponentLocation();
	const FVector End = Start + FVector::DownVector * (HalfHeight + CrouchGap + 25.f);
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
	else if (IsOnLadder())
	{
		PhysLadder(DeltaTime, Iterations);
	}
	else if (IsGrappling())
	{
		PhysGrapple(DeltaTime, Iterations);
	}
}

// ------------------------------------------------------------------------------------------------
// Grapple hook
// ------------------------------------------------------------------------------------------------

bool ULECharacterMovementComponent::FindGrapplePoint(FVector& OutPoint) const
{
	if (!CharacterOwner || !UpdatedComponent || !GetWorld())
	{
		return false;
	}
	const FVector Start = UpdatedComponent->GetComponentLocation() + FVector(0.f, 0.f, CharacterOwner->BaseEyeHeight);
	const FVector Direction = CharacterOwner->GetControlRotation().Vector();
	FCollisionObjectQueryParams Solid;
	Solid.AddObjectTypesToQuery(ECC_WorldStatic);
	Solid.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LEGrapple), false, CharacterOwner);
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByObjectType(Hit, Start, Start + Direction * GrappleRange, Solid, Params) || Hit.Distance < GrappleMinRange
		|| Hit.ImpactPoint.Z < UpdatedComponent->GetComponentLocation().Z)
	{
		return false;
	}
	OutPoint = Hit.ImpactPoint;
	return true;
}

void ULECharacterMovementComponent::TryEnterGrapple()
{
	if (!bWantsToGrapple || !CharacterOwner)
	{
		return;
	}
	const bool bReplay = CharacterOwner->bClientUpdating;
	const bool bRemoteOnServer = CharacterOwner->HasAuthority() && !CharacterOwner->IsLocallyControlled();
	if (!bReplay)
	{
		bWantsToGrapple = false; // one press, one pull (the move being made has recorded it already)
	}
	const ALECharacter* Character = Cast<ALECharacter>(CharacterOwner);
	if (IsGrappling() || IsTraversing() || IsOnLadder() || GrappleCooldownRemaining > (bRemoteOnServer ? 0.3f : 0.f) || !Character || Character->IsIncapacitated())
	{
		return;
	}
	if (!bReplay && !FindGrapplePoint(GrapplePoint))
	{
		return;
	}
	GrappleTime = GrappleBlockedTime = 0.f;
	Velocity.Z = FMath::Max(Velocity.Z, 220.0); // off the ground
	SetMovementMode(MOVE_Custom, static_cast<uint8>(ELECustomMovementMode::Grapple));
}

void ULECharacterMovementComponent::EndGrapple(bool bAtHook)
{
	GrappleCooldownRemaining = GrappleCooldown;
	Velocity *= bAtHook ? 0.45 : 0.8;
	Velocity.Z = FMath::Max(Velocity.Z, static_cast<double>(bAtHook ? GrappleExitLift : JumpZVelocity * 0.5f));
	SetMovementMode(MOVE_Falling);
}

void ULECharacterMovementComponent::PhysGrapple(float DeltaTime, int32 Iterations)
{
	if (DeltaTime < MIN_TICK_TIME)
	{
		return;
	}
	const FVector OldLocation = UpdatedComponent->GetComponentLocation();
	const FVector To = GrapplePoint - OldLocation;
	const double Dist = To.Size();
	if (Dist < 130.0 || GrappleBlockedTime > 0.12f || GrappleTime > 0.5f + GrappleRange / FMath::Max(GrappleSpeed, 100.f))
	{
		EndGrapple(true);
		StartNewPhysics(DeltaTime, Iterations);
		return;
	}
	GrappleTime += DeltaTime;
	// The rope winds in; the stick bends the path a little (round a corner, past a branch).
	const FVector Want = To / Dist * GrappleSpeed + Acceleration.GetSafeNormal2D() * 260.0;
	Velocity += (Want - Velocity).GetClampedToMaxSize(GrappleAcceleration * DeltaTime);

	Iterations++;
	bJustTeleported = false;
	const FVector Delta = Velocity * DeltaTime;
	FHitResult Hit(1.f);
	SafeMoveUpdatedComponent(Delta, UpdatedComponent->GetComponentQuat(), true, Hit);
	if (Hit.Time < 1.f)
	{
		HandleImpact(Hit, DeltaTime, Delta);
		SlideAlongSurface(Delta, 1.f - Hit.Time, Hit.Normal, Hit, true);
	}
	if (!bJustTeleported)
	{
		const FVector Moved = (UpdatedComponent->GetComponentLocation() - OldLocation) / DeltaTime;
		GrappleBlockedTime = Hit.bBlockingHit && Moved.Size() < 300.0 ? GrappleBlockedTime + DeltaTime : 0.f;
		if (Hit.bBlockingHit)
		{
			Velocity = Moved;
		}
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
	const bool bHasSurface = FindSlideSurface(SurfaceHit);
	// Simulated proxies do not receive the slide input; they keep the replicated slide mode until it changes.
	const bool bSimulatedProxy = CharacterOwner && CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy;
	const bool bPushingOn = !bSimulatedProxy && FVector::DotProduct(Acceleration.GetSafeNormal2D(), Velocity.GetSafeNormal2D()) > 0.5;
	const float ExitSpeed = bPushingOn ? FMath::Max(SlideExitSpeed, SlideExitSpeedMoving) : SlideExitSpeed;
	if ((!bWantsToSlide && !bSimulatedProxy) || !bHasSurface || Velocity.SizeSquared2D() < FMath::Square(ExitSpeed))
	{
		if (CVarNetDebug.GetValueOnGameThread() > 0 && CharacterOwner && !CharacterOwner->bClientUpdating)
		{
			FHitResult Probe;
			const FVector P0 = UpdatedComponent->GetComponentLocation();
			const bool bProbe = GetWorld()->LineTraceSingleByChannel(Probe, P0, P0 - FVector(0.f, 0.f, 500.f), ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(LESlideProbe), false, CharacterOwner));
			UE_LOG(LogLastExitGame, Display, TEXT("[%s] %s slide exit: wants %d, surface %d, speed %.0f, z %.1f, half %.1f, crouched %d, floor %s at %.1f (%s, nz %.2f), channel %d"), CharacterOwner->HasAuthority() ? TEXT("Server") : TEXT("Client"),
				*GetNameSafe(CharacterOwner), bWantsToSlide ? 1 : 0, bHasSurface ? 1 : 0, Velocity.Size2D(), P0.Z, CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(),
				IsCrouching() ? 1 : 0, bProbe ? TEXT("hit") : TEXT("none"), bProbe ? Probe.ImpactPoint.Z : 0.f, *GetNameSafe(Probe.GetActor()), bProbe ? Probe.ImpactNormal.Z : 0.f, (int32)UpdatedComponent->GetCollisionObjectType());
		}
		ExitSlide();
		StartNewPhysics(DeltaTime, Iterations);
		return;
	}

	// Gravity pulls along the slope so downhill slides keep speed and uphill slides stop quickly.
	const FVector SlopeGravity = FVector::VectorPlaneProject(FVector::DownVector * SlideGravityForce, SurfaceHit.ImpactNormal);
	Velocity += SlopeGravity * DeltaTime;

	if (SlideBoostRemaining > 0.f)
	{
		const float Boost = FMath::Min(SlideBoostRemaining, SlideBoostAcceleration * DeltaTime);
		SlideBoostRemaining -= Boost;
		Velocity += Velocity.GetSafeNormal2D() * Boost;
	}

	// Steering turns the slide towards the input; it neither speeds it up nor brakes it.
	const FVector Along = Velocity.GetSafeNormal2D();
	const float Side = static_cast<float>(FVector::DotProduct(Acceleration.GetSafeNormal2D(), FVector::CrossProduct(FVector::UpVector, Along)));
	if (FMath::Abs(Side) > 0.08f)
	{
		Velocity = Velocity.RotateAngleAxis(Side * SlideSteerRate * DeltaTime, FVector::UpVector);
	}
	Acceleration = FVector::ZeroVector;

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
		if (CVarNetDebug.GetValueOnGameThread() > 0 && CharacterOwner && !CharacterOwner->bClientUpdating)
		{
			UE_LOG(LogLastExitGame, Display, TEXT("[%s] %s slide exit: lost surface after move"), CharacterOwner->HasAuthority() ? TEXT("Server") : TEXT("Client"), *GetNameSafe(CharacterOwner));
		}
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
	if (Data.IsVaultFamily())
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
	if (Data.IsVaultFamily())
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
	FLETraversalData Finished;
	Finished.Type = ActiveTraversalType;
	ActiveTraversalType = ELETraversalType::None;
	TraversalRootMotionId = 0;
	SetMovementMode(Finished.IsVaultFamily() ? MOVE_Falling : MOVE_Walking);
	if (CharacterOwner && !CharacterOwner->bClientUpdating)
	{
		OnTraversalFinished.Broadcast();
	}
}

// ------------------------------------------------------------------------------------------------
// Montage traversal (GAS + motion warping)
// ------------------------------------------------------------------------------------------------

void ULECharacterMovementComponent::SetPendingServerTraversal(float ClientTimeStamp, TFunction<void()>&& Start)
{
	PendingServerTraversalTimeStamp = ClientTimeStamp;
	PendingServerTraversalStart = MoveTemp(Start);
}

void ULECharacterMovementComponent::ClearPendingServerTraversal()
{
	PendingServerTraversalStart = nullptr;
	PendingServerTraversalTimeStamp = -1.f;
}

void ULECharacterMovementComponent::OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PreviousMovementMode, PreviousCustomMode);
	if (PreviousMovementMode == MOVE_Custom && PreviousCustomMode == static_cast<uint8>(ELECustomMovementMode::Grapple))
	{
		GrappleCooldownRemaining = FMath::Max(GrappleCooldownRemaining, GrappleCooldown); // also when a ledge was caught on the way
	}
	if (MovementMode == MOVE_Falling && PreviousMovementMode != MOVE_Falling)
	{
		// Quantised so the client's and the server's simulations agree on the air speed cap.
		TakeoffSpeed = FMath::RoundToFloat(Velocity.Size2D() / 10.f) * 10.f;
		// Ran (or slid) off an edge: a late jump press still counts. DoJump clears this for real jumps.
		CoyoteTimeRemaining = PreviousMovementMode == MOVE_Walking ? CoyoteTime : 0.f;
	}
}

void ULECharacterMovementComponent::BeginMontageTraversal(const FLETraversalData& Data, const UAnimMontage* Montage, float ExitTime, bool bEndInFalling, float ClientStartTimeStamp)
{
	if (!CharacterOwner || !UpdatedPrimitive)
	{
		return;
	}
	// In the air the body may already have touched the wall (speed gone): the speed it flew with counts.
	const float EntrySpeed = MovementMode == MOVE_Falling ? FMath::Max<float>(Velocity.Size2D(), TakeoffSpeed * 0.9f) : FMath::Max<float>(Velocity.Size2D(), RecentSpeed);
	TraversalEntrySpeed = FMath::RoundToFloat(EntrySpeed / 50.f) * 50.f;
	bTraversalLeap = Data.bDropBehind && Data.IsVaultFamily() && TraversalEntrySpeed >= TraversalLeapMinSpeed;
	if (IsSliding())
	{
		SlideCooldownRemaining = SlideCooldown;
	}
	bWantsToSlide = false;
	bWantsToCrouch = false;

	ActiveTraversalType = Data.Type;
	bMontageTraversal = true;
	TraversalMontage = Montage;
	TraversalExitTime = ExitTime;
	TraversalClientStartTimeStamp = ClientStartTimeStamp;
	bTraversalEndInFalling = bEndInFalling;
	TraversalEndLocation = Data.EndLocation;
	TraversalStartLocation = UpdatedComponent ? UpdatedComponent->GetComponentLocation() : FVector(Data.EndLocation);
	DeferredEndStartTime = -1.0;
	TraversalGraceStartTime = -1.0;

	if (AActor* Obstacle = Data.ObstacleActor.Get())
	{
		UpdatedPrimitive->IgnoreActorWhenMoving(Obstacle, true);
		TraversalObstacle = Obstacle;
	}

	SetMovementMode(MOVE_Flying);
	Velocity = FVector::ZeroVector; // root motion supplies the velocity from here on

	// The server simulates the same warped montage. Small differences between the two montage simulations (anim
	// tick, blend and warp timing) are resolved in the client's favour, within bounds (see
	// ServerExceedsAllowablePositionError), so the predicting client is not snapped back mid-traversal.
	if (CharacterOwner->HasAuthority() && !CharacterOwner->IsLocallyControlled())
	{
		bServerAcceptClientAuthoritativePosition = true;
	}

	if (!CharacterOwner->bClientUpdating)
	{
		OnTraversalStarted.Broadcast(Data.Type, Data.ObstacleHeight);
	}
}

void ULECharacterMovementComponent::EndMontageTraversal(bool bFall, bool bSettle)
{
	if (!bMontageTraversal)
	{
		return;
	}
	bMontageTraversal = false;
	DeferredEndStartTime = -1.0;
	bEndTraversalAfterMove = false;
	const bool bWasVaultFamily = ActiveTraversalType == ELETraversalType::Vault || ActiveTraversalType == ELETraversalType::LowVault || ActiveTraversalType == ELETraversalType::HighVault;
	ActiveTraversalType = ELETraversalType::None;

	// Root motion of the rest of the montage (exit pose, blend-out) is not applied: from here on both the client and
	// the server run normal movement from the same deterministic exit velocity (set below).
	if (const UAnimMontage* Montage = TraversalMontage.Get(); Montage && CharacterOwner && CharacterOwner->GetMesh())
	{
		if (UAnimInstance* Anim = CharacterOwner->GetMesh()->GetAnimInstance())
		{
			// Every instance, not only the active one: a clip that is already blending out still moves the capsule at its
			// own (slow) pace and would eat the exit speed.
			for (FAnimMontageInstance* Instance : Anim->MontageInstances)
			{
				if (Instance && Instance->Montage == Montage)
				{
					Instance->PushDisableRootMotion();
				}
			}
		}
	}
	TraversalMontage.Reset();
	const bool bRemoteOnServer = CharacterOwner && CharacterOwner->HasAuthority() && !CharacterOwner->IsLocallyControlled();
	if (bSettle && bRemoteOnServer && GetWorld())
	{
		TraversalSettleEndTime = GetWorld()->GetTimeSeconds() + TraversalSettleTime;
		bServerAcceptClientAuthoritativePosition = true;
	}
	else
	{
		TraversalSettleEndTime = -1.0;
		bServerAcceptClientAuthoritativePosition = false;
	}

	if (AActor* Obstacle = TraversalObstacle.Get(); Obstacle && UpdatedPrimitive)
	{
		UpdatedPrimitive->IgnoreActorWhenMoving(Obstacle, false);
	}
	TraversalObstacle.Reset();

	if (MovementMode == MOVE_Flying)
	{
		SetMovementMode(bFall ? MOVE_Falling : MOVE_Walking);
		if (CharacterOwner)
		{
			const FVector Forward = FVector(CharacterOwner->GetActorForwardVector().X, CharacterOwner->GetActorForwardVector().Y, 0.f).GetSafeNormal();
			// Momentum: a sprint vault leaves at (nearly) sprint speed, a mantle keeps part of the run-up.
			const float Exit = bWasVaultFamily
				? FMath::Clamp(TraversalEntrySpeed * TraversalKeepSpeedVault, TraversalExitSpeedVault, SprintSpeed)
				: FMath::Clamp(TraversalEntrySpeed * TraversalKeepSpeedClimb, TraversalExitSpeedClimb, SprintSpeed);
			const bool bLeap = bTraversalLeap && bFall;
			const float Speed = bLeap ? FMath::Min(FMath::Max(Exit, TraversalEntrySpeed) * TraversalLeapSpeedScale, SprintSpeed * TraversalLeapSpeedScale) : Exit;
			Velocity = Forward * Speed + FVector(0.f, 0.f, bLeap ? JumpZVelocity : 0.f);
			TakeoffSpeed = Speed;
		}
	}
}

void ULECharacterMovementComponent::MoveAutonomous(float ClientTimeStamp, float DeltaTime, uint8 CompressedFlags, const FVector& NewAccel)
{
	Super::MoveAutonomous(ClientTimeStamp, DeltaTime, CompressedFlags, NewAccel);

	// The client switched out of its traversal at the end of this move (after simulating it as a traversal), so the
	// server does the same here: after the move, before the move's client-error check.
	if (bEndTraversalAfterMove)
	{
		bEndTraversalAfterMove = false;
		EndMontageTraversal(bEndTraversalAfterMoveFall, true);
		OnTraversalFinished.Broadcast();
	}
}

void ULECharacterMovementComponent::DeferServerTraversalEnd()
{
	if (bMontageTraversal && DeferredEndStartTime < 0.0)
	{
		DeferredEndStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		TraversalMontage.Reset();
	}
}

bool ULECharacterMovementComponent::IsClientTraversalPositionPlausible(const FVector& ClientWorldLocation) const
{
	const FVector Closest = FMath::ClosestPointOnSegment(ClientWorldLocation, TraversalStartLocation, TraversalEndLocation);
	return FVector::Dist(Closest, ClientWorldLocation) <= TraversalPathTolerance;
}

bool ULECharacterMovementComponent::IsInTraversalGrace(uint8 ClientMovementMode)
{
	TEnumAsByte<EMovementMode> ClientMode;
	uint8 ClientCustomMode = 0;
	TEnumAsByte<EMovementMode> ClientGroundMode;
	UnpackNetworkMovementMode(ClientMovementMode, ClientMode, ClientCustomMode, ClientGroundMode);

	// The client already predicts a traversal (Flying) but the server's ability has not started yet.
	if (ClientMode == MOVE_Flying && !IsTraversing() && MovementMode != MOVE_Flying)
	{
		const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		if (TraversalGraceStartTime < 0.0)
		{
			TraversalGraceStartTime = Now;
		}
		return Now - TraversalGraceStartTime <= TraversalPredictionGraceTime;
	}
	if (ClientMode != MOVE_Flying)
	{
		TraversalGraceStartTime = -1.0;
	}
	return false;
}

bool ULECharacterMovementComponent::ServerExceedsAllowablePositionError(float ClientTimeStamp, float DeltaTime, const FVector& Accel, const FVector& ClientWorldLocation, const FVector& RelativeClientLocation, FMovementBaseInterfaceData* ClientMovementBaseInterfaceData, FName ClientBaseBoneName, uint8 ClientMovementMode)
{
	if (IsInTraversalGrace(ClientMovementMode))
	{
		return false;
	}
	if (bMontageTraversal)
	{
		// Bounded trust during a traversal: close to the server's simulation and on the traversal path, or corrected.
		// The server's own copy of the montage is not tick-aligned with the client's moves, so the server does not
		// compare against it: the client is trusted while it stays on the traversal path the server validated.
		const FVector ServerLocation = UpdatedComponent ? UpdatedComponent->GetComponentLocation() : ClientWorldLocation;
		const bool bAccept = IsClientTraversalPositionPlausible(ClientWorldLocation);
		if (!bAccept && CVarNetDebug.GetValueOnGameThread() > 0)
		{
			UE_LOG(LogLastExitGame, Display, TEXT("[Server] %s traversal: client position rejected (%.1f cm from server)"), *GetNameSafe(CharacterOwner), FVector::Dist(ServerLocation, ClientWorldLocation));
		}
		return !bAccept;
	}
	if (TraversalSettleEndTime >= 0.0 && UpdatedComponent && FVector::Dist(UpdatedComponent->GetComponentLocation(), ClientWorldLocation) <= TraversalSettleTolerance)
	{
		return false;
	}
	return Super::ServerExceedsAllowablePositionError(ClientTimeStamp, DeltaTime, Accel, ClientWorldLocation, RelativeClientLocation, ClientMovementBaseInterfaceData, ClientBaseBoneName, ClientMovementMode);
}

void ULECharacterMovementComponent::OnClientCorrectionReceived(FNetworkPredictionData_Client_Character& ClientData, float TimeStamp, FVector NewLocation, FVector NewVelocity, FMovementBaseInterfaceData* NewMovementBaseInterfaceData, FName NewBaseBoneName, bool bHasBase, bool bBaseRelativePosition, uint8 ServerMovementMode, FVector ServerGravityDirection)
{
	++ClientCorrectionCount;
	if (CVarNetDebug.GetValueOnGameThread() > 0 && UpdatedComponent)
	{
		// The real error is against the client's own position at the corrected move, not its current (newer) one.
		float MoveError = -1.f;
		float VelError = -1.f;
		if (ClientData.LastAckedMove.IsValid() && ClientData.LastAckedMove->TimeStamp == TimeStamp)
		{
			MoveError = FVector::Dist(ClientData.LastAckedMove->SavedLocation, NewLocation);
			VelError = FVector::Dist(ClientData.LastAckedMove->SavedVelocity, NewVelocity);
		}
		TEnumAsByte<EMovementMode> ServerMode;
		uint8 ServerCustom = 0;
		TEnumAsByte<EMovementMode> ServerGround;
		UnpackNetworkMovementMode(ServerMovementMode, ServerMode, ServerCustom, ServerGround);
		UE_LOG(LogLastExitGame, Display, TEXT("[Client] %s correction #%d @%.3f: move error %.1f cm (vel %.0f), drift since %.1f cm, server mode %d, traversal %s, sliding %d"), *GetNameSafe(CharacterOwner),
			ClientCorrectionCount, TimeStamp, MoveError, VelError, FVector::Dist(UpdatedComponent->GetComponentLocation(), NewLocation), (int32)ServerMode.GetValue(),
			*UEnum::GetValueAsString(ActiveTraversalType), IsSliding() ? 1 : 0);
	}
	Super::OnClientCorrectionReceived(ClientData, TimeStamp, NewLocation, NewVelocity, NewMovementBaseInterfaceData, NewBaseBoneName, bHasBase, bBaseRelativePosition, ServerMovementMode, ServerGravityDirection);
}

void ULECharacterMovementComponent::ServerMove_PerformMovement(const FCharacterNetworkMoveData& MoveData)
{
	// A client timestamp reset (every few minutes) makes stamps jump back; never leave a pending start hanging.
	const bool bStampReset = PendingServerTraversalStart && MoveData.TimeStamp + 10.f < PendingServerTraversalTimeStamp;

	// 1) Start the server's copy of a predicted traversal on the first move the client made with it running.
	TEnumAsByte<EMovementMode> ReportedMode;
	{
		uint8 ReportedCustom = 0;
		TEnumAsByte<EMovementMode> ReportedGround;
		UnpackNetworkMovementMode(MoveData.MovementMode, ReportedMode, ReportedCustom, ReportedGround);
	}
	if (PendingServerTraversalStart && (MoveData.TimeStamp > PendingServerTraversalTimeStamp || ReportedMode == MOVE_Flying || bStampReset))
	{
		TFunction<void()> Start = MoveTemp(PendingServerTraversalStart);
		ClearPendingServerTraversal();
		Start();
		if (CVarNetDebug.GetValueOnGameThread() > 0 && UpdatedComponent)
		{
			UE_LOG(LogLastExitGame, Display, TEXT("[Server] %s traversal start on move @%.3f at %s (client %s)"), *GetNameSafe(CharacterOwner), MoveData.TimeStamp,
				*UpdatedComponent->GetComponentLocation().ToCompactString(), *FVector(MoveData.Location).ToCompactString());
		}
	}

	// 2) End it after the first later move on which the client says it is no longer traversing (it reached the
	//    montage exit point during that move; see MoveAutonomous). Ending early gains a client nothing: the server
	//    simulates every following move normally and corrects any position error.
	if (TraversalSettleEndTime >= 0.0 && GetWorld() && GetWorld()->GetTimeSeconds() > TraversalSettleEndTime)
	{
		TraversalSettleEndTime = -1.0;
		bServerAcceptClientAuthoritativePosition = false;
	}
	bEndTraversalAfterMove = false;
	if (bMontageTraversal && DeferredEndStartTime >= 0.0 && GetWorld() && GetWorld()->GetTimeSeconds() - DeferredEndStartTime > MaxDeferredEndTime)
	{
		EndMontageTraversal(bTraversalEndInFalling, true);
	}
	if (bMontageTraversal && (TraversalClientStartTimeStamp < 0.f || MoveData.TimeStamp > TraversalClientStartTimeStamp + 0.02f))
	{
		TEnumAsByte<EMovementMode> ClientMode;
		uint8 ClientCustomMode = 0;
		TEnumAsByte<EMovementMode> ClientGroundMode;
		UnpackNetworkMovementMode(MoveData.MovementMode, ClientMode, ClientCustomMode, ClientGroundMode);
		if (ClientMode != MOVE_Flying)
		{
			if (CVarNetDebug.GetValueOnGameThread() > 0 && UpdatedComponent)
			{
				UE_LOG(LogLastExitGame, Display, TEXT("[Server] %s traversal end on move @%.3f at %s vel %.0f (client %s, mode %d)"), *GetNameSafe(CharacterOwner), MoveData.TimeStamp,
					*UpdatedComponent->GetComponentLocation().ToCompactString(), Velocity.Size(), *FVector(MoveData.Location).ToCompactString(), (int32)ClientMode.GetValue());
			}
			bEndTraversalAfterMove = true;
			bEndTraversalAfterMoveFall = ClientMode == MOVE_Falling;
		}
	}
	Super::ServerMove_PerformMovement(MoveData);
	bEndTraversalAfterMove = false;
}
