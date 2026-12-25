#include "Weapon/LEPistolComponent.h"

#include "AI/LEZombieCharacter.h"
#include "AI/LEZombieSubsystem.h"
#include "Animation/LERetargetAnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/LETypes.h"
#include "Engine/DamageEvents.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Movement/LECharacterMovementComponent.h"
#include "Movement/LEParkourComponent.h"
#include "Net/UnrealNetwork.h"
#include "Player/LEBodycamComponent.h"
#include "Player/LEAbilityComponent.h"
#include "Player/LECharacter.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "Weapon/LEHitEffects.h"
#include "World/LEMechanism.h"

static TAutoConsoleVariable<int32> CVarBodyJolt(
	TEXT("le.Weapon.BodyJolt"), 1,
	TEXT("1: a bullet pushes the body it hits with physics on top of the animation. 0: animation only."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarLethal(
	TEXT("le.Weapon.Lethal"), 1,
	TEXT("1: bullets kill zombies. 0: every hit only puts them on the ground (server)."),
	ECVF_Default);

namespace LEPistol
{
	// Weapon space (cm): see Tools/blender/build_pistol.py.
	const FVector Muzzle(16.7, 0.0, 2.55);
	const FVector EjectionPort(7.0, 1.3, 3.4);
	const FVector Lamp(17.0, 0.0, -2.72); // just in front of the lens (Tools/blender/build_pistol_light.py)
	const FVector TriggerPin(5.05, 0.0, -0.02);
	const FVector MagazineAxis(-0.2852, 0.0, -0.9585);
	constexpr float SlideTravel = 4.2f;
	const TCHAR* Dir = TEXT("/Game/LastExit/Weapons/Pistol/");

	template <typename T>
	T* Load(const TCHAR* Name)
	{
		return LoadObject<T>(nullptr, *FString::Printf(TEXT("%s%s.%s"), Dir, Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	float Approach(float Current, float Target, float Rate, float Dt)
	{
		return Current + FMath::Clamp(Target - Current, -Rate * Dt, Rate * Dt);
	}
}

void FLEWeaponSpring::Step(float Dt, float Stiffness, float Damping)
{
	// Small fixed steps: stable at any frame rate, hitches included.
	for (float Left = FMath::Min(Dt, 0.1f); Left > 0.f; Left -= 1.f / 240.f)
	{
		const float H = FMath::Min(Left, 1.f / 240.f);
		Velocity += (Value * -Stiffness - Velocity * Damping) * H;
		Value += Velocity * H;
	}
	if (Value.ContainsNaN() || Velocity.ContainsNaN())
	{
		Value = Velocity = FVector::ZeroVector;
	}
}

ULEPistolComponent::ULEPistolComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

ALECharacter* ULEPistolComponent::GetLECharacter() const
{
	return Cast<ALECharacter>(GetOwner());
}

void ULEPistolComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ULEPistolComponent, ReloadSerial, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(ULEPistolComponent, bReloadEmpty, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(ULEPistolComponent, bDrawn, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(ULEPistolComponent, bAiming, COND_SkipOwner);
}

void ULEPistolComponent::BeginPlay()
{
	Super::BeginPlay();
	Ammo = MagazineSize;
	ALECharacter* Character = GetLECharacter();
	if (!Character)
	{
		return;
	}
	LoadAssets();
	// Movement -> weapon -> body pose -> parts follow the hand (attachment).
	AddTickPrerequisiteComponent(Character->GetCharacterMovement());
	if (USkeletalMeshComponent* Body = Character->GetVisibleBody())
	{
		Body->AddTickPrerequisiteComponent(this);
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		CreateParts();
	}
}

void ULEPistolComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	for (USceneComponent* Part : { static_cast<USceneComponent*>(Magazine.Get()), static_cast<USceneComponent*>(Trigger.Get()), static_cast<USceneComponent*>(Slide.Get()),
		static_cast<USceneComponent*>(FlashLight.Get()), static_cast<USceneComponent*>(Lamp.Get()), static_cast<USceneComponent*>(Frame.Get()) })
	{
		if (Part)
		{
			Part->DestroyComponent();
		}
	}
	Super::EndPlay(Reason);
}

void ULEPistolComponent::LoadAssets()
{
	using namespace LEPistol;
	FrameMesh = Load<UStaticMesh>(TEXT("SM_Pistol_Frame"));
	SlideMesh = Load<UStaticMesh>(TEXT("SM_Pistol_Slide"));
	TriggerMesh = Load<UStaticMesh>(TEXT("SM_Pistol_Trigger"));
	MagazineMesh = Load<UStaticMesh>(TEXT("SM_Pistol_Magazine"));
	CasingMesh = Load<UStaticMesh>(TEXT("SM_Pistol_Casing"));
	LampMesh = Load<UStaticMesh>(TEXT("SM_Pistol_Light"));
	PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	FlashMaterial = Load<UMaterialInterface>(TEXT("M_LE_MuzzleFlash"));
	HoleMaterial = Load<UMaterialInterface>(TEXT("M_LE_BulletHole"));
	PuffMaterial = Load<UMaterialInterface>(TEXT("M_LE_Puff"));
	ShotSound = Load<USoundBase>(TEXT("S_Pistol_Shot"));
	DrySound = Load<USoundBase>(TEXT("S_Pistol_Dry"));
	MagOutSound = Load<USoundBase>(TEXT("S_Pistol_MagOut"));
	MagInSound = Load<USoundBase>(TEXT("S_Pistol_MagIn"));
	SlideSound = Load<USoundBase>(TEXT("S_Pistol_Slide"));
	ImpactSound = Load<USoundBase>(TEXT("S_Bullet_Impact"));
	CasingSound = Load<USoundBase>(TEXT("S_Casing"));
	if (!FrameMesh)
	{
		UE_LOG(LogLastExitGame, Warning, TEXT("Pistol assets missing: run Tools/import_pistol.py."));
	}
}

void ULEPistolComponent::CreateParts()
{
	ALECharacter* Character = GetLECharacter();
	USkeletalMeshComponent* Body = Character ? Character->GetVisibleBody() : nullptr;
	const USkeletalMesh* Asset = Body ? Body->GetSkeletalMeshAsset() : nullptr;
	if (!Asset || !FrameMesh)
	{
		return;
	}
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	RightRig = FLEHandRig::Measure(Ref, ELEHand::Right);
	FName HandBone = NAME_None;
	for (int32 i = 0; i < Ref.GetNum(); ++i)
	{
		if (Ref.GetBoneName(i).ToString().EndsWith(TEXT("RightHand")))
		{
			HandBone = Ref.GetBoneName(i);
			break;
		}
	}
	if (!RightRig.bValid || HandBone.IsNone())
	{
		UE_LOG(LogLastExitGame, Warning, TEXT("%s: no right hand for the pistol on %s."), *Character->GetName(), *Asset->GetName());
		return;
	}
	const float BodyScale = static_cast<float>(Body->GetComponentScale().X);
	HandInWeapon = FLEGripPose::Pistol(ELEHand::Right).HandInWeapon(RightRig, ELEHand::Right, BodyScale);
	bHasRig = true;

	auto Make = [&](const TCHAR* Name, UStaticMesh* Mesh, USceneComponent* Parent, FName Socket) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Character, Name);
		Part->SetStaticMesh(Mesh);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->SetupAttachment(Parent, Socket);
		Part->RegisterComponent();
		return Part;
	};
	Frame = Make(TEXT("PistolFrame"), FrameMesh, Body, HandBone);
	const FTransform InHand = HandInWeapon.Inverse();
	Frame->SetRelativeLocationAndRotation(InHand.GetLocation() / FMath::Max(BodyScale, 0.01f), InHand.GetRotation());
	Frame->SetAbsolute(false, false, true);
	Frame->SetWorldScale3D(FVector::OneVector);
	Slide = Make(TEXT("PistolSlide"), SlideMesh, Frame, NAME_None);
	Trigger = Make(TEXT("PistolTrigger"), TriggerMesh, Frame, NAME_None);
	Trigger->SetRelativeLocation(LEPistol::TriggerPin);
	Magazine = Make(TEXT("PistolMagazine"), MagazineMesh, Frame, NAME_None);
	if (LampMesh)
	{
		Lamp = Make(TEXT("PistolLamp"), LampMesh, Frame, NAME_None);
		LensMID = Lamp->CreateDynamicMaterialInstance(2);
	}

	// Muzzle flash: a short star of additive planes and a light.
	if (FlashMaterial && PlaneMesh)
	{
		for (int32 i = 0; i < 3; ++i)
		{
			UStaticMeshComponent* Plane = Make(*FString::Printf(TEXT("PistolFlash%d"), i), PlaneMesh, Frame, NAME_None);
			Plane->SetMaterial(0, FlashMaterial);
			Plane->SetCastShadow(false);
			Plane->SetVisibility(false);
			FlashPlanes.Add(Plane);
		}
	}
	FlashLight = NewObject<UPointLightComponent>(Character, TEXT("PistolFlashLight"));
	FlashLight->SetupAttachment(Frame);
	FlashLight->SetRelativeLocation(LEPistol::Muzzle + FVector(12.0, 0.0, 2.0));
	FlashLight->SetMobility(EComponentMobility::Movable);
	FlashLight->SetIntensityUnits(ELightUnits::Candelas);
	FlashLight->SetIntensity(0.f);
	FlashLight->SetLightColor(FLinearColor(1.f, 0.72f, 0.38f));
	FlashLight->SetAttenuationRadius(900.f);
	FlashLight->SetCastShadows(false);
	// Not on the fog: its history kept the light for a quarter of a second, a white wall over the very moment of the hit.
	FlashLight->SetVolumetricScatteringIntensity(0.f);
	FlashLight->SetVisibility(false);
	FlashLight->RegisterComponent();
}

// ------------------------------------------------------------------------------------------------ state

bool ULEPistolComponent::CanUseGun() const
{
	const ALECharacter* Character = GetLECharacter();
	const ULECharacterMovementComponent* Move = Character ? Character->GetLEMovement() : nullptr;
	return Move && bDrawn && FrameMesh && !Character->IsCompanion() && !Character->IsIncapacitated() && !Move->IsTraversing() && !Move->IsOnLadder();
}

bool ULEPistolComponent::WantsGunUp() const
{
	return bDrawn && (bAimHeld || (GetWorld() && GetWorld()->GetTimeSeconds() < GunUpUntil));
}

void ULEPistolComponent::PressFire()
{
	bFireHeld = true;
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (!bDrawn)
	{
		ToggleHolster();
	}
	// The gun may still be coming up (out of a sprint, off a wall): the press is kept for a moment.
	FireQueuedUntil = Now + 0.4;
	GunUpUntil = Now + 0.9;
}

void ULEPistolComponent::ReleaseFire()
{
	bFireHeld = false;
}

void ULEPistolComponent::PressReload()
{
	if (!CanUseGun() || IsReloading() || Ammo >= MagazineSize)
	{
		return;
	}
	StartReload(Ammo <= 0 || bSlideLocked);
	if (GetOwner()->HasAuthority())
	{
		Server_Reload_Implementation();
	}
	else
	{
		Server_Reload();
	}
}

void ULEPistolComponent::ToggleHolster()
{
	if (IsReloading())
	{
		return;
	}
	bDrawn = !bDrawn;
	if (!GetOwner()->HasAuthority())
	{
		Server_SetDrawn(bDrawn);
	}
	EmitSound(MagOutSound, GetOwner()->GetActorLocation(), 0.35f, 900.f);
}

void ULEPistolComponent::Server_SetDrawn_Implementation(bool bNewDrawn)
{
	bDrawn = bNewDrawn;
}

void ULEPistolComponent::Server_SetAiming_Implementation(bool bNewAiming)
{
	bAiming = bNewAiming;
}

// ------------------------------------------------------------------------------------------------ shooting

FVector ULEPistolComponent::GetMuzzleLocation() const
{
	return Frame ? Frame->GetComponentTransform().TransformPosition(LEPistol::Muzzle) : FVector::ZeroVector;
}

FVector ULEPistolComponent::GetBarrelDirection() const
{
	return Frame ? Frame->GetForwardVector() : FVector::ForwardVector;
}

bool ULEPistolComponent::GetLamp(FTransform& Out) const
{
	if (!Frame || !Lamp || !Frame->IsVisible())
	{
		return false;
	}
	Out = FTransform(Frame->GetComponentQuat(), Frame->GetComponentTransform().TransformPosition(LEPistol::Lamp));
	return true;
}

void ULEPistolComponent::SetLampGlow(float Glow)
{
	if (LensMID && !FMath::IsNearlyEqual(Glow, LampGlow, 0.01f))
	{
		LampGlow = Glow;
		LensMID->SetScalarParameterValue(TEXT("Glow"), Glow);
	}
}

FLEPistolShot ULEPistolComponent::TraceShot(const FVector& Muzzle, const FVector& Direction) const
{
	FLEPistolShot Shot;
	Shot.Muzzle = Muzzle;
	Shot.Direction = Direction;
	Shot.End = Muzzle + Direction * MaxRange;
	const UWorld* World = GetWorld();
	const ALECharacter* Character = GetLECharacter();
	if (!World || !Character)
	{
		return Shot;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LEPistolShot), false, Character);
	Params.bReturnPhysicalMaterial = false;
	// World by the visibility channel; bodies by their physics shapes (character meshes ignore that channel, and capsules
	// would swallow near misses), whichever comes first along the path eye -> muzzle -> barrel direction. The first leg
	// keeps a barrel poking through a wall from shooting behind it.
	FVector Eye;
	FRotator Unused;
	Character->GetActorEyesViewPoint(Eye, Unused);
	FCollisionObjectQueryParams Living(ECC_Pawn);
	Living.AddObjectTypesToQuery(ECC_PhysicsBody); // the fallen and the dead
	const FVector Legs[2][2] = { { Eye, Muzzle }, { Muzzle, FVector(Shot.End) } };
	for (const FVector (&Leg)[2] : Legs)
	{
		FHitResult Best;
		const bool bWorld = World->LineTraceSingleByChannel(Best, Leg[0], Leg[1], ECC_Visibility, Params);
		TArray<FHitResult> Bodies;
		World->LineTraceMultiByObjectType(Bodies, Leg[0], bWorld ? FVector(Best.ImpactPoint) : Leg[1], Living, Params);
		const FHitResult* Body = nullptr;
		for (const FHitResult& Hit : Bodies)
		{
			const AActor* Other = Hit.GetActor();
			if (Cast<USkeletalMeshComponent>(Hit.GetComponent()) && Other && (Other->IsA<ALEZombieCharacter>() || Other->IsA<ALECharacter>())
				&& (!Body || Hit.Distance < Body->Distance))
			{
				Body = &Hit;
			}
		}
		if (Body || bWorld)
		{
			const FHitResult& Hit = Body ? *Body : Best;
			Shot.End = Hit.ImpactPoint;
			Shot.Normal = Hit.ImpactNormal;
			Shot.Kind = Body ? 2 : 1;
			Shot.Target = Body ? Hit.GetActor() : nullptr;
			Shot.Bone = Body ? Hit.BoneName : NAME_None;
			break;
		}
	}
	return Shot;
}

void ULEPistolComponent::TryFire()
{
	ALECharacter* Character = GetLECharacter();
	const double Now = GetWorld()->GetTimeSeconds();
	if (FireQueuedUntil < Now || Now - LastShotTime < FireInterval || !CanUseGun() || IsReloading() || Ready < 0.85f || WallTilt > 0.45f || !Frame)
	{
		return;
	}
	FireQueuedUntil = -1.0;
	LastShotTime = Now;
	GunUpUntil = Now + 0.9;
	TriggerPull = 1.f;
	if (Ammo <= 0)
	{
		EmitSound(DrySound, GetMuzzleLocation(), 0.6f, 700.f);
		PressReload();
		return;
	}
	--Ammo;
	const FLEPistolShot Shot = TraceShot(GetMuzzleLocation(), GetBarrelDirection());
	PlayShot(Shot, true);
	if (Character->HasAuthority())
	{
		// The host's own shot: the same path, counted once.
		++Ammo;
		Server_Fire_Implementation(Shot);
	}
	else
	{
		Server_Fire(Shot);
	}
}

bool ULEPistolComponent::ValidateShot(const FLEPistolShot& Shot, FString& Why) const
{
	const ALECharacter* Character = GetLECharacter();
	const UWorld* World = GetWorld();
	const double Now = World->GetTimeSeconds();
	const FVector Muzzle = Shot.Muzzle, Direction = FVector(Shot.Direction).GetSafeNormal(), End = Shot.End;
	if (!CanUseGun()) { Why = TEXT("cannot use the gun now"); return false; }
	if (Ammo <= 0) { Why = TEXT("empty"); return false; }
	if (Now < ServerReloadEnd - 0.35) { Why = TEXT("reloading"); return false; }
	// Packets bunch up: allow a little less than the interval between two arrivals.
	if (!Character->IsLocallyControlled() && Now - LastShotTime < FireInterval * 0.4) { Why = TEXT("too fast"); return false; }
	FVector Eye;
	FRotator View;
	Character->GetActorEyesViewPoint(Eye, View);
	if (FVector::Dist(Eye, Muzzle) > 260.0) { Why = TEXT("muzzle too far from the player"); return false; }
	// Recoil, sway and a fast turn during the trip to the server.
	if (FVector::DotProduct(View.Vector(), Direction) < 0.6) { Why = TEXT("direction does not match the view"); return false; }
	if (Shot.Target)
	{
		if (FVector::Dist(Muzzle, End) > MaxRange * 1.05) { Why = TEXT("out of range"); return false; }
		// The point must lie on the shot line, near where the target is (or was a moment ago on the shooter's screen).
		if (FMath::PointDistToLine(End, Direction, Muzzle) > 25.0) { Why = TEXT("target off the shot line"); return false; }
		const float Slack = 170.f + static_cast<float>(Shot.Target->GetVelocity().Size()) * 0.35f;
		if (FVector::Dist(End, Shot.Target->GetActorLocation()) > Slack) { Why = TEXT("target is elsewhere"); return false; }
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LEPistolValidate), false, Character);
		Params.AddIgnoredActor(Shot.Target);
		FHitResult Block;
		if (World->LineTraceSingleByObjectType(Block, Muzzle, End, FCollisionObjectQueryParams(ECC_WorldStatic), Params)
			&& FVector::Dist(Block.ImpactPoint, End) > 40.0)
		{
			Why = FString::Printf(TEXT("%s is in the way"), *GetNameSafe(Block.GetActor()));
			return false;
		}
	}
	return true;
}

