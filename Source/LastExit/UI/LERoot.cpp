#include "UI/LERoot.h"

#include "Containers/Ticker.h"
#include "Core/LEGameState.h"
#include "Core/LEMenuGameMode.h"
#include "Core/LEPlayerController.h"
#include "Core/LEPlayerState.h"
#include "Core/LEUserSettings.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/HUD.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Player/LECharacter.h"
#include "RenderTimer.h"
#include "RHI.h"
#include "RHIStats.h"
#include "Types/NavigationMetaData.h"
#include "UI/LEHudView.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SViewport.h"

using namespace LEUI;

#define LE_DO(...) FSimpleDelegate::CreateSPLambda(this, [this]() { __VA_ARGS__; })

namespace
{
	TArray<TWeakPtr<SLERoot>> Roots;

	/** le.UI run <file>: lines "<seconds to wait> <command>", kept across map changes (standalone test runs). */
	TArray<TPair<float, FString>> Script;
	double ScriptNext = 0.0;

#if !UE_BUILD_SHIPPING
	/** "bench <name> <seconds>": average frame, game, render and GPU time over a while (test runs). */
	struct FBench
	{
		FString Name;
		double From = 0.0, Until = 0.0, Game = 0.0, Render = 0.0, Gpu = 0.0, Worst = 0.0;
		int32 Frames = 0;
	} Bench;

	void TickBench(float DeltaTime)
	{
		if (Bench.Name.IsEmpty())
		{
			return;
		}
		++Bench.Frames;
		Bench.Game += FPlatformTime::ToMilliseconds(GGameThreadTime);
		Bench.Render += FPlatformTime::ToMilliseconds(GRenderThreadTime);
		Bench.Gpu += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
		Bench.Worst = FMath::Max(Bench.Worst, DeltaTime * 1000.0);
		const double Now = FPlatformTime::Seconds();
		if (Now >= Bench.Until)
		{
			const double N = Bench.Frames;
			UE_LOG(LogLastExitGame, Display, TEXT("[Bench] %-22s %6.1f fps  game %5.2f  render %5.2f  gpu %5.2f  worst %5.1f ms"), *Bench.Name, N / (Now - Bench.From), Bench.Game / N, Bench.Render / N, Bench.Gpu / N, Bench.Worst);
			Bench = FBench();
		}
	}
#endif

	constexpr float MenuLeft = 110.f;

	void WrapUpDown(const TSharedRef<SWidget>& Column)
	{
		const TSharedRef<FNavigationMetaData> Navigation = MakeShared<FNavigationMetaData>();
		Navigation->SetNavigationWrap(EUINavigation::Up);
		Navigation->SetNavigationWrap(EUINavigation::Down);
		Column->AddMetadata(Navigation);
	}

	TArray<FString> OnOff()
	{
		return { FString(TEXT("OFF")), FString(TEXT("ON")) };
	}
}

static FAutoConsoleCommandWithWorldAndArgs GLEUICommand(TEXT("le.UI"), TEXT("Drives the interface: le.UI <page|solo|host|find|join|start|ready|team|say|leave|shot> ..."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() > 1 && Args[0] == TEXT("run"))
		{
			TArray<FString> Lines;
			FFileHelper::LoadFileToStringArray(Lines, *FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" ")));
			for (const FString& Line : Lines)
			{
				FString Wait, Rest;
				if (Line.Split(TEXT(" "), &Wait, &Rest))
				{
					Script.Emplace(FCString::Atof(*Wait), Rest);
				}
			}
			ScriptNext = 0.0;
			return;
		}
		for (const TWeakPtr<SLERoot>& Weak : Roots)
		{
			if (const TSharedPtr<SLERoot> Root = Weak.Pin(); Root && World && Root->IsInWorld(World))
			{
				Root->Queue(Args); // on its next tick: a script calling this would turn the server calls into local ones
				return;
			}
		}
		UE_LOG(LogLastExitGame, Warning, TEXT("[UI] no interface in this world"));
	}));

// ------------------------------------------------------------------------------------------------ basics

UWorld* SLERoot::GetWorld() const
{
	return Owner.IsValid() ? Owner->GetWorld() : nullptr;
}

APlayerController* SLERoot::GetPC() const
{
	return Owner.IsValid() ? Owner->GetOwningPlayerController() : nullptr;
}

ALEPlayerController* SLERoot::GetLEPC() const
{
	return Cast<ALEPlayerController>(GetPC());
}

const ALEGameState* SLERoot::GetGS() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetGameState<ALEGameState>() : nullptr;
}

ULESessionSubsystem* SLERoot::GetSessions() const
{
	const UWorld* World = GetWorld();
	return World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<ULESessionSubsystem>() : nullptr;
}

bool SLERoot::IsHostHere() const
{
	const UWorld* World = GetWorld();
	return World && World->GetNetMode() != NM_Client;
}

void SLERoot::Construct(const FArguments& Args)
{
	Owner = Args._Owner;
	bInGame = Args._InGame;
	Roots.RemoveAll([](const TWeakPtr<SLERoot>& R) { return !R.IsValid(); });
	Roots.Add(SharedThis(this));
	if (const ULEUserSettings* Settings = ULEUserSettings::Get())
	{
		Address = Settings->LastAddress;
		HostOptions.Map = FMath::Clamp(Settings->LastMap, 0, LEMaps::Num - 1);
		HostOptions.MatchName = Settings->Callsign.Left(12) + TEXT("-MATCH");
	}

	TSharedRef<SOverlay> Layers = SNew(SOverlay);
	if (bInGame)
	{
		Layers->AddSlot()
		[
			SNew(SDPIScaler).DPIScale_Lambda([]() { const ULEUserSettings* S = ULEUserSettings::Get(); return S ? FMath::Clamp(S->HudScale, 0.7f, 1.4f) : 1.f; })
			[
				SAssignNew(Hud, SLEHudView).Controller(GetLEPC())
			]
		];
	}
	Layers->AddSlot()[SAssignNew(PageBox, SBox)];
	Layers->AddSlot()[SAssignNew(DialogBox, SBox)];
	ChildSlot[Layers];

	SetCanTick(true);
	ForceVolatile(true);
	SetVisibility(EVisibility::SelfHitTestInvisible);
	if (!bInGame)
	{
		SetPage(EPage::Main);
	}
}

void SLERoot::SetUiInput(bool bNew)
{
	SetVisibility(bNew ? EVisibility::Visible : EVisibility::SelfHitTestInvisible);
	APlayerController* PC = GetPC();
	if (!PC || !bInGame)
	{
		return; // the menu's controller stays in interface mode
	}
	PC->bShowMouseCursor = bNew;
	if (bNew)
	{
		PC->FlushPressedKeys();
		FInputModeUIOnly Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
	}
	else
	{
		PC->SetInputMode(FInputModeGameOnly());
	}
}

void SLERoot::SetPage(EPage New, EPanel NewPanel)
{
	Page = New;
	Panel = EPanel::None;
	PanelBox.Reset();
	ServerBox.Reset();
	SquadBoxes.Reset();
	SquadsShown.Reset();
	FirstMenuItem.Reset();
	FocusTarget.Reset();
	if (Hud)
	{
		Hud->bChatting = New == EPage::Chat;
		Hud->bCovered = New == EPage::Pause;
	}
	switch (New)
	{
	case EPage::Main:
	case EPage::Pause: PageBox->SetContent(BuildShell()); break;
	case EPage::Lobby: PageBox->SetContent(BuildLobby()); break;
	case EPage::Chat: PageBox->SetContent(BuildChatLine()); break;
	default: PageBox->SetContent(SNullWidget::NullWidget); break;
	}
	SetUiInput(New != EPage::None);
	if (NewPanel != EPanel::None)
	{
		SetPanel(NewPanel);
	}
}

void SLERoot::SetPanel(EPanel New)
{
	if (!PanelBox)
	{
		return;
	}
	if (Panel == EPanel::Settings)
	{
		SaveSettings();
	}
	const EPanel Old = Panel;
	Panel = New;
	PanelFirst.Reset();
	ServerBox.Reset();
	switch (New)
	{
	case EPanel::Host: PanelBox->SetContent(BuildHost()); break;
	case EPanel::Join: PanelBox->SetContent(BuildJoin()); break;
	case EPanel::Settings: PanelBox->SetContent(BuildSettings()); break;
	default: PanelBox->SetContent(SNullWidget::NullWidget); break;
	}
	FocusLater(New != EPanel::None ? PanelFirst : PanelButtons.Contains(Old) ? PanelButtons[Old] : FirstMenuItem);
}

void SLERoot::Back()
{
	if (bDialog)
	{
		LEPlayInterfaceSound(TEXT("Back"), 0.7f);
		CloseDialog();
		return;
	}
	if (Panel != EPanel::None)
	{
		LEPlayInterfaceSound(TEXT("Back"), 0.7f);
		SetPanel(EPanel::None);
		return;
	}
	switch (Page)
	{
	case EPage::Main: AskQuit(); break;
	case EPage::Lobby: AskLeave(); break;
	case EPage::Pause:
	case EPage::Chat: LEPlayInterfaceSound(TEXT("Back"), 0.7f); SetPage(EPage::None); break;
	default: break;
	}
}

