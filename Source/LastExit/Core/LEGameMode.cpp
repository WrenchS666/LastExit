#include "Core/LEGameMode.h"

#include "AI/LECompanionAIController.h"
#include "AI/LEHordeDirector.h"
#include "NavigationSystem.h"

#include "Core/LEGameState.h"
#include "Core/LEPlayerController.h"
#include "Core/LESessionSubsystem.h"
#include "Core/LEPlayerState.h"
#include "Core/LETeamSpawnPoint.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Match/LEExtractionZone.h"
#include "Player/LECharacter.h"
#include "TimerManager.h"
#include "UI/LEHUD.h"
#include "UObject/ConstructorHelpers.h"

ALEGameMode::ALEGameMode()
{
	// The GASP-animated player (Blueprint child of ALECharacter that implements the sample's pawn interface, made by
	// Tools/setup_gasp_character.py). Falls back to the native class if the Blueprint is missing.
	static ConstructorHelpers::FClassFinder<APawn> GASPCharacter(TEXT("/Game/LastExit/Characters/BP_LE_Character"));
	DefaultPawnClass = GASPCharacter.Succeeded() ? GASPCharacter.Class : TSubclassOf<APawn>(ALECharacter::StaticClass());
	PlayerControllerClass = ALEPlayerController::StaticClass();
	PlayerStateClass = ALEPlayerState::StaticClass();
	GameStateClass = ALEGameState::StaticClass();
	HUDClass = ALEHUD::StaticClass();
	bUseSeamlessTravel = false;
}

ALEGameState* ALEGameMode::GetLEGameState() const
{
	return GetGameState<ALEGameState>();
}

ELEMatchPhase ALEGameMode::GetMatchPhase() const
{
	const ALEGameState* GS = GetLEGameState();
	return GS ? GS->GetMatchPhase() : ELEMatchPhase::WaitingForPlayers;
}

void ALEGameMode::InitGameState()
{
	Super::InitGameState();
	if (ALEGameState* GS = GetLEGameState())
	{
		GS->SetNumTeams(NumTeams);
		GS->SetMatchInfo(MatchName, PlayersPerTeam, bSpawnCompanions, static_cast<uint8>(ZombieLevel));
		GS->SetLobby(bLobby);
	}
}

void ALEGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	bLobby = UGameplayStatics::HasOption(Options, TEXT("Lobby"));
	MatchName = UGameplayStatics::ParseOption(Options, TEXT("Server")).Left(24);
	NumTeams = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("Squads"), NumTeams), 1, 4);
	ZombieLevel = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("Zombies"), ZombieLevel), 0, 2);
	if (UGameplayStatics::HasOption(Options, TEXT("Mates")))
	{
		bSpawnCompanions = UGameplayStatics::GetIntOption(Options, TEXT("Mates"), 1) != 0;
	}
	if (UGameplayStatics::HasOption(Options, TEXT("Match")))
	{
		StartCountdown = 4.f; // alone: nobody to wait for
	}
}

bool ALEGameMode::PlayerCanRestart_Implementation(APlayerController* Player)
{
	return !bLobby && Super::PlayerCanRestart_Implementation(Player);
}

int32 ALEGameMode::CountTeam(uint8 TeamId) const
{
	const ALEGameState* GS = GetLEGameState();
	return GS ? GS->GetTeamMembers(TeamId).Num() : 0;
}

void ALEGameMode::JoinTeam(ALEPlayerState* Player, uint8 TeamId)
{
	if (bLobby && Player && TeamId < NumTeams && Player->GetTeamId() != TeamId && CountTeam(TeamId) < PlayersPerTeam)
	{
		Player->SetTeamId(TeamId);
		Player->SetReady(false);
	}
}

void ALEGameMode::ToggleStart(APlayerController* By)
{
	if (!bLobby || !By || !By->IsLocalController())
	{
		return;
	}
	if (GetMatchPhase() == ELEMatchPhase::Starting)
	{
		SetPhase(ELEMatchPhase::WaitingForPlayers, 0.f);
	}
	else if (GetMatchPhase() == ELEMatchPhase::WaitingForPlayers)
	{
		SetPhase(ELEMatchPhase::Starting, 5.f);
	}
}

void ALEGameMode::Kick(APlayerController* By, APlayerState* Target)
{
	APlayerController* PC = Target ? Target->GetPlayerController() : nullptr;
	if (By && By->IsLocalController() && PC && PC != By && GameSession)
	{
		UE_LOG(LogLastExitGame, Display, TEXT("[Server] %s kicked"), *Target->GetPlayerName());
		GameSession->KickPlayer(PC, FText::FromString(TEXT("kicked")));
	}
}

