// LAST EXIT - server-only match rules: teams, spawns, match phases, victory.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Core/LETypes.h"
#include "LEGameMode.generated.h"

class ALEGameState;
class ALEPlayerState;
class ALEExtractionZone;

/**
 * Exists only on the server. All match decisions are made here; clients read the result from ALEGameState
 * and ALEPlayerState. Values below can be overridden in a Blueprint child or in Config/DefaultGame.ini
 * under [/Script/LastExit.LEGameMode].
 */
UCLASS(Config = Game)
class LASTEXIT_API ALEGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ALEGameMode();

	// ---------- Teams ----------
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "LastExit|Teams", meta = (ClampMin = "1", ClampMax = "16"))
	int32 NumTeams = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "LastExit|Teams", meta = (ClampMin = "1", ClampMax = "8"))
	int32 PlayersPerTeam = 3;

	// ---------- Match flow ----------
	/** Players needed before the start countdown begins. 1 allows solo testing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "LastExit|Match", meta = (ClampMin = "1"))
	int32 MinPlayersToStart = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "LastExit|Match", meta = (ClampMin = "0"))
	float StartCountdown = 10.f;

	/** Time in InProgress before the helicopter can be called. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "LastExit|Match", meta = (ClampMin = "0"))
	float ExtractionUnlockDelay = 120.f;

	/** Seconds on the results screen before the map restarts (0 = never restart). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Config, Category = "LastExit|Match", meta = (ClampMin = "0"))
	float RestartDelay = 20.f;

	UFUNCTION(BlueprintPure, Category = "LastExit|Match")
	int32 GetMaxPlayers() const { return NumTeams * PlayersPerTeam; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Match")
	ELEMatchPhase GetMatchPhase() const;

	// ---------- Called by the extraction zone (server) ----------
	void NotifyExtractionCalled(ALEExtractionZone* Zone, uint8 TeamId, float ArrivalTime);
	void NotifyExtractionAborted(ALEExtractionZone* Zone, uint8 TeamId);
	void NotifyTeamExtracted(ALEExtractionZone* Zone, uint8 TeamId);

	// ---------- Team communication (routed through the server) ----------
	void BroadcastTeamMessage(ALEPlayerState* Sender, const FString& Message);

	// ---------- Lobby (listen server opened with ?Lobby) ----------
	/** Moves a player into another squad, if it has a free place. */
	void JoinTeam(ALEPlayerState* Player, uint8 TeamId);
	/** Host: starts the countdown, or stops it again. */
	void ToggleStart(APlayerController* By);
	/** Host: removes a player from the match. */
	void Kick(APlayerController* By, APlayerState* Target);

	// ---------- AGameModeBase ----------
	/** Options: Lobby, Match (solo), Squads=1-4, Mates=0/1, Zombies=0-2, Server=name. */
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
	virtual void InitGameState() override;
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	virtual bool ShouldSpawnAtStartSpot(AController* Player) override { return false; }

	/** Server: spawns Leader's AI teammate next to them (once per player; le.Companion.Enable 0 turns it off). */
	void SpawnCompanionFor(class ALECharacter* Leader);

	/** Every player gets an AI teammate that follows them (keys 1-4 give orders). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LastExit|AI")
	bool bSpawnCompanions = true;

protected:
	virtual void BeginPlay() override;

	void AssignTeam(AController* Player);
	int32 CountTeam(uint8 TeamId) const;
	/** Lobby closed: everybody gets a body. */
	void SpawnEverybody();

	bool bLobby = false;
	FString MatchName;
	/** 0 few, 1 normal, 2 many. */
	int32 ZombieLevel = 1;

	/** Spawn a horde director (zombies) at match start when the level has none. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|AI")
	bool bSpawnHordeDirector = true;

	UPROPERTY(Transient)
	TObjectPtr<class ALEHordeDirector> HordeDirector;
	void SetPhase(ELEMatchPhase NewPhase, float Duration);
	void UpdateMatch();

	ALEGameState* GetLEGameState() const;

	FTimerHandle MatchTimer;
	float PhaseElapsed = 0.f;
	float PhaseDuration = 0.f;
};
