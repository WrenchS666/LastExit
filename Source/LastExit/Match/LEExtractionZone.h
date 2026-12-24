// LAST EXIT - helicopter extraction zone.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LEExtractionZone.generated.h"

class UBoxComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class ELEHelicopterState : uint8
{
	Away,
	Arriving,
	Landed,
	Departed
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLEOnExtractionEvent, uint8, TeamId, ELEHelicopterState, HelicopterState);

/**
 * Rules (server):
 *  1. Phase must be ExtractionAvailable.
 *  2. A team calls the helicopter by having enough members inside the zone (see bRequireAllLivingTeammates /
 *     MinMembersRequired). Phase -> ExtractionInProgress, arrival countdown starts.
 *  3. If that team drops below the requirement for longer than AbortGraceTime, extraction is aborted.
 *  4. When the helicopter lands and the team still qualifies (and, if bContestBlocksExtraction, no living
 *     enemy is inside), the team is extracted and wins.
 * OnExtractionStateChanged is the hook for zombie pressure (AI director binds to it in the zombie phase).
 */
UCLASS()
class LASTEXIT_API ALEExtractionZone : public AActor
{
	GENERATED_BODY()

public:
	ALEExtractionZone();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Extraction", meta = (ClampMin = "1"))
	float HelicopterArrivalTime = 45.f;

	/** If true, every non-eliminated member of the team must be inside. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Extraction")
	bool bRequireAllLivingTeammates = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Extraction", meta = (ClampMin = "1"))
	int32 MinMembersRequired = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Extraction")
	bool bContestBlocksExtraction = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Extraction", meta = (ClampMin = "0"))
	float AbortGraceTime = 5.f;

	/** Height the helicopter descends from. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Extraction")
	float HelicopterStartHeight = 6000.f;

	UPROPERTY(BlueprintAssignable, Category = "LastExit|Extraction")
	FLEOnExtractionEvent OnExtractionStateChanged;

	UFUNCTION(BlueprintPure, Category = "LastExit|Extraction")
	ELEHelicopterState GetHelicopterState() const { return HelicopterState; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Extraction")
	uint8 GetCallingTeam() const { return CallingTeam; }

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> Zone;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Helipad;

	/** Rescue helicopter (Tools/forestcity/machines.py), its origin between the skids. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Helicopter;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> MainRotor;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> TailRotor;

	UFUNCTION()
	void OnRep_HelicopterState();

	UPROPERTY(ReplicatedUsing = OnRep_HelicopterState)
	ELEHelicopterState HelicopterState = ELEHelicopterState::Away;

	UPROPERTY(Replicated)
	uint8 CallingTeam = 255;

	/** Server time the helicopter touches down. */
	UPROPERTY(Replicated)
	float ArrivalServerTime = -1.f;

private:
	void EvaluateServer();
	bool TeamQualifies(uint8 TeamId, bool& bOutEnemyInside) const;
	void SetHelicopterState(ELEHelicopterState NewState);

	FTimerHandle EvaluateTimer;
	float OutOfZoneTime = 0.f;
	FVector HelicopterLandedRelative = FVector::ZeroVector;
};
