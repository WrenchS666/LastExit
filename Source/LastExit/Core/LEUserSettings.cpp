#include "Core/LEUserSettings.h"
#include "Core/LETypes.h"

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

void ULEUserSettings::CheckHardware()
{
	constexpr int32 Latest = 2; // counts up when the choice changes, so that computers with an older one choose again
	if (GIsEditor || HardwareCheck >= Latest)
	{
		return;
	}
	HardwareCheck = Latest;
	RunHardwareBenchmark();
	const float Gpu = GetLastGPUBenchmarkResult();
	// The benchmark's steps are meant for light scenes; a forest in the rain is not one.
	const int32 Level = Gpu >= 400.f ? 3 : Gpu >= 220.f ? 2 : Gpu >= 110.f ? 1 : 0;
	ApplyHardwareBenchmarkResults();
	SetOverallScalabilityLevel(Level);
	SetResolutionScaleValueEx(PickRenderScale(Gpu));
	ApplyNonResolutionSettings();
	SaveSettings();
	UE_LOG(LogLastExitGame, Display, TEXT("[Menu] first start: CPU %.0f GPU %.0f, quality level %d, render scale %.0f"), GetLastCPUBenchmarkResult(), Gpu, Level, PickRenderScale(Gpu));
}

float ULEUserSettings::PickRenderScale(float GpuScore) const
{
	FIntPoint Screen = GetFullscreenMode() == EWindowMode::Windowed ? GetScreenResolution() : GetDesktopResolution();
	if (Screen.X < 640 || Screen.Y < 360)
	{
		Screen = FIntPoint(1920, 1080);
	}
	const double Budget = GpuScore >= 400.f ? 1.65e6 : GpuScore >= 220.f ? 1.2e6 : GpuScore >= 110.f ? 0.85e6 : 0.6e6; // pixels
	const double Share = 100.0 * FMath::Sqrt(Budget / (static_cast<double>(Screen.X) * Screen.Y));
	static const float Steps[] = { 50.f, 58.f, 67.f, 77.f, 100.f }; // the same as on the settings page
	float Best = Steps[0];
	for (const float Step : Steps)
	{
		if (Step <= Share + 1.0)
		{
			Best = Step;
		}
	}
	return Best;
}

int32 ULEUserSettings::GetQuality() const
{
	const int32 Level = GetShadowQuality();
	return Level == GetTextureQuality() && Level == GetFoliageQuality() && Level == GetPostProcessingQuality() && Level == GetGlobalIlluminationQuality() ? Level : -1;
}

void ULEUserSettings::SetQuality(int32 Level)
{
	float Normal = 0.f, Scale = 100.f, Min = 0.f, Max = 100.f;
	GetResolutionScaleInformationEx(Normal, Scale, Min, Max);
	SetOverallScalabilityLevel(Level);
	SetResolutionScaleValueEx(Scale);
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
	WeatherVolume = 0.8f;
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
