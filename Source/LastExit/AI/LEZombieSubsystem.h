// LAST EXIT - per-world zombie registry, client-side visual LOD and performance sampling.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Engine/TimerHandle.h"
#include "Subsystems/WorldSubsystem.h"
#include "LEZombieSubsystem.generated.h"

class ALEZombieCharacter;

/** Running cost counters (game thread seconds) shared by the zombie code of one process. */
struct FLEZombieCost
{
	double ThinkSeconds = 0.0;
	int32 Thinks = 0;
	double DirectorSeconds = 0.0;
	int32 DirectorUpdates = 0;
	int32 PathRequests = 0;
	int32 PathRequestsSkipped = 0;
	int32 Unstucks = 0;

	static FLEZombieCost& Get();
	void Reset() { *this = FLEZombieCost(); }
};

/** Scoped timer adding to one of the FLEZombieCost counters. */
struct FLEZombieCostScope
{
	explicit FLEZombieCostScope(double& InTarget) : Target(InTarget), Start(FPlatformTime::Seconds()) {}
	~FLEZombieCostScope() { Target += FPlatformTime::Seconds() - Start; }
	double& Target;
	double Start;
};

/**
 * One per game world (server and every client):
 *  - registry of the zombies in the world (alerts and the director use it instead of iterating actors);
 *  - client visual LOD: every 0.25 s a slice of the zombies gets its shadow casting and animation budget set from
 *    the distance to the local camera (the server decides AI and network LOD, see ALEHordeDirector);
 *  - performance sampling (frame times, AI cost, network bytes, memory) for le.Zombies.PerfLog and the test tools.
 */
UCLASS()
class LASTEXIT_API ULEZombieSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static ULEZombieSubsystem* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	void Register(ALEZombieCharacter* Zombie);
	void Unregister(ALEZombieCharacter* Zombie);
	const TArray<TWeakObjectPtr<ALEZombieCharacter>>& GetZombies() const { return Zombies; }
	int32 CountAlive() const;

	/** Server: room for one more body that falls as physics (le.Zombies.MaxRagdolls at a time; the rest fall by their clips). */
	bool MayFall() const;
	/** Server: beyond le.Zombies.MaxCorpses the oldest ones go. */
	void LimitCorpses();
	/** Bodies that are physics right now / corpses, on this machine. */
	FIntPoint CountBodies() const;

	/** Starts a fresh measurement window (independent of the le.Zombies.PerfLog window). */
	void BeginCapture() { BeginWindow(Capture); }
	/** Summary of the window since BeginCapture (one line, key=value pairs). */
	FString EndCapture(bool bLog) { return EndWindow(Capture, bLog); }

	/**
	 * Server: melee slots. At most MaxSlots zombies engage one player at a time; the others hold a ring around them
	 * (pressure without a wall of bodies on a narrow route). A holder farther than KeepDistance, dead or retargeted
	 * loses its slot; a zombie clearly closer than a holder takes the slot over. Returns true if Zombie holds a slot.
	 */
	bool ClaimAttackSlot(AActor* Target, ALEZombieCharacter* Zombie, int32 MaxSlots, float KeepDistance);
	void ReleaseAttackSlot(AActor* Target, ALEZombieCharacter* Zombie);
	int32 CountAttackSlots(AActor* Target) const;

	/** Server: scripted load test (le.Zombies.PerfRun), see .cpp. */
	void StartPerfRun(const TArray<int32>& Counts, float WarmUp, float Sample);

private:
	void UpdateVisualLOD();
	void PerfRunStep();

	TArray<TWeakObjectPtr<ALEZombieCharacter>> Zombies;
	TMap<TWeakObjectPtr<AActor>, TArray<TWeakObjectPtr<ALEZombieCharacter>>> AttackSlots;
	int32 VisualCursor = 0;
	float VisualAccumulator = 0.f;

	/** One measurement window: frame times, zombie count, AI cost and network bytes since it began. */
	struct FWindow
	{
		TArray<float> FrameTimes;
		double Start = 0.0;
		uint64 NetOutStart = 0;
		uint64 NetInStart = 0;
		FLEZombieCost CostAtStart;
		int32 ZombieSamples = 0;
		int64 ZombieSampleSum = 0;
	};
	void BeginWindow(FWindow& W);
	FString EndWindow(FWindow& W, bool bLog);
	void SampleWindow(FWindow& W, float DeltaTime, int32 Alive);

	FWindow Capture;     // BeginCapture / EndCapture (tests, perf run stages)
	FWindow Periodic;    // le.Zombies.PerfLog
	float LogAccumulator = 0.f;

	// Perf run (server)
	TArray<int32> RunCounts;
	int32 RunStage = -1;
	int32 RunPhase = 0;
	float RunWarmUp = 8.f;
	float RunSample = 15.f;
	FTimerHandle RunTimer;
	bool bAutoRunDone = false;
	float AutoRunWait = 0.f;
};

/** Script access (Python test tools). */
UCLASS()
class LASTEXIT_API ULEZombieStatics : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "LastExit|Zombie", meta = (WorldContext = "WorldContext"))
	static void BeginPerfCapture(UObject* WorldContext);

	UFUNCTION(BlueprintCallable, Category = "LastExit|Zombie", meta = (WorldContext = "WorldContext"))
	static FString EndPerfCapture(UObject* WorldContext);

	/** Applies point damage to a zombie as a weapon would (server): ShotFrom is where the shot came from. */
	UFUNCTION(BlueprintCallable, Category = "LastExit|Zombie", meta = (WorldContext = "WorldContext"))
	static float DamageZombie(UObject* WorldContext, ALEZombieCharacter* Zombie, float Amount, FVector ShotFrom, FName HitBone, AActor* Instigator);

	/**
	 * Server: a noise zombies can hear (AI hearing), e.g. a gunshot or an explosion: Range in cm, Tag "Gunshot" /
	 * "Explosion" makes hearing zombies hurry (chase speed) to the spot. Weapons call this when they fire.
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "LastExit|Zombie", meta = (WorldContext = "WorldContext"))
	static void ReportNoise(UObject* WorldContext, FVector Location, float Range, AActor* Instigator, FName Tag);

	/** AI state of a zombie (server), "" if it has no zombie controller. */
	UFUNCTION(BlueprintCallable, Category = "LastExit|Zombie")
	static FString DescribeZombie(ALEZombieCharacter* Zombie);

	/** Every population zone of the world, one line each, plus totals. */
	UFUNCTION(BlueprintCallable, Category = "LastExit|Zombie", meta = (WorldContext = "WorldContext"))
	static FString DescribePopulation(UObject* WorldContext);
};
