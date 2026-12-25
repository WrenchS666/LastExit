// LAST EXIT - the service pistol: free-aim weapon physics, shooting, reload, and the knock-down it causes.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "Weapon/LEAnimNodesWeapon.h"
#include "LEPistolComponent.generated.h"

class ALECharacter;
class UMaterialInterface;
class UPointLightComponent;
class USoundAttenuation;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;

/** One shot as the shooter saw it. The server checks it before anything happens (ULEPistolComponent::Server_Fire). */
USTRUCT()
struct FLEPistolShot
{
	GENERATED_BODY()

	UPROPERTY() FVector_NetQuantize10 Muzzle = FVector::ZeroVector;
	UPROPERTY() FVector_NetQuantizeNormal Direction = FVector::ForwardVector;
	UPROPERTY() FVector_NetQuantize10 End = FVector::ZeroVector;
	UPROPERTY() FVector_NetQuantizeNormal Normal = FVector::UpVector;
	/** Zombie or player that was hit on the shooter's screen (null: world or nothing). */
	UPROPERTY() TObjectPtr<AActor> Target = nullptr;
	UPROPERTY() FName Bone = NAME_None;
	/** 0 nothing, 1 world, 2 body. */
	UPROPERTY() uint8 Kind = 0;
};

/** Damped spring for the weapon's position and rotation offsets. */
struct FLEWeaponSpring
{
	FVector Value = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	void Step(float Dt, float Stiffness, float Damping);
};

/** A hand on the world: a ledge, a rung, the floor. */
struct FLEHandContact
{
	FTransform Surface = FTransform::Identity; // X into the obstacle, Z up, origin at the edge
	ELEGrip Grip = ELEGrip::Flat;
	float Hang = 0.f;     // flat on top -> hooked from below
	float Weight = 0.f;
	bool bWanted = false; // set anew every frame
	// Ladder: the hand travels from one rung to the next.
	int32 Rung = INDEX_NONE;
	FVector From = FVector::ZeroVector;
	FQuat FromTurn = FQuat::Identity;
	float Travel = 1.f;
};

/**
 * Pistol of a player, in the manner of bodycam shooters:
 *  - Free aim: the weapon points where the control rotation points; the camera trails behind it (dead zone), so the gun
 *    moves on the screen first and the view follows. No crosshair: the shot goes where the barrel points.
 *  - The gun is a body on springs: turning, walking, strafing, landing and firing push it; recoil kicks it back and up
 *    and part of the climb stays for the player to correct. The slide cycles, locks back when empty; casings and dropped
 *    magazines are physics objects.
 *  - Walls push it back and up; it cannot fire while pressed against one.
 *  - Both hands are on it through FLEAnimNode_WeaponArms (the same body everyone sees); it hangs from the right hand, so
 *    sprinting, vaulting and falling carry it naturally.
 *  - Role: a 9 mm. What a hit does to a zombie depends on the place (ALEZombieCharacter::Wounds: health and balance); an enemy
 *    player is put on the ground (ALECharacter::ApplyKnockdown). Teammates are not affected. le.Weapon.Lethal 0: zombies are
 *    never killed, every hit puts them on the ground for ZombieStunTime.
 * Networking: the owner fires at once and sends the shot; the server validates rate, ammunition, position, direction and
 * line of sight, applies the effect and tells everyone else to show it.
 */
