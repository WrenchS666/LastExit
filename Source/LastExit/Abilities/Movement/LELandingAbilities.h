// LAST EXIT - landing reactions: GA_Landing (light / heavy) and GA_FallRecovery (dangerous falls).

#pragma once

#include "CoreMinimal.h"
#include "Abilities/Core/LEGameplayAbility.h"
#include "LELandingAbilities.generated.h"

class UAnimMontage;

/**
 * Both abilities are triggered by Event.Movement.LandingImpact, which the owning client sends from
 * ALECharacter::Landed with the downward impact speed as EventMagnitude (locally predicted, activated on the server
 * through the normal GAS RPC). Each one only responds to its own speed band.
 */
UCLASS(Abstract)
class LASTEXIT_API ULEGA_LandingBase : public ULEGameplayAbility
{
	GENERATED_BODY()

public:
	ULEGA_LandingBase();

	/** Landings slower than this are ignored (normal steps, short hops). */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Landing")
	float LightLandingSpeed = 450.f;

	/** At or above: heavy landing (matches the movement component's HardLandingSpeed). */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Landing")
	float HeavyLandingSpeed = 900.f;

	/** At or above: dangerous landing -> fall recovery + damage. ~1300 cm/s is a fall of about 8.5 m. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Landing")
	float DangerousLandingSpeed = 1300.f;

	/** Horizontal speed above which the "moving" variants play. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Landing")
	float MovingSpeed = 200.f;

protected:
	virtual bool ShouldAbilityRespondToEvent(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayEventData* Payload) const override;
	virtual bool RespondsToImpact(float ImpactSpeed) const { return false; }

	/** Plays Montage (if any); ends the ability when it blends out or after MinDuration, whichever is later. */
	void PlayReaction(UAnimMontage* Montage, float MinDuration);

	UFUNCTION()
	void OnReactionMontageDone();

	UFUNCTION()
	void OnMinDurationElapsed();

	bool bMontageDone = false;
	bool bMinDurationDone = false;
};

/** Light and heavy landings. Heavy landings add State.Movement.Landing (blocks jump/slide/traversal) for the recovery time. */
UCLASS()
class LASTEXIT_API ULEGA_Landing : public ULEGA_LandingBase
{
	GENERATED_BODY()

public:
	ULEGA_Landing();

	/** Light landings while moving are left to the locomotion blueprint's own land state; this plays one only when standing. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Landing")
	bool bPlayLightMontageWhenMoving = false;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	virtual bool RespondsToImpact(float ImpactSpeed) const override;

	bool bAddedHeavyTag = false;
};

/** Dangerous falls: roll (moving) or stumble (standing) and State.Movement.Recovering. Damage settings are read by the server in ALECharacter::Landed. */
UCLASS()
class LASTEXIT_API ULEGA_FallRecovery : public ULEGA_LandingBase
{
	GENERATED_BODY()

public:
	ULEGA_FallRecovery();

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Landing")
	float BaseDamage = 10.f;

	/** Extra damage per cm/s above DangerousLandingSpeed. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Landing")
	float DamagePerSpeed = 0.08f;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Landing")
	float MinRecoveryTime = 0.8f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual bool RespondsToImpact(float ImpactSpeed) const override;
};
