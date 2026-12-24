// LAST EXIT - what the world sounds like up close: zombie voices, footsteps by surface, bodies falling, the forest.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AI/LEZombieTypes.h"
#include "LEWorldSoundSubsystem.generated.h"

class ALEZombieCharacter;
class UAudioComponent;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;

UENUM()
enum class ELEZombieVoice : uint8 { Idle, Chase, Attack, Hurt, Death, Scream, Feed, Num };

/**
 * Local on every machine, nothing is replicated: it listens to what each zombie already shows (clip, hit serial, death,
 * speed). A zombie has one mouth: a more urgent sound cuts the current one, a less urgent one waits. Walls between the
 * camera and a zombie muffle it. Assets: /Game/LastExit/Audio (Tools/make_world_sounds.py, Tools/import_world_sounds.py).
 */
UCLASS()
class LASTEXIT_API ULEWorldSoundSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** A bullet or a boot in a body, by the place it hit. bOwn: this player did it and hears it over the shot. */
	void PlayHit(ELEHitRegion Region, const FVector& At, bool bOwn);
	/** What comes out of it lands on a wall. */
	void PlaySplat(const FVector& At);

	/** Voices and steps started since the world began (tests). */
	UFUNCTION(BlueprintPure, Category = "LastExit|Audio")
	FIntVector GetCounts() const { return FIntVector(VoicesPlayed, StepsPlayed, NumLoaded); }

private:
	struct FZombie
	{
		TWeakObjectPtr<UAudioComponent> Mouth;
		int32 Priority = 0;
		float NextVoice = 0.f;   // seconds until the next idle / chase sound
		float Pitch = 1.f;       // its own throat
		uint32 ClipSerial = 0;
		int32 HitSerial = 0;
		int64 Step = 0;
		bool bDead = false;
		bool bFell = false;
		float Landing = -1.f;    // seconds until the falling body reaches the ground
		bool bKnown = false;
	};

	void UpdateZombie(ALEZombieCharacter* Zombie, FZombie& State, const FVector& Ear, float DeltaTime);
	void Speak(ALEZombieCharacter* Zombie, FZombie& State, ELEZombieVoice Voice, const FVector& Ear);
	void UpdatePlayers(const FVector& Ear);
	void UpdateForest(const FVector& Ear, float DeltaTime);
	void Step(const AActor* Walker, const FVector& Feet, float Volume, float Range, bool bSoftOnly);
	USoundAttenuation* GetAttenuation(float Range);
	USoundBase* Pick(const TArray<TObjectPtr<USoundBase>>& From);

	UPROPERTY(Transient) TMap<int32, TObjectPtr<USoundAttenuation>> Attenuations;
	UPROPERTY(Transient) TObjectPtr<USoundConcurrency> VoiceLimit;
	UPROPERTY(Transient) TObjectPtr<USoundConcurrency> StepLimit;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> All; // keeps everything below loaded
	TArray<TObjectPtr<USoundBase>> Voices[static_cast<int32>(ELEZombieVoice::Num)];
	TMap<FName, TArray<TObjectPtr<USoundBase>>> Steps;
	TArray<TObjectPtr<USoundBase>> Falls, Creaks, Branches, Flesh, Skull, Limb, Boot, Splats;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Wind;

	TMap<TWeakObjectPtr<ALEZombieCharacter>, FZombie> Zombies;
	TMap<TWeakObjectPtr<AActor>, FVector> LastStep; // players: where they last put a foot down
	TWeakObjectPtr<USoundBase> LastPicked;
	float ForestTimer = 6.f;
	float SweepTimer = 5.f;
	bool bForest = false;
	int32 VoicesPlayed = 0, StepsPlayed = 0, NumLoaded = 0;
};
