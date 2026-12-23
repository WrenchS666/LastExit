// LAST EXIT - owner of the in-game interface (heads-up display, lobby, pause menu, chat, scores).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "LEHUD.generated.h"

class SLERoot;

/** Puts SLERoot on the player's screen. Everything visible is drawn there; all data comes from public getters. */
UCLASS()
class LASTEXIT_API ALEHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void OpenPauseMenu();
	void OpenChat();
	void ShowScores(bool bShow);

private:
	TSharedPtr<SLERoot> Root;
};
