// LAST EXIT - base gameplay ability.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "LEGameplayAbility.generated.h"

class ALECharacter;
class ULECharacterMovementComponent;
class ULEParkourComponent;
class ULEAbilitySystemComponent;

/** Input slots used with UAbilitySystemComponent::AbilityLocalInputPressed/Released. */
UENUM(BlueprintType)
enum class ELEAbilityInputID : uint8
{
	None = 0,
	Jump,
	Sprint,
	Crouch,
	Interact
};

/**
 * Base for every LAST EXIT ability: instanced per actor, locally predicted by default, blocked while
 * dead or downed. Abilities are granted once on the player state's ASC (see ALECharacter::InitAbilitySystem).
 */
UCLASS(Abstract)
class LASTEXIT_API ULEGameplayAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	ULEGameplayAbility();

	/** Input slot that activates this ability (None = activated by event/tag only). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LastExit|Input")
	ELEAbilityInputID InputID = ELEAbilityInputID::None;

protected:
	ALECharacter* GetLECharacter() const;
	ULECharacterMovementComponent* GetLEMovement() const;
	ULEParkourComponent* GetParkour() const;

	/** Ends the ability from a task callback (uses the current activation). */
	void EndSelf(bool bWasCancelled = false);
};
