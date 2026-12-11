// LAST EXIT - network-predicted movement: sprint, slide, hard-landing recovery and traversal (vault/mantle/climb).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Core/LETypes.h"
#include "LECharacterMovementComponent.generated.h"

class ALECharacter;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLEOnTraversalEvent, ELETraversalType, Type, float, ObstacleHeight);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLEOnHardLanding, float, ImpactSpeed);

/**
 * Character movement for LAST EXIT.
 *
 * Sprint and the slide request travel inside the saved-move compressed flags, so they are client-predicted and
 * re-simulated on the server like the built-in crouch/jump. Slide is a custom movement mode (PhysSlide).
 * Vault/mantle/climb use a custom root-motion source (FLERootMotionSource_Traversal, a waypoint path), which the
 * character movement component predicts, replicates and reconciles like the engine's own sources. No teleporting: the capsule is swept along the path.
 */
UCLASS()
class LASTEXIT_API ULECharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

	friend class FLESavedMove;

public:
	ULECharacterMovementComponent();

	// ---------- Sprint ----------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Sprint", meta = (ClampMin = "0"))
	float SprintSpeed = 720.f;

	/** Sprint only applies when moving roughly forward (dot of input vs facing). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Sprint", meta = (ClampMin = "-1", ClampMax = "1"))
	float SprintForwardDotThreshold = 0.5f;

	// ---------- Slide ----------
	/** Minimum horizontal speed needed to start a slide (crouch pressed while moving this fast). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Slide")
	float SlideEnterMinSpeed = 550.f;

	/** The slide ends when horizontal speed drops below this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Slide")
	float SlideExitSpeed = 250.f;

	/** Speed added in the movement direction when a slide starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Slide")
	float SlideEnterImpulse = 250.f;

	/** Extra gravity along slopes while sliding (accelerates downhill slides). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Slide")
	float SlideGravityForce = 4000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Slide")
	float SlideFriction = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Slide")
	float SlideBrakingDeceleration = 400.f;

	/** Seconds before another slide may start. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Slide")
	float SlideCooldown = 0.6f;

	// ---------- Landing ----------
	/** Downward speed (cm/s) above which a landing counts as hard and slows the player. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Landing")
	float HardLandingSpeed = 900.f;

	/** Movement speed multiplier during hard-landing recovery. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Landing", meta = (ClampMin = "0", ClampMax = "1"))
	float HardLandingSpeedMultiplier = 0.35f;

	/** Recovery seconds at HardLandingSpeed; scales up with impact speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Landing")
	float HardLandingRecoveryTime = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Landing")
	float MaxHardLandingRecoveryTime = 1.5f;

	// ---------- Events ----------
	UPROPERTY(BlueprintAssignable, Category = "LastExit|Movement")
	FLEOnTraversalEvent OnTraversalStarted;

	UPROPERTY(BlueprintAssignable, Category = "LastExit|Movement")
	FLEOnHardLanding OnHardLanding;

	// ---------- Queries / input ----------
	UFUNCTION(BlueprintCallable, Category = "LastExit|Movement")
	void SetSprintInput(bool bInWantsToSprint) { bWantsToSprint = bInWantsToSprint; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Movement")
	bool WantsToSprint() const { return bWantsToSprint; }

	/** True when sprint input is held and the sprint speed is actually being applied. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Movement")
	bool IsSprinting() const;

	UFUNCTION(BlueprintPure, Category = "LastExit|Movement")
	bool IsSliding() const { return IsCustomMovementMode(ELECustomMovementMode::Slide); }

	UFUNCTION(BlueprintPure, Category = "LastExit|Movement")
	bool IsTraversing() const { return ActiveTraversalType != ELETraversalType::None; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Movement")
	ELETraversalType GetActiveTraversalType() const { return ActiveTraversalType; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Movement")
	bool IsRecoveringFromLanding() const { return LandingRecoveryRemaining > 0.f; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Movement")
	float GetLastLandingImpactSpeed() const { return LastLandingImpactSpeed; }

	bool IsCustomMovementMode(ELECustomMovementMode Mode) const;

	/** Starts a traversal along the path in Data using a root-motion source. Call on owning client and server. */
	bool StartTraversal(const FLETraversalData& Data, float Duration, float RiseFraction);

	// ---------- UCharacterMovementComponent ----------
	virtual float GetMaxSpeed() const override;
	virtual float GetMaxBrakingDeceleration() const override;
	virtual bool IsMovingOnGround() const override;
	virtual bool CanCrouchInCurrentState() const override;
	virtual bool CanAttemptJump() const override;
	virtual void UpdateCharacterStateBeforeMovement(float DeltaSeconds) override;
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;
	virtual class FNetworkPredictionData_Client* GetPredictionData_Client() const override;

protected:
	virtual void PhysCustom(float DeltaTime, int32 Iterations) override;
	virtual void ProcessLanded(const FHitResult& Hit, float RemainingTime, int32 Iterations) override;
	virtual void HandleImpact(const FHitResult& Hit, float TimeSlice = 0.f, const FVector& MoveDelta = FVector::ZeroVector) override;
	virtual void OnMovementUpdated(float DeltaSeconds, const FVector& OldLocation, const FVector& OldVelocity) override;

private:
	void EnterSlide();
	void ExitSlide();
	void PhysSlide(float DeltaTime, int32 Iterations);
	bool FindSlideSurface(FHitResult& OutHit) const;
	void FinishTraversal();

	/** Input state carried in saved moves (FLAG_Custom_0). */
	bool bWantsToSprint = false;

	float SlideCooldownRemaining = 0.f;
	float LandingRecoveryRemaining = 0.f;
	float LastLandingImpactSpeed = 0.f;

	ELETraversalType ActiveTraversalType = ELETraversalType::None;
	uint16 TraversalRootMotionId = 0;
	FVector TraversalEndLocation = FVector::ZeroVector;
};