void SLERoot::OpenPauseMenu()
{
	if (bInGame && Page == EPage::None)
	{
		LEPlayInterfaceSound(TEXT("Accept"), 0.7f);
		SetPage(EPage::Pause);
	}
}

void SLERoot::OpenChat()
{
	if (bInGame && Page == EPage::None)
	{
		SetPage(EPage::Chat);
	}
}

void SLERoot::ShowScores(bool bShow)
{
	if (Hud)
	{
		Hud->bScores = bShow;
	}
}

FReply SLERoot::OnKeyDown(const FGeometry& G, const FKeyEvent& E)
{
	const FKey Key = E.GetKey();
	if (Page != EPage::None && (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right || (Page == EPage::Pause && Key == EKeys::Gamepad_Special_Right)))
	{
		if (!E.IsRepeat())
		{
			Back();
		}
		return FReply::Handled();
	}
	if (Panel == EPanel::Settings && !bDialog && (Key == EKeys::Gamepad_LeftShoulder || Key == EKeys::Gamepad_RightShoulder || Key == EKeys::PageUp || Key == EKeys::PageDown))
	{
		SettingsTab = (SettingsTab + (Key == EKeys::Gamepad_LeftShoulder || Key == EKeys::PageUp ? 2 : 1)) % 3;
		RefreshSettingsTab();
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyDown(G, E);
}

FReply SLERoot::OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E)
{
	return Page != EPage::None ? FReply::Handled() : FReply::Unhandled(); // a click next to the buttons keeps the focus where it is
}

void SLERoot::Tick(const FGeometry& G, const double Now, const float DeltaTime)
{
	SCompoundWidget::Tick(G, Now, DeltaTime);
	APlayerController* PC = GetPC();
	ULESessionSubsystem* Sessions = GetSessions();
	if (!PC || !Sessions)
	{
		return;
	}

#if !UE_BUILD_SHIPPING
	TickBench(DeltaTime);
#endif
	if (!Script.IsEmpty())
	{
		if (ScriptNext <= 0.0)
		{
			ScriptNext = FPlatformTime::Seconds() + Script[0].Key;
		}
		else if (FPlatformTime::Seconds() >= ScriptNext)
		{
			const FString Line = Script[0].Value;
			Script.RemoveAt(0);
			ScriptNext = 0.0;
			if (Line.StartsWith(TEXT("le.")) || Line == TEXT("quit"))
			{
				PC->ConsoleCommand(Line);
			}
			else
			{
				TArray<FString> Words;
				Line.ParseIntoArrayWS(Words);
				Queued.Add(Words);
			}
		}
	}
	if (!Queued.IsEmpty())
	{
		const TArray<TArray<FString>> Lines = MoveTemp(Queued);
		Queued.Reset();
		for (const TArray<FString>& Args : Lines)
		{
			Command(Args);
		}
	}
	if (!bInGame)
	{
		ALEMenuCamera::Use(PC, -15.f);
	}
	if (!bInGame && !bDialog)
	{
		const FString Problem = Sessions->TakeProblem();
		if (!Problem.IsEmpty())
		{
			ShowProblem(Problem);
		}
	}
	if (const ALEGameState* GS = bInGame ? GetGS() : nullptr)
	{
		if (GS->IsInLobby())
		{
			ALEMenuCamera::Use(PC, 0.f);
			if (Page == EPage::None)
			{
				SetPage(EPage::Lobby);
			}
			const int32 Count = GS->GetMatchPhase() == ELEMatchPhase::Starting ? FMath::CeilToInt(GS->GetPhaseTimeRemaining()) : -1;
			if (Count != LastCount && Count > 0)
			{
				LEPlayInterfaceSound(TEXT("Move"), 1.f);
			}
			LastCount = Count;
		}
		else if (Page == EPage::Lobby)
		{
			CloseDialog();
			SetPage(EPage::None);
			for (TActorIterator<ALEMenuCamera> It(PC->GetWorld()); It; ++It)
			{
				It->Destroy();
				break;
			}
		}
	}
	if (Page == EPage::Lobby)
	{
		RefreshSquads();
	}
	if (ServerBox)
	{
		RefreshServers();
	}

	// ---- Focus: something is always lit, so keyboard and gamepad never lose their place ----
	if (Page == EPage::None)
	{
		return;
	}
	if (const TSharedPtr<SWidget> Target = FocusTarget.Pin())
	{
		FocusTarget.Reset();
		FSlateApplication::Get().SetAllUserFocus(Target, EFocusCause::SetDirectly);
		NextFocusCheck = Now + 0.3;
	}
	else if (Now > NextFocusCheck)
	{
		NextFocusCheck = Now + 0.3;
		const TSharedPtr<SWindow> Window = FSlateApplication::Get().FindWidgetWindow(AsShared());
		if (Window && Window == FSlateApplication::Get().GetActiveTopLevelRegularWindow() && !HasFocusedDescendants())
		{
			const TSharedPtr<SWidget> First = bDialog ? DialogFirst : Panel != EPanel::None && PanelFirst ? PanelFirst : FirstMenuItem;
			if (First)
			{
				FSlateApplication::Get().SetAllUserFocus(First, EFocusCause::SetDirectly);
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------ picture behind and around

int32 SLERoot::OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
	const float W = G.GetLocalSize().X, H = G.GetLocalSize().Y;
	FPainter P(G, Out, Layer);
	if (Page == EPage::Main)
	{
		float Fade = 1.f;
		for (TActorIterator<ALEMenuCamera> It(GetWorld()); It; ++It)
		{
			Fade = It->GetFade();
			break;
		}
		P.Box(0.f, 0.f, W, H, FLinearColor(0.f, 0.f, 0.f, Fade));
		P.Layer++;
		P.Gradient(0.f, 0.f, W * 0.62f, H, A(Ink, 0.96f), A(Ink, 0.f), true);
		P.Gradient(0.f, H * 0.62f, W, H * 0.38f, A(Ink, 0.f), A(Ink, 0.85f), false);
		P.Layer++;
		// The glass of the camera, its picture lines, and noise whenever it switches to another one.
		P.Image(Texture(TEXT("Grime")), 0.f, 0.f, W, H, FLinearColor(0.006f, 0.005f, 0.004f, 0.9f));
		P.Image(Texture(TEXT("Drops")), 0.f, 0.f, W, H, FLinearColor(0.45f, 0.55f, 0.60f, 0.42f));
		P.Layer++;
		P.ScanLines(W, H, 0.30f);
		P.Static(W, H, FMath::Max(0.05f, Fade * 0.75f));
		P.Layer += 2;
		PaintOverlay(P, W, H);
	}
	else if (Page == EPage::Pause)
	{
		P.Box(0.f, 0.f, W, H, A(Ink, 0.55f));
		P.Layer++;
		P.Gradient(0.f, 0.f, W * 0.7f, H, A(Ink, 0.92f), A(Ink, 0.f), true);
		P.Layer++;
		P.Image(Texture(TEXT("Grime")), 0.f, 0.f, W, H, FLinearColor(0.006f, 0.005f, 0.004f, 0.9f));
		P.ScanLines(W, H, 0.30f);
		P.Layer++;
		PaintOverlay(P, W, H);
	}
	return SCompoundWidget::OnPaint(Args, G, Cull, Out, Layer + 14, Style, bParentEnabled);
}

void SLERoot::PaintOverlay(const FPainter& P, float W, float H) const
{
	const FSlateFontInfo M = Font(EFace::Mono, 13.f, 20);
	const FLinearColor C = A(Bone, 0.85f);
	P.Logo(MenuLeft, 104.f, 76.f);
	const float R = W - 92.f;
	if (Page == EPage::Main)
	{
		const FDateTime Time = FDateTime::Now();
		const FString Stamp = FString::Printf(TEXT("%s  %02d:%02d:%02d:%02d"), *Time.ToString(TEXT("%Y-%m-%d")), Time.GetHour(), Time.GetMinute(), Time.GetSecond(), Time.GetMillisecond() * 30 / 1000);
		const float SW = P.Text(Stamp, R, 64.f, M, C, 1.f, true);
		if (Time.GetMillisecond() < 600)
		{
			P.Dot(R - SW - 66.f, 74.f, 6.f, Red);
		}
		P.Text(TEXT("REC"), R - SW - 48.f, 64.f, M, C, 0.f, true);
		for (TActorIterator<ALEMenuCamera> It(GetWorld()); It; ++It)
		{
			P.Text(FString::Printf(TEXT("CAM %02d  %s"), It->GetShot() + 1, *It->GetPlace()), R, 86.f, M, C, 1.f, true);
			break;
		}
		if (const ULEUserSettings* Settings = ULEUserSettings::Get())
		{
			P.Text(Settings->Callsign, R, H - 96.f, Font(EFace::MonoBold, 15.f, 20), Bone, 1.f, true);
		}
	}
	P.Text(FString(TEXT("ENTER  SELECT     ESC  BACK     ARROWS  MOVE")), MenuLeft, H - 96.f, M, A(Bone, 0.6f), 0.f, true);
}

// ------------------------------------------------------------------------------------------------ menu column

void SLERoot::ChooseMap(int32 Map)
{
	HostOptions.Map = FMath::Clamp(Map, 0, LEMaps::Num - 1);
	if (ULEUserSettings* Settings = ULEUserSettings::Get())
	{
		Settings->LastMap = HostOptions.Map;
		Settings->SaveSettings();
	}
}

TSharedRef<SWidget> SLERoot::BuildShell()
{
	const bool bMain = Page == EPage::Main;
	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);
	WrapUpDown(Column);
	PanelButtons.Reset();
	MenuNotes.Reset();
	auto Add = [&](TAttribute<FString> Text, EPanel Opens, FSimpleDelegate Do, const TCHAR* Note, const FLinearColor& Tint = Exit)
	{
		TSharedPtr<SLEButton> Button;
		Column->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
		[
			SAssignNew(Button, SLEButton).Look(ELEButtonLook::Menu).Text(Text).Tint(Tint).OnPress(Do)
			.Mark(TAttribute<FLinearColor>::CreateSPLambda(this, [this, Opens]() { return Opens != EPanel::None && Panel == Opens ? Exit : FLinearColor::Transparent; }))
		];
		MenuNotes.Emplace(Button, Note);
		if (!FirstMenuItem)
		{
			FirstMenuItem = Button;
		}
		if (Opens != EPanel::None)
		{
			PanelButtons.Add(Opens, Button);
		}
	};
	auto Open = [&](EPanel What) { return FSimpleDelegate::CreateSPLambda(this, [this, What]() { SetPanel(Panel == What ? EPanel::None : What); }); };
	if (bMain)
	{
		Add(FString(TEXT("PLAY SOLO")), EPanel::None, LE_DO(if (ULESessionSubsystem* S = GetSessions()) { S->StartSolo(HostOptions.Map); }), TEXT("You and one AI partner. Nobody else is coming."));
		Add(TAttribute<FString>::CreateSPLambda(this, [this]() { return FString(TEXT("MAP: ")) + LEMaps::Get(HostOptions.Map).Title; }), EPanel::None, LE_DO(ChooseMap((HostOptions.Map + 1) % LEMaps::Num)), TEXT("Press to change where you play, alone or as the host."));
		Add(FString(TEXT("HOST MATCH")), EPanel::Host, Open(EPanel::Host), TEXT("Open a lobby on this machine and decide who gets in."));
		Add(FString(TEXT("JOIN MATCH")), EPanel::Join, Open(EPanel::Join), TEXT("Find a lobby on your network, or enter an address."));
		Add(FString(TEXT("SETTINGS")), EPanel::Settings, Open(EPanel::Settings), TEXT("Sound, controls, picture."));
		Add(FString(TEXT("QUIT")), EPanel::None, LE_DO(AskQuit()), TEXT("Leave the city to the dead."), Red);
	}
	else
	{
		Add(FString(TEXT("RESUME")), EPanel::None, LE_DO(SetPage(EPage::None)), TEXT("They can still hear you. The match does not stop."));
		Add(FString(TEXT("SETTINGS")), EPanel::Settings, Open(EPanel::Settings), TEXT("Sound, controls, picture."));
		if (IsHostHere())
		{
			Add(FString(TEXT("RESTART MATCH")), EPanel::None, LE_DO(
				Ask(FString(TEXT("RESTART THE MATCH?")), FString(TEXT("Everybody starts over.")), FString(TEXT("RESTART")),
					LE_DO(if (UWorld* World = GetWorld()) { World->ServerTravel(TEXT("?Restart"), false); }), FString(TEXT("CANCEL")))), TEXT("Everybody starts over."));
		}
		Add(FString(TEXT("LEAVE MATCH")), EPanel::None, LE_DO(AskLeave()), TEXT("Back to the main menu."), Red);
	}
	FocusLater(FirstMenuItem);
	Column->AddSlot().AutoHeight().Padding(18.f, 22.f, 0.f, 0.f)[LEText(TAttribute<FString>::CreateSPLambda(this, [this]()
	{
		for (const TPair<TSharedPtr<SWidget>, const TCHAR*>& Item : MenuNotes)
		{
			if (Item.Key->HasAnyUserFocus().IsSet())
			{
				return FString(Item.Value);
			}
		}
		return FString(TEXT(" "));
	}), EFace::Semi, 17.f, Dim, 430.f)];
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(MenuLeft, 430.f, 0.f, 0.f).VAlign(VAlign_Top)[Column]
		+ SHorizontalBox::Slot().AutoWidth().Padding(48.f, 116.f, 0.f, 0.f).VAlign(VAlign_Top)[SAssignNew(PanelBox, SBox)];
}

namespace
{
	TSharedRef<SWidget> PanelTitle(TAttribute<FString> Title, TAttribute<FString> Under)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SLETitle).Text(Title).Size(36.f)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 18.f)[LEText(Under, EFace::Semi, 15.f, Dim, 720.f)];
	}
}

