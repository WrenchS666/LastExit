// LAST EXIT - game instance: menu or match, loading screen, interface sounds.

#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "LEGameInstance.generated.h"

class USoundBase;

UCLASS()
class LASTEXIT_API ULEGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	virtual void Init() override;
	virtual void Shutdown() override;

	/**
	 * The match map doubles as the live background of the menu: started without "?Match", "?Lobby" or "?listen" it runs
	 * ALEMenuGameMode. Play In Editor with a listen server (the tests) goes straight into a match; so does -SkipMenu.
	 */
	virtual TSubclassOf<AGameModeBase> OverrideGameModeClass(TSubclassOf<AGameModeBase> GameModeClass, const FString& MapName, const FString& Options, const FString& Portal) const override;

#if WITH_EDITOR
	virtual FGameInstancePIEResult StartPlayInEditorGameInstance(ULocalPlayer* LocalPlayer, const FGameInstancePIEParameters& Params) override;
#endif

	/** Called by the menu: loads the player in the background, so that a match starts without a long wait. */
	void PreloadMatch();

	/** Move, Accept, Back, Start, Alert. */
	void PlayInterfaceSound(FName Name, float Volume = 1.f);

private:
	void HandlePreLoadMap(const FString& MapName);

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<USoundBase>> InterfaceSounds;

	/**
	 * Menu, lobby and match share one map. Without this every change of world would drop all its meshes and animations and
	 * load them again (18 s from menu to match, measured 23 Dec 2026).
	 */
	UPROPERTY(Transient)
	TSet<TObjectPtr<UObject>> Kept;

	TSharedPtr<struct FStreamableHandle> Preload;
	FDelegateHandle PreLoadHandle;
	bool bPlayInEditorMatch = false;
};
