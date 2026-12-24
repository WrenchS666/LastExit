// LAST EXIT - GASP-style traversal: obstacle detection, chooser-based montage selection, warped montage, networking.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Core/LETypes.h"
#include "Engine/TimerHandle.h"
#include "LEParkourComponent.generated.h"

class ACharacter;
class UAnimMontage;
class ULECharacterMovementComponent;

/**
 * The last traversal, replicated to simulated proxies so they play the same GASP montage with the same warp targets
 * (movement itself is replicated by the CMC). Sent by the server; the owner predicted it already (COND_SkipOwner).
 */
USTRUCT()
struct FLETraversalRep
{
	GENERATED_BODY()

	UPROPERTY()
	ELETraversalType Type = ELETraversalType::None;

	UPROPERTY()
	float ObstacleHeight = 0.f;

	UPROPERTY()
	TObjectPtr<UAnimMontage> Montage = nullptr;

	UPROPERTY()
	float StartTime = 0.f;

	UPROPERTY()
	FVector_NetQuantize10 FrontLedgeLocation = FVector::ZeroVector;

	UPROPERTY()
	FVector_NetQuantizeNormal FrontLedgeNormal = FVector::ZeroVector;

	UPROPERTY()
	FVector_NetQuantize10 BackLedgeLocation = FVector::ZeroVector;

	UPROPERTY()
	FVector_NetQuantize10 BackFloorLocation = FVector::ZeroVector;

	/** Incremented per traversal so the same type twice in a row still triggers OnRep. */
	UPROPERTY()
	uint8 Counter = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLEOnParkourAction, ELETraversalType, Type, float, ObstacleHeight);

/** What the Game Animation Sample's traversal chooser picked for one obstacle. */
/** The inputs of the GASP traversal chooser (S_CHT_TraversalMontages_IN, except the pose history). */
struct FLEChooserQuery
{
	bool bHasFrontLedge = true;
	bool bHasBackLedge = false;
	bool bHasBackFloor = false;
	float ObstacleHeight = 0.f;
	float ObstacleDepth = 0.f;
	float BackLedgeHeight = 0.f;
	float DistanceToLedge = 0.f;
	float Speed = 0.f;
	FName MovementMode = TEXT("OnGround");
	FName Gait = TEXT("Run");
};

struct FLETraversalChoice
{
	UAnimMontage* Montage = nullptr;
	float StartTime = 0.f;
	/** GASP action type chosen by the table: Hurdle, Vault or Mantle. */
	FString ActionType;
};

