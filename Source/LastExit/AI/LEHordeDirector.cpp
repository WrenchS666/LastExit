#include "AI/LEHordeDirector.h"

#include "AI/LEZombieAIController.h"
#include "AI/LEZombieCharacter.h"
#include "AI/LEZombieSpawnZone.h"
#include "AI/LEZombieSubsystem.h"
#include "Core/LEGameState.h"
#include "Core/LETeamSpawnPoint.h"
#include "Core/LETypes.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "NavigationData.h"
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
	TEXT("Override of the horde director's MaxActive (-1 = use the actor's value)."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarZombiesZones(
	TEXT("le.Zombies.Zones"), 1,
	TEXT("0: population zones spawn nothing (ambient roamers and the extraction horde still do)."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarZombiesAmbient(
	TEXT("le.Zombies.Ambient"), -1,
	TEXT("Override of the director's AmbientMax (-1 = use the actor's value)."),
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

static FAutoConsoleCommand CmdZombiesStats(
	TEXT("le.Zombies.Stats"),
	TEXT("Logs the horde director's counters and the population of every zone."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		if (UWorld* World = FindServerWorld())
		{
			if (ALEHordeDirector* Director = FindDirector(World))
			{
				UE_LOG(LogLastExitGame, Display, TEXT("[Server] %s\n%s"), *Director->GetStats(), *ULEZombieStatics::DescribePopulation(World));
			}
		}
	}),
	ECVF_Default);

static FAutoConsoleCommand CmdZombiesSurge(
	TEXT("le.Zombies.Surge"),
	TEXT("Server: starts the next surge of the horde at once. le.Zombies.Surge gas: one that brings gas, with its warning."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		if (UWorld* World = FindServerWorld())
		{
			if (ALEHordeDirector* Director = FindDirector(World)) { Director->CallSurge(false, Args.Num() > 0); }
		}
	}),
	ECVF_Cheat);

#if !UE_BUILD_SHIPPING
static FAutoConsoleCommand CmdZombiesPlace(
	TEXT("le.Zombies.Place"),
	TEXT("Server: one zombie in front of the first player, facing them: le.Zombies.Place <cm ahead> [cm to the right] [1: runner]."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		UWorld* World = FindServerWorld();
		ALEHordeDirector* Director = World ? FindDirector(World) : nullptr;
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (const APawn* Me = PC ? PC->GetPawn() : nullptr; Me && Director)
		{
			const FRotator Flat(0.0, PC->GetControlRotation().Yaw, 0.0);
			const FVector Spot = Me->GetActorLocation() + Flat.RotateVector(FVector(Args.Num() > 0 ? FCString::Atof(*Args[0]) : 300.f, Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.f, 0.f));
			if (ALEZombieCharacter* Zombie = Director->SpawnZombieAt(Spot, Args.Num() > 2 && FCString::Atoi(*Args[2]) != 0))
			{
				Zombie->SetActorRotation(FRotator(0.0, Flat.Yaw + 180.0, 0.0));
			}
		}
	}), ECVF_Cheat);

static FAutoConsoleCommandWithWorldAndArgs CmdZombiesHit(
	TEXT("le.Zombies.Hit"),
	TEXT("Server: the zombie nearest to the player is shot: le.Zombies.Hit <region 1-8, see ELEHitRegion> [degrees the shot travels, 180 = from its front] [seconds on the ground] [damage: a real bullet instead of a knockdown]."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		const APawn* Me = PC ? PC->GetPawn() : nullptr;
		ALEZombieCharacter* Best = nullptr;
		for (TActorIterator<ALEZombieCharacter> It(World); Me && It; ++It)
		{
			if (!It->IsDead() && (!Best || Me->GetSquaredDistanceTo(*It) < Me->GetSquaredDistanceTo(Best)))
			{
				Best = *It;
			}
		}
		if (Best)
		{
			const ELEHitRegion Region = static_cast<ELEHitRegion>(FMath::Clamp(Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 2, 0, 8));
			const FVector Travel = FRotator(0.0, Best->GetActorRotation().Yaw + (Args.Num() > 1 ? FCString::Atof(*Args[1]) : 180.f), 0.0).Vector();
			if (Args.Num() > 3 && FCString::Atof(*Args[3]) > 0.f)
			{
				// As a bullet of that damage would.
				static const TCHAR* Bones[] = { TEXT("Spine"), TEXT("Head"), TEXT("Spine2"), TEXT("Spine"), TEXT("LeftArm"), TEXT("RightArm"), TEXT("LeftLeg"), TEXT("RightLeg"), TEXT("Spine") };
				FPointDamageEvent Hit;
				Hit.Damage = FCString::Atof(*Args[3]);
				Hit.ShotDirection = Travel;
				for (int32 i = 0; i < Best->GetMesh()->GetNumBones(); ++i)
				{
					const FName Bone = Best->GetMesh()->GetBoneName(i);
					if (Bone.ToString().EndsWith(Bones[static_cast<int32>(Region)])) { Hit.HitInfo.BoneName = Bone; break; }
				}
				Hit.HitInfo.ImpactPoint = Best->GetMesh()->GetBoneLocation(Hit.HitInfo.BoneName) - Travel * 10.0;
				Best->TakeDamage(Hit.Damage, Hit, PC->GetPawn()->GetController(), PC->GetPawn());
				Best->Strike(Hit.HitInfo.BoneName, Hit.HitInfo.ImpactPoint, Travel);
				UE_LOG(LogLastExitGame, Display, TEXT("[Server] test shot at %s: health %.0f balance %.0f %s"), *Best->GetName(), Best->GetHealth(), Best->GetBalance(), *Best->GetLastHitReactDescription());
				return;
			}
			const bool bDown = Best->Stun(Travel, Args.Num() > 2 ? FCString::Atof(*Args[2]) : 1.f, nullptr, Region);
			UE_LOG(LogLastExitGame, Display, TEXT("[Server] test hit on %s: %s %s"), *Best->GetName(), bDown ? TEXT("down") : TEXT("no"), *Best->GetLastHitReactDescription());
		}
	}), ECVF_Cheat);
