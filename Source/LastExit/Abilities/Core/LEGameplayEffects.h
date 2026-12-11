// LAST EXIT - gameplay effects defined in C++ (no asset setup needed; Blueprint children can override values).

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "LEGameplayEffects.generated.h"

/** Infinite, periodic: +StaminaPerPeriod every 0.25 s (12/s by default). Applied once when the ASC is initialised. */
UCLASS()
class LASTEXIT_API ULEGE_StaminaRegen : public UGameplayEffect
{
	GENERATED_BODY()

public:
	ULEGE_StaminaRegen();
};

/** Instant stamina change; magnitude from SetByCaller.Stamina (negative = cost). Applied by GA_Sprint while sprinting. */
UCLASS()
class LASTEXIT_API ULEGE_StaminaCost : public UGameplayEffect
{
	GENERATED_BODY()

public:
	ULEGE_StaminaCost();
};

/** Instant health change; magnitude from SetByCaller.Damage (negative = damage). Applied by GA_FallRecovery on the server. */
UCLASS()
class LASTEXIT_API ULEGE_FallDamage : public UGameplayEffect
{
	GENERATED_BODY()

public:
	ULEGE_FallDamage();
};
