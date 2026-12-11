#include "Abilities/Core/LEGameplayEffects.h"

#include "Abilities/Core/LEAttributeSet.h"
#include "Abilities/Core/LEGameplayTags.h"

ULEGE_StaminaRegen::ULEGE_StaminaRegen()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	Period = FScalableFloat(0.25f);
	bExecutePeriodicEffectOnApplication = false;

	FGameplayModifierInfo Regen;
	Regen.Attribute = ULEAttributeSet::GetStaminaAttribute();
	Regen.ModifierOp = EGameplayModOp::Additive;
	Regen.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(3.f));
	Modifiers.Add(Regen);
}

ULEGE_StaminaCost::ULEGE_StaminaCost()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;

	FSetByCallerFloat ByCaller;
	ByCaller.DataTag = LETags::SetByCaller_Stamina;

	FGameplayModifierInfo Cost;
	Cost.Attribute = ULEAttributeSet::GetStaminaAttribute();
	Cost.ModifierOp = EGameplayModOp::Additive;
	Cost.ModifierMagnitude = FGameplayEffectModifierMagnitude(ByCaller);
	Modifiers.Add(Cost);
}

ULEGE_FallDamage::ULEGE_FallDamage()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;

	FSetByCallerFloat ByCaller;
	ByCaller.DataTag = LETags::SetByCaller_Damage;

	FGameplayModifierInfo Damage;
	Damage.Attribute = ULEAttributeSet::GetHealthAttribute();
	Damage.ModifierOp = EGameplayModOp::Additive;
	Damage.ModifierMagnitude = FGameplayEffectModifierMagnitude(ByCaller);
	Modifiers.Add(Damage);
}
