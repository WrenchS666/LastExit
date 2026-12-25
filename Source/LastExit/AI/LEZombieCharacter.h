#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GenericTeamAgentInterface.h"
#include "AI/LEZombieBody.h"
#include "AI/LEZombieTypes.h"
#include "LEZombieCharacter.generated.h"

class UAnimSequenceBase;
class USkeletalMesh;
class ALEZombieSpawnZone;
class ULEZombieBody;

/** Zombie variants (Docs/AI_Design.md): slow walkers in numbers, a few fast runners. */
UENUM(BlueprintType)
enum class ELEZombieType : uint8
{
	Walker,
	Runner
};

/**
 * One melee attack: the clip and its timing. Phases (server timeline, every machine plays the same clip):
 *   wind-up   0 .. ImpactTime   readable tell: the zombie slows down and keeps turning towards the player
 *   strike    ImpactTime        damage if the player is still within Reach, in front and at the same height
 *   recovery  .. EndTime        no turning, no new attack: the window in which a player can punish or slip past
 */
USTRUCT(BlueprintType)
struct FLEZombieAttackDef
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UAnimSequenceBase> Clip;

	/** Seconds into the clip (at PlayRate 1) when the blow lands. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float ImpactTime = 0.6f;

	/** Seconds into the clip where the attack ends (< 0: the clip's end). Long tails are cut: the zombie recovers. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float EndTime = -1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float PlayRate = 1.f;

	/** The attack starts when the player is within this distance (centre to centre, cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float StartRange = 190.f;

	/** The blow hits a player within this distance at the impact time. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float Reach = 165.f;

	/** > 0: lunge forward at this speed at the end of the wind-up (runners close the last metres). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float LungeSpeed = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float DamageScale = 1.f;

	/** Bit 0: walkers use it, bit 1: runners use it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	uint8 TypeMask = 3;

	/** Only against a slow target (grab / bite): a moving player is not grabbed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	bool bOnlySlowTargets = false;
};

/** A fall and the get-up that starts in the pose the fall ends in. */
USTRUCT(BlueprintType)
struct FLEZombieKnockdownDef
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UAnimSequenceBase> Fall;

	/** Where the fall clip is cut (< 0: its end). Death clips are cut once the body is on the ground. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float FallEnd = -1.f;

	/** Where a blow enters the fall clip (the plain falls: past the first swaying; the ones made for a hit start with it). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float StunStart = 0.f;

	/** What this fall answers: bits of ELEHitRegion, and of ELEHitSide (the side the blow came from). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	int32 Regions = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	uint8 Sides = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UAnimSequenceBase> GetUp;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	float GetUpRate = 1.f;

	/** True: the body falls backwards (used for hits from the front / players running into the zombie's front). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	bool bFallsBackwards = true;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLEOnZombieDied, class ALEZombieCharacter*, Zombie);

/**
 * Server-controlled zombie (ALEZombieAIController). Health, attacks, hit reactions and death are decided on the
 * server; clients see replicated movement and a few replicated bytes of state:
 *   ZombieType + VariantSeed (initial only), DeathState (alive / which death animation), IdleVariant (stand / feed),
 *   HitReact (serial + direction + flags + variant of the last hit), Attack (serial + index + cancelled), plus an
 *   unreliable multicast for the scream / alert one-shots.
 * Visuals: a Mixamo zombie mesh and Mixamo animations driven by ULEZombieAnimInstance (no Anim Blueprint).
 *
 * Hit reactions: standard UE damage (TakeDamage). Every bullet pushes the very place it meets (ULEZombieBody::Strike, on each
 * machine), costs health and balance by the place (Wounds). Balance comes back when it is left alone; below StaggerBalance
 * the zombie reels, at nothing it goes down: as physics, its muscles following the fall clip made for that wound (Knockdowns)
 * while they last. It gets up from the way it lies, or does not. A shot leg limps, a shot arm hangs, corpses take bullets.
 * With too many bodies in the air (ULEZombieSubsystem::MayFall) the falls are the clips alone.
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

	/** Server: starts a melee attack on Target if one of the attacks fits the distance and the cooldown allows. */
	bool TryAttack(AActor* Target);

	/** Server: distance at which this zombie starts its attacks (the largest StartRange of its attack set). */
	float GetAttackStartRange() const;

	/** Server: a heavy hit / knockdown interrupts the attack (its blow never lands, clients stop the clip). */
	void CancelAttack();

	/** A bullet meets the body here: push it, on this machine (cosmetic; the damage is the server's business). */
	void Strike(FName Bone, const FVector& At, const FVector& Direction);

	ULEZombieBody* GetFlesh() const { return Flesh; }
	/** Server, from the limp body: the capsule goes where the hips are; gets up when it is time. */
	void FollowBody(const FVector& Hips);
	/** A corpse has come to rest. */
	void NotifyBodyStill();
	/** Server: a boot on a body that lies there. */
	void Stomp(const FVector& Travel, float Damage, AController* From);

	/** Server: 0 .. 100, see Wounds. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	float GetBalance() const { return Balance; }
	/** On the ground as physics, on this machine. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	bool IsLimp() const;
	/** Where its hips are, on this machine. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	FVector GetBodyLocation() const;
	uint8 GetVariantSeed() const { return VariantSeed; }
	double GetDiedAt() const { return DiedAt; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	bool IsAttacking() const;

	/** 0 none, 1 wind-up, 2 strike landed / missed, 3 recovery (server). */
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	int32 GetAttackPhase() const;

	/** Server: lying on the ground or getting up (no moves, no attacks). */
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	bool IsKnockedDown() const;

	/** Server: knocks the zombie down (fall, StunTime on the ground, get up for everyone). Travel = direction the push went. */
	void Knockdown(const FVector& Travel, float StunTime = 0.f, ELEHitRegion Region = ELEHitRegion::None);

	/**
	 * Server: a pistol hit or a kick. No health damage: the zombie goes down and lies stunned for StunTime, then gets up,
	 * dazed. False if it is already on the ground (a zombie halfway up goes down again).
	 */
	bool Stun(const FVector& Travel, float StunTime, AActor* Shooter, ELEHitRegion Region);

	/** Where on the body a hit is: from the bone, for the trunk also from how far off the middle, without a bone from the height. */
	ELEHitRegion ClassifyHit(FName Bone, const FVector& ImpactPoint) const;

	/** Server: a player ran / slid into the zombie (AI checks nearby players): knockdown or shove. */
	bool HandlePlayerCollision(class ALECharacter* Player);

	/** Server: the zombie turns towards Target at its turn rate until it faces it (no instant snaps). */
	void FaceTowards(AActor* Target);

	/** Number of attacks started / blows that landed / blows dodged (server, tests). */
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	FIntVector GetAttackStats() const { return FIntVector(AttacksStarted, AttacksLanded, AttacksDodged); }

	/** Name of the last attack clip (server) / one-shot played on this machine. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	FString GetCurrentActionName() const;

	/** Why the last blow missed (server, tests): "range", "front", "height". */
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	FString GetLastMissReason() const { return LastMissReason; }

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

	/** Server: part of a running surge (comes for the players no matter how many already do). */
	void SetHordeMember(bool bNew) { bHordeMember = bNew; }
	bool IsHordeMember() const { return bHordeMember; }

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

	/** Speed ranges per type; each zombie gets its own value inside the range (VariantSeed). Player: run 600, sprint 700. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie|Movement")
	FVector2D WalkerWanderSpeed = FVector2D(45.f, 110.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie|Movement")
	FVector2D WalkerChaseSpeed = FVector2D(250.f, 330.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie|Movement")
	FVector2D RunnerWanderSpeed = FVector2D(110.f, 140.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie|Movement")
	FVector2D RunnerChaseSpeed = FVector2D(500.f, 600.f);

	/** Acceleration / braking (cm/s^2) and turn rate (deg/s) per type: speed builds up and turns take time. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie|Movement")
	FVector WalkerAccelBrakeTurn = FVector(500.f, 650.f, 220.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie|Movement")
	FVector RunnerAccelBrakeTurn = FVector(1100.f, 1300.f, 360.f);

	/** Leg hits: speed multiplier and seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie|Hit Reactions")
	float LimpSpeedScale = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie|Hit Reactions")
	float LimpTime = 3.f;

	/** Speed of a sliding player that knocks a zombie down; a sprinting player only shoves it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie|Hit Reactions")
	float SlideKnockdownSpeed = 450.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie|Hit Reactions")
	float ShoveSpeed = 520.f;

	/** Reference reach used by the AI (centre to centre, cm); each attack has its own start range / reach. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie")
	float AttackRange = 165.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie")
	float WalkerAttackDamage = 12.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie")
	float RunnerAttackDamage = 8.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie")
	float AttackCooldown = 2.2f;

	/** Melee attacks (see FLEZombieAttackDef); index replicated in Attack. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie")
	TArray<FLEZombieAttackDef> Attacks;

	/** Falls and their get-ups (index = HitReact.Variant - 1). */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie")
	TArray<FLEZombieKnockdownDef> Knockdowns;

	/** Get-ups by the way the body lies (index = ELELie), and their play rates. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie")
	TArray<TSoftObjectPtr<UAnimSequenceBase>> GetUps;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie")
	TArray<float> GetUpRates;

	/** What a hit does, by place (index = ELEHitRegion). */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Hit Reactions")
	TArray<FLEZombieWound> Wounds;

	/** Damage the Balance numbers of Wounds are meant for; a stronger weapon costs more balance. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie|Hit Reactions")
	float BalanceDamage = 34.f;

	/** Balance per second that comes back, and how long after the last hit. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie|Hit Reactions")
	FVector2D BalanceRecovery = FVector2D(30.f, 0.9f);

	/** Below this a hit makes it reel. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie|Hit Reactions")
	float StaggerBalance = 48.f;

	/** Seconds on the ground: hardly hurt / nearly dead. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie|Hit Reactions")
	FVector2D DownTime = FVector2D(1.6f, 4.5f);

	/** Damage after which a leg stays lame and an arm useless. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie|Hit Reactions")
	float LimbHealth = 26.f;

	/** Seconds the corpse stays at least; longer while somebody looks at it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie")
	float CorpseLifeSpan = 25.f;

	/** Seconds a heavy hit stops the zombie. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie|Hit Reactions")
	float StaggerTime = 0.7f;

	/** Minimum time between two full-body hit clips (the flinch plays for every hit). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Zombie|Hit Reactions")
	float HitClipCooldown = 0.8f;

	// ---------- Visuals (Mixamo, imported by Tools/import_mixamo.py) ----------
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TSoftObjectPtr<USkeletalMesh> ZombieMesh;

	/** Our own zombies (Tools/zombie); each zombie is one of them, by its VariantSeed. ZombieMesh stands in when they are missing. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TArray<TSoftObjectPtr<USkeletalMesh>> ZombieMeshes;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TSoftObjectPtr<UAnimSequenceBase> IdleAnim;

	/** Standing idles; each zombie picks one (VariantSeed), so a street of zombies never sways in unison. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TArray<TSoftObjectPtr<UAnimSequenceBase>> IdleAnims;

	/** Walk cycles (in place) with their authored speeds (cm/s); walkers pick one each. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TArray<TSoftObjectPtr<UAnimSequenceBase>> WalkAnims;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TArray<float> WalkAnimSpeeds;

	/** Jog (between walk and run) and its authored speed. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TSoftObjectPtr<UAnimSequenceBase> JogAnim;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	float JogAnimSpeed = 260.f;

	/** Turning in place to the right, and its turn rate (deg/s). */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TSoftObjectPtr<UAnimSequenceBase> TurnAnim;

	/** The same to the left. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TSoftObjectPtr<UAnimSequenceBase> TurnLeftAnim;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	float TurnAnimYawRate = 90.f;

	/** Alert (idle -> aggressive) one-shots played when a zombie spots a player without screaming. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TArray<TSoftObjectPtr<UAnimSequenceBase>> AlertAnims;

	/** Feeding idles (zombies crouched over a body); index = IdleVariant - 1. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TArray<TSoftObjectPtr<UAnimSequenceBase>> FeedingAnims;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TSoftObjectPtr<UAnimSequenceBase> WalkAnim;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TSoftObjectPtr<UAnimSequenceBase> RunAnim;

	/** Run cycles; each runner has its own. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TArray<TSoftObjectPtr<UAnimSequenceBase>> RunAnims;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	TArray<float> RunAnimSpeeds;

	/** Speed (cm/s) the walk / run animations are authored at: the playback rate follows the real speed. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	float WalkAnimSpeed = 110.f;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Zombie|Visuals")
	float RunAnimSpeed = 450.f;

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

	/** Server: short alert one-shot (spotting a player without a scream). */
	void PlayAlert();

	/** Server: takes the zombie out of network dormancy before anything it replicates changes. */
	void WakeForReplication();

	/** Server: lets an idle, motionless zombie stop costing replication until it moves again. */
	void TrySleepForReplication();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PostInitializeComponents() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void LifeSpanExpired() override;
	/** Server: a player's movement sweep hit this zombie (sliding / sprinting into it). */
	virtual void NotifyHit(class UPrimitiveComponent* MyComp, AActor* Other, class UPrimitiveComponent* OtherComp, bool bSelfMoved,
		FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit) override;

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

	UPROPERTY(ReplicatedUsing = OnRep_Attack)
	FLEZombieAttackRep Attack;

	/** After HitReact: a fall is known (and its place) before the state that asks for it. */
	UPROPERTY(ReplicatedUsing = OnRep_Posture)
	FLEZombiePosture Posture;

	UPROPERTY(VisibleAnywhere, Category = "LastExit|Zombie")
	TObjectPtr<ULEZombieBody> Flesh;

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

	UFUNCTION()
	void OnRep_Attack();

	UFUNCTION()
	void OnRep_Posture();

	/** Every machine: the body falls as this reaction says / stands up from the way it lies. */
	void FallLocal(const FLEZombieHitReact& React);
	void RiseLocal(ELELie Lie);
	/** Server. */
	void StandUp();
	void LoseBalance(float Loss);
	bool MayFallAsPhysics() const;
	UAnimSequenceBase* GetGetUp(ELELie Lie) const;

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_PlayAction(uint8 Action, uint8 Index);

	void PlayActionLocal(uint8 Action, uint8 Index);
	void PlayHitReactLocal(const FLEZombieHitReact& React);
	void PlayAttackLocal(const FLEZombieAttackRep& Rep);
	void ApplyAttackHit(TWeakObjectPtr<AActor> Target);
	void AttackLunge();
	void EndKnockdown();
	void PublishHitReact(FLEZombieHitReact React);
	/** The falls that answer a blow at this place from this side; INDEX_NONE without assets. */
	int32 ChooseKnockdown(ELEHitRegion Region, float TravelYaw) const;
	/** Full-body / upper-body clip for a reaction (same choice on every machine: side + Variant). */
	UAnimSequenceBase* ChooseHitClip(const FLEZombieHitReact& React) const;
	/** Server: moves the capsule along a clip's extracted root path (Tools/zombie/export_anims.py) so the body never pops
	 *  back to the capsule when the clip ends. Delay: seconds until it starts (chained clips). */
	void StartDrift(const UAnimSequenceBase* Clip, float Rate, float Delay, float EndTime = -1.f);
	void UpdateDrift(double Now);
	/** Server: moves at Velocity this frame via movement input (speed cap = its size, near-instant acceleration). */
	void SteerAt(const FVector& Velocity);
	class ULEZombieAnimInstance* GetZombieAnim() const;
	float GetPlayLength(const TSoftObjectPtr<UAnimSequenceBase>& Clip, float Fallback) const;
	void ApplyMovementSpeeds();
	void ApplyVariant();
	void ApplyIdleVariant();
	void SetupVisuals();
	void EnterDeathState();
	void EndStagger();

	bool bHordeMember = false;
	bool bChasingSpeed = false;
	double LastAttackTime = -100.0;
	double LungeStartTime = -1.0;     // server: lunge ramps in over 0.15 s (no velocity snap)
	FString LastMissReason;
	double AttackEndTime = 0.0;
	double StaggerEndTime = 0.0;
	double LastHitClipTime = -100.0;
	double ScreamEndTime = 0.0;
	double AttackImpactTime = 0.0;   // world time of the current attack's blow
	double KnockdownEndTime = 0.0;
	/** From here on a zombie that is getting up can be knocked down again. */
	double KnockdownAgainTime = 0.0;
	double LimpEndTime = 0.0;
	// Wounds (server)
	float Balance = 100.f;
	double BalanceTime = -100.0;  // last hit
	float LimbDamage[4] = { 0.f, 0.f, 0.f, 0.f }; // left arm, right arm, left leg, right leg
	bool bOnGround = false;       // lies as physics
	double DownSince = 0.0;
	double StandAt = 0.0;
	double DiedAt = 0.0;
	uint8 WoundRegion = 0;        // of the hit being dealt with, for Kill
	FVector WoundTravel = FVector::ZeroVector;
	TWeakObjectPtr<AActor> LastAttacker;
	double LastCollisionTime = -100.0;
	int32 CurrentAttack = INDEX_NONE;
	int32 AttacksStarted = 0;
	int32 AttacksLanded = 0;
	int32 AttacksDodged = 0;
	float WanderSpeed = 90.f;
	float ChaseSpeed = 280.f;
	float TurnRate = 220.f;
	TWeakObjectPtr<AActor> FaceTarget;
	struct FDriftSegment
	{
		const TArray<FVector2f>* Points = nullptr;
		float Step = 0.1f;
		float Rate = 1.f;
		float EndTime = 0.f;
		double Start = 0.0;
		FVector Forward = FVector::ForwardVector;
		FVector Right = FVector::RightVector;
	};
	TArray<FDriftSegment> Drifts;
	FTimerHandle AttackHitTimer;
	FTimerHandle LungeTimer;
	FTimerHandle StaggerTimer;
	FTimerHandle KnockdownTimer;
	uint8 LastPlayedAttackSerial = 0;
	bool bAttackSerialInitialised = false;
	FString LastActionName;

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