/**
 * Traversal in the Game Animation Sample's way, on generic level geometry:
 *  1. Obstacle detection (ScanForTraversal): one scan on input or when a sprint bumps into something, never per
 *     frame. It measures the facing wall, the obstacle height above the feet, the top surface (walkable), the depth
 *     (probes across the top to the far edge), the tallest point crossed, the far face (BackLedge), the landing ground
 *     (BackFloor), the reach distance to the ledge and free capsule space at every key point. GASP itself only works
 *     on special "LevelBlock_Traversable" actors with authored ledge splines; this scan gives the same ledge data for
 *     any mesh (merged buildings, pack props), so the city needs no special actors. Anything tagged NoParkourTag is
 *     ignored; only Climbable-tagged walls may be climbed above MantleMaxHeight.
 *  2. Animation selection (ChooseTraversalMontage): the sample's chooser table CHT_TraversalMontages_CMC, fed with
 *     the sample's input struct (ledges, height, depth, back-ledge height, distance to the ledge, speed, gait,
 *     movement mode and the Anim Blueprint's pose history). Its pose-match column picks the montage and the start
 *     time that best continue the current pose; it also outputs the GASP action type (Hurdle / Vault / Mantle).
 *  3. Execution (StartTraversal): motion-warping targets FrontLedge / BackLedge / BackFloor are placed on the measured
 *     geometry, the montage plays with root motion and the movement component runs it in Flying mode.
 *  4. Multiplayer: the owning client predicts it and sends Server_RequestTraversal; the server re-scans and rejects a
 *     request that does not match its own world (no client-authoritative trust, unlike the sample), lines the start
 *     up with the client's move stream and replicates the montage/warp targets to simulated proxies (LastTraversal).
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

	/**
	 * Extra reach on the ground at sprint speed (scales in above 300 cm/s). A sprinting player presses jump earlier; without
	 * this the press becomes a jump into the obstacle's side.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float SprintExtraReach = 75.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float MinTraversalHeight = 45.f;

	/** In the air (a running jump at a window), obstacles only this far above the feet are still vaulted. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float AirMinTraversalHeight = 15.f;

	/** Thin obstacles up to this height are hurdled (LowVault). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float LowVaultMaxHeight = 95.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float VaultMaxHeight = 125.f;

	/** Thin obstacles up to this height still get a (high) vault; taller ones are mantled. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float HighVaultMaxHeight = 160.f;

	/**
	 * Obstacles deeper than this are mantled instead of vaulted. Matches the Game Animation Sample's traversal chooser:
	 * it hurdles/vaults obstacles thinner than 60 cm and mantles onto anything deeper.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float VaultMaxDepth = 65.f;

	/** How far along the top a mantle measures the obstacle's depth (the GASP chooser needs depth >= 60 for mantles). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float MantleDepthProbe = 300.f;

	/** Parts of a vaultable obstacle may rise this much above VaultMaxHeight (e.g. a car cabin); the path clears them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float VaultCrossExtraHeight = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float MantleMaxHeight = 210.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float ClimbMaxHeight = 265.f; // tallest GASP traversal animation (Climb_Start 2.5 m)

	/** Looking up at least this many degrees climbs onto Climbable ledges (sills) instead of vaulting through them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float LookUpClimbPitch = 20.f;

	/**
	 * Standing in a window opening, look up + jump climbs to the next sill one floor up (FacadeClimbMaxHeight).
	 * Off: windows are entered and stood in, but a facade is not climbed window to window.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	bool bAllowFacadeClimb = false;

	/** Standing in a window opening, the next sill up a Climbable facade can be this high (one floor). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float FacadeClimbMaxHeight = 360.f;

	/**
	 * Pressing jump while standing only vaults or mantles obstacles up to this height; anything taller is a normal jump
	 * and is mantled in the air if the hands can reach it (THE FINALS: no climbing a wall from a standstill).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float GroundTraversalMaxHeight = 160.f;

	/** In the air, a ledge can be caught up to this far above the feet (arms' reach). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float AirReachHeight = 225.f;

	/** Narrowest Climbable ledge (window sill, AC unit) that can be stood on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float MinLedgeDepth = 20.f;

	/** Standing in a window opening, the scan for the next sill starts this far (plus the radius) outside the facade. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float FacadePullBack = 25.f;

	/** Seconds after pressing jump during which the jump button keeps catching Climbable ledges in the air. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float AirCatchWindow = 0.9f;

	/** Clearance above the obstacle top while crossing it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float TopClearance = 8.f;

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

	/**
	 * Sprinting into a traversable obstacle vaults/mantles it automatically (no jump press needed). Off: as in
	 * THE FINALS, sprint only runs; jump vaults or mantles, and pushing forward in the air catches ledges.
	 * (Sprinting along a roof into its parapet must not throw the player over it.)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	bool bAutoTraverseWhenSprinting = false;

	/** In the air, pushing forward into a wall mantles/climbs any reachable ledge (no jump press needed). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	bool bAirMantleOnForward = true;

	/** Only tagged (Climbable) geometry may be climbed above MantleMaxHeight. Off: any ledge in reach (THE FINALS). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	bool bRequireClimbableTagForClimb = false;

	/** Minimum seconds between automatic traversal scans triggered by bumping into geometry. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour")
	float AutoTraverseScanInterval = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Debug")
	bool bDrawDebug = false;

	/** Traversal chooser (GASP CHT_TraversalMontages_CMC). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour|Animation")
	TSoftObjectPtr<UObject> TraversalChooser;

	/** The table and its two parameter types, held while this component lives. */
	UPROPERTY(Transient)
	TObjectPtr<UObject> LoadedChooser;

	UPROPERTY(Transient)
	TObjectPtr<UScriptStruct> ChooserInType;

	UPROPERTY(Transient)
	TObjectPtr<UScriptStruct> ChooserOutType;

	/** Seconds of montage played after the last warp window before normal movement resumes (vaults/hurdles). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour|Animation")
	float PostTraversalTime = 0.1f;

	/**
	 * Playback speed of the traversal animations. The sample's clips are paced for a third-person adventure (a hurdle
	 * takes ~1.4 s); a shooter needs the body over the obstacle and running again. Fixed per type, so the owning
	 * client, the server and the proxies all play the same rate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour|Animation", meta = (ClampMin = "0.5", ClampMax = "3"))
	float VaultPlayRate = 1.9f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour|Animation", meta = (ClampMin = "0.5", ClampMax = "3"))
	float MantlePlayRate = 2.1f;

	float GetTraversalPlayRate(ELETraversalType Type) const;

	/** Extra seconds past the montage length before a stuck traversal is force-ended. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Parkour|Animation")
	float SafetyTimeoutPadding = 0.5f;

	/** Fires on every machine (owner, server, simulated proxies) when a traversal starts. */
	UPROPERTY(BlueprintAssignable, Category = "LastExit|Parkour")
	FLEOnParkourAction OnParkourAction;

	/** Scans the obstacle in front of the character. Pure query, no side effects. */
	UFUNCTION(BlueprintCallable, Category = "LastExit|Parkour")
	FLETraversalData ScanForTraversal() const { return ScanForTraversalWithReach(0.f); }

	/** Scan with extra reach (server validation). */
	FLETraversalData ScanForTraversalWithReach(float ExtraReach) const;

	/**
	 * Owning client (jump input, sprinting into an obstacle): scan, choose, predict and send. True if one started.
	 * bAutomatic (ledge catch in the air): leaves a ledge alone that the jump clears by itself.
	 */
	UFUNCTION(BlueprintCallable, Category = "LastExit|Parkour")
	bool TryTraversal(bool bAutomatic = false);

	/** The ledge of the running traversal, on every machine (hands go onto it). Serial changes with every traversal. */
	bool GetActiveLedge(FVector& OutLocation, FVector& OutNormal, ELETraversalType& OutType, int32& OutSerial) const;

	/** Evaluates the GASP traversal chooser for a scan. False when the table has no animation for it. */
	bool ChooseTraversalMontage(const FLETraversalData& Data, FLETraversalChoice& OutChoice) const;

	/** Evaluates the GASP traversal chooser with explicit inputs (and this character's pose history). */
	bool EvaluateTraversalChooser(const FLEChooserQuery& Query, FLETraversalChoice& OutChoice) const;

	/** Debug (le.Debug.ChooserSweep): evaluates the chooser over a grid of inputs and logs what answers. */
	void DebugChooserSweep() const;

	/** A downed player (0 HP) cannot vault, mantle or climb. */
	bool IsOwnerDowned() const;

	/** Server: re-scans and checks that a client's traversal matches. OutServerData is the server's own scan. */
	bool ValidateTraversalRequest(const FLETraversalData& ClientData, FLETraversalData& OutServerData) const;

	/** True from the start of a traversal until its montage hands control back to normal movement. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Parkour")
	bool IsDoingTraversal() const { return bTraversalActive; }

	/** Type of the running (or last) traversal. */
	ELETraversalType GetCurrentTraversalType() const { return CurrentType; }

	/** Called by the character when its movement is blocked. Auto-traverses while sprinting (owning client only). */
	void NotifyMovementBlocked(const FHitResult& Impact);

	/** Test driver: asks the server for a mantle onto a ledge that does not exist (it must be rejected). */
	void DebugSendFakeTraversal();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static const FName FrontLedgeName;
	static const FName BackLedgeName;
	static const FName BackFloorName;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(Server, Reliable)
	void Server_RequestTraversal(const FLETraversalData& ClientData, UAnimMontage* Montage, float StartTime, float ClientTimeStamp);

	UFUNCTION()
	void OnRep_LastTraversal();

	UPROPERTY(ReplicatedUsing = OnRep_LastTraversal)
	FLETraversalRep LastTraversal;