// ------------------------------------------------------------------------------------------------ host

TSharedRef<SWidget> SLERoot::BuildHost()
{
	TSharedPtr<SLEValueRow> First;
	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	WrapUpDown(Rows);
	Rows->AddSlot().AutoHeight()[PanelTitle(FString(TEXT("HOST A MATCH")), FString(TEXT("A lobby opens on this computer. The match starts when you say so.")))];
	Rows->AddSlot().AutoHeight()[SNew(SLETextRow).Text(FString(TEXT("MATCH NAME"))).Value(HostOptions.MatchName).MaxLength(20).NameOnly(true).LabelWidth(390.f)
		.OnChanged(FLEOnText::CreateSPLambda(this, [this](const FString& New) { HostOptions.MatchName = New; }))];
	Rows->AddSlot().AutoHeight()[SAssignNew(First, SLEValueRow).Text(FString(TEXT("MAP")))
		.Choices(TAttribute<TArray<FString>>::CreateLambda([]() { TArray<FString> All; for (int32 I = 0; I < LEMaps::Num; ++I) { All.Add(LEMaps::Get(I).Title); } return All; }))
		.Value(TAttribute<float>::CreateSPLambda(this, [this]() { return static_cast<float>(HostOptions.Map); }))
		.OnValue(FLEOnValue::CreateSPLambda(this, [this](float V) { ChooseMap(FMath::RoundToInt(V)); }))];
	Rows->AddSlot().AutoHeight()[SNew(SLEValueRow).Text(FString(TEXT("SQUADS OF THREE")))
		.Choices(TAttribute<TArray<FString>>::CreateLambda([]() { return TArray<FString>{ FString(TEXT("1  CO-OP")), TEXT("2"), TEXT("3"), TEXT("4") }; }))
		.Value(TAttribute<float>::CreateSPLambda(this, [this]() { return static_cast<float>(HostOptions.Squads - 1); }))
		.OnValue(FLEOnValue::CreateSPLambda(this, [this](float V) { HostOptions.Squads = FMath::RoundToInt(V) + 1; }))];
	Rows->AddSlot().AutoHeight()[SNew(SLEValueRow).Text(FString(TEXT("AI TEAMMATES"))).Choices(TAttribute<TArray<FString>>::CreateLambda([]() { return OnOff(); }))
		.Value(TAttribute<float>::CreateSPLambda(this, [this]() { return HostOptions.bCompanions ? 1.f : 0.f; }))
		.OnValue(FLEOnValue::CreateSPLambda(this, [this](float V) { HostOptions.bCompanions = V > 0.5f; }))];
	Rows->AddSlot().AutoHeight()[SNew(SLEValueRow).Text(FString(TEXT("ZOMBIES")))
		.Choices(TAttribute<TArray<FString>>::CreateLambda([]() { return TArray<FString>{ FString(TEXT("FEW")), FString(TEXT("NORMAL")), FString(TEXT("MANY")) }; }))
		.Value(TAttribute<float>::CreateSPLambda(this, [this]() { return static_cast<float>(HostOptions.Zombies); }))
		.OnValue(FLEOnValue::CreateSPLambda(this, [this](float V) { HostOptions.Zombies = FMath::RoundToInt(V); }))];
	Rows->AddSlot().AutoHeight()[SNew(SLEValueRow).Text(FString(TEXT("WHO CAN FIND IT")))
		.Choices(TAttribute<TArray<FString>>::CreateSPLambda(this, [this]() { const ULESessionSubsystem* S = GetSessions(); return TArray<FString>{ FString(TEXT("ADDRESS ONLY")), FString(S && S->HasSteam() ? TEXT("STEAM") : TEXT("LOCAL NETWORK")) }; }))
		.Value(TAttribute<float>::CreateSPLambda(this, [this]() { return HostOptions.bListed ? 1.f : 0.f; }))
		.OnValue(FLEOnValue::CreateSPLambda(this, [this](float V) { HostOptions.bListed = V > 0.5f; }))];
	Rows->AddSlot().AutoHeight().Padding(0.f, 22.f, 0.f, 0.f)[SNew(SLEButton).Text(FString(TEXT("OPEN LOBBY"))).Sound(TEXT("Start")).OnPress(LE_DO(if (ULESessionSubsystem* S = GetSessions()) { S->Host(HostOptions); }))];
	Rows->AddSlot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f)[LEText(TAttribute<FString>::CreateSPLambda(this, [this]() { const ULESessionSubsystem* S = GetSessions(); return S && S->HasSteam() && HostOptions.bListed ? FString(TEXT("Friends anywhere find it under JOIN MATCH. They need Steam running too. No open port, no VPN.")) : S && S->HasSteam() ? FString(TEXT("Friends outside your network need UDP port 7777 forwarded to this computer, or a shared VPN.")) : FString(TEXT("Steam is not running. Start it and restart the game to play with friends elsewhere without a VPN.")); }), EFace::Semi, 13.f, Dim, 720.f)];
	PanelFirst = First;
	return SNew(SLEPanel)[SNew(SBox).WidthOverride(740.f)[Rows]];
}

