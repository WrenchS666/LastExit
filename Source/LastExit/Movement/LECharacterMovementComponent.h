// LAST EXIT - network-predicted movement: sprint, slide, hard-landing recovery and traversal (vault/mantle/climb).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Core/LETypes.h"
#include "LECharacterMovementComponent.generated.h"

class ALECharacter;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLEOnTraversalEvent, ELETraversalType, Type, float, ObstacleHeight);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLEOnHardLanding, float, ImpactSpeed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLEOnSlideStateChanged, bool, bIsSliding);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLEOnTraversalFinished);

/**
 * Character movement for LAST EXIT.
 *
 * Gameplay decisions (when to sprint, slide, vault...) are made by ALECharacter (input) and ULEParkourComponent
 * (traversal: GASP chooser + montage); this component only moves the capsule, predicted and replicated.
 * This component only provides the network-predicted movement primitives those abilities drive:
 *  - Sprint and slide requests travel inside the saved-move compressed flags (FLAG_Custom_0 / FLAG_Custom_1), so they
 *    are client-predicted and re-simulated on the server like the built-in crouch/jump. Slide is a custom mode (PhysSlide).
 *  - Montage traversal (BeginMontageTraversal): Flying mode + animation root motion warped by UMotionWarpingComponent.
 *    While a predicted traversal is pending on the server, a short grace window avoids correcting the client.
 *  - Legacy traversal (StartTraversal): a custom root-motion source path, used when no montage is available.
 */
UCLASS()
class LASTEXIT_API ULECharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

	friend class FLESavedMove;

