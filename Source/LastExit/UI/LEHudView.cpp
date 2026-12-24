#include "UI/LEHudView.h"

#include "Camera/PlayerCameraManager.h"
#include "Core/LEGameState.h"
#include "Core/LEPlayerController.h"
#include "Core/LEPlayerState.h"
#include "Core/LESessionSubsystem.h"
#include "Core/LEUserSettings.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Match/LEExtractionZone.h"
#include "Misc/DateTime.h"
#include "Movement/LECharacterMovementComponent.h"
#include "Player/LEAbilityComponent.h"
#include "Player/LECharacter.h"
#include "Player/LEVitalsComponent.h"
#include "UI/LEWidgets.h"
#include "Weapon/LEPistolComponent.h"
#include "World/LEMechanism.h"
#include "World/LEPowerStation.h"
#include "World/LERoofBreaker.h"

using namespace LEUI;

static TAutoConsoleVariable<int32> CVarHudDebug(TEXT("le.HUD.Debug"), 0, TEXT("1: movement and vitals readout for tuning."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarHudShow(TEXT("le.HUD.Show"), 1, TEXT("0: no heads-up display (films, pictures)."), ECVF_Default);

struct SLEHudView::FFrame
{
	FPainter P;
	float W, H;
	double Now;
	ALEPlayerController* PC;
	const ALEGameState* GS;
	const ALEPlayerState* Self;
	const ALECharacter* Me;
	const ULEUserSettings* Settings;
};

void SLEHudView::Construct(const FArguments& Args)
{
	Controller = Args._Controller;
	SetCanTick(true);
	ForceVolatile(true);
	SetVisibility(EVisibility::HitTestInvisible);
}

void SLEHudView::Say(const FString& Text, const FString& Under, const FLinearColor& Color, float Seconds)
{
	ToastText = Text;
	ToastUnder = Under;
	ToastColor = Color;
	ToastTime = Seconds;
	ToastStart = FPlatformTime::Seconds();
}

void SLEHudView::Tick(const FGeometry& G, const double Now, const float DeltaTime)
{
	SLeafWidget::Tick(G, Now, DeltaTime);
	ALEPlayerController* PC = Controller.Get();
	UWorld* World = PC ? PC->GetWorld() : nullptr;
	const ALEGameState* GS = World ? World->GetGameState<ALEGameState>() : nullptr;
	if (!GS)
	{
		return;
	}
	const ALECharacter* Me = Cast<ALECharacter>(PC->GetPawn());

	// ---- What just happened ----
	const ELEMatchPhase Phase = GS->GetMatchPhase();
	const ALEPlayerState* Self = PC->GetPlayerState<ALEPlayerState>();
	if (bPhaseKnown && Phase != LastPhase)
	{
		const uint8 Caller = GS->GetExtractionZone() ? GS->GetExtractionZone()->GetCallingTeam() : ALEPlayerState::NoTeam;
		const bool bOurs = Self && Caller == Self->GetTeamId();
		if (Phase == ELEMatchPhase::InProgress)
		{
			Say(FString(TEXT("GET OUT OF ")) + LEMaps::Of(GS->GetWorld()).Title, GS->GetPowerRequired() > 0 ? FString::Printf(TEXT("Roof breakers first, then the generators, then the %s roof."), *FString(LEMaps::Of(GS->GetWorld()).ExitBuilding).ToLower()) : FString(), Bone, 5.f);
			LEPlayInterfaceSound(TEXT("Start"));
		}
		else if (Phase == ELEMatchPhase::ExtractionAvailable && LastPhase == ELEMatchPhase::InProgress)
		{
			Say(FString(TEXT("EXTRACTION OPEN")), FString::Printf(TEXT("Your whole squad on the %s roof calls the helicopter."), *FString(LEMaps::Of(GS->GetWorld()).ExitBuilding).ToLower()), Exit, 5.f);
			LEPlayInterfaceSound(TEXT("Alert"));
		}
		else if (Phase == ELEMatchPhase::ExtractionAvailable)
		{
			Say(FString(TEXT("EXTRACTION ABORTED")), FString(TEXT("The squad left the roof.")), Red);
			LEPlayInterfaceSound(TEXT("Alert"));
		}
		else if (Phase == ELEMatchPhase::ExtractionInProgress)
		{
			Say(bOurs ? FString(TEXT("HELICOPTER CALLED")) : FString(TEXT("ANOTHER SQUAD IS LEAVING")),
				bOurs ? FString(TEXT("Hold the roof until it lands.")) : FString(TEXT("Get to the roof and stop them.")), bOurs ? Exit : Red, 5.f);
			LEPlayInterfaceSound(TEXT("Alert"));
		}
	}
	if (LastPower >= 0 && GS->GetPowerRunning() > LastPower && Phase == ELEMatchPhase::InProgress)
	{
		Say(FString::Printf(TEXT("%s  %d / %d"), TEXT("GENERATOR RUNNING"), GS->GetPowerRunning(), GS->GetPowerRequired()),
			GS->HasPower() ? FString::Printf(TEXT("The %s gates are open."), *FString(LEMaps::Of(GS->GetWorld()).ExitBuilding).ToLower()) : FString(), Amber);
		LEPlayInterfaceSound(TEXT("Start"));
	}
	LastPower = GS->GetPowerRunning();
	int32 Breakers = 0;
	for (TActorIterator<ALERoofBreaker> It(World); It; ++It)
	{
		Breakers += It->IsOn() ? 1 : 0;
	}
	if (LastBreakers >= 0 && Breakers > LastBreakers && Phase == ELEMatchPhase::InProgress && !GS->HasPower())
	{
		Say(FString(TEXT("BREAKER ON")), FString(TEXT("Its generator can be started now.")), Amber);
		LEPlayInterfaceSound(TEXT("Start"));
	}
	LastBreakers = Breakers;
	const int32 Surge = GS->GetSurgePhase();
	if (LastSurge >= 0 && Surge != LastSurge)
	{
		if (GS->IsGasComing())
		{
			Say(FString(TEXT("GAS IS COMING")), FString(TEXT("Up a fire escape, onto a roof. The street will choke you.")), Red, 8.f);
			LEPlayInterfaceSound(TEXT("Alert"));
		}
		else if (GS->IsGasHere())
		{
			Say(FString(TEXT("GAS IN THE STREETS")), FString(TEXT("Stay on the roofs. They cannot follow you up.")), Red, 5.f);
			LEPlayInterfaceSound(TEXT("Alert"));
		}
		else if (Surge == 1)
		{
			Say(FString(TEXT("THEY ARE COMING")), FString::Printf(TEXT("Horde %d. Get off the street or keep moving."), GS->GetSurgeWave()), Red, 5.f);
			LEPlayInterfaceSound(TEXT("Alert"));
		}
		else if (Surge == 0)
		{
			Say(FString(TEXT("IT IS QUIET AGAIN")), ALEGameState::IsGasWave(GS->GetSurgeWave()) ? FString(TEXT("The air is clearing.")) : FString(TEXT("Not for long.")), Bone, 4.f);
		}
	}
	LastSurge = Surge;
	LastPhase = Phase;
	bPhaseKnown = true;

	// ---- Damage ----
	Hurt = FMath::Max(0.f, Hurt - DeltaTime * 1.6f);
	const float Health = Me && Me->GetVitals() ? Me->GetVitals()->GetHealth() : -1.f;
	if (LastHealth >= 0.f && Health >= 0.f && Health < LastHealth)
	{
		Hurt = FMath::Min(1.f, Hurt + 0.35f + (LastHealth - Health) / 40.f);
	}
	LastHealth = Health;

	// ---- Slow lookups (sweeps and searches) ----
	if (Now < NextLook)
	{
		return;
	}
	NextLook = Now + 0.08;
	Prompt.Reset();
	PromptKey = TEXT("E");
	bHookPoint = false;
	Companion.Reset();
	if (!Me)
	{
		return;
	}
	for (TActorIterator<ALECharacter> It(World); It; ++It)
	{
		if (It->GetCompanionLeader() == Me)
		{
			Companion = *It;
			break;
		}
	}
	if (Me->IsIncapacitated())
	{
		return;
	}
	if (const ALECharacter* Mate = Companion.Get(); Mate && Me->CanRevive(Mate))
	{
		if (Mate->GetReviveProgress() <= 0.f)
		{
			Prompt = TEXT("REVIVE TEAMMATE");
			PromptKey = TEXT("5");
		}
	}
	else if (const ALEButton* Button = Me->FindInteractTarget())
	{
		const ALEPowerStation* Station = Cast<ALEPowerStation>(Button);
		if (const ALERoofBreaker* Breaker = Cast<ALERoofBreaker>(Button))
		{
			Prompt = Breaker->IsOn() ? FString() : FString(TEXT("THROW BREAKER"));
		}
		else if (!Station)
		{
			Prompt = FString(TEXT("USE"));
		}
		else if (Station->IsLocked())
		{
			Prompt = FString(TEXT("NO POWER  -  ITS BREAKER IS ON THE ROOF"));
			PromptKey.Reset();
		}
		else if (Station->GetPowerState() == ELEPowerState::Off)
		{
			Prompt = FString(TEXT("START GENERATOR"));
		}
	}
	const ULECharacterMovementComponent* Move = Me->GetLEMovement();
	bHookPoint = Move && Move->GetGrappleCooldownRemaining() <= 0.f && !Move->IsGrappling() && Move->FindGrapplePoint(HookPoint);
}

int32 SLEHudView::OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
	ALEPlayerController* PC = Controller.Get();
	UWorld* World = PC ? PC->GetWorld() : nullptr;
	const ALEGameState* GS = World ? World->GetGameState<ALEGameState>() : nullptr;
	const ULEUserSettings* Settings = ULEUserSettings::Get();
	if (!GS || !Settings || GS->IsInLobby() || CVarHudShow.GetValueOnGameThread() == 0)
	{
		return Layer;
	}
	const float W = G.GetLocalSize().X, H = G.GetLocalSize().Y;
	const FFrame F{ FPainter(G, Out, Layer + 2), W, H, FPlatformTime::Seconds(), PC, GS, PC->GetPlayerState<ALEPlayerState>(), Cast<ALECharacter>(PC->GetPawn()), Settings };

	if (GS->GetMatchPhase() == ELEMatchPhase::Completed)
	{
		PaintResult(F);
		return Layer + 12;
	}
	if (bCovered)
	{
		return Layer;
	}
	if (Hurt > 0.01f || (F.Me && F.Me->IsDowned()))
	{
		// Red from the edges; it leaves the middle of the picture free.
		const FPainter Under(G, Out, Layer);
		const bool bDown = F.Me && F.Me->IsDowned();
		const FLinearColor C = A(Red, bDown ? 0.5f + 0.12f * FMath::Sin(static_cast<float>(F.Now) * 2.4f) : 0.55f * Hurt), None = A(Red, 0.f);
		Under.Gradient(0.f, 0.f, W * 0.26f, H, C, None, true);
		Under.Gradient(W * 0.74f, 0.f, W * 0.26f, H, None, C, true);
		Under.Gradient(0.f, H * 0.72f, W, H * 0.28f, None, C, false);
	}
	{
		// Quiet ground under the corners, so that the figures stay readable over leaves and lit walls.
		const FPainter Under(G, Out, Layer + 1);
		Under.Gradient(0.f, H - 230.f, W, 230.f, A(Ink, 0.f), A(Ink, 0.82f), false);
		Under.Gradient(0.f, 0.f, W, 170.f, A(Ink, 0.72f), A(Ink, 0.f), false);
	}
	PaintRecorder(F);
	if (!bScores)
	{
		PaintMarkers(F);
		PaintCentre(F);
	}
	PaintObjective(F);
	PaintSquad(F);
	PaintBody(F);
	PaintTools(F);
	PaintChat(F);
	PaintDebug(F);
	if (bScores)
	{
		PaintScores(F);
	}
	return Layer + 11;
}

// ------------------------------------------------------------------------------------------------ parts

namespace
{
	const float EdgeX = 64.f;
	const float EdgeY = 52.f;

	FString StateText(const ALEPlayerState* PS)
	{
		return PS->HasExtracted() ? FString(TEXT("OUT")) : PS->GetLifeState() == ELELifeState::Downed ? FString(TEXT("DOWN"))
			: PS->GetLifeState() == ELELifeState::Eliminated ? FString(TEXT("DEAD")) : FString(TEXT("OK"));
	}
	FLinearColor StateColor(const ALEPlayerState* PS)
	{
		return PS->HasExtracted() ? Lit : PS->GetLifeState() == ELELifeState::Alive ? Dim : Red;
	}
	FString Metres(float M)
	{
		return FString::Printf(TEXT("%.0f m"), M);
	}
}

void SLEHudView::PaintRecorder(const FFrame& F) const
{
	if (!F.Settings->bBodycamOverlay)
	{
		return;
	}
	const FDateTime Time = FDateTime::Now();
	const FSlateFontInfo M = Font(EFace::Mono, 12.5f, 20);
	const FLinearColor C = A(Bone, 0.9f);
	if (Time.GetMillisecond() < 600)
	{
		F.P.Dot(EdgeX + 7.f, EdgeY + 9.f, 6.f, Red);
	}
	F.P.Text(FString::Printf(TEXT("REC  %s"), *Clock(F.GS->GetMatchSeconds())), EdgeX + 22.f, EdgeY, M, C, 0.f, true);
	F.P.Text(FString::Printf(TEXT("%s  %02d:%02d:%02d"), *Time.ToString(TEXT("%Y-%m-%d")), Time.GetHour(), Time.GetMinute(), Time.GetSecond()), EdgeX, EdgeY + 22.f, M, C, 0.f, true);
	F.P.Text(FString::Printf(TEXT("%s"), F.Self ? *F.Self->GetPlayerName() : TEXT("-")), EdgeX, EdgeY + 44.f, M, C, 0.f, true);
}

void SLEHudView::PaintObjective(const FFrame& F) const
{
	const ELEMatchPhase Phase = F.GS->GetMatchPhase();
	const float Left = F.GS->GetPhaseTimeRemaining();
	FString Line, Side;
	FLinearColor C = Bone;
	switch (Phase)
	{
	case ELEMatchPhase::WaitingForPlayers: Line = FString(TEXT("WAITING FOR PLAYERS")); break;
	case ELEMatchPhase::Starting: return; // the big countdown says it
	case ELEMatchPhase::InProgress:
		if (!F.GS->HasPower())
		{
			// What can be done next: as long as every generator that is left is dead, a breaker.
			bool bReady = false;
			for (TActorIterator<ALEPowerStation> It(F.GS->GetWorld()); It && !bReady; ++It)
			{
				bReady = It->GetPowerState() != ELEPowerState::On && !It->IsLocked();
			}
			Line = bReady ? FString(TEXT("START THE GENERATOR")) : FString(TEXT("THROW A ROOF BREAKER"));
		}
		else
		{
			Line = FString::Printf(TEXT("REACH THE %s ROOF"), LEMaps::Of(F.GS->GetWorld()).ExitBuilding);
			Side = Left > 0.f ? FString(TEXT("OPENS IN ")) + Clock(Left) : FString();
		}
		break;
	case ELEMatchPhase::ExtractionAvailable:
		Line = FString(TEXT("WHOLE SQUAD TO THE ROOF"));
		C = Lit;
		break;
	case ELEMatchPhase::ExtractionInProgress:
	{
		const uint8 Caller = F.GS->GetExtractionZone() ? F.GS->GetExtractionZone()->GetCallingTeam() : ALEPlayerState::NoTeam;
		const bool bOurs = F.Self && F.Self->GetTeamId() == Caller;
		Line = bOurs ? FString(TEXT("HOLD THE ROOF")) : FString(TEXT("STOP THE EXTRACTION"));
		Side = FString(TEXT("LANDS IN ")) + Clock(Left);
		C = bOurs ? Lit : Red;
		break;
	}
	default: return;
	}
	const float X = F.W * 0.5f;
	float Y = EdgeY - 6.f;
	if (F.GS->GetSurgePhase() > 0)
	{
		const bool bHere = F.GS->GetSurgePhase() == 2;
		const float Pulse = 0.82f + 0.18f * FMath::Sin(static_cast<float>(FPlatformTime::Seconds()) * (bHere ? 5.f : 9.f));
		const FString Horde = F.GS->IsGasComing() ? FString(TEXT("GAS IN  ")) + Clock(F.GS->GetSurgeSeconds()) + TEXT("   GET ONTO A ROOF")
			: F.GS->IsGasHere() ? FString(TEXT("GAS IN THE STREETS   ")) + Clock(F.GS->GetSurgeSeconds())
			: bHere ? FString::Printf(TEXT("HORDE %d   %s"), F.GS->GetSurgeWave(), *Clock(F.GS->GetSurgeSeconds())) : FString(TEXT("HORDE INCOMING"));
		F.P.Text(Horde, X, Y + 64.f, Font(EFace::Bold, 22.f, 40), A(FLinearColor(1.f, 0.16f, 0.09f), Pulse), 0.5f, true);
	}
	F.P.Text(Line, X, Y, Font(EFace::Bold, 26.f, 20), C, 0.5f, true);
	Y += 44.f;
	const int32 Need = F.GS->GetPowerRequired();
	if (Phase == ELEMatchPhase::InProgress && !F.GS->HasPower() && Need > 0)
	{
		const float Cell = 40.f, Gap = 7.f, Start = X - (Need * Cell + (Need - 1) * Gap) * 0.5f;
		for (int32 I = 0; I < Need; ++I)
		{
			const bool bOn = I < F.GS->GetPowerRunning();
			F.P.Box(Start + I * (Cell + Gap) - 1.f, Y - 1.f, Cell + 2.f, 10.f, A(Ink, 0.7f));
			FPainter On = F.P;
			On.Layer++;
			On.Slab(Start + I * (Cell + Gap), Y, Cell, 8.f, bOn ? Amber : A(Bone, 0.42f));
		}
	}
	else if (!Side.IsEmpty())
	{
		F.P.Text(Side, X, Y - 2.f, Font(EFace::MonoBold, 13.f, 20), Bone, 0.5f, true);
	}
}

void SLEHudView::PaintSquad(const FFrame& F) const
{
	if (!F.Self || !F.Self->HasTeam())
	{
		return;
	}
	const FSlateFontInfo Name = Font(EFace::Semi, 16.f, 10), M = Font(EFace::Mono, 12.5f);
	struct FRow { FString Name, Note; FLinearColor NoteColor, Bar; };
	TArray<FRow> Rows;
	for (const FLETeammateInfo& Mate : F.PC->GetTeammates())
	{
		if (Mate.PlayerState)
		{
			Rows.Add({ Mate.Name, Mate.LifeState == ELELifeState::Alive && !Mate.bExtracted ? Metres(Mate.DistanceMeters) : StateText(Mate.PlayerState) + TEXT("  ") + Metres(Mate.DistanceMeters),
				Mate.LifeState == ELELifeState::Alive ? Bone : Red, Team(F.Self->GetTeamId()) });
		}
	}
	const ALECharacter* Mate = Companion.Get();
	if (Mate && F.Me)
	{
		static const TCHAR* Orders[] = { TEXT("FOLLOWING"), TEXT("MOVING"), TEXT("HOLDING"), TEXT("REGROUPING"), TEXT("DISTRACTING"), TEXT("COMING BACK"), TEXT("REVIVING") };
		const int32 I = FMath::Clamp(static_cast<int32>(Mate->GetCompanionOrderState()), 0, 6);
		const float D = FVector::Dist(Mate->GetActorLocation(), F.Me->GetActorLocation()) / 100.f;
		Rows.Add({ FString(TEXT("AI TEAMMATE")), (Mate->IsDowned() ? FString(TEXT("DOWN")) : FString(Orders[I])) + TEXT("  ") + Metres(D), Mate->IsDowned() ? Red : Bone, A(Bone, 0.7f) });
	}
	const float RowH = 27.f;
	float Y = F.H - EdgeY - 74.f - Rows.Num() * RowH - (Mate ? 26.f : 0.f);
	for (const FRow& R : Rows)
	{
		F.P.Box(EdgeX, Y + 3.f, 4.f, 18.f, R.Bar);
		const float NW = F.P.Text(R.Name, EdgeX + 14.f, Y, Name, Bone, 0.f, true);
		F.P.Text(R.Note, EdgeX + 14.f + NW + 14.f, Y + 5.f, M, A(R.NoteColor, 0.8f), 0.f, true);
		Y += RowH;
	}
	if (Mate)
	{
		F.P.Text(FString(TEXT("[1] MOVE  [2] HOLD  [3] REGROUP  [4] DISTRACT  [5] REVIVE")), EdgeX + 14.f, Y + 1.f, Font(EFace::Mono, 12.f), A(Bone, 0.8f), 0.f, true);
	}
}

void SLEHudView::PaintBody(const FFrame& F) const
{
	const ULEVitalsComponent* Vitals = F.Me ? F.Me->GetVitals() : nullptr;
	if (!Vitals)
	{
		return;
	}
	const float Health = FMath::Max(0.f, Vitals->GetHealth());
	const FLinearColor C = Health <= 35.f ? Red : Bone;
	const float Y = F.H - EdgeY - 40.f;
	const float NW = FMath::Max(78.f, F.P.Text(FString::FromInt(FMath::CeilToInt(Health)), EdgeX, Y - 14.f, Font(EFace::Heavy, 34.f), C, 0.f, true) + 16.f);
	const int32 Cells = 10;
	for (int32 I = 0; I < Cells; ++I)
	{
		const float Part = FMath::Clamp(Health / 10.f - I, 0.f, 1.f), X = EdgeX + NW + I * 25.f;
		F.P.Box(X, Y + 13.f, 22.f, 9.f, A(Ink, 0.55f));
		FPainter On = F.P;
		On.Layer++;
		On.Slab(X, Y + 13.f, 22.f * Part, 9.f, C);
	}
}

void SLEHudView::PaintTools(const FFrame& F) const
{
	if (!F.Me || F.Me->IsIncapacitated())
	{
		return;
	}
	const float R = F.W - EdgeX, B = F.H - EdgeY;
	auto Tool = [&](float X, const TCHAR* Key, const FString& Name, float Left, float Full)
	{
		const float S = 54.f, Y = B - S;
		const bool bReady = Left <= 0.f;
		F.P.Box(X, Y, S, S, A(Ink, 0.55f));
		FPainter On = F.P;
		On.Layer++;
		if (!bReady)
		{
			const float Fill = S * (1.f - FMath::Clamp(Left / FMath::Max(Full, 0.01f), 0.f, 1.f));
			On.Box(X, Y + S - Fill, S, Fill, A(Bone, 0.14f));
		}
		On.Frame(X, Y, S, S, bReady ? Bone : A(Bone, 0.25f), 1.5f);
		On.Layer++;
		const FSlateFontInfo Big = Font(EFace::Bold, 22.f);
		const FString Mark = bReady ? FString(Key) : FString::FromInt(FMath::CeilToInt(Left));
		On.Text(Mark, X + S * 0.5f, Y + (S - Measure(Mark, Big).Y) * 0.5f, Big, bReady ? Bone : A(Bone, 0.55f), 0.5f);
		F.P.Text(Name, X + S * 0.5f, Y - 22.f, Font(EFace::Mono, 11.5f), A(Bone, bReady ? 0.85f : 0.45f), 0.5f, true);
	};
	float X = R - 54.f;
	if (const ULEAbilityComponent* Abilities = F.Me->GetAbilities())
	{
		Tool(X, TEXT("V"), FString(TEXT("KICK")), Abilities->GetKickCooldownRemaining(), Abilities->KickCooldown);
		X -= 68.f;
	}
	if (const ULECharacterMovementComponent* Move = F.Me->GetLEMovement())
	{
		Tool(X, TEXT("Q"), FString(TEXT("HOOK")), Move->GetGrappleCooldownRemaining(), 6.f);
		X -= 34.f;
	}
	const ULEPistolComponent* Gun = F.Me->GetPistol();
	if (Gun && Gun->IsDrawn())
	{
		const bool bEmpty = Gun->GetAmmo() == 0;
		const FString Max = FString::Printf(TEXT("/%d"), Gun->MagazineSize);
		const float MW = F.P.Text(Max, X, B - 30.f, Font(EFace::Mono, 13.f), A(Bone, 0.85f), 1.f, true);
		F.P.Text(FString::FromInt(Gun->GetAmmo()), X - MW - 6.f, B - 60.f, Font(EFace::Heavy, 40.f), bEmpty ? Red : Bone, 1.f, true);
		if (Gun->IsReloading() || bEmpty)
		{
			F.P.Text(Gun->IsReloading() ? FString(TEXT("RELOADING")) : FString(TEXT("[R] RELOAD")), X, B - 84.f, Font(EFace::Mono, 12.5f), bEmpty && !Gun->IsReloading() ? Red : Bone, 1.f, true);
		}
	}
}

void SLEHudView::Marker(const FFrame& F, const FVector& Place, const FString& Name, const FLinearColor& Color, bool bEdge) const
{
	const APlayerCameraManager* Camera = F.PC->PlayerCameraManager;
	int32 VX = 0, VY = 0;
	F.PC->GetViewportSize(VX, VY);
	if (!Camera || VX <= 0 || VY <= 0)
	{
		return;
	}
	const FVector Local = Camera->GetCameraRotation().UnrotateVector(Place - Camera->GetCameraLocation());
	const float Distance = static_cast<float>(Local.Size()) / 100.f;
	const float Margin = 110.f;
	FVector2D Pixel;
	FVector2f S(0.f, 0.f);
	bool bInside = false;
	if (Local.X > 10.0 && UGameplayStatics::ProjectWorldToScreen(F.PC, Place, Pixel, true))
	{
		S = FVector2f(Pixel.X / VX * F.W, Pixel.Y / VY * F.H);
		bInside = S.X > Margin && S.X < F.W - Margin && S.Y > Margin && S.Y < F.H - Margin;
	}
	const FVector2f Mid(F.W * 0.5f, F.H * 0.5f);
	if (!bInside)
	{
		if (!bEdge)
		{
			return;
		}
		FVector2f Dir = Local.X > 10.0 && !S.IsZero() ? S - Mid : FVector2f(Local.Y, -Local.Z * 0.35f);
		if (Dir.IsNearlyZero())
		{
			Dir = FVector2f(0.f, 1.f);
		}
		const float K = FMath::Min((Mid.X - Margin) / FMath::Max(1e-4f, FMath::Abs(Dir.X)), (Mid.Y - Margin - 40.f) / FMath::Max(1e-4f, FMath::Abs(Dir.Y)));
		S = Mid + Dir * K;
	}
	FPainter P = F.P;
	// Out of the way when the player looks straight at it from far.
	P.Opacity = bInside ? 0.72f + 0.28f * FMath::Clamp((S - Mid).Size() / 320.f, 0.f, 1.f) : 0.9f;
	{
		FPainter Back = P;
		Back.Layer--;
		Back.Image(Texture(TEXT("Glow")), S.X - 74.f, S.Y - 42.f, 148.f, 120.f, A(Ink, 0.90f));
	}
	P.Diamond(S.X, S.Y, bInside ? 9.f : 7.f, Color);
	if (bInside && !Name.IsEmpty()) // at the edge several places may share a corner: the colour and the distance do
	{
		P.Text(Name, S.X, S.Y + 12.f, Font(EFace::Semi, 14.5f, 20), Color, 0.5f, true);
	}
	const double Higher = (Place.Z - Camera->GetCameraLocation().Z) / 100.0;
	P.Text(Higher > 3.5 && bInside ? FString::Printf(TEXT("%s   %.0f UP"), *Metres(Distance), Higher) : Metres(Distance), S.X, S.Y + (bInside && !Name.IsEmpty() ? 34.f : 12.f), Font(EFace::Mono, 11.5f), Bone, 0.5f, true);
}

void SLEHudView::PaintMarkers(const FFrame& F) const
{
	if (!F.Me)
	{
		return;
	}
	for (const FLETeammateInfo& Mate : F.PC->GetTeammates())
	{
		if (Mate.DistanceMeters > 4.f && !Mate.bExtracted)
		{
			Marker(F, Mate.Location + FVector(0.0, 0.0, 115.0), Mate.Name, Mate.LifeState == ELELifeState::Alive ? Team(F.Self ? F.Self->GetTeamId() : 0) : Red, true);
		}
	}
	if (const ALECharacter* Mate = Companion.Get(); Mate && FVector::Dist(Mate->GetActorLocation(), F.Me->GetActorLocation()) > 900.0)
	{
		Marker(F, Mate->GetActorLocation() + FVector(0.0, 0.0, 115.0), FString(), A(Bone, 0.8f), false);
	}
	const FVector Mine = F.Me->GetActorLocation(), Feet = Mine - FVector(0.0, 0.0, F.Me->GetSimpleCollisionHalfHeight());
	const ALEWayUp* Way = nullptr;
	if ((F.GS->IsGasComing() || F.GS->IsGasHere()) && Feet.Z < ALEGameState::GasTop)
	{
		Way = ALEWayUp::Nearest(F.PC->GetWorld(), Mine);
	}
	if (!F.GS->HasPower())
	{
		double Nearest = 4500.0, Closest = TNumericLimits<double>::Max();
		const ALERoofBreaker* Next = nullptr; // only the nearest one is named, the others are a dot and a distance
		for (TActorIterator<ALERoofBreaker> It(F.PC->GetWorld()); It; ++It)
		{
			const double D = FVector::DistSquared2D(It->GetActorLocation(), Mine);
			if (!It->IsOn() && D < Closest)
			{
				Closest = D;
				Next = *It;
			}
		}
		for (TActorIterator<ALEPowerStation> It(F.PC->GetWorld()); It; ++It)
		{
			if (It->IsLocked())
			{
				// Its breaker first; from close below, the fire escape that leads there.
				const FVector There = It->Breaker->GetActorLocation();
				const double Flat = FVector::Dist2D(There, Mine);
				if (FVector::Dist(There, Mine) > 350.0)
				{
					Marker(F, There + FVector(0.0, 0.0, 110.0), It->Breaker == Next ? FString(TEXT("ROOF BREAKER")) : FString(), Amber, true);
				}
				if (Flat < Nearest && There.Z - Mine.Z > 400.0 && !(F.GS->IsGasComing() || F.GS->IsGasHere()))
				{
					Nearest = Flat;
					Way = It->Breaker->Way;
				}
				continue;
			}
			if (It->GetPowerState() != ELEPowerState::On && FVector::Dist(It->GetActorLocation(), F.Me->GetActorLocation()) > 350.0)
			{
				Marker(F, It->GetActorLocation() + FVector(0.0, 0.0, 150.0), It->GetPowerState() == ELEPowerState::Starting ? FString(TEXT("STARTING")) : FString(TEXT("GENERATOR")), Amber, true);
			}
		}
	}
	else if (const ALEExtractionZone* Zone = F.GS->GetExtractionZone())
	{
		Marker(F, Zone->GetActorLocation() + FVector(0.0, 0.0, 250.0), FString(TEXT("EXTRACTION")), Lit, true);
	}
	if (Way && (FVector::Dist2D(Way->GetActorLocation(), Mine) > 420.0 || Mine.Z < 160.0))
	{
		Marker(F, Way->GetActorLocation() + FVector(0.0, 0.0, 40.0), FString(TEXT("WAY UP")), FLinearColor(0.42f, 0.95f, 0.36f), true);
	}
}

void SLEHudView::PaintCentre(const FFrame& F) const
{
	const float X = F.W * 0.5f, Y = F.H * 0.5f;
	const ULEPistolComponent* Gun = F.Me ? F.Me->GetPistol() : nullptr;
	// Dot for interaction and orders. With the gun in hand there is none: the barrel shows where the shot goes.
	if (F.Me && !(Gun && Gun->IsDrawn()))
	{
		F.P.Box(X - 2.f, Y - 2.f, 4.f, 4.f, A(Ink, 0.5f));
		FPainter On = F.P;
		On.Layer++;
		On.Box(X - 1.5f, Y - 1.5f, 3.f, 3.f, A(Bone, 0.8f));
	}
	if (bHookPoint)
	{
		FVector2D Pixel;
		int32 VX = 0, VY = 0;
		F.PC->GetViewportSize(VX, VY);
		if (VX > 0 && VY > 0 && UGameplayStatics::ProjectWorldToScreen(F.PC, HookPoint, Pixel, true))
		{
			F.P.Ring(Pixel.X / VX * F.W, Pixel.Y / VY * F.H, 9.f, A(Bone, 0.85f), 2.f); // the hook would hold here
		}
	}
	if (!Prompt.IsEmpty())
	{
		const FSlateFontInfo Big = Font(EFace::Bold, 19.f, 30);
		const bool bKey = !PromptKey.IsEmpty(); // without: nothing to press, only something to know
		const float TW = Measure(Prompt, Big).X, Lead = bKey ? 50.f : 0.f, X0 = X - (Lead + TW) * 0.5f, Y0 = Y + 92.f;
		if (bKey)
		{
			F.P.Slab(X0, Y0, 38.f, 38.f, Bone);
			FPainter On = F.P;
			On.Layer++;
			On.Text(PromptKey, X0 + 19.f, Y0 + (38.f - Measure(PromptKey, Big).Y) * 0.5f, Big, Ink, 0.5f);
		}
		F.P.Text(Prompt, X0 + Lead, Y0 + (38.f - Measure(Prompt, Big).Y) * 0.5f, Big, bKey ? Bone : Amber, 0.f, true);
	}
	if (F.GS->GetMatchPhase() == ELEMatchPhase::Starting)
	{
		const float Left = F.GS->GetPhaseTimeRemaining();
		F.P.Text(FString::FromInt(FMath::CeilToInt(Left)), X, F.H * 0.17f, Font(EFace::Heavy, 88.f), Bone, 0.5f, true);
		F.P.Text(FString(TEXT("MATCH STARTS IN")), X, F.H * 0.17f - 14.f, Font(EFace::MonoBold, 13.f, 60), Bone, 0.5f, true);
	}
	if (F.Me && F.Me->IsDowned())
	{
		F.P.Text(FString(TEXT("YOU ARE DOWN")), X, F.H * 0.60f, Font(EFace::Heavy, 46.f, 20), Red, 0.5f, true);
		const ALECharacter* Mate = Companion.Get();
		const bool bMateUp = Mate && !Mate->IsDowned();
		if (F.Me->GetReviveProgress() <= 0.f)
		{
			F.P.Text(FString(!bMateUp ? TEXT("You can only crawl. Zombies lose interest.") : Mate->GetCompanionOrderState() == ELECompanionOrder::Revive
				? TEXT("Your teammate is on the way.") : TEXT("Press 5: your teammate gets you back up.")), X, F.H * 0.60f + 74.f, Font(EFace::Semi, 17.f), Bone, 0.5f, true);
		}
	}
	// Somebody is being helped up: the player, or their teammate by the player.
	{
		const ALECharacter* Mate = Companion.Get();
		const bool bMe = F.Me && F.Me->GetReviveProgress() > 0.f;
		const float Part = bMe ? F.Me->GetReviveProgress() : F.Me && Mate && F.Me->CanRevive(Mate) ? Mate->GetReviveProgress() : 0.f;
		if (Part > 0.f)
		{
			const float BW = 320.f, BY = F.H * 0.60f + 78.f;
			F.P.Text(FString(bMe ? TEXT("GETTING YOU UP") : TEXT("REVIVING  -  STAY CLOSE")), X, BY, Font(EFace::MonoBold, 13.f, 60), Bone, 0.5f, true);
			F.P.Box(X - BW * 0.5f, BY + 26.f, BW, 6.f, A(Ink, 0.7f));
			FPainter On = F.P;
			On.Layer++;
			On.Box(X - BW * 0.5f, BY + 26.f, BW * Part, 6.f, Lit);
		}
	}

	const float Age = static_cast<float>(F.Now - ToastStart);
	if (Age < ToastTime && F.GS->GetMatchPhase() != ELEMatchPhase::Starting)
	{
		FPainter P = F.P;
		P.Opacity = FMath::Min(FMath::Clamp(Age / 0.18f, 0.f, 1.f), FMath::Clamp((ToastTime - Age) / 0.5f, 0.f, 1.f));
		const FSlateFontInfo Big = Font(EFace::Heavy, 44.f, 0);
		const float TW = Measure(ToastText, Big).X, Y0 = F.H * 0.215f;
			{
			FPainter Back = P;
			Back.Layer--;
			Back.Image(Texture(TEXT("Glow")), X - TW * 0.95f - 60.f, Y0 - 110.f, TW * 1.9f + 120.f, 330.f, A(Ink, 0.95f));
		}
		P.Text(ToastText, X, Y0, Big, ToastColor, 0.5f, true);
		const float Line = (TW + 40.f) * FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp(Age / 0.35f, 0.f, 1.f), 3.f);
		P.Slab(X - Line * 0.5f, Y0 + 72.f, Line, 3.f, ToastColor);
		P.Text(ToastUnder, X, Y0 + 82.f, Font(EFace::Semi, 18.f), Bone, 0.5f, true);
	}
}