// ------------------------------------------------------------------------------------------------ join

TSharedRef<SWidget> SLERoot::BuildJoin()
{
	TSharedPtr<SLEButton> Refresh;
	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	WrapUpDown(Rows);
	Rows->AddSlot().AutoHeight()[PanelTitle(FString(TEXT("JOIN A MATCH")), TAttribute<FString>::CreateSPLambda(this, [this]() { const ULESessionSubsystem* S = GetSessions(); return S && S->HasSteam() ? FString(TEXT("Matches on Steam, or straight to a Steam code or an address.")) : FString(TEXT("Matches on your network, or straight to an address. Start Steam to see the others.")); }))];
	Rows->AddSlot().AutoHeight()[SNew(SBox).MinDesiredHeight(292.f)[SAssignNew(ServerBox, SVerticalBox)]];
	Rows->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 20.f)[SAssignNew(Refresh, SLEButton).Look(ELEButtonLook::Quiet)
		.Text(TAttribute<FString>::CreateSPLambda(this, [this]() { const ULESessionSubsystem* S = GetSessions(); return S && S->GetState() == ELESessionState::Searching ? FString(TEXT("SEARCHING...")) : FString(TEXT("REFRESH")); }))
		.OnPress(LE_DO(if (ULESessionSubsystem* S = GetSessions()) { S->Find(); }))];
	const FLEOnText Go = FLEOnText::CreateSPLambda(this, [this](const FString& Text) { if (ULESessionSubsystem* S = GetSessions()) { S->JoinAddress(Text); } });
	Rows->AddSlot().AutoHeight()[SNew(SLETextRow).Text(FString(TEXT("ADDRESS"))).Value(Address).Hint(TEXT("192.168.1.20:7777")).MaxLength(64).LabelWidth(220.f)
		.OnChanged(FLEOnText::CreateSPLambda(this, [this](const FString& New) { Address = New; })).OnEnter(Go)];
	Rows->AddSlot().AutoHeight().Padding(0.f, 14.f, 0.f, 0.f)[SNew(SLEButton)
		.Text(TAttribute<FString>::CreateSPLambda(this, [this]() { const ULESessionSubsystem* S = GetSessions(); return S && S->GetState() == ELESessionState::Joining ? FString(TEXT("CONNECTING...")) : FString(TEXT("CONNECT")); }))
		.Sound(TEXT("Start")).OnPress(LE_DO(if (ULESessionSubsystem* S = GetSessions()) { S->JoinAddress(Address); }))];
	PanelFirst = Refresh;
	ServersShown = 0;
	if (ULESessionSubsystem* S = GetSessions())
	{
		S->Find();
	}
	RefreshServers();
	return SNew(SLEPanel)[SNew(SBox).WidthOverride(740.f)[Rows]];
}

void SLERoot::RefreshServers()
{
	const ULESessionSubsystem* S = GetSessions();
	if (!S || !ServerBox)
	{
		return;
	}
	uint32 Hash = GetTypeHash(static_cast<int32>(S->GetState() == ELESessionState::Searching)) + 1;
	for (const FLEServerInfo& Info : S->GetServers())
	{
		Hash = HashCombine(Hash, GetTypeHash(FString::Printf(TEXT("%s|%s|%d|%d|%d|%d"), *Info.Name, *Info.Host, Info.Map, Info.Players, Info.Ping, Info.bInLobby ? 1 : 0)));
	}
	if (Hash == ServersShown)
	{
		return;
	}
	ServersShown = Hash;
	ServerBox->ClearChildren();
	const TArray<FLEServerInfo>& Servers = S->GetServers();
	if (Servers.IsEmpty())
	{
		const bool bBusy = S->GetState() == ELESessionState::Searching;
		ServerBox->AddSlot().AutoHeight().Padding(14.f, 40.f, 0.f, 0.f)[LEText(bBusy ? FString(S->HasSteam() ? TEXT("Looking on Steam...") : TEXT("Listening on the local network...")) : FString(S->HasSteam() ? TEXT("No match on Steam yet.") : TEXT("No match on this network.")), EFace::Semi, 20.f, Bone)];
		if (!bBusy)
		{
			ServerBox->AddSlot().AutoHeight().Padding(14.f, 4.f, 0.f, 0.f)[LEText(FString(TEXT("Host one yourself, or type the address your friend sees in the lobby.")), EFace::Semi, 15.f, Dim, 700.f)];
		}
		return;
	}
	for (int32 I = 0; I < FMath::Min(6, Servers.Num()); ++I)
	{
		const FLEServerInfo& Info = Servers[I];
		const FString Note = FString::Printf(TEXT("%s   %s   %d/%d   %d ms"), LEMaps::Get(Info.Map).Title, Info.bInLobby ? TEXT("LOBBY") : TEXT("PLAYING"), Info.Players, Info.MaxPlayers, Info.Ping);
		TSharedPtr<SLEButton> Row;
		ServerBox->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 3.f)[SAssignNew(Row, SLEButton).Look(ELEButtonLook::Row).Lamp(Info.bInLobby).Text(Info.Name).Note(Note).Sound(TEXT("Start"))
			.OnPress(FSimpleDelegate::CreateSPLambda(this, [this, I]() { if (ULESessionSubsystem* Sessions = GetSessions()) { Sessions->Join(I); } }))];
		if (I == 0)
		{
			FocusLater(Row);
		}
	}
}

// ------------------------------------------------------------------------------------------------ settings

TSharedRef<SWidget> SLERoot::BuildSettings()
{
	const TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
	static const TCHAR* Names[] = { TEXT("GAME"), TEXT("CONTROLS"), TEXT("VIDEO") };
	for (int32 I = 0; I < 3; ++I)
	{
		Tabs->AddSlot().FillWidth(1.f).Padding(0.f, 0.f, I < 2 ? 8.f : 0.f, 0.f)
		[
			SNew(SLEButton).Look(ELEButtonLook::Row).Text(FString(Names[I]))
			.Mark(TAttribute<FLinearColor>::CreateSPLambda(this, [this, I]() { return SettingsTab == I ? Exit : FLinearColor::Transparent; }))
			.OnPress(FSimpleDelegate::CreateSPLambda(this, [this, I]() { SettingsTab = I; RefreshSettingsTab(); }))
		];
	}
	const TSharedRef<SWidget> Out = SNew(SLEPanel)
	[
		SNew(SBox).WidthOverride(740.f).MinDesiredHeight(600.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)[SNew(SLETitle).Text(FString(TEXT("SETTINGS"))).Size(36.f)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 16.f)[Tabs]
			+ SVerticalBox::Slot().AutoHeight()[SAssignNew(TabBox, SBox)]
		]
	];
	RefreshSettingsTab();
	return Out;
}

