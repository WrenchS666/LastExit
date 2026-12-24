// LAST EXIT - hosting, finding, joining and leaving matches. The menus talk only to this.

#pragma once

#include "CoreMinimal.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "OnlineSessionSettings.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "LESessionSubsystem.generated.h"

/** A place one can play in. */
struct FLEMapInfo
{
	const TCHAR* Path;
	const TCHAR* Title;
	/** The building with the way out on its roof. */
	const TCHAR* ExitBuilding;
	/** Metres one can see in the fog. */
	float Fog;
	/** How far the dead see, cm. */
	float ZombieSight;
};

namespace LEMaps
{
	constexpr int32 Num = 2;
	/** 0 Chinatown (also the world behind the main menu), 1 Grayhollow. */
	LASTEXIT_API const FLEMapInfo& Get(int32 Index);
	/** The map this world runs on. */
	LASTEXIT_API const FLEMapInfo& Of(const UWorld* World);
}

/** What the host chooses before opening the lobby. */
struct FLEHostOptions
{
	FString MatchName;
	/** Index in LEMaps. */
	int32 Map = 0;
	int32 Squads = 4;
	bool bCompanions = true;
	/** 0 few, 1 normal, 2 many. */
	int32 Zombies = 1;
	/** With Steam: over Steam and in its list, otherwise by address only. Without: shown in the list of the local network. */
	bool bListed = true;
};

/** One line of the server list. */
struct FLEServerInfo
{
	FString Name;
	FString Host;
	int32 Map = 0;
	int32 Players = 0;
	int32 MaxPlayers = 0;
	int32 Ping = 0;
	bool bInLobby = true;
};

enum class ELESessionState : uint8 { Idle, Hosting, Searching, Joining };

/**
 * With the Steam client running, matches are Steam lobbies and the traffic goes through Steam's network: friends anywhere, no
 * open port, no VPN. Without it the NULL subsystem lists the local network, and a plain address always works (forwarded port,
 * VPN). Which of the two network drivers the engine uses is chosen for every match (UseSteamDriver).
 */
UCLASS()
class LASTEXIT_API ULESessionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	void StartSolo(int32 Map);
	void Host(const FLEHostOptions& Options);
	void Find();
	void Join(int32 ServerIndex);
	void JoinAddress(const FString& Address);
	/** Back to the menu, from wherever; closes the match when this machine hosts it. */
	void Leave();
	/** The Steam client is running and the game is signed in to it. */
	bool HasSteam() const;
	/** Host of a Steam match: the number friends can type instead of an address. Empty otherwise. */
	FString GetSteamCode() const;
	/** Host with Steam: opens the Steam friends list to invite to this lobby. */
	bool OpenInvite();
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
	/** Address in a virtual network (Radmin VPN, Hamachi, Tailscale) for friends elsewhere; empty: none is on. */
	FString GetVpnAddress() const;

private:
	IOnlineSessionPtr GetSessions() const;
	void Open(const FString& Options, int32 Map = 0);
	void Travel(const FString& Address);
	void DestroyThen(TFunction<void()> Next);
	void UseSteamDriver(bool bSteam);
	/** A search still running must not keep the player from hosting or joining. */
	void StopSearch();
	void JoinResult(const FOnlineSessionSearchResult& Found);

	void HandleCreated(FName SessionName, bool bOk);
	void HandleFound(bool bOk);
	void HandleJoined(FName SessionName, EOnJoinSessionCompleteResult::Type Result);
	/** A friend's invitation or "Join game" in the Steam friends list. */
	void HandleInvite(const bool bOk, const int32 User, FUniqueNetIdPtr UserId, const FOnlineSessionSearchResult& Result);
	void HandleNetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error);
	void HandleTravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error);

	ELESessionState State = ELESessionState::Idle;
	TArray<FLEServerInfo> Servers;
	TSharedPtr<FOnlineSessionSearch> Search;
	FString PendingOptions;
	int32 PendingMap = 0;
	FString Problem;
	bool bSearched = false;
	bool bSteamMatch = false;
	FDelegateHandle InviteHandle, CreateHandle, FindHandle, JoinHandle, NetHandle, TravelHandle;
};
