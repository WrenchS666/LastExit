// LAST EXIT - zombie population zone (placed in the map by Tools/forestcity/build_map.py, or by hand).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AI/LEZombieTypes.h"
#include "LEZombieSpawnZone.generated.h"

class UBoxComponent;
class ALEZombieCharacter;

/**
 * A box in the playable map that owns part of the zombie population (Docs/AI_Design.md "Population").
 *
 * The zone keeps a virtual head count: InitialPopulation zombies "live" in it from the start of the match, but they
 * only exist as actors while a player is within the director's activation distance. When every player has left,
 * unseen zombies that are not in combat go back into the head count (so a cleared building stays cleared and a full
 * one stays full). Killed zombies come back after RespawnDelay, at most MaxRespawns times, and only where no player
 * can see the spawn point.
 *
 * Spawn points are random points inside the box, projected onto the nav mesh, kept inside the box's height range (so
 * an interior zone never spawns on the roof or in the street below) and checked with a capsule overlap so nothing
 * spawns inside walls, cars or props. Server only: clients only see the zombies.
 */
UCLASS(hidecategories = (Rendering, Physics, HLOD, Input, Cooking, Replication, LOD))
class LASTEXIT_API ALEZombieSpawnZone : public AActor
{
	GENERATED_BODY()

public:
	ALEZombieSpawnZone();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Zone")
	TObjectPtr<UBoxComponent> Bounds;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone")
	ELEZoneArea Area = ELEZoneArea::Street;

	/** Zombies living here when the match starts (before the director's per-area density is applied). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (ClampMin = "0"))
	int32 InitialPopulation = 4;

	/** Most zombies of this zone that may exist as actors at once. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone", meta = (ClampMin = "0"))
	int32 MaxZombies = 6;

	/** Share of fast runners; negative = the director's RunnerChance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone")
	float RunnerChance = -1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone")
	FLEZombieBehaviorMix Behaviors;

	/** Seconds after a kill before the zone may refill that place (still never in sight of a player). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone|Respawn")
	float RespawnDelay = 90.f;

	/** How many killed zombies the zone replaces over a match (-1 = unlimited, 0 = never). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone|Respawn")
	int32 MaxRespawns = 2;

	/** How far a zombie of this zone wanders from its spawn point (0 = derived from the box size). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone")
	float LeashRadius = 0.f;

	/** Group zombies are spawned in packs of GroupSizeMin..GroupSizeMax around one leader. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone")
	int32 GroupSizeMin = 3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zone")
	int32 GroupSizeMax = 5;

	// ---------- Runtime (server) ----------

	/** Applies the director's density for this area; called once at BeginPlay of the director. */
	void InitPopulation(float Density, int32 Seed);

	/** Zombies of this zone that are not actors right now (alive in the "virtual" population). */
	int32 GetVirtualCount() const { return Virtual; }
	int32 GetActiveCount() const { return Active.Num(); }
	int32 GetTotalAlive() const { return Virtual + Active.Num(); }
	int32 GetKilled() const { return Killed; }
	int32 GetEffectiveMax() const { return EffectiveMax; }
	int32 GetPopulationAtStart() const { return PopulationAtStart; }
	float GetLeashRadius() const;

	/** Distance from Location to the box (0 inside). */
	float DistanceTo(const FVector& Location) const;
	bool ContainsPoint(const FVector& Location, float Slack = 0.f) const;

	/** Finds a spawn point (see class comment). Players: living player locations (minimum distance / view checks are done by the caller). */
	bool FindSpawnPoint(FRandomStream& Rng, FVector& OutLocation, int32 Attempts = 8) const;

	void AddActive(ALEZombieCharacter* Zombie);
	/** Zombie despawned alive (back into the head count). */
	void ReturnToPool(ALEZombieCharacter* Zombie);
	/** Zombie died: schedules a respawn if any are left. */
	void NotifyKilled(ALEZombieCharacter* Zombie, double Now);
	/** Moves due respawns into the head count. */
	void UpdateRespawns(double Now);
	/** Takes one zombie out of the head count to turn it into an actor. */
	bool TakeFromPool();
	/** Undo of TakeFromPool when no valid spawn point was found. */
	void PutBack() { ++Virtual; }

	const TArray<TWeakObjectPtr<ALEZombieCharacter>>& GetActive() const { return Active; }

	UFUNCTION(BlueprintPure, Category = "Zone")
	FString Describe() const;

	/** Last time a player was within the activation distance (server time). */
	double LastNearTime = -1000.0;

protected:
	virtual void BeginPlay() override;

	int32 Virtual = 0;
	int32 EffectiveMax = 0;
	int32 PopulationAtStart = 0;
	int32 Killed = 0;
	int32 RespawnsUsed = 0;
	TArray<double> PendingRespawns;
	TArray<TWeakObjectPtr<ALEZombieCharacter>> Active;
};
