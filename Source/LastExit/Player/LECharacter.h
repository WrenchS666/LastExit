// LAST EXIT - multiplayer first-person bodycam character.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GenericTeamAgentInterface.h"
#include "Core/LETypes.h"
#include "LECharacter.generated.h"

class UCameraComponent;
class UIKRetargeter;
class USkeletalMeshComponent;
class USkeletalMesh;
class UAnimInstance;
class UInputAction;
class UInputMappingContext;
class ULEBodycamComponent;
class ULEParkourComponent;
class ULECharacterMovementComponent;
class ALEPlayerState;
class UMotionWarpingComponent;
class ULEVitalsComponent;
class ULEPistolComponent;
class ULEFlashlightComponent;
class ULEAbilityComponent;
class UAnimMontage;
class UAnimSequenceBase;
struct FInputActionValue;

/** Knock-down of a player (pistol hit): replicated so every machine plays the same fall. */
USTRUCT()
struct FLEPlayerKnockdown
{
	GENERATED_BODY()

	UPROPERTY() uint8 Serial = 0;
	/** 1 = falls backwards (hit from the front), 0 = forwards. */
	UPROPERTY() uint8 bBackwards = 0;
	/** Tenths of a second on the ground between the fall and the get-up. */
	UPROPERTY() uint8 HoldTenths = 0;
};

/**
 * Player character, animated with the Game Animation Sample (GASP) architecture.
 *
 *  - Driver mesh (GetMesh()): the sample's UEFN mannequin running its motion-matching Anim Blueprint (pose search
 *    databases picked by a chooser, pose history, trajectory, orientation/stride warping, steering, foot placement,
 *    traversal montage slot). Nobody sees it; root motion and the bodycam's head tracking use it.
 *  - Visible body (VisibleBody): the LAST EXIT player model (UE5 Manny), retargeted from the driver every frame
 *    (ULERetargetAnimInstance, the sample's RTG_UEFN_to_UE5_Mannequin). Other players see it; the owner sees its shadow.
 *  - The Anim Blueprint reads the character through the sample's BPI_SandboxCharacter_Pawn interface. A Blueprint
 *    child (BP_LE_Character) implements it with plain variables (Tools/setup_gasp_character.py) and this class fills
 *    them every frame (UpdateGASPProperties): gait, stance, movement mode, velocity, acceleration, landing...
 *  - Movement (sprint, jump, crouch, slide, traversal) is native and network-predicted in
 *    ULECharacterMovementComponent; traversal selection/execution in ULEParkourComponent (GASP chooser + montage).
 *  - Health/stamina: ULEVitalsComponent. Camera feel: ULEBodycamComponent.
 *
 * Input actions are created at runtime with sensible keyboard/mouse defaults, so the project plays
 * without any input assets. Assign InputAction / MappingContext assets in a Blueprint child to override.
 */
UCLASS()
class LASTEXIT_API ALECharacter : public ACharacter, public IGenericTeamAgentInterface
{
	GENERATED_BODY()

public:
	ALECharacter(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintPure, Category = "LastExit|Character")
	ULECharacterMovementComponent* GetLEMovement() const;

