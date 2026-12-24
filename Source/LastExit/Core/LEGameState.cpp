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
	DOREPLIFETIME(ALEGameState, bInLobby);
	DOREPLIFETIME(ALEGameState, bCompanions);
	DOREPLIFETIME(ALEGameState, ZombieLevel);
	DOREPLIFETIME(ALEGameState, MatchName);
	DOREPLIFETIME(ALEGameState, PlayersPerTeam);
	DOREPLIFETIME(ALEGameState, MatchStartServerTime);
	DOREPLIFETIME(ALEGameState, MatchEndServerTime);
	DOREPLIFETIME(ALEGameState, SurgePhase);
	DOREPLIFETIME(ALEGameState, SurgeWave);
	DOREPLIFETIME(ALEGameState, SurgeEndServerTime);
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

void ALEGameState::SetSurge(uint8 Phase, uint8 Wave, float Seconds)
{
	SurgePhase = Phase;
	SurgeWave = Wave;
	SurgeEndServerTime = static_cast<float>(GetServerWorldTimeSeconds()) + Seconds;
	ForceNetUpdate();
}

float ALEGameState::GetSurgeSeconds() const
{
	return SurgeEndServerTime < 0.f ? 0.f : FMath::Max(0.f, SurgeEndServerTime - static_cast<float>(GetServerWorldTimeSeconds()));
}

float ALEGameState::GetMatchSeconds() const
{
	if (MatchStartServerTime < 0.f)
	{
		return 0.f;
	}
	const float Now = MatchEndServerTime >= 0.f ? MatchEndServerTime : static_cast<float>(GetServerWorldTimeSeconds());
	return FMath::Max(0.f, Now - MatchStartServerTime);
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
	const float Now = static_cast<float>(GetServerWorldTimeSeconds());
	if (NewPhase == ELEMatchPhase::InProgress)
	{
		MatchStartServerTime = Now;
	}
	else if (NewPhase == ELEMatchPhase::Completed)
	{
		MatchEndServerTime = Now;
	}
	PhaseEndServerTime = Duration > 0.f ? static_cast<float>(GetServerWorldTimeSeconds()) + Duration : -1.f;
	OnRep_MatchPhase();
}

void ALEGameState::OnRep_MatchPhase()
{
	UE_LOG(LogLastExitGame, Log, TEXT("Match phase -> %s"), *UEnum::GetValueAsString(MatchPhase));
	OnMatchPhaseChanged.Broadcast(MatchPhase);
}
