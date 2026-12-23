#include "Core/LESessionSubsystem.h"

#include "Core/LETypes.h"
#include "Core/LEUserSettings.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/NetDriver.h"
#include "Engine/PendingNetGame.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "IPAddress.h"
#include "Kismet/GameplayStatics.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "SocketSubsystem.h"
#include "TimerManager.h"

const TCHAR* ULESessionSubsystem::MatchMap = TEXT("/Game/LastExit/Maps/L_Grayhollow");

namespace LESession
{
	const FName KeyName(TEXT("LE_NAME"));
	const FName KeyLobby(TEXT("LE_LOBBY"));
	const FName KeyGame(TEXT("LE_GAME"));
	const int32 GameVersion = 1;
}

void ULESessionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (GEngine)
	{
		NetHandle = GEngine->OnNetworkFailure().AddUObject(this, &ULESessionSubsystem::HandleNetworkFailure);
		TravelHandle = GEngine->OnTravelFailure().AddUObject(this, &ULESessionSubsystem::HandleTravelFailure);
	}
}

void ULESessionSubsystem::Deinitialize()
{
	if (GEngine)
	{
		GEngine->OnNetworkFailure().Remove(NetHandle);
		GEngine->OnTravelFailure().Remove(TravelHandle);
	}
	if (IOnlineSessionPtr Sessions = GetSessions())
	{
		Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle);
		Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
		if (Sessions->GetNamedSession(NAME_GameSession))
		{
			Sessions->DestroySession(NAME_GameSession);
		}
	}
	Super::Deinitialize();
}

IOnlineSessionPtr ULESessionSubsystem::GetSessions() const
{
	const UWorld* World = GetWorld();
	return World ? Online::GetSessionInterface(World) : nullptr;
}

FString ULESessionSubsystem::TakeProblem()
{
	FString Out = Problem;
	Problem.Reset();
	return Out;
}

void ULESessionSubsystem::Open(const FString& Options)
{
	UE_LOG(LogLastExitGame, Display, TEXT("[Menu] open %s?%s"), MatchMap, *Options);
	UGameplayStatics::OpenLevel(GetWorld(), FName(MatchMap), true, Options);
}

void ULESessionSubsystem::StartSolo()
{
	Open(TEXT("Match"));
}

void ULESessionSubsystem::DestroyThen(TFunction<void()> Next)
{
	IOnlineSessionPtr Sessions = GetSessions();
	if (Sessions && Sessions->GetNamedSession(NAME_GameSession))
	{
		TWeakObjectPtr<ULESessionSubsystem> Self(this);
		Sessions->DestroySession(NAME_GameSession, FOnDestroySessionCompleteDelegate::CreateLambda([Self, Next](FName, bool)
		{
			if (Self.IsValid())
			{
				Next();
			}
		}));
		return;
	}
	Next();
}

