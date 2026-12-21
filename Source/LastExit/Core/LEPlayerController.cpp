#include "Core/LEPlayerController.h"
#include "World/LEMechanism.h"

#include "Core/LEGameMode.h"
#include "Core/LEGameState.h"
#include "Core/LEPlayerState.h"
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
	RecentTeamMessages.Add(FString::Printf(TEXT("[TEAM] %s: %s"), *SenderName, *Message));
	if (RecentTeamMessages.Num() > 5)
	{
		RecentTeamMessages.RemoveAt(0);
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