#endif

ALEHordeDirector::ALEHordeDirector()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	SetCanBeDamaged(false);
	ZombieClass = ALEZombieCharacter::StaticClass();

	// Denser where the fiction says the dead gathered (streets, plaza, shanty), sparse on roofs.
	AreaDensity.Add(ELEZoneArea::Street, 1.f);
	AreaDensity.Add(ELEZoneArea::Intersection, 1.f);
	AreaDensity.Add(ELEZoneArea::Alley, 1.f);
	AreaDensity.Add(ELEZoneArea::Apartment, 0.8f);
	AreaDensity.Add(ELEZoneArea::Shop, 1.f);
	AreaDensity.Add(ELEZoneArea::Industrial, 1.f);
	AreaDensity.Add(ELEZoneArea::Yard, 1.f);
	AreaDensity.Add(ELEZoneArea::Parking, 1.f);
	AreaDensity.Add(ELEZoneArea::Rooftop, 0.6f);
	AreaDensity.Add(ELEZoneArea::Shanty, 1.f);
	AreaDensity.Add(ELEZoneArea::Plaza, 1.f);
	AreaDensity.Add(ELEZoneArea::Guard, 1.f);
}

void ALEHordeDirector::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority())
	{
		return;
	}
	Rng.Initialize(static_cast<int32>(FPlatformTime::Cycles()));
	StartTime = GetWorld()->GetTimeSeconds();
	for (TActorIterator<ALETeamSpawnPoint> It(GetWorld()); It; ++It)
	{
		TeamSpawns.Add(It->GetActorLocation());
	}
	// The nav mesh is generated at runtime (DefaultEngine.ini: RuntimeGeneration=Dynamic). A level that comes with
	// empty nav data (generated levels, PIE copies) has no tiles until something dirties it, so build it once here.
	if (UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		Nav->Build();
		NavRequestTime = FPlatformTime::Seconds();
		UE_LOG(LogLastExitGame, Display, TEXT("[Server] Horde director: nav mesh build requested."));
	}
	InitZones();
	GetWorldTimerManager().SetTimer(UpdateTimer, this, &ALEHordeDirector::Update, UpdateInterval, true, StartDelay);
}

void ALEHordeDirector::InitZones()
{
	Zones.Reset();
	int32 Total = 0;
	TMap<ELEZoneArea, int32> ByArea;
	for (TActorIterator<ALEZombieSpawnZone> It(GetWorld()); It; ++It)
	{
		ALEZombieSpawnZone* Zone = *It;
		// A zone overlapping a team spawn would start a team in a fight: its residents stay away.
		bool bNearSpawn = false;
		for (const FVector& S : TeamSpawns)
		{
			bNearSpawn |= Zone->DistanceTo(S) < TeamSpawnSafeRadius;
		}
		const float* Density = AreaDensity.Find(Zone->Area);
		Zone->InitPopulation(bNearSpawn ? 0.f : PopulationScale * (Density ? *Density : 1.f), Rng.RandHelper(INT32_MAX));
		Zone->RespawnDelay *= RespawnDelayScale;
		if (Zone->MaxRespawns > 0)
		{
			Zone->MaxRespawns = FMath::FloorToInt(Zone->MaxRespawns * RespawnCountScale);
		}
		Zones.Add(Zone);
		Total += Zone->GetPopulationAtStart();
		ByArea.FindOrAdd(Zone->Area) += Zone->GetPopulationAtStart();
	}
	FString Areas;
	for (const TPair<ELEZoneArea, int32>& P : ByArea)
	{
		Areas += FString::Printf(TEXT(" %s=%d"), *StaticEnum<ELEZoneArea>()->GetNameStringByValue(static_cast<int64>(P.Key)), P.Value);
	}
	bZonesInitialised = true;
	UE_LOG(LogLastExitGame, Display, TEXT("[Server] Horde director: %d zones, resident population %d (%s), max active %d"),
		Zones.Num(), Total, *Areas, MaxActive);
}

void ALEHordeDirector::SetExtractionActive(bool bActive, const FVector& ZoneLocation)
{
	bExtraction = bActive;
	ExtractionLocation = ZoneLocation;
	UE_LOG(LogLastExitGame, Display, TEXT("[Server] Horde director: extraction pressure %s (budget %d)"), bActive ? TEXT("on") : TEXT("off"), GetBudget());
}

int32 ALEHordeDirector::GetBudget() const
{
	const int32 MaxOverride = CVarZombiesMax.GetValueOnGameThread();
	const int32 Base = MaxOverride >= 0 ? MaxOverride : FMath::Min(MaxActive, BaseActive + ActivePerPlayer * LivingPlayers);
	return FMath::RoundToInt(Base * (bExtraction ? ExtractionPressure : 1.f));
}

