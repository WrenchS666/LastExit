// LAST EXIT - project ability system component.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "LEAbilitySystemComponent.generated.h"

/**
 * Lives on ALEPlayerState (owner) with the player's ALECharacter as avatar, so attributes and granted
 * abilities survive respawns. Replication mode is Mixed (gameplay effects to the owner only, tags/cues to all).
 */
UCLASS(ClassGroup = (LastExit), meta = (BlueprintSpawnableComponent))
class LASTEXIT_API ULEAbilitySystemComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()

public:
	ULEAbilitySystemComponent();

	/** Also points the actor info at the character's full-body mesh (the first skeletal mesh found may be the FP arms). */
	virtual void InitAbilityActorInfo(AActor* InOwnerActor, AActor* InAvatarActor) override;

	virtual void NotifyAbilityActivated(const FGameplayAbilitySpecHandle Handle, UGameplayAbility* Ability) override;
	virtual void NotifyAbilityFailed(const FGameplayAbilitySpecHandle Handle, UGameplayAbility* Ability, const FGameplayTagContainer& FailureReason) override;
	virtual void NotifyAbilityEnded(FGameplayAbilitySpecHandle Handle, UGameplayAbility* Ability, bool bWasCancelled) override;

	/** True once the default abilities have been granted (server). */
	bool bDefaultAbilitiesGranted = false;
};