void SLERoot::RefreshSettingsTab()
{
	ULEUserSettings* S = ULEUserSettings::Get();
	if (!S || !TabBox)
	{
		return;
	}
	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	TSharedPtr<SWidget> First;
	const TWeakPtr<SLERoot> Weak = SharedThis(this);
	auto Apply = [Weak]()
	{
		const TSharedPtr<SLERoot> Self = Weak.Pin();
		const ULEUserSettings* Now = ULEUserSettings::Get();
		if (Self && Now && Self->GetPC())
		{
			Now->ApplyTo(Cast<ALECharacter>(Self->GetPC()->GetPawn()));
			Now->ApplyVolume(Self->GetWorld());
		}
	};
	auto Slider = [&](TAttribute<FString> Text, float ULEUserSettings::* Field, float Min, float Max, float Step, bool bPercent, int32 Decimals = 0)
	{
		TSharedPtr<SLEValueRow> Row;
		Rows->AddSlot().AutoHeight()[SAssignNew(Row, SLEValueRow).Text(Text).Min(Min).Max(Max).Step(Step).Percent(bPercent).Decimals(Decimals)
			.Value(TAttribute<float>::CreateLambda([Field]() { return ULEUserSettings::Get()->*Field; }))
			.OnValue(FLEOnValue::CreateLambda([Field, Apply](float V) { ULEUserSettings::Get()->*Field = V; Apply(); }))];
		if (!First) { First = Row; }
	};
	auto Pick = [&](TAttribute<FString> Text, TFunction<TArray<FString>()> Choices, TFunction<float()> Get, TFunction<void(float)> Set, bool bEnabled = true)
	{
		TSharedPtr<SLEValueRow> Row;
		Rows->AddSlot().AutoHeight()[SAssignNew(Row, SLEValueRow).IsEnabled(bEnabled).Text(Text).Choices(TAttribute<TArray<FString>>::CreateLambda([Choices]() { return Choices(); }))
			.Value(TAttribute<float>::CreateLambda([Get]() { return Get(); })).OnValue(FLEOnValue::CreateLambda([Set, Apply](float V) { Set(V); Apply(); }))];
		if (!First) { First = Row; }
	};

	if (SettingsTab == 0)
	{
		Rows->AddSlot().AutoHeight()[SNew(SLETextRow).Text(FString(TEXT("CALLSIGN"))).Value(S->Callsign).MaxLength(16).NameOnly(true).LabelWidth(410.f)
			.OnChanged(FLEOnText::CreateLambda([](const FString& New) { const FString Clean = ULEUserSettings::CleanName(New); if (!Clean.IsEmpty()) { ULEUserSettings::Get()->Callsign = Clean; } }))];
		Slider(FString(TEXT("MASTER VOLUME")), &ULEUserSettings::MasterVolume, 0.f, 1.f, 0.05f, true);
		Slider(FString(TEXT("RAIN AND WIND")), &ULEUserSettings::WeatherVolume, 0.f, 1.f, 0.05f, true);
		Slider(FString(TEXT("CAMERA MOTION")), &ULEUserSettings::CameraMotion, 0.f, 1.f, 0.05f, true);
		Slider(FString(TEXT("HUD SIZE")), &ULEUserSettings::HudScale, 0.7f, 1.4f, 0.05f, true);
		Pick(FString(TEXT("RECORDING OVERLAY")), []() { return OnOff(); }, []() { return ULEUserSettings::Get()->bBodycamOverlay ? 1.f : 0.f; }, [](float V) { ULEUserSettings::Get()->bBodycamOverlay = V > 0.5f; });
		Rows->AddSlot().AutoHeight().Padding(14.f, 14.f, 0.f, 0.f)[LEText(FString(TEXT("Lower the camera motion if running makes you dizzy. A new callsign counts from the next match.")), EFace::Semi, 14.f, Dim, 700.f)];
	}
	else if (SettingsTab == 1)
	{
		Slider(FString(TEXT("MOUSE SENSITIVITY")), &ULEUserSettings::MouseSensitivity, 0.1f, 3.f, 0.05f, false, 2);
		Pick(FString(TEXT("INVERT LOOK UP / DOWN")), []() { return OnOff(); }, []() { return ULEUserSettings::Get()->bInvertY ? 1.f : 0.f; }, [](float V) { ULEUserSettings::Get()->bInvertY = V > 0.5f; });
		static const TCHAR* Keys[][2] = {
			{ TEXT("W A S D"), TEXT("Move") }, { TEXT("SHIFT"), TEXT("Run") }, { TEXT("SPACE"), TEXT("Jump, climb") }, { TEXT("CTRL / C"), TEXT("Crouch, slide") },
			{ TEXT("Q"), TEXT("Hook") }, { TEXT("V"), TEXT("Kick") }, { TEXT("E"), TEXT("Use") }, { TEXT("F"), TEXT("Flashlight") },
			{ TEXT("H"), TEXT("Draw, holster") }, { TEXT("R"), TEXT("Reload") }, { TEXT("1 2 3 4"), TEXT("Orders to the AI") }, { TEXT("TAB"), TEXT("Scores") },
			{ TEXT("ENTER"), TEXT("Squad chat") }, { TEXT("ESC / P"), TEXT("Menu") } };
		const TSharedRef<SHorizontalBox> Two = SNew(SHorizontalBox);
		for (int32 Half = 0; Half < 2; ++Half)
		{
			const TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
			for (int32 I = Half * 7; I < (Half + 1) * 7; ++I)
			{
				List->AddSlot().AutoHeight().Padding(0.f, 3.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(120.f)[LEText(FString(Keys[I][0]), EFace::MonoBold, 12.f, Bone)]]
					+ SHorizontalBox::Slot().AutoWidth()[LEText(FString(Keys[I][1]), EFace::Semi, 16.f, Dim)]
				];
			}
			Two->AddSlot().FillWidth(1.f).Padding(14.f, 0.f, 0.f, 0.f)[List];
		}
		Rows->AddSlot().AutoHeight().Padding(0.f, 26.f, 0.f, 0.f)[Two];
	}
	else
	{
		Slider(FString(TEXT("FIELD OF VIEW")), &ULEUserSettings::FieldOfView, 80.f, 115.f, 1.f, false);
		Pick(FString(TEXT("QUALITY")), []() { return TArray<FString>{ FString(TEXT("LOW")), FString(TEXT("MEDIUM")), FString(TEXT("HIGH")), TEXT("EPIC"), TEXT("CINEMATIC"), FString(TEXT("CUSTOM")) }; },
			[]() { const int32 L = ULEUserSettings::Get()->GetQuality(); return L < 0 || L > 4 ? 5.f : static_cast<float>(L); },
			[](float V)
			{
				ULEUserSettings* Now = ULEUserSettings::Get();
				const int32 Old = Now->GetQuality(), New = FMath::RoundToInt(V);
				Now->SetQuality(New > 3 ? (Old == 0 ? 3 : 0) : New); // four steps; the others only describe what is set elsewhere
				if (!GIsEditor) { Now->ApplyNonResolutionSettings(); }
			}, !GIsEditor);
		Pick(FString(TEXT("RENDER SCALE")), []() { return TArray<FString>{ TEXT("50%"), TEXT("58%"), TEXT("67%"), TEXT("77%"), TEXT("100%") }; },
			[]()
			{
				float Normal = 0.f, Scale = 100.f, Min = 0.f, Max = 100.f;
				ULEUserSettings::Get()->GetResolutionScaleInformationEx(Normal, Scale, Min, Max);
				return Scale <= 0.f || Scale > 90.f ? 4.f : Scale < 54.f ? 0.f : Scale < 62.f ? 1.f : Scale < 72.f ? 2.f : 3.f;
			},
			[](float V)
			{
				static const float Steps[] = { 50.f, 58.f, 67.f, 77.f, 100.f };
				ULEUserSettings::Get()->SetResolutionScaleValueEx(Steps[FMath::Clamp(FMath::RoundToInt(V), 0, 4)]);
				if (!GIsEditor) { ULEUserSettings::Get()->ApplyNonResolutionSettings(); }
			}, !GIsEditor);
		Pick(FString(TEXT("FRAME LIMIT")), []() { return TArray<FString>{ FString(TEXT("NONE")), TEXT("60"), TEXT("90"), TEXT("120"), TEXT("144") }; },
			[]() { const float L = ULEUserSettings::Get()->GetFrameRateLimit(); return L <= 0.f ? 0.f : L <= 60.f ? 1.f : L <= 90.f ? 2.f : L <= 120.f ? 3.f : 4.f; },
			[](float V) { static const float Limits[] = { 0.f, 60.f, 90.f, 120.f, 144.f }; ULEUserSettings::Get()->SetFrameRateLimit(Limits[FMath::Clamp(FMath::RoundToInt(V), 0, 4)]); if (!GIsEditor) { ULEUserSettings::Get()->ApplyNonResolutionSettings(); } }, !GIsEditor);
		Pick(FString(TEXT("VERTICAL SYNC")), []() { return OnOff(); }, []() { return ULEUserSettings::Get()->IsVSyncEnabled() ? 1.f : 0.f; }, [](float V) { ULEUserSettings::Get()->SetVSyncEnabled(V > 0.5f); if (!GIsEditor) { ULEUserSettings::Get()->ApplyNonResolutionSettings(); } }, !GIsEditor);

		// Window and resolution change together, when the player presses the button.
		Resolutions.Reset();
		UKismetSystemLibrary::GetSupportedFullscreenResolutions(Resolutions);
		Resolutions.RemoveAll([](const FIntPoint& R) { return R.Y < 720; });
		Resolutions.AddUnique(S->GetScreenResolution());
		PendingResolution = Resolutions.IndexOfByKey(S->GetScreenResolution());
		PendingWindow = S->GetFullscreenMode() == EWindowMode::Fullscreen ? 0 : S->GetFullscreenMode() == EWindowMode::WindowedFullscreen ? 1 : 2;
		Pick(FString(TEXT("WINDOW")), []() { return TArray<FString>{ FString(TEXT("FULL SCREEN")), FString(TEXT("BORDERLESS")), FString(TEXT("WINDOW")) }; },
			[Weak]() { const auto Self = Weak.Pin(); return Self ? static_cast<float>(Self->PendingWindow) : 0.f; }, [Weak](float V) { if (const auto Self = Weak.Pin()) { Self->PendingWindow = FMath::RoundToInt(V); } }, !GIsEditor);
		Pick(FString(TEXT("RESOLUTION")), [Weak]() { TArray<FString> List; if (const auto Self = Weak.Pin()) { for (const FIntPoint& R : Self->Resolutions) { List.Add(FString::Printf(TEXT("%d x %d"), R.X, R.Y)); } } return List; },
			[Weak]() { const auto Self = Weak.Pin(); return Self ? static_cast<float>(Self->PendingResolution) : 0.f; }, [Weak](float V) { if (const auto Self = Weak.Pin()) { Self->PendingResolution = FMath::RoundToInt(V); } }, !GIsEditor);
		Rows->AddSlot().AutoHeight().Padding(0.f, 16.f, 0.f, 0.f)[SNew(SLEButton).IsEnabled(!GIsEditor).Text(FString(TEXT("APPLY WINDOW AND RESOLUTION"))).OnPress(LE_DO(
			ULEUserSettings* Now = ULEUserSettings::Get();
			if (Now && Resolutions.IsValidIndex(PendingResolution))
			{
				Now->SetFullscreenMode(PendingWindow == 0 ? EWindowMode::Fullscreen : PendingWindow == 1 ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed);
				Now->SetScreenResolution(Resolutions[PendingResolution]);
				Now->ApplyResolutionSettings(false);
				Now->ConfirmVideoMode();
				Now->SaveSettings();
			}))];
		if (GIsEditor)
		{
			Rows->AddSlot().AutoHeight().Padding(14.f, 14.f, 0.f, 0.f)[LEText(FString(TEXT("In the editor the picture follows the editor's own settings.")), EFace::Semi, 14.f, Dim, 700.f)];
		}
	}
	TabBox->SetContent(Rows);
	PanelFirst = First;
	FocusLater(First);
}