void ALEHordeDirector::GetPlayers(TArray<FPlayerView>& Out) const
{
	for (TActorIterator<ALECharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsDowned())
		{
			continue;
		}
		FPlayerView View;
		View.Pawn = *It;
		View.Location = It->GetActorLocation();
		FRotator EyeRot;
		It->GetActorEyesViewPoint(View.EyeLocation, EyeRot);
		View.EyeDirection = EyeRot.Vector();
		Out.Add(View);
	}
}

bool ALEHordeDirector::IsVisibleToAnyPlayer(const FVector& Location, const TArray<FPlayerView>& Players) const
{
	const FVector Chest = Location + FVector(0.f, 0.f, 60.f);
	for (const FPlayerView& P : Players)
	{
		const FVector To = Chest - P.EyeLocation;
		if (FVector::DotProduct(To.GetSafeNormal(), P.EyeDirection) < 0.3f)
		{
			continue; // outside a ~73 degree half cone (wider than the camera's: covers quick turns)
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LEHordeVisibility), false, P.Pawn);
		if (!GetWorld()->LineTraceTestByChannel(P.EyeLocation, Chest, ECC_Visibility, Params))
		{
			return true;
		}
	}
	return false;
}

bool ALEHordeDirector::IsSpawnPointAllowed(const FVector& Location, const TArray<FPlayerView>& Players, bool bIgnoreView)
{
	for (const FPlayerView& P : Players)
	{
		if (FVector::DistSquared(P.Location, Location) < FMath::Square(MinSpawnDistance))
		{
			++StatRejectedClose;
			return false;
		}
	}
	for (const FVector& S : TeamSpawns)
	{
		if (FVector::DistSquared2D(S, Location) < FMath::Square(TeamSpawnSafeRadius))
		{
			++StatRejectedClose;
			return false;
		}
	}
	if (!bIgnoreView && IsVisibleToAnyPlayer(Location, Players))
	{
		++StatRejectedView;
		return false;
	}
	return true;
}

bool ALEHordeDirector::FindPointNear(const FVector& Center, float Radius, FVector& OutLocation) const
{
	const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Nav)
	{
		return false;
	}
	const FCollisionShape Capsule = FCollisionShape::MakeCapsule(40.f, 90.f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LEHordePackPoint), false);
	for (int32 Attempt = 0; Attempt < 6; ++Attempt)
	{
		FNavLocation Point;
		if (!Nav->GetRandomReachablePointInRadius(Center - FVector(0.f, 0.f, 96.f), Radius, Point))
		{
			continue;
		}
		if (FMath::Abs(Point.Location.Z - (Center.Z - 96.f)) > 150.f)
		{
			continue; // same floor as the leader
		}
		const FVector Spot = Point.Location + FVector(0.f, 0.f, 96.f);
		if (!GetWorld()->OverlapBlockingTestByChannel(Spot, FQuat::Identity, ECC_Pawn, Capsule, Params))
		{
			OutLocation = Spot;
			return true;
		}
	}
	return false;
}

bool ALEHordeDirector::FindAmbientSpawnPoint(const FVector& Center, float MinRadius, float MaxRadius, bool bIgnoreView, const TArray<FPlayerView>& Players, FVector& OutLocation)
{
	const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Nav)
	{
		return false;
	}
	const FCollisionShape Capsule = FCollisionShape::MakeCapsule(40.f, 90.f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LEHordeAmbientPoint), false);
	// Closed houses have walkable floors too, and whoever starts in there never gets out: a place counts only when
	// one can walk there from where a team starts, which is always outside.
	const ANavigationData* Ground = Nav->GetDefaultNavDataInstance();
	FNavLocation Outside;
	bool bOutside = false;
	for (TActorIterator<ALETeamSpawnPoint> It(GetWorld()); Ground && !bOutside && It; ++It)
	{
		bOutside = Nav->ProjectPointToNavigation(It->GetActorLocation(), Outside, FVector(300.f, 300.f, 400.f));
	}
	for (int32 Attempt = 0; Attempt < 10; ++Attempt)
	{
		const float Angle = Rng.FRandRange(0.f, 2.f * PI);
		const float Radius = Rng.FRandRange(MinRadius, MaxRadius);
		const FVector Probe = Center + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.f);
		FNavLocation Point;
		// Ground level only (roamers walk the streets): small vertical extent around the probe height.
		if (!Nav->ProjectPointToNavigation(Probe, Point, FVector(300.f, 300.f, 250.f)))
		{
			continue;
		}
		const FVector Spot = Point.Location + FVector(0.f, 0.f, 96.f);
		if (GetWorld()->OverlapBlockingTestByChannel(Spot, FQuat::Identity, ECC_Pawn, Capsule, Params))
		{
			continue;
		}
		if (bOutside && !Nav->TestPathSync(FPathFindingQuery(nullptr, *Ground, Outside.Location, Point.Location), EPathFindingMode::Hierarchical))
		{
			continue;
		}
		const float SavedMin = MinSpawnDistance;
		MinSpawnDistance = FMath::Min(MinSpawnDistance, MinRadius * 0.8f);
		const bool bAllowed = IsSpawnPointAllowed(Spot, Players, bIgnoreView);
		MinSpawnDistance = SavedMin;
		if (bAllowed)
		{
			OutLocation = Spot;
			return true;
		}
	}
	++StatNoPoint;
	return false;
}