void ULEPistolComponent::Server_Fire_Implementation(const FLEPistolShot& Shot)
{
	ALECharacter* Character = GetLECharacter();
	if (!Character)
	{
		return;
	}
	FString Why;
	if (!ValidateShot(Shot, Why))
	{
		++ShotsRejected;
		UE_LOG(LogLastExitGame, Display, TEXT("[Server] %s: shot rejected (%s)"), *Character->GetName(), *Why);
		if (!Character->IsLocallyControlled())
		{
			Client_SetAmmo(Ammo);
		}
		return;
	}
	++ShotsAccepted;
	--Ammo;
	LastShotTime = GetWorld()->GetTimeSeconds();
	ApplyShotEffect(Shot);
	ULEZombieStatics::ReportNoise(this, Character->GetActorLocation(), NoiseRange, Character, TEXT("Gunshot"));
	Multicast_Shot(Shot);
}

void ULEPistolComponent::ApplyShotEffect(const FLEPistolShot& Shot)
{
	ALECharacter* Character = GetLECharacter();
	const FVector Direction = Shot.Direction;
	if (ALEZombieCharacter* Zombie = Cast<ALEZombieCharacter>(Shot.Target))
	{
		const float Before = Zombie->GetHealth();
		if (CVarLethal.GetValueOnGameThread() != 0)
		{
			FPointDamageEvent Hit;
			Hit.Damage = Damage;
			Hit.ShotDirection = Shot.Direction;
			Hit.HitInfo.BoneName = Shot.Bone;
			Hit.HitInfo.ImpactPoint = Shot.End;
			Hit.HitInfo.ImpactNormal = Shot.Normal;
			Zombie->TakeDamage(Damage, Hit, Character->GetController(), Character);
		}
		else
		{
			Zombie->Stun(Direction, ZombieStunTime, Character, Zombie->ClassifyHit(Shot.Bone, Shot.End));
		}
		if (GetNetMode() == NM_DedicatedServer)
		{
			Zombie->Strike(Shot.Bone, Shot.End, Direction); // the body that counts is here
		}
		UE_LOG(LogLastExitGame, Display, TEXT("[Server] %s shot %s (%s): health %.0f -> %.0f, balance %.0f, %s%s"), *Character->GetName(), *Zombie->GetName(), *Shot.Bone.ToString(),
			Before, Zombie->GetHealth(), Zombie->GetBalance(), Zombie->IsDead() ? TEXT("DEAD ") : Zombie->IsKnockedDown() ? TEXT("down ") : TEXT("stands "), *Zombie->GetLastHitReactDescription());
	}
	else if (ALECharacter* Other = Cast<ALECharacter>(Shot.Target))
	{
		const bool bFriend = Other == Character || Character->IsFriendlyTo(Other);
		const bool bDown = !bFriend && Other->ApplyKnockdown(Direction, PlayerStunTime);
		UE_LOG(LogLastExitGame, Display, TEXT("[Server] %s shot %s: %s"), *Character->GetName(), *Other->GetName(), bFriend ? TEXT("teammate, no effect") : bDown ? TEXT("down") : TEXT("protected"));
	}
	else if (Shot.Kind == 1)
	{
		// World: the server's own trace decides what breaks.
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LEPistolWorld), false, Character);
		if (GetWorld()->LineTraceSingleByChannel(Hit, FVector(Shot.Muzzle), FVector(Shot.Muzzle) + Direction * MaxRange, ECC_Visibility, Params))
		{
			if (ALEBreakableGlass* Glass = Cast<ALEBreakableGlass>(Hit.GetActor()))
			{
				Glass->BreakGlass(Hit.ImpactPoint, Direction);
			}
			else if (Hit.GetComponent() && Hit.GetComponent()->IsSimulatingPhysics())
			{
				Hit.GetComponent()->AddImpulseAtLocation(Direction * 2500.0, Hit.ImpactPoint);
			}
		}
	}
}

