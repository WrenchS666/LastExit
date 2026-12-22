#include "World/LEFlickerLight.h"

#include "Components/LightComponent.h"
#include "Engine/World.h"

ALEFlickerSpot::ALEFlickerSpot()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.04f;
}

void ALEFlickerSpot::BeginPlay()
{
	Super::BeginPlay();
	BaseIntensity = GetLightComponent()->Intensity;
	Seed = static_cast<float>(FMath::Fmod(FMath::Abs(GetActorLocation().X * 0.37 + GetActorLocation().Y * 0.73), 97.0));
	SetActorTickEnabled(GetNetMode() != NM_DedicatedServer);
}

void ALEFlickerSpot::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float T = GetWorld()->GetTimeSeconds() + Seed * 11.f;
	const float Mood = FMath::PerlinNoise1D(T * 0.31f); // calm for seconds, then a bad spell
	float Level = 1.f;
	if (Mood > 0.12f)
	{
		Level = FMath::PerlinNoise1D(T * 13.f) > -0.05f ? 1.f : 0.08f;
	}
	GetLightComponent()->SetIntensity(BaseIntensity * Level);
}

ALEFireLight::ALEFireLight()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.04f;
}

void ALEFireLight::BeginPlay()
{
	Super::BeginPlay();
	BaseIntensity = GetLightComponent()->Intensity;
	Seed = static_cast<float>(FMath::Fmod(FMath::Abs(GetActorLocation().X * 0.41 + GetActorLocation().Y * 0.67), 89.0));
	SetActorTickEnabled(GetNetMode() != NM_DedicatedServer);
}

void ALEFireLight::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float T = GetWorld()->GetTimeSeconds() + Seed * 7.f;
	GetLightComponent()->SetIntensity(BaseIntensity * (0.85f + 0.35f * FMath::PerlinNoise1D(T * 6.f) + 0.2f * FMath::PerlinNoise1D(T * 17.f)));
}