ALEZombieCharacter* ALEHordeDirector::SpawnZombie(const FVector& Location, bool bRunner)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
	const FRotator Facing(0.f, Rng.FRandRange(-180.f, 180.f), 0.f);
	UClass* Class = ZombieClass ? ZombieClass.Get() : ALEZombieCharacter::StaticClass();
	ALEZombieCharacter* Zombie = GetWorld()->SpawnActor<ALEZombieCharacter>(Class, Location, Facing, Params);
	if (Zombie)
	{
		Zombie->SetZombieType(bRunner ? ELEZombieType::Runner : ELEZombieType::Walker);
		Zombie->OnDied.AddDynamic(this, &ALEHordeDirector::HandleZombieDied);
	}
	return Zombie;
}

bool ALEHordeDirector::SpawnPackInZone(ALEZombieSpawnZone* Zone, const TArray<FPlayerView>& Players, int32& InOutBudget)
{
	FVector Location;
	if (!Zone->FindSpawnPoint(Rng, Location) )
	{
		++StatNoPoint;
		return false;
	}
	if (!IsSpawnPointAllowed(Location, Players, false))
	{
		return false;
	}
	if (!Zone->TakeFromPool())
	{
		return false;
	}
	const ELEZombieBehavior Behavior = Zone->Behaviors.Pick(Rng);
	const float RunnerShare = Zone->RunnerChance >= 0.f ? Zone->RunnerChance : RunnerChance;
	const float Leash = Zone->GetLeashRadius();
	// Groups: a leader plus followers taken from the same head count, on the same floor around it.
	int32 PackSize = 1;
	if (Behavior == ELEZombieBehavior::Group)
	{
		PackSize = Rng.RandRange(FMath::Max(Zone->GroupSizeMin, 2), FMath::Max(Zone->GroupSizeMax, 2));
	}
	ALEZombieCharacter* Leader = nullptr;
	for (int32 i = 0; i < PackSize && InOutBudget > 0; ++i)
	{
		FVector Spot = Location;
		if (i > 0)
		{
			if (!Zone->TakeFromPool())
			{
				break;
			}
			if (!FindPointNear(Location, 320.f, Spot))
			{
				Zone->PutBack();
				break;
			}
		}
		ALEZombieCharacter* Zombie = SpawnZombie(Spot, Rng.FRand() < RunnerShare);
		if (!Zombie)
		{
			Zone->PutBack();
			continue;
		}
		if (!Leader)
		{
			Leader = Zombie;
		}
		Zombie->SetSpawnInfo(Zone, Behavior, Spot, Leash, Behavior == ELEZombieBehavior::Group ? Leader : nullptr);
		uint8 Feeding = 0;
		if (Behavior == ELEZombieBehavior::Idler)
		{
			// Feeding zombies crouch over bodies by cars, in streets and alleys; a few elsewhere.
			const bool bOutdoor = Zone->Area == ELEZoneArea::Parking || Zone->Area == ELEZoneArea::Street || Zone->Area == ELEZoneArea::Alley
				|| Zone->Area == ELEZoneArea::Plaza || Zone->Area == ELEZoneArea::Shanty;
			if (Rng.FRand() < (bOutdoor ? 0.5f : 0.25f))
			{
				Feeding = static_cast<uint8>(Rng.RandRange(1, 2));
			}
		}
		if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(Zombie->GetController()))
		{
			AI->ApplyBehavior(Feeding);
		}
		Zone->AddActive(Zombie);
		FTracked T;
		T.Zombie = Zombie;
		T.Zone = Zone;
		Tracked.Add(T);
		++StatSpawnedZone;
		--InOutBudget;
	}
	return Leader != nullptr;
}

int32 ALEHordeDirector::SpawnFromZones(const TArray<FPlayerView>& Players, int32 Budget)
{
	const double Now = GetWorld()->GetTimeSeconds();
	TArray<TPair<float, ALEZombieSpawnZone*>> Candidates;
	for (ALEZombieSpawnZone* Zone : Zones)
	{
		if (!IsValid(Zone))
		{
			continue;
		}
		Zone->UpdateRespawns(Now);
		float Nearest = TNumericLimits<float>::Max();
		for (const FPlayerView& P : Players)
		{
			Nearest = FMath::Min(Nearest, Zone->DistanceTo(P.Location));
		}
		if (Nearest <= ActivationDistance)
		{
			Zone->LastNearTime = Now;
			if (Zone->GetVirtualCount() > 0 && Zone->GetActiveCount() < Zone->GetEffectiveMax())
			{
				Candidates.Add(TPair<float, ALEZombieSpawnZone*>(Nearest, Zone));
			}
		}
	}
	// Nearest zones first: what the players are about to walk into gets populated before the far edge.
	Candidates.Sort([](const TPair<float, ALEZombieSpawnZone*>& A, const TPair<float, ALEZombieSpawnZone*>& B) { return A.Key < B.Key; });
	int32 Spawned = 0;
	int32 Left = FMath::Min(Budget, SpawnsPerUpdate);
	for (const TPair<float, ALEZombieSpawnZone*>& C : Candidates)
	{
		if (Left <= 0)
		{
			break;
		}
		const int32 Before = Left;
		SpawnPackInZone(C.Value, Players, Left);
		Spawned += Before - Left;
	}
	return Spawned;
}

