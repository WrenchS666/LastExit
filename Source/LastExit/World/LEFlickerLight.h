// LAST EXIT - failing street lamps and fires.

#pragma once

#include "CoreMinimal.h"
#include "Engine/PointLight.h"
#include "Engine/SpotLight.h"
#include "LEFlickerLight.generated.h"

/** Street lamp with a bad contact: mostly on, sometimes stutters or drops out for a moment. Local, cosmetic. */
UCLASS()
class LASTEXIT_API ALEFlickerSpot : public ASpotLight
{
	GENERATED_BODY()

public:
	ALEFlickerSpot();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	float BaseIntensity = 0.f;
	float Seed = 0.f;
};

/** Barrel fire: the light breathes with the flames. */
UCLASS()
class LASTEXIT_API ALEFireLight : public APointLight
{
	GENERATED_BODY()

public:
	ALEFireLight();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	float BaseIntensity = 0.f;
	float Seed = 0.f;
};