void SLERoot::SaveSettings()
{
	if (ULEUserSettings* S = ULEUserSettings::Get())
	{
		S->SaveSettings();
	}
}

// ------------------------------------------------------------------------------------------------ lobby

TSharedRef<SWidget> SLERoot::BuildLobby()
{
	const ALEGameState* GS = GetGS();
	const int32 Teams = GS ? GS->GetNumTeams() : 4;
	const bool bHost = IsHostHere();
	TSharedRef<SHorizontalBox> Squads = SNew(SHorizontalBox);
	SquadBoxes.Reset();
	for (int32 I = 0; I < Teams; ++I)
	{
		TSharedPtr<SVerticalBox> Rows;
		Squads->AddSlot().FillWidth(1.f).MaxWidth(560.f).Padding(0.f, 0.f, I < Teams - 1 ? 20.f : 0.f, 0.f)
		[
			SNew(SLEPanel).Padding(FMargin(20.f, 16.f, 20.f, 20.f)).Alpha(0.92f).Accent(Team(I))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)[SNew(SLETitle).Text(TeamName(I)).Size(30.f).Color(Team(I))]
				+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(210.f)[SAssignNew(Rows, SVerticalBox)]]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
				[
					SNew(SLEButton).Look(ELEButtonLook::Quiet)
					.IsEnabled(TAttribute<bool>::CreateSPLambda(this, [this, I]()
					{
						const ALEGameState* State = GetGS();
						const ALEPlayerState* Me = GetPC() ? GetPC()->GetPlayerState<ALEPlayerState>() : nullptr;
						return State && Me && Me->GetTeamId() != I && State->GetTeamMembers(I).Num() < State->GetPlayersPerTeam();
					}))
					.Text(TAttribute<FString>::CreateSPLambda(this, [this, I]()
					{
						const ALEGameState* State = GetGS();
						const ALEPlayerState* Me = GetPC() ? GetPC()->GetPlayerState<ALEPlayerState>() : nullptr;
						return Me && Me->GetTeamId() == I ? FString(TEXT("YOUR SQUAD")) : State && State->GetTeamMembers(I).Num() >= State->GetPlayersPerTeam() ? FString(TEXT("FULL")) : FString(TEXT("JOIN SQUAD"));
					}))
					.OnPress(FSimpleDelegate::CreateSPLambda(this, [this, I]() { if (ALEPlayerController* PC = GetLEPC()) { PC->Server_JoinTeam(static_cast<uint8>(I)); } }))
				]
			]
		];
		SquadBoxes.Add(Rows);
	}

	TSharedRef<SVerticalBox> Head = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[LEText(FString(TEXT("LOBBY  /  ")) + LEMaps::Of(GetWorld()).Title, EFace::MonoBold, 15.f, Lit, 0.f, 40)]
		+ SVerticalBox::Slot().AutoHeight()[SNew(SLETitle).Text(TAttribute<FString>::CreateSPLambda(this, [this]() { const ALEGameState* State = GetGS(); return State && !State->GetMatchName().IsEmpty() ? State->GetMatchName().ToUpper() : FString(LEMaps::Of(GetWorld()).Title); })).Size(56.f)];

	TSharedRef<SVerticalBox> Invite = SNew(SVerticalBox);
	if (bHost)
	{
		const FString Vpn = GetSessions() ? GetSessions()->GetVpnAddress() : FString();
		const FString Code = GetSessions() ? GetSessions()->GetSteamCode() : FString();
		const FString Mine = !Code.IsEmpty() ? Code : !Vpn.IsEmpty() ? Vpn : GetSessions() ? GetSessions()->GetLocalAddress() : FString();
		Invite->AddSlot().AutoHeight().HAlign(HAlign_Right)[LEText(FString(!Code.IsEmpty() ? TEXT("STEAM CODE FOR YOUR FRIENDS") : Vpn.IsEmpty() ? TEXT("ADDRESS ON THIS NETWORK") : TEXT("ADDRESS FOR YOUR FRIENDS  (VPN)")), EFace::Mono, 13.f, Dim, 0.f, 20)];
		Invite->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 6.f, 0.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 20.f, 0.f)[LEText(Mine, EFace::MonoBold, 20.f, Bone)]
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SLEButton).Look(ELEButtonLook::Quiet)
				.Text(TAttribute<FString>::CreateSPLambda(this, [this]() { return FPlatformTime::Seconds() - CopiedAt < 2.0 ? FString(TEXT("COPIED")) : FString(TEXT("COPY")); }))
				.OnPress(FSimpleDelegate::CreateSPLambda(this, [this, Mine]() { FPlatformApplicationMisc::ClipboardCopy(*Mine); CopiedAt = FPlatformTime::Seconds(); }))]
		];
		if (!Code.IsEmpty())
		{
			Invite->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 10.f, 0.f, 0.f)
			[
				SNew(SLEButton).Look(ELEButtonLook::Quiet).Width(260.f).Text(FString(TEXT("INVITE STEAM FRIEND")))
				.OnPress(LE_DO(if (GetSessions()) { GetSessions()->OpenInvite(); }))
			];
		}
	}

	TSharedPtr<SLEButton> Ready, Start;
	TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
	Buttons->AddSlot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)[SNew(SLEButton).Look(ELEButtonLook::Quiet).Width(180.f).Text(FString(TEXT("LEAVE"))).Sound(TEXT("Back")).OnPress(LE_DO(AskLeave()))];
	Buttons->AddSlot().AutoWidth().Padding(0.f, 0.f, bHost ? 12.f : 0.f, 0.f)
	[
		SAssignNew(Ready, SLEButton).Look(bHost ? ELEButtonLook::Quiet : ELEButtonLook::Action).Width(240.f)
		.Text(TAttribute<FString>::CreateSPLambda(this, [this]() { const ALEPlayerState* Me = GetPC() ? GetPC()->GetPlayerState<ALEPlayerState>() : nullptr; return Me && Me->IsReady() ? FString(TEXT("NOT READY")) : FString(TEXT("READY")); }))
		.OnPress(LE_DO(const ALEPlayerState* Me = GetPC() ? GetPC()->GetPlayerState<ALEPlayerState>() : nullptr; if (Me && GetLEPC()) { GetLEPC()->Server_SetReady(!Me->IsReady()); }))
	];
	if (bHost)
	{
		Buttons->AddSlot().AutoWidth()[SAssignNew(Start, SLEButton).Width(300.f).Sound(TEXT("Start"))
			.Text(TAttribute<FString>::CreateSPLambda(this, [this]() { const ALEGameState* State = GetGS(); return State && State->GetMatchPhase() == ELEMatchPhase::Starting ? FString(TEXT("STOP COUNTDOWN")) : FString(TEXT("START MATCH")); }))
			.OnPress(LE_DO(if (ALEPlayerController* PC = GetLEPC()) { PC->Server_ToggleStart(); }))];
	}
	FirstMenuItem = bHost ? Start : Ready;
	FocusLater(FirstMenuItem);

	const TAttribute<FString> Status = TAttribute<FString>::CreateSPLambda(this, [this, bHost]()
	{
		const ALEGameState* State = GetGS();
		if (!State)
		{
			return FString();
		}
		if (State->GetMatchPhase() == ELEMatchPhase::Starting)
		{
			return FString(TEXT("STARTING IN ")) + FString::FromInt(FMath::CeilToInt(State->GetPhaseTimeRemaining()));
		}
		int32 All = 0, NumReady = 0;
		for (const APlayerState* PS : State->PlayerArray)
		{
			const ALEPlayerState* P = Cast<ALEPlayerState>(PS);
			All++;
			NumReady += P && P->IsReady() ? 1 : 0;
		}
		return FString::Printf(TEXT("%d / %d %s%s"), NumReady, All, TEXT("READY"), bHost ? TEXT("") : TEXT("  -  THE HOST STARTS THE MATCH"));
	});

	const TAttribute<FString> Rules = TAttribute<FString>::CreateSPLambda(this, [this]()
	{
		const ALEGameState* State = GetGS();
		if (!State)
		{
			return FString();
		}
		static const TCHAR* Amount[] = { TEXT("FEW"), TEXT("NORMAL"), TEXT("MANY") };
		const int32 Z = FMath::Clamp(State->GetZombieLevel(), 0, 2);
		return FString::Printf(TEXT("%s %d x %d     %s %s     %s %s     %s %d"), TEXT("SQUADS"), State->GetNumTeams(), State->GetPlayersPerTeam(), TEXT("AI TEAMMATES"), *OnOff()[State->HasCompanions() ? 1 : 0],
			TEXT("ZOMBIES"), Amount[Z], TEXT("GENERATORS"), State->GetPowerRequired());
	});

	TSharedRef<SVerticalBox> Talk = SNew(SVerticalBox);
	for (int32 Line = 4; Line >= 0; --Line)
	{
		Talk->AddSlot().AutoHeight()[LEText(TAttribute<FString>::CreateSPLambda(this, [this, Line]()
		{
			const ALEPlayerController* PC = GetLEPC();
			const int32 Index = PC ? PC->GetChat().Num() - 1 - Line : -1;
			return Index >= 0 ? PC->GetChat()[Index].Sender + TEXT(":  ") + PC->GetChat()[Index].Text : FString(TEXT(" "));
		}), EFace::Semi, 15.f, Bone, 700.f)];
	}
	Talk->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)[SNew(SLETextRow).Text(FString(TEXT("SAY"))).LabelWidth(80.f).MaxLength(120).ClearOnCommit(true).Hint(FString(TEXT("message to everyone, Enter sends")))
		.OnEnter(FLEOnText::CreateSP(this, &SLERoot::SendChat))];

	return SNew(SBackgroundBlur).BlurStrength(5.f).Padding(0.f)
	[
		SNew(SLEPanel).Padding(FMargin(MenuLeft, 84.f, MenuLeft, 84.f)).Scrim(0.62f).Noise(0.06f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)[Head]
				+ SHorizontalBox::Slot().AutoWidth()[Invite]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 56.f, 0.f, 0.f)[Squads]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 26.f, 0.f, 0.f)[LEText(Rules, EFace::Mono, 13.f, A(Bone, 0.8f), 0.f, 20)]
			+ SVerticalBox::Slot().FillHeight(1.f)[SNew(SSpacer)]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 60.f, 0.f).VAlign(VAlign_Bottom)[Talk]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 0.f, 0.f, 14.f)[LEText(Status, EFace::Bold, 24.f, Bone, 0.f, 20)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[Buttons]
				]
			]
		]
	];
}