void ULESessionSubsystem::Host(const FLEHostOptions& Options)
{
	if (State != ELESessionState::Idle)
	{
		return;
	}
	const int32 Squads = FMath::Clamp(Options.Squads, 1, 4);
	FString Name = ULEUserSettings::CleanName(Options.MatchName);
	if (Name.IsEmpty())
	{
		Name = TEXT("GRAYHOLLOW");
	}
	PendingOptions = FString::Printf(TEXT("listen?Lobby?Squads=%d?Mates=%d?Zombies=%d?Server=%s"), Squads, Options.bCompanions ? 1 : 0, FMath::Clamp(Options.Zombies, 0, 2), *Name);
	State = ELESessionState::Hosting;

	const bool bListed = Options.bListed;
	DestroyThen([this, Squads, Name, bListed]()
	{
		IOnlineSessionPtr Sessions = GetSessions();
		FOnlineSessionSettings Settings;
		Settings.NumPublicConnections = Squads * 3;
		Settings.bShouldAdvertise = bListed;
		Settings.bAllowJoinInProgress = true;
		Settings.bIsLANMatch = !IOnlineSubsystem::Get() || IOnlineSubsystem::Get()->GetSubsystemName() == NULL_SUBSYSTEM;
		Settings.bUsesPresence = !Settings.bIsLANMatch;
		Settings.bUseLobbiesIfAvailable = !Settings.bIsLANMatch;
		Settings.Set(LESession::KeyName, Name, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
		Settings.Set(LESession::KeyLobby, 1, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
		Settings.Set(LESession::KeyGame, LESession::GameVersion, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
		if (Sessions)
		{
			CreateHandle = Sessions->AddOnCreateSessionCompleteDelegate_Handle(FOnCreateSessionCompleteDelegate::CreateUObject(this, &ULESessionSubsystem::HandleCreated));
			if (Sessions->CreateSession(0, NAME_GameSession, Settings))
			{
				return;
			}
			Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
		}
		HandleCreated(NAME_GameSession, false);
	});
}

void ULESessionSubsystem::HandleCreated(FName SessionName, bool bOk)
{
	if (IOnlineSessionPtr Sessions = GetSessions())
	{
		Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
	}
	if (State != ELESessionState::Hosting)
	{
		return;
	}
	// Without a session the match is not in anyone's list, but its address still works.
	UE_LOG(LogLastExitGame, Display, TEXT("[Menu] session %s"), bOk ? TEXT("created") : TEXT("not created, address only"));
	State = ELESessionState::Idle;
	Open(PendingOptions);
}

void ULESessionSubsystem::SetPhase(bool bInLobby)
{
	IOnlineSessionPtr Sessions = GetSessions();
	if (FOnlineSessionSettings* Settings = Sessions ? Sessions->GetSessionSettings(NAME_GameSession) : nullptr)
	{
		Settings->Set(LESession::KeyLobby, bInLobby ? 1 : 0, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
		Sessions->UpdateSession(NAME_GameSession, *Settings, true);
	}
}

void ULESessionSubsystem::Find()
{
	IOnlineSessionPtr Sessions = GetSessions();
	if (State != ELESessionState::Idle || !Sessions)
	{
		bSearched = true;
		return;
	}
	Servers.Reset();
	State = ELESessionState::Searching;
	Search = MakeShared<FOnlineSessionSearch>();
	Search->bIsLanQuery = !IOnlineSubsystem::Get() || IOnlineSubsystem::Get()->GetSubsystemName() == NULL_SUBSYSTEM;
	Search->MaxSearchResults = 50;
	Search->TimeoutInSeconds = 5.f;
	FindHandle = Sessions->AddOnFindSessionsCompleteDelegate_Handle(FOnFindSessionsCompleteDelegate::CreateUObject(this, &ULESessionSubsystem::HandleFound));
	if (!Sessions->FindSessions(0, Search.ToSharedRef()))
	{
		HandleFound(false);
	}
}

void ULESessionSubsystem::HandleFound(bool bOk)
{
	if (IOnlineSessionPtr Sessions = GetSessions())
	{
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle);
	}
	if (State == ELESessionState::Searching)
	{
		State = ELESessionState::Idle;
	}
	bSearched = true;
	Servers.Reset();
	if (!Search)
	{
		return;
	}
	// Somebody else's NULL session on the network is not ours.
	Search->SearchResults.RemoveAll([](const FOnlineSessionSearchResult& R)
	{
		int32 Version = 0;
		return !R.IsValid() || !R.Session.SessionSettings.Get(LESession::KeyGame, Version) || Version != LESession::GameVersion;
	});
	for (const FOnlineSessionSearchResult& R : Search->SearchResults)
	{
		FLEServerInfo& Info = Servers.AddDefaulted_GetRef();
		int32 Lobby = 1;
		R.Session.SessionSettings.Get(LESession::KeyName, Info.Name);
		R.Session.SessionSettings.Get(LESession::KeyLobby, Lobby);
		Info.bInLobby = Lobby != 0;
		Info.Host = R.Session.OwningUserName;
		Info.MaxPlayers = R.Session.SessionSettings.NumPublicConnections;
		Info.Players = FMath::Max(1, Info.MaxPlayers - R.Session.NumOpenPublicConnections);
		Info.Ping = R.PingInMs;
	}
	UE_LOG(LogLastExitGame, Display, TEXT("[Menu] search %s: %d matches"), bOk ? TEXT("done") : TEXT("failed"), Servers.Num());
}

void ULESessionSubsystem::Join(int32 ServerIndex)
{
	IOnlineSessionPtr Sessions = GetSessions();
	if (State != ELESessionState::Idle || !Sessions || !Search || !Search->SearchResults.IsValidIndex(ServerIndex))
	{
		return;
	}
	State = ELESessionState::Joining;
	const FOnlineSessionSearchResult Result = Search->SearchResults[ServerIndex];
	DestroyThen([this, Result]()
	{
		IOnlineSessionPtr S = GetSessions();
		JoinHandle = S->AddOnJoinSessionCompleteDelegate_Handle(FOnJoinSessionCompleteDelegate::CreateUObject(this, &ULESessionSubsystem::HandleJoined));
		if (!S->JoinSession(0, NAME_GameSession, Result))
		{
			HandleJoined(NAME_GameSession, EOnJoinSessionCompleteResult::UnknownError);
		}
	});
}

void ULESessionSubsystem::HandleJoined(FName SessionName, EOnJoinSessionCompleteResult::Type Result)
{
	IOnlineSessionPtr Sessions = GetSessions();
	if (Sessions)
	{
		Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
	}
	FString Address;
	if (Sessions && Result == EOnJoinSessionCompleteResult::Success && Sessions->GetResolvedConnectString(SessionName, Address) && !Address.IsEmpty())
	{
		Travel(Address);
		return;
	}
	State = ELESessionState::Idle;
	Problem = TEXT("JOIN");
}

void ULESessionSubsystem::JoinAddress(const FString& Address)
{
	const FString Clean = Address.TrimStartAndEnd();
	if (State != ELESessionState::Idle || Clean.IsEmpty() || Clean.Contains(TEXT("?")) || Clean.Contains(TEXT("/")) || Clean.Contains(TEXT(" ")))
	{
		Problem = TEXT("ADDRESS");
		return;
	}
	if (ULEUserSettings* Settings = ULEUserSettings::Get())
	{
		Settings->LastAddress = Clean;
		Settings->SaveSettings();
	}
	State = ELESessionState::Joining;
	DestroyThen([this, Clean]() { Travel(Clean); });
}

void ULESessionSubsystem::Travel(const FString& Address)
{
	APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController();
	if (!PC)
	{
		State = ELESessionState::Idle;
		return;
	}
	UE_LOG(LogLastExitGame, Display, TEXT("[Menu] join %s"), *Address);
	PC->ClientTravel(Address, TRAVEL_Absolute);
	// A successful join replaces this world; HandleNetworkFailure reports a refusal. The engine itself waits a minute for an
	// address where nobody is (it needs that long for slow loading); the menu gives up when nothing has answered by now.
	FTimerHandle Handle;
	GetGameInstance()->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (State != ELESessionState::Joining)
		{
			return;
		}
		State = ELESessionState::Idle;
		FWorldContext* Context = GetGameInstance()->GetWorldContext();
		if (GEngine && Context && Context->PendingNetGame)
		{
			UE_LOG(LogLastExitGame, Display, TEXT("[Menu] no answer"));
			GEngine->CancelPending(GetWorld());
			Problem = TEXT("NOANSWER");
		}
	}), 12.f, false);
}

