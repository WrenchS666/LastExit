#include "Player/LEFlashlightComponent.h"

#include "Camera/CameraComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Player/LECharacter.h"
#include "Weapon/LEPistolComponent.h"
#include "World/LEStormWeather.h"

ULEFlashlightComponent::ULEFlashlightComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

void ULEFlashlightComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULEFlashlightComponent, bOn);
}

void ULEFlashlightComponent::BeginPlay()
{
	Super::BeginPlay();
	const ALECharacter* Character = Cast<ALECharacter>(GetOwner());
	if (Character && Character->HasAuthority())
	{
		for (TActorIterator<ALEStormWeather> It(GetWorld()); It; ++It)
		{
			bOn = It->bDark;
		}
	}
	if (GetNetMode() == NM_DedicatedServer || !Character)
	{
		return;
	}
	Light = NewObject<USpotLightComponent>(GetOwner(), TEXT("Torch"));
	Light->SetupAttachment(GetOwner()->GetRootComponent());
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(Intensity);
	Light->SetLightColor(FLinearColor(0.93f, 0.97f, 1.f));
	Light->SetInnerConeAngle(static_cast<float>(ConeAngles.X));
	Light->SetOuterConeAngle(static_cast<float>(ConeAngles.Y));
	Light->SetAttenuationRadius(Range);
	Light->SetSourceRadius(2.f);
	Light->SetVolumetricScatteringIntensity(0.35f);
	Light->SetVisibility(false);
	Light->RegisterComponent();
}

void ULEFlashlightComponent::Toggle()
{
	bOn = !bOn;
	if (!GetOwner()->HasAuthority())
	{
		Server_Set(bOn);
	}
}

void ULEFlashlightComponent::Server_Set_Implementation(bool bNewOn)
{
	bOn = bNewOn;
}

void ULEFlashlightComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const ALECharacter* Character = Cast<ALECharacter>(GetOwner());
	if (!Light || !Character)
	{
		return;
	}
	const bool bShow = bOn && !Character->IsCompanion();
	Light->SetVisibility(bShow);
	ULEPistolComponent* Pistol = Character->GetPistol();
	FTransform Lens;
	const bool bGun = Pistol && Pistol->GetLamp(Lens);
	if (Pistol)
	{
		Pistol->SetLampGlow(bShow ? 1.f : 0.f);
	}
	if (!bShow)
	{
		bHasAim = false;
		return;
	}
	const bool bOwner = Character->IsLocallyControlled();
	const FVector Eye = bOwner ? Character->GetCamera()->GetComponentLocation() : Character->GetPawnViewLocation();
	const FRotator Look = bOwner ? Character->GetCamera()->GetComponentRotation() : Character->GetBaseAimRotation();
	FVector From;
	FRotator Want = Look;
	if (bGun)
	{
		// The beam goes where the barrel points. With the gun low (running, vaulting) the wrist keeps it roughly ahead:
		// a beam swinging with the arm would leave the player in the dark at full speed.
		From = Lens.GetLocation();
		Want = FQuat::Slerp(Lens.GetRotation(), Look.Quaternion(), 0.8f * (1.f - FMath::SmoothStep(0.f, 1.f, Pistol->GetReadyAlpha()))).Rotator();
		Want.Roll = 0.0;
	}
	else
	{
		From = bOwner ? Eye + FRotator(0.0, Look.Yaw, 0.0).RotateVector(FVector(6.0, -13.0, -17.0))
			: Character->GetActorLocation() + FRotator(0.0, Look.Yaw, 0.0).RotateVector(FVector(24.0, -13.0, 42.0));
	}
	Aim = bHasAim ? FMath::RInterpTo(Aim, Want, DeltaTime, bGun ? 32.f : 13.f) : Want;
	bHasAim = true;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LETorch), false, GetOwner());
	// The barrel can reach into a wall: keep the lamp on this side of it.
	FCollisionResponseParams WallsOnly(ECR_Block);
	WallsOnly.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, From, ECC_Camera, Params, WallsOnly))
	{
		From = Hit.Location + (Eye - From).GetSafeNormal() * 5.0;
	}
	Light->SetWorldLocationAndRotation(From, Aim);
	// A camera would stop down on something close; the exposure here is too slow for that, so the lamp gives way instead.
	const FVector End = Eye + Aim.Vector() * 530.0;
	const bool bHit = GetWorld()->SweepSingleByChannel(Hit, Eye, End, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(14.f), Params);
	float Closest = bHit ? Hit.Distance : 530.f;
	for (const double Side : { -9.0, 9.0 }) // the bright middle of the beam is wider than one line: a trunk just beside it counts too
	{
		FHitResult Beside;
		if (GetWorld()->LineTraceSingleByChannel(Beside, Eye, Eye + (Aim + FRotator(0.0, Side, 0.0)).Vector() * 530.0, ECC_Camera, Params))
		{
			Closest = FMath::Min(Closest, FMath::Lerp(530.f, Beside.Distance, 0.8f));
		}
	}
	const float Near = FMath::Clamp((Closest - 30.f) / 500.f, 0.f, 1.f);
	Dim = FMath::FInterpTo(Dim, FMath::Max(bHit && Cast<APawn>(Hit.GetActor()) ? 0.11f : 0.012f, FMath::Pow(Near, 1.9f)), DeltaTime, 9.f);
	Light->SetIntensity(Intensity * Dim);
}
