#include "Core/LEPlayerController.h"
#include "World/LEMechanism.h"

#include "Core/LEGameMode.h"
#include "Core/LEGameState.h"
#include "Core/LEPlayerState.h"
#include "Core/LESessionSubsystem.h"
#include "Core/LEUserSettings.h"
#include "Components/InputComponent.h"
#include "Engine/GameInstance.h"
#include "UI/LEHUD.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Player/LECharacter.h"

ALEPlayerController::ALEPlayerController()
{
}

void ALEPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (IsLocalController())
	{
		SetInputMode(FInputModeGameOnly());
		bShowMouseCursor = false;
		if (const ULEUserSettings* Settings = ULEUserSettings::Get())
		{
			Settings->ApplyVolume(GetWorld());
		}
	}
}

void ALEPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	// Interface keys. In the editor Esc ends the session, so P opens the menu there too.
	for (const FKey& Key : { EKeys::Escape, EKeys::P, EKeys::Gamepad_Special_Right })
	{
		InputComponent->BindKey(Key, IE_Pressed, this, &ALEPlayerController::OnMenuKey);
	}
	InputComponent->BindKey(EKeys::Enter, IE_Pressed, this, &ALEPlayerController::OnChatKey);
	for (const FKey& Key : { EKeys::Tab, EKeys::Gamepad_Special_Left })
	{
		InputComponent->BindKey(Key, IE_Pressed, this, &ALEPlayerController::OnScoreDown);
		InputComponent->BindKey(Key, IE_Released, this, &ALEPlayerController::OnScoreUp);
	}
}

ALEHUD* ALEPlayerController::GetLEHUD() const
{
	return Cast<ALEHUD>(GetHUD());
}

void ALEPlayerController::OnMenuKey()
{
	if (ALEHUD* H = GetLEHUD())
	{
		H->OpenPauseMenu();
	}
}

void ALEPlayerController::OnChatKey()
{
	if (ALEHUD* H = GetLEHUD())
	{
		H->OpenChat();
	}
}

void ALEPlayerController::OnScoreDown()
{
	if (ALEHUD* H = GetLEHUD())
	{
		H->ShowScores(true);
	}
}

void ALEPlayerController::OnScoreUp()
{
	if (ALEHUD* H = GetLEHUD())
	{
		H->ShowScores(false);
	}
}

void ALEPlayerController::AcknowledgePossession(APawn* P)
{
	Super::AcknowledgePossession(P);
	if (const ULEUserSettings* Settings = ULEUserSettings::Get())
	{
		Settings->ApplyTo(Cast<ALECharacter>(P));
	}
}

void ALEPlayerController::Server_JoinTeam_Implementation(uint8 TeamId)
{
	if (ALEGameMode* GM = GetWorld()->GetAuthGameMode<ALEGameMode>())
	{
		GM->JoinTeam(GetPlayerState<ALEPlayerState>(), TeamId);
	}
}

void ALEPlayerController::Server_SetReady_Implementation(bool bReady)
{
	if (ALEPlayerState* PS = GetPlayerState<ALEPlayerState>())
	{
		PS->SetReady(bReady);
	}
}

void ALEPlayerController::Server_ToggleStart_Implementation()
{
	if (ALEGameMode* GM = GetWorld()->GetAuthGameMode<ALEGameMode>())
	{
		GM->ToggleStart(this);
	}
}

void ALEPlayerController::Server_Kick_Implementation(APlayerState* Target)
{
	if (ALEGameMode* GM = GetWorld()->GetAuthGameMode<ALEGameMode>())
	{
		GM->Kick(this, Target);
	}
}

void ALEPlayerController::ClientWasKicked_Implementation(const FText& KickReason)
{
	if (ULESessionSubsystem* Sessions = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULESessionSubsystem>() : nullptr)
	{
		Sessions->SetProblem(TEXT("KICKED"));
	}
}

TArray<FLETeammateInfo> ALEPlayerController::GetTeammates() const
{
	TArray<FLETeammateInfo> Result;
	const ALEPlayerState* Self = GetPlayerState<ALEPlayerState>();
	const ALEGameState* GS = GetWorld() ? GetWorld()->GetGameState<ALEGameState>() : nullptr;
	if (!Self || !GS || !Self->HasTeam())
	{
		return Result;
	}

	const FVector Origin = GetPawn() ? GetPawn()->GetActorLocation() : Self->GetApproxLocation();
	for (ALEPlayerState* Member : GS->GetTeamMembers(Self->GetTeamId()))
	{
		if (Member == Self)
		{
			continue;
		}
		FLETeammateInfo Info;
		Info.PlayerState = Member;
		Info.Name = Member->GetPlayerName();
		Info.Location = Member->GetPawn() ? Member->GetPawn()->GetActorLocation() : Member->GetApproxLocation();
		Info.DistanceMeters = FVector::Dist(Origin, Info.Location) / 100.f;
		Info.LifeState = Member->GetLifeState();
		Info.bExtracted = Member->HasExtracted();
		Result.Add(Info);
	}
	return Result;
}

void ALEPlayerController::SendTeamMessage(const FString& Message)
{
	Server_SendTeamMessage(Message);
}

void ALEPlayerController::TeamSay(const FString& Message)
{
	SendTeamMessage(Message);
}

void ALEPlayerController::Server_SendTeamMessage_Implementation(const FString& Message)
{
	if (ALEGameMode* GM = GetWorld()->GetAuthGameMode<ALEGameMode>())
	{
		GM->BroadcastTeamMessage(GetPlayerState<ALEPlayerState>(), Message);
	}
}

void ALEPlayerController::Client_ReceiveTeamMessage_Implementation(const FString& SenderName, const FString& Message)
{
	Chat.Add({ SenderName, Message, FPlatformTime::Seconds() });
	if (Chat.Num() > 8)
	{
		Chat.RemoveAt(0);
	}
	OnTeamMessage.Broadcast(SenderName, Message);
}

void ALEPlayerController::Server_CompanionOrder_Implementation(uint8 OrderKey, FVector_NetQuantize Target)
{
	if (ALECharacter* Leader = Cast<ALECharacter>(GetPawn()))
	{
		Leader->ApplyCompanionOrder(OrderKey, Target);
	}
}

void ALEPlayerController::Server_Interact_Implementation(ALEButton* Button)
{
	const APawn* MyPawn = GetPawn();
	if (!Button || !MyPawn)
	{
		return;
	}
	// Reach check on the server's copy (a little looser than the client's 300 cm view trace).
	if (FVector::Dist(MyPawn->GetActorLocation(), Button->GetActorLocation()) > 420.f)
	{
		UE_LOG(LogTemp, Log, TEXT("[Server] %s: interact with %s rejected (too far)"), *GetNameSafe(MyPawn), *Button->GetName());
		return;
	}
	Button->Press(GetPawn());
}
