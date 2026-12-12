#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Perception/AIPerceptionTypes.h"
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
 * landings, vaults, slides report noise). A small state machine ticks five times a second:
 *   Idle -> Wander (random reachable point)       ... no stimulus
 *   any  -> Investigate (walk to the noise)        ... heard something, nothing seen
 *   any  -> Chase (move to the player, chase speed) ... sees a living player (alerts nearby zombies)
 *   Chase -> Attack (melee when in reach)
 *   Chase -> Search (last known spot, then look around) ... lost sight for LoseSightTime
 * Navigation uses the nav mesh only: zombies cannot vault, mantle or climb, so parkour is the players' escape.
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

	/** Called by the zombie when it takes damage: turn on the attacker. */
	void NotifyDamaged(AActor* Attacker);

	/** Another zombie spotted Target nearby: join the chase (no scream, no further alerts). */
	void NotifyAlerted(AActor* NewTarget, const FVector& Location);

	UPROPERTY(EditAnywhere, Category = "LastExit|Zombie AI")
	float SightRadius = 2600.f;

	UPROPERTY(EditAnywhere, Category = "LastExit|Zombie AI")
	float LoseSightRadius = 3200.f;

	UPROPERTY(EditAnywhere, Category = "LastExit|Zombie AI")
	float SightHalfAngle = 60.f;

	UPROPERTY(EditAnywhere, Category = "LastExit|Zombie AI")
	float HearingRange = 4000.f;

	/** Seconds without seeing the target before the chase turns into a search. */
	UPROPERTY(EditAnywhere, Category = "LastExit|Zombie AI")
	float LoseSightTime = 4.f;

	UPROPERTY(EditAnywhere, Category = "LastExit|Zombie AI")
	float SearchDuration = 8.f;

	UPROPERTY(EditAnywhere, Category = "LastExit|Zombie AI")
	float WanderRadius = 1500.f;

	/** Zombies within this distance of one that spots a player join the chase. */
	UPROPERTY(EditAnywhere, Category = "LastExit|Zombie AI")
	float AlertRadius = 1500.f;

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual ETeamAttitude::Type GetTeamAttitudeTowards(const AActor& Other) const override;

	UFUNCTION()
	void HandlePerception(AActor* Actor, FAIStimulus Stimulus);

	void Think();
	void SetState(ELEZombieState NewState);
	bool IsValidTarget(const AActor* Actor) const;
	bool CanSeeTarget() const;
	void StartChase(AActor* NewTarget, bool bAlertOthers);
	void MoveToRandomPoint(const FVector& Center, float Radius);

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
};
