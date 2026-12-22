#include "World/LEStormWeather.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Math/RandomStream.h"

ALEStormWeather::ALEStormWeather()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	auto Cards = [this](const TCHAR* Name)
	{
		UStaticMeshComponent* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(RootComponent);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetBoundsScale(10000.f); // placed around the camera by the material
		Mesh->bAffectDistanceFieldLighting = false;
		Mesh->bAffectDynamicIndirectLighting = false;
		return Mesh;
	};
	Rain = Cards(TEXT("Rain"));
	Splashes = Cards(TEXT("Splashes"));
	Lightning = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Lightning"));
	Lightning->SetupAttachment(RootComponent);
	Lightning->SetMobility(EComponentMobility::Movable);
	Lightning->SetIntensity(0.f);
	Lightning->SetLightColor(FLinearColor(0.68f, 0.8f, 1.f));
	Lightning->SetAtmosphereSunLight(false);
	Lightning->SetVisibility(false);
}

void ALEStormWeather::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer)
	{
		SetActorTickEnabled(false);
		return;
	}
	if (RainOutside)
	{
		OutsideLoop = UGameplayStatics::SpawnSound2D(this, RainOutside, 0.01f, 1.f, 0.f, nullptr, true, false);
	}
	if (RainInside)
	{
		InsideLoop = UGameplayStatics::SpawnSound2D(this, RainInside, 0.01f, 1.f, 0.f, nullptr, true, false);
	}
}

void ALEStormWeather::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateLightning();
	UpdateSound(DeltaSeconds);
}

void ALEStormWeather::UpdateLightning()
{
	const AGameStateBase* GS = GetWorld()->GetGameState();
	const double Now = GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	const int32 Index = FMath::FloorToInt(Now / LightningPeriod);
	FRandomStream Random(Index * 7919 + 13);
	const double Start = (Index + Random.FRandRange(0.1f, 0.7f)) * LightningPeriod;
	const float Delay = Random.FRandRange(0.7f, 3.6f), Yaw = Random.FRandRange(0.f, 360.f), Strength = Random.FRandRange(0.45f, 1.f);
	const float T = static_cast<float>(Now - Start);
	// Two to four strokes that decay within a few hundredths of a second.
	float Glow = 0.f, At = 0.f;
	for (int32 i = 0, N = Random.RandRange(2, 4); i < N; ++i)
	{
		if (T >= At)
		{
			Glow = FMath::Max(Glow, Random.FRandRange(0.5f, 1.f) * FMath::Exp(-(T - At) * 16.f));
		}
		At += Random.FRandRange(0.06f, 0.22f);
	}
	const bool bLit = T >= 0.f && Glow > 0.01f;
	if (bLit)
	{
		Lightning->SetWorldRotation(FRotator(-58.f, Yaw, 0.f));
		Lightning->SetIntensity(LightningIntensity * Glow * Strength);
	}
	Lightning->SetVisibility(bLit);
	if (T >= Delay && LastThunder != Index)
	{
		const bool bJustNow = T < Delay + 1.f; // not for one that rolled before this player joined
		LastThunder = Index;
		if (bJustNow && Thunder.Num() > 0)
		{
			UGameplayStatics::PlaySound2D(this, Thunder[Random.RandRange(0, Thunder.Num() - 1)], FMath::Lerp(1.f, 0.45f, Delay / 3.6f) * FMath::Lerp(1.f, 0.6f, Cover), Random.FRandRange(0.85f, 1.1f));
		}
	}
}

void ALEStormWeather::UpdateSound(float DeltaSeconds)
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager)
	{
		return;
	}
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LEStormCover), false, PC->GetPawn());
	int32 Blocked = 0;
	static const FVector Around[4] = { FVector(0, 0, 0), FVector(180, 60, 0), FVector(-120, 150, 0), FVector(-60, -190, 0) };
	for (const FVector& Offset : Around)
	{
		Blocked += GetWorld()->LineTraceTestByChannel(Eye, Eye + Offset + FVector(0.0, 0.0, 4500.0), ECC_Visibility, Params) ? 1 : 0;
	}
	Cover = FMath::FInterpTo(Cover, Blocked / 4.f, DeltaSeconds, 3.f);
	if (OutsideLoop)
	{
		OutsideLoop->SetVolumeMultiplier(FMath::Lerp(0.75f, 0.16f, Cover));
	}
	if (InsideLoop)
	{
		InsideLoop->SetVolumeMultiplier(0.02f + 0.55f * Cover);
	}
}