int32 ALEHordeDirector::SpawnAmbient(const TArray<FPlayerView>& Players, int32 Budget)
{
	int32 Spawned = 0;
	const int32 AmbientOverride = CVarZombiesAmbient.GetValueOnGameThread();
	const int32 AmbientLimit = AmbientOverride >= 0 ? AmbientOverride : AmbientMax;
	// Roamers between the zones.
	if (Budget > 0 && CountTracked(false, false) < AmbientLimit)
	{
		const FVector Center = Players[Rng.RandRange(0, Players.Num() - 1)].Location;
		FVector Location;
		if (FindAmbientSpawnPoint(Center, SpawnRadiusMin, SpawnRadiusMax, false, Players, Location))
		{
			if (ALEZombieCharacter* Zombie = SpawnZombie(Location, Rng.FRand() < RunnerChance))
			{
				Zombie->SetSpawnInfo(nullptr, ELEZombieBehavior::Wanderer, Location, 2500.f, nullptr);
				if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(Zombie->GetController()))
				{
					AI->ApplyBehavior(0);
				}
				FTracked T;
				T.Zombie = Zombie;
				Tracked.Add(T);
				++StatSpawnedAmbient;
				++Spawned;
				--Budget;
			}
		}
	}
	// Extraction horde: converges on the zone (investigators drift towards the helicopter noise).
	if (bExtraction)
	{
		for (int32 i = 0; i < 2 && Budget > 0 && CountTracked(false, true) < ExtractionHordeMax; ++i)
		{
			FVector Location;
			if (FindAmbientSpawnPoint(ExtractionLocation, 3000.f, 6000.f, false, Players, Location))
			{
				if (ALEZombieCharacter* Zombie = SpawnZombie(Location, Rng.FRand() < RunnerChance * 1.5f))
				{
					Zombie->SetSpawnInfo(nullptr, ELEZombieBehavior::Investigator, ExtractionLocation, 1500.f, nullptr);
					if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(Zombie->GetController()))
					{
						AI->ApplyBehavior(0);
					}
					FTracked T;
					T.Zombie = Zombie;
					T.bHorde = true;
					Tracked.Add(T);
					++StatSpawnedHorde;
					++Spawned;
					--Budget;
				}
			}
		}
	}
	return Spawned;
}

int32 ALEHordeDirector::CountTracked(bool bZoneZombies, bool bHorde) const
{
	int32 Count = 0;
	for (const FTracked& T : Tracked)
	{
		const bool bIsZone = T.Zone.IsValid();
		if (bZoneZombies ? bIsZone : (!bIsZone && T.bHorde == bHorde))
		{
			++Count;
		}
	}
	return Count;
}

void ALEHordeDirector::UpdateLODAndDespawn(const TArray<FPlayerView>& Players)
{
	FMemory::Memzero(LODCount, sizeof(LODCount));
	for (int32 i = Tracked.Num() - 1; i >= 0; --i)
	{
		ALEZombieCharacter* Zombie = Tracked[i].Zombie.Get();
		if (!IsValid(Zombie) || Zombie->IsDead())
		{
			Tracked.RemoveAtSwap(i);
			continue;
		}
		const FVector Loc = Zombie->GetActorLocation();
		float Nearest = TNumericLimits<float>::Max();
		for (const FPlayerView& P : Players)
		{
			Nearest = FMath::Min(Nearest, static_cast<float>(FVector::Dist(P.Location, Loc)));
		}
		const ALEZombieAIController* AI = Cast<ALEZombieAIController>(Zombie->GetController());
		const bool bCombat = AI && AI->IsInCombat();
		// Left over from a surge: gone as soon as nobody looks.
		if (Tracked[i].bHorde && SurgePhase != 2 && !bExtraction && !bScenario && Nearest > 1800.f && (!bCombat || Nearest > 3500.f) && !IsVisibleToAnyPlayer(Loc, Players))
		{
			Tracked.RemoveAtSwap(i);
			Zombie->Destroy();
			++StatDespawned;
			continue;
		}

		// Back into the zone's head count (or gone, for roamers) once everyone has left and nobody sees it.
		const float DespawnAt = Tracked[i].Zone.IsValid() ? DeactivationDistance : FMath::Max(DeactivationDistance, SpawnRadiusMax * 1.8f);
		if (!bScenario && !bCombat && Nearest > DespawnAt && !IsVisibleToAnyPlayer(Loc, Players))
		{
			if (ALEZombieSpawnZone* Zone = Tracked[i].Zone.Get())
			{
				Zone->ReturnToPool(Zombie);
			}
			Tracked.RemoveAtSwap(i);
			Zombie->Destroy();
			++StatDespawned;
			continue;
		}

		ELEZombieLOD LOD = ELEZombieLOD::Dormant;
		if (bCombat || Nearest < LODNearDistance) { LOD = ELEZombieLOD::Near; }
		else if (Nearest < LODMidDistance) { LOD = ELEZombieLOD::Mid; }
		else if (Nearest < LODFarDistance) { LOD = ELEZombieLOD::Far; }
		Zombie->SetLOD(LOD);
		++LODCount[static_cast<int32>(LOD)];
	}
}

