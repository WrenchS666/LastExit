#include "UI/LEHUD.h"

#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "UI/LERoot.h"

void ALEHUD::BeginPlay()
{
	Super::BeginPlay();
	ULocalPlayer* Player = PlayerOwner ? PlayerOwner->GetLocalPlayer() : nullptr;
	if (Player && Player->ViewportClient)
	{
		Root = SNew(SLERoot).Owner(this).InGame(true);
		Player->ViewportClient->AddViewportWidgetContent(Root.ToSharedRef(), 20);
	}
}

void ALEHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ULocalPlayer* Player = PlayerOwner ? PlayerOwner->GetLocalPlayer() : nullptr;
	if (Root && Player && Player->ViewportClient)
	{
		Player->ViewportClient->RemoveViewportWidgetContent(Root.ToSharedRef());
	}
	Root.Reset();
	Super::EndPlay(EndPlayReason);
}

void ALEHUD::OpenPauseMenu()
{
	if (Root)
	{
		Root->OpenPauseMenu();
	}
}

void ALEHUD::OpenChat()
{
	if (Root)
	{
		Root->OpenChat();
	}
}

void ALEHUD::ShowScores(bool bShow)
{
	if (Root)
	{
		Root->ShowScores(bShow);
	}
}
