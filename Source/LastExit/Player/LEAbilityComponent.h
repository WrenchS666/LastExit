// LAST EXIT - the player's two abilities: a front kick that clears a way through zombies (V) and a grapple hook (Q).

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LEAbilityComponent.generated.h"

class ALECharacter;
class UStaticMeshComponent;
class USoundBase;
struct FLEWeaponBodyPose;

/**
 * Kick: the owner sees it at once, the server decides who goes down.
 * Hook: the pull is a predicted movement mode (ULECharacterMovementComponent::PhysGrapple); this component checks the shot,
 * shows the rope on every machine and tells the HUD what is ready.
 */
UCLASS(ClassGroup = (LastExit), meta = (BlueprintSpawnableComponent))
class LASTEXIT_API ULEAbilityComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULEAbilityComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Kick")
	float KickCooldown = 4.f;

	/** Reach from the middle of the body (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Kick")
	float KickReach = 210.f;

	/** Zombies knocked down by one kick at most. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Kick")
	int32 KickMaxTargets = 3;

	/** Seconds a kicked zombie stays on the ground before it gets up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Kick")
	float KickStunTime = 4.f;

	void Kick();
	void Grapple();

	UFUNCTION(BlueprintPure, Category = "LastExit|Kick")
	float GetKickCooldownRemaining() const;

	/** Zombies and players this component's kicks have put down (server; tests). */
	UFUNCTION(BlueprintPure, Category = "LastExit|Kick")
	int32 GetKickHits() const { return KickHits; }

	/** Raises the right leg while a kick is running (called with the pose the weapon component is about to hand to the body). */
	void AddToPose(FLEWeaponBodyPose& Pose) const;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	UFUNCTION(Server, Reliable)
	void Server_Kick();

	UFUNCTION()
	void OnRep_KickSerial();

	/** Everyone but the owner: another kick has started. */
	UPROPERTY(ReplicatedUsing = OnRep_KickSerial)
	uint8 KickSerial = 0;

	/** Everyone but the owner: where the rope is fastened (zero: no rope). */
	UPROPERTY(Replicated)
	FVector_NetQuantize RopePoint = FVector::ZeroVector;

private:
	ALECharacter* GetLECharacter() const;
	bool CanAct() const;
	void ApplyKickHit();
	void FeelKick();
	/** Who stands before the boot, nearest first. */
	bool FindKickTargets(TArray<APawn*>& Targets) const;
	void UpdateRope(const FVector& Point);
	void PlayAt(USoundBase* Sound, const FVector& At, float Volume, float Pitch) const;

	double KickStart = -100.0;
	double LastServerKick = -100.0;
	int32 KickHits = 0;
	bool bRopeOut = false;
	FTimerHandle KickTimer;
	FTimerHandle FeelTimer;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Rope;
	UPROPERTY(Transient)
	TObjectPtr<USoundBase> LatchSound;
};
