// LAST EXIT - which animation montages the movement abilities play.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Core/LETypes.h"
#include "LETraversalAnimSet.generated.h"

class UAnimMontage;
class ACharacter;

/** Stand / walk / run variants of one traversal animation. */
USTRUCT(BlueprintType)
struct FLESpeedMontages
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
	TSoftObjectPtr<UAnimMontage> Stand;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
	TSoftObjectPtr<UAnimMontage> Walk;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
	TSoftObjectPtr<UAnimMontage> Run;

	const TSoftObjectPtr<UAnimMontage>& Get(ELETraversalSpeed Speed) const;
};

/**
 * Animation set for the GAS movement abilities. The C++ defaults point at the Game Animation Sample
 * traversal montages (UEFN mannequin skeleton, compatible with SK_Mannequin) and at montages created by
 * Tools/setup_parkour_animation.py. Create a data asset of this class to override any entry.
 * Missing entries are allowed: traversal falls back to the procedural root-motion path, the others skip the montage.
 */
UCLASS(BlueprintType)
class LASTEXIT_API ULETraversalAnimSet : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	ULETraversalAnimSet();

	// ---- Traversal (montages must contain a "FrontLedge" motion-warping window) ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traversal")
	FLESpeedMontages LowVault;

	/** Defaults to the hurdle montages warped to the obstacle (the GASP vault montages end in a long drop). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traversal")
	FLESpeedMontages Vault;

	/** No dedicated asset exists: defaults to the hurdle montages, warped higher. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traversal")
	FLESpeedMontages HighVault;

	/** Mantle animation authored for ~1 m ledges. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traversal")
	FLESpeedMontages Mantle;

	/** Used for mantles at or above HighMantleMinHeight (authored for ~2.5 m ledges). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traversal")
	FLESpeedMontages HighMantle;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traversal")
	FLESpeedMontages Climb;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traversal")
	float HighMantleMinHeight = 150.f;

	// ---- Slide (root motion disabled on the source sequences; the movement component moves the capsule) ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slide")
	TSoftObjectPtr<UAnimMontage> SlideEnter;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slide")
	TSoftObjectPtr<UAnimMontage> SlideLoop;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slide")
	TSoftObjectPtr<UAnimMontage> SlideExit;

	// ---- Landing ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Landing")
	TSoftObjectPtr<UAnimMontage> LandLightMoving;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Landing")
	TSoftObjectPtr<UAnimMontage> LandLightStanding;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Landing")
	TSoftObjectPtr<UAnimMontage> LandHeavyMoving;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Landing")
	TSoftObjectPtr<UAnimMontage> LandHeavyStanding;

	/** Dangerous fall while moving: roll (keeps root motion). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Landing")
	TSoftObjectPtr<UAnimMontage> FallRecoveryRoll;

	/** Dangerous fall while (nearly) standing still. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Landing")
	TSoftObjectPtr<UAnimMontage> FallRecoveryStumble;

	/** The set used when no asset is assigned (class defaults). */
	static const ULETraversalAnimSet* Get();

	/** Montage for a traversal, or null when none is available. */
	UAnimMontage* GetTraversalMontage(ELETraversalType Type, ELETraversalSpeed Speed, float ObstacleHeight) const;

	/** Synchronously loads every referenced montage once and keeps them alive via OutLoaded. */
	void PreloadAll(TArray<TObjectPtr<UObject>>& OutLoaded) const;

	/** Resolves a soft montage reference (already loaded after PreloadAll). */
	static UAnimMontage* Resolve(const TSoftObjectPtr<UAnimMontage>& Ref);

	/** Speed bucket from horizontal speed. */
	static ELETraversalSpeed SpeedFromVelocity(float Speed2D);
};