private:
	bool StartTraversal(const FLETraversalData& Data, UAnimMontage* Montage, float StartTime, float ClientTimeStamp);
	void EndTraversal(bool bCancelled);
	void NotifyTraversalStarted(const FLETraversalData& Data, UAnimMontage* Montage, float StartTime);
	void ApplyWarpTargets(UAnimMontage* Montage, const FLETraversalData& Data) const;
	void ClearWarpTargets() const;
	bool IsAllowedTraversalMontage(const UAnimMontage* Montage) const;
	bool IsCapsuleFree(const FVector& Location, float Radius, float HalfHeight) const;
	class UAnimInstance* GetAnimInstance() const;

	void OnMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted);
	UFUNCTION()
	void OnMovementTraversalFinished();
	void OnSafetyTimeout();

	/** True when the flight as it is goes over the obstacle (or onto it with the small air step). */
	bool WillFlyOver(const FLETraversalData& Data) const;

	FVector HandLedge = FVector::ZeroVector;
	FVector HandLedgeNormal = FVector::ZeroVector;
	ELETraversalType HandLedgeType = ELETraversalType::None;
	int32 HandLedgeSerial = 0;
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> HandLedgeMontage;

	float LastAutoScanTime = -1.f;
	/** Unbroken glass near the last scan: ignored by its traces and clearance checks. */
	mutable TArray<TWeakObjectPtr<AActor>> ScanIgnoredGlass;
	bool bTraversalActive = false;
	bool bEndInFalling = false;
	ELETraversalType CurrentType = ELETraversalType::None;
	FTimerHandle SafetyTimer;

	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> CurrentMontage;

	UPROPERTY(Transient)
	TObjectPtr<ACharacter> OwnerCharacter;

	UPROPERTY(Transient)
	TObjectPtr<ULECharacterMovementComponent> Movement;
};
