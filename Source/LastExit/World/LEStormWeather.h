// LAST EXIT - night storm: rain, splashes, lightning, thunder.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LEStormWeather.generated.h"

class UAudioComponent;
class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class USoundBase;
class UStaticMeshComponent;

/**
 * Local on every machine, nothing is replicated; lightning is a function of the server clock, so all players see the same
 * flash. Rain and splash cards are two static meshes whose material places them around the camera and hides them under
 * roofs with the level's height map (Tools/oldquarter), so it rains outside a window and not in the room.
 */
UCLASS()
class LASTEXIT_API ALEStormWeather : public AActor
{
	GENERATED_BODY()

public:
	ALEStormWeather();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LastExit|Storm")
	TObjectPtr<UStaticMeshComponent> Rain;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LastExit|Storm")
	TObjectPtr<UStaticMeshComponent> Splashes;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LastExit|Storm")
	TObjectPtr<UDirectionalLightComponent> Lightning;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Storm") TObjectPtr<USoundBase> RainOutside;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Storm") TObjectPtr<USoundBase> RainInside;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Storm") TArray<TObjectPtr<USoundBase>> Thunder;

	/** Average seconds between two flashes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Storm")
	float LightningPeriod = 19.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Storm")
	float LightningIntensity = 5.f;

	/** Players start with the torch on in this level. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Storm")
	bool bDark = true;

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	void UpdateLightning();
	void UpdateFog();
	void UpdateSound(float DeltaSeconds);
	/** Gas in the streets (ALEGameState::IsGasHere): a second, low and heavy layer of fog, its hiss, the siren before it. */
	void UpdateGas(float DeltaSeconds);

	UPROPERTY(Transient) TObjectPtr<UAudioComponent> OutsideLoop;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> InsideLoop;
	float Cover = 0.f;

	/** The level's own fog and its values without le.Fog. */
	UPROPERTY(Transient) TObjectPtr<UExponentialHeightFogComponent> Fog;
	float ClearDensity = 0.f, ClearFalloff = 0.f, ClearDistance = 0.f;
	float FogMetres = 0.f;
	UPROPERTY(Transient) TObjectPtr<class USkyLightComponent> Sky;
	float SkyPower = 0.f, SkyHaze = 0.f;
	float Under = 0.f;    // how far the camera is below the street, 0..1
	FLinearColor FogColour = FLinearColor::Black;
	float Gas = 0.f;      // how full the street is, 0..1
	float InGas = 0.f;    // how deep the camera is in it, 0..1
	float NextCough = 0.f;
	int32 SirenWave = 0;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> GasLoop;
	int32 LastThunder = -1;
};