void SLEHudView::PaintChat(const FFrame& F) const
{
	const TArray<FLEChatLine>& Chat = F.PC->GetChat();
	const FSlateFontInfo Name = Font(EFace::Semi, 16.f), Text = Font(EFace::Semi, 16.f);
	float Y = F.H * 0.60f;
	for (int32 I = Chat.Num() - 1, Shown = 0; I >= 0 && Shown < 6; --I, ++Shown)
	{
		const float Age = static_cast<float>(F.Now - Chat[I].Time);
		const float Alpha = bChatting ? 1.f : FMath::Clamp(9.f - Age, 0.f, 1.f);
		if (Alpha <= 0.f)
		{
			break;
		}
		Y -= 25.f;
		FPainter P = F.P;
		P.Opacity = Alpha;
		const float NW = P.Text(Chat[I].Sender + TEXT(":"), EdgeX, Y, Name, F.Self ? Team(F.Self->GetTeamId()) : Bone, 0.f, true);
		P.Text(Chat[I].Text, EdgeX + NW + 8.f, Y, Text, Bone, 0.f, true);
	}
}

void SLEHudView::PaintDebug(const FFrame& F) const
{
	const ULECharacterMovementComponent* Move = F.Me ? F.Me->GetLEMovement() : nullptr;
	if (CVarHudDebug.GetValueOnGameThread() == 0 || !Move)
	{
		return;
	}
	const FString State = Move->IsTraversing() ? UEnum::GetDisplayValueAsText(Move->GetActiveTraversalType()).ToString() : Move->IsSliding() ? TEXT("Slide") : Move->IsFalling() ? TEXT("Air")
		: Move->IsCrouching() ? TEXT("Crouch") : Move->IsSprinting() ? TEXT("Sprint") : TEXT("Walk");
	F.P.Text(FString::Printf(TEXT("%s%s  %.0f cm/s  %s %s"), *State, Move->IsRecoveringFromLanding() ? TEXT(" (hard landing)") : TEXT(""), F.Me->GetVelocity().Size2D(), F.Me->GetGASPMovementModeName(), F.Me->GetGaitName()),
		F.W - EdgeX, EdgeY, Font(EFace::Mono, 12.5f), Bone, 1.f, true);
}