void ULEPistolComponent::Multicast_Shot_Implementation(const FLEPistolShot& Shot)
{
	const ALECharacter* Character = GetLECharacter();
	if (Character && !Character->IsLocallyControlled() && GetNetMode() != NM_DedicatedServer)
	{
		PlayShot(Shot, false);
	}
}

void ULEPistolComponent::Client_SetAmmo_Implementation(int32 NewAmmo)
{
	Ammo = NewAmmo;
	if (Ammo > 0 && !IsReloading())
	{
		bSlideLocked = false;
	}
}

void ULEPistolComponent::PlayShot(const FLEPistolShot& Shot, bool bOwner)
{
	ALECharacter* Character = GetLECharacter();
	if (!Character || !Frame)
	{
		return;
	}
	const FTransform Gun = Frame->GetComponentTransform();

	// Recoil: the gun jumps on its springs; the climb stays until the player pulls it back down.
	const float Steady = FMath::Lerp(1.25f, 0.72f, Support) * (Character->bIsCrouched ? 0.8f : 1.f) * (1.f + RecoilBuildUp * FMath::Min(Heat, 3.f)); // one hand holds it less well
	Heat = FMath::Min(Heat + 1.f, 4.f);
	SinceShot = 0.f;
	Rotation.Velocity += FVector(FMath::FRandRange(-110.f, 110.f), Recoil.X * FMath::FRandRange(0.85f, 1.15f), FMath::FRandRange(-55.f, 55.f)) * Steady;
	Position.Velocity += FVector(-Recoil.Y * FMath::FRandRange(0.9f, 1.1f), FMath::FRandRange(-9.f, 9.f), Recoil.Y * 0.18f) * Steady;
	if (bOwner)
	{
		PendingClimb += FVector2D(FMath::FRandRange(-0.45f, 0.45f), Recoil.Z * FMath::FRandRange(0.8f, 1.2f)) * Steady;
		if (Character->GetBodycam())
		{
			Character->GetBodycam()->AddWeaponJolt(Steady);
		}
	}
	SlideTime = 0.f;
	bSlideLocked = bOwner && Ammo <= 0;
	FlashTime = 0.f;
	for (int32 i = 0; i < FlashPlanes.Num(); ++i)
	{
		// Two planes along the barrel, one across it.
		UStaticMeshComponent* Plane = FlashPlanes[i];
		const float Long = FMath::FRandRange(0.10f, 0.17f), Wide = FMath::FRandRange(0.05f, 0.08f);
		const float Spin = FMath::FRandRange(0.f, 180.f);
		if (i < 2)
		{
			Plane->SetRelativeLocationAndRotation(LEPistol::Muzzle + FVector(Long * 42.0, 0.0, 0.0), FRotator(0.0, 0.0, Spin * 0.2f + 90.f * i));
			Plane->SetRelativeScale3D(FVector(Long, Wide, 1.f));
		}
		else
		{
			Plane->SetRelativeLocationAndRotation(LEPistol::Muzzle + FVector(1.0, 0.0, 0.0), FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Spin)) * FRotator(-90.0, 0.0, 0.0).Quaternion());
			Plane->SetRelativeScale3D(FVector(Wide * 1.5f, Wide * 1.5f, 1.f));
		}
	}

	// Casing: up, right and a little back, tumbling.
	const FVector Eject = Gun.TransformVector(FVector(FMath::FRandRange(-70.f, 10.f), FMath::FRandRange(170.f, 240.f), FMath::FRandRange(150.f, 230.f))) + Character->GetVelocity();
	ThrowPart(CasingMesh, FTransform(Gun.GetRotation(), Gun.TransformPosition(LEPistol::EjectionPort)), Eject,
		FVector(FMath::FRandRange(-1500.f, 1500.f), FMath::FRandRange(-1500.f, 1500.f), FMath::FRandRange(1000.f, 3000.f)), 7.f);

	EmitSound(ShotSound, Gun.TransformPosition(LEPistol::Muzzle), 1.f, 14000.f);
	if (PuffMaterial && PlaneMesh && GetWorld())
	{
		// A breath of powder smoke that drifts off the muzzle.
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector Out = Gun.GetUnitAxis(EAxis::X);
		if (ALEImpactPuff* Smoke = GetWorld()->SpawnActor<ALEImpactPuff>(Gun.TransformPosition(LEPistol::Muzzle) + Out * 6.0, FRotator::ZeroRotator, Params))
		{
			Smoke->Setup(PlaneMesh, PuffMaterial, FLinearColor(0.42f, 0.42f, 0.43f, 0.16f), FMath::FRandRange(11.f, 17.f), FMath::FRandRange(0.45f, 0.8f),
				Out * FMath::FRandRange(60.f, 130.f) + FVector(0.0, 0.0, 22.0) + Character->GetVelocity() * 0.7);
		}
	}
	SpawnImpact(Shot, bOwner);
}