UCLASS(ClassGroup = (LastExit), meta = (BlueprintSpawnableComponent))
class LASTEXIT_API ULEPistolComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULEPistolComponent();

	// ---------- Role ----------
	/** Damage of one bullet before the place it hits is counted (ALEZombieCharacter::Wounds). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Role")
	float Damage = 34.f;

	/** With le.Weapon.Lethal 0: seconds a hit zombie lies on the ground (the fall and the get-up come on top). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Role")
	float ZombieStunTime = 9.f;

	/** Seconds a hit enemy player lies on the ground (plus fall and get-up). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Role")
	float PlayerStunTime = 1.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Role")
	int32 MagazineSize = 15;

	/** Zombies hear a shot this far away (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Role")
	float NoiseRange = 3200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Role")
	float MaxRange = 12000.f;

	/** Shortest time between two shots (semi-automatic: one shot per press). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Role")
	float FireInterval = 0.13f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Role")
	float ReloadTime = 1.75f;

	/** Same with an empty gun: the slide is racked by hand after the new magazine. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Role")
	float EmptyReloadTime = 2.15f;

	// ---------- Handling ----------
	/** Weapon origin (web of the hand) relative to the eye: forward, right, up (cm). Held in the right hand alone. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Handling")
	FVector HipOffset = FVector(34.f, 12.f, -14.5f);

	/** How the gun lies in one hand: a little on its side, the barrel towards the middle of the view. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Handling")
	FRotator HipTurn = FRotator(0.8f, -1.2f, -7.f);

	/** Same when aiming: the sights (4.7 cm above the origin) on the line of sight. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Handling")
	FVector AimOffset = FVector(31.f, 0.f, -4.75f);

	/** Where the gun is worked on during a reload: in view, the magazine well turned to the left hand. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Handling")
	FVector ReloadOffset = FVector(25.f, 5.f, -5.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Handling")
	FRotator ReloadTurn = FRotator(24.f, 10.f, 44.f);

	/** How far (degrees, yaw / pitch) the gun may lead the camera before the view is dragged along. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Handling")
	FVector2D DeadZone = FVector2D(6.5f, 4.5f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Handling")
	FVector2D DeadZoneAiming = FVector2D(2.2f, 1.6f);

	/** How fast the camera drifts back onto the gun (1/s), hip / aiming. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Handling")
	FVector2D RecentreSpeed = FVector2D(2.4f, 6.f);

	/** Spring of the gun: stiffness and damping. Lower = heavier, sloppier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Handling")
	FVector2D Spring = FVector2D(210.f, 17.f);

	/** Muzzle flip (degrees/s), backwards kick (cm/s) and permanent climb (degrees) of one shot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Handling")
	FVector Recoil = FVector(290.f, 105.f, 1.15f);

	/** Share of the climb the hands bring back by themselves, and how fast (1/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Handling")
	FVector2D RecoilReturn = FVector2D(0.62f, 5.5f);

	/** Fired faster than the hands settle, each shot kicks this much more than the one before (up to three times). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Handling")
	float RecoilBuildUp = 0.16f;

	/** Free length needed in front of the hands (cm); closer walls push the gun back, then up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Pistol|Handling")
	float BarrelClearance = 21.f;

	// ---------- Input (owner) ----------
	void PressFire();
	void ReleaseFire();
	void SetAimHeld(bool bHeld) { bAimHeld = bHeld; }
	void PressReload();
	void ToggleHolster();

	/** The player is using the gun: sprinting pauses (ALECharacter::UpdateMovementRequests). */
	bool WantsGunUp() const;

	UFUNCTION(BlueprintPure, Category = "LastExit|Pistol") int32 GetAmmo() const { return Ammo; }
	UFUNCTION(BlueprintPure, Category = "LastExit|Pistol") bool IsDrawn() const { return bDrawn; }
	UFUNCTION(BlueprintPure, Category = "LastExit|Pistol") bool IsReloading() const { return ReloadTimeline >= 0.f; }
	/** 0 lowered (sprint, vault, on the ground), 1 in both hands. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Pistol") float GetReadyAlpha() const { return Ready; }
	/** 0 free, 1 fully pushed up by a wall. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Pistol") float GetWallBlock() const { return WallTilt; }
	UFUNCTION(BlueprintPure, Category = "LastExit|Pistol") FVector GetMuzzleLocation() const;
	UFUNCTION(BlueprintPure, Category = "LastExit|Pistol") FVector GetBarrelDirection() const;
	/** 0 in one hand, 1 in both (aiming, reloading). */
	UFUNCTION(BlueprintPure, Category = "LastExit|Pistol") float GetSupportAlpha() const { return Support; }
	/** Lens of the light under the barrel (X = beam); false while the gun is put away. */
	bool GetLamp(FTransform& Out) const;
	void SetLampGlow(float Glow);
	UFUNCTION(BlueprintPure, Category = "LastExit|Pistol") int32 GetShotsAccepted() const { return ShotsAccepted; }
	UFUNCTION(BlueprintPure, Category = "LastExit|Pistol") int32 GetShotsRejected() const { return ShotsRejected; }
	/** Text for tests: where the gun, the camera and the hands are. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Pistol") FString Describe() const;

	/** Camera offset from the aim (degrees), added by the bodycam. */
	FRotator GetViewOffset() const { return FRotator(ViewLag.Y, ViewLag.X, 0.0); }

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	UFUNCTION(Server, Reliable) void Server_Fire(const FLEPistolShot& Shot);
	UFUNCTION(Server, Reliable) void Server_Reload();
	UFUNCTION(Server, Reliable) void Server_SetDrawn(bool bNewDrawn);
	UFUNCTION(Server, Unreliable) void Server_SetAiming(bool bNewAiming);
	UFUNCTION(NetMulticast, Unreliable) void Multicast_Shot(const FLEPistolShot& Shot);
	/** The server did not accept the last shot / counted differently: take its number. */
	UFUNCTION(Client, Reliable) void Client_SetAmmo(int32 NewAmmo);

	UFUNCTION() void OnRep_ReloadSerial();

	UPROPERTY(ReplicatedUsing = OnRep_ReloadSerial) uint8 ReloadSerial = 0;
	UPROPERTY(Replicated) bool bReloadEmpty = false;
	UPROPERTY(Replicated) bool bDrawn = true;
	UPROPERTY(Replicated) bool bAiming = false;

