// LAST EXIT - shared gameplay enums and small structs.

#pragma once

#include "CoreMinimal.h"
#include "LETypes.generated.h"

LASTEXIT_API DECLARE_LOG_CATEGORY_EXTERN(LogLastExitGame, Log, All);

/** Replicated match phases. Driven only by the server (ALEGameMode), mirrored in ALEGameState. */
UENUM(BlueprintType)
enum class ELEMatchPhase : uint8
{
	WaitingForPlayers,
	Starting,
	InProgress,
	ExtractionAvailable,
	ExtractionInProgress,
	Completed
};

/** Life state of a player. Downed/Eliminated are used by the combat phase (not yet implemented). */
UENUM(BlueprintType)
enum class ELELifeState : uint8
{
	Alive,
	Downed,
	Eliminated
};

/** Custom movement modes used by ULECharacterMovementComponent (MOVE_Custom + this value). */
UENUM(BlueprintType)
enum class ELECustomMovementMode : uint8
{
	None = 0 UMETA(Hidden),
	Slide = 1,
	Traversal = 2
};

/** Which traversal action an obstacle supports. Chosen from obstacle height and depth. */
UENUM(BlueprintType)
enum class ELETraversalType : uint8
{
	None,
	Vault,
	Mantle,
	Climb
};

/** Result of an obstacle scan. Also sent client -> server so the server can validate it. */
USTRUCT(BlueprintType)
struct FLETraversalData
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Traversal")
	ELETraversalType Type = ELETraversalType::None;

	/** Capsule-centre position at the top of the rise (above the ledge, still on the near side). */
	UPROPERTY(BlueprintReadOnly, Category = "Traversal")
	FVector_NetQuantize10 RiseLocation = FVector::ZeroVector;

	/** Capsule-centre position above the far edge of the obstacle (vault only; equals RiseLocation for mantle/climb). */
	UPROPERTY(BlueprintReadOnly, Category = "Traversal")
	FVector_NetQuantize10 CrossLocation = FVector::ZeroVector;

	/** Final capsule-centre position (on top of the obstacle, or past it for a vault). */
	UPROPERTY(BlueprintReadOnly, Category = "Traversal")
	FVector_NetQuantize10 EndLocation = FVector::ZeroVector;

	/** Obstacle height above the character's feet, in cm. */
	UPROPERTY(BlueprintReadOnly, Category = "Traversal")
	float ObstacleHeight = 0.f;

	bool IsValid() const { return Type != ELETraversalType::None; }
};
