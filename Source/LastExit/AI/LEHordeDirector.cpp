#include "AI/LEHordeDirector.h"

#include "AI/LEZombieCharacter.h"
#include "Core/LETypes.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "NavigationSystem.h"
#include "Player/LECharacter.h"
#include "Player/LEVitalsComponent.h"
#include "TimerManager.h"

static TAutoConsoleVariable<int32> CVarZombiesEnable(
	TEXT("le.Zombies.Enable"), 1,
	TEXT("0: the horde director spawns no zombies (existing ones stay)."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarZombiesMax(
	TEXT("le.Zombies.Max"), -1,
	TEXT("Override of the horde director's MaxAlive (-1 = use the actor's value)."),
	ECVF_Default);

static ALEHordeDirector* FindDirector(UWorld* World)
{
	for (TActorIterator<ALEHordeDirector> It(World); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

static UWorld* FindServerWorld()
{
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		UWorld* World = Context.World();
		if (World && World->IsGameWorld() && World->GetNetMode() < NM_Client)
		{
			return World;
		}
	}
	return nullptr;
}

static FAutoConsoleCommand CmdZombiesSpawn(
	TEXT("le.Zombies.Spawn"),
	TEXT("le.Zombies.Spawn <count> [minRadius] [maxRadius]: server spawns zombies around the first player (ignores view)."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		UWorld* World = FindServerWorld();
		ALEHordeDirector* Director = World ? FindDirector(World) : nullptr;
		if (!Director)
		{
			UE_LOG(LogLastExitGame, Warning, TEXT("le.Zombies.Spawn: no server world with a horde director."));
			return;
		}
		const int32 Count = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 1;
		const float MinR = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 800.f;
		const float MaxR = Args.Num() > 2 ? FCString::Atof(*Args[2]) : 1500.f;
		FVector Center = FVector::ZeroVector;
		for (TActorIterator<ALECharacter> It(World); It; ++It)
		{
			Center = It->GetActorLocation();
			break;
		}
		const int32 Spawned = Director->SpawnNear(Center, Count, MinR, MaxR, true);
		UE_LOG(LogLastExitGame, Display, TEXT("[Server] le.Zombies.Spawn: %d of %d spawned around %s"), Spawned, Count, *Center.ToCompactString());
	}),
	ECVF_Cheat);

static FAutoConsoleCommand CmdZombiesKill(
	TEXT("le.Zombies.KillAll"),
	TEXT("Server kills every zombie."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		if (UWorld* World = FindServerWorld())
		{
			if (ALEHordeDirector* Director = FindDirector(World))
			{
				Director->KillAll();
			}
		}
	}),
	ECVF_Cheat);

ALEHordeDirector::ALEHordeDirector()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	SetCanBeDamaged(false);
	ZombieClass = ALEZombieCharacter::StaticClass();
}

void ALEHordeDirector::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority())
	{
		return;
	}
	StartTime = GetWorld()->GetTimeSeconds();
	// The nav mesh is generated at runtime (DefaultEngine.ini: RuntimeGeneration=Dynamic). A level that comes with
	// empty nav data (generated levels, PIE copies) has no tiles until something dirties it, so build it once here.
	if (UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		Nav->Build();
		UE_LOG(LogLastExitGame, Display, TEXT("[Server] Horde director: nav mesh build requested."));
	}
	GetWorldTimerManager().SetTimer(UpdateTimer, this, &ALEHordeDirector::Update, SpawnInterval, true, StartDelay);
}

void ALEHordeDirector::SetExtractionActive(bool bActive, const FVector& ZoneLocation)
{
	bExtraction = bActive;
	ExtractionLocation = ZoneLocation;
	UE_LOG(LogLastExitGame, Display, TEXT("[Server] Horde director: extraction pressure %s"), bActive ? TEXT("on") : TEXT("off"));
}

void ALEHordeDirector::GetLivingPlayerLocations(TArray<FVector>& OutLocations) const
{
	for (TActorIterator<ALECharacter> It(GetWorld()); It; ++It)
	{
		const ULEVitalsComponent* Vitals = It->FindComponentByClass<ULEVitalsComponent>();
		if (!Vitals || Vitals->GetHealth() > 0.f)
		{
			OutLocations.Add(It->GetActorLocation());
		}
	}
}

bool ALEHordeDirector::IsVisibleToAnyPlayer(const FVector& Location) const
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!Pawn)
		{
			continue;
		}
		FVector EyeLoc;
		FRotator EyeRot;
		Pawn->GetActorEyesViewPoint(EyeLoc, EyeRot);
		const FVector To = Location + FVector(0, 0, 80.f) - EyeLoc;
		if (FVector::DotProduct(To.GetSafeNormal(), EyeRot.Vector()) < 0.35f)
		{
			continue; // outside a ~70 degree half cone
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LEHordeVisibility), false, Pawn);
		if (!GetWorld()->LineTraceTestByChannel(EyeLoc, Location + FVector(0, 0, 80.f), ECC_Visibility, Params))
		{
			return true;
		}
	}
	return false;
}

