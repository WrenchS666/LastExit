// LAST EXIT - multiplayer first-person bodycam character.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GenericTeamAgentInterface.h"
#include "AbilitySystemInterface.h"
#include "Core/LETypes.h"
#include "LECharacter.generated.h"

class UCameraComponent;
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
class ULEAbilitySystemComponent;
class ULEGameplayAbility;
class UGameplayEffect;
struct FInputActionValue;

/**
 * Player character (the GAS avatar; the ability system component lives on ALEPlayerState).
 * Movement abilities (sprint, jump, crouch, slide, vault/mantle/climb, landing) are Gameplay Abilities granted once
 * per player state; the network-predicted movement primitives they drive are in ULECharacterMovementComponent,
 * obstacle detection in ULEParkourComponent, animation alignment in UMotionWarpingComponent, and purely local
 * camera feel in ULEBodycamComponent.
 *
 * Input actions are created at runtime with sensible keyboard/mouse defaults, so the project plays
 * without any input assets. Assign InputAction / MappingContext assets in a Blueprint child to override.
 */
UCLASS()
class LASTEXIT_API ALECharacter : public ACharacter, public IGenericTeamAgentInterface, public IAbilitySystemInterface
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

	// IAbilitySystemInterface: the player state's ASC.
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	ULEAbilitySystemComponent* GetLEAbilitySystem() const;

	/**
	 * Test driver (development builds): presses an input exactly like the player would.
	 * Action: Jump, Sprint, Crouch. HoldTime <= 0 presses only; otherwise releases after HoldTime seconds.
	 * Used by the le.Test.* console commands for repeatable multiplayer tests (PIE clients share the process).
	 */
	void DebugPressInput(FName Action, float HoldTime);
	void DebugReleaseInput(FName Action);

	/** True while the sprint key is held (used to resume sprinting after a slide). */
	bool IsSprintInputHeld() const { return bSprintInputHeld; }

	/** Team id from the player state, or 255 when unassigned. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Team")
	uint8 GetTeamId() const;

	// IGenericTeamAgentInterface (used later by AI perception)
	virtual FGenericTeamId GetGenericTeamId() const override;

	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void UnPossessed() override;
	virtual void OnRep_PlayerState() override;
	virtual void PawnClientRestart() override;
	virtual void Landed(const FHitResult& Hit) override;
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

	// ---------- Abilities ----------
	/** Granted once per player state, in this order (slide before crouch: same input, slide wins when possible). */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Abilities")
	TArray<TSubclassOf<ULEGameplayAbility>> DefaultAbilities;

	/** Applied once per player state when abilities are granted (stamina regeneration). */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Abilities")
	TArray<TSubclassOf<UGameplayEffect>> DefaultEffects;

	// ---------- Animation ----------
	/** Ground speed at which the locomotion blend space plays its fastest (run) cycle unscaled. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Animation")
	float LocomotionRunAnimSpeed = 500.f;

	/** Max play-rate boost of the run cycle while sprinting (keeps feet from sliding at 720 cm/s). */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Animation")
	float MaxSprintAnimRate = 1.4f;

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

	// ---------- Default visuals (soft references so a missing asset never breaks loading) ----------
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Visuals")
	TSoftObjectPtr<USkeletalMesh> DefaultArmsMesh;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Visuals")
	TSoftClassPtr<UAnimInstance> DefaultArmsAnimClass;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Visuals")
	TSoftObjectPtr<USkeletalMesh> DefaultBodyMesh;

	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Visuals")
	TSoftClassPtr<UAnimInstance> DefaultBodyAnimClass;

	UPROPERTY(EditAnywhere, Category = "LastExit|Input", meta = (ClampMin = "0.01"))
	float MouseSensitivity = 1.f;

	// ---------- Input handlers ----------
	void HandleMove(const FInputActionValue& Value);
	void HandleLook(const FInputActionValue& Value);
	void HandleJumpPressed();
	void HandleJumpReleased();
	void HandleSprintPressed();
	void HandleSprintReleased();
	void HandleCrouchPressed();
	void HandleCrouchReleased();

	UFUNCTION()
	void HandleTraversalStarted(ELETraversalType Type, float ObstacleHeight);

private:
	void EnsureDefaultInput();
	void ApplyDefaultVisuals();
	void InitAbilitySystem();
	void UpdateLocomotionPlayRate(float DeltaSeconds);
	void ApplyFallDamage(float ImpactSpeed);

	bool bSprintInputHeld = false;
	bool bTestAutoSprinting = false;
	void UpdateTestDriver();
	float CurrentAnimRate = 1.f;

	/** Keeps the movement montages loaded (loaded once at BeginPlay, never per action). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> PreloadedAnimations;
};
