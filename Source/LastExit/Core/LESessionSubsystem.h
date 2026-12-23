// LAST EXIT - hosting, finding, joining and leaving matches. The menus talk only to this.

#pragma once

#include "CoreMinimal.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "OnlineSessionSettings.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "LESessionSubsystem.generated.h"

/** What the host chooses before opening the lobby. */
struct FLEHostOptions
{
	FString MatchName;
	int32 Squads = 4;
	bool bCompanions = true;
	/** 0 few, 1 normal, 2 many. */
	int32 Zombies = 1;
	/** Shown in the server list of the local network. */
	bool bListed = true;
};

/** One line of the server list. */
struct FLEServerInfo
{
	FString Name;
	FString Host;
	int32 Players = 0;
	int32 MaxPlayers = 0;
	int32 Ping = 0;
	bool bInLobby = true;
};

enum class ELESessionState : uint8 { Idle, Hosting, Searching, Joining };

/**
 * Uses the engine's online subsystem (NULL: the local network, no account needed) and falls back to a plain address, so it
 * also works over the internet with a forwarded port or a VPN. With another subsystem in DefaultEngine.ini (Steam, EOS) the
 * same calls list internet matches.
 */
UCLASS()
class LASTEXIT_API ULESessionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static const TCHAR* MatchMap;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	void StartSolo();
	void Host(const FLEHostOptions& Options);
	void Find();
	void Join(int32 ServerIndex);
	void JoinAddress(const FString& Address);
	/** Back to the menu, from wherever; closes the match when this machine hosts it. */
	void Leave();
	/** Host: the list says "in lobby" or "in progress". */
	void SetPhase(bool bInLobby);

	ELESessionState GetState() const { return State; }
	const TArray<FLEServerInfo>& GetServers() const { return Servers; }
	bool HasSearched() const { return bSearched; }
	/** What went wrong last (shown once by the menu); empty: nothing. */
	FString TakeProblem();
	void SetProblem(const FString& Text) { Problem = Text; }
	/** This machine's address on the local network with the game port. */
	FString GetLocalAddress() const;

private:
	IOnlineSessionPtr GetSessions() const;
	void Open(const FString& Options);
	void Travel(const FString& Address);
	void DestroyThen(TFunction<void()> Next);

	void HandleCreated(FName SessionName, bool bOk);
	void HandleFound(bool bOk);
	void HandleJoined(FName SessionName, EOnJoinSessionCompleteResult::Type Result);
	void HandleNetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error);
	void HandleTravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error);

	ELESessionState State = ELESessionState::Idle;
	TArray<FLEServerInfo> Servers;
	TSharedPtr<FOnlineSessionSearch> Search;
	FString PendingOptions;
	FString Problem;
	bool bSearched = false;
	FDelegateHandle CreateHandle, FindHandle, JoinHandle, NetHandle, TravelHandle;
};
