#include "Core/LEPlayerState.h"

#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"

ALEPlayerState::ALEPlayerState()
{
	// Team/extraction state only: the default player state update rate is plenty.
	SetNetUpdateFrequency(10.f);
}

void ALEPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALEPlayerState, TeamId);
	DOREPLIFETIME(ALEPlayerState, LifeState);
	DOREPLIFETIME(ALEPlayerState, bReady);
	DOREPLIFETIME(ALEPlayerState, bHost);
	DOREPLIFETIME(ALEPlayerState, bExtracted);
	DOREPLIFETIME(ALEPlayerState, ApproxLocation);
}

bool ALEPlayerState::IsTeammateOf(const APlayerState* Other) const
{
	const ALEPlayerState* OtherLE = Cast<ALEPlayerState>(Other);
	return OtherLE && OtherLE != this && HasTeam() && OtherLE->TeamId == TeamId;
}

void ALEPlayerState::SetTeamId(uint8 NewTeamId)
{
	if (HasAuthority() && TeamId != NewTeamId)
	{
		TeamId = NewTeamId;
		OnRep_TeamId(); // listen-server host does not receive OnRep
	}
}

void ALEPlayerState::SetLifeState(ELELifeState NewState)
{
	if (HasAuthority())
	{
		LifeState = NewState;
	}
}

void ALEPlayerState::SetExtracted(bool bNewExtracted)
{
	if (HasAuthority())
	{
		bExtracted = bNewExtracted;
	}
}

void ALEPlayerState::UpdateApproxLocation()
{
	if (HasAuthority())
	{
		if (const APawn* Pawn = GetPawn())
		{
			ApproxLocation = Pawn->GetActorLocation();
		}
	}
}

void ALEPlayerState::OnRep_TeamId()
{
	OnTeamChanged.Broadcast(TeamId);
}

void ALEPlayerState::CopyProperties(APlayerState* PlayerState)
{
	Super::CopyProperties(PlayerState);
	if (ALEPlayerState* Target = Cast<ALEPlayerState>(PlayerState))
	{
		Target->TeamId = TeamId;
	}
}
