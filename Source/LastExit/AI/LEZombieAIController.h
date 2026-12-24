#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "AI/LEZombieTypes.h"
#include "Perception/AIPerceptionTypes.h"
#include "Navigation/CrowdFollowingComponent.h"
#include "LEZombieAIController.generated.h"

class UAIPerceptionComponent;
class UAISenseConfig_Hearing;
class UAISenseConfig_Sight;
class ALEZombieCharacter;

UENUM(BlueprintType)
enum class ELEZombieState : uint8
{
	Idle,
	Wander,
	Investigate,
	Chase,
	Attack,
	Search
};

/**
 * Server-only zombie brain (Docs/AI_Design.md). Senses: sight (cone) and hearing (players' sprint footsteps,
 * landings, vaults, slides report noise). A small state machine, event driven by perception and ticked by a timer
 * whose rate follows the zombie's LOD (5 Hz near players / in combat ... 0.7 Hz far away):
 *   Idle -> Wander (behaviour-specific, see ELEZombieBehavior)   ... no stimulus
 *   any  -> Investigate (walk to the noise)        ... heard something, nothing seen
 *   any  -> Chase (move to the player, chase speed) ... sees a living player (alerts nearby zombies)
 *   Chase -> Attack (melee when in reach)
 *   Chase -> Search (last known spot, then look around) ... lost sight for LoseSightTime
 *   Search -> Idle -> back to the behaviour (idlers and guards walk back to their post)
 * Navigation uses the nav mesh only: zombies cannot vault, mantle or climb, so parkour is the players' escape; a
 * zombie below an unreachable player waits looking up, then gives up after UnreachableGiveUpTime.
 * Crowd: Detour crowd following (separation, steering around each other); at most le.Zombies.MaxAttackers zombies
 * engage one player, the rest hold a ring around them (ULEZombieSubsystem attack slots).
 * Path requests are only made when the previous one finished, failed or its goal really changed.
 */