public:
	ULECharacterMovementComponent();

	// ---------- Speeds (close to THE FINALS' Light build; the GASP databases, authored for 500/350/300, still cover them) ----------
	/** Run speed moving forward (MaxWalkSpeed is set to this). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Speed", meta = (ClampMin = "0"))
	float RunSpeedForward = 550.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Speed", meta = (ClampMin = "0"))
	float RunSpeedStrafe = 440.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Speed", meta = (ClampMin = "0"))
	float RunSpeedBackward = 380.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Speed", meta = (ClampMin = "0"))
	float CrouchSpeedForward = 225.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Speed", meta = (ClampMin = "0"))
	float CrouchSpeedStrafe = 200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Speed", meta = (ClampMin = "0"))
	float CrouchSpeedBackward = 180.f;

	/** Max speed while the player is downed (0 HP). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Speed", meta = (ClampMin = "0"))
	float DownedSpeed = 70.f;

	// ---------- Sprint ----------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Sprint", meta = (ClampMin = "0"))
	float SprintSpeed = 700.f;

	/** Sprint only applies when moving roughly forward (dot of input vs facing). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Sprint", meta = (ClampMin = "-1", ClampMax = "1"))
	float SprintForwardDotThreshold = 0.5f;

	// ---------- Slide ----------
	/** Minimum horizontal speed needed to start a slide (crouch pressed while moving this fast). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Slide")
	float SlideEnterMinSpeed = 580.f; // above the run speed: slides start from a sprint

	/** The slide ends when horizontal speed drops below this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Slide")
	float SlideExitSpeed = 250.f;

	/** Speed added in the movement direction when a slide starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Slide")
	float SlideEnterImpulse = 80.f;

	/** Extra gravity along slopes while sliding (accelerates downhill slides). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Slide")
	float SlideGravityForce = 4000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Slide")
	float SlideFriction = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Slide")
	float SlideBrakingDeceleration = 400.f;

	/** The entry boost is fed in at this rate (cm/s2): a push, not a jump in speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Slide")
	float SlideBoostAcceleration = 1500.f;

	/** While the player keeps pushing forward the slide hands over to the run at this speed instead of dying out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Slide")
	float SlideExitSpeedMoving = 430.f;

	/** How fast the slide turns towards the input (degrees/s, no speed lost). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Slide")
	float SlideSteerRate = 60.f;

	/**
	 * Flying into an edge that is at most this far above the feet: the body is lifted onto it and keeps its speed, instead
	 * of stopping dead on the last few centimetres of a roof.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Air")
	float AirStepHeight = 45.f;

	/**
	 * Entry speed = current speed x SlideEntrySpeedScale + SlideEnterImpulse (capped at SlideMaxEntrySpeed). With constant
	 * braking the slide then lasts (entry - exit) / braking: about 1.5 s / 8.5 m from a sprint, 1.1 s / 5.5 m from 550.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Slide")
	float SlideEntrySpeedScale = 1.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Slide")
	float SlideMaxEntrySpeed = 1050.f;

	/** Seconds before another slide may start. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Slide")
	float SlideCooldown = 0.6f;

	// ---------- Grapple hook ----------
	/** Longest and shortest rope (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Grapple")
	float GrappleRange = 2800.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Grapple")
	float GrappleMinRange = 400.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Grapple")
	float GrappleSpeed = 1600.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Grapple")
	float GrappleAcceleration = 5200.f;

	/** Seconds between the end of a pull and the next one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Grapple")
	float GrappleCooldown = 6.f;

	/** Upward speed when the hook is reached: enough to get over the edge above it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Grapple")
	float GrappleExitLift = 560.f;

	/** What the hook would catch when fired now (solid level geometry along the view; not a point below the feet). */
	bool FindGrapplePoint(FVector& OutPoint) const;
	void SetGrappleInput(bool bInWantsToGrapple) { bWantsToGrapple = bInWantsToGrapple; }
	const FVector& GetGrapplePoint() const { return GrapplePoint; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Movement")
	bool IsGrappling() const { return IsCustomMovementMode(ELECustomMovementMode::Grapple); }

	UFUNCTION(BlueprintPure, Category = "LastExit|Movement")
	float GetGrappleCooldownRemaining() const { return GrappleCooldownRemaining; }

	// ---------- Landing ----------
	/** Downward speed (cm/s) above which a landing counts as hard and slows the player. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Landing")
	float HardLandingSpeed = 1550.f; // same drop height as 1200 under the old gravity

	/** Movement speed multiplier during hard-landing recovery. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Landing", meta = (ClampMin = "0", ClampMax = "1"))
	float HardLandingSpeedMultiplier = 0.6f;

	/** Recovery seconds at HardLandingSpeed; scales up with impact speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Landing")
	float HardLandingRecoveryTime = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Landing")
	float MaxHardLandingRecoveryTime = 0.8f;

	// ---------- Events ----------
	UPROPERTY(BlueprintAssignable, Category = "LastExit|Movement")
	FLEOnTraversalEvent OnTraversalStarted;

	UPROPERTY(BlueprintAssignable, Category = "LastExit|Movement")
	FLEOnHardLanding OnHardLanding;

	/** Fires when the slide movement mode starts or ends (not during client replays). */
	UPROPERTY(BlueprintAssignable, Category = "LastExit|Movement")
	FLEOnSlideStateChanged OnSlideStateChanged;

	/** Fires when a legacy (root-motion-source) traversal finishes. */
	UPROPERTY(BlueprintAssignable, Category = "LastExit|Movement")
	FLEOnTraversalFinished OnTraversalFinished;

	/** Seconds the server tolerates a client that reports a predicted traversal (Flying) before the server's ability starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Network")
	float TraversalPredictionGraceTime = 0.6f;

	/** Longest time a deferred server traversal end waits for the client's moves. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Traversal|Network")
	float MaxDeferredEndTime = 0.75f;

	/**
	 * Server: for this long after a remote client's traversal ends, small differences (velocity left over from root
	 * motion, the switch happening part-way through a move) are settled in the client's favour instead of corrected.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Traversal|Network")
	float TraversalSettleTime = 0.3f;

	/** Largest per-move difference accepted during the settle window. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Traversal|Network")
	float TraversalSettleTolerance = 35.f;

	/**
	 * Forward speed a traversal hands back to normal movement (vault family / mantle and climb). Both the client and
	 * the server set exactly this value when the traversal ends, so the two simulations continue from the same state.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Traversal")
	float TraversalExitSpeedVault = 350.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Traversal")
	float TraversalExitSpeedClimb = 150.f;

	/** Share of the speed a vault / mantle-climb is entered with that the player keeps when it ends (momentum). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Traversal")
	float TraversalKeepSpeedVault = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Traversal")
	float TraversalKeepSpeedClimb = 0.9f;

	/**
	 * A vault with a drop behind it (roof parapet) entered at least this fast ends in a leap: upward speed of a normal
	 * jump and up to SprintSpeed x TraversalLeapSpeedScale forward. Slower than this it just steps over the edge.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Traversal")
	float TraversalLeapMinSpeed = 300.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Traversal")
	float TraversalLeapSpeedScale = 1.1f;

	/** In the air the speed cap is the horizontal speed at take-off (a sprint jump stays a sprint), at least the run. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Air")
	bool bKeepTakeoffSpeedInAir = true;

	/** A jump is still allowed this long after running off an edge. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Air")
	float CoyoteTime = 0.12f;

	bool HasCoyoteTime() const { return MovementMode == MOVE_Falling && CoyoteTimeRemaining > 0.f; }

	/**
	 * Server, during a remote client's montage traversal: the client's position is accepted (no correction) while it
	 * stays within this distance of the straight path from the traversal start to its end point.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Traversal|Network")
	float TraversalPathTolerance = 200.f;

	// ---------- Queries / input ----------
	UFUNCTION(BlueprintCallable, Category = "LastExit|Movement")
	void SetSprintInput(bool bInWantsToSprint) { bWantsToSprint = bInWantsToSprint; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Movement")
	bool WantsToSprint() const { return bWantsToSprint; }

	/** Slide request (set by GA_Slide on the owning client; replicated through saved moves). */
	UFUNCTION(BlueprintCallable, Category = "LastExit|Movement")
	void SetSlideInput(bool bInWantsToSlide) { bWantsToSlide = bInWantsToSlide; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Movement")
	bool WantsToSlide() const { return bWantsToSlide; }

	/** True when a slide could start now. SpeedTolerance (0..1) relaxes the speed check (server validation). */
	bool CanStartSlide(float SpeedTolerance = 1.f) const;

	UFUNCTION(BlueprintPure, Category = "LastExit|Movement")
	float GetLandingRecoveryRemaining() const { return LandingRecoveryRemaining; }

	/** True when sprint input is held and the sprint speed is actually being applied. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Movement")
	bool IsSprinting() const;

	UFUNCTION(BlueprintPure, Category = "LastExit|Movement")
	bool IsSliding() const { return IsCustomMovementMode(ELECustomMovementMode::Slide); }

	UFUNCTION(BlueprintPure, Category = "LastExit|Movement")
	bool IsOnLadder() const { return IsCustomMovementMode(ELECustomMovementMode::Ladder); }

	/** Horizontal speed of a jump off a ladder (away from it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Movement|Ladder")
	float LadderJumpOffSpeed = 300.f;

	/** Speed (cm/s) of the step from the top of a ladder onto the roof. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Movement|Ladder")
	float LadderTopSpeed = 260.f;

	UFUNCTION(BlueprintPure, Category = "LastExit|Movement")
	bool IsTraversing() const { return ActiveTraversalType != ELETraversalType::None; }
	bool IsMontageTraversing() const { return bMontageTraversal; }

	/**
	 * Server, remote clients: the traversal ended (usually the client's predicted end arriving) before
	 * the client's moves left the traversal. Keep trusting the client along the traversal path until its moves report
	 * the end, or MaxDeferredEndTime passes.
	 */
	void DeferServerTraversalEnd();

	UFUNCTION(BlueprintPure, Category = "LastExit|Movement")
	ELETraversalType GetActiveTraversalType() const { return ActiveTraversalType; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Movement")
	bool IsRecoveringFromLanding() const { return LandingRecoveryRemaining > 0.f; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Movement")
	float GetLastLandingImpactSpeed() const { return LastLandingImpactSpeed; }

	bool IsCustomMovementMode(ELECustomMovementMode Mode) const;

	/** Legacy: starts a traversal along the path in Data using a root-motion source. Call on owning client and server. */
	bool StartTraversal(const FLETraversalData& Data, float Duration, float RiseFraction);

	/**
	 * Montage traversal: switches to Flying so animation root motion (warped by motion warping) moves the capsule,
	 * ignores collision with the obstacle being crossed, and on the server stops correcting the owning client until it ends.
	 */
	void BeginMontageTraversal(const FLETraversalData& Data, const class UAnimMontage* Montage, float ExitTime, bool bEndInFalling, float ClientStartTimeStamp = -1.f);

	/**
	 * Server, remote clients only: run Start when the server simulates the first of the client's moves made after
	 * ClientTimeStamp (the move on which the client started its predicted traversal). The ability activation RPC and
	 * the movement RPCs travel separately; this lines the server's traversal up with the client's move stream.
	 */
	void SetPendingServerTraversal(float ClientTimeStamp, TFunction<void()>&& Start);
	void ClearPendingServerTraversal();

	/** Ends a montage traversal. bFall = leave in Falling (vaults) instead of Walking. */
	void EndMontageTraversal(bool bFall, bool bSettle = false);

	bool IsMontageTraversal() const { return bMontageTraversal; }

	/** Server corrections received by this (owning) client since spawn. Test/diagnostic counter. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Network")
	int32 GetClientCorrectionCount() const { return ClientCorrectionCount; }

	// ---------- UCharacterMovementComponent ----------
	virtual float GetMaxSpeed() const override;
	virtual float GetMaxBrakingDeceleration() const override;
	virtual bool IsMovingOnGround() const override;
	virtual bool CanCrouchInCurrentState() const override;
	virtual bool CanAttemptJump() const override;
	virtual bool DoJump(bool bReplayingMoves, float DeltaTime) override;
	virtual void UpdateCharacterStateBeforeMovement(float DeltaSeconds) override;
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;
	virtual class FNetworkPredictionData_Client* GetPredictionData_Client() const override;

protected:
	virtual void PhysCustom(float DeltaTime, int32 Iterations) override;
	virtual void ProcessLanded(const FHitResult& Hit, float RemainingTime, int32 Iterations) override;
	virtual void HandleImpact(const FHitResult& Hit, float TimeSlice = 0.f, const FVector& MoveDelta = FVector::ZeroVector) override;
	virtual void OnMovementUpdated(float DeltaSeconds, const FVector& OldLocation, const FVector& OldVelocity) override;
	using Super::ServerExceedsAllowablePositionError;
	using Super::OnClientCorrectionReceived;
	virtual void ServerMove_PerformMovement(const FCharacterNetworkMoveData& MoveData) override;
	virtual void MoveAutonomous(float ClientTimeStamp, float DeltaTime, uint8 CompressedFlags, const FVector& NewAccel) override;
	virtual void OnClientCorrectionReceived(class FNetworkPredictionData_Client_Character& ClientData, float TimeStamp, FVector NewLocation, FVector NewVelocity, FMovementBaseInterfaceData* NewMovementBaseInterfaceData, FName NewBaseBoneName, bool bHasBase, bool bBaseRelativePosition, uint8 ServerMovementMode, FVector ServerGravityDirection) override;
	virtual bool ServerExceedsAllowablePositionError(float ClientTimeStamp, float DeltaTime, const FVector& Accel, const FVector& ClientWorldLocation, const FVector& RelativeClientLocation, FMovementBaseInterfaceData* ClientMovementBaseInterfaceData, FName ClientBaseBoneName, uint8 ClientMovementMode) override;

private:
	void EnterSlide();
	void ExitSlide();
	void PhysSlide(float DeltaTime, int32 Iterations);

	void TryAirStep(float DeltaTime);

	void TryEnterGrapple();
	void PhysGrapple(float DeltaTime, int32 Iterations);
	/** Lets go of the rope. bAtHook: hop up onto whatever is above the hook. */
	void EndGrapple(bool bAtHook);

	/** Flying belongs to traversals only: a correction that arrives after one has ended must not leave the player flying. */
	void EndStrayFlying();
	double StrayFlyingSince = -1.0;
	void TryEnterLadder();
	void PhysLadder(float DeltaTime, int32 Iterations);
	TWeakObjectPtr<class ALELadder> CurrentLadder;
	bool FindSlideSurface(FHitResult& OutHit) const;
	void FinishTraversal();
	bool IsInTraversalGrace(uint8 ClientMovementMode);
	virtual void OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode) override;

	/** Input state carried in saved moves (FLAG_Custom_0). */
	bool bWantsToSprint = false;

	/** Input state carried in saved moves (FLAG_Custom_1). */
	bool bWantsToSlide = false;

	/** One pull requested (FLAG_Custom_2). Client and server find the same point from the view the move was made with. */
	bool bWantsToGrapple = false;
	FVector GrapplePoint = FVector::ZeroVector;
	float GrappleCooldownRemaining = 0.f;
	float GrappleTime = 0.f;
	float GrappleBlockedTime = 0.f;

	bool bMontageTraversal = false;
	bool bTraversalEndInFalling = false;
	float TraversalClientStartTimeStamp = -1.f;
	float PendingServerTraversalTimeStamp = -1.f;
	TFunction<void()> PendingServerTraversalStart;
	float TraversalExitTime = 0.f;
	TWeakObjectPtr<const class UAnimMontage> TraversalMontage;
	int32 ClientCorrectionCount = 0;
	TWeakObjectPtr<AActor> TraversalObstacle;
	double TraversalGraceStartTime = -1.0;

	float SlideCooldownRemaining = 0.f;
	float SlideBoostRemaining = 0.f;   // part of the entry boost still to come (cm/s)
	float LandingRecoveryRemaining = 0.f;
	float LastLandingImpactSpeed = 0.f;
	bool bTraversalLeap = false;       // the running traversal ends in a leap (drop behind it)
	float CoyoteTimeRemaining = 0.f;
	float RecentSpeed = 0.f;           // fades within a quarter of a second: the run-up survives touching the obstacle
	float TakeoffSpeed = 0.f;          // horizontal speed when the character left the ground (air speed cap)
	float TraversalEntrySpeed = 0.f;   // horizontal speed when the traversal started (exit momentum)

	ELETraversalType ActiveTraversalType = ELETraversalType::None;
	uint16 TraversalRootMotionId = 0;
	FVector TraversalEndLocation = FVector::ZeroVector;
	FVector TraversalStartLocation = FVector::ZeroVector;
	double DeferredEndStartTime = -1.0;
	double TraversalSettleEndTime = -1.0;
	bool bEndTraversalAfterMove = false;
	bool bEndTraversalAfterMoveFall = false;
	bool IsClientTraversalPositionPlausible(const FVector& ClientWorldLocation) const;
};