void ALEHordeDirector::Update()
{
	FLEZombieCost& Cost = FLEZombieCost::Get();
	FLEZombieCostScope Scope(Cost.DirectorSeconds);
	++Cost.DirectorUpdates;

	UWorld* World = GetWorld();
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!bNavReady)
	{
		if (!Nav)
		{
			if (!bWarnedNoNavMesh)
			{
				bWarnedNoNavMesh = true;
				UE_LOG(LogLastExitGame, Warning, TEXT("Horde director: no navigation system / nav mesh in this level, zombies cannot spawn."));
			}
			return;
		}
		if (Nav->IsNavigationBuildInProgress())
		{
			return; // spawn checks project onto the nav mesh: wait for the first build
		}
		bNavReady = true;
		NavReadyTime = FPlatformTime::Seconds() - NavRequestTime;
		UE_LOG(LogLastExitGame, Display, TEXT("[Server] Horde director: nav mesh ready after %.1f s"), NavReadyTime);
	}

	TArray<FPlayerView> Players;
	GetPlayers(Players);
	LivingPlayers = Players.Num();
	UpdateLODAndDespawn(Players);
	if (Players.Num() == 0 || bScenario || CVarZombiesEnable.GetValueOnGameThread() == 0)
	{
		return;
	}
	UpdateSurge(Players);
	// The horde comes on top of the residents.
	int32 Budget = FMath::Min(GetBudget() - (Tracked.Num() - CountTracked(false, true)), HardMax - Tracked.Num());
	if (Budget <= 0)
	{
		return;
	}
	if (bUseZones && CVarZombiesZones.GetValueOnGameThread() != 0)
	{
		Budget -= SpawnFromZones(Players, Budget);
	}
	SpawnAmbient(Players, Budget);
}

void ALEHordeDirector::SetSurgePhase(uint8 Phase, float Seconds)
{
	SurgePhase = Phase;
	SurgePhaseEnd = GetWorld()->GetTimeSeconds() + Seconds;
	if (ALEGameState* GS = GetWorld()->GetGameState<ALEGameState>())
	{
		GS->SetSurge(Phase, static_cast<uint8>(FMath::Min(SurgeWave, 255)), Seconds);
	}
	UE_LOG(LogLastExitGame, Display, TEXT("[Server] Horde: %s, wave %d, %.0f s"), Phase == 0 ? TEXT("calm") : Phase == 1 ? TEXT("warning") : TEXT("surge"), SurgeWave, Seconds);
}

void ALEHordeDirector::CallSurge(bool bWarn, bool bGas)
{
	if (SurgePhase == 0)
	{
		SurgePhaseEnd = GetWorld()->GetTimeSeconds();
		if (!bWarn)
		{
			SurgeWave += bGas && !ALEGameState::IsGasWave(SurgeWave + 1) ? 2 : 1;
			SetSurgePhase(1, bGas ? GasWarning : 0.f);
		}
	}
}

void ALEHordeDirector::UpdateSurge(const TArray<FPlayerView>& Players)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const ALEGameState* GS = GetWorld()->GetGameState<ALEGameState>();
	const ELEMatchPhase Match = GS ? GS->GetMatchPhase() : ELEMatchPhase::WaitingForPlayers;
	if (!bSurges || (Match != ELEMatchPhase::InProgress && Match != ELEMatchPhase::ExtractionAvailable && Match != ELEMatchPhase::ExtractionInProgress))
	{
		return;
	}
	if (SurgePhaseEnd < 0.0)
	{
		KnownPower = GS->GetPowerRunning();
		SetSurgePhase(0, FirstSurge);
	}
	// The noise of a generator is heard all over the place.
	if (GS->GetPowerRunning() > KnownPower)
	{
		CallSurge(true);
	}
	KnownPower = GS->GetPowerRunning();
	if (SurgePhase == 0 && Now >= SurgePhaseEnd)
	{
		++SurgeWave;
		SetSurgePhase(1, ALEGameState::IsGasWave(SurgeWave) ? GasWarning : SurgeWarning);
	}
	else if (SurgePhase == 1 && Now >= SurgePhaseEnd)
	{
		SurgeLeft = FMath::RoundToInt(FMath::Min<float>(SurgeMax, SurgeSize.X + SurgeSize.Y * Players.Num() + SurgeSize.Z * (SurgeWave - 1)) * SurgeScale);
		SetSurgePhase(2, SurgeDuration);
	}
	else if (SurgePhase == 2 && Now >= SurgePhaseEnd)
	{
		EndSurge(Players);
		SetSurgePhase(0, FMath::Max(CalmTimeStepMin.Z, CalmTimeStepMin.X - CalmTimeStepMin.Y * SurgeWave));
	}
	if (SurgePhase != 2)
	{
		return;
	}
	UpdateGas();
	SpawnSurgePack(Players);
	// The horde knows where the living are: whoever of it has nothing to do is sent after the nearest one.
	if (Now >= NextDrive)
	{
		NextDrive = Now + 1.5;
		for (const FTracked& T : Tracked)
		{
			ALEZombieCharacter* Zombie = T.bHorde ? T.Zombie.Get() : nullptr;
			ALEZombieAIController* AI = Zombie ? Cast<ALEZombieAIController>(Zombie->GetController()) : nullptr;
			if (!AI || AI->GetTarget())
			{
				continue;
			}
			const FPlayerView* Best = nullptr;
			double Shortest = TNumericLimits<double>::Max();
			for (const FPlayerView& P : Players)
			{
				const double D = FVector::DistSquared(P.Location, Zombie->GetActorLocation());
				if (D < Shortest) { Shortest = D; Best = &P; }
			}
			if (Best)
			{
				AI->NotifyAlerted(const_cast<AActor*>(Best->Pawn), Best->Location);
			}
		}
	}
}

void ALEHordeDirector::UpdateGas()
{
	const ALEGameState* GS = GetWorld()->GetGameState<ALEGameState>();
	const double Now = GetWorld()->GetTimeSeconds();
	if (!GS || !GS->IsGasHere() || Now < NextGas)
	{
		return;
	}
	NextGas = Now + 1.0;
	for (TActorIterator<ALECharacter> It(GetWorld()); It; ++It)
	{
		// Players only: the AI teammate cannot decide to climb. Whoever is down already is not killed by it.
		ALECharacter* Player = *It;
		ULEVitalsComponent* Vitals = Player->IsPlayerControlled() && !Player->IsIncapacitated() ? Player->GetVitals() : nullptr;
		if (Vitals && GS->IsInGas(Player->GetActorLocation() - FVector(0.0, 0.0, Player->GetSimpleCollisionHalfHeight())))
		{
			Vitals->ApplyDamage(GasDamage);
		}
	}
}

