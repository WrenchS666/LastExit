#include "Core/LELocalPlayer.h"

#include "Core/LEUserSettings.h"
#include "Engine/World.h"

FString ULELocalPlayer::GetNickname() const
{
	const ULEUserSettings* Settings = ULEUserSettings::Get();
	if (!Settings || Settings->Callsign.IsEmpty())
	{
		return Super::GetNickname();
	}
#if WITH_EDITOR
	// Several players of one editor share the settings file.
	if (const UWorld* World = GetWorld(); World && World->IsPlayInEditor() && World->GetNetMode() == NM_Client)
	{
		return Settings->Callsign.Left(13) + FString::Printf(TEXT("_%d"), World->GetOutermost()->GetPIEInstanceID() + 1);
	}
#endif
	return Settings->Callsign;
}