bool ALEHordeDirector::FindSpawnPoint(const FVector& Center, float MinRadius, float MaxRadius, bool bIgnoreView, FVector& OutLocation) const
{
	const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Nav)
	{
		return false;
	}
	TArray<FVector> Players;
	GetLivingPlayerLocations(Players);
	for (int32 Attempt = 0; Attempt < 12; ++Attempt)
	{
		const float Angle = FMath::FRandRange(0.f, 2.f * PI);
		const float Radius = FMath::FRandRange(MinRadius, MaxRadius);
		const FVector Probe = Center + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.f);
		FNavLocation Point;
		if (!Nav->ProjectPointToNavigation(Probe, Point, FVector(300.f, 300.f, 1000.f)))
		{
			continue;
		}
		bool bTooClose = false;
		for (const FVector& P : Players)
		{
			bTooClose |= FVector::DistSquared(P, Point.Location) < FMath::Square(MinRadius * 0.8f);
		}
		if (bTooClose || (!bIgnoreView && IsVisibleToAnyPlayer(Point.Location)))
		{
			continue;
		}
		OutLocation = Point.Location + FVector(0, 0, 95.f);
		return true;
	}
	return false;
}

ALEZombieCharacter* ALEHordeDirector::SpawnZombie(const FVector& Location)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
	const FRotator Facing(0.f, FMath::FRandRange(-180.f, 180.f), 0.f);
	UClass* Class = ZombieClass ? ZombieClass.Get() : ALEZombieCharacter::StaticClass();
	ALEZombieCharacter* Zombie = GetWorld()->SpawnActor<ALEZombieCharacter>(Class, Location, Facing, Params);
	if (Zombie)
	{
		Zombie->SetZombieType(FMath::FRand() < RunnerChance ? ELEZombieType::Runner : ELEZombieType::Walker);
		Zombie->OnDied.AddDynamic(this, &ALEHordeDirector::HandleZombieDied);
		Alive.Add(Zombie);
	}
	return Zombie;
}

int32 ALEHordeDirector::SpawnNear(const FVector& Center, int32 Count, float MinRadius, float MaxRadius, bool bIgnoreView)
{
	int32 Spawned = 0;
	for (int32 i = 0; i < Count; ++i)
	{
		FVector Location;
		if (FindSpawnPoint(Center, MinRadius, MaxRadius, bIgnoreView, Location) && SpawnZombie(Location))
		{
			++Spawned;
		}
	}
	return Spawned;
}

void ALEHordeDirector::KillAll()
{
	for (ALEZombieCharacter* Zombie : TArray<TObjectPtr<ALEZombieCharacter>>(Alive))
	{
		if (IsValid(Zombie))
		{
			Zombie->Kill(nullptr);
		}
	}
	Alive.Reset();
}

void ALEHordeDirector::HandleZombieDied(ALEZombieCharacter* Zombie)
{
	Alive.Remove(Zombie);
}

void ALEHordeDirector::Update()
{
	Alive.RemoveAll([](const TObjectPtr<ALEZombieCharacter>& Z) { return !IsValid(Z) || Z->IsDead(); });

	TArray<FVector> Players;
	GetLivingPlayerLocations(Players);
	if (Players.Num() == 0)
	{
		return;
	}

	// Remove zombies far from every player (not visible to anyone): the population follows the players.
	for (int32 i = Alive.Num() - 1; i >= 0; --i)
	{
		ALEZombieCharacter* Zombie = Alive[i];
		bool bNear = false;
		for (const FVector& P : Players)
		{
			bNear |= FVector::DistSquared(P, Zombie->GetActorLocation()) < FMath::Square(DespawnDistance);
		}
		if (!bNear && !IsVisibleToAnyPlayer(Zombie->GetActorLocation()))
		{
			Alive.RemoveAt(i);
			Zombie->Destroy();
		}
	}

	if (CVarZombiesEnable.GetValueOnGameThread() == 0)
	{
		return;
	}
	const int32 MaxOverride = CVarZombiesMax.GetValueOnGameThread();
	const int32 Budget = FMath::RoundToInt((MaxOverride >= 0 ? MaxOverride : MaxAlive) * (bExtraction ? ExtractionPressure : 1.f));
	if (Alive.Num() >= Budget)
	{
		return;
	}

	// One or two per update: zombies trickle in instead of popping up in a crowd.
	const int32 ToSpawn = FMath::Min(Budget - Alive.Num(), bExtraction ? 2 : 1);
	for (int32 i = 0; i < ToSpawn; ++i)
	{
		const bool bAtZone = bExtraction && FMath::FRand() < 0.5f;
		const FVector Center = bAtZone ? ExtractionLocation : Players[FMath::RandRange(0, Players.Num() - 1)];
		FVector Location;
		if (FindSpawnPoint(Center, SpawnRadiusMin, SpawnRadiusMax, false, Location))
		{
			SpawnZombie(Location);
		}
		else if (!bWarnedNoNavMesh && !FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
		{
			bWarnedNoNavMesh = true;
			UE_LOG(LogLastExitGame, Warning, TEXT("Horde director: no navigation system / nav mesh in this level, zombies cannot spawn."));
		}
	}
}

ALEZombieCharacter* ALEHordeDirector::SpawnZombieAt(const FVector& Location, bool bRunner)
{
	FVector Spawn = Location;
	if (const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		FNavLocation Point;
		if (Nav->ProjectPointToNavigation(Location, Point, FVector(200.f, 200.f, 500.f)))
		{
			Spawn = Point.Location + FVector(0, 0, 95.f);
		}
	}
	ALEZombieCharacter* Zombie = SpawnZombie(Spawn);
	if (Zombie)
	{
		Zombie->SetZombieType(bRunner ? ELEZombieType::Runner : ELEZombieType::Walker);
	}
	return Zombie;
}