	UFUNCTION(BlueprintPure, Category = "LastExit|Character")
	ULEParkourComponent* GetParkour() const { return Parkour; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Character")
	ULEBodycamComponent* GetBodycam() const { return Bodycam; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Character")
	UCameraComponent* GetCamera() const { return Camera; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Character")
	UMotionWarpingComponent* GetMotionWarping() const { return MotionWarping; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Character")
	ULEVitalsComponent* GetVitals() const { return Vitals; }

	/** What a first spawn loads (body, animation system); the menu loads it ahead. */
	void GetHeavyAssets(TArray<FSoftObjectPath>& Out) const;

	/** The button (generator panel) E would press now. */
	class ALEButton* FindInteractTarget() const;
	/** From the player's settings. */
	void SetLookSettings(float Sensitivity, bool bInvertY) { MouseSensitivity = Sensitivity; bInvertLook = bInvertY; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Character")
	ULEPistolComponent* GetPistol() const { return Pistol; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Character")
	ULEAbilityComponent* GetAbilities() const { return Abilities; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Character")
	ULEFlashlightComponent* GetFlashlight() const { return Flashlight; }

	/** The visible player model (retargeted from the GASP driver mesh). */
	UFUNCTION(BlueprintPure, Category = "LastExit|Character")
	USkeletalMeshComponent* GetVisibleBody() const { return VisibleBody; }

	/** GASP gait of this frame: Walk, Run or Sprint. */
	const TCHAR* GetGaitName() const;

	/** GASP movement mode of this frame: OnGround, InAir, Sliding or Traversing. */
	const TCHAR* GetGASPMovementModeName() const;

	/**
	 * Test driver (development builds): presses an input exactly like the player would.
	 * Action: Jump, Sprint, Crouch. HoldTime <= 0 presses only; otherwise releases after HoldTime seconds.
	 * Used by the le.Test.* console commands for repeatable multiplayer tests (PIE clients share the process).
	 */
	void DebugPressInput(FName Action, float HoldTime);
	/** Test driver: press on the next tick (console commands run outside the world tick). */
	void QueueDebugPress(FName Action, float HoldTime) { PendingDebugPress = Action; PendingDebugHold = HoldTime; }
	void DebugReleaseInput(FName Action);

	/** True while the sprint key is held (used to resume sprinting after a slide). */
	bool IsSprintInputHeld() const { return bSprintInputHeld; }

	/** Team id from the player state, or 255 when unassigned. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Team")
	uint8 GetTeamId() const;

	/** 0 HP: the player is down (crawl speed, no sprint/jump/parkour, ignored by zombies). */
	UFUNCTION(BlueprintPure, Category = "LastExit|Vitals")
	bool IsDowned() const;

	/** Lying on the ground or getting up after a pistol hit: no moving, shooting, jumping or parkour. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Combat")
	bool IsKnockedDown() const;

	/** Downed (0 HP) or knocked down. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Combat")
	bool IsIncapacitated() const { return IsDowned() || IsKnockedDown(); }

	/** Same team, or an AI teammate and its leader / the leader's team. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Combat")
	bool IsFriendlyTo(const ALECharacter* Other) const;

	/**
	 * Server: puts the player on the ground: fall, HoldTime stunned, get up. Travel = direction of the push. False while
	 * already down, just up again (KnockdownProtection) or extracted. During a vault it happens as soon as that ends.
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "LastExit|Combat")
	bool ApplyKnockdown(FVector Travel, float HoldTime);

	/** Seconds after getting up during which a player cannot be knocked down again. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Combat")
	float KnockdownProtection = 2.f;

	// ---------- AI teammate (ALECompanionAIController) ----------

	/** This pawn is an AI teammate following Leader (replicated; null for players). */
	UFUNCTION(BlueprintPure, Category = "LastExit|Companion")
	ALECharacter* GetCompanionLeader() const { return CompanionLeader; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Companion")
	bool IsCompanion() const { return CompanionLeader != nullptr; }

	/** Current order of this AI teammate (replicated, for the leader's HUD). */
	UFUNCTION(BlueprintPure, Category = "LastExit|Companion")
	ELECompanionOrder GetCompanionOrderState() const { return static_cast<ELECompanionOrder>(CompanionOrderState); }

	/** Server: called by the companion's AI controller. */
	void SetCompanionOrderState(ELECompanionOrder Order) { CompanionOrderState = static_cast<uint8>(Order); }

	/** Server: makes this pawn the AI teammate of Leader. */
	void SetCompanionLeader(ALECharacter* Leader) { CompanionLeader = Leader; }

	/** Server: this player's AI teammate. */
	ALECharacter* GetCompanion() const;
	void SetCompanion(ALECharacter* InCompanion) { Companion = InCompanion; }

	/** Server: applies order key 1-5 (from ALEPlayerController::Server_CompanionOrder). */
	void ApplyCompanionOrder(uint8 OrderKey, const FVector& Target);

	/** Owner: issues order 1-5 to the AI teammate at the point the view looks at (keys 1-5, le.Companion.Order). */
	void IssueCompanionOrder(int32 OrderKey);
	void QueueCompanionOrder(int32 OrderKey) { PendingCompanionOrder = OrderKey; }

	// ---------- Revive (key 5) ----------

	/** Seconds next to a downed teammate until they are back up. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LastExit|Revive")
	float ReviveTime = 4.f;

	/** The helper has to stay this close (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LastExit|Revive")
	float ReviveRange = 230.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LastExit|Revive")
	float ReviveHealth = 50.f;

	/** Seconds without damage after getting up. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LastExit|Revive")
	float ReviveProtection = 2.5f;

	/** Server: Helper starts (or keeps on) getting this downed character up. False when that is not possible. */
	bool StartReviveBy(ALECharacter* Helper);

	/** 0-1 while somebody is reviving this character (replicated). */
	float GetReviveProgress() const { return ReviveProgress / 100.f; }

	/** On their feet, near enough and not cut off by a wall. */
	bool CanRevive(const ALECharacter* Downed) const;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PossessedBy(AController* NewController) override;

	/** Server: AI hearing noise at the player's location (zombies investigate it). */
	void ReportMovementNoise(float Range, FName Tag);

	// IGenericTeamAgentInterface (used later by AI perception)
	virtual FGenericTeamId GetGenericTeamId() const override;

	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PawnClientRestart() override;
	void EnableFirstPersonBody();
	virtual void Landed(const FHitResult& Hit) override;
	virtual void OnJumped_Implementation() override;
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;

protected:
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual bool CanJumpInternal_Implementation() const override;

	// ---------- Components ----------
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UCameraComponent> Camera;

	/** First-person arms/weapon. Only the owner sees it. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USkeletalMeshComponent> FirstPersonArms;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<ULEBodycamComponent> Bodycam;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<ULEParkourComponent> Parkour;

	/** Aligns traversal montages with obstacle geometry. Replicated so simulated proxies get the same warp targets. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UMotionWarpingComponent> MotionWarping;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<ULEVitalsComponent> Vitals;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<ULEPistolComponent> Pistol;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<ULEFlashlightComponent> Flashlight;

	/** Kick and grapple hook. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<ULEAbilityComponent> Abilities;

	/** Registers the player as a sight stimulus for zombie perception. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<class UAIPerceptionStimuliSourceComponent> PerceptionSource;

	/** The LAST EXIT player model, retargeted from the GASP driver mesh. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USkeletalMeshComponent> VisibleBody;

	// ---------- GASP animation bridge ----------
	/**
	 * Prefix of the variables that back the BPI_SandboxCharacter_Pawn interface in the Blueprint child
	 * (created by LEGraphTools: "<Prefix><Function>_<Output>", e.g. LE_Get_PropertiesForAnimation_ReturnValue).
	 */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Animation")
	FString GASPVariablePrefix = TEXT("LE_");

	/** Seconds the GASP "JustLanded" flag stays on after a landing (selects the land databases). */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Animation")
	float JustLandedTime = 0.3f;

	/** Slide animation (the GASP character has no CMC slide: its slide anims are played as montages). */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Animation")
	TSoftObjectPtr<UAnimMontage> SlideEnterMontage;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Animation")
	TSoftObjectPtr<UAnimMontage> SlideLoopMontage;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Animation")
	TSoftObjectPtr<UAnimMontage> SlideExitMontage;

	// Parts of the slide clips that are used (seconds in the clip) and their speed. Enter: 0.6 = the body starts to drop
	// (before that it runs), 0.95 = on the ground. Exit: 0.2 = starts to rise, about 0.8 = up.
	UPROPERTY(EditAnywhere, Category = "LastExit|Animation|Slide")
	float SlideEnterStartTime = 0.62f;

	UPROPERTY(EditAnywhere, Category = "LastExit|Animation|Slide")
	float SlideEnterEndTime = 1.35f;

	UPROPERTY(EditAnywhere, Category = "LastExit|Animation|Slide")
	float SlideEnterPlayRate = 1.4f;

	UPROPERTY(EditAnywhere, Category = "LastExit|Animation|Slide")
	float SlideExitStartTime = 0.22f;

	UPROPERTY(EditAnywhere, Category = "LastExit|Animation|Slide")
	float SlideExitEndTime = 0.8f;

	UPROPERTY(EditAnywhere, Category = "LastExit|Animation|Slide")
	float SlideExitPlayRate = 1.5f;

	// ---------- Camera ----------
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LastExit|Camera")
	float StandingEyeHeight = 66.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LastExit|Camera")
	float CrouchedEyeHeightOffset = 30.f;

	// ---------- Input (optional overrides; defaults are created at runtime) ----------
	UPROPERTY(EditAnywhere, Category = "LastExit|Input")
	TObjectPtr<UInputMappingContext> MappingContext;

	UPROPERTY(EditAnywhere, Category = "LastExit|Input")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditAnywhere, Category = "LastExit|Input")
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(EditAnywhere, Category = "LastExit|Input")
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY(EditAnywhere, Category = "LastExit|Input")
	TObjectPtr<UInputAction> SprintAction;

	UPROPERTY(EditAnywhere, Category = "LastExit|Input")
	TObjectPtr<UInputAction> CrouchAction;

	/** Interact (E / gamepad X): buttons of elevators, bridges and barricades. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Input")
	TObjectPtr<UInputAction> InteractAction;

	/** Fire (left mouse / right trigger), aim (right mouse / left trigger), reload (R), put the gun away / draw (H). */
	UPROPERTY(EditAnywhere, Category = "LastExit|Input")
	TObjectPtr<UInputAction> FireAction;

	UPROPERTY(EditAnywhere, Category = "LastExit|Input")
	TObjectPtr<UInputAction> AimAction;

	UPROPERTY(EditAnywhere, Category = "LastExit|Input")
	TObjectPtr<UInputAction> ReloadAction;

	UPROPERTY(EditAnywhere, Category = "LastExit|Input")
	TObjectPtr<UInputAction> HolsterAction;

	UPROPERTY(EditAnywhere, Category = "LastExit|Input")
	TObjectPtr<UInputAction> KickAction;

	UPROPERTY(EditAnywhere, Category = "LastExit|Input")
	TObjectPtr<UInputAction> GrappleAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FlashlightAction;

	// ---------- Default visuals (soft references so a missing asset never breaks loading) ----------
	/** First person: the owner sees their own body (head hidden) instead of nothing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|Visuals")
	bool bShowOwnBody = true;

	/** Landings slower than this (cm/s: stairs, kerbs, small steps) play no landing animation and no camera dip. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Movement")
	float MinLandingReactionSpeed = 400.f;

	/** Landing slower than this while running on plays no landing animation (a jump on the flat lands at about 600). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Movement")
	float RunOutLandingSpeed = 800.f;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Visuals")
	TSoftObjectPtr<USkeletalMesh> DefaultArmsMesh;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Visuals")
	TSoftClassPtr<UAnimInstance> DefaultArmsAnimClass;

	/** Fallback visible player model (UE5 Manny) when the player character asset is missing. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Visuals")
	TSoftObjectPtr<USkeletalMesh> DefaultBodyMesh;

	/** The player character model (Mixamo "Gas Mask" survivor, imported by Tools/import_mixamo.py). */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Visuals")
	TSoftObjectPtr<USkeletalMesh> PlayerBodyMesh;

	/** IK Retargeter from the GASP driver (UEFN mannequin) to PlayerBodyMesh's skeleton. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Visuals")
	TSoftObjectPtr<UIKRetargeter> PlayerBodyRetargeter;

public:
	/** Retargeter for the visible body: the player character's, or the GASP sample's UEFN->Manny one for the fallback. */
	UIKRetargeter* GetBodyRetargeter() const;

protected:
	bool bUsingPlayerBody = false;

	/** GASP driver skeleton mesh (the sample's UEFN mannequin; hidden). */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Visuals")
	TSoftObjectPtr<USkeletalMesh> DriverMesh;

	/** GASP motion-matching Anim Blueprint for the driver mesh (ABP_LE_GASP, from the sample's CMC Anim Blueprint). */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Visuals")
	TSoftClassPtr<UAnimInstance> DriverAnimClass;

	UPROPERTY(EditAnywhere, Category = "LastExit|Input", meta = (ClampMin = "0.01"))
	float MouseSensitivity = 1.f;
	bool bInvertLook = false;

	// ---------- Input handlers ----------
	void HandleMove(const FInputActionValue& Value);
	void HandleLook(const FInputActionValue& Value);
	void HandleJumpPressed();

	/** The body keeps its heading during a vault/mantle/climb and on a ladder; the view (control rotation) stays free. */
	virtual void FaceRotation(FRotator NewControlRotation, float DeltaTime = 0.f) override;
	void HandleInteract();
	void HandleJumpReleased();
	void HandleSprintPressed();
	void HandleSprintReleased();
	void HandleCrouchPressed();
	void HandleCrouchReleased();
	void HandleFirePressed();
	void HandleFireReleased();
	void HandleAimPressed();
	void HandleAimReleased();
	void HandleReload();
	void HandleHolster();
	void HandleFlashlight();
	void HandleKick();
	void HandleGrapple();

	UFUNCTION()
	void OnRep_Knockdown();
	void StartKnockdown();
	void UpdateKnockdown();

	UPROPERTY(ReplicatedUsing = OnRep_Knockdown)
	FLEPlayerKnockdown Knockdown;

	/** Falls and get-ups (Mixamo clips on the shared Mixamo skeleton): [0] forwards, [1] backwards. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Animation|Knockdown")
	TSoftObjectPtr<UAnimSequenceBase> KnockdownFall[2];

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Animation|Knockdown")
	TSoftObjectPtr<UAnimSequenceBase> KnockdownGetUp[2];

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Animation|Knockdown")
	float KnockdownFallRate = 1.25f;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Animation|Knockdown")
	float KnockdownGetUpRate = 2.1f;

	/** Used part of each clip (seconds): from the knees giving way to the ground; from the first push up to standing. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Animation|Knockdown")
	FVector2D KnockdownFallPart[2] = { FVector2D(0.08, 1.25), FVector2D(0.06, 1.2) };

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Animation|Knockdown")
	FVector2D KnockdownGetUpPart[2] = { FVector2D(0.3, 3.6), FVector2D(0.3, 3.7) };

	double KnockdownEnd = -100.0;
	bool bKnockdownPending = false;
	FVector PendingKnockdownTravel = FVector::ZeroVector;
	float PendingKnockdownHold = 0.f;

	UFUNCTION()
	void HandleTraversalStarted(ELETraversalType Type, float ObstacleHeight);

	UFUNCTION()
	void HandleSlideStateChanged(bool bIsSliding);

	UFUNCTION()
	void HandleHealthChanged(float NewHealth, float OldHealth);

	void UpdateNoise(float DeltaSeconds);
	float FootstepNoiseCooldown = 0.f;

	UPROPERTY(Replicated)
	TObjectPtr<ALECharacter> CompanionLeader;

	UPROPERTY(Replicated)
	uint8 CompanionOrderState = 0;

	/** Server: counts up while the helper stays close; stops as soon as they leave or go down. */
	void UpdateRevive(float DeltaSeconds);
	TWeakObjectPtr<ALECharacter> ReviveHelper;
	float ReviveElapsed = 0.f;

	UPROPERTY(Replicated)
	uint8 ReviveProgress = 0;

	TWeakObjectPtr<ALECharacter> Companion;
	int32 PendingCompanionOrder = 0;

	FName PendingDebugPress = NAME_None;
	float PendingDebugHold = 0.f;

	/** Owner only: turns the visible body with the view (cancels the animation's turn-in-place root offset). */
	void UpdateOwnBodyFacing();
	FRotator OwnBodyBaseRotation = FRotator::ZeroRotator;
	bool bOwnBodyFacing = false;

	/** Jump held after a press: keeps catching Climbable ledges in the air for AirCatchWindow seconds. */
	void UpdateAirLedgeCatch();
	bool bJumpInputHeld = false;
	double JumpPressTime = -10.0;

	/** Jump / crouch pressed a moment too early (in the air, during a vault): carried out on landing. */
	void UpdateBufferedInput();
	double JumpBufferTime = -10.0;
	double SlideRequestTime = -10.0;
	bool bSlideOnLanding = false;

	/** How early before landing a jump press still counts. */
	UPROPERTY(EditAnywhere, Category = "LastExit|Movement")
	float JumpBufferWindow = 0.18f;
	double LastAirCatchScanTime = -10.0;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInputAction>> CompanionOrderActions;

	void HandleCompanionOrder1() { IssueCompanionOrder(1); }
	void HandleCompanionOrder2() { IssueCompanionOrder(2); }
	void HandleCompanionOrder3() { IssueCompanionOrder(3); }
	void HandleCompanionOrder4() { IssueCompanionOrder(4); }
	void HandleCompanionOrder5() { IssueCompanionOrder(5); }

private:
	void EnsureDefaultInput();
	void ApplyDefaultVisuals();
	void UpdateGASPProperties();
	void UpdateMovementRequests();
	void UpdateSlideAnimation();
	void StopSlideAnimation(bool bPlayExit);
	void UpdateTestDriver();

	bool bSprintInputHeld = false;
	bool bCrouchInputHeld = false;
	bool bTestAutoSprinting = false;
	bool bSlideAnimating = false;
	float JustLandedRemaining = 0.f;
	FVector LandVelocity = FVector::ZeroVector;
	bool bWarnedMissingBridge = false;

	/** Keeps animation assets loaded (once at BeginPlay, never per action). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> PreloadedAnimations;
};