void SLEHudView::PaintScores(const FFrame& F) const
{
	const float PW = FMath::Min(1120.f, F.W - 160.f), X = (F.W - PW) * 0.5f;
	const int32 Teams = F.GS->GetNumTeams();
	int32 Rows = 0;
	for (int32 I = 0; I < Teams; ++I)
	{
		Rows += FMath::Max(1, F.GS->GetTeamMembers(I).Num());
	}
	const float RowH = 38.f, PH = 104.f + Rows * RowH + Teams * 10.f + 20.f, Y0 = FMath::Max(120.f, (F.H - PH) * 0.42f);
	FPainter P = F.P;
	P.Layer += 3;
	P.Sheet(X, Y0, PW, PH);
	P.Layer += 2;
	const FString Name = F.GS->GetMatchName().IsEmpty() ? FString(LEMaps::Of(F.GS->GetWorld()).Title) : F.GS->GetMatchName();
	P.Text(Name.ToUpper(), X + 28.f, Y0 + 14.f, Font(EFace::Bold, 24.f, 20), Bone);
	P.Text(Clock(F.GS->GetMatchSeconds()), X + PW - 28.f, Y0 + 24.f, Font(EFace::MonoBold, 15.f), Bone, 1.f);
	const FSlateFontInfo Head = Font(EFace::Mono, 10.f, 40);
	const float C1 = X + 200.f, C2 = X + PW - 260.f, C3 = X + PW - 28.f;
	P.Text(FString(TEXT("SQUAD")), X + 28.f, Y0 + 70.f, Head, Dim);
	P.Text(FString(TEXT("NAME")), C1, Y0 + 70.f, Head, Dim);
	P.Text(FString(TEXT("STATE")), C2, Y0 + 70.f, Head, Dim);
	P.Text(TEXT("PING"), C3, Y0 + 70.f, Head, Dim, 1.f);
	float Y = Y0 + 96.f;
	const FSlateFontInfo Bold = Font(EFace::Bold, 17.f, 20), Semi = Font(EFace::Semi, 17.f), M = Font(EFace::Mono, 12.f);
	for (int32 I = 0; I < Teams; ++I)
	{
		const TArray<ALEPlayerState*> Members = F.GS->GetTeamMembers(I);
		const int32 N = FMath::Max(1, Members.Num());
		P.Box(X + 14.f, Y, 5.f, N * RowH, Team(I));
		P.Text(TeamName(I), X + 28.f, Y + 5.f, Bold, Members.Num() ? Team(I) : Dim);
		if (Members.Num() == 0)
		{
			P.Text(TEXT("-"), C1, Y + 5.f, Semi, Dim);
		}
		for (int32 J = 0; J < Members.Num(); ++J)
		{
			const ALEPlayerState* PS = Members[J];
			const float RY = Y + J * RowH;
			if (PS == F.Self)
			{
				P.Box(C1 - 12.f, RY + 1.f, PW - (C1 - X) + 12.f - 14.f, RowH - 2.f, A(Bone, 0.10f));
			}
			P.Text(PS->GetPlayerName(), C1, RY + 5.f, Semi, Bone);
			P.Text(StateText(PS), C2, RY + 10.f, M, StateColor(PS));
			P.Text(PS->IsHost() ? FString(TEXT("HOST")) : FString::Printf(TEXT("%.0f"), PS->GetPingInMilliseconds()), C3, RY + 10.f, M, Dim, 1.f);
		}
		Y += N * RowH + 10.f;
	}
}

