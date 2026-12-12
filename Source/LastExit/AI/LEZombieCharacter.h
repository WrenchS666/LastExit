#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GenericTeamAgentInterface.h"
#include "LEZombieCharacter.generated.h"

class UAnimSequenceBase;
class USkeletalMesh;

/** Zombie variants (Docs/AI_Design.md): slow walkers in numbers, a few fast runners. */
UENUM(BlueprintType)
enum class ELEZombieType : uint8
{
	Walker,
	Runner
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLEOnZombieDied, class ALEZombieCharacter*, Zombie);

/**
 * Server-controlled zombie (ALEZombieAIController). Health, attacks and death run on the server; clients see
 * replicated movement, attack/hit/death montages (multicast) and the death state. Visuals: a Mixamo zombie mesh and
 * Mixamo animations driven by ULEZombieAnimInstance (idle/walk/run blend by speed plus a montage slot), no Anim Blueprint.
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
	bool IsDead() const { return bDead; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	float GetHealth() const { return Health; }

	/** Server: chase speed on (true) or the shambling walk speed (false). */
	void SetChasing(bool bChasing);

	/** Server: starts a melee attack on Target if it is in range and the cooldown allows. Returns true if started. */
	bool TryAttack(AActor* Target);
	bool IsAttacking() const;
	bool IsInAttackRange(const AActor* Target) const;

	/** Server: kills the zombie (debug / despawn by damage). */
	void Kill(AActor* Killer);

	UPROPERTY(BlueprintAssignable, Category = "LastExit|Zombie")
	FLEOnZombieDied OnDied;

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

	// ---------- Visuals (Mixamo, imported by Tools/import_mixamo.py) ----------
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TSoftObjectPtr<USkeletalMesh> ZombieMesh;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TSoftObjectPtr<UAnimSequenceBase> IdleAnim;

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

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TSoftObjectPtr<UAnimSequenceBase> HitAnim;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TArray<TSoftObjectPtr<UAnimSequenceBase>> DeathAnims;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TSoftObjectPtr<UAnimSequenceBase> ScreamAnim;

	/** Server: plays the alert scream for everyone (when a zombie first spots a player). */
	void PlayScream();

protected:
	virtual void BeginPlay() override;
	virtual void PostInitializeComponents() override;

	UPROPERTY(ReplicatedUsing = OnRep_ZombieType)
	ELEZombieType ZombieType = ELEZombieType::Walker;

	UPROPERTY(Replicated)
	float Health = 100.f;

	UPROPERTY(ReplicatedUsing = OnRep_Dead)
	bool bDead = false;

	/** Which death animation (replicated with bDead so late joiners see the same one). */
	UPROPERTY(Replicated)
	uint8 DeathIndex = 0;

	UFUNCTION()
	void OnRep_ZombieType();

	UFUNCTION()
	void OnRep_Dead();

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_PlayAction(uint8 Action, uint8 Index);

	void PlayActionLocal(uint8 Action, uint8 Index);
	void ApplyAttackHit(TWeakObjectPtr<AActor> Target);
	void ApplyMovementSpeeds();
	void SetupVisuals();
	void EnterDeathState();

	bool bChasingSpeed = false;
	double LastAttackTime = -100.0;
	double AttackEndTime = 0.0;
	FTimerHandle AttackHitTimer;
};
