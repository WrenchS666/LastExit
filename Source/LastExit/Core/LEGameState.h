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

	/** The horde: 0 calm, 1 it is coming, 2 it is here; which one it is, and seconds until the phase ends. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Horde") int32 GetSurgePhase() const { return SurgePhase; }
	UFUNCTION(BlueprintPure, Category = "LastExit|Horde") int32 GetSurgeWave() const { return SurgeWave; }
	UFUNCTION(BlueprintPure, Category = "LastExit|Horde") float GetSurgeSeconds() const;

	/** Every second horde comes in a cloud of gas that fills the streets: whoever is below GasTop chokes. */
	static constexpr float GasTop = 640.f; // feet, cm above the street: over the second floor of a fire escape
	static bool IsGasWave(int32 Wave) { return Wave > 0 && Wave % 2 == 0; }
	UFUNCTION(BlueprintPure, Category = "LastExit|Horde") bool IsGasComing() const { return SurgePhase == 1 && IsGasWave(SurgeWave); }
	UFUNCTION(BlueprintPure, Category = "LastExit|Horde") bool IsGasHere() const { return SurgePhase == 2 && IsGasWave(SurgeWave); }
	/** True for somebody whose feet are at this place while the gas is here. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Horde") bool IsInGas(const FVector& Feet) const { return IsGasHere() && Feet.Z < GasTop; }

	/** The match waits in the lobby: nobody has a body yet, squads can be changed. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Lobby") bool IsInLobby() const { return bInLobby; }
	UFUNCTION(BlueprintPure, Category = "LastExit|Lobby") const FString& GetMatchName() const { return MatchName; }
	UFUNCTION(BlueprintPure, Category = "LastExit|Lobby") int32 GetPlayersPerTeam() const { return PlayersPerTeam; }
	UFUNCTION(BlueprintPure, Category = "LastExit|Lobby") bool HasCompanions() const { return bCompanions; }
	/** 0 few, 1 normal, 2 many. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Lobby") int32 GetZombieLevel() const { return ZombieLevel; }
	/** Seconds since the match began (0 before; stands still once it is over). */
	UFUNCTION(BlueprintPure, Category = "LastExit|Match") float GetMatchSeconds() const;

	// ---- Server only ----
	void SetLobby(bool bNew) { bInLobby = bNew; ForceNetUpdate(); }
	void SetMatchInfo(const FString& Name, int32 InPlayersPerTeam, bool bMates, uint8 Zombies) { MatchName = Name; PlayersPerTeam = InPlayersPerTeam; bCompanions = bMates; ZombieLevel = Zombies; }
	void SetPower(int32 Running, int32 Required) { PowerRunning = Running; PowerRequired = Required; ForceNetUpdate(); }
	void SetSurge(uint8 Phase, uint8 Wave, float Seconds);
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
	bool bInLobby = false;

	UPROPERTY(Replicated)
	bool bCompanions = true;

	UPROPERTY(Replicated)
	uint8 ZombieLevel = 1;

	UPROPERTY(Replicated)
	FString MatchName;

	UPROPERTY(Replicated)
	int32 PlayersPerTeam = 3;

	UPROPERTY(Replicated)
	float MatchStartServerTime = -1.f;

	UPROPERTY(Replicated)
	float MatchEndServerTime = -1.f;

	UPROPERTY(Replicated)
	uint8 SurgePhase = 0;

	UPROPERTY(Replicated)
	uint8 SurgeWave = 0;

	UPROPERTY(Replicated)
	float SurgeEndServerTime = -1.f;

	UPROPERTY(Replicated)
	int32 PowerRunning = 0;

	UPROPERTY(Replicated)
	int32 PowerRequired = 0;

	UPROPERTY(Replicated)
	TObjectPtr<ALEExtractionZone> ExtractionZone;
};
