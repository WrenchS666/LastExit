// LAST EXIT - the local player logs in with the callsign from the settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/LocalPlayer.h"
#include "LELocalPlayer.generated.h"

UCLASS()
class LASTEXIT_API ULELocalPlayer : public ULocalPlayer
{
	GENERATED_BODY()

public:
	virtual FString GetNickname() const override;
};
