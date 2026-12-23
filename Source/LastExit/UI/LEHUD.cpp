#include "UI/LEHUD.h"
#include "EngineUtils.h"

#include "Core/LEGameState.h"
#include "Core/LEPlayerController.h"
#include "Core/LEPlayerState.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Match/LEExtractionZone.h"
#include "World/LEPowerStation.h"
#include "Movement/LECharacterMovementComponent.h"
#include "Player/LEAbilityComponent.h"
#include "Player/LECharacter.h"
#include "Player/LEVitalsComponent.h"
#include "Weapon/LEPistolComponent.h"

ALEHUD::ALEHUD()
{
	TeamColors = {
		FLinearColor(0.95f, 0.30f, 0.25f), // Team 1 red
		FLinearColor(0.25f, 0.60f, 1.00f), // Team 2 blue
		FLinearColor(0.35f, 0.90f, 0.35f), // Team 3 green
		FLinearColor(1.00f, 0.80f, 0.20f)  // Team 4 yellow
	};
}

FLinearColor ALEHUD::GetTeamColor(uint8 TeamId) const
{
	return TeamColors.IsValidIndex(TeamId) ? TeamColors[TeamId] : FLinearColor::White;
}

static FString PhaseToText(ELEMatchPhase Phase)
{
	switch (Phase)
	{
	case ELEMatchPhase::WaitingForPlayers:    return TEXT("WAITING FOR PLAYERS");
	case ELEMatchPhase::Starting:             return TEXT("MATCH STARTING");
	case ELEMatchPhase::InProgress:           return TEXT("REACH THE CITY CENTRE - EXTRACTION OPENS IN");
	case ELEMatchPhase::ExtractionAvailable:  return TEXT("EXTRACTION AVAILABLE - GET YOUR TEAM TO THE HELIPAD");
	case ELEMatchPhase::ExtractionInProgress: return TEXT("HELICOPTER INBOUND");
	case ELEMatchPhase::Completed:            return TEXT("MATCH OVER");
	default:                                  return FString();
	}
}

void ALEHUD::DrawWorldMarker(const FVector& WorldLocation, const FString& Label, const FLinearColor& Colour)
{
	FVector2D Screen;
	if (!PlayerOwner || !PlayerOwner->ProjectWorldLocationToScreen(WorldLocation, Screen, true))
	{
		return;
	}
	float W = 0.f, H = 0.f;
	GetTextSize(Label, W, H, GEngine->GetSmallFont());
	DrawText(Label, Colour, Screen.X - W * 0.5f, Screen.Y - H, GEngine->GetSmallFont());
}

void ALEHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas || !PlayerOwner)
	{
		return;
	}

	UFont* Font = GEngine->GetMediumFont();
	UFont* Small = GEngine->GetSmallFont();
	const float W = Canvas->ClipX;
	const float H = Canvas->ClipY;

	// Dot for interaction and orders. With the gun in hand there is none: the barrel shows where the shot goes.
	const ALECharacter* Armed = Cast<ALECharacter>(PlayerOwner->GetPawn());
	if (!Armed || !Armed->GetPistol() || !Armed->GetPistol()->IsDrawn())
	{
		DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.6f), W * 0.5f - 1.5f, H * 0.5f - 1.5f, 3.f, 3.f);
	}

	const ALEGameState* GS = GetWorld()->GetGameState<ALEGameState>();
	const ALEPlayerState* Self = PlayerOwner->GetPlayerState<ALEPlayerState>();

	// ---- Match phase banner ----
	if (GS)
	{
		FString Banner = PhaseToText(GS->GetMatchPhase());
		const bool bNeedsPower = GS->GetMatchPhase() == ELEMatchPhase::InProgress && !GS->HasPower();
		if (GS->GetMatchPhase() == ELEMatchPhase::InProgress && GS->GetPowerRequired() > 0)
		{
			Banner = bNeedsPower ? FString::Printf(TEXT("START THE GENERATORS  %d / %d"), GS->GetPowerRunning(), GS->GetPowerRequired())
				: TEXT("THE HOSPITAL GATES ARE OPEN - CLIMB TO THE ROOF");
		}
		const float Remaining = bNeedsPower ? -1.f : GS->GetPhaseTimeRemaining();
		if (Remaining >= 0.f && GS->GetMatchPhase() != ELEMatchPhase::Completed)
		{
			Banner += FString::Printf(TEXT("  %d:%02d"), FMath::FloorToInt(Remaining / 60.f), FMath::FloorToInt(Remaining) % 60);
		}
		if (GS->GetMatchPhase() == ELEMatchPhase::Completed && GS->GetWinningTeam() != 255)
		{
			const bool bWon = Self && Self->GetTeamId() == GS->GetWinningTeam();
			Banner = FString::Printf(TEXT("TEAM %d EXTRACTED - %s"), GS->GetWinningTeam() + 1, bWon ? TEXT("YOU SURVIVED") : TEXT("YOU WERE LEFT BEHIND"));
		}
		float TW = 0.f, TH = 0.f;
		GetTextSize(Banner, TW, TH, Font);
		DrawText(Banner, FLinearColor::White, (W - TW) * 0.5f, 24.f, Font);
	}

	// ---- Team panel ----
	float Y = 24.f;
	if (Self && Self->HasTeam())
	{
		DrawText(FString::Printf(TEXT("TEAM %d"), Self->GetTeamId() + 1), GetTeamColor(Self->GetTeamId()), 24.f, Y, Font);
		Y += 26.f;

		if (const ALEPlayerController* PC = Cast<ALEPlayerController>(PlayerOwner))
		{
			for (const FLETeammateInfo& Mate : PC->GetTeammates())
			{
				const TCHAR* Status = Mate.bExtracted ? TEXT("EXTRACTED")
					: Mate.LifeState == ELELifeState::Downed ? TEXT("DOWNED")
					: Mate.LifeState == ELELifeState::Eliminated ? TEXT("DEAD") : TEXT("OK");
				DrawText(FString::Printf(TEXT("%s  %.0fm  %s"), *Mate.Name, Mate.DistanceMeters, Status), FLinearColor::White, 24.f, Y, Small);
				Y += 18.f;

				DrawWorldMarker(Mate.Location + FVector(0.f, 0.f, 110.f),
					FString::Printf(TEXT("v %s %.0fm"), *Mate.Name, Mate.DistanceMeters), GetTeamColor(Self->GetTeamId()));
			}

			Y += 8.f;
			for (const FString& Line : PC->GetRecentTeamMessages())
			{
				DrawText(Line, FLinearColor(0.8f, 0.9f, 1.f), 24.f, Y, Small);
				Y += 18.f;
			}
		}
	}

	// ---- AI teammate ----
	if (const ALECharacter* MyPawn = Cast<ALECharacter>(PlayerOwner->GetPawn()))
	{
		for (TActorIterator<ALECharacter> It(GetWorld()); It; ++It)
		{
			if (It->GetCompanionLeader() != MyPawn)
			{
				continue;
			}
			static const TCHAR* OrderNames[] = { TEXT("FOLLOWING"), TEXT("MOVING THERE"), TEXT("HOLDING"), TEXT("REGROUPING"), TEXT("DISTRACTING"), TEXT("COMING BACK") };
			const int32 OrderIndex = FMath::Clamp(static_cast<int32>(It->GetCompanionOrderState()), 0, 5);
			const float Meters = FVector::Dist(It->GetActorLocation(), MyPawn->GetActorLocation()) / 100.f;
			const TCHAR* State = It->IsDowned() ? TEXT("DOWNED") : OrderNames[OrderIndex];
			Y += 6.f;
			DrawText(FString::Printf(TEXT("TEAMMATE  %s  %.0fm"), State, Meters), FLinearColor(0.6f, 1.f, 0.7f), 24.f, Y, Small);
			Y += 18.f;
			DrawText(TEXT("1 move here   2 hold   3 regroup   4 distract"), FLinearColor(1.f, 1.f, 1.f, 0.55f), 24.f, Y, Small);
			Y += 18.f;
			if (Meters > 6.f)
			{
				DrawWorldMarker(It->GetActorLocation() + FVector(0.f, 0.f, 110.f), FString::Printf(TEXT("v AI %.0fm"), Meters), FLinearColor(0.6f, 1.f, 0.7f));
			}
			break;
		}
	}

	// ---- Generators ----
	if (GS && !GS->HasPower())
	{
		for (TActorIterator<ALEPowerStation> It(GetWorld()); It; ++It)
		{
			if (It->GetPowerState() == ELEPowerState::On || !PlayerOwner->GetPawn())
			{
				continue;
			}
			const bool bStarting = It->GetPowerState() == ELEPowerState::Starting;
			const float Meters = FVector::Dist(PlayerOwner->GetPawn()->GetActorLocation(), It->GetActorLocation()) / 100.f;
			DrawWorldMarker(It->GetActorLocation() + FVector(0.f, 0.f, 150.f), Meters < 4.f && !bStarting ? FString(TEXT("[ E  START ]"))
				: FString::Printf(TEXT("[ GENERATOR %.0fm%s ]"), Meters, bStarting ? TEXT(" - STARTING") : TEXT("")), FLinearColor(1.f, 0.75f, 0.25f));
		}
	}

	// ---- Extraction marker ----
	if (GS && GS->GetExtractionZone())
	{
		const ELEMatchPhase Phase = GS->GetMatchPhase();
		if (Phase == ELEMatchPhase::ExtractionAvailable || Phase == ELEMatchPhase::ExtractionInProgress)
		{
			const FVector ZoneLoc = GS->GetExtractionZone()->GetActorLocation();
			const FVector From = PlayerOwner->GetPawn() ? PlayerOwner->GetPawn()->GetActorLocation() : ZoneLoc;
			DrawWorldMarker(ZoneLoc + FVector(0.f, 0.f, 600.f),
				FString::Printf(TEXT("[ EXTRACTION %.0fm ]"), FVector::Dist(From, ZoneLoc) / 100.f), FLinearColor(0.3f, 1.f, 0.4f));
		}
	}

	// ---- Abilities ----
	if (const ALECharacter* Me = Cast<ALECharacter>(PlayerOwner->GetPawn()); Me && Me->GetAbilities() && Me->GetLEMovement() && !Me->IsIncapacitated())
	{
		const float Hook = Me->GetLEMovement()->GetGrappleCooldownRemaining(), Kick = Me->GetAbilities()->GetKickCooldownRemaining();
		auto Line = [&](const TCHAR* Label, float Left, float Row)
		{
			const FString Text = Left > 0.f ? FString::Printf(TEXT("%s  %.0f"), Label, FMath::CeilToFloat(Left)) : FString(Label);
			float TW = 0.f, TH = 0.f;
			GetTextSize(Text, TW, TH, Small);
			DrawText(Text, FLinearColor(1.f, 1.f, 1.f, Left > 0.f ? 0.35f : 0.8f), W - TW - 24.f, H - Row, Small);
		};
		Line(TEXT("Q  HOOK"), Hook, 62.f);
		Line(TEXT("V  KICK"), Kick, 40.f);
		FVector Point;
		if (Hook <= 0.f && !Me->GetLEMovement()->IsGrappling() && Me->GetLEMovement()->FindGrapplePoint(Point))
		{
			DrawWorldMarker(Point, TEXT("o"), FLinearColor(1.f, 1.f, 1.f, 0.75f)); // the hook would hold here
		}
	}

	// ---- Movement readout (prototype tuning aid) ----
	if (bShowMovementDebug)
	{
		if (const ALECharacter* Character = Cast<ALECharacter>(PlayerOwner->GetPawn()))
		{
			if (const ULECharacterMovementComponent* Move = Character->GetLEMovement())
			{
				FString State = Move->IsTraversing() ? UEnum::GetDisplayValueAsText(Move->GetActiveTraversalType()).ToString()
					: Move->IsSliding() ? TEXT("Slide")
					: Move->IsFalling() ? TEXT("Air")
					: Move->IsCrouching() ? TEXT("Crouch")
					: Move->IsSprinting() ? TEXT("Sprint") : TEXT("Walk");
				if (Move->IsRecoveringFromLanding())
				{
					State += TEXT(" (hard landing)");
				}
				DrawText(FString::Printf(TEXT("%s  %.0f cm/s"), *State, Character->GetVelocity().Size2D()),
					FLinearColor(1.f, 1.f, 1.f, 0.7f), 24.f, H - 40.f, Small);

				if (const ULEVitalsComponent* Vitals = Character->GetVitals())
				{
					DrawText(FString::Printf(TEXT("HP %.0f  STA %.0f  %s %s  AMMO %d"), Vitals->GetHealth(), Vitals->GetStamina(),
						Character->GetGASPMovementModeName(), Character->GetGaitName(), Character->GetPistol() ? Character->GetPistol()->GetAmmo() : 0),
						FLinearColor(0.8f, 0.95f, 1.f, 0.7f), 24.f, H - 62.f, Small);
				}
			}
		}
	}
}