private:
	ALECharacter* GetLECharacter() const;
	void LoadAssets();
	void CreateParts();
	bool CanUseGun() const;
	void TryFire();
	FLEPistolShot TraceShot(const FVector& Muzzle, const FVector& Direction) const;
	void PlayShot(const FLEPistolShot& Shot, bool bOwner);
	void StartReload(bool bFromEmpty);
	float GetReloadTime() const { return bReloadFromEmpty ? EmptyReloadTime : ReloadTime; }
	void UpdateContacts(float Dt);
	void UpdateReload(float Dt);
	void UpdateFreeAim(float Dt);
	void UpdateHandling(float Dt);
	void UpdateParts(float Dt);
	void EmitSound(USoundBase* Sound, const FVector& At, float Volume, float Range, float PitchSpread = 0.04f) const;
	void ThrowPart(UStaticMesh* Mesh, const FTransform& From, const FVector& Velocity, const FVector& Spin, float Life) const;
	void SpawnImpact(const FLEPistolShot& Shot, bool bOwner) const;
	bool ValidateShot(const FLEPistolShot& Shot, FString& Why) const;
	void ApplyShotEffect(const FLEPistolShot& Shot);

	// ---------- Assets ----------
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> FrameMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> SlideMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> TriggerMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> MagazineMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> CasingMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> LampMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> PlaneMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FlashMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> HoleMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> PuffMaterial;
	UPROPERTY(Transient) TObjectPtr<USoundBase> ShotSound;
	UPROPERTY(Transient) TObjectPtr<USoundBase> DrySound;
	UPROPERTY(Transient) TObjectPtr<USoundBase> MagOutSound;
	UPROPERTY(Transient) TObjectPtr<USoundBase> MagInSound;
	UPROPERTY(Transient) TObjectPtr<USoundBase> SlideSound;
	UPROPERTY(Transient) TObjectPtr<USoundBase> ImpactSound;
	UPROPERTY(Transient) TObjectPtr<USoundBase> CasingSound;
	UPROPERTY(Transient) TMap<int32, TObjectPtr<USoundAttenuation>> Attenuations;

	// ---------- Parts ----------
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Frame;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Slide;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Trigger;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Magazine;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Lamp;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> LensMID;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> FlashPlanes;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> FlashLight;

	FLEHandRig RightRig;
	FTransform HandInWeapon = FTransform::Identity;
	bool bHasRig = false;

	// ---------- State ----------
	int32 Ammo = 15;          // server and owner each keep their own; the server's counts
	bool bFireHeld = false;
	bool bAimHeld = false;
	double FireQueuedUntil = -1.0;
	double LastShotTime = -10.0;
	double GunUpUntil = -10.0;
	float ReloadTimeline = -1.f;
	bool bReloadFromEmpty = false;
	int32 ReloadStage = 0;
	double ServerReloadEnd = -1.0;
	int32 ShotsAccepted = 0;
	int32 ShotsRejected = 0;

	// ---------- Simulation ----------
	float Ready = 0.f;
	float Aim = 0.f;
	float Support = 0.f;        // the left hand on the gun
	float LampGlow = -1.f;
	float WallPush = 0.f;
	float WallTilt = 0.f;
	FVector2D ViewLag = FVector2D::ZeroVector; // yaw, pitch of the camera relative to the aim
	FRotator LastAim = FRotator::ZeroRotator;
	bool bHasLastAim = false;
	FLEWeaponSpring Position;
	FLEWeaponSpring Rotation; // roll, pitch, yaw (degrees)
	FVector LastVelocity = FVector::ZeroVector;
	FVector2D PendingClimb = FVector2D::ZeroVector;
	FVector2D ClimbToReturn = FVector2D::ZeroVector;
	float Heat = 0.f;           // shots the hands have not settled from
	float SinceShot = 10.f;
	float StepPhase = 0.f;
	float SwayTime = 0.f;
	float SlideTime = 1.f;    // seconds since the slide started moving
	bool bSlideLocked = false;
	float TriggerPull = 0.f;
	float FlashTime = 1.f;
	bool bMagazineInHand = false;
	float RackAlpha = 0.f;    // the gun comes down and level for racking the slide
	bool bMagazineVisible = true;
	FTransform LeftHandFrame = FTransform::Identity; // left-hand working frame relative to the weapon
	ELEGrip LeftGripFrom = ELEGrip::Pistol;
	ELEGrip LeftGripTo = ELEGrip::Pistol;
	float LeftGripAlpha = 0.f;

	// ---------- Hands on the world ----------
	FLEHandContact Contacts[2]; // right, left
	FVector LedgePoint[2];
	bool bLedgePoint[2] = { false, false };
	int32 LedgeSerial = -1;
	FLEHandContact FootContacts[2];
	float ClimbWeight = 0.f;    // body upright on a ladder, feet on its rungs
	FVector ClimbInward = FVector::ForwardVector;
	TWeakObjectPtr<class ALELadder> ClimbedLadder;
	FName ArmBones[2][3];       // upper arm, forearm, hand
};

