#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AI/LEZombieTypes.h"
#include "LEHordeDirector.generated.h"

class ALEZombieCharacter;
class ALEZombieSpawnZone;

/**
 * Server-only zombie population manager (Docs/AI_Design.md "Population and streaming"). Spawned by ALEGameMode when
 * the level has none. Three layers share one actor budget (MaxActive, x ExtractionPressure during an extraction):
 *
 *  1. Zones (ALEZombieSpawnZone, placed by Tools/forestcity/build_map.py): the map's resident population. Each zone has
 *     a head count; zones within ActivationDistance of a living player turn part of it into actors (a few per update,
 *     nearest zones first, never in a player's view or closer than MinSpawnDistance); zombies of zones every player
 *     has left go back into the head count when nobody sees them and they are not in combat.
 *  2. Ambient roamers (the previous director): up to AmbientMax wanderers around random players, so open ground
 *     between zones is not empty.
 *  3. Extraction horde: while an extraction runs, up to ExtractionHordeMax extra zombies converge on the zone.
 *  4. The horde (surges): calm -> warning -> surge -> calm. In a surge packs come out of the fog from all sides, straight
 *     at the players, bigger and faster every time; starting a generator calls the next one early. What is left of it
 *     loses interest when it ends and disappears once nobody looks. Players see phase and wave through ALEGameState.
 *
 * Every update it also sets each zombie's LOD from the distance to the nearest player (combat always counts as
 * near): think rate, sight on/off, movement tick rate and network update frequency follow it.
 */
UCLASS()
class LASTEXIT_API ALEHordeDirector : public AActor
{
	GENERATED_BODY()

public:
	ALEHordeDirector();

	// ---------- Budget ----------
	/** Upper limit of zombies that exist as actors at once (zones + ambient + horde); see BaseActive. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde")
	int32 MaxActive = 32;

	/** The budget grows with the living players (AI teammates count): BaseActive + ActivePerPlayer each, up to MaxActive. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde")
	int32 BaseActive = 6;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde")
	int32 ActivePerPlayer = 4;

	/** MaxActive is multiplied by this while an extraction is in progress (x 1.25). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde")
	float ExtractionPressure = 1.25f;

	/** Actors created per update at most (spawning is spread over frames). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde")
	int32 SpawnsPerUpdate = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde")
	float UpdateInterval = 0.5f;

	/** Share of fast runners (zones may override). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde", meta = (ClampMin = "0", ClampMax = "1"))
	float RunnerChance = 0.15f;

	/** Seconds after the match starts before the first zombie spawns. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde")
	float StartDelay = 3.f;

	// ---------- Zones ----------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Zones")
	bool bUseZones = true;

	/** Zones closer than this to a living player are populated. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Zones")
	float ActivationDistance = 7500.f;

	/** Zone zombies further than this from every player go back into their zone's head count (if unseen, not fighting). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Zones")
	float DeactivationDistance = 9500.f;

	/** No zombie is created closer than this to a living player. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Zones")
	float MinSpawnDistance = 3000.f;

	/** No zombie is created within this radius of a team spawn point (players must not start in a fight). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Zones")
	float TeamSpawnSafeRadius = 4500.f;

	/** Multiplies every zone's InitialPopulation (and MaxZombies). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Zones")
	float PopulationScale = 0.55f;

	/** Killed zombies come back this much later, and this share as often, as the zone says. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Zones")
	float RespawnDelayScale = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Zones")
	float RespawnCountScale = 0.5f;

	/** Per-area density on top of PopulationScale (missing areas = 1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Zones")
	TMap<ELEZoneArea, float> AreaDensity;

	// ---------- Ambient / extraction ----------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Ambient")
	int32 AmbientMax = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Ambient")
	float SpawnRadiusMin = 3500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Ambient")
	float SpawnRadiusMax = 6000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Ambient")
	int32 ExtractionHordeMax = 14;

	// ---------- Surges ----------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Surge")
	bool bSurges = true;

	/** Seconds of play before the first one, and the calm after a surge: CalmTime minus CalmStep per wave, not under CalmMin. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Surge")
	float FirstSurge = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Surge")
	FVector CalmTimeStepMin = FVector(75.f, 7.f, 40.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Surge")
	float SurgeWarning = 8.f;

	/** The same before a horde that brings gas: time to get onto a roof. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Surge")
	float GasWarning = 24.f;

	/** Health the gas costs per second in the street. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Surge")
	float GasDamage = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Surge")
	float SurgeDuration = 45.f;

	/** Zombies of a surge: base, per living player (AI teammates count), per wave; at most SurgeMax. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Surge")
	FVector SurgeSize = FVector(6.f, 3.f, 2.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Surge")
	int32 SurgeMax = 30;

	/** Zombies of all kinds at once, whatever happens (server and network budget). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|Surge")
	int32 HardMax = 44;

	/** Host's choice few / normal / many. */
	float SurgeScale = 1.f;

	/** Server: the next surge starts now (0 warning) or after its warning. */
	void CallSurge(bool bWarn, bool bGas = false);

