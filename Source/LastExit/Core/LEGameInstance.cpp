#include "Core/LEGameInstance.h"

#include "Animation/AnimationAsset.h"
#include "Core/LEGameMode.h"
#include "Core/LEMenuGameMode.h"
#include "Core/LEUserSettings.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/StreamableRenderAsset.h"
#include "GameFramework/GameModeBase.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "MoviePlayer.h"
#include "Player/LECharacter.h"
#include "Sound/SoundWave.h"
#include "UObject/UObjectIterator.h"
#include "UI/LEWidgets.h"

void ULEGameInstance::Init()
{
	Super::Init();
	PreLoadHandle = FCoreUObjectDelegates::PreLoadMap.AddUObject(this, &ULEGameInstance::HandlePreLoadMap);
	for (const TCHAR* Name : { TEXT("Move"), TEXT("Accept"), TEXT("Back"), TEXT("Start"), TEXT("Alert") })
	{
		if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/LastExit/Audio/UI/S_UI_%s.S_UI_%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			InterfaceSounds.Add(FName(Name), Sound);
		}
	}
}

void ULEGameInstance::Shutdown()
{
	FCoreUObjectDelegates::PreLoadMap.Remove(PreLoadHandle);
	Kept.Empty();
	Preload.Reset();
	Super::Shutdown();
}

#if WITH_EDITOR
FGameInstancePIEResult ULEGameInstance::StartPlayInEditorGameInstance(ULocalPlayer* LocalPlayer, const FGameInstancePIEParameters& Params)
{
	bPlayInEditorMatch = Params.bRunAsDedicated || static_cast<int32>(Params.NetMode) == 1; // 1: PIE_ListenServer
	return Super::StartPlayInEditorGameInstance(LocalPlayer, Params);
}
#endif

TSubclassOf<AGameModeBase> ULEGameInstance::OverrideGameModeClass(TSubclassOf<AGameModeBase> GameModeClass, const FString& MapName, const FString& Options, const FString& Portal) const
{
	if (UGameplayStatics::HasOption(Options, TEXT("Menu")))
	{
		return ALEMenuGameMode::StaticClass();
	}
	const bool bMatch = bPlayInEditorMatch || !MapName.EndsWith(TEXT("L_Grayhollow")) || UGameplayStatics::HasOption(Options, TEXT("Match")) || UGameplayStatics::HasOption(Options, TEXT("Lobby"))
		|| UGameplayStatics::HasOption(Options, TEXT("listen")) || IsRunningDedicatedServer() || FParse::Param(FCommandLine::Get(), TEXT("SkipMenu"));
	return bMatch ? GameModeClass : TSubclassOf<AGameModeBase>(ALEMenuGameMode::StaticClass());
}

void ULEGameInstance::PreloadMatch()
{
	const ALECharacter* Player = Cast<ALECharacter>(GetDefault<ALEGameMode>()->DefaultPawnClass.GetDefaultObject());
	if (Player && !Preload)
	{
		TArray<FSoftObjectPath> Paths;
		Player->GetHeavyAssets(Paths);
		Preload = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, FStreamableDelegate());
	}
}

void ULEGameInstance::HandlePreLoadMap(const FString& MapName)
{
	auto Keep = [this](UObject* Object)
	{
		if (Object->GetPathName().StartsWith(TEXT("/Game/")))
		{
			Kept.Add(Object);
		}
	};
	for (TObjectIterator<UStreamableRenderAsset> It; It; ++It) { Keep(*It); }
	for (TObjectIterator<UAnimationAsset> It; It; ++It) { Keep(*It); }
	for (TObjectIterator<USoundWave> It; It; ++It) { Keep(*It); }
	if (GIsEditor || IsRunningDedicatedServer() || !IsMoviePlayerEnabled())
	{
		return;
	}
	FLoadingScreenAttributes Screen;
	Screen.bAutoCompleteWhenLoadingCompletes = true;
	Screen.bMoviesAreSkippable = false;
	Screen.MinimumLoadingScreenDisplayTime = 1.2f;
	Screen.WidgetLoadingScreen = SNew(SLELoadingScreen);
	GetMoviePlayer()->SetupLoadingScreen(Screen);
}

void ULEGameInstance::PlayInterfaceSound(FName Name, float Volume)
{
	if (const TObjectPtr<USoundBase>* Sound = InterfaceSounds.Find(Name))
	{
		UGameplayStatics::PlaySound2D(GetWorld(), *Sound, Volume);
	}
}
