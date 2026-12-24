#include "Core/LEMenuGameMode.h"

#include "AI/LEHordeDirector.h"
#include "Camera/CameraComponent.h"
#include "Core/LEGameInstance.h"
#include "Core/LEUserSettings.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "UI/LERoot.h"

ALEMenuGameMode::ALEMenuGameMode()
{
	DefaultPawnClass = nullptr;
	PlayerControllerClass = ALEMenuPlayerController::StaticClass();
	HUDClass = ALEMenuHUD::StaticClass();
}

ALEMenuPlayerController::ALEMenuPlayerController()
{
	bAutoManageActiveCameraTarget = false; // ALEMenuCamera is the view
}

void ALEMenuPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (IsLocalController())
	{
		bShowMouseCursor = true;
		FInputModeUIOnly Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(Mode);
		ALEMenuCamera::Use(this, -15.f);
		if (ULEGameInstance* GI = GetGameInstance<ULEGameInstance>())
		{
			GI->PreloadMatch();
		}
	}
}

void ALEMenuHUD::BeginPlay()
{
	Super::BeginPlay();
	ULocalPlayer* Player = PlayerOwner ? PlayerOwner->GetLocalPlayer() : nullptr;
	if (Player && Player->ViewportClient)
	{
		Root = SNew(SLERoot).Owner(this).InGame(false);
		Player->ViewportClient->AddViewportWidgetContent(Root.ToSharedRef(), 20);
		if (ULEUserSettings* Settings = ULEUserSettings::Get())
		{
			Settings->CheckHardware();
			Settings->ApplyVolume(GetWorld());
		}
	}
}

void ALEMenuHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ULocalPlayer* Player = PlayerOwner ? PlayerOwner->GetLocalPlayer() : nullptr;
	if (Root && Player && Player->ViewportClient)
	{
		Player->ViewportClient->RemoveViewportWidgetContent(Root.ToSharedRef());
	}
	Root.Reset();
	Super::EndPlay(EndPlayReason);
}

// ------------------------------------------------------------------------------------------------ camera

namespace LEMenuShots
{
	struct FShot
	{
		FVector From, To;
		FRotator FromRot, ToRot;
		float Seconds;
		const TCHAR* Place;
	};

	// L_Chinatown; heights are absolute.
	const FShot Shots[] = {
		{ FVector(-8700, 6400, 190), FVector(-7900, 6420, 215), FRotator(5, 0, 0), FRotator(7, 2, 0), 16.f, TEXT("NEON STREET") },
		{ FVector(-6500, 6380, 200), FVector(-6250, 6400, 250), FRotator(12, 1, 0), FRotator(15, 0, 0), 15.f, TEXT("DRAGON GATE") },
		{ FVector(-1900, -2600, 420), FVector(-1500, -2650, 520), FRotator(24, 52, 0), FRotator(26, 60, 0), 15.f, TEXT("GOLDEN DRAGON HOTEL") },
		{ FVector(-9000, 9600, 175), FVector(-8300, 9600, 195), FRotator(5, 0, 0), FRotator(7, -3, 0), 15.f, TEXT("BACK STREET") },
		{ FVector(-600, 6400, 980), FVector(-300, 6400, 880), FRotator(-14, 0, 0), FRotator(-10, 0, 0), 14.f, TEXT("LANTERN ROW") },
	};
}

ALEMenuCamera::ALEMenuCamera()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	GetCameraComponent()->bConstrainAspectRatio = false;
	GetCameraComponent()->SetFieldOfView(72.f);
	FPostProcessSettings& PP = GetCameraComponent()->PostProcessSettings;
	PP.bOverride_VignetteIntensity = true;
	PP.VignetteIntensity = 0.55f;
	PP.bOverride_FilmGrainIntensity = true;
	PP.FilmGrainIntensity = 0.28f;
	PP.bOverride_SceneFringeIntensity = true;
	PP.SceneFringeIntensity = 0.5f;
}

ALEMenuCamera* ALEMenuCamera::Use(APlayerController* Controller, float InYawOffset)
{
	UWorld* World = Controller ? Controller->GetWorld() : nullptr;
	if (!World)
	{
		return nullptr;
	}
	ALEMenuCamera* Camera = nullptr;
	for (TActorIterator<ALEMenuCamera> It(World); It; ++It)
	{
		Camera = *It;
		break;
	}
	if (!Camera)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Camera = World->SpawnActor<ALEMenuCamera>(Params);
	}
	if (Camera)
	{
		Camera->YawOffset = InYawOffset;
		Camera->Tick(0.f);
		if (Controller->GetViewTarget() != Camera)
		{
			Controller->SetViewTarget(Camera);
		}
	}
	return Camera;
}

FString ALEMenuCamera::GetPlace() const
{
	return LEMenuShots::Shots[Shot].Place;
}

void ALEMenuCamera::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += FMath::Min(DeltaSeconds, 0.1f);
	const LEMenuShots::FShot* S = &LEMenuShots::Shots[Shot];
	if (Time >= S->Seconds)
	{
		Time = 0.f;
		Shot = (Shot + 1) % UE_ARRAY_COUNT(LEMenuShots::Shots);
		S = &LEMenuShots::Shots[Shot];
	}
	// The exposure settles behind the black.
	Fade = FMath::Max(1.f - FMath::Clamp((Time - 0.5f) / 1.1f, 0.f, 1.f), FMath::Clamp((Time - S->Seconds + 0.7f) / 0.7f, 0.f, 1.f));
	const float A = Time / S->Seconds;
	FRotator Rot = FMath::Lerp(S->FromRot, S->ToRot, A);
	Rot.Yaw += YawOffset + 0.35f * FMath::Sin(Time * 0.37f);
	Rot.Pitch += 0.25f * FMath::Sin(Time * 0.53f + 1.f);
	SetActorLocationAndRotation(FMath::Lerp(S->From, S->To, A), Rot);
}
