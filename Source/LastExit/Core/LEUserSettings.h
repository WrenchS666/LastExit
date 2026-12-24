// LAST EXIT - player settings (saved in GameUserSettings.ini next to the engine's video settings).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "LEUserSettings.generated.h"

class ALECharacter;

UCLASS()
class LASTEXIT_API ULEUserSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:
	/** Name the other players see. */
	UPROPERTY(Config, BlueprintReadWrite, Category = "LastExit") FString Callsign;
	UPROPERTY(Config, BlueprintReadWrite, Category = "LastExit") FString LastAddress;
	/** The map chosen last in the menu (index in LEMaps). */
	UPROPERTY(Config, BlueprintReadWrite, Category = "LastExit") int32 LastMap = 0;
	UPROPERTY(Config, BlueprintReadWrite, Category = "LastExit") float MouseSensitivity = 1.f;
	UPROPERTY(Config, BlueprintReadWrite, Category = "LastExit") bool bInvertY = false;
	UPROPERTY(Config, BlueprintReadWrite, Category = "LastExit") float FieldOfView = 100.f;
	/** Head bob, sway and landing kick of the bodycam: 0 none, 1 full. */
	UPROPERTY(Config, BlueprintReadWrite, Category = "LastExit") float CameraMotion = 1.f;
	UPROPERTY(Config, BlueprintReadWrite, Category = "LastExit") float MasterVolume = 1.f;
	/** Rain and wind only. */
	UPROPERTY(Config, BlueprintReadWrite, Category = "LastExit") float WeatherVolume = 0.8f;
	UPROPERTY(Config, BlueprintReadWrite, Category = "LastExit") float HudScale = 1.f;
	/** The picture quality was chosen for this computer (first start). */
	UPROPERTY(Config) int32 HardwareCheck = 0;
	/** Recording overlay (REC, clock, unit) in the corner of the view. */
	UPROPERTY(Config, BlueprintReadWrite, Category = "LastExit") bool bBodycamOverlay = true;

	UFUNCTION(BlueprintPure, Category = "LastExit", meta = (DisplayName = "Get Last Exit User Settings"))
	static ULEUserSettings* Get();

	/** Letters, digits, - and _ only, 16 at most: the name travels in a URL. */
	static FString CleanName(const FString& In);

	void ApplyTo(ALECharacter* Character) const;
	/** First start outside the editor: measures the computer and picks the quality. */
	void CheckHardware();
	/** Quality step from the settings page; the render scale stays what it was. */
	void SetQuality(int32 Level);
	/** The step all groups share, -1 if they differ. The engine's own answer is "custom" as soon as the render scale is not the step's. */
	int32 GetQuality() const;
	void ApplyVolume(const UWorld* World) const;

	/** Share of the screen's width that is really drawn (the rest is reconstructed): what this graphics card can carry on this screen. */
	float PickRenderScale(float GpuScore) const;

	virtual void SetToDefaults() override;
	virtual void LoadSettings(bool bForceReload = false) override;
};
