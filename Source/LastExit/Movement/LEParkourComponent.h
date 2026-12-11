// LAST EXIT - obstacle detection and traversal requests (vault / mantle / climb).

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Core/LETypes.h"
#include "LEParkourComponent.generated.h"

class ACharacter;
class ULECharacterMovementComponent;

/** Replicated to simulated proxies so they can play traversal animations. Movement itself is replicated by the CMC. */
USTRUCT()
struct FLETraversalRep
{
	GENERATED_BODY()

	UPROPERTY()
	ELETraversalType Type = ELETraversalType::None;

	UPROPERTY()
	float ObstacleHeight = 0.f;

	/** Incremented per traversal so the same type twice in a row still triggers OnRep. */
	UPROPERTY()
	uint8 Counter = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLEOnParkourAction, ELETraversalType, Type, float, ObstacleHeight);

/**
 * Obstacle detection for the traversal abilities. One scan (only on input or on bumping into something while
 * sprinting, never per frame) measures the obstacle and the space around it:
 *   - facing wall within reach, its height above the feet and its top surface (must be walkable)
 *   - depth (probes across the top until the far edge), the tallest point crossed and the far face (BackLedge)
 *   - landing ground behind it (BackFloor) and free capsule space at every key point (rise, cross, landing / top)
 * and classifies it:
 *   - < MinTraversalHeight: nothing (the capsule simply steps up)
 *   - thin (<= VaultMaxDepth) with free landing behind: LowVault (<= LowVaultMaxHeight), Vault (<= VaultMaxHeight),
 *     HighVault (<= HighVaultMaxHeight)
 *   - otherwise, with room on top: Mantle (<= MantleMaxHeight) or Climb (<= ClimbMaxHeight, tagged ClimbableTag only)
 * Anything tagged NoParkourTag is ignored. Not every building is climbable: tall walls need explicit routes.
 *
 * TryTraversal sends the result to the matching GAS ability (Event.Traversal.*) with the scan as target data;
 * the server re-scans (ValidateTraversalRequest) before it accepts. Pawns without an ability system use the
 * legacy RPC path (Server_RequestTraversal).
 */
UCLASS(ClassGroup = (LastExit), meta = (BlueprintSpawnableComponent))
class LASTEXIT_API ULEParkourComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULEParkourComponent();

	// ---------- Heights / distances (cm) ----------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float ReachDistance = 85.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float MinTraversalHeight = 45.f;

	/** Thin obstacles up to this height are hurdled (LowVault). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float LowVaultMaxHeight = 95.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float VaultMaxHeight = 125.f;

	/** Thin obstacles up to this height still get a (high) vault; taller ones are mantled. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float HighVaultMaxHeight = 160.f;

	/**
	 * Obstacles deeper than this are mantled instead of vaulted. The vault animations are authored for thin
	 * obstacles (walls, rails, car bonnets); deeper ones (whole cars, containers) are climbed onto and run across.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float VaultMaxDepth = 110.f;

	/** Parts of a vaultable obstacle may rise this much above VaultMaxHeight (e.g. a car cabin); the path clears them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float VaultCrossExtraHeight = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float MantleMaxHeight = 210.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float ClimbMaxHeight = 320.f;

	/** Clearance above the obstacle top while crossing it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float TopClearance = 8.f;

	// ---------- Timing (seconds) ----------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float VaultDuration = 0.55f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float MantleBaseDuration = 0.55f;

	/** Extra mantle/climb time per metre of height. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float DurationPerMeter = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float ClimbDurationMultiplier = 1.6f;

	// ---------- Rules ----------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	FName ClimbableTag = TEXT("Climbable");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	FName NoParkourTag = TEXT("NoParkour");

	/** Server accepts a client request if its own scan finds the same ledge within this distance of the client's. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float ServerValidationTolerance = 60.f;

	/** The server scans this much further than ReachDistance when validating (its copy of the pawn may lag behind). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float ServerExtraReach = 120.f;

	/** Automatically vault/mantle when jump is pressed in front of a valid obstacle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	bool bTraverseOnJump = true;

	/** Sprinting into a traversable obstacle vaults/mantles it automatically (no jump press needed). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	bool bAutoTraverseWhenSprinting = true;

	/** Minimum seconds between automatic traversal scans triggered by bumping into geometry. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float AutoTraverseScanInterval = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Debug")
	bool bDrawDebug = false;

	/** Fires on every machine (owner, server, simulated proxies) when a traversal starts. Hook animations here. */
	UPROPERTY(BlueprintAssignable, Category = "LastExit|Parkour")
	FLEOnParkourAction OnParkourAction;

	/** Scans the obstacle in front of the character. Pure query, no side effects. */
	UFUNCTION(BlueprintCallable, Category = "LastExit|Parkour")
	FLETraversalData ScanForTraversal() const { return ScanForTraversalWithReach(0.f); }

	/** Scan with extra reach (server validation). */
	FLETraversalData ScanForTraversalWithReach(float ExtraReach) const;

	/** Called by the owning client (jump input, sprinting into an obstacle). Returns true if a traversal ability started. */
	UFUNCTION(BlueprintCallable, Category = "LastExit|Parkour")
	bool TryTraversal();

	/** Server: re-scans and checks that a client's traversal matches. OutServerData is the server's own scan. */
	bool ValidateTraversalRequest(const FLETraversalData& ClientData, FLETraversalData& OutServerData) const;

	/** Called by the traversal abilities when a traversal starts (replicates the event to simulated proxies). */
	void NotifyTraversalStarted(const FLETraversalData& Data);

	/** Procedural root-motion-source traversal (fallback when no montage is available). */
	bool ExecuteLegacyTraversal(const FLETraversalData& Data);

	/** Called by the character when its movement is blocked. Auto-traverses while sprinting (owning client only). */
	void NotifyMovementBlocked(const FHitResult& Impact);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;

	UFUNCTION(Server, Reliable)
	void Server_RequestTraversal(const FLETraversalData& ClientData);

	UFUNCTION()
	void OnRep_LastTraversal();

	UPROPERTY(ReplicatedUsing = OnRep_LastTraversal)
	FLETraversalRep LastTraversal;

private:
	float GetDuration(const FLETraversalData& Data) const;
	bool SendTraversalEvent(const FLETraversalData& Data);
	bool IsCapsuleFree(const FVector& Location, float Radius, float HalfHeight) const;

	float LastAutoScanTime = -1.f;

	UPROPERTY(Transient)
	TObjectPtr<ACharacter> OwnerCharacter;

	UPROPERTY(Transient)
	TObjectPtr<ULECharacterMovementComponent> Movement;
};