void SLERoot::RefreshSquads()
{
	const ALEGameState* GS = GetGS();
	const APlayerController* PC = GetPC();
	if (!GS || !PC)
	{
		return;
	}
	if (SquadBoxes.Num() != GS->GetNumTeams())
	{
		SetPage(EPage::Lobby); // the number of squads arrived after the page was built
	}
	const bool bHost = IsHostHere();
	FString Key = GetPC()->PlayerState ? FString::FromInt(GetPC()->PlayerState->GetPlayerId()) : FString();
	for (const APlayerState* Any : GS->PlayerArray)
	{
		if (const ALEPlayerState* PS = Cast<ALEPlayerState>(Any))
		{
			Key += FString::Printf(TEXT("|%d,%d,%d,%d,%s"), PS->GetPlayerId(), PS->GetTeamId(), PS->IsReady() ? 1 : 0, PS->IsHost() ? 1 : 0, *PS->GetPlayerName());
		}
	}
	if (Key == SquadsShown)
	{
		return;
	}
	SquadsShown = Key;
	for (int32 I = 0; I < SquadBoxes.Num(); ++I)
	{
		SquadBoxes[I]->ClearChildren();
		const TArray<ALEPlayerState*> Members = GS->GetTeamMembers(I);
		for (int32 J = 0; J < GS->GetPlayersPerTeam(); ++J)
		{
			TSharedRef<SWidget> Row = SNullWidget::NullWidget;
			if (Members.IsValidIndex(J))
			{
				const ALEPlayerState* PS = Members[J];
				const bool bMine = PS == PC->PlayerState;
				const FString Note = PS->IsHost() ? FString(TEXT("HOST")) : bHost && !bMine ? FString(TEXT("KICK")) : bMine ? FString(TEXT("YOU")) : FString();
				const TWeakObjectPtr<ALEPlayerState> Weak(const_cast<ALEPlayerState*>(PS));
				Row = SNew(SLEButton).Look(ELEButtonLook::Row).Height(62.f).Text(PS->GetPlayerName()).Note(Note).Lamp(PS->IsReady()).IsEnabled(true).Mark(bMine ? Team(I) : FLinearColor::Transparent)
					.OnPress(FSimpleDelegate::CreateSPLambda(this, [this, Weak, bMine]()
					{
						if (!IsHostHere() || bMine || !Weak.IsValid())
						{
							return;
						}
						Ask(FString(TEXT("REMOVE THIS PLAYER?")), Weak->GetPlayerName(), FString(TEXT("REMOVE")),
							FSimpleDelegate::CreateSPLambda(this, [this, Weak]() { if (GetLEPC() && Weak.IsValid()) { GetLEPC()->Server_Kick(Weak.Get()); } }), FString(TEXT("CANCEL")), Red);
					}));
			}
			else
			{
				Row = SNew(SBox).HeightOverride(62.f).VAlign(VAlign_Center).Padding(FMargin(16.f, 0.f))[LEText(FString(TEXT("empty")), EFace::Mono, 13.f, A(Dim, 0.8f))];
			}
			SquadBoxes[I]->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)[Row];
		}
	}
}

// ------------------------------------------------------------------------------------------------ chat

TSharedRef<SWidget> SLERoot::BuildChatLine()
{
	TSharedPtr<SLETextRow> Line;
	const TSharedRef<SWidget> Out = SNew(SBox).HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(FMargin(52.f, 270.f, 0.f, 0.f))
	[
		SNew(SLEPanel).Padding(FMargin(8.f, 2.f)).Alpha(0.75f)
		[
			SNew(SBox).WidthOverride(620.f)
			[
				SAssignNew(Line, SLETextRow).Text(FString(TEXT("SQUAD"))).LabelWidth(100.f).MaxLength(120).ClearOnCommit(true)
				.OnEnter(FLEOnText::CreateSPLambda(this, [this](const FString& Text) { SendChat(Text); SetPage(EPage::None); }))
				.OnEscape(LE_DO(Back()))
			]
		]
	];
	const TWeakPtr<SLETextRow> Weak = Line;
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateLambda([Weak](double, float)
	{
		if (const TSharedPtr<SLETextRow> Row = Weak.Pin())
		{
			Row->FocusInput();
		}
		return EActiveTimerReturnType::Stop;
	}));
	return Out;
}

void SLERoot::SendChat(const FString& Text)
{
	const FString Clean = Text.TrimStartAndEnd();
	if (ALEPlayerController* PC = GetLEPC(); PC && !Clean.IsEmpty())
	{
		PC->SendTeamMessage(Clean);
	}
}

// ------------------------------------------------------------------------------------------------ dialogs

void SLERoot::Ask(const FString& Title, const FString& Text, const FString& Yes, FSimpleDelegate OnYes, const FString& No, const FLinearColor& Accent)
{
	TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
	TSharedPtr<SLEButton> First, Second;
	Buttons->AddSlot().AutoWidth()[SAssignNew(First, SLEButton).Width(220.f).Tint(Accent == Red ? Red : Exit).Text(Yes)
		.OnPress(FSimpleDelegate::CreateSPLambda(this, [this, OnYes]() { CloseDialog(); OnYes.ExecuteIfBound(); }))];
	if (!No.IsEmpty())
	{
		Buttons->AddSlot().AutoWidth().Padding(12.f, 0.f, 0.f, 0.f)[SAssignNew(Second, SLEButton).Look(ELEButtonLook::Quiet).Width(220.f).Text(No).Sound(TEXT("Back")).OnPress(LE_DO(CloseDialog()))];
	}
	DialogBox->SetContent(
		SNew(SLEPanel).Padding(0.f).Scrim(0.70f).Noise(Accent == Amber ? 0.8f : 0.1f)
		[
			SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SLEPanel).Alpha(0.97f).Accent(Accent).Padding(FMargin(44.f, 34.f))
				[
					SNew(SBox).WidthOverride(620.f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[SNew(SLETitle).Text(Title).Size(36.f).Color(Accent)]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 28.f)[LEText(Text, EFace::Semi, 18.f, Bone, 620.f)]
						+ SVerticalBox::Slot().AutoHeight()[Buttons]
					]
				]
			]
		]);
	bDialog = true;
	DialogFirst = Accent == Red && Second ? Second : First; // a second Enter must not end a match
	PageBox->SetEnabled(false);
	FocusLater(DialogFirst);
}

void SLERoot::CloseDialog()
{
	if (bDialog)
	{
		bDialog = false;
		DialogFirst.Reset();
		DialogBox->SetContent(SNullWidget::NullWidget);
		PageBox->SetEnabled(true);
		FocusLater(Panel != EPanel::None && PanelFirst ? PanelFirst : FirstMenuItem);
	}
}