void ALEGameMode::SpawnEverybody()
{
	bLobby = false;
	if (ALEGameState* GS = GetLEGameState())
	{
		GS->SetLobby(false);
	}
	if (ULESessionSubsystem* Sessions = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULESessionSubsystem>() : nullptr)
	{
		Sessions->SetPhase(false);
	}
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (PC && !PC->GetPawn())
		{
			RestartPlayer(PC);
		}
	}
}

void ALEGameMode::BeginPlay()
{
	Super::BeginPlay();

	if (ALEGameState* GS = GetLEGameState())
	{
		for (TActorIterator<ALEExtractionZone> It(GetWorld()); It; ++It)
		{
			GS->SetExtractionZone(*It);
			break;
		}
	}

	// Zombies: a level can place and tune its own horde director; otherwise one is spawned with the defaults.
	if (bSpawnHordeDirector)
	{
		for (TActorIterator<ALEHordeDirector> It(GetWorld()); It; ++It)
		{
			HordeDirector = *It;
			break;
		}
		if (!HordeDirector)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			HordeDirector = GetWorld()->SpawnActor<ALEHordeDirector>(ALEHordeDirector::StaticClass(), FTransform::Identity, Params);
		}
	}

	if (HordeDirector && ZombieLevel != 1)
	{
		const float Scale = ZombieLevel == 0 ? 0.5f : 1.6f;
		HordeDirector->SurgeScale = ZombieLevel == 0 ? 0.6f : 1.35f;
		HordeDirector->BaseActive = FMath::RoundToInt(HordeDirector->BaseActive * Scale);
		HordeDirector->ActivePerPlayer = FMath::RoundToInt(HordeDirector->ActivePerPlayer * Scale);
	}
	if (ULESessionSubsystem* Sessions = bLobby && GetGameInstance() ? GetGameInstance()->GetSubsystem<ULESessionSubsystem>() : nullptr)
	{
		Sessions->SetPhase(true);
	}

	SetPhase(ELEMatchPhase::WaitingForPlayers, 0.f);
	GetWorldTimerManager().SetTimer(MatchTimer, this, &ALEGameMode::UpdateMatch, 0.5f, true);
}

void ALEGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	if (ErrorMessage.IsEmpty() && GetNumPlayers() >= GetMaxPlayers())
	{
		ErrorMessage = TEXT("Server is full.");
	}
}

void ALEGameMode::PostLogin(APlayerController* NewPlayer)
{
	// Team must be known before the player is spawned (spawn point is chosen per team).
	AssignTeam(NewPlayer);
	if (ALEPlayerState* PS = NewPlayer ? NewPlayer->GetPlayerState<ALEPlayerState>() : nullptr)
	{
		PS->SetHost(NewPlayer->IsLocalController());
	}
	Super::PostLogin(NewPlayer);
}

void ALEGameMode::Logout(AController* Exiting)
{
	Super::Logout(Exiting);
}

void ALEGameMode::AssignTeam(AController* Player)
{
	ALEPlayerState* PS = Player ? Player->GetPlayerState<ALEPlayerState>() : nullptr;
	const ALEGameState* GS = GetLEGameState();
	if (!PS || !GS || PS->HasTeam())
	{
		return;
	}

	// Fill the smallest team first so teams stay balanced as players join.
	TArray<int32> Counts;
	Counts.SetNumZeroed(NumTeams);
	for (APlayerState* Other : GS->PlayerArray)
	{
		const ALEPlayerState* OtherLE = Cast<ALEPlayerState>(Other);
		if (OtherLE && OtherLE->HasTeam() && OtherLE->GetTeamId() < NumTeams)
		{
			Counts[OtherLE->GetTeamId()]++;
		}
	}

	int32 BestTeam = 0;
	for (int32 Team = 1; Team < NumTeams; ++Team)
	{
		if (Counts[Team] < Counts[BestTeam])
		{
			BestTeam = Team;
		}
	}
	PS->SetTeamId(static_cast<uint8>(BestTeam));
	UE_LOG(LogLastExitGame, Log, TEXT("%s assigned to team %d"), *PS->GetPlayerName(), BestTeam + 1);
}

