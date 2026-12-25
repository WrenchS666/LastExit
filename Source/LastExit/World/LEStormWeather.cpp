#include "World/LEStormWeather.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Core/LEGameState.h"
#include "Core/LESessionSubsystem.h"
#include "Core/LEUserSettings.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/IConsoleManager.h"
#include "Math/RandomStream.h"
#include "Player/LECharacter.h"
#include "Sound/SoundBase.h"

static TAutoConsoleVariable<float> CVarFog(
	TEXT("le.Fog"), -1.f,
	TEXT("Thick fog: how many metres one can see (nothing at all beyond that). 0: only the level's own haze. Below 0: as the map wants it."),
	ECVF_Cheat);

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
	for (TActorIterator<AExponentialHeightFog> It(GetWorld()); It; ++It)
	{
		Fog = It->GetComponent();
		if (Fog)
		{
			ClearDensity = Fog->FogDensity;
			ClearFalloff = Fog->FogHeightFalloff;
			ClearDistance = Fog->VolumetricFogDistance;
			FogColour = Fog->FogInscatteringLuminance;
			break;
		}
	}
	for (TActorIterator<ASkyLight> It(GetWorld()); It; ++It)
	{
		Sky = It->GetLightComponent();
		if (Sky)
		{
			SkyPower = Sky->Intensity;
			SkyHaze = Sky->VolumetricScatteringIntensity;
			break;
		}
	}
	UpdateFog();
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
	UpdateFog();
	UpdateGas(DeltaSeconds);
	UpdateLightning();
	UpdateSound(DeltaSeconds);
}

void ALEStormWeather::UpdateFog()
{
	const float Wanted = CVarFog.GetValueOnGameThread();
	float Metres = Wanted < 0.f ? LEMaps::Of(GetWorld()).Fog : Wanted;
	// The weather stays outside: down in the subway neither the sky nor the haze lit by it, blended on the stairs.
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const float Down = PC && PC->PlayerCameraManager ? 1.f - FMath::SmoothStep(-150.f, 60.f, static_cast<float>(PC->PlayerCameraManager->GetCameraLocation().Z)) : 0.f;
	if (!FMath::IsNearlyEqual(Down, Under, 0.01f))
	{
		Under = Down;
		if (Sky)
		{
			Sky->SetIntensity(SkyPower * (1.f - 0.9f * Under));
			Sky->SetVolumetricScatteringIntensity(SkyHaze * (1.f - Under));
		}
		if (Fog)
		{
			Fog->SetFogInscatteringColor(FogColour * (1.f - 0.95f * Under));
		}
	}
	Metres *= 1.f + 2.f * Under;
	if (!Fog || FMath::IsNearlyEqual(Metres, FogMetres))
	{
		return;
	}
	FogMetres = Metres;
	const bool bThick = Metres > 0.f;
	// The renderer lets 2^(-density / 1000 * cm) of the picture through: 3 % is left at that distance. Nearly the same
	// thickness on a roof as in the street, so climbing up does not lift anybody out of it.
	Fog->SetFogDensity(bThick ? 5000.f / (FMath::Max(3.f, Metres) * 100.f) : ClearDensity);
	Fog->SetFogHeightFalloff(bThick ? 0.01f : ClearFalloff);
	Fog->SetVolumetricFogDistance(bThick ? FMath::Clamp(Metres * 250.f, 2000.f, 5500.f) : ClearDistance);
}