void ULESessionSubsystem::Leave()
{
	State = ELESessionState::Idle;
	if (IOnlineSessionPtr Sessions = GetSessions(); Sessions && Sessions->GetNamedSession(NAME_GameSession))
	{
		Sessions->DestroySession(NAME_GameSession);
	}
	Open(TEXT("Menu"));
}

FString ULESessionSubsystem::GetLocalAddress() const
{
	bool bCanBind = false;
	const TSharedRef<FInternetAddr> Addr = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->GetLocalHostAddr(*GLog, bCanBind);
	const UWorld* World = GetWorld();
	const int32 Port = World && World->URL.Port > 0 ? World->URL.Port : 7777;
	return Addr->IsValid() ? FString::Printf(TEXT("%s:%d"), *Addr->ToString(false), Port) : FString();
}

void ULESessionSubsystem::HandleNetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error)
{
	// Only the player's own connection matters: a host does not care about a guest who left.
	if (!Driver || (World && World->GetGameInstance() && World->GetGameInstance() != GetGameInstance()) || Driver->GetNetMode() != NM_Client)
	{
		return;
	}
	State = ELESessionState::Idle;
	const FString Told = Problem;
	const bool bWasIn = World && World->GetNetDriver() == Driver; // not a refused login
	switch (Type)
	{
	case ENetworkFailure::FailureReceived: Problem = bWasIn ? TEXT("LOST") : Error.Contains(TEXT("full")) ? TEXT("FULL") : TEXT("REFUSED"); break;
	case ENetworkFailure::PendingConnectionFailure: Problem = Error.Contains(TEXT("full")) ? TEXT("FULL") : TEXT("NOANSWER"); break;
	case ENetworkFailure::OutdatedClient:
	case ENetworkFailure::OutdatedServer: Problem = TEXT("VERSION"); break;
	default: Problem = TEXT("LOST"); break;
	}
	if (Told == TEXT("KICKED"))
	{
		Problem = Told; // that is why the connection closed
	}
	UE_LOG(LogLastExitGame, Display, TEXT("[Menu] network failure %s: %s"), ENetworkFailure::ToString(Type), *Error);
	if (IOnlineSessionPtr Sessions = GetSessions(); Sessions && Sessions->GetNamedSession(NAME_GameSession))
	{
		Sessions->DestroySession(NAME_GameSession);
	}
}

void ULESessionSubsystem::HandleTravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error)
{
	if (World && World->GetGameInstance() && World->GetGameInstance() != GetGameInstance())
	{
		return;
	}
	State = ELESessionState::Idle;
	Problem = TEXT("NOANSWER");
	UE_LOG(LogLastExitGame, Display, TEXT("[Menu] travel failure %s: %s"), ETravelFailure::ToString(Type), *Error);
}
