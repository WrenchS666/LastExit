// LAST EXIT - the main menu's world: the match map without a match, seen through slowly moving cameras.

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraActor.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "LEMenuGameMode.generated.h"

class SLERoot;

UCLASS()
class LASTEXIT_API ALEMenuGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ALEMenuGameMode();
};

UCLASS()
class LASTEXIT_API ALEMenuPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ALEMenuPlayerController();

	virtual void BeginPlay() override;
};

/** Creates and removes the menu widget. */
UCLASS()
class LASTEXIT_API ALEMenuHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	TSharedPtr<SLERoot> Root;
};

/** Local actor that wanders through the town: one slow move per place, a cut to black between them. Used by the menu and the lobby. */
UCLASS(Transient, NotPlaceable)
class LASTEXIT_API ALEMenuCamera : public ACameraActor
{
	GENERATED_BODY()

public:
	ALEMenuCamera();

	/** Finds or makes the one of this world and looks through it. */
	static ALEMenuCamera* Use(APlayerController* Controller, float InYawOffset);

	virtual void Tick(float DeltaSeconds) override;

	/** 0 clear, 1 black. */
	float GetFade() const { return Fade; }
	int32 GetShot() const { return Shot; }
	FString GetPlace() const;

	/** Turns every shot aside so that its subject stands next to the menu, not behind it (degrees). */
	float YawOffset = 0.f;

private:
	int32 Shot = 0;
	float Time = 0.f;
	float Fade = 1.f;
};