AActor* ALEGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	const ALEPlayerState* PS = Player ? Player->GetPlayerState<ALEPlayerState>() : nullptr;
	if (!PS || !PS->HasTeam())
	{
		return Super::ChoosePlayerStart_Implementation(Player);
	}

	TArray<ALETeamSpawnPoint*> Free;
	TArray<ALETeamSpawnPoint*> Any;
	for (TActorIterator<ALETeamSpawnPoint> It(GetWorld()); It; ++It)
	{
		ALETeamSpawnPoint* Spawn = *It;
		if (Spawn->TeamId != PS->GetTeamId())
		{
			continue;
		}
		Any.Add(Spawn);

		bool bOccupied = false;
		for (TActorIterator<APawn> PawnIt(GetWorld()); PawnIt; ++PawnIt)
		{
			if (FVector::DistSquared(PawnIt->GetActorLocation(), Spawn->GetActorLocation()) < FMath::Square(150.f))
			{
				bOccupied = true;
				break;
			}
		}
		if (!bOccupied)
		{
			Free.Add(Spawn);
		}
	}

	TArray<ALETeamSpawnPoint*>& Pool = Free.Num() > 0 ? Free : Any;
	if (Pool.Num() > 0)
	{
		return Pool[FMath::RandRange(0, Pool.Num() - 1)];
	}

	UE_LOG(LogLastExitGame, Warning, TEXT("No ALETeamSpawnPoint for team %d, using default start."), PS->GetTeamId() + 1);
	return Super::ChoosePlayerStart_Implementation(Player);
}

void ALEGameMode::SetPhase(ELEMatchPhase NewPhase, float Duration)
{
	PhaseElapsed = 0.f;
	PhaseDuration = Duration;
	if (ALEGameState* GS = GetLEGameState())
	{
		GS->SetMatchPhase(NewPhase, Duration);
	}
}

void ALEGameMode::UpdateMatch()
{
	const float Step = GetWorldTimerManager().GetTimerRate(MatchTimer);
	PhaseElapsed += Step;
	const bool bTimeUp = PhaseDuration > 0.f && PhaseElapsed >= PhaseDuration;

	// Keep teammates' approximate positions fresh (cheap, 2 Hz).
	if (const ALEGameState* GS = GetLEGameState())
	{
		for (APlayerState* PS : GS->PlayerArray)
		{
			if (ALEPlayerState* LEPS = Cast<ALEPlayerState>(PS))
			{
				LEPS->UpdateApproxLocation();
			}
		}
	}

	switch (GetMatchPhase())
	{
	case ELEMatchPhase::WaitingForPlayers:
		if (!bLobby && GetNumPlayers() >= MinPlayersToStart) // a lobby waits for its host
		{
			SetPhase(ELEMatchPhase::Starting, StartCountdown);
		}
		break;

	case ELEMatchPhase::Starting:
		if (GetNumPlayers() < MinPlayersToStart)
		{
			SetPhase(ELEMatchPhase::WaitingForPlayers, 0.f);
		}
		else if (bTimeUp || PhaseDuration <= 0.f)
		{
			if (bLobby)
			{
				SpawnEverybody();
			}
			SetPhase(ELEMatchPhase::InProgress, ExtractionUnlockDelay);
		}
		break;

	case ELEMatchPhase::InProgress:
		// Levels with generators also need the power back.
		if ((bTimeUp || ExtractionUnlockDelay <= 0.f) && GetLEGameState() && GetLEGameState()->HasPower())
		{
			SetPhase(ELEMatchPhase::ExtractionAvailable, 0.f);
		}
		break;

	case ELEMatchPhase::Completed:
		if (RestartDelay > 0.f && bTimeUp)
		{
			GetWorldTimerManager().ClearTimer(MatchTimer);
			GetWorld()->ServerTravel(TEXT("?Restart"), false);
		}
		break;

	default:
		// ExtractionAvailable / ExtractionInProgress are advanced by the extraction zone.
		break;
	}
}

void ALEGameMode::NotifyExtractionCalled(ALEExtractionZone* Zone, uint8 TeamId, float ArrivalTime)
{
	if (GetMatchPhase() == ELEMatchPhase::ExtractionAvailable)
	{
		UE_LOG(LogLastExitGame, Log, TEXT("Team %d called the helicopter (%.0fs)."), TeamId + 1, ArrivalTime);
		SetPhase(ELEMatchPhase::ExtractionInProgress, ArrivalTime);
		if (HordeDirector && Zone)
		{
			HordeDirector->SetExtractionActive(true, Zone->GetActorLocation()); // the helicopter draws the horde
		}
	}
}

void ALEGameMode::NotifyExtractionAborted(ALEExtractionZone* Zone, uint8 TeamId)
{
	if (GetMatchPhase() == ELEMatchPhase::ExtractionInProgress)
	{
		UE_LOG(LogLastExitGame, Log, TEXT("Team %d left the extraction zone; extraction aborted."), TeamId + 1);
		SetPhase(ELEMatchPhase::ExtractionAvailable, 0.f);
		if (HordeDirector)
		{
			HordeDirector->SetExtractionActive(false, FVector::ZeroVector);
		}
	}
}