void ULEPistolComponent::SpawnImpact(const FLEPistolShot& Shot, bool bOwner) const
{
	UWorld* World = GetWorld();
	if (!World || Shot.Kind == 0)
	{
		return;
	}
	const FVector At = Shot.End, Normal = Shot.Normal, Direction = Shot.Direction;
	if (Shot.Kind == 2)
	{
		// On the shooter's own machine at once, everywhere else when the shot arrives: the body jerks, bleeds and sounds
		// before the server's answer throws it down.
		const ALEZombieCharacter* Zombie = Cast<ALEZombieCharacter>(Shot.Target);
		const ELEHitRegion Region = Zombie ? Zombie->ClassifyHit(Shot.Bone, At) : Shot.Bone.ToString().Contains(TEXT("head")) ? ELEHitRegion::Head : ELEHitRegion::Chest;
		if (ALEZombieCharacter* Struck = Cast<ALEZombieCharacter>(Shot.Target))
		{
			Struck->Strike(Shot.Bone, At, Direction);
		}
		else
		{
			ULEBodyJoltComponent::Jolt(Shot.Target, Shot.Bone, Direction * (Region == ELEHitRegion::Head ? 4200.0 : 6400.0));
		}
		LEHitEffects::Bullet(this, At, Normal, Direction, Shot.Target, Shot.Bone, Region, bOwner);
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (PuffMaterial && PlaneMesh)
	{
		for (int32 i = 0; i < 2; ++i)
		{
			if (ALEImpactPuff* Puff = World->SpawnActor<ALEImpactPuff>(At + Normal * 4.0, FRotator::ZeroRotator, Params))
			{
				Puff->Setup(PlaneMesh, PuffMaterial, FLinearColor(0.36f, 0.33f, 0.29f, 0.55f), FMath::FRandRange(22.f, 40.f), FMath::FRandRange(0.6f, 1.f),
					Normal * FMath::FRandRange(40.f, 110.f) + FMath::VRand() * 20.0);
			}
		}
	}
	if (HoleMaterial)
	{
		const FRotator Facing = FRotationMatrix::MakeFromX(-Normal).Rotator();
		UGameplayStatics::SpawnDecalAtLocation(World, HoleMaterial, FVector(6.0, 3.2, 3.2), At, FRotator(Facing.Pitch, Facing.Yaw, FMath::FRandRange(0.f, 360.f)), 25.f);
	}
	EmitSound(ImpactSound, At, 0.7f, 3000.f, 0.12f);
}

void ULEPistolComponent::ThrowPart(UStaticMesh* Mesh, const FTransform& From, const FVector& Velocity, const FVector& Spin, float Life) const
{
	UWorld* World = GetWorld();
	if (!Mesh || !World)
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	AStaticMeshActor* Part = World->SpawnActor<AStaticMeshActor>(From.GetLocation(), From.Rotator(), Params);
	if (!Part)
	{
		return;
	}
	UStaticMeshComponent* Body = Part->GetStaticMeshComponent();
	Part->SetMobility(EComponentMobility::Movable);
	Body->SetStaticMesh(Mesh);
	// Falls on the world only: no pushing of characters, no blocking of bullets.
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionObjectType(ECC_PhysicsBody);
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Body->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Body->SetCanEverAffectNavigation(false);
	Body->SetSimulatePhysics(true);
	Body->SetPhysicsLinearVelocity(Velocity);
	Body->SetPhysicsAngularVelocityInDegrees(Spin);
	Part->SetLifeSpan(Life);
	if (Mesh == CasingMesh && CasingSound)
	{
		// The ring on the floor, when it has had time to fall.
		FTimerHandle Handle;
		TWeakObjectPtr<AActor> Weak(Part);
		TWeakObjectPtr<const ULEPistolComponent> Self(this);
		World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([Weak, Self]()
		{
			if (Weak.IsValid() && Self.IsValid())
			{
				Self->EmitSound(Self->CasingSound, Weak->GetActorLocation(), 0.35f, 900.f, 0.12f);
			}
		}), 0.62f, false);
	}
}

void ULEPistolComponent::EmitSound(USoundBase* Sound, const FVector& At, float Volume, float Range, float PitchSpread) const
{
	if (!Sound || !GetWorld() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	ULEPistolComponent* Self = const_cast<ULEPistolComponent*>(this);
	TObjectPtr<USoundAttenuation>& Slot = Self->Attenuations.FindOrAdd(FMath::RoundToInt(Range));
	if (!Slot)
	{
		USoundAttenuation* New = NewObject<USoundAttenuation>(Self);
		New->Attenuation.bAttenuate = true;
		New->Attenuation.bSpatialize = true;
		New->Attenuation.AttenuationShape = EAttenuationShape::Sphere;
		New->Attenuation.AttenuationShapeExtents = FVector(Range * 0.04f);
		New->Attenuation.FalloffDistance = Range;
		New->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		New->Attenuation.dBAttenuationAtMax = -50.f;
		Slot = New;
	}
	UGameplayStatics::PlaySoundAtLocation(this, Sound, At, FRotator::ZeroRotator, Volume, FMath::FRandRange(1.f - PitchSpread, 1.f + PitchSpread), 0.f, Slot);
}

// ------------------------------------------------------------------------------------------------ reload

void ULEPistolComponent::StartReload(bool bFromEmpty)
{
	ReloadTimeline = 0.f;
	ReloadStage = 0;
	bReloadFromEmpty = bFromEmpty;
	GunUpUntil = GetWorld()->GetTimeSeconds() + GetReloadTime();
}

void ULEPistolComponent::Server_Reload_Implementation()
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (!CanUseGun() || Ammo >= MagazineSize || Now < ServerReloadEnd)
	{
		return;
	}
	bReloadEmpty = Ammo <= 0;
	ServerReloadEnd = Now + (bReloadEmpty ? EmptyReloadTime : ReloadTime);
	ReloadSerial = ReloadSerial == 255 ? 1 : ReloadSerial + 1;
	if (!GetLECharacter()->IsLocallyControlled() && GetNetMode() != NM_DedicatedServer)
	{
		StartReload(bReloadEmpty); // the listen server sees it too
	}
}

void ULEPistolComponent::OnRep_ReloadSerial()
{
	if (ReloadSerial != 0 && HasBegunPlay())
	{
		StartReload(bReloadEmpty);
	}
}

void ULEPistolComponent::UpdateReload(float Dt)
{
	const ALECharacter* Character = GetLECharacter();
	// The server refills when its own clock says so, whatever the animation does.
	if (Character->HasAuthority() && ServerReloadEnd > 0.0 && GetWorld()->GetTimeSeconds() >= ServerReloadEnd)
	{
		ServerReloadEnd = -1.0;
		if (!Character->IsIncapacitated())
		{
			Ammo = MagazineSize;
		}
		if (!Character->IsLocallyControlled())
		{
			Client_SetAmmo(Ammo);
		}
	}
	auto Rest = [this]()
	{
		ReloadTimeline = -1.f;
		LeftHandFrame = FTransform::Identity;
		LeftGripFrom = LeftGripTo = ELEGrip::Pistol;
		LeftGripAlpha = 0.f;
		bMagazineVisible = true;
		bMagazineInHand = false;
	};
	RackAlpha = LEPistol::Approach(RackAlpha, ReloadTimeline > 1.36f && bReloadFromEmpty ? 1.f : 0.f, 4.5f, Dt);
	if (ReloadTimeline < 0.f)
	{
		return;
	}
	if (!CanUseGun())
	{
		// Knocked down or vaulting in the middle of it: start over later (the server still finishes a vault-reload).
		Rest();
		return;
	}
	ReloadTimeline += Dt;
	const float T = ReloadTimeline;
	const FVector Down = LEPistol::MagazineAxis;
	const FTransform Gun = Frame ? Frame->GetComponentTransform() : FTransform::Identity;

	// The left hand: down to the belt, up into view with a full magazine, into the well, heel of the hand under it, and
	// with an empty gun over the slide to rack it. Times in seconds; frames in weapon space.
	struct FKey { float Time; FVector At; FRotator Turn; ELEGrip Grip; };
	static const FKey Common[] = {
		{ 0.00f, FVector::ZeroVector, FRotator::ZeroRotator, ELEGrip::Pistol },
		{ 0.10f, FVector(-1.0, -2.5, -2.0), FRotator::ZeroRotator, ELEGrip::Pistol },
		{ 0.40f, FVector(-17.0, -10.0, -27.0), FRotator(-38.0, -18.0, 0.0), ELEGrip::Magazine },
		{ 0.50f, FVector(-17.0, -10.0, -27.0), FRotator(-38.0, -18.0, 0.0), ELEGrip::Magazine },
		{ 0.80f, FVector(-6.0, -6.0, -8.0), FRotator(-6.0, -10.0, 0.0), ELEGrip::Magazine },
		{ 0.96f, FVector(-2.85, 0.0, -9.6), FRotator::ZeroRotator, ELEGrip::Magazine },
		{ 1.12f, FVector(-1.43, 0.0, -4.8), FRotator::ZeroRotator, ELEGrip::Magazine },
		{ 1.22f, FVector(-1.43, 0.0, -4.8), FRotator::ZeroRotator, ELEGrip::Push },
		{ 1.30f, FVector::ZeroVector, FRotator::ZeroRotator, ELEGrip::Push },
		{ 1.37f, FVector::ZeroVector, FRotator::ZeroRotator, ELEGrip::Push } };
	static const FKey ToGrip[] = { { 1.68f, FVector::ZeroVector, FRotator::ZeroRotator, ELEGrip::Pistol } };
	static const FKey ToSlide[] = {
		{ 1.62f, FVector(-3.6, 0.0, 0.0), FRotator::ZeroRotator, ELEGrip::Slide },
		{ 1.68f, FVector(-4.3, 0.0, 0.0), FRotator::ZeroRotator, ELEGrip::Slide },
		{ 1.78f, FVector(-7.0, -1.5, 1.5), FRotator::ZeroRotator, ELEGrip::Slide },
		{ 2.08f, FVector::ZeroVector, FRotator::ZeroRotator, ELEGrip::Pistol } };
	TArray<FKey, TInlineAllocator<16>> Keys;
	Keys.Append(Common, UE_ARRAY_COUNT(Common));
	if (bReloadFromEmpty)
	{
		Keys.Append(ToSlide, UE_ARRAY_COUNT(ToSlide));
	}
	else
	{
		Keys.Append(ToGrip, UE_ARRAY_COUNT(ToGrip));
	}
	int32 Next = 1;
	while (Next < Keys.Num() - 1 && T > Keys[Next].Time)
	{
		++Next;
	}
	const FKey& A = Keys[Next - 1];
	const FKey& B = Keys[Next];
	const float Alpha = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((T - A.Time) / (B.Time - A.Time), 0.f, 1.f));
	LeftHandFrame.Blend(FTransform(A.Turn, A.At), FTransform(B.Turn, B.At), Alpha);
	LeftGripFrom = A.Grip;
	LeftGripTo = B.Grip;
	LeftGripAlpha = Alpha;

	if (ReloadStage == 0 && T > 0.27f)
	{
		// The empty magazine drops out by its own weight.
		ReloadStage = 1;
		bMagazineVisible = false;
		ThrowPart(MagazineMesh, FTransform(Gun.GetRotation(), Gun.TransformPosition(Down * 5.0)), Gun.TransformVector(Down * 95.0) + Character->GetVelocity(),
			FVector(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-160.f, 160.f), 0.f), 15.f);
		EmitSound(MagOutSound, Gun.GetLocation(), 0.6f, 1200.f);
		Position.Velocity += FVector(0.0, 0.0, 14.0);
		Rotation.Velocity += FVector(35.0, 20.0, 0.0);
	}
	if (ReloadStage == 1 && T > 0.46f)
	{
		ReloadStage = 2;
		bMagazineVisible = true; // the fresh one, in the left hand
		bMagazineInHand = true;
	}
	if (ReloadStage == 2 && T > 1.29f)
	{
		ReloadStage = 3;
		bMagazineInHand = false;
		EmitSound(MagInSound, Gun.GetLocation(), 0.7f, 1200.f);
		Position.Velocity += FVector(0.0, 0.0, 48.0);
		Rotation.Velocity += FVector(-40.0, 70.0, 0.0);
	}
	if (ReloadStage == 3 && bReloadFromEmpty && T > 1.68f)
	{
		ReloadStage = 4;
		bSlideLocked = false;
		SlideTime = 0.026f; // runs forward
		EmitSound(SlideSound, Gun.GetLocation(), 0.7f, 1200.f);
		Rotation.Velocity += FVector(0.0, -85.0, 0.0);
		Position.Velocity += FVector(24.0, 0.0, 0.0);
	}
	if (T >= GetReloadTime())
	{
		Rest();
		bSlideLocked = false;
		if (!Character->HasAuthority())
		{
			Ammo = MagazineSize; // Client_SetAmmo confirms
		}
	}
}

