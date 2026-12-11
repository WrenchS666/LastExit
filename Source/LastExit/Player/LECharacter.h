// LAST EXIT - multiplayer first-person bodycam character.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GenericTeamAgentInterface.h"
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
struct FInputActionValue;

/**
 * Player character. Replicated movement comes from ULECharacterMovementComponent (sprint/slide/traversal),
 * obstacle logic from ULEParkourComponent, and purely local camera feel from ULEBodycamComponent.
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

	/** Team id from the player state, or 255 when unassigned. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Team")
	uint8 GetTeamId() const;

	// IGenericTeamAgentInterface (used later by AI perception)
	virtual FGenericTeamId GetGenericTeamId() const override;

	virtual void PostInitializeComponents() override;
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
};
