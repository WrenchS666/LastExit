// LAST EXIT - the whole interface of one player: main menu, lobby, pause menu, settings, dialogs, chat line and the HUD.
//
// One page is open at a time. A menu column stays on the left and its panel opens next to it, so nothing is more than one
// step away and Esc (or B) always goes one step back.

#pragma once

#include "CoreMinimal.h"
#include "Core/LESessionSubsystem.h"
#include "UI/LEUIStyle.h"
#include "UI/LEWidgets.h"
#include "Widgets/SCompoundWidget.h"

class AHUD;
class ALEGameState;
class ALEPlayerController;
class SBox;
class SLEHudView;
class SVerticalBox;

class LASTEXIT_API SLERoot : public SCompoundWidget
{
public:
	enum class EPage : uint8 { None, Main, Pause, Lobby, Chat };
	enum class EPanel : uint8 { None, Host, Join, Settings };

	SLATE_BEGIN_ARGS(SLERoot) : _Owner(nullptr), _InGame(false) {}
		SLATE_ARGUMENT(AHUD*, Owner)
		SLATE_ARGUMENT(bool, InGame)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);

	void OpenPauseMenu();
	void OpenChat();
	void ShowScores(bool bShow);

	/** Console command le.UI (tests): page, host, solo, find, join <address>, start, ready, team <n>, say <text>, leave ... */
	void Command(const TArray<FString>& Args);
	void Queue(const TArray<FString>& Args) { Queued.Add(Args); }
	bool IsInWorld(const UWorld* World) const { return GetWorld() == World; }

	virtual void Tick(const FGeometry& G, const double Now, const float DeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
	virtual FReply OnKeyDown(const FGeometry& G, const FKeyEvent& E) override;
	virtual FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual const FSlateBrush* GetFocusBrush() const override { return nullptr; }

private:
	void SetPage(EPage New, EPanel NewPanel = EPanel::None);
	void SetPanel(EPanel New);
	void Back();
	void SetUiInput(bool bNew);
	void FocusLater(const TSharedPtr<SWidget>& Widget) { FocusTarget = Widget; }

	TSharedRef<SWidget> BuildShell();
	TSharedRef<SWidget> BuildHost();
	TSharedRef<SWidget> BuildJoin();
	TSharedRef<SWidget> BuildSettings();
	TSharedRef<SWidget> BuildLobby();
	TSharedRef<SWidget> BuildChatLine();
	void RefreshServers();
	void RefreshSquads();
	void RefreshSettingsTab();

	/** Two buttons at most; an empty second one leaves just "OK". */
	void Ask(const FString& Title, const FString& Text, const FString& Yes, FSimpleDelegate OnYes, const FString& No = FString(), const FLinearColor& Accent = LEUI::Bone);
	void CloseDialog();
	void ShowProblem(const FString& Code);
	void AskLeave();
	void AskQuit();
	void SaveSettings();
	void SendChat(const FString& Text);

	void PaintOverlay(const LEUI::FPainter& P, float W, float H) const;

	UWorld* GetWorld() const;
	APlayerController* GetPC() const;
	ALEPlayerController* GetLEPC() const;
	const ALEGameState* GetGS() const;
	ULESessionSubsystem* GetSessions() const;
	bool IsHostHere() const;

	TWeakObjectPtr<AHUD> Owner;
	bool bInGame = false;
	EPage Page = EPage::None;
	EPanel Panel = EPanel::None;
	bool bDialog = false;

	TSharedPtr<SBox> PageBox, PanelBox, DialogBox, TabBox;
	TSharedPtr<SVerticalBox> ServerBox;
	TArray<TSharedPtr<SVerticalBox>> SquadBoxes;
	TSharedPtr<SLEHudView> Hud;
	TSharedPtr<SWidget> FirstMenuItem, DialogFirst, PanelFirst;
	/** The menu entry of each panel: the focus returns there when the panel closes. */
	TMap<EPanel, TSharedPtr<SWidget>> PanelButtons;
	TWeakPtr<SWidget> FocusTarget;
	double NextFocusCheck = 0.0;

	TArray<TArray<FString>> Queued;
	/** What each menu entry does, shown while it is lit. */
	TArray<TPair<TSharedPtr<SWidget>, const TCHAR*>> MenuNotes;
	FLEHostOptions HostOptions;
	void ChooseMap(int32 Map);
	FString Address;
	int32 SettingsTab = 0;
	uint32 ServersShown = 0;
	FString SquadsShown;
	int32 PendingWindow = -1;
	int32 PendingResolution = -1;
	TArray<FIntPoint> Resolutions;
	double CopiedAt = -10.0;
	int32 LastCount = -1;
};