// ------------------------------------------------------------------------------------------------ hands on the world

void ULEPistolComponent::UpdateContacts(float Dt)
{
	ALECharacter* Character = GetLECharacter();
	const ULECharacterMovementComponent* Move = Character->GetLEMovement();
	const ULEParkourComponent* Parkour = Character->FindComponentByClass<ULEParkourComponent>();
	const USkeletalMeshComponent* Body = Character->GetVisibleBody();
	if (!Body || !Body->GetSkeletalMeshAsset())
	{
		return;
	}
	if (ArmBones[0][0].IsNone())
	{
		const FReferenceSkeleton& Ref = Body->GetSkeletalMeshAsset()->GetRefSkeleton();
		static const TCHAR* Names[2][3] = { { TEXT("RightArm"), TEXT("RightForeArm"), TEXT("RightHand") }, { TEXT("LeftArm"), TEXT("LeftForeArm"), TEXT("LeftHand") } };
		for (int32 i = 0; i < Ref.GetNum(); ++i)
		{
			for (int32 s = 0; s < 2; ++s)
			{
				for (int32 b = 0; b < 3; ++b)
				{
					if (Ref.GetBoneName(i).ToString().EndsWith(Names[s][b]))
					{
						ArmBones[s][b] = Ref.GetBoneName(i);
					}
				}
			}
		}
		if (ArmBones[0][0].IsNone() || ArmBones[1][0].IsNone())
		{
			return;
		}
	}
	const UWorld* World = GetWorld();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LEHandContact), false, Character);
	const FVector Up = FVector::UpVector;
	for (FLEHandContact& Contact : Contacts)
	{
		Contact.bWanted = false;
	}

	FVector Ledge, Normal;
	ELETraversalType Type = ELETraversalType::None;
	int32 Serial = 0;
	const bool bGunInHand = bDrawn && bHasRig && !Character->IsCompanion();
	float WantClimb = 0.f;
	if (Parkour && !Character->IsKnockedDown() && Parkour->GetActiveLedge(Ledge, Normal, Type, Serial))
	{
		const FVector Into = -FVector(Normal.X, Normal.Y, 0.0).GetSafeNormal();
		const FVector Right = FVector::CrossProduct(Up, Into);
		// Low and middle vaults: the left hand carries the body over, the gun hand swings with it. Everything higher takes both.
		const bool bVault = Type == ELETraversalType::LowVault || Type == ELETraversalType::Vault;
		if (Serial != LedgeSerial)
		{
			LedgeSerial = Serial;
			const double Centre = FMath::Clamp(FVector::DotProduct(Character->GetActorLocation() - Ledge, Right), -40.0, 40.0);
			for (int32 s = 0; s < 2; ++s)
			{
				bLedgePoint[s] = false;
				for (const double Wide : { 21.0, 12.0 })
				{
					const FVector P = Ledge + Right * (Centre + (s == 0 ? Wide : -Wide));
					FHitResult Hit;
					if (World->LineTraceSingleByChannel(Hit, P + Into * 7.0 + Up * 30.0, P + Into * 7.0 - Up * 15.0, ECC_Visibility, Params) && !Hit.bStartPenetrating)
					{
						LedgePoint[s] = FVector(P.X, P.Y, Hit.ImpactPoint.Z);
						bLedgePoint[s] = true;
						break;
					}
				}
			}
		}
		for (int32 s = 0; s < 2; ++s)
		{
			if (bLedgePoint[s] && (s == 1 || !bVault || !bGunInHand))
			{
				Contacts[s].bWanted = true;
				Contacts[s].Grip = ELEGrip::Flat;
				Contacts[s].Surface = FTransform(FRotationMatrix::MakeFromXZ(Into, Up).ToQuat(), LedgePoint[s]);
			}
		}
	}
	else if (Move->IsOnLadder())
	{
		// (Near its top the ladder can no longer be grabbed, but the climber is still on it.)
		if (ALELadder* Found = ALELadder::FindLadderAt(World, Character->GetActorLocation(), Character->GetSimpleCollisionHalfHeight()))
		{
			ClimbedLadder = Found;
		}
		if (const ALELadder* Ladder = ClimbedLadder.Get())
		{
			const FTransform L = Ladder->GetActorTransform();
			const FVector Inward = Ladder->GetInward();
			const FVector Side = FVector::CrossProduct(Up, Inward);
			const double Feet = L.InverseTransformPosition(Character->GetActorLocation()).Z - Character->GetSimpleCollisionHalfHeight();
			const int32 Last = FMath::Max(1, FMath::CeilToInt(Ladder->Height / 30.f) - 1);
			// Hands and feet go from rung to rung, each on every second one.
			auto Step = [&](FLEHandContact& Contact, int32 Rung, const FVector& At, const FQuat& Facing, float Time, float Lift)
			{
				if (Contact.Rung == INDEX_NONE)
				{
					Contact.Travel = 1.f;
				}
				else if (Contact.Rung != Rung)
				{
					Contact.From = Contact.Surface.GetLocation();
					Contact.FromTurn = Contact.Surface.GetRotation();
					Contact.Travel = 0.f;
				}
				Contact.Rung = Rung;
				Contact.Travel = FMath::Min(1.f, Contact.Travel + Dt / Time);
				const float A = FMath::SmoothStep(0.f, 1.f, Contact.Travel);
				const bool bThere = Contact.Travel >= 1.f;
				Contact.Surface = FTransform(bThere ? Facing : FQuat::Slerp(Contact.FromTurn, Facing, A),
					bThere ? At : FMath::Lerp(Contact.From, At, A) - Inward * (Lift * FMath::Sin(A * UE_PI)));
				Contact.bWanted = true;
			};
			for (int32 s = 0; s < 2; ++s)
			{
				const double Shoulder = L.InverseTransformPosition(Body->GetBoneLocation(ArmBones[s][0])).Z;
				int32 Rung = FMath::FloorToInt((Shoulder + 28.0) / 30.0);
				Rung -= (Rung + s) & 1;
				Rung = FMath::Clamp(Rung, 1, FMath::FloorToInt((Ladder->Height + 80.f) / 30.f));
				// Above the last rung: round the rails, which stand 1 m above the roof.
				const bool bRail = Rung > Last;
				const double Out = s == 0 ? 1.0 : -1.0;
				const FVector At = L.TransformPosition(FVector(-4.0, Out * (bRail ? Ladder->Width * 0.5 : 15.0), Rung * 30.0));
				const FQuat Facing = bRail ? FRotationMatrix::MakeFromXZ(Inward, Side * Out).ToQuat() : FRotationMatrix::MakeFromXZ(Inward, Up).ToQuat();
				Step(Contacts[s], Rung, At, Facing, 0.14f, 7.f);
				Contacts[s].Grip = ELEGrip::Rung;

				int32 Foot = FMath::FloorToInt((Feet + 42.0) / 30.0);
				Foot -= (Foot + s + 1) & 1;
				Foot = FMath::Clamp(Foot, 0, Last);
				Step(FootContacts[s], Foot, L.TransformPosition(FVector(-17.0, Out * 11.0, Foot * 30.0 + 11.0)), FQuat::Identity, 0.16f, 9.f);
			}
			ClimbInward = Inward;
			WantClimb = Feet < Ladder->Height - 6.f ? 1.f : 0.f;
		}
	}
	else if (Move->IsSliding() && !IsReloading() && !(Character->IsLocallyControlled() ? WantsGunUp() : bAiming))
	{
		// Sliding: the free hand trails on the floor beside the hip.
		const FVector Along = Character->GetVelocity().GetSafeNormal2D();
		const FVector Left = FVector::CrossProduct(Along, Up);
		const FVector Shoulder = Body->GetBoneLocation(ArmBones[1][0]);
		const FVector P = Shoulder + Left * 24.0 - Along * 14.0;
		FHitResult Hit;
		if (!Along.IsNearlyZero() && World->LineTraceSingleByChannel(Hit, P, P - Up * 110.0, ECC_Visibility, Params) && !Hit.bStartPenetrating)
		{
			Contacts[1].bWanted = true;
			Contacts[1].Grip = ELEGrip::Flat;
			Contacts[1].Surface = FTransform(FRotationMatrix::MakeFromZX(Hit.ImpactNormal, Along + Left * 0.9).ToQuat(), Hit.ImpactPoint);
		}
	}

	for (int32 s = 0; s < 2; ++s)
	{
		FLEHandContact& Contact = Contacts[s];
		if (!Move->IsOnLadder())
		{
			Contact.Rung = INDEX_NONE;
			FootContacts[s].Rung = INDEX_NONE;
		}
		float Want = 0.f;
		if (Contact.bWanted)
		{
			// Only as far as the arm goes; let go once the shoulder has passed over the hand.
			const FVector Shoulder = Body->GetBoneLocation(ArmBones[s][0]);
			const FVector Elbow = Body->GetBoneLocation(ArmBones[s][1]);
			const float Arm = static_cast<float>(FVector::Dist(Shoulder, Elbow) + FVector::Dist(Elbow, Body->GetBoneLocation(ArmBones[s][2]))) + 12.f;
			const FVector To = Contact.Surface.GetLocation() - Shoulder;
			Want = 1.f - FMath::SmoothStep(0.98f * Arm, 1.25f * Arm, static_cast<float>(To.Size()));
			const float Ahead = static_cast<float>(FVector::DotProduct(To, Contact.Surface.GetUnitAxis(EAxis::X)));
			if (Contact.Grip == ELEGrip::Rung)
			{
				Want *= FMath::SmoothStep(-16.f, 4.f, Ahead);
			}
			if (Contact.Grip == ELEGrip::Flat && !Move->IsSliding())
			{
				Want *= FMath::SmoothStep(-34.f, -14.f, Ahead);
				Contact.Hang = FMath::FInterpTo(Contact.Hang, FMath::Clamp((static_cast<float>(To.Z) + 12.f) / 34.f, 0.f, 1.f), Dt, 14.f);
			}
			else
			{
				Contact.Hang = 0.f;
			}
		}
		Contact.Weight = LEPistol::Approach(Contact.Weight, Want, Want > Contact.Weight ? 9.f : 6.5f, Dt);
	}
	ClimbWeight = LEPistol::Approach(ClimbWeight, WantClimb, WantClimb > ClimbWeight ? 6.f : 5.f, Dt);
}

