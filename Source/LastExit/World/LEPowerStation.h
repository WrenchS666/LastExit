// LAST EXIT - generators that have to run before the exit building opens.

#pragma once

#include "CoreMinimal.h"
#include "World/LEMechanism.h"
#include "LEPowerStation.generated.h"

class UPointLightComponent;
class UAudioComponent;

UENUM(BlueprintType)
enum class ELEPowerState : uint8
{
	Off,
	Starting,
	On
};

/**
 * Control panel of a generator. Its breaker, on a roof near by, has to be on first (ALERoofBreaker). Interact starts it: it cranks loudly for SpinUpTime (every zombie around comes), then
 * runs for the rest of the match, for everybody. When enough stations in the level run, the gates listed here open and the
 * extraction may be called (ALEGameState::HasPower). Damage does not start it.
 */
UCLASS()
class LASTEXIT_API ALEPowerStation : public ALEButton
{
	GENERATED_BODY()

public:
	ALEPowerStation();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LastExit|Power")
	TObjectPtr<UPointLightComponent> StatusLight;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Power")
	float SpinUpTime = 12.f;

	/** Zombies hear the engine crank this far away (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Power")
	float StartNoiseRange = 6000.f;

	/** Opened when enough stations run. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Power")
	TArray<TObjectPtr<ALEMechanism>> Gates;

	/** Stations of the level that must run (at most as many as there are). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Power")
	int32 StationsRequired = 3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Power")
	TObjectPtr<USoundBase> EngineSound;

	/** On a roof near by: has to be on before the generator starts (none: it starts at once). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|Power")
	TObjectPtr<class ALERoofBreaker> Breaker;

	UFUNCTION(BlueprintPure, Category = "LastExit|Power")
	bool IsLocked() const;

	UFUNCTION(BlueprintPure, Category = "LastExit|Power")
	ELEPowerState GetPowerState() const { return State; }

	virtual bool Press(AActor* PressedBy) override;
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void OnRep_PressCount() override {} // the lever follows the state

	UFUNCTION()
	void OnRep_State();

	void UpdateSpinUp();
	void UpdateGrid();

	UPROPERTY(ReplicatedUsing = OnRep_State)
	ELEPowerState State = ELEPowerState::Off;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Engine;

	TWeakObjectPtr<AActor> Starter;
	FTimerHandle SpinUpTimer;
	float SpinUpElapsed = 0.f;
};