void ALEHordeDirector::SpawnSurgePack(const TArray<FPlayerView>& Players)
{
	if (SurgeLeft <= 0 || Tracked.Num() >= HardMax)
	{
		return;
	}
	const FPlayerView& Prey = Players[Rng.RandRange(0, Players.Num() - 1)]; // every squad gets its share
	const float SavedMin = MinSpawnDistance, SavedSafe = TeamSpawnSafeRadius;
	MinSpawnDistance = 1900.f;
	TeamSpawnSafeRadius = 0.f;
	FVector Lead;
	bool bFound = false;
	for (int32 Try = 0; Try < 4 && !bFound; ++Try)
	{
		// The dead come along the streets, also when the living are up on a roof.
		const FVector Around(Prey.Location.X, Prey.Location.Y, Try < 2 ? Prey.Location.Z : 100.0);
		bFound = FindAmbientSpawnPoint(Around, 2000.f, 4200.f, false, Players, Lead);
	}
	MinSpawnDistance = SavedMin;
	TeamSpawnSafeRadius = SavedSafe;
	if (!bFound)
	{
		return;
	}
	const float Runners = FMath::Min(0.5f, RunnerChance + 0.05f * SurgeWave);
	const int32 Pack = FMath::Min3(Rng.RandRange(2, 3), SurgeLeft, HardMax - Tracked.Num());
	for (int32 i = 0; i < Pack; ++i)
	{
		FVector Spot = Lead;
		if (i > 0 && !FindPointNear(Lead, 380.f, Spot))
		{
			continue;
		}
		ALEZombieCharacter* Zombie = SpawnZombie(Spot, Rng.FRand() < Runners);
		if (!Zombie)
		{
			continue;
		}
		Zombie->SetSpawnInfo(nullptr, ELEZombieBehavior::Investigator, Prey.Location, 2500.f, nullptr);
		Zombie->SetHordeMember(true);
		if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(Zombie->GetController()))
		{
			AI->ApplyBehavior(0);
			AI->NotifyAlerted(const_cast<AActor*>(Prey.Pawn), Prey.Location);
		}
		FTracked T;
		T.Zombie = Zombie;
		T.bHorde = true;
		Tracked.Add(T);
		++StatSpawnedHorde;
		--SurgeLeft;
	}
}

void ALEHordeDirector::EndSurge(const TArray<FPlayerView>& Players)
{
	SurgeLeft = 0;
	for (const FTracked& T : Tracked)
	{
		ALEZombieCharacter* Zombie = T.bHorde ? T.Zombie.Get() : nullptr;
		if (!Zombie || bExtraction)
		{
			continue;
		}
		Zombie->SetHordeMember(false);
		float Nearest = TNumericLimits<float>::Max();
		for (const FPlayerView& P : Players)
		{
			Nearest = FMath::Min(Nearest, static_cast<float>(FVector::Dist(P.Location, Zombie->GetActorLocation())));
		}
		if (ALEZombieAIController* AI = Nearest > 800.f && !Zombie->IsKnockedDown() ? Cast<ALEZombieAIController>(Zombie->GetController()) : nullptr)
		{
			AI->NotifyStunned(2.f); // it forgets what it was after
		}
	}
}

void ALEHordeDirector::HandleZombieDied(ALEZombieCharacter* Zombie)
{
	++StatKilled;
	for (int32 i = Tracked.Num() - 1; i >= 0; --i)
	{
		if (Tracked[i].Zombie.Get() == Zombie)
		{
			if (ALEZombieSpawnZone* Zone = Tracked[i].Zone.Get())
			{
				Zone->NotifyKilled(Zombie, GetWorld()->GetTimeSeconds());
			}
			Tracked.RemoveAtSwap(i);
		}
	}
}

int32 ALEHordeDirector::SpawnNear(const FVector& Center, int32 Count, float MinRadius, float MaxRadius, bool bIgnoreView)
{
	TArray<FPlayerView> Players;
	GetPlayers(Players);
	int32 Spawned = 0;
	const float SavedSafe = TeamSpawnSafeRadius;
	TeamSpawnSafeRadius = 0.f; // debug / test spawns may go anywhere
	for (int32 i = 0; i < Count; ++i)
	{
		FVector Location;
		if (FindAmbientSpawnPoint(Center, MinRadius, MaxRadius, bIgnoreView, Players, Location))
		{
			if (ALEZombieCharacter* Zombie = SpawnZombie(Location, Rng.FRand() < RunnerChance))
			{
				Zombie->SetSpawnInfo(nullptr, ELEZombieBehavior::Wanderer, Location, 1500.f, nullptr);
				FTracked T;
				T.Zombie = Zombie;
				Tracked.Add(T);
				++Spawned;
			}
		}
	}
	TeamSpawnSafeRadius = SavedSafe;
	return Spawned;
}