// ------------------------------------------------------------------------------------------------ handling

void ULEPistolComponent::UpdateFreeAim(float Dt)
{
	ALECharacter* Character = GetLECharacter();
	AController* Controller = Character->GetController();
	if (!Controller)
	{
		return;
	}
	// Recoil climb eases into the control rotation over a few frames.
	FVector2D Climb = PendingClimb * FMath::Min(1.f, Dt * 22.f);
	PendingClimb -= Climb;
	ClimbToReturn += Climb * RecoilReturn.X;
	// Once the jump is over the hands bring part of it back; pulling down oneself counts towards it.
	SinceShot += Dt;
	Heat = FMath::Max(0.f, Heat - Dt * (SinceShot > 0.22f ? 4.f : 0.6f));
	if (SinceShot > 0.1f)
	{
		const FVector2D Back = ClimbToReturn * FMath::Min(1.f, Dt * static_cast<float>(RecoilReturn.Y));
		ClimbToReturn -= Back;
		Climb -= Back;
	}
	FRotator Control = Controller->GetControlRotation();
	if (!Climb.IsNearlyZero(1e-4))
	{
		Control.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Control.Pitch) + Climb.Y, -88.0, 88.0);
		Control.Yaw += Climb.X;
		Controller->SetControlRotation(Control);
	}
	if (bHasLastAim)
	{
		const FRotator Turn = (Control - LastAim).GetNormalized();
		if (const double Pulled = Turn.Pitch - Climb.Y; Pulled < 0.0)
		{
			ClimbToReturn.Y = FMath::Max(0.0, ClimbToReturn.Y + Pulled);
		}
		// The camera stays where it was; the gun has turned.
		if (FMath::Abs(Turn.Yaw) < 60.0 && FMath::Abs(Turn.Pitch) < 60.0)
		{
			ViewLag -= FVector2D(Turn.Yaw, Turn.Pitch);
			// The gun's weight: it trails its own aim a little and swings past it when the turn stops.
			Rotation.Velocity += FVector(Turn.Yaw * 1.6, -Turn.Pitch * 2.6, -Turn.Yaw * 2.6) * Ready;
			Position.Velocity += FVector(0.0, -Turn.Yaw * 0.55, -Turn.Pitch * 0.45) * Ready;
		}
	}
	LastAim = Control;
	bHasLastAim = true;

	const FVector2D Zone = FMath::Lerp(DeadZone, DeadZoneAiming, Aim) * Ready;
	const float Follow = FMath::Lerp(static_cast<float>(RecentreSpeed.X), static_cast<float>(RecentreSpeed.Y), Aim) + (1.f - Ready) * 14.f;
	ViewLag *= FMath::Exp(-Follow * Dt);
	// Outside the zone (an ellipse) the view is dragged along.
	const FVector2D Norm(ViewLag.X / FMath::Max(Zone.X, 0.05), ViewLag.Y / FMath::Max(Zone.Y, 0.05));
	const double Outside = Norm.Size();
	if (Outside > 1.0)
	{
		ViewLag /= Outside;
	}
}

