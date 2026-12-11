// LAST EXIT - game instance (initialises the Gameplay Ability System globals).

#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "LEGameInstance.generated.h"

UCLASS()
class LASTEXIT_API ULEGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	virtual void Init() override;
};