ALEZombieCharacter* ALEHordeDirector::SpawnZombieAt(const FVector& Location, bool bRunner)
{
	FVector Spawn = Location;
	if (const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		FNavLocation Point;
		if (Nav->ProjectPointToNavigation(Location, Point, FVector(200.f, 200.f, 500.f)))
		{
			Spawn = Point.Location + FVector(0, 0, 96.f);
		}
	}
	ALEZombieCharacter* Zombie = SpawnZombie(Spawn, bRunner);
	if (Zombie)
	{
		Zombie->SetSpawnInfo(nullptr, ELEZombieBehavior::Wanderer, Spawn, 1500.f, nullptr);
		FTracked T;
		T.Zombie = Zombie;
		Tracked.Add(T);
	}
	return Zombie;
}

void ALEHordeDirector::KillAll()
{
	TArray<FTracked> Copy = Tracked;
	for (const FTracked& T : Copy)
	{
		if (ALEZombieCharacter* Zombie = T.Zombie.Get())
		{
			Zombie->Kill(nullptr);
		}
	}
	// Zombies the director does not track (placed in the level by hand) too.
	for (TActorIterator<ALEZombieCharacter> It(GetWorld()); It; ++It)
	{
		It->Kill(nullptr);
	}
	Tracked.Reset();
}

void ALEHordeDirector::DespawnAll()
{
	for (const FTracked& T : Tracked)
	{
		if (ALEZombieCharacter* Zombie = T.Zombie.Get())
		{
			if (ALEZombieSpawnZone* Zone = T.Zone.Get())
			{
				Zone->ReturnToPool(Zombie);
			}
			Zombie->Destroy();
		}
	}
	Tracked.Reset();
	for (TActorIterator<ALEZombieCharacter> It(GetWorld()); It; ++It)
	{
		It->Destroy();
	}
}

void ALEHordeDirector::RunScenario(int32 Count, bool bWithExtraction)
{
	bScenario = true;
	DespawnAll();
	SetExtractionActive(bWithExtraction, ExtractionLocation.IsZero() ? FVector(0.f, 0.f, 100.f) : ExtractionLocation);
	// Players gather on the x = 0 street south of the plaza (extraction: next to the pad), two metres apart.
	const FVector Gather = bWithExtraction ? FVector(0.f, -2600.f, 120.f) : FVector(0.f, -7500.f, 120.f);
	int32 k = 0;
	TArray<FVector> PlayerSpots;
	for (TActorIterator<ALECharacter> It(GetWorld()); It; ++It)
	{
		FVector Spot = Gather + FVector(k * 200.f, 0.f, 0.f);
		if (const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
		{
			FNavLocation Point;
			if (Nav->ProjectPointToNavigation(Spot, Point, FVector(300.f, 300.f, 400.f)))
			{
				Spot = Point.Location + FVector(0.f, 0.f, 100.f);
			}
		}
		It->TeleportTo(Spot, FRotator(0.f, 90.f, 0.f));
		PlayerSpots.Add(Spot);
		++k;
	}
	TArray<FPlayerView> Players;
	for (const FVector& S : PlayerSpots)
	{
		FPlayerView V;
		V.Location = V.EyeLocation = S;
		V.EyeDirection = FVector::ForwardVector;
		Players.Add(V);
	}
	const float SavedMin = MinSpawnDistance;
	const float SavedSafe = TeamSpawnSafeRadius;
	MinSpawnDistance = 900.f;
	TeamSpawnSafeRadius = 0.f;
	int32 Spawned = 0;
	for (int32 i = 0; i < Count * 3 && Spawned < Count; ++i)
	{
		FVector Location;
		if (FindAmbientSpawnPoint(Gather, 1200.f, 3500.f, true, Players, Location))
		{
			if (ALEZombieCharacter* Zombie = SpawnZombie(Location, Rng.FRand() < RunnerChance))
			{
				Zombie->SetSpawnInfo(nullptr, i % 3 == 0 ? ELEZombieBehavior::Idler : ELEZombieBehavior::Wanderer, Location, 1500.f, nullptr);
				if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(Zombie->GetController()))
				{
					AI->ApplyBehavior(0);
				}
				FTracked T;
				T.Zombie = Zombie;
				T.bHorde = bWithExtraction;
				Tracked.Add(T);
				++Spawned;
			}
		}
	}
	MinSpawnDistance = SavedMin;
	TeamSpawnSafeRadius = SavedSafe;
	UE_LOG(LogLastExitGame, Display, TEXT("[Server] Scenario: %d/%d zombies around %s (extraction %d)"), Spawned, Count, *Gather.ToCompactString(), bWithExtraction ? 1 : 0);
}

void ALEHordeDirector::EndScenario()
{
	DespawnAll();
	SetExtractionActive(false, ExtractionLocation);
	bScenario = false;
}

FString ALEHordeDirector::GetStats() const
{
	return FString::Printf(TEXT("nav_ready=%d nav_build_s=%.1f tracked=%d (zone %d, ambient %d, horde %d) budget=%d spawned_zone=%d spawned_ambient=%d spawned_horde=%d no_point=%d rejected_view=%d rejected_close=%d despawned=%d killed=%d lod near/mid/far/dormant=%d/%d/%d/%d extraction=%d"),
		bNavReady ? 1 : 0, NavReadyTime, Tracked.Num(), CountTracked(true, false), CountTracked(false, false), CountTracked(false, true), GetBudget(),
		StatSpawnedZone, StatSpawnedAmbient, StatSpawnedHorde, StatNoPoint, StatRejectedView, StatRejectedClose, StatDespawned, StatKilled,
		LODCount[0], LODCount[1], LODCount[2], LODCount[3], bExtraction ? 1 : 0);
}