UCLASS()
class LASTEXIT_API ALEZombieAIController : public AAIController
{
	GENERATED_BODY()

public:
	ALEZombieAIController(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie AI")
	ELEZombieState GetState() const { return State; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie AI")
	AActor* GetTarget() const { return Target.Get(); }

	/** Seconds between two Think() calls at the current LOD. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie AI")
	float GetThinkInterval() const { return ThinkInterval; }

	/** Called by the zombie when it takes damage: turn on the attacker. */
	void NotifyDamaged(AActor* Attacker);

	/** Another zombie spotted Target nearby: join the chase (no scream, no further alerts). */
	void NotifyAlerted(AActor* NewTarget, const FVector& Location);

	/** Heavy hit: path following pauses for Duration, then resumes where it was (state unchanged). */
	void NotifyStaggered(float Duration);

	/** Shot down: drops its target (no alarm for the others) and is dazed when it gets up. */
	void NotifyStunned(float Duration);

	/** Director: behaviour and home were set on the pawn (after possession). */
	void ApplyBehavior(uint8 InFeedingVariant);

	/** Director: think rate and sight on/off for the zombie's LOD. */
	void ApplyLOD(ELEZombieLOD LOD);

	/** True while this zombie holds one of its target's melee slots. */
	bool HasAttackSlot() const { return bHasSlot; }

	/** True while chasing / attacking / searching (the director never despawns these). */
	bool IsInCombat() const { return State == ELEZombieState::Chase || State == ELEZombieState::Attack || State == ELEZombieState::Search; }

	UPROPERTY(EditAnywhere, Category = "LastExit|Zombie AI")
	float SightRadius = 1800.f; // le.Fog 35: about half as far as the players see the light of the signs

	UPROPERTY(EditAnywhere, Category = "LastExit|Zombie AI")
	float LoseSightRadius = 2500.f;

	UPROPERTY(EditAnywhere, Category = "LastExit|Zombie AI")
	float SightHalfAngle = 60.f;

	UPROPERTY(EditAnywhere, Category = "LastExit|Zombie AI")
	float HearingRange = 4000.f;

	/** Seconds without seeing the target before the chase turns into a search. */
	UPROPERTY(EditAnywhere, Category = "LastExit|Zombie AI")
	float LoseSightTime = 3.f;

	UPROPERTY(EditAnywhere, Category = "LastExit|Zombie AI")
	float SearchDuration = 8.f;

	UPROPERTY(EditAnywhere, Category = "LastExit|Zombie AI")
	float WanderRadius = 1500.f;

	/** Zombies within this distance of one that spots a player join the chase. */
	UPROPERTY(EditAnywhere, Category = "LastExit|Zombie AI")
	float AlertRadius = 800.f;

	/** A gunshot / explosion closer than this makes the zombie chase the shooter instead of investigating the spot. */
	UPROPERTY(EditAnywhere, Category = "LastExit|Zombie AI")
	float CloseShotRadius = 1000.f;

	/** Seconds a zombie waits below a player it cannot reach (roof, container) before it gives up and searches. */
	UPROPERTY(EditAnywhere, Category = "LastExit|Zombie AI")
	float UnreachableGiveUpTime = 5.f;

	/** After giving up on a player it cannot reach, the zombie ignores that player for this long unless they come down close by. */
	UPROPERTY(EditAnywhere, Category = "LastExit|Zombie AI")
	float UnreachableIgnoreTime = 20.f;

	/** A zombie that got up after a stun only goes on at a player closer than this; otherwise it has lost them. */
	UPROPERTY(EditAnywhere, Category = "LastExit|Zombie AI")
	float DazedSightRange = 700.f;

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual ETeamAttitude::Type GetTeamAttitudeTowards(const AActor& Other) const override;

	UFUNCTION()
	void HandlePerception(AActor* Actor, FAIStimulus Stimulus);

	void Think();
	void ThinkIdle(ALEZombieCharacter* Me, double Now);
	void SetState(ELEZombieState NewState);
	bool IsValidTarget(const AActor* Actor) const;
	bool CanSeeTarget() const;
	/** False when the player already has le.Zombies.MaxChasers zombies after them (and this one is not right next to them) or is being ignored. */
	bool MayChase(const AActor* Player) const;
	void StartChase(AActor* NewTarget, bool bAlertOthers);
	void MoveToRandomPoint(const FVector& Center, float Radius);
	void RestartThinkTimer();
	void EndStagger();
	void CheckStuck(ALEZombieCharacter* Me, double Now);
	void ThinkChase(ALEZombieCharacter* Me, AActor* Victim, double Now);
	void CheckPlayerCollisions(ALEZombieCharacter* Me);
	bool IsTargetUnreachable(const AActor* Victim) const;
	void ReleaseSlot();
	void ApplyCrowdState();

	/** De-duplicated path requests. */
	void RequestMoveToActor(AActor* Goal);
	void RequestMoveToLocation(const FVector& Goal, float Acceptance);

	UPROPERTY(VisibleAnywhere, Category = "LastExit|Zombie AI")
	TObjectPtr<UAIPerceptionComponent> Perception;

	UPROPERTY()
	TObjectPtr<UAISenseConfig_Sight> SightConfig;

	UPROPERTY()
	TObjectPtr<UAISenseConfig_Hearing> HearingConfig;

	TWeakObjectPtr<ALEZombieCharacter> Zombie;
	TWeakObjectPtr<AActor> Target;
	ELEZombieState State = ELEZombieState::Idle;
	FVector LastKnownLocation = FVector::ZeroVector;
	FVector NoiseLocation = FVector::ZeroVector;
	double StateStartTime = 0.0;
	double LastSeenTime = -100.0;
	double NextWanderTime = 0.0;
	bool bHasScreamed = false;
	FTimerHandle ThinkTimer;
	FTimerHandle StaggerTimer;
	float ThinkInterval = 0.2f;
	ELEZombieLOD CurrentLOD = ELEZombieLOD::Near;
	uint8 FeedingVariant = 0;
	bool bHasSlot = false;
	TWeakObjectPtr<AActor> SlotTarget;
	double UnreachableSince = -1.0;
	TWeakObjectPtr<AActor> IgnoredPlayer;
	double IgnoreUntil = -1.0;
	double DazedUntil = -1.0;
	FName LastNoiseTag;
	ECrowdSimulationState AppliedCrowdState = ECrowdSimulationState::Enabled;

	// Path request de-duplication
	TWeakObjectPtr<AActor> MoveGoalActor;
	FVector MoveGoalLocation = FVector(FLT_MAX);
	double LastMoveRequestTime = -100.0;

	// Stuck detection
	FVector StuckCheckLocation = FVector::ZeroVector;
	double StuckCheckTime = 0.0;
};
