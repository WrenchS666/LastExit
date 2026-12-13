#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GenericTeamAgentInterface.h"
#include "AI/LEZombieTypes.h"
#include "LEZombieCharacter.generated.h"

class UAnimSequenceBase;
class USkeletalMesh;
class ALEZombieSpawnZone;

/** Zombie variants (Docs/AI_Design.md): slow walkers in numbers, a few fast runners. */
UENUM(BlueprintType)
enum class ELEZombieType : uint8
{
	Walker,
	Runner
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLEOnZombieDied, class ALEZombieCharacter*, Zombie);

/**
 * Server-controlled zombie (ALEZombieAIController). Health, attacks, hit reactions and death are decided on the
 * server; clients see replicated movement and a few replicated bytes of state:
 *   ZombieType (initial only), DeathState (alive / which death animation), IdleVariant (stand / feed), HitReact
 *   (serial + direction + flags of the last hit), plus an unreliable multicast for attack and scream one-shots.
 * Visuals: a Mixamo zombie mesh and Mixamo animations driven by ULEZombieAnimInstance (no Anim Blueprint).
 *
 * Hit reactions (see TakeDamage): every hit plays the procedural directional flinch on all machines; a heavy hit,
 * or a hit while the zombie stands still, also plays a full-body directional clip when one is imported; a heavy hit
 * staggers the zombie for StaggerTime on the server (path following paused, attack cancelled). The AI state is never
 * changed by the reaction itself (only the existing "turn on the attacker" rule applies).
 */
UCLASS()
class LASTEXIT_API ALEZombieCharacter : public ACharacter, public IGenericTeamAgentInterface
{
	GENERATED_BODY()

public:
	ALEZombieCharacter(const FObjectInitializer& ObjectInitializer);

	/** Team id for AI perception: every zombie is on this team, hostile to all player teams. */
	static constexpr uint8 ZombieTeamId = 254;

