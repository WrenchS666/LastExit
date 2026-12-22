// LAST EXIT - the player's light: under the barrel of the pistol; on the chest while the gun is put away.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LEFlashlightComponent.generated.h"

class USpotLightComponent;

/** F toggles it. Everyone sees it: a light in a dark street gives a team away. */
UCLASS(ClassGroup = (LastExit), meta = (BlueprintSpawnableComponent))
class LASTEXIT_API ULEFlashlightComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULEFlashlightComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Torch")
	float Intensity = 230.f; // candelas

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Torch")
	FVector2D ConeAngles = FVector2D(7.f, 46.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Torch")
	float Range = 3800.f;

	void Toggle();

	UFUNCTION(BlueprintPure, Category = "LastExit|Torch")
	bool IsOn() const { return bOn; }

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	UFUNCTION(Server, Reliable)
	void Server_Set(bool bNewOn);

	UPROPERTY(Replicated)
	bool bOn = false;

private:
	UPROPERTY(Transient)
	TObjectPtr<USpotLightComponent> Light;

	FRotator Aim = FRotator::ZeroRotator;
	float Dim = 1.f;
	bool bHasAim = false;
};
