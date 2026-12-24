// LAST EXIT - what takes the players up onto the roofs: the breakers of the generators, and the ways up to them.

#pragma once

#include "CoreMinimal.h"
#include "World/LEMechanism.h"
#include "LERoofBreaker.generated.h"

class UPointLightComponent;

/**
 * A fire escape: a lamp at its foot that shows in the fog, and the roof it leads to. The HUD points to the nearest one while
 * the player has business on a roof. Placed by the level builder, the same on every machine, nothing replicated.
 */
UCLASS()
class LASTEXIT_API ALEWayUp : public AActor
{
	GENERATED_BODY()

public:
	ALEWayUp();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LastExit|Roof")
	TObjectPtr<UPointLightComponent> Lamp;

	/** Where one steps onto the roof (world). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Roof")
	FVector Top = FVector::ZeroVector;

	/** The way up nearest to a place, and near enough to be of use (null otherwise). */
	static const ALEWayUp* Nearest(const UWorld* World, const FVector& To, double Within = 16000.0);
};

/**
 * Breaker of one generator, on a roof: transformer, radio mast with a beacon, switch cabinet. As long as it is off its
 * generator cannot be started, so every generator takes a squad up a fire escape first. Stays on for the rest of the match,
 * for everybody. Its clack draws the zombies near by.
 */
UCLASS()
class LASTEXIT_API ALERoofBreaker : public ALEButton
{
	GENERATED_BODY()

public:
	ALERoofBreaker();

	/** Transformer and mast (Tools/forestcity/machines.py: roof_rack). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LastExit|Roof")
	TObjectPtr<UStaticMeshComponent> Rack;

	/** On the mast: red and blinking until the breaker is on, then green. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LastExit|Roof")
	TObjectPtr<UPointLightComponent> Beacon;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LastExit|Roof")
	TObjectPtr<UPointLightComponent> Glow;

	/** The fire escape that leads here. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Roof")
	TObjectPtr<ALEWayUp> Way;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Roof")
	float NoiseRange = 3000.f;

	UFUNCTION(BlueprintPure, Category = "LastExit|Roof")
	bool IsOn() const { return bOn; }

	virtual bool Press(AActor* PressedBy) override;
	virtual float TakeDamage(float, struct FDamageEvent const&, AController*, AActor*) override { return 0.f; }
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void OnRep_PressCount() override {} // the lever follows the state

	UFUNCTION()
	void OnRep_On();

	UPROPERTY(ReplicatedUsing = OnRep_On)
	bool bOn = false;

	bool bShown = false; // the first state shown is not an event
};