void ALEStormWeather::UpdateGas(float DeltaSeconds)
{
	const ALEGameState* GS = GetWorld()->GetGameState<ALEGameState>();
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!GS || !PC || !PC->PlayerCameraManager)
	{
		return;
	}
	auto Sound = [](const TCHAR* Name)
	{
		return LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/LastExit/Audio/%s.%s"), Name, Name));
	};
	if (GS->IsGasComing() && SirenWave != GS->GetSurgeWave())
	{
		SirenWave = GS->GetSurgeWave();
		UGameplayStatics::PlaySound2D(this, Sound(TEXT("S_Gas_Siren")), 0.55f);
	}
	// It creeps in while the last seconds of the warning run out, and takes its time to thin out.
	const float Want = GS->IsGasHere() ? 1.f : GS->IsGasComing() ? 0.75f * FMath::Clamp(1.f - GS->GetSurgeSeconds() / 11.f, 0.f, 1.f) : 0.f;
	const bool bWas = Gas > 0.f;
	Gas = FMath::FInterpConstantTo(Gas, Want, DeltaSeconds, Want > Gas ? 0.16f : 0.09f);
	if (Gas <= 0.f && !bWas)
	{
		return;
	}
	const float Eye = static_cast<float>(PC->PlayerCameraManager->GetCameraLocation().Z);
	InGas = FMath::FInterpTo(InGas, Gas * (1.f - FMath::SmoothStep(ALEGameState::GasTop * 0.75f, ALEGameState::GasTop + 260.f, Eye)), DeltaSeconds, 2.5f);
	if (Fog)
	{
		// Half as thick every 2.4 m: knee-deep murk seen from a gallery, a grey sea seen from a roof.
		Fog->SetSecondFogHeightFalloff(4.2f);
		Fog->SetSecondFogHeightOffset(static_cast<float>(-Fog->GetComponentLocation().Z));
		Fog->SetSecondFogDensity(5.f * Gas);
		const FLinearColor Sick(FogColour.R * 0.9f + 0.030f, FogColour.G * 1.0f + 0.040f, FogColour.B * 0.45f + 0.004f);
		Fog->SetFogInscatteringColor(FMath::Lerp(FogColour, Sick, 0.35f * Gas + 0.65f * InGas) * (1.f - 0.6f * Under));
	}
	if (!GasLoop && Gas > 0.f)
	{
		GasLoop = UGameplayStatics::SpawnSound2D(this, Sound(TEXT("S_Gas_Loop")), 0.01f, 1.f, 0.f, nullptr, false, false);
	}
	if (GasLoop)
	{
		if (Gas > 0.f && !GasLoop->IsPlaying())
		{
			GasLoop->Play();
		}
		GasLoop->SetVolumeMultiplier(FMath::Max(0.001f, 0.16f * Gas + 0.5f * InGas));
		if (Gas <= 0.f)
		{
			GasLoop->Stop();
		}
	}
	const ALECharacter* Me = Cast<ALECharacter>(PC->GetPawn());
	if (Me && !Me->IsDowned() && GS->IsInGas(Me->GetActorLocation() - FVector(0.0, 0.0, Me->GetSimpleCollisionHalfHeight())) && (NextCough -= DeltaSeconds) <= 0.f)
	{
		NextCough = FMath::FRandRange(2.6f, 5.f);
		UGameplayStatics::PlaySound2D(this, Sound(FMath::RandBool() ? TEXT("S_Cough_1") : TEXT("S_Cough_2")), 0.7f, FMath::FRandRange(0.92f, 1.04f));
	}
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
	// Rain is never steady: showers of 10-30 s pass over (the same for everybody).
	const AGameStateBase* GS = GetWorld()->GetGameState();
	const float Now = static_cast<float>(FMath::Fmod(GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds(), 3600.0));
	const float Shower = 1.f + 0.35f * FMath::PerlinNoise1D(Now * 0.07f) + 0.12f * FMath::PerlinNoise1D(Now * 0.31f + 40.f);
	const ULEUserSettings* Settings = ULEUserSettings::Get();
	const float Volume = Shower * (Settings ? FMath::Clamp(Settings->WeatherVolume, 0.f, 1.f) : 0.8f);
	if (OutsideLoop)
	{
		// Equal power on the way through a door, so that it does not dip.
		OutsideLoop->SetVolumeMultiplier(FMath::Max(0.001f, Volume * FMath::Max(0.1f, FMath::Sqrt(1.f - Cover))));
	}
	if (InsideLoop)
	{
		InsideLoop->SetVolumeMultiplier(FMath::Max(0.001f, Volume * 0.75f * FMath::Sqrt(Cover)));
	}
}
