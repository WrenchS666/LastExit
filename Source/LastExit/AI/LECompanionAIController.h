#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Core/LETypes.h"
#include "LECompanionAIController.generated.h"

class ALECharacter;

/**
 * Server-side brain of an AI teammate (an ALECharacter with the same GASP animation, body and parkour as a player).
 *
 * Default behaviour: FOLLOW the leader - keeps a spot ~2.5 m behind and to the side of them, runs, and sprints when it
 * falls behind or the leader sprints. Orders (keys 1-5 on the leader's machine, server RPC on ALECharacter):
 *   1 MOVE HERE  go to the point the leader looks at, wait there MoveHereWaitTime, come back
 *   2 HOLD       stay where it is for HoldTime (or until the next order), then follow again
 *   3 REGROUP    sprint straight back to the leader
 *   4 DISTRACT   run to the looked-at point, make noise there (zombies hear it), then sprint back
 *   5 REVIVE     sprint to the leader when they are down (else the nearest downed teammate) and get them up
 * Every order ends by itself and the teammate returns to following. Blocked by a low obstacle it tries the same
 * vault / mantle a player would (ULEParkourComponent::TryTraversal). It never teleports.
 */
UCLASS()
class LASTEXIT_API ALECompanionAIController : public AAIController
{
	GENERATED_BODY()

public:
	ALECompanionAIController();

	void SetLeader(ALECharacter* InLeader);
	ALECharacter* GetLeader() const { return Leader.Get(); }

	/** Server: a new order (Target = the point the leader looked at, for MOVE HERE / DISTRACT). */
	void GiveOrder(ELECompanionOrder Order, const FVector& Target);

	UFUNCTION(BlueprintPure, Category = "LastExit|Companion")
	ELECompanionOrder GetOrder() const { return Order; }

	UPROPERTY(EditAnywhere, Category = "LastExit|Companion")
	float FollowDistance = 250.f;

	UPROPERTY(EditAnywhere, Category = "LastExit|Companion")
	float FollowSideOffset = 120.f;

	/** Farther than this from its follow spot the teammate sprints. */
	UPROPERTY(EditAnywhere, Category = "LastExit|Companion")
	float SprintDistance = 600.f;

	UPROPERTY(EditAnywhere, Category = "LastExit|Companion")
	float MoveHereWaitTime = 3.f;

	UPROPERTY(EditAnywhere, Category = "LastExit|Companion")
	float HoldTime = 20.f;

	/** Orders only reach this far (cm from the leader). */
	UPROPERTY(EditAnywhere, Category = "LastExit|Companion")
	float MaxOrderDistance = 6000.f;

	/** Distract: hearing range of the noise (cm), how many bursts, seconds between them. */
	UPROPERTY(EditAnywhere, Category = "LastExit|Companion")
	float DistractNoiseRange = 3000.f;

	UPROPERTY(EditAnywhere, Category = "LastExit|Companion")
	int32 DistractBursts = 3;

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;

private:
	void Think();
	void ThinkRevive(ALECharacter* Me, ALECharacter* Lead, double Now);
	ALECharacter* FindDowned(const ALECharacter* Me, ALECharacter* Lead) const;
	void ThinkFollow(ALECharacter* Me, ALECharacter* Lead, bool bHurry);
	bool MoveTowards(const FVector& Goal, float Acceptance, bool bSprint);
	void StopMoving();
	void CheckStuck(ALECharacter* Me, double Now);
	void SetOrder(ELECompanionOrder NewOrder);
	FVector ProjectToNav(const FVector& Point, bool& bOk) const;

	TWeakObjectPtr<ALECharacter> Leader;
	TWeakObjectPtr<ALECharacter> Patient;
	bool bWasDown = false;
	ELECompanionOrder Order = ELECompanionOrder::Follow;
	FVector OrderTarget = FVector::ZeroVector;
	double OrderTime = 0.0;
	double ArrivedTime = -1.0;
	int32 BurstsDone = 0;
	FVector LastGoal = FVector(FLT_MAX);
	FVector StuckCheckLocation = FVector::ZeroVector;
	double StuckCheckTime = 0.0;
	double LastTraversalTry = -10.0;
	FTimerHandle ThinkTimer;
};
