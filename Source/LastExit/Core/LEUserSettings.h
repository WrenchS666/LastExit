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
	UPROPERTY(Config, BlueprintReadWrite, Category = "LastExit") float MouseSensitivity = 1.f;
	UPROPERTY(Config, BlueprintReadWrite, Category = "LastExit") bool bInvertY = false;
	UPROPERTY(Config, BlueprintReadWrite, Category = "LastExit") float FieldOfView = 100.f;
	/** Head bob, sway and landing kick of the bodycam: 0 none, 1 full. */
	UPROPERTY(Config, BlueprintReadWrite, Category = "LastExit") float CameraMotion = 1.f;
	UPROPERTY(Config, BlueprintReadWrite, Category = "LastExit") float MasterVolume = 1.f;
	UPROPERTY(Config, BlueprintReadWrite, Category = "LastExit") float HudScale = 1.f;
	/** Recording overlay (REC, clock, unit) in the corner of the view. */
	UPROPERTY(Config, BlueprintReadWrite, Category = "LastExit") bool bBodycamOverlay = true;

	UFUNCTION(BlueprintPure, Category = "LastExit", meta = (DisplayName = "Get Last Exit User Settings"))
	static ULEUserSettings* Get();

	/** Letters, digits, - and _ only, 16 at most: the name travels in a URL. */
	static FString CleanName(const FString& In);

	void ApplyTo(ALECharacter* Character) const;
	void ApplyVolume(const UWorld* World) const;

	virtual void SetToDefaults() override;
	virtual void LoadSettings(bool bForceReload = false) override;
};