	virtual FGenericTeamId GetGenericTeamId() const override { return FGenericTeamId(ZombieTeamId); }
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	/** Server: sets the variant (speeds, damage) before or right after spawning. */
	void SetZombieType(ELEZombieType NewType);
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	ELEZombieType GetZombieType() const { return ZombieType; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	bool IsDead() const { return DeathState != 0; }

	/** Server only (health is not replicated: clients never need it). */
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	float GetHealth() const { return Health; }

	/** Server: chase speed on (true) or the shambling walk speed (false). */
	void SetChasing(bool bChasing);

	/** Server: starts a melee attack on Target if it is in range and the cooldown allows. Returns true if started. */
	bool TryAttack(AActor* Target);

	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	bool IsAttacking() const;

	/** Server, tests: sets maximum and current health. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "LastExit|Zombie")
	void SetHealthForTest(float NewHealth) { MaxHealth = NewHealth; Health = NewHealth; }
	bool IsInAttackRange(const AActor* Target) const;

	/** Server: true while a heavy hit staggers the zombie (no attacks, path following paused). */
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	bool IsStaggered() const;

	/** Server: kills the zombie (debug / despawn by damage). */
	void Kill(AActor* Killer);

	UPROPERTY(BlueprintAssignable, Category = "LastExit|Zombie")
	FLEOnZombieDied OnDied;

	// ---------- Population (server) ----------
	void SetSpawnInfo(ALEZombieSpawnZone* InZone, ELEZombieBehavior InBehavior, const FVector& Home, float Leash, ALEZombieCharacter* Leader);
	ALEZombieSpawnZone* GetZone() const { return Zone.Get(); }

	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	ELEZombieBehavior GetBehavior() const { return Behavior; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	ALEZombieSpawnZone* GetSpawnZone() const { return Zone.Get(); }

	const FVector& GetHomeLocation() const { return HomeLocation; }
	float GetLeashRadius() const { return LeashRadius; }
	ALEZombieCharacter* GetGroupLeader() const { return GroupLeader.Get(); }

	/** Server: idle pose (0 = standing idle, 1/2 = feeding on the ground). Replicated. */
	void SetIdleVariant(uint8 Variant);
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	uint8 GetIdleVariant() const { return IdleVariant; }

	/** Server: AI / network level of detail from the director (distance to the nearest player, combat). */
	void SetLOD(ELEZombieLOD NewLOD);
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	ELEZombieLOD GetLOD() const { return LOD; }

	/** Client: rendering level of detail from ULEZombieSubsystem (distance to the local camera). */
	void ApplyVisualLOD(float CameraDistance, float ShadowDistance, float DrawDistance);

	/** Last hit reaction (replicated); test tools read it on clients. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	int32 GetHitReactSerial() const { return HitReact.Serial; }

	/** "Front" / "Back" / "Left" / "Right" (+ " Head" / " Heavy" / " Clip") of the last reaction played on this machine. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	FString GetLastHitReactDescription() const { return LastHitReactDescription; }

	/** Number of hit reactions played on this machine. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	int32 GetHitReactsPlayed() const { return HitReactsPlayed; }

	// ---------- Tuning ----------
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie")
	float MaxHealth = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie")
	float WanderSpeed = 90.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie")
	float WalkerChaseSpeed = 230.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie")
	float RunnerChaseSpeed = 560.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie")
	float AttackRange = 150.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie")
	float WalkerAttackDamage = 12.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie")
	float RunnerAttackDamage = 8.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie")
	float AttackCooldown = 2.2f;

	/** Time into the attack animation when the hit lands (checked again for range then). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie")
	float AttackHitDelay = 0.55f;

	/** Seconds the corpse stays before it is removed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie")
	float CorpseLifeSpan = 15.f;

	/** A single hit of at least this much damage (or a radial hit) is a heavy hit: bigger reaction and a stagger. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie|Hit Reactions")
	float HeavyHitDamage = 35.f;

	/** Seconds a heavy hit stops the zombie. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie|Hit Reactions")
	float StaggerTime = 0.7f;

	/** Minimum time between two full-body hit clips (the flinch plays for every hit). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie|Hit Reactions")
	float HitClipCooldown = 0.8f;

	// ---------- Visuals (Mixamo, imported by Tools/import_mixamo.py) ----------
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TSoftObjectPtr<USkeletalMesh> ZombieMesh;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TSoftObjectPtr<UAnimSequenceBase> IdleAnim;

	/** Feeding idles (zombies crouched over a body); index = IdleVariant - 1. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TArray<TSoftObjectPtr<UAnimSequenceBase>> FeedingAnims;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TSoftObjectPtr<UAnimSequenceBase> WalkAnim;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TSoftObjectPtr<UAnimSequenceBase> RunAnim;

	/** Speed (cm/s) the walk / run animations are authored at: the playback rate follows the real speed. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	float WalkAnimSpeed = 110.f;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	float RunAnimSpeed = 450.f;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TArray<TSoftObjectPtr<UAnimSequenceBase>> AttackAnims;

	/** Full-body hit clips by side (index = ELEHitSide: Front, Back, Left, Right). Missing ones fall back to the flinch. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TArray<TSoftObjectPtr<UAnimSequenceBase>> HitAnims;

	/** Heavy-hit clips (front, back); missing -> the side clip. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TArray<TSoftObjectPtr<UAnimSequenceBase>> HeavyHitAnims;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TSoftObjectPtr<UAnimSequenceBase> HeadHitAnim;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TArray<TSoftObjectPtr<UAnimSequenceBase>> DeathAnims;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TSoftObjectPtr<UAnimSequenceBase> ScreamAnim;

	/** Server: plays the alert scream for everyone (when a zombie first spots a player). */
	void PlayScream();

	/** Server: takes the zombie out of network dormancy before anything it replicates changes. */
	void WakeForReplication();

	/** Server: lets an idle, motionless zombie stop costing replication until it moves again. */
	void TrySleepForReplication();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PostInitializeComponents() override;

	UPROPERTY(ReplicatedUsing = OnRep_ZombieType)
	ELEZombieType ZombieType = ELEZombieType::Walker;

	/** 0 = alive, 1 + n = dead with death animation n (one byte for both facts, late joiners see the same pose). */
	UPROPERTY(ReplicatedUsing = OnRep_DeathState)
	uint8 DeathState = 0;

	UPROPERTY(ReplicatedUsing = OnRep_IdleVariant)
	uint8 IdleVariant = 0;

	/** Random per zombie, chosen by the server at spawn: play-rate / phase / scale variety (initial only). */
	UPROPERTY(ReplicatedUsing = OnRep_VariantSeed)
	uint8 VariantSeed = 0;

	UPROPERTY(ReplicatedUsing = OnRep_HitReact)
	FLEZombieHitReact HitReact;

	float Health = 100.f;

	UFUNCTION()
	void OnRep_ZombieType();

	UFUNCTION()
	void OnRep_DeathState();

	UFUNCTION()
	void OnRep_IdleVariant();

	UFUNCTION()
	void OnRep_VariantSeed();

	UFUNCTION()
	void OnRep_HitReact();

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_PlayAction(uint8 Action, uint8 Index);

	void PlayActionLocal(uint8 Action, uint8 Index);
	void PlayHitReactLocal(const FLEZombieHitReact& React);
	void ApplyAttackHit(TWeakObjectPtr<AActor> Target);
	void ApplyMovementSpeeds();
	void ApplyVariant();
	void ApplyIdleVariant();
	void SetupVisuals();
	void EnterDeathState();
	void EndStagger();

	bool bChasingSpeed = false;
	double LastAttackTime = -100.0;
	double AttackEndTime = 0.0;
	double StaggerEndTime = 0.0;
	double LastHitClipTime = -100.0;
	double ScreamEndTime = 0.0;
	FTimerHandle AttackHitTimer;
	FTimerHandle StaggerTimer;

	// Population (server)
	TWeakObjectPtr<ALEZombieSpawnZone> Zone;
	TWeakObjectPtr<ALEZombieCharacter> GroupLeader;
	ELEZombieBehavior Behavior = ELEZombieBehavior::Wanderer;
	FVector HomeLocation = FVector::ZeroVector;
	float LeashRadius = 1500.f;
	ELEZombieLOD LOD = ELEZombieLOD::Near;

	// Hit reactions (every machine)
	uint8 LastPlayedHitSerial = 0;
	bool bHitSerialInitialised = false;
	FString LastHitReactDescription;
	int32 HitReactsPlayed = 0;

	// Visual LOD (clients)
	int8 VisualTier = -1;
};
