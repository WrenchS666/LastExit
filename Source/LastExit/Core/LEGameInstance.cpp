#include "Core/LEGameInstance.h"

#include "AbilitySystemGlobals.h"

void ULEGameInstance::Init()
{
	Super::Init();
	// Required once before abilities use target data / gameplay cues.
	if (!UAbilitySystemGlobals::Get().IsAbilitySystemGlobalsInitialized())
	{
		UAbilitySystemGlobals::Get().InitGlobalData();
	}
}