	// ---------- LOD ----------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|LOD")
	float LODNearDistance = 2500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|LOD")
	float LODMidDistance = 5000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde|LOD")
	float LODFarDistance = 8000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Horde")
	TSubclassOf<ALEZombieCharacter> ZombieClass;

	void SetExtractionActive(bool bActive, const FVector& ZoneLocation);

	/** Server: spawns Count ambient zombies on the nav mesh between MinRadius and MaxRadius of Center. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "LastExit|Horde")
	int32 SpawnNear(const FVector& Center, int32 Count, float MinRadius, float MaxRadius, bool bIgnoreView);

	/** Server: spawns one zombie at Location (snapped to the nav mesh when possible). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "LastExit|Horde")
	ALEZombieCharacter* SpawnZombieAt(const FVector& Location, bool bRunner);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "LastExit|Horde")
	void KillAll();

	/** Removes every zombie without killing it (no corpses, zone head counts kept). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "LastExit|Horde")
	void DespawnAll();

	/** Load test: stops normal spawning, gathers the players and spawns Count zombies around them. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "LastExit|Horde")
	void RunScenario(int32 Count, bool bWithExtraction);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "LastExit|Horde")
	void EndScenario();

	/** Counters since the match started (spawns, rejections, despawns, LOD histogram, nav state). */
	UFUNCTION(BlueprintPure, Category = "LastExit|Horde")
	FString GetStats() const;

	UFUNCTION(BlueprintPure, Category = "LastExit|Horde")
	int32 GetAliveCount() const { return Tracked.Num(); }

	UFUNCTION(BlueprintPure, Category = "LastExit|Horde")
	bool IsNavReady() const { return bNavReady; }

protected:
	virtual void BeginPlay() override;

	struct FTracked
	{
		TWeakObjectPtr<ALEZombieCharacter> Zombie;
		TWeakObjectPtr<ALEZombieSpawnZone> Zone;
		bool bHorde = false;
	};

	struct FPlayerView
	{
		FVector Location;
		FVector EyeLocation;
		FVector EyeDirection;
		const AActor* Pawn = nullptr;
	};

	void Update();
	void InitZones();
	void UpdateLODAndDespawn(const TArray<FPlayerView>& Players);
	int32 SpawnFromZones(const TArray<FPlayerView>& Players, int32 Budget);
	int32 SpawnAmbient(const TArray<FPlayerView>& Players, int32 Budget);
	bool SpawnPackInZone(ALEZombieSpawnZone* Zone, const TArray<FPlayerView>& Players, int32& InOutBudget);
	bool IsSpawnPointAllowed(const FVector& Location, const TArray<FPlayerView>& Players, bool bIgnoreView);
	bool FindAmbientSpawnPoint(const FVector& Center, float MinRadius, float MaxRadius, bool bIgnoreView, const TArray<FPlayerView>& Players, FVector& OutLocation);
	bool FindPointNear(const FVector& Center, float Radius, FVector& OutLocation) const;
	bool IsVisibleToAnyPlayer(const FVector& Location, const TArray<FPlayerView>& Players) const;
	ALEZombieCharacter* SpawnZombie(const FVector& Location, bool bRunner);
	void GetPlayers(TArray<FPlayerView>& Out) const;
	int32 GetBudget() const;
	int32 CountTracked(bool bZoneZombies, bool bHorde) const;
	void UpdateSurge(const TArray<FPlayerView>& Players);
	void SetSurgePhase(uint8 Phase, float Seconds);
	void SpawnSurgePack(const TArray<FPlayerView>& Players);
	void EndSurge(const TArray<FPlayerView>& Players);
	void UpdateGas();
	double NextGas = -1.0;

	UFUNCTION()
	void HandleZombieDied(ALEZombieCharacter* Zombie);

	TArray<FTracked> Tracked;
	UPROPERTY(Transient)
	TArray<TObjectPtr<ALEZombieSpawnZone>> Zones;
	TArray<FVector> TeamSpawns;

	FRandomStream Rng;
	bool bExtraction = false;
	bool bScenario = false;
	bool bNavReady = false;
	bool bZonesInitialised = false;
	FVector ExtractionLocation = FVector::ZeroVector;
	double StartTime = 0.0;
	double NavRequestTime = 0.0;
	double NavReadyTime = -1.0;
	bool bWarnedNoNavMesh = false;
	FTimerHandle UpdateTimer;
	uint8 SurgePhase = 0; // 0 calm, 1 warning, 2 surge
	int32 SurgeWave = 0;
	int32 SurgeLeft = 0; // still to come out of the fog
	double SurgePhaseEnd = -1.0;
	double NextDrive = 0.0;
	int32 KnownPower = 0;

	// Counters
	int32 LivingPlayers = 1;
	int32 StatSpawnedZone = 0;
	int32 StatSpawnedAmbient = 0;
	int32 StatSpawnedHorde = 0;
	int32 StatNoPoint = 0;
	int32 StatRejectedView = 0;
	int32 StatRejectedClose = 0;
	int32 StatDespawned = 0;
	int32 StatKilled = 0;
	int32 LODCount[4] = { 0, 0, 0, 0 };
};
