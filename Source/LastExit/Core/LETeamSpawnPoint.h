// LAST EXIT - player start that belongs to one team.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerStart.h"
#include "LETeamSpawnPoint.generated.h"

/**
 * Place several per team. Each team's points should be spread out: teammates are not meant to spawn
 * together, they have to find each other.
 */
UCLASS()
class LASTEXIT_API ALETeamSpawnPoint : public APlayerStart
{
	GENERATED_BODY()

public:
	ALETeamSpawnPoint(const FObjectInitializer& ObjectInitializer);

	/** 0-based team index this spawn belongs to. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Team", meta = (ClampMin = "0", ClampMax = "15"))
	int32 TeamId = 0;
};
