#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LEHordeDirector.generated.h"

class ALEZombieCharacter;

/**
 * Server-only zombie population manager (Docs/AI_Design.md "Horde director"). Keeps MaxAlive zombies around the
 * living players: spawns them on the nav mesh between SpawnRadiusMin and SpawnRadiusMax from a random player and out of
 * every player's view, and removes zombies that drift beyond DespawnDistance from all players. Extraction raises the
 * pressure (more zombies, spawning around the extraction zone). Spawned by ALEGameMode when the level has no director.
 */
UCLASS()
class LASTEXIT_API ALEHordeDirector : public AActor
{
	GENERATED_BODY()

public:
	ALEHordeDirector();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde")
	int32 MaxAlive = 16;

	/** MaxAlive is multiplied by this while an extraction is in progress. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde")
	float ExtractionPressure = 1.75f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde")
	float SpawnInterval = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde")
	float SpawnRadiusMin = 2200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde")
	float SpawnRadiusMax = 4500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde")
	float DespawnDistance = 8000.f;

	/** Share of spawned zombies that are fast runners. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde", meta = (ClampMin = "0", ClampMax = "1"))
	float RunnerChance = 0.25f;

	/** Seconds after the match starts before the first zombie spawns. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde")
	float StartDelay = 5.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde")
	TSubclassOf<ALEZombieCharacter> ZombieClass;

	void SetExtractionActive(bool bActive, const FVector& ZoneLocation);

	/** Server: spawns Count zombies on the nav mesh between MinRadius and MaxRadius of Center. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "LastExit|Horde")
	int32 SpawnNear(const FVector& Center, int32 Count, float MinRadius, float MaxRadius, bool bIgnoreView);

	/** Server: spawns one zombie at Location (snapped to the nav mesh when possible). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "LastExit|Horde")
	ALEZombieCharacter* SpawnZombieAt(const FVector& Location, bool bRunner);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "LastExit|Horde")
	void KillAll();

	int32 GetAliveCount() const { return Alive.Num(); }

protected:
	virtual void BeginPlay() override;

	void Update();
	bool FindSpawnPoint(const FVector& Center, float MinRadius, float MaxRadius, bool bIgnoreView, FVector& OutLocation) const;
	bool IsVisibleToAnyPlayer(const FVector& Location) const;
	ALEZombieCharacter* SpawnZombie(const FVector& Location);
	void GetLivingPlayerLocations(TArray<FVector>& OutLocations) const;

	UFUNCTION()
	void HandleZombieDied(ALEZombieCharacter* Zombie);

	UPROPERTY(Transient)
	TArray<TObjectPtr<ALEZombieCharacter>> Alive;

	bool bExtraction = false;
	FVector ExtractionLocation = FVector::ZeroVector;
	double StartTime = 0.0;
	bool bWarnedNoNavMesh = false;
	FTimerHandle UpdateTimer;
};
