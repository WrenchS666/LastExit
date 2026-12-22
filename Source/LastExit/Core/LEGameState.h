// LAST EXIT - replicated match state visible to every client.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "Core/LETypes.h"
#include "LEGameState.generated.h"

class ALEPlayerState;
class ALEExtractionZone;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLEOnMatchPhaseChanged, ELEMatchPhase, NewPhase);

UCLASS()
class LASTEXIT_API ALEGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	ALEGameState();

	UFUNCTION(BlueprintPure, Category = "LastExit|Match")
	ELEMatchPhase GetMatchPhase() const { return MatchPhase; }

	/** Seconds left in the current timed phase, or -1 if the phase has no timer. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Match")
	float GetPhaseTimeRemaining() const;

	UFUNCTION(BlueprintPure, Category = "LastExit|Match")
	uint8 GetWinningTeam() const { return WinningTeam; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Match")
	int32 GetNumTeams() const { return NumTeams; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Match")
	ALEExtractionZone* GetExtractionZone() const { return ExtractionZone; }

	UFUNCTION(BlueprintCallable, Category = "LastExit|Team")
	TArray<ALEPlayerState*> GetTeamMembers(uint8 TeamId) const;

	UPROPERTY(BlueprintAssignable, Category = "LastExit|Match")
	FLEOnMatchPhaseChanged OnMatchPhaseChanged;

	/** Running generators and how many the exit needs (0: this level has none). */
	UFUNCTION(BlueprintPure, Category = "LastExit|Power") int32 GetPowerRunning() const { return PowerRunning; }
	UFUNCTION(BlueprintPure, Category = "LastExit|Power") int32 GetPowerRequired() const { return PowerRequired; }
	UFUNCTION(BlueprintPure, Category = "LastExit|Power") bool HasPower() const { return PowerRunning >= PowerRequired; }

	// ---- Server only ----
	void SetPower(int32 Running, int32 Required) { PowerRunning = Running; PowerRequired = Required; ForceNetUpdate(); }
	void SetMatchPhase(ELEMatchPhase NewPhase, float Duration);
	void SetWinningTeam(uint8 TeamId) { WinningTeam = TeamId; }
	void SetNumTeams(int32 InNumTeams) { NumTeams = InNumTeams; }
	void SetExtractionZone(ALEExtractionZone* Zone) { ExtractionZone = Zone; }

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	UFUNCTION()
	void OnRep_MatchPhase();

	UPROPERTY(ReplicatedUsing = OnRep_MatchPhase)
	ELEMatchPhase MatchPhase = ELEMatchPhase::WaitingForPlayers;

	/** Server world time when the current phase timer ends (-1 = untimed). */
	UPROPERTY(Replicated)
	float PhaseEndServerTime = -1.f;

	UPROPERTY(Replicated)
	uint8 WinningTeam = 255;

	UPROPERTY(Replicated)
	int32 NumTeams = 4;

	UPROPERTY(Replicated)
	int32 PowerRunning = 0;

	UPROPERTY(Replicated)
	int32 PowerRequired = 0;

	UPROPERTY(Replicated)
	TObjectPtr<ALEExtractionZone> ExtractionZone;
};