void ULEPistolComponent::UpdateHandling(float Dt)
{
	ALECharacter* Character = GetLECharacter();
	const ULECharacterMovementComponent* Move = Character->GetLEMovement();
	USkeletalMeshComponent* Body = Character->GetVisibleBody();
	const bool bOwner = Character->IsLocallyControlled();
	const FVector Velocity = Character->GetVelocity();
	const float Speed = static_cast<float>(Velocity.Size2D());

	// Up in front, or carried by the running / climbing body.
	const bool bRunning = bOwner ? Move->IsSprinting() : Speed > 600.f;
	UpdateContacts(Dt);
	const bool bUp = CanUseGun() && !(bRunning && !WantsGunUp() && !IsReloading());
	Ready = LEPistol::Approach(Ready, bUp ? 1.f : 0.f, bUp ? 6.5f : 5.f, Dt);
	const bool bAimNow = bUp && !IsReloading() && (bOwner ? bAimHeld : bAiming);
	Aim = LEPistol::Approach(Aim, bAimNow ? 1.f : 0.f, 6.5f, Dt);

	// Eye and aim.
	FVector Eye;
	FRotator AimRotation = Character->GetBaseAimRotation();
	if (bOwner && Character->GetCamera())
	{
		Eye = Character->GetCamera()->GetComponentLocation();
	}
	else
	{
		const FName Head = Character->GetBodycam() ? Character->GetBodycam()->HeadBoneName : NAME_None;
		Eye = Body && Body->GetBoneIndex(Head) != INDEX_NONE ? Body->GetBoneLocation(Head) + Character->GetActorForwardVector() * 9.0 + FVector(0.0, 0.0, 5.0)
			: Character->GetActorLocation() + FVector(0.0, 0.0, Character->BaseEyeHeight);
	}
	const FQuat AimQuat = AimRotation.Quaternion();

	// Inertia: accelerating, braking, strafing and landing push the gun the other way.
	const FVector Accel = Dt > 0.f ? (Velocity - LastVelocity) / FMath::Max(Dt, 0.004f) : FVector::ZeroVector;
	LastVelocity = Velocity;
	const FVector Local = AimQuat.UnrotateVector(Accel.GetClampedToMaxSize(40000.0));
	Position.Velocity -= Local * (0.011 * Dt * 60.0 / 10.0);
	Rotation.Velocity += FVector(Local.Y * 0.012, -Local.Z * 0.010 - Local.X * 0.004, 0.0) * (Dt * 60.0 / 10.0);

	Position.Step(Dt, static_cast<float>(Spring.X), static_cast<float>(Spring.Y));
	Rotation.Step(Dt, static_cast<float>(Spring.X) * 1.15f, static_cast<float>(Spring.Y) * 0.95f);
	Position.Value = Position.Value.GetClampedToMaxSize(9.0);
	Rotation.Value = FVector(FMath::Clamp(Rotation.Value.X, -14.0, 14.0), FMath::Clamp(Rotation.Value.Y, -12.0, 18.0), FMath::Clamp(Rotation.Value.Z, -12.0, 12.0));

	// Steps and breathing.
	const float Steady = FMath::Lerp(1.3f, 0.4f, Aim) * (Character->bIsCrouched ? 0.65f : 1.f);
	const float Walk = Move->IsMovingOnGround() && !Move->IsSliding() ? FMath::Clamp(Speed / 550.f, 0.f, 1.3f) : 0.f;
	StepPhase = FMath::Fmod(StepPhase + Dt * FMath::Lerp(1.5f, 2.5f, FMath::Min(1.f, Speed / 550.f)) * UE_TWO_PI * (Walk > 0.05f ? 1.f : 0.f), UE_TWO_PI * 100.f);
	SwayTime += Dt;
	const FVector StepOffset = FVector(0.35 * FMath::Sin(StepPhase * 2.f), 0.95 * FMath::Sin(StepPhase), -0.75 * FMath::Abs(FMath::Cos(StepPhase))) * (Walk * Steady);
	const FVector StepTurn = FVector(1.5 * FMath::Sin(StepPhase), 0.8 * FMath::Sin(StepPhase * 2.f), 0.9 * FMath::Cos(StepPhase)) * (Walk * Steady);
	const FVector Breath = FVector(0.0, FMath::PerlinNoise1D(SwayTime * 0.45f) * 0.8, FMath::PerlinNoise1D(SwayTime * 0.55f + 41.f) * 0.9) * Steady;

	// Walls.
	const FVector Offset = FMath::Lerp(HipOffset, AimOffset, FMath::SmoothStep(0.f, 1.f, Aim));
	{
		const FVector Side(0.0, Offset.Y, Offset.Z);
		const FVector From = Eye + AimQuat.RotateVector(Side * 0.6);
		const float Need = static_cast<float>(Offset.X) + BarrelClearance;
		const FVector To = Eye + AimQuat.RotateVector(Side + FVector(Need, 0.0, 2.5));
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LEPistolWall), false, Character);
		FHitResult Hit;
		float Push = 0.f;
		if (Ready > 0.05f && GetWorld()->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(2.5f), Params))
		{
			Push = Hit.bStartPenetrating ? Need : Need * (1.f - Hit.Time);
		}
		WallPush = FMath::FInterpTo(WallPush, FMath::Min(Push, 11.f), Dt, 16.f);
		WallTilt = FMath::FInterpTo(WallTilt, FMath::Clamp((Push - 9.f) / 18.f, 0.f, 1.f), Dt, 12.f);
	}

	// Reload: the gun comes up and turns its well towards the left hand.
	const float Busy = IsReloading() ? FMath::SmoothStep(0.f, 1.f, FMath::Min(ReloadTimeline / 0.26f, (GetReloadTime() - ReloadTimeline) / 0.32f)) : 0.f;
	const float Rack = FMath::SmoothStep(0.f, 1.f, RackAlpha);
	const FVector WorkPlace = FMath::Lerp(ReloadOffset, FVector(31.0, 2.5, -14.0), Rack);
	const FVector WorkTurn = FMath::Lerp(FVector(ReloadTurn.Roll, ReloadTurn.Pitch, ReloadTurn.Yaw), FVector(12.0, 10.0, 6.0), Rack);
	// In the right hand alone until it is aimed or worked on.
	Support = FMath::Max(FMath::SmoothStep(0.f, 1.f, Aim), Busy);
	const FVector OneHand = FVector(HipTurn.Roll, HipTurn.Pitch, HipTurn.Yaw) * (1.f - Support);

	const FVector Place = FMath::Lerp(Offset, WorkPlace, Busy) + Position.Value + StepOffset + FVector(-WallPush, 0.0, 0.0) + FVector(-3.0, 0.0, -2.0) * WallTilt;
	const FVector Turn = Rotation.Value + StepTurn + Breath + OneHand + WorkTurn * Busy + FVector(-10.0, 62.0, 0.0) * WallTilt;
	const FQuat Offsets = FRotator(Turn.Y, Turn.Z, Turn.X).Quaternion();
	const FTransform Gun(AimQuat * Offsets, Eye + AimQuat.RotateVector(Place));

	if (ULERetargetAnimInstance* Anim = Body ? Cast<ULERetargetAnimInstance>(Body->GetAnimInstance()) : nullptr)
	{
		const FTransform ToBody = Body->GetComponentTransform();
		FLEWeaponBodyPose Pose;
		const bool bGun = bHasRig && Frame && !Character->IsCompanion();
		const float Smooth = bGun ? FMath::SmoothStep(0.f, 1.f, Ready) : 0.f;
		const float OnRight = FMath::SmoothStep(0.f, 1.f, Contacts[0].Weight), OnLeft = FMath::SmoothStep(0.f, 1.f, Contacts[1].Weight);
		const bool bHolding = bGun && Frame->IsVisible();
		auto SurfaceGrip = [](const FLEHandContact& Contact, ELEHand Hand)
		{
			return Contact.Grip == ELEGrip::Flat ? FLEGripPose::Lerp(FLEGripPose::Get(ELEGrip::Flat, Hand), FLEGripPose::Get(ELEGrip::Hang, Hand), Contact.Hang)
				: FLEGripPose::Get(Contact.Grip, Hand);
		};

		// Right hand: on the gun; on a ledge the gun lies on its side under the palm.
		FTransform RightTarget = Gun;
		if (OnRight > 0.f)
		{
			const FTransform OnSurface = bHolding
				? FTransform(FRotator(16.0 * Contacts[0].Hang, -14.0, -90.0), FVector(4.5, -1.0, 3.5)) * Contacts[0].Surface
				: Contacts[0].Surface;
			RightTarget.Blend(Smooth > 0.01f ? Gun : OnSurface, OnSurface, OnRight);
		}
		Pose.RightGrip = bHolding || !(OnRight > 0.f) ? FLEGripPose::Pistol(ELEHand::Right) : SurfaceGrip(Contacts[0], ELEHand::Right);
		if (bHolding)
		{
			// The elbow stays down and out however the gun is turned (reload, lying on a ledge).
			const FVector Elbow = FMath::Lerp(Gun.GetRotation().RotateVector(FLEGripPose::Pistol(ELEHand::Right).Pole),
				AimQuat.RotateVector(FVector(-0.3, 0.3, -1.0)), FMath::Max(Busy, OnRight));
			Pose.RightGrip.Pole = RightTarget.GetRotation().UnrotateVector(Elbow);
		}
		Pose.Weapon = RightTarget.GetRelativeTransform(ToBody);
		Pose.RightArm = FMath::Lerp(Smooth, 1.f, OnRight);
		Pose.RightFingers = bHolding ? 1.f : OnRight; // still holding it while running

		// Left hand: loose at the side, on the gun, busy with the magazine, or on the world.
		const float LeftOnGun = Smooth * Support;
		FTransform LeftTarget = LeftHandFrame * Gun;
		FLEGripPose LeftGrip = FLEGripPose::Lerp(FLEGripPose::Get(LeftGripFrom, ELEHand::Left), FLEGripPose::Get(LeftGripTo, ELEHand::Left), LeftGripAlpha);
		if (OnLeft > 0.f)
		{
			const FLEGripPose Surface = SurfaceGrip(Contacts[1], ELEHand::Left);
			const FTransform From = LeftOnGun > 0.01f ? LeftTarget : Contacts[1].Surface;
			LeftTarget.Blend(From, Contacts[1].Surface, OnLeft);
			LeftGrip = LeftOnGun > 0.01f ? FLEGripPose::Lerp(LeftGrip, Surface, OnLeft) : Surface;
		}
		Pose.LeftGrip = LeftGrip;
		Pose.LeftWeapon = LeftTarget.GetRelativeTransform(ToBody);
		Pose.LeftArm = FMath::Lerp(LeftOnGun, 1.f, OnLeft);
		Pose.LeftFingers = Pose.LeftArm;
		Pose.Trigger = FMath::Clamp(TriggerPull, 0.f, 1.f);
		Pose.SpineAim = bOwner ? 0.f : 0.45f * Smooth * (1.f - OnRight);
		Pose.Climb = ClimbWeight;
		if (ClimbWeight > 0.f)
		{
			Pose.FootForward = ToBody.InverseTransformVectorNoScale(ClimbInward);
			for (int32 i = 0; i < 2; ++i)
			{
				Pose.Foot[i] = ToBody.InverseTransformPosition(FootContacts[i].Surface.GetLocation());
			}
		}
		if (const ULEAbilityComponent* Abilities = Character->GetAbilities())
		{
			Abilities->AddToPose(Pose);
		}
		Anim->WeaponPose = Pose;
	}
}

