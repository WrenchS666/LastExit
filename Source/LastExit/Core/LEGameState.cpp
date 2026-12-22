#include "Core/LEGameState.h"

#include "Core/LEPlayerState.h"
#include "Match/LEExtractionZone.h"
#include "Net/UnrealNetwork.h"

ALEGameState::ALEGameState()
{
}

void ALEGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALEGameState, MatchPhase);
	DOREPLIFETIME(ALEGameState, PhaseEndServerTime);
	DOREPLIFETIME(ALEGameState, WinningTeam);
	DOREPLIFETIME(ALEGameState, NumTeams);
	DOREPLIFETIME(ALEGameState, PowerRunning);
	DOREPLIFETIME(ALEGameState, PowerRequired);
	DOREPLIFETIME(ALEGameState, ExtractionZone);
}

float ALEGameState::GetPhaseTimeRemaining() const
{
	if (PhaseEndServerTime < 0.f)
	{
		return -1.f;
	}
	return FMath::Max(0.f, PhaseEndServerTime - static_cast<float>(GetServerWorldTimeSeconds()));
}

TArray<ALEPlayerState*> ALEGameState::GetTeamMembers(uint8 TeamId) const
{
	TArray<ALEPlayerState*> Members;
	for (APlayerState* PS : PlayerArray)
	{
		ALEPlayerState* LEPS = Cast<ALEPlayerState>(PS);
		if (LEPS && LEPS->GetTeamId() == TeamId)
		{
			Members.Add(LEPS);
		}
	}
	return Members;
}

void ALEGameState::SetMatchPhase(ELEMatchPhase NewPhase, float Duration)
{
	if (!HasAuthority())
	{
		return;
	}
	MatchPhase = NewPhase;
	PhaseEndServerTime = Duration > 0.f ? static_cast<float>(GetServerWorldTimeSeconds()) + Duration : -1.f;
	OnRep_MatchPhase();
}

void ALEGameState::OnRep_MatchPhase()
{
	UE_LOG(LogLastExitGame, Log, TEXT("Match phase -> %s"), *UEnum::GetValueAsString(MatchPhase));
	OnMatchPhaseChanged.Broadcast(MatchPhase);
}
