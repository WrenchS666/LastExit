// LAST EXIT - game instance.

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