void ULEPistolComponent::UpdateParts(float Dt)
{
	if (!Frame)
	{
		return;
	}
	const ALECharacter* Character = GetLECharacter();
	// Both hands are needed on a ladder: the gun is in its holster.
	const bool bShow = !Character->IsCompanion() && (bDrawn || Ready > 0.05f) && !Character->GetLEMovement()->IsOnLadder();
	if (Frame->IsVisible() != bShow)
	{
		Frame->SetVisibility(bShow, false);
		Slide->SetVisibility(bShow, false);
		Trigger->SetVisibility(bShow, false);
		if (Lamp)
		{
			Lamp->SetVisibility(bShow, false);
		}
	}
	Magazine->SetVisibility(bShow && bMagazineVisible, false);

	// Slide: back in 25 ms, forward in 45 ms; stays back on an empty magazine.
	SlideTime += Dt;
	float Back = 0.f;
	if (SlideTime < 0.025f)
	{
		Back = SlideTime / 0.025f;
	}
	else if (bSlideLocked)
	{
		Back = 0.96f;
	}
	else if (SlideTime < 0.075f)
	{
		Back = 1.f - (SlideTime - 0.025f) / 0.05f;
	}
	Slide->SetRelativeLocation(FVector(-Back * LEPistol::SlideTravel, 0.0, 0.0));

	const bool bOwner = Character->IsLocallyControlled();
	TriggerPull = FMath::FInterpTo(TriggerPull, bOwner && bFireHeld ? 1.f : (Aim > 0.5f ? 0.55f : 0.f), Dt, bFireHeld ? 30.f : 9.f);
	Trigger->SetRelativeRotation(FRotator(FMath::Max(0.f, TriggerPull - 0.5f) * 2.f * -14.f, 0.0, 0.0));

	if (bMagazineInHand)
	{
		Magazine->SetRelativeLocationAndRotation(LeftHandFrame.GetLocation(), LeftHandFrame.GetRotation());
	}
	else
	{
		Magazine->SetRelativeLocationAndRotation(FVector::ZeroVector, FQuat::Identity);
	}

	// Flash: two or three frames.
	const bool bFlash = FlashTime < 0.035f;
	FlashTime += Dt;
	for (UStaticMeshComponent* Plane : FlashPlanes)
	{
		Plane->SetVisibility(bFlash && bShow);
	}
	FlashLight->SetVisibility(bFlash && bShow);
	FlashLight->SetIntensity(bFlash ? 85.f * (1.f - FlashTime / 0.07f) : 0.f);
}

void ULEPistolComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ALECharacter* Character = GetLECharacter();
	if (!Character || DeltaTime <= 0.f || !Character->GetLEMovement())
	{
		return;
	}
	UpdateReload(DeltaTime);
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const bool bOwner = Character->IsLocallyControlled() && Character->IsPlayerControlled();
	if (bOwner)
	{
		UpdateFreeAim(DeltaTime);
		const bool bNewAiming = bAimHeld && CanUseGun();
		if (bNewAiming != bAiming)
		{
			bAiming = bNewAiming;
			if (!Character->HasAuthority())
			{
				Server_SetAiming(bAiming);
			}
		}
	}
	UpdateHandling(DeltaTime);
	UpdateParts(DeltaTime);
	if (bOwner)
	{
		TryFire();
	}
}

FString ULEPistolComponent::Describe() const
{
	const ALECharacter* Character = GetLECharacter();
	if (!Character || !Frame)
	{
		return TEXT("no gun");
	}
	const FVector Forward = Frame->GetForwardVector();
	const FRotator View = Character->GetBaseAimRotation();
	const FRotator Gun = Forward.Rotation();
	const FRotator Off = (Gun - View).GetNormalized();
	const FVector Eye = Character->GetCamera()->GetComponentLocation();
	const FVector InView = View.UnrotateVector(Frame->GetComponentLocation() - Eye);
	return FString::Printf(TEXT("hands %.2f/%.2f hang %.2f ammo %d ready %.2f aim %.2f support %.2f climb %.2f wall %.2f push %.1f gun-aim yaw %.1f pitch %.1f camera-aim yaw %.1f pitch %.1f gun in view (%.1f %.1f %.1f) reload %.2f slide %s"),
		Contacts[0].Weight, Contacts[1].Weight, Contacts[1].Hang, Ammo, Ready, Aim, Support, ClimbWeight, WallTilt, WallPush, Off.Yaw, Off.Pitch, ViewLag.X, ViewLag.Y, InView.X, InView.Y, InView.Z, ReloadTimeline, bSlideLocked ? TEXT("locked") : TEXT("closed"));
}

// ------------------------------------------------------------------------------------------------ impact puff

ALEImpactPuff::ALEImpactPuff()
{
	PrimaryActorTick.bCanEverTick = true;
	Plane = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Plane"));
	RootComponent = Plane;
	Plane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Plane->SetCastShadow(false);
	Plane->SetCanEverAffectNavigation(false);
}

void ALEImpactPuff::Setup(UStaticMesh* PlaneMesh, UMaterialInterface* Material, const FLinearColor& Colour, float InSize, float InLife, const FVector& InVelocity)
{
	Plane->SetStaticMesh(PlaneMesh);
	MID = UMaterialInstanceDynamic::Create(Material, this);
	MID->SetVectorParameterValue(TEXT("Colour"), Colour);
	MID->SetScalarParameterValue(TEXT("Seed"), FMath::FRand());
	Plane->SetMaterial(0, MID);
	Size = InSize;
	Life = FMath::Max(0.05f, InLife);
	Drift = InVelocity;
	Turn = FMath::FRandRange(0.f, 360.f);
	SetLifeSpan(Life + 0.1f);
	Tick(0.f);
}

void ALEImpactPuff::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const float T = FMath::Clamp(Age / Life, 0.f, 1.f);
	Drift *= FMath::Exp(-3.f * DeltaSeconds);
	FVector Location = GetActorLocation() + Drift * DeltaSeconds;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (PC->PlayerCameraManager)
		{
			const FVector ToCamera = (PC->PlayerCameraManager->GetCameraLocation() - Location).GetSafeNormal();
			SetActorLocationAndRotation(Location, FRotationMatrix::MakeFromZ(ToCamera).ToQuat() * FQuat(FVector::UpVector, FMath::DegreesToRadians(Turn)));
		}
	}
	SetActorScale3D(FVector(Size * (0.35f + 0.65f * FMath::Sqrt(T)) / 100.f * 2.f));
	if (MID)
	{
		MID->SetScalarParameterValue(TEXT("Fade"), FMath::Square(1.f - T));
	}
}

// ------------------------------------------------------------------------------------------------ body jolt

ULEBodyJoltComponent::ULEBodyJoltComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void ULEBodyJoltComponent::Jolt(AActor* Target, FName Bone, const FVector& Impulse)
{
	const FString Where = Bone.ToString();
	if (!Target || CVarBodyJolt.GetValueOnGameThread() == 0 || Where.Contains(TEXT("Leg")) || Where.Contains(TEXT("Foot")) || Where.Contains(TEXT("Toe")))
	{
		return; // legs carry the body: how one gives way is the clip's business
	}
	USkeletalMeshComponent* Body = nullptr;
	if (const ALECharacter* Player = Cast<ALECharacter>(Target))
	{
		if (Player->IsLocallyControlled())
		{
			return; // the camera sits on this body's head
		}
		Body = Player->GetVisibleBody();
	}
	else if (const ACharacter* Character = Cast<ACharacter>(Target))
	{
		Body = Character->GetMesh();
	}
	if (!Body || !Body->GetPhysicsAsset() || Body->IsSimulatingPhysics())
	{
		return;
	}
	FName Spine = NAME_None;
	for (int32 i = 0; i < Body->GetNumBones(); ++i)
	{
		const FName Name = Body->GetBoneName(i);
		if (Name.ToString().EndsWith(TEXT("Spine")) || Name.ToString().EndsWith(TEXT("Spine1")))
		{
			if (Body->GetBodyInstance(Name))
			{
				Spine = Name;
				break;
			}
		}
	}
	if (Spine.IsNone())
	{
		return;
	}
	ULEBodyJoltComponent* Self = Target->FindComponentByClass<ULEBodyJoltComponent>();
	if (!Self)
	{
		Self = NewObject<ULEBodyJoltComponent>(Target);
		Self->RegisterComponent();
	}
	Self->Mesh = Body;
	Self->Root = Spine;
	Self->Age = 0.f;
	if (!Self->bRunning)
	{
		Self->bRunning = true;
		Self->OldCollision = Body->GetCollisionEnabled();
		Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Body->SetAllBodiesBelowSimulatePhysics(Spine, true, true);
	}
	Body->SetAllBodiesBelowPhysicsBlendWeight(Spine, 0.6f, false, true);
	const FName HitBone = !Bone.IsNone() && Body->GetBodyInstance(Bone) && Body->BoneIsChildOf(Bone, Spine) ? Bone : Spine;
	Body->AddImpulse(Impulse, HitBone);
}

void ULEBodyJoltComponent::Stop()
{
	if (USkeletalMeshComponent* Body = Mesh.Get(); Body && bRunning)
	{
		Body->SetAllBodiesBelowPhysicsBlendWeight(Root, 0.f, false, true);
		Body->SetAllBodiesBelowSimulatePhysics(Root, false, true);
		if (Body->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
		{
			Body->SetCollisionEnabled(OldCollision);
		}
	}
	bRunning = false;
}

void ULEBodyJoltComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	constexpr float Duration = 0.45f;
	Age += DeltaTime;
	USkeletalMeshComponent* Body = Mesh.Get();
	if (!Body || Age >= Duration)
	{
		Stop();
		DestroyComponent();
		return;
	}
	Body->SetAllBodiesBelowPhysicsBlendWeight(Root, 0.6f * FMath::Square(1.f - Age / Duration), false, true);
}

void ULEBodyJoltComponent::OnComponentDestroyed(bool bDestroyingHierarchy)
{
	Stop();
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}
