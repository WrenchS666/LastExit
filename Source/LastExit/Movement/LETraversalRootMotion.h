// LAST EXIT - root-motion source that moves the capsule along a short waypoint path (vault/mantle/climb).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/RootMotionSource.h"
#include "LETraversalRootMotion.generated.h"

/**
 * Like FRootMotionSource_MoveToForce, but the path is a polyline of waypoints with their own time fractions.
 * Everything it needs is plain data, so it net-serializes cleanly with the character movement root-motion
 * replication (no UObject curve).
 */
USTRUCT()
struct LASTEXIT_API FLERootMotionSource_Traversal : public FRootMotionSource
{
	GENERATED_BODY()

	FLERootMotionSource_Traversal();
	virtual ~FLERootMotionSource_Traversal() override {}

	/** World-space capsule-centre waypoints; first is the start, last is the end. */
	UPROPERTY()
	TArray<FVector_NetQuantize10> Points;

	/** Normalised time (0..1) at which each waypoint is reached; same length as Points, ascending. */
	UPROPERTY()
	TArray<float> Fractions;

	FVector Evaluate(float Fraction) const;

	virtual FRootMotionSource* Clone() const override;
	virtual bool Matches(const FRootMotionSource* Other) const override;
	virtual bool MatchesAndHasSameState(const FRootMotionSource* Other) const override;
	virtual bool UpdateStateFrom(const FRootMotionSource* SourceToTakeStateFrom, bool bMarkForSimulatedCatchup = false) override;
	virtual void PrepareRootMotion(float SimulationTime, float MovementTickTime, const ACharacter& Character, const UCharacterMovementComponent& MoveComponent) override;
	virtual bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess) override;
	virtual UScriptStruct* GetScriptStruct() const override;
	virtual FString ToSimpleString() const override;
};

template<>
struct TStructOpsTypeTraits<FLERootMotionSource_Traversal> : public TStructOpsTypeTraitsBase2<FLERootMotionSource_Traversal>
{
	enum
	{
		WithNetSerializer = true,
		WithCopy = true
	};
};
