// LAST EXIT - locomotion abilities: sprint, jump, crouch, slide.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/Core/LEGameplayAbility.h"
#include "LEMovementAbilities.generated.h"

class UAnimMontage;

/**
 * GA_Sprint (Shift, hold). Predicted: the owning client sets the CMC sprint flag, which travels in saved moves.
 * The server spends stamina (GE_LE_StaminaCost) only while the character is actually sprinting; the ability ends
 * on release or when stamina runs out. Blocked while sliding, traversing or recovering from a fall; cancels crouch.
 */
UCLASS()
class LASTEXIT_API ULEGA_Sprint : public ULEGameplayAbility
{
	GENERATED_BODY()

public:
	ULEGA_Sprint();

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Sprint")
	float MinStaminaToStart = 10.f;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Sprint")
	float StaminaCostPerSecond = 22.f;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Sprint")
	float CostInterval = 0.25f;

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	UFUNCTION()
	void OnInputReleased(float TimeHeld);

	UFUNCTION()
	void OnStaminaDepleted(bool bMatchesComparison, float CurrentValue);

	void ApplyStaminaCost();

	FTimerHandle CostTimer;
};

/**
 * GA_Jump (Space when no traversal is possible). Predicted through the CMC jump flag. Active while airborne
 * (State.Movement.Jumping); cancels slide (slide-jump). Space in front of an obstacle triggers a traversal
 * ability instead (see ULEParkourComponent::TryTraversal).
 */
UCLASS()
class LASTEXIT_API ULEGA_Jump : public ULEGameplayAbility
{
	GENERATED_BODY()

public:
	ULEGA_Jump();

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	UFUNCTION()
	void OnInputReleased(float TimeHeld);

	UFUNCTION()
	void OnAirborneCheck();

	UFUNCTION()
	void OnLanded(const FHitResult& Hit);
};

/** GA_Crouch (Ctrl/C, hold) when a slide is not possible. Predicted through the CMC crouch flag. */
UCLASS()
class LASTEXIT_API ULEGA_Crouch : public ULEGameplayAbility
{
	GENERATED_BODY()

public:
	ULEGA_Crouch();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	UFUNCTION()
	void OnInputReleased(float TimeHeld);
};

/**
 * GA_Slide (Ctrl/C while moving fast). Granted before GA_Crouch on the same input, so a fast press slides and a slow
 * press crouches. Cancels sprint. The CMC slide flag drives the predicted slide physics; the ability owns the rules
 * (activation, cancel/block), the enter/loop/exit montages, and what happens afterwards (crouch if still held,
 * sprint again if Shift is still held).
 */
UCLASS()
class LASTEXIT_API ULEGA_Slide : public ULEGameplayAbility
{
	GENERATED_BODY()

public:
	ULEGA_Slide();

	/** The server accepts a client's slide down to this fraction of the slide entry speed (latency tolerance). */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Slide")
	float ServerSpeedTolerance = 0.8f;

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	UFUNCTION()
	void OnInputReleased(float TimeHeld);

	UFUNCTION()
	void OnSlideStateChanged(bool bIsSliding);

	UFUNCTION()
	void OnStartTimeout();

	UFUNCTION()
	void OnEnterMontageDone();

	UFUNCTION()
	void OnLoopMontageDone();

	void PlayLoop();

	bool bSlideStarted = false;
};
