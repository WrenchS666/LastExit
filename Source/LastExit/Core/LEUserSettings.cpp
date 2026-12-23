#include "Core/LEUserSettings.h"

#include "AudioDevice.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Player/LEBodycamComponent.h"
#include "Player/LECharacter.h"

ULEUserSettings* ULEUserSettings::Get()
{
	return GEngine ? Cast<ULEUserSettings>(GEngine->GetGameUserSettings()) : nullptr;
}

FString ULEUserSettings::CleanName(const FString& In)
{
	FString Out;
	for (const TCHAR C : In)
	{
		if (FChar::IsAlnum(C) || C == TEXT('-') || C == TEXT('_'))
		{
			Out.AppendChar(C);
		}
		else if (C == TEXT(' ') && !Out.IsEmpty())
		{
			Out.AppendChar(TEXT('_'));
		}
	}
	return Out.Left(16);
}

void ULEUserSettings::ApplyTo(ALECharacter* Character) const
{
	if (!Character || !Character->IsLocallyControlled())
	{
		return;
	}
	Character->SetLookSettings(MouseSensitivity, bInvertY);
	if (ULEBodycamComponent* Cam = Character->GetBodycam())
	{
		Cam->FieldOfView = FMath::Clamp(FieldOfView, 70.f, 120.f);
		Cam->MotionIntensity = FMath::Clamp(CameraMotion, 0.f, 1.f);
	}
}

void ULEUserSettings::ApplyVolume(const UWorld* World) const
{
	if (World)
	{
		if (FAudioDeviceHandle Device = World->GetAudioDevice())
		{
			Device->SetTransientPrimaryVolume(FMath::Clamp(MasterVolume, 0.f, 1.f));
		}
	}
}

void ULEUserSettings::SetToDefaults()
{
	Super::SetToDefaults();
	MouseSensitivity = 1.f;
	bInvertY = false;
	FieldOfView = 100.f;
	CameraMotion = 1.f;
	MasterVolume = 1.f;
	HudScale = 1.f;
	bBodycamOverlay = true;
}

void ULEUserSettings::LoadSettings(bool bForceReload)
{
	Super::LoadSettings(bForceReload);
	Callsign = CleanName(Callsign);
	if (Callsign.IsEmpty())
	{
		Callsign = FString::Printf(TEXT("RUNNER-%03d"), FMath::RandRange(100, 999));
	}
}