void SLEHudView::PaintResult(const FFrame& F) const
{
	const uint8 Winner = F.GS->GetWinningTeam();
	const bool bWon = F.Self && F.Self->GetTeamId() == Winner;
	FPainter P = F.P;
	P.Box(0.f, 0.f, F.W, F.H, A(Ink, 0.72f));
	P.Layer++;
	P.Image(Texture(TEXT("Grime")), 0.f, 0.f, F.W, F.H, FLinearColor(0.006f, 0.005f, 0.004f, 0.9f));
	P.Static(F.W, F.H, bWon ? 0.04f : 0.30f);
	P.Layer++;
	const float X = F.W * 0.5f;
	const FString Big = bWon ? FString(TEXT("YOU GOT OUT")) : FString(TEXT("LEFT BEHIND"));
	const FSlateFontInfo Huge = Font(EFace::Heavy, 96.f, 0);
	const FVector2f Size = Measure(Big, Huge);
	const float Y = F.H * 0.30f;
	const float Light = bWon ? SignLight() : 1.f;
	const FLinearColor Sign = bWon ? FLinearColor(Exit.R * Light, Exit.G * Light, Exit.B * Light) : Red;
	P.Halo(X - Size.X * 0.5f - 40.f, Y + Size.Y * 0.06f, Size.X + 80.f, Size.Y * 0.88f, A(Sign, 0.45f));
	P.Slab(X - Size.X * 0.5f - 40.f, Y + Size.Y * 0.06f, Size.X + 80.f, Size.Y * 0.88f, Sign);
	P.Layer++;
	P.Text(Big, X, Y, Huge, Ink, 0.5f);
	const float Below = Y + Size.Y + 26.f;
	P.Text(FString::Printf(TEXT("%s %s"), *TeamName(Winner), TEXT("SQUAD REACHED THE HELICOPTER")), X, Below, Font(EFace::Bold, 24.f, 20), Team(Winner), 0.5f);
	FString Names;
	for (const ALEPlayerState* PS : F.GS->GetTeamMembers(Winner))
	{
		Names += (Names.IsEmpty() ? TEXT("") : TEXT("   ")) + PS->GetPlayerName();
	}
	P.Text(Names, X, Below + 42.f, Font(EFace::Semi, 20.f), Bone, 0.5f);
	P.Text(FString(TEXT("MATCH TIME ")) + Clock(F.GS->GetMatchSeconds()), X, Below + 92.f, Font(EFace::Mono, 13.f), Bone, 0.5f);
	const float Left = F.GS->GetPhaseTimeRemaining();
	if (Left >= 0.f)
	{
		P.Text(FString(TEXT("NEXT MATCH IN ")) + Clock(Left) + FString(TEXT("      ESC  MENU")), X, F.H - 130.f, Font(EFace::MonoBold, 15.f), Lit, 0.5f);
	}
}