void SLERoot::ShowProblem(const FString& Code)
{
	FString Text = FString(TEXT("The connection to the match was lost."));
	if (Code == TEXT("KICKED")) { Text = FString(TEXT("The host removed you from the match.")); }
	else if (Code == TEXT("FULL")) { Text = FString(TEXT("The match is full.")); }
	else if (Code == TEXT("REFUSED")) { Text = FString(TEXT("The host did not let you in.")); }
	else if (Code == TEXT("NOANSWER")) { Text = FString(TEXT("Nobody answers at that address. Check it, and ask the host whether the lobby is open.")); }
	else if (Code == TEXT("VERSION")) { Text = FString(TEXT("You and the host run different versions of the game.")); }
	else if (Code == TEXT("ADDRESS")) { Text = FString(TEXT("That is not an address. It looks like 192.168.1.20:7777.")); }
	else if (Code == TEXT("NOSTEAM")) { Text = FString(TEXT("That is a Steam code. Start Steam, then restart the game.")); }
	else if (Code == TEXT("JOIN")) { Text = FString(TEXT("That match is gone. Refresh the list.")); }
	LEPlayInterfaceSound(TEXT("Alert"));
	Ask(FString(TEXT("NO SIGNAL")), Text, FString(TEXT("OK")), FSimpleDelegate(), FString(), Amber);
}

void SLERoot::AskLeave()
{
	const bool bHost = IsHostHere() && GetWorld() && GetWorld()->GetNetMode() == NM_ListenServer;
	Ask(FString(TEXT("LEAVE THE MATCH?")), bHost ? FString(TEXT("You are the host: the match ends for everybody.")) : FString(TEXT("You go back to the main menu.")),
		FString(TEXT("LEAVE")), LE_DO(if (ULESessionSubsystem* S = GetSessions()) { S->Leave(); }), FString(TEXT("STAY")), Red);
}

void SLERoot::AskQuit()
{
	Ask(FString(TEXT("QUIT THE GAME?")), FString(TEXT("Your settings are saved.")), FString(TEXT("QUIT")),
		LE_DO(SaveSettings(); UKismetSystemLibrary::QuitGame(GetWorld(), GetPC(), EQuitPreference::Quit, false)), FString(TEXT("STAY")), Red);
}

// ------------------------------------------------------------------------------------------------ console

void SLERoot::Command(const TArray<FString>& Args)
{
	const FString What = Args.Num() ? Args[0].ToLower() : FString();
	const FString More = Args.Num() > 1 ? Args[1] : FString();
	const FString Rest = FString::Join(TArrayView<const FString>(Args).RightChop(FMath::Min(1, Args.Num())), TEXT(" "));
	ULESessionSubsystem* S = GetSessions();
	ALEPlayerController* PC = GetLEPC();
	if (What == TEXT("page"))
	{
		CloseDialog();
		const EPage Shell = bInGame ? EPage::Pause : EPage::Main;
		if (More == TEXT("close")) { SetPage(EPage::None); }
		else if (More == TEXT("pause")) { SetPage(EPage::Pause); }
		else if (More == TEXT("main")) { SetPage(EPage::Main); }
		else if (More == TEXT("chat")) { SetPage(EPage::Chat); }
		else if (More == TEXT("lobby")) { SetPage(EPage::Lobby); }
		else if (More == TEXT("host")) { SetPage(Shell, EPanel::Host); }
		else if (More == TEXT("join")) { SetPage(Shell, EPanel::Join); }
		else if (More == TEXT("settings")) { SettingsTab = Args.Num() > 2 ? FCString::Atoi(*Args[2]) % 3 : 0; SetPage(Shell, EPanel::Settings); }
		else if (More == TEXT("scores")) { ShowScores(!Hud || !Hud->bScores); }
		else if (More == TEXT("quit")) { AskQuit(); }
	}
#if !UE_BUILD_SHIPPING
	else if (What == TEXT("con") && GetPC()) { GetPC()->ConsoleCommand(Rest); }
	else if (What == TEXT("bench"))
	{
		Bench = FBench();
		Bench.Name = More;
		Bench.From = FPlatformTime::Seconds();
		Bench.Until = Bench.From + (Args.Num() > 2 ? FCString::Atof(*Args[2]) : 5.f);
	}
	else if (What == TEXT("goto") && Args.Num() > 5 && GetPC() && GetPC()->GetPawn())
	{
		const FRotator Look(FCString::Atof(*Args[5]), FCString::Atof(*Args[4]), 0.f);
		GetPC()->GetPawn()->SetActorLocation(FVector(FCString::Atof(*Args[1]), FCString::Atof(*Args[2]), FCString::Atof(*Args[3])), false, nullptr, ETeleportType::TeleportPhysics);
		GetPC()->SetControlRotation(Look);
	}
#endif
	else if (What == TEXT("map")) { ChooseMap(FCString::Atoi(*More)); }
	else if (What == TEXT("solo") && S) { S->StartSolo(HostOptions.Map); }
	else if (What == TEXT("host") && S) { if (!More.IsEmpty()) { HostOptions.Squads = FMath::Clamp(FCString::Atoi(*More), 1, 4); } S->Host(HostOptions); }
	else if (What == TEXT("find") && S) { S->Find(); }
	else if (What == TEXT("join") && S) { if (More.IsNumeric() && !More.Contains(TEXT("."))) { S->Join(FCString::Atoi(*More)); } else { S->JoinAddress(More); } }
	else if (What == TEXT("leave") && S) { S->Leave(); }
	else if (What == TEXT("start") && PC) { PC->Server_ToggleStart(); }
	else if (What == TEXT("ready") && PC) { PC->Server_SetReady(More != TEXT("0")); }
	else if (What == TEXT("team") && PC) { PC->Server_JoinTeam(static_cast<uint8>(FMath::Clamp(FCString::Atoi(*More), 0, 3))); }
	else if (What == TEXT("say") && PC) { SendChat(Rest); }
	else if (What == TEXT("shot"))
	{
		// This player's own viewport with the interface on it (several games may run in one editor).
		const UGameViewportClient* View = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
		const TSharedPtr<SViewport> Widget = View ? View->GetGameViewportWidget() : nullptr;
		TArray<FColor> Pixels;
		FIntVector Size;
		bool bSaved = false;
		if (Widget && FSlateApplication::Get().TakeScreenshot(Widget.ToSharedRef(), Pixels, Size))
		{
			for (FColor& C : Pixels)
			{
				C.A = 255;
			}
			bSaved = FImageUtils::SaveImageByExtension(*Rest, FImageView(Pixels.GetData(), Size.X, Size.Y));
		}
		UE_LOG(LogLastExitGame, Display, TEXT("[UI] picture %s: %s"), *Rest, bSaved ? TEXT("saved") : TEXT("failed"));
	}
	else if (What == TEXT("key"))
	{
		// Exactly what a key press does: to whatever has the focus.
		// Between two frames, like the real ones: while the interface is being painted there is no map of what lies where.
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([More](float)
		{
			const FKeyEvent Event(FKey(*More), FModifierKeysState(), 0, false, 0, 0);
			FSlateApplication::Get().ProcessKeyDownEvent(Event);
			FSlateApplication::Get().ProcessKeyUpEvent(Event);
			return false;
		}));
	}
	else if (What == TEXT("loading"))
	{
		DialogBox->SetContent(SNew(SLELoadingScreen));
	}
	else if (What == TEXT("kick") && PC && GetGS())
	{
		for (APlayerState* PS : GetGS()->PlayerArray)
		{
			if (PS && PS != PC->PlayerState) { PC->Server_Kick(PS); break; }
		}
	}
	else if (What == TEXT("state"))
	{
		const ALEGameState* GS = GetGS();
		UE_LOG(LogLastExitGame, Display, TEXT("[UI] page %d panel %d dialog %d net %d lobby %d phase %d players %d pawn %s servers %d focus %s"), static_cast<int32>(Page), static_cast<int32>(Panel), bDialog ? 1 : 0,
			GetWorld() ? static_cast<int32>(GetWorld()->GetNetMode()) : -1, GS && GS->IsInLobby() ? 1 : 0, GS ? static_cast<int32>(GS->GetMatchPhase()) : -1, GS ? GS->PlayerArray.Num() : 0,
			*GetNameSafe(GetPC() ? GetPC()->GetPawn() : nullptr), S ? S->GetServers().Num() : 0, HasFocusedDescendants() ? TEXT("yes") : TEXT("no"));
		if (GS)
		{
			for (const APlayerState* Any : GS->PlayerArray)
			{
				const ALEPlayerState* PS = Cast<ALEPlayerState>(Any);
				UE_LOG(LogLastExitGame, Display, TEXT("[UI]   %s team %d ready %d host %d"), *GetNameSafe(Any), PS ? PS->GetTeamId() : -1, PS && PS->IsReady() ? 1 : 0, PS && PS->IsHost() ? 1 : 0);
			}
		}
	}
	else
	{
		UE_LOG(LogLastExitGame, Warning, TEXT("[UI] unknown command '%s'"), *What);
	}
}
