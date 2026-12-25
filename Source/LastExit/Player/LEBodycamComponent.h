// LAST EXIT - local-only bodycam camera feel (bob, sway, landing kick, breathing, lens settings).

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Core/LETypes.h"
#include "LEBodycamComponent.generated.h"

class UCameraComponent;
class USceneComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class USkeletalMeshComponent;

/**
 * Purely cosmetic. Runs only on the locally controlled pawn and never touches replicated movement:
 * it writes an additive offset onto the camera and an offset onto the first-person arms.
 * Every amplitude is multiplied by MotionIntensity (0..1), which is the player's comfort setting.
 */
UCLASS(ClassGroup = (LastExit), meta = (BlueprintSpawnableComponent))
class LASTEXIT_API ULEBodycamComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULEBodycamComponent();

	/** Global comfort scale for all camera motion. 0 = static camera. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Comfort", meta = (ClampMin = "0", ClampMax = "1"))
	float MotionIntensity = 1.f;

	// ---- Lens ----
	/** Wide bodycam lens. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Lens", meta = (ClampMin = "60", ClampMax = "130"))
	float FieldOfView = 100.f;

	/** Barrel distortion strength passed to the lens post-process material ("Distortion" parameter). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Lens", meta = (ClampMin = "0", ClampMax = "1"))
	float LensDistortion = 0.34f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Lens")
	float Vignette = 0.62f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Lens")
	float ChromaticAberration = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Lens")
	float FilmGrain = 0.34f;

	/** Post-process material with a scalar parameter named "Distortion". Created by Tools/make_lens_material.py. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Lens")
	TSoftObjectPtr<UMaterialInterface> LensMaterial;

	// ---- Head bob ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Motion")
	float BobFrequencyWalk = 1.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Motion")
	float BobFrequencySprint = 2.6f;

	/** Vertical bob in cm at sprint speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Motion")
	float BobVertical = 1.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Motion")
	float BobHorizontal = 0.9f;

	/** Roll in degrees per step at sprint speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Motion")
	float BobRoll = 0.9f;

	/** Roll in degrees when strafing at full speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Motion")
	float StrafeRoll = 1.5f;

	/** Idle breathing / hand-held noise, degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Motion")
	float IdleNoise = 0.25f;

	// ---- Landing ----
	/** Camera drop in cm per 1000 cm/s of landing speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Landing")
	float LandingKick = 8.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Landing")
	float LandingSpringStiffness = 120.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Landing")
	float LandingSpringDamping = 14.f;

	// ---- Weapon / arms sway ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Sway")
	float SwayAmount = 0.06f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Sway")
	float SwayMax = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Sway")
	float SwayReturnSpeed = 8.f;

	/** Call from the character when it lands. Speed is the downward impact speed in cm/s. */
	UFUNCTION(BlueprintCallable, Category = "LastExit|Bodycam")
	void AddLandingImpact(float ImpactSpeed);

	/** A shot: the view jumps a little (the gun itself recoils on its own springs, ULEPistolComponent). */
	void AddWeaponJolt(float Strength);

	/** Weight of the "head camera" while the player lies on the ground (view tumbles with the head). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Body", meta = (ClampMin = "0", ClampMax = "1"))
	float KnockdownViewWeight = 0.75f;

	/** Short camera jolt for traversal actions (vault, mantle). */
	UFUNCTION(BlueprintCallable, Category = "LastExit|Bodycam")
	void AddTraversalJolt(float Strength);

	/**
	 * A traversal montage started (owner only). Sets the per-type head weight (how much of the animated head
	 * motion the camera follows) and a short kick: vaults dip and roll towards the hand on the obstacle, mantles
	 * pitch down to the ledge then pull up, climbs follow the head the most.
	 */
	void OnTraversalStarted(ELETraversalType Type, float ObstacleHeight);

	// ---- Per-action camera (synchronised with the GASP animation through the driver mesh's head bone) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Actions", meta = (ClampMin = "0", ClampMax = "1"))
	float VaultHeadWeight = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Actions", meta = (ClampMin = "0", ClampMax = "1"))
	float MantleHeadWeight = 0.75f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Actions", meta = (ClampMin = "0", ClampMax = "1"))
	float ClimbHeadWeight = 0.85f;

	/** Vault: roll kick (degrees) towards the planting hand. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Actions")
	float VaultRollKick = 4.f;

	/** Extra field of view at full sprint (degrees), eased in with speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Actions")
	float SprintFOVBoost = 5.f;

	/** Forward pitch at full sprint (degrees): the body leans into the run. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Actions")
	float SprintLeanPitch = 1.5f;

	/** Slide: camera roll (degrees) while sliding. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Actions")
	float SlideRoll = 3.f;

	/** Applies lens settings to the camera (FOV, post-process). Call after changing lens properties at runtime. */
	UFUNCTION(BlueprintCallable, Category = "LastExit|Bodycam")
	void ApplyLensSettings();

	/** Smoothly moves the camera to a new eye height (crouch/slide). HeightAdjust keeps the view from popping. */
	void SetTargetEyeHeight(float NewEyeHeight, float HeightAdjust);

	/** How fast the eye height follows crouch changes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Motion")
	float EyeHeightInterpSpeed = 12.f;

	// ---- Body-driven camera (the camera follows the animated head during vaults, mantles, climbs, rolls) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Body")
	FName HeadBoneName = TEXT("head");

	/** Same, while a landing reaction plays. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Body", meta = (ClampMin = "0", ClampMax = "1"))
	float LandingHeadWeight = 0.45f;

	/** Clamp for the head-driven offset (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Body")
	float MaxHeadOffset = 55.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Body")
	float HeadWeightBlendSpeed = 7.f;

	/** Extra camera drop while sliding (on top of the crouched eye height), cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Motion")
	float SlideExtraDrop = 8.f;

	/**
	 * Head-follow: the camera is carried by the animated head all the time (stride, crouch, slide, landings,
	 * traversal), not by a synthetic bob on the capsule, so view and body move together. The aim direction stays
	 * the control rotation (stable). Off = the old capsule camera with synthetic bob.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Body")
	bool bFollowHead = true;

	/** Eye position relative to the head bone (actor space: forward, right, up), cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Body")
	FVector HeadEyeOffset = FVector(9.f, 0.f, 5.f);

	/** How far (cm) the followed head may move away from the capsule axis forward / sideways / backwards. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Body")
	FVector HeadFollowLimit = FVector(28.f, 14.f, 12.f);

	/** Smoothing of the followed head (interp speeds): vertical keeps the stride, horizontal filters sway. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Body")
	float HeadFollowSpeedZ = 20.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Body")
	float HeadFollowSpeedXY = 9.f;

	/** Sphere radius used to keep the camera out of walls when body motion pushes it forward. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Body")
	float CameraCollisionRadius = 14.f;

	void Initialise(UCameraComponent* InCamera, USceneComponent* InArms);

	/** Full-body mesh whose head bone drives the camera during traversal. */
	void SetBodyMesh(USkeletalMeshComponent* InBody) { Body = InBody; bHasStandingHead = false; }

	/**
	 * On the ground (walking, stairs, slopes) the eye may sink at most this far below the standing head height. The
	 * animation's foot placement lowers the pelvis on stairs and uneven ground; following that dips the view.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Body")
	float GroundedHeadDip = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Body")
	float GroundedHeadRise = 6.f;

	/** During vaults, mantles and window dives the eye follows the head down at most this far (no view into the sill). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Bodycam|Body")
	float TraversalHeadDip = 30.f;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> Arms;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LensMID;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> Body;

	FVector HeadRestMeshSpace = FVector::ZeroVector;
	FVector FollowedEye = FVector::ZeroVector;
	bool bHasFollowedEye = false;
	bool bHasHeadRest = false;
	float HeadWeight = 0.f;
	float SlideDrop = 0.f;

	/** Head-driven offset in actor space (cm). */
	FVector ComputeHeadOffset(const class ACharacter& Character, float DeltaTime);
	FVector CameraBaseLocation = FVector::ZeroVector;
	float CurrentEyeHeight = 0.f;
	float TargetEyeHeight = 0.f;
	float DefaultEyeHeight = 0.f;
	/** Head height (actor space, with HeadEyeOffset) when standing still on flat ground: the reference for the clamps. */
	float StandingHeadZ = 0.f;
	bool bHasStandingHead = false;
	double LastGroundedTime = -10.0;
	/** Steps (stairs, kerbs, the air step) move the capsule at once; the view follows over a few frames. */
	float StepOffset = 0.f;
	float LastFeetZ = 0.f;
	bool bHasLastFeet = false;

	FVector ArmsBaseLocation = FVector::ZeroVector;
	FRotator ArmsBaseRotation = FRotator::ZeroRotator;

	float BobPhase = 0.f;
	float BobBlend = 0.f;
	float CurrentRoll = 0.f;

	float LandingOffset = 0.f;
	float LandingVelocity = 0.f;

	float ShotBack = 0.f;
	float JoltPitch = 0.f;
	float JoltRoll = 0.f;
	float ActionHeadWeight = 0.75f;
	float CurrentFOVBoost = 0.f;
	float CurrentLean = 0.f;

	FRotator LastControlRotation = FRotator::ZeroRotator;
	FRotator SwayRotation = FRotator::ZeroRotator;
	float NoiseTime = 0.f;
	float ShotPitch = 0.f;
	float ShotRoll = 0.f;
	float KnockdownBlend = 0.f;
	/** Head bone rotation (body component space) when standing: the tumble is measured against it. */
	FQuat StandingHeadRotation = FQuat::Identity;
	bool bHasLastControlRotation = false;
};
