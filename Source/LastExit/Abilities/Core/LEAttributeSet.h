// LAST EXIT - character attributes (health, stamina).

#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "LEAttributeSet.generated.h"

#define LE_ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)

/**
 * Health is reduced by dangerous falls (GE_LE_FallDamage); combat will use it later.
 * Stamina is spent while sprinting (GE_LE_StaminaCost) and refilled by GE_LE_StaminaRegen.
 */
UCLASS()
class LASTEXIT_API ULEAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	ULEAttributeSet();

	UPROPERTY(BlueprintReadOnly, Category = "LastExit|Attributes", ReplicatedUsing = OnRep_Health)
	FGameplayAttributeData Health;
	LE_ATTRIBUTE_ACCESSORS(ULEAttributeSet, Health)

	UPROPERTY(BlueprintReadOnly, Category = "LastExit|Attributes", ReplicatedUsing = OnRep_MaxHealth)
	FGameplayAttributeData MaxHealth;
	LE_ATTRIBUTE_ACCESSORS(ULEAttributeSet, MaxHealth)

	UPROPERTY(BlueprintReadOnly, Category = "LastExit|Attributes", ReplicatedUsing = OnRep_Stamina)
	FGameplayAttributeData Stamina;
	LE_ATTRIBUTE_ACCESSORS(ULEAttributeSet, Stamina)

	UPROPERTY(BlueprintReadOnly, Category = "LastExit|Attributes", ReplicatedUsing = OnRep_MaxStamina)
	FGameplayAttributeData MaxStamina;
	LE_ATTRIBUTE_ACCESSORS(ULEAttributeSet, MaxStamina)

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;

protected:
	UFUNCTION()
	void OnRep_Health(const FGameplayAttributeData& OldValue);

	UFUNCTION()
	void OnRep_MaxHealth(const FGameplayAttributeData& OldValue);

	UFUNCTION()
	void OnRep_Stamina(const FGameplayAttributeData& OldValue);

	UFUNCTION()
	void OnRep_MaxStamina(const FGameplayAttributeData& OldValue);

private:
	void Clamp(const FGameplayAttribute& Attribute, float& NewValue) const;
};
