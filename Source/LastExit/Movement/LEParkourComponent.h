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
 * Scans in front of the character with traces and decides which traversal the obstacle supports:
 *   - below MinTraversalHeight: nothing (the capsule simply steps up)
 *   - up to VaultMaxHeight and thinner than VaultMaxDepth: Vault (over and past it, e.g. car, fence, window sill)
 *   - up to MantleMaxHeight: Mantle (onto the top, e.g. wall, container, low roof)
 *   - up to ClimbMaxHeight and tagged ClimbableTag: Climb (slower, only on obstacles marked for it)
 * Anything tagged NoParkourTag is ignored. Not every building is climbable: tall walls need explicit routes.
 *
 * Flow: the owning client scans and predicts the move, then asks the server, which re-scans and validates
 * before applying the same move. A rejected request is corrected by normal movement reconciliation.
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

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float VaultMaxHeight = 125.f;

	/** Obstacles deeper than this are mantled instead of vaulted (200 = across a car). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float VaultMaxDepth = 200.f;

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

	/** Server accepts a client request if its own scan ends within this distance of the client's. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float ServerValidationTolerance = 60.f;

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
	FLETraversalData ScanForTraversal() const;

	/** Called by the owning client (e.g. on jump). Returns true if a traversal started. */
	UFUNCTION(BlueprintCallable, Category = "LastExit|Parkour")
	bool TryTraversal();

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
	bool ExecuteTraversal(const FLETraversalData& Data);
	float GetDuration(const FLETraversalData& Data) const;
	bool IsCapsuleFree(const FVector& Location, float Radius, float HalfHeight) const;

	float LastAutoScanTime = -1.f;

	UPROPERTY(Transient)
	TObjectPtr<ACharacter> OwnerCharacter;

	UPROPERTY(Transient)
	TObjectPtr<ULECharacterMovementComponent> Movement;
};
