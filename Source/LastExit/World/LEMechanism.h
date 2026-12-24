// LAST EXIT - arena mechanisms in the style of THE FINALS: open elevators, raisable bridges and barricades, buttons.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LEMechanism.generated.h"

class UStaticMeshComponent;
class UBoxComponent;

/**
 * Something that moves between two poses (Start = as placed, End = EndOffset / EndRotation applied to MovingRoot):
 * an open elevator platform, a drawbridge, a barricade rising from the street.
 *
 * Networking: the server only replicates the target pose and the server time the move started. Every machine computes
 * the pose from the synchronised server clock (GameState), so the platform moves smoothly everywhere and characters
 * standing on it are based on the same moving component on the client and the server (no replicated-movement jitter).
 */
UCLASS()
class LASTEXIT_API ALEMechanism : public AActor
{
	GENERATED_BODY()

public:
	ALEMechanism();

	/** Everything that moves is attached to this. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LastExit|Mechanism")
	TObjectPtr<USceneComponent> MovingRoot;

	/** The moving part (platform / deck / wall). Mesh and scale are set by the level builder. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LastExit|Mechanism")
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Mechanism")
	FVector EndOffset = FVector(0.f, 0.f, 500.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Mechanism")
	FRotator EndRotation = FRotator::ZeroRotator;

	/** Seconds for a full Start -> End move. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Mechanism")
	float TravelTime = 4.f;

	/** Pressing again while it moves is ignored for this long after the move started. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Mechanism")
	float RetriggerDelay = 0.75f;

	/** Starts in the End pose (e.g. a bridge that starts raised). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Mechanism")
	bool bStartAtEnd = false;

	/** Server: move towards End (true) or Start (false). Returns false when ignored (already there / retrigger delay). */
	UFUNCTION(BlueprintCallable, Category = "LastExit|Mechanism")
	bool MoveTo(bool bToEnd);

	UFUNCTION(BlueprintCallable, Category = "LastExit|Mechanism")
	bool Toggle() { return MoveTo(!bTargetEnd); }

	/** 0 = Start pose, 1 = End pose, at this machine's estimate of the server time. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Mechanism")
	float GetAlpha() const;

	UFUNCTION(BlueprintPure, Category = "LastExit|Mechanism")
	bool IsMoving() const;

	bool IsTargetEnd() const { return bTargetEnd; }

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;
	virtual void OnConstruction(const FTransform& Transform) override;

	double GetServerTime() const;
	void ApplyAlpha(float Alpha);

	UPROPERTY(Replicated)
	bool bTargetEnd = false;

	/** Alpha when the current move started and the server time it started. */
	UPROPERTY(Replicated)
	float MoveStartAlpha = 0.f;

	UPROPERTY(Replicated)
	double MoveStartTime = -1000.0;

	float LastAppliedAlpha = -1.f;
};

UENUM(BlueprintType)
enum class ELEButtonAction : uint8
{
	Toggle,
	/** Sends the targets to their Start pose (an elevator's bottom button). */
	ToStart,
	/** Sends the targets to their End pose (an elevator's top button). */
	ToEnd
};

/**
 * A button on a post or wall. Pressed with the interact key (E / gamepad X) within reach, and, as in THE FINALS,
 * also by being shot or caught in an explosion (any damage), so a bridge can be dropped from across the street.
 */
UCLASS()
class LASTEXIT_API ALEButton : public AActor
{
	GENERATED_BODY()

public:
	ALEButton();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LastExit|Button")
	TObjectPtr<UStaticMeshComponent> Post;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LastExit|Button")
	TObjectPtr<UStaticMeshComponent> Knob;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Button")
	TArray<TObjectPtr<ALEMechanism>> Targets;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Button")
	ELEButtonAction Action = ELEButtonAction::Toggle;

