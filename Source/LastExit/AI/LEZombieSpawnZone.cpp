#include "AI/LEZombieSpawnZone.h"

#include "AI/LEZombieCharacter.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "NavigationSystem.h"

ELEZombieBehavior FLEZombieBehaviorMix::Pick(FRandomStream& Rng) const
{
	const float W[5] = { FMath::Max(Wanderer, 0.f), FMath::Max(Idler, 0.f), FMath::Max(Group, 0.f), FMath::Max(Guard, 0.f), FMath::Max(Investigator, 0.f) };
	const float Sum = W[0] + W[1] + W[2] + W[3] + W[4];
	if (Sum <= KINDA_SMALL_NUMBER)
	{
		return ELEZombieBehavior::Wanderer;
	}
	float R = Rng.FRandRange(0.f, Sum);
	for (int32 i = 0; i < 5; ++i)
	{
		if (R < W[i])
		{
			return static_cast<ELEZombieBehavior>(i);
		}
		R -= W[i];
	}
	return ELEZombieBehavior::Wanderer;
}

ALEZombieSpawnZone::ALEZombieSpawnZone()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	SetCanBeDamaged(false);

	Bounds = CreateDefaultSubobject<UBoxComponent>(TEXT("Bounds"));
	Bounds->SetBoxExtent(FVector(500.f, 500.f, 200.f));
	Bounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Bounds->SetCanEverAffectNavigation(false);
	Bounds->SetHiddenInGame(true);
	Bounds->ShapeColor = FColor(200, 40, 40);
	RootComponent = Bounds;
}

void ALEZombieSpawnZone::BeginPlay()
{
	Super::BeginPlay();
	// Until the director applies its density, the zone holds its authored numbers.
	if (EffectiveMax == 0 && PopulationAtStart == 0)
	{
		InitPopulation(1.f, GetUniqueID());
	}
}

void ALEZombieSpawnZone::InitPopulation(float Density, int32 Seed)
{
	FRandomStream Rng(Seed);
	// Fractional populations round randomly, so a density of 0.5 on 3-zombie zones gives ~1.5 per zone on average.
	const float Scaled = FMath::Max(0.f, InitialPopulation * Density);
	PopulationAtStart = FMath::FloorToInt(Scaled) + (Rng.FRand() < FMath::Frac(Scaled) ? 1 : 0);
	EffectiveMax = FMath::Max(PopulationAtStart, FMath::RoundToInt(MaxZombies * FMath::Max(Density, 0.25f)));
	Virtual = PopulationAtStart;
	Killed = 0;
	RespawnsUsed = 0;
	PendingRespawns.Reset();
	Active.Reset();
}

float ALEZombieSpawnZone::GetLeashRadius() const
{
	if (LeashRadius > 0.f)
	{
		return LeashRadius;
	}
	const FVector E = Bounds->GetScaledBoxExtent();
	return FMath::Clamp(FMath::Max(E.X, E.Y), 400.f, 2500.f);
}

float ALEZombieSpawnZone::DistanceTo(const FVector& Location) const
{
	const FVector Local = GetActorTransform().InverseTransformPositionNoScale(Location);
	const FVector E = Bounds->GetScaledBoxExtent();
	const FVector Clamped(FMath::Clamp(Local.X, -E.X, E.X), FMath::Clamp(Local.Y, -E.Y, E.Y), FMath::Clamp(Local.Z, -E.Z, E.Z));
	return FVector::Dist(Local, Clamped);
}

bool ALEZombieSpawnZone::ContainsPoint(const FVector& Location, float Slack) const
{
	return DistanceTo(Location) <= Slack;
}

bool ALEZombieSpawnZone::FindSpawnPoint(FRandomStream& Rng, FVector& OutLocation, int32 Attempts) const
{
	UWorld* World = GetWorld();
	const UNavigationSystemV1* Nav = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
	if (!Nav)
	{
		return false;
	}
	const FTransform& T = GetActorTransform();
	const FVector E = Bounds->GetScaledBoxExtent();
	const float FloorMin = T.GetLocation().Z - E.Z - 60.f;
	const float FloorMax = T.GetLocation().Z + E.Z;
	const FCollisionShape Capsule = FCollisionShape::MakeCapsule(40.f, 90.f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LEZombieSpawnCheck), false);

	for (int32 Attempt = 0; Attempt < Attempts; ++Attempt)
	{
		const FVector LocalProbe(Rng.FRandRange(-E.X, E.X) * 0.9f, Rng.FRandRange(-E.Y, E.Y) * 0.9f, -E.Z + 60.f);
		const FVector Probe = T.TransformPositionNoScale(LocalProbe);
		FNavLocation Point;
		// Vertical extent stays inside the zone's storey: an interior zone never snaps to the floor above or below.
		if (!Nav->ProjectPointToNavigation(Probe, Point, FVector(150.f, 150.f, FMath::Max(E.Z, 120.f))))
		{
			continue;
		}
		if (Point.Location.Z < FloorMin || Point.Location.Z > FloorMax || !ContainsPoint(Point.Location, 60.f))
		{
			continue;
		}
		// Capsule (slightly larger than the zombie's) must be free: no walls, props, cars or other zombies.
		const FVector Center = Point.Location + FVector(0.f, 0.f, 96.f);
		if (World->OverlapBlockingTestByChannel(Center, FQuat::Identity, ECC_Pawn, Capsule, Params))
		{
			continue;
		}
		// Something solid right above the head (a slab a nav tile slipped under) also rejects the point.
		if (World->LineTraceTestByChannel(Center, Center + FVector(0.f, 0.f, 120.f), ECC_Visibility, Params))
		{
			continue;
		}
		OutLocation = Center;
		return true;
	}
	return false;
}

void ALEZombieSpawnZone::AddActive(ALEZombieCharacter* Zombie)
{
	Active.Add(Zombie);
}

void ALEZombieSpawnZone::ReturnToPool(ALEZombieCharacter* Zombie)
{
	if (Active.Remove(Zombie) > 0)
	{
		++Virtual;
	}
}

void ALEZombieSpawnZone::NotifyKilled(ALEZombieCharacter* Zombie, double Now)
{
	Active.Remove(Zombie);
	++Killed;
	if (MaxRespawns < 0 || RespawnsUsed < MaxRespawns)
	{
		++RespawnsUsed;
		PendingRespawns.Add(Now + RespawnDelay);
	}
}

void ALEZombieSpawnZone::UpdateRespawns(double Now)
{
	for (int32 i = PendingRespawns.Num() - 1; i >= 0; --i)
	{
		if (Now >= PendingRespawns[i])
		{
			PendingRespawns.RemoveAtSwap(i);
			++Virtual;
		}
	}
	Active.RemoveAll([](const TWeakObjectPtr<ALEZombieCharacter>& Z) { return !Z.IsValid(); });
}

bool ALEZombieSpawnZone::TakeFromPool()
{
	if (Virtual <= 0 || Active.Num() >= EffectiveMax)
	{
		return false;
	}
	--Virtual;
	return true;
}

FString ALEZombieSpawnZone::Describe() const
{
	return FString::Printf(TEXT("%s %s start %d alive %d (active %d, virtual %d) killed %d max %d"), *GetActorNameOrLabel(),
		*StaticEnum<ELEZoneArea>()->GetNameStringByValue(static_cast<int64>(Area)), PopulationAtStart, GetTotalAlive(),
		Active.Num(), Virtual, Killed, EffectiveMax);
}