void ALEGameMode::NotifyTeamExtracted(ALEExtractionZone* Zone, uint8 TeamId)
{
	if (GetMatchPhase() == ELEMatchPhase::Completed)
	{
		return; // first team wins; later calls are ignored
	}
	if (ALEGameState* GS = GetLEGameState())
	{
		GS->SetWinningTeam(TeamId);
	}
	UE_LOG(LogLastExitGame, Log, TEXT("Team %d extracted and wins."), TeamId + 1);
	SetPhase(ELEMatchPhase::Completed, RestartDelay);
}

void ALEGameMode::BroadcastTeamMessage(ALEPlayerState* Sender, const FString& Message)
{
	if (!Sender || !Sender->HasTeam() || Message.IsEmpty())
	{
		return;
	}
	const FString Clean = Message.Left(200);
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ALEPlayerController* PC = Cast<ALEPlayerController>(It->Get());
		const ALEPlayerState* PS = PC ? PC->GetPlayerState<ALEPlayerState>() : nullptr;
		if (PS && (bLobby || PS->GetTeamId() == Sender->GetTeamId())) // the lobby talks to everybody
		{
			PC->Client_ReceiveTeamMessage(Sender->GetPlayerName(), Clean);
		}
	}
}

static TAutoConsoleVariable<int32> CVarCompanionEnable(
	TEXT("le.Companion.Enable"), 1,
	TEXT("1: every player gets an AI teammate when they spawn, 0: none."),
	ECVF_Default);

void ALEGameMode::SpawnCompanionFor(ALECharacter* Leader)
{
	if (!Leader || !bSpawnCompanions || CVarCompanionEnable.GetValueOnGameThread() == 0 || Leader->GetCompanion() || !DefaultPawnClass)
	{
		return;
	}
	UWorld* World = GetWorld();
	// Behind and to the right of the leader, on walkable ground.
	FVector Spot = Leader->GetActorLocation() - Leader->GetActorForwardVector() * 200.f + Leader->GetActorRightVector() * 120.f;
	if (const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
	{
		FNavLocation Out;
		if (Nav->ProjectPointToNavigation(Spot, Out, FVector(300.f, 300.f, 300.f)))
		{
			Spot = Out.Location + FVector(0.f, 0.f, Leader->GetSimpleCollisionHalfHeight());
		}
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	ALECharacter* Mate = World->SpawnActor<ALECharacter>(DefaultPawnClass, Spot, Leader->GetActorRotation(), Params);
	if (!Mate)
	{
		return;
	}
	if (AController* Auto = Mate->GetController())
	{
		Auto->UnPossess(); // the pawn class's default AI controller, if it auto-possessed
		Auto->Destroy();
	}
	Mate->SetCompanionLeader(Leader);
	Leader->SetCompanion(Mate);
	ALECompanionAIController* AI = World->SpawnActor<ALECompanionAIController>();
	AI->SetLeader(Leader);
	AI->Possess(Mate);
	UE_LOG(LogLastExitGame, Display, TEXT("[Server] AI teammate %s spawned for %s"), *Mate->GetName(), *Leader->GetName());
}

#if !UE_BUILD_SHIPPING
static FAutoConsoleCommandWithWorldAndArgs GLETestGather(TEXT("le.Test.Gather"), TEXT("Server: every player next to the host, 1.2 m apart, looking the same way."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const APlayerController* Host = World && World->GetAuthGameMode() ? World->GetFirstPlayerController() : nullptr;
		const APawn* Middle = Host ? Host->GetPawn() : nullptr;
		if (!Middle)
		{
			return;
		}
		const FRotator Flat(0.0, Host->GetControlRotation().Yaw, 0.0);
		int32 Place = 0;
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			APlayerController* PC = It->Get();
			if (PC && PC != Host && PC->GetPawn())
			{
				PC->GetPawn()->TeleportTo(Middle->GetActorLocation() + Flat.RotateVector(FVector(0.0, 120.0 * ++Place, 0.0)), Flat, false, true);
				PC->ClientSetRotation(Flat, true);
				UE_LOG(LogLastExitGame, Display, TEXT("[Server] gathered %s"), *PC->GetPawn()->GetName());
			}
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GLETestFinish(TEXT("le.Test.Finish"), TEXT("Server: ends the match at once; squad 0-3 has won."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ALEGameMode* GM = World ? World->GetAuthGameMode<ALEGameMode>() : nullptr)
		{
			GM->NotifyTeamExtracted(nullptr, Args.Num() ? static_cast<uint8>(FMath::Clamp(FCString::Atoi(*Args[0]), 0, 3)) : 0);
		}
	}));
#endif