	/** Interaction reach from the camera (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Button")
	float InteractReach = 260.f;

	/** Server: presses the button. */
	UFUNCTION(BlueprintCallable, Category = "LastExit|Button")
	virtual bool Press(AActor* PressedBy);

	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	UFUNCTION()
	virtual void OnRep_PressCount();

	UPROPERTY(ReplicatedUsing = OnRep_PressCount)
	uint8 PressCount = 0;

	double LastPressTime = -10.0;
};

/**
 * A ladder. Walking or falling into its front while pushing towards it starts climbing (custom movement mode Ladder,
 * simulated identically by the owning client and the server from the replicated input, so it is predicted). Forward
 * climbs up, back climbs down, jump pushes off. At the top the climber steps over onto the surface behind the ladder.
 * The actor's X axis points from the climbing side into the wall; Height is measured from the actor origin (bottom).
 */
UCLASS()
class LASTEXIT_API ALELadder : public AActor
{
	GENERATED_BODY()

public:
	ALELadder();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LastExit|Ladder")
	TObjectPtr<UStaticMeshComponent> RailLeft;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LastExit|Ladder")
	TObjectPtr<UStaticMeshComponent> RailRight;

	/** Rungs are instanced from the rail mesh by OnConstruction. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LastExit|Ladder")
	TObjectPtr<class UInstancedStaticMeshComponent> Rungs;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Ladder", meta = (ClampMin = "100"))
	float Height = 400.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Ladder")
	float Width = 55.f;

	/** Distance of the climber's capsule centre in front of the ladder plane. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Ladder")
	float StandOff = 40.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Ladder")
	float ClimbSpeed = 260.f;

	/** True when a capsule centred at Location with this half height can grab the ladder. */
	bool CanGrab(const FVector& Location, float HalfHeight) const;

	/** Ladder in World that a capsule at Location can grab (nullptr if none). */
	static ALELadder* FindLadderAt(const UWorld* World, const FVector& Location, float HalfHeight);

	FVector GetInward() const { return GetActorForwardVector().GetSafeNormal2D(); }

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	static TArray<TWeakObjectPtr<ALELadder>> AllLadders;
};

/**
 * A pane of glass that breaks: when a character runs or slides into it, on any damage (melee, bullets, explosions) or
 * from the server's BreakGlass. Breaking replicates; every machine spawns a few short-lived shards locally and the pane
 * stops blocking. A broken window can then be vaulted or climbed. Breaking is loud: zombies hear it.
 */
UCLASS()
class LASTEXIT_API ALEBreakableGlass : public AActor
{
	GENERATED_BODY()

public:
	ALEBreakableGlass();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LastExit|Glass")
	TObjectPtr<UStaticMeshComponent> Pane;

	/** A character hitting the pane at least this fast (cm/s, towards the pane) breaks it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Glass")
	float BreakSpeed = 300.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Glass")
	float NoiseRange = 1800.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Glass")
	int32 ShardCount = 10;

	/** Breaks the pane (server: replicated; client: predicted locally, confirmed by the server). */
	UFUNCTION(BlueprintCallable, Category = "LastExit|Glass")
	void BreakGlass(const FVector& ImpactPoint, const FVector& ImpactDirection);

	UFUNCTION(BlueprintPure, Category = "LastExit|Glass")
	bool IsBroken() const { return bBroken || bBrokenLocally; }

	/** Called by the character movement component when the capsule hits something. */
	static void NotifyCharacterImpact(class ACharacter* Character, const FHitResult& Hit, const FVector& Velocity);

	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	UFUNCTION()
	void OnRep_Broken();

	void ApplyBroken();

	UPROPERTY(ReplicatedUsing = OnRep_Broken)
	bool bBroken = false;

	UPROPERTY(Replicated)
	FVector_NetQuantize10 BreakPoint = FVector::ZeroVector;

	UPROPERTY(Replicated)
	FVector_NetQuantizeNormal BreakDirection = FVector::ZeroVector;

	bool bBrokenLocally = false;
	bool bShardsSpawned = false;
};