/** Puff of dust (or a dark mist on bodies) that grows and fades; billboard, removed after its life. */
UCLASS(NotPlaceable, Transient)
class LASTEXIT_API ALEImpactPuff : public AActor
{
	GENERATED_BODY()

public:
	ALEImpactPuff();
	void Setup(UStaticMesh* PlaneMesh, UMaterialInterface* Material, const FLinearColor& Colour, float InSize, float InLife, const FVector& InVelocity);
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Plane;
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> MID;
	float Age = 0.f;
	float Life = 0.6f;
	float Size = 20.f;
	float Turn = 0.f;
	FVector Drift = FVector::ZeroVector;
};

/**
 * A bullet's push through a body: the bones above the hips turn into a ragdoll for a moment (blended over the running
 * animation) and take the impulse, then hand back to the animation. Local and cosmetic; removes itself.
 */
UCLASS(Transient)
class LASTEXIT_API ULEBodyJoltComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULEBodyJoltComponent();
	static void Jolt(AActor* Target, FName Bone, const FVector& Impulse);
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;

private:
	void Stop();
	TWeakObjectPtr<class USkeletalMeshComponent> Mesh;
	FName Root;
	float Age = 0.f;
	bool bRunning = false;
	TEnumAsByte<ECollisionEnabled::Type> OldCollision = ECollisionEnabled::QueryOnly;
};
