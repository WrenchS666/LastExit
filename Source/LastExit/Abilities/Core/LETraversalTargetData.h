// LAST EXIT - GAS target data carrying a traversal scan from the predicting client to the server.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "Core/LETypes.h"
#include "LETraversalTargetData.generated.h"

/**
 * Sent inside FGameplayEventData::TargetData when the owning client triggers a traversal ability.
 * The server never trusts it blindly: GA_Traversal re-scans and compares before acting on it.
 */
USTRUCT()
struct LASTEXIT_API FLETraversalTargetData : public FGameplayAbilityTargetData
{
	GENERATED_BODY()

	UPROPERTY()
	FLETraversalData Traversal;

	/** Which montage variant the client chose, so both machines play the same animation. */
	UPROPERTY()
	ELETraversalSpeed Speed = ELETraversalSpeed::Run;

	/** Montage start time the client chose (distance matching). The server clamps it. */
	UPROPERTY()
	float MontageStartTime = 0.f;

	/** Client movement timestamp when the traversal was predicted (lets the server line its montage up with the moves). */
	UPROPERTY()
	float ClientTimeStamp = -1.f;

	virtual UScriptStruct* GetScriptStruct() const override { return FLETraversalTargetData::StaticStruct(); }
	virtual FString ToString() const override { return TEXT("FLETraversalTargetData"); }

	bool NetSerialize(FArchive& Ar, class UPackageMap* Map, bool& bOutSuccess);
};

template<>
struct TStructOpsTypeTraits<FLETraversalTargetData> : public TStructOpsTypeTraitsBase2<FLETraversalTargetData>
{
	enum
	{
		WithNetSerializer = true
	};
};
