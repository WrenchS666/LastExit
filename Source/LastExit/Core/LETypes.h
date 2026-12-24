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
	Traversal = 2,
	/** Climbing an ALELadder. */
	Ladder = 3,
	/** Pulled along by the grapple hook. */
	Grapple = 4
};

/** Which traversal action an obstacle supports. Chosen from obstacle height, depth and the space around it. */
UENUM(BlueprintType)
enum class ELETraversalType : uint8
{
	None,
	/** Thin obstacle 95-125 cm: hands-on vault over it. */
	Vault,
	/** Onto the top of an obstacle (up to MantleMaxHeight). */
	Mantle,
	/** Tall structure tagged Climbable (up to ClimbMaxHeight). */
	Climb,
	/** Thin obstacle 45-95 cm: hurdle over it without stopping. */
	LowVault,
	/** Thin obstacle 125-160 cm: vault with a higher arc. */
	HighVault
};

/** Animation speed bucket used to pick traversal montages (stand / walk / run variants). */
/** Orders for the AI teammate (keys 1-5). Every order ends by itself and the teammate goes back to following. */
UENUM(BlueprintType)
enum class ELECompanionOrder : uint8
{
	Follow,      // default: stays close behind the leader, sprints to keep up
	MoveHere,    // 1: goes to the point the leader looks at, waits a moment, comes back
	Hold,        // 2: holds its position for a while (or until any other order), then follows again
	Regroup,     // 3: drops everything and sprints back to the leader
	Distract,    // 4: runs to the point the leader looks at and makes noise there to pull zombies, then comes back
	Returning,   // on the way back to the leader after an order (shown on the HUD)
	Revive       // 5: runs to the leader (or another teammate) who is down and gets them back on their feet
};

UENUM(BlueprintType)
enum class ELETraversalSpeed : uint8
{
	Stand,
	Walk,
	Run
};

/** Result of an obstacle scan. Also sent client -> server (inside GAS target data) so the server can validate it. */
USTRUCT(BlueprintType)
struct FLETraversalData
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Traversal")
	ELETraversalType Type = ELETraversalType::None;

	/** Capsule-centre position at the top of the rise (above the ledge, still on the near side). Legacy path only. */
	UPROPERTY(BlueprintReadOnly, Category = "Traversal")
	FVector_NetQuantize10 RiseLocation = FVector::ZeroVector;

	/** Capsule-centre position above the far edge of the obstacle (vaults; equals RiseLocation for mantle/climb). */
	UPROPERTY(BlueprintReadOnly, Category = "Traversal")
	FVector_NetQuantize10 CrossLocation = FVector::ZeroVector;

	/** Final capsule-centre position (on top of the obstacle, or past it for a vault). */
	UPROPERTY(BlueprintReadOnly, Category = "Traversal")
	FVector_NetQuantize10 EndLocation = FVector::ZeroVector;

	/** Top edge of the near face (motion-warping target "FrontLedge"). */
	UPROPERTY(BlueprintReadOnly, Category = "Traversal")
	FVector_NetQuantize10 FrontLedgeLocation = FVector::ZeroVector;

	/** Horizontal normal of the near face (points back towards the character). */
	UPROPERTY(BlueprintReadOnly, Category = "Traversal")
	FVector_NetQuantizeNormal FrontLedgeNormal = FVector::ZeroVector;

	/** Top edge of the far face (motion-warping target "BackLedge"; vaults only). */
	UPROPERTY(BlueprintReadOnly, Category = "Traversal")
	FVector_NetQuantize10 BackLedgeLocation = FVector::ZeroVector;

	/** Ground point where a vault lands (motion-warping target "BackFloor"; vaults only). */
	UPROPERTY(BlueprintReadOnly, Category = "Traversal")
	FVector_NetQuantize10 BackFloorLocation = FVector::ZeroVector;

	/** Obstacle height above the character's feet, in cm. */
	UPROPERTY(BlueprintReadOnly, Category = "Traversal")
	float ObstacleHeight = 0.f;

	/** Obstacle depth between front and back ledge, in cm (0 when unknown / mantle). */
	UPROPERTY(BlueprintReadOnly, Category = "Traversal")
	float ObstacleDepth = 0.f;

	/** Nothing to land on right behind the obstacle (roof parapet, upper window): a vault taken at speed leaps off it. */
	UPROPERTY(BlueprintReadOnly, Category = "Traversal")
	bool bDropBehind = false;

	/** Actor being traversed. Local only: each machine fills it from its own scan; never sent over the network. */
	UPROPERTY(Transient, NotReplicated)
	TWeakObjectPtr<AActor> ObstacleActor;

	bool IsValid() const { return Type != ELETraversalType::None; }

	bool IsVaultFamily() const
	{
		return Type == ELETraversalType::Vault || Type == ELETraversalType::LowVault || Type == ELETraversalType::HighVault;
	}
};
