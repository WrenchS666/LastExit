// LAST EXIT - health and stamina (server-authoritative, replicated). Replaces the old GAS attribute set.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LEVitalsComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLEOnVitalChanged, float, NewValue, float, OldValue);

/**
 * Health and stamina of a character. Only the server changes them; owners and other players read the replicated
 * values (HUD, sprint gating on the owning client).
 *  - Stamina drains while the character really sprints (the movement component says so on the server, so a client
 *    cannot sprint for free) and regenerates otherwise.
 *  - Health: fall damage from the server's own landing simulation (ApplyFallDamage); combat will use ApplyDamage.
 */
UCLASS(ClassGroup = (LastExit), meta = (BlueprintSpawnableComponent))
class LASTEXIT_API ULEVitalsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULEVitalsComponent();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LastExit|Vitals")
	float MaxHealth = 100.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LastExit|Vitals")
	float MaxStamina = 100.f;

	/** Stamina spent per second of sprinting. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LastExit|Vitals")
	float SprintStaminaPerSecond = 22.f;

	/** Sprinting costs no stamina (stamina stays full). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Vitals")
	bool bInfiniteStamina = true;

	/** Stamina regained per second while not sprinting. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LastExit|Vitals")
	float StaminaRegenPerSecond = 12.f;

	/** A sprint can only start with at least this much stamina. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LastExit|Vitals")
	float MinStaminaToSprint = 10.f;

	/** Landings faster than this (cm/s, vertical) hurt. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LastExit|Vitals")
	float DangerousLandingSpeed = 1700.f; // same drop height as 1300 under the old gravity (impact speed x 1.3)

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LastExit|Vitals")
	float FallDamageBase = 10.f;

	/** Extra damage per cm/s above DangerousLandingSpeed. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LastExit|Vitals")
	float FallDamagePerSpeed = 0.06f;

	UFUNCTION(BlueprintPure, Category = "LastExit|Vitals")
	float GetHealth() const { return Health; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Vitals")
	float GetStamina() const { return Stamina; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Vitals")
	bool CanStartSprint() const { return Stamina >= MinStaminaToSprint; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Vitals")
	bool HasStaminaToSprint() const { return Stamina > 0.5f; }

	/** Server only. Positive Amount reduces health. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "LastExit|Vitals")
	void ApplyDamage(float Amount);

	/** Server only: back up from 0 HP with NewHealth; no damage for ProtectTime seconds (time to get away). */
	void Revive(float NewHealth, float ProtectTime);

	/** Server only: damage from a landing at ImpactSpeed (cm/s, vertical), if dangerous. Returns the damage dealt. */
	float ApplyFallDamage(float ImpactSpeed);

	UPROPERTY(BlueprintAssignable, Category = "LastExit|Vitals")
	FLEOnVitalChanged OnHealthChanged;

	UPROPERTY(BlueprintAssignable, Category = "LastExit|Vitals")
	FLEOnVitalChanged OnStaminaChanged;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(ReplicatedUsing = OnRep_Health)
	float Health = 100.f;

	UPROPERTY(ReplicatedUsing = OnRep_Stamina)
	float Stamina = 100.f;

	UFUNCTION()
	void OnRep_Health(float OldValue);

	UFUNCTION()
	void OnRep_Stamina(float OldValue);

private:
	double ProtectedUntil = -1.0;
	void SetHealth(float NewValue);
	void SetStamina(float NewValue);
};
