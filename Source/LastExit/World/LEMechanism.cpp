// LAST EXIT - arena mechanisms: elevators, bridges, barricades, buttons, ladders, breakable glass.

#include "World/LEMechanism.h"

#include "AI/LEZombieSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace LEMechanismPrivate
{
	static UStaticMesh* CubeMesh()
	{
		static TWeakObjectPtr<UStaticMesh> Cached;
		if (!Cached.IsValid())
		{
			Cached = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		}
		return Cached.Get();
	}
}

// ------------------------------------------------------------------------------------------------
// ALEMechanism
// ------------------------------------------------------------------------------------------------

ALEMechanism::ALEMechanism()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(10.f);

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);
	MovingRoot = CreateDefaultSubobject<USceneComponent>(TEXT("MovingRoot"));
	MovingRoot->SetupAttachment(RootComponent);
	MovingRoot->SetMobility(EComponentMobility::Movable);
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(MovingRoot);
	Body->SetMobility(EComponentMobility::Movable);
	Body->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Body->SetCanEverAffectNavigation(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		Body->SetStaticMesh(Cube.Object);
	}
}

void ALEMechanism::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	bTargetEnd = bStartAtEnd;
	MoveStartAlpha = bStartAtEnd ? 1.f : 0.f;
	MoveStartTime = -1000.0;
	LastAppliedAlpha = -1.f;
	ApplyAlpha(MoveStartAlpha);
}

void ALEMechanism::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		bTargetEnd = bStartAtEnd;
		MoveStartAlpha = bStartAtEnd ? 1.f : 0.f;
		MoveStartTime = -1000.0;
	}
	LastAppliedAlpha = -1.f;
	ApplyAlpha(GetAlpha());
}

double ALEMechanism::GetServerTime() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.0;
	}
	if (const AGameStateBase* GS = World->GetGameState())
	{
		return GS->GetServerWorldTimeSeconds();
	}
	return World->GetTimeSeconds();
}

float ALEMechanism::GetAlpha() const
{
	const double Elapsed = FMath::Max(0.0, GetServerTime() - MoveStartTime);
	const float Step = static_cast<float>(Elapsed / FMath::Max(0.1f, TravelTime));
	return bTargetEnd ? FMath::Min(1.f, MoveStartAlpha + Step) : FMath::Max(0.f, MoveStartAlpha - Step);
}

bool ALEMechanism::IsMoving() const
{
	const float Alpha = GetAlpha();
	return bTargetEnd ? Alpha < 1.f : Alpha > 0.f;
}

bool ALEMechanism::MoveTo(bool bToEnd)
{
	if (!HasAuthority())
	{
		return false;
	}
	const double Now = GetServerTime();
	if (Now - MoveStartTime < RetriggerDelay)
	{
		return false;
	}
	const float Alpha = GetAlpha();
	if (bToEnd == bTargetEnd && !IsMoving())
	{
		return false;
	}
	MoveStartAlpha = Alpha;
	MoveStartTime = Now;
	bTargetEnd = bToEnd;
	ForceNetUpdate();
	UE_LOG(LogTemp, Log, TEXT("[Server] %s moves to %s"), *GetName(), bToEnd ? TEXT("End") : TEXT("Start"));
	return true;
}

void ALEMechanism::ApplyAlpha(float Alpha)
{
	if (!MovingRoot || FMath::IsNearlyEqual(Alpha, LastAppliedAlpha, 1e-4f))
	{
		return;
	}
	LastAppliedAlpha = Alpha;
	const float Eased = FMath::SmoothStep(0.f, 1.f, Alpha);
	const FQuat Rot = FQuat::Slerp(FQuat::Identity, EndRotation.Quaternion(), Eased);
	MovingRoot->SetRelativeLocationAndRotation(EndOffset * Eased, Rot);
}

void ALEMechanism::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ApplyAlpha(GetAlpha());
}

void ALEMechanism::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALEMechanism, bTargetEnd);
	DOREPLIFETIME(ALEMechanism, MoveStartAlpha);
	DOREPLIFETIME(ALEMechanism, MoveStartTime);
}

// ------------------------------------------------------------------------------------------------
// ALEButton
// ------------------------------------------------------------------------------------------------

ALEButton::ALEButton()
{
	bReplicates = true;
	Post = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Post"));
	RootComponent = Post;
	Post->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Post->SetRelativeScale3D(FVector(0.15f, 0.15f, 1.1f));
	Knob = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Knob"));
	Knob->SetupAttachment(RootComponent);
	Knob->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	// The post is scaled; give the knob an absolute scale so it stays a 14 cm box on top of it.
	Knob->SetUsingAbsoluteScale(true);
	Knob->SetWorldScale3D(FVector(0.14f));
	Knob->SetRelativeLocation(FVector(0.f, 0.f, 50.f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		Post->SetStaticMesh(Cube.Object);
		Knob->SetStaticMesh(Cube.Object);
	}
}

bool ALEButton::Press(AActor* PressedBy)
{
	if (!HasAuthority())
	{
		return false;
	}
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (Now - LastPressTime < 0.5)
	{
		return false;
	}
	LastPressTime = Now;
	bool bAny = false;
	for (ALEMechanism* Target : Targets)
	{
		if (!Target)
		{
			continue;
		}
		switch (Action)
		{
		case ELEButtonAction::Toggle: bAny |= Target->Toggle(); break;
		case ELEButtonAction::ToStart: bAny |= Target->MoveTo(false); break;
		case ELEButtonAction::ToEnd: bAny |= Target->MoveTo(true); break;
		}
	}
	++PressCount;
	OnRep_PressCount();
	UE_LOG(LogTemp, Log, TEXT("[Server] %s pressed by %s (%s)"), *GetName(), *GetNameSafe(PressedBy), bAny ? TEXT("moving") : TEXT("nothing to do"));
	return bAny;
}

void ALEButton::OnRep_PressCount()
{
	// Short "pushed in" pulse on the knob.
	if (!Knob || !GetWorld())
	{
		return;
	}
	Knob->SetRelativeLocation(FVector(0.f, 0.f, 46.f));
	FTimerHandle Handle;
	GetWorld()->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (Knob)
		{
			Knob->SetRelativeLocation(FVector(0.f, 0.f, 50.f));
		}
	}), 0.25f, false);
}

float ALEButton::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (DamageAmount > 0.f)
	{
		Press(DamageCauser);
	}
	return Applied;
}

void ALEButton::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALEButton, PressCount);
}

// ------------------------------------------------------------------------------------------------
// ALELadder
// ------------------------------------------------------------------------------------------------

TArray<TWeakObjectPtr<ALELadder>> ALELadder::AllLadders;

ALELadder::ALELadder()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	auto MakeRail = [this](const TCHAR* Name)
	{
		UStaticMeshComponent* Rail = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Rail->SetupAttachment(RootComponent);
		Rail->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Rail->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Rail->SetCanEverAffectNavigation(false);
		return Rail;
	};
	RailLeft = MakeRail(TEXT("RailLeft"));
	RailRight = MakeRail(TEXT("RailRight"));
	Rungs = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Rungs"));
	Rungs->SetupAttachment(RootComponent);
	Rungs->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Rungs->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Rungs->SetCanEverAffectNavigation(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		RailLeft->SetStaticMesh(Cube.Object);
		RailRight->SetStaticMesh(Cube.Object);
		Rungs->SetStaticMesh(Cube.Object);
	}
	// Ladders are part of the parkour scan's world, but never something to mantle onto.
	Tags.Add(TEXT("NoParkour"));
}

void ALELadder::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	const float Top = Height + 100.f; // rails stick out 1 m above the exit for the hands
	RailLeft->SetRelativeLocation(FVector(-4.f, -Width * 0.5f, Top * 0.5f));
	RailLeft->SetRelativeScale3D(FVector(0.05f, 0.05f, Top / 100.f));
	RailRight->SetRelativeLocation(FVector(-4.f, Width * 0.5f, Top * 0.5f));
	RailRight->SetRelativeScale3D(FVector(0.05f, 0.05f, Top / 100.f));
	Rungs->ClearInstances();
	for (float Z = 30.f; Z < Height; Z += 30.f)
	{
		Rungs->AddInstance(FTransform(FRotator::ZeroRotator, FVector(-4.f, 0.f, Z), FVector(0.035f, Width / 100.f, 0.035f)));
	}
}

void ALELadder::BeginPlay()
{
	Super::BeginPlay();
	AllLadders.AddUnique(this);
}

void ALELadder::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	AllLadders.Remove(this);
	Super::EndPlay(EndPlayReason);
}

bool ALELadder::CanGrab(const FVector& Location, float HalfHeight) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(Location);
	const float FeetZ = Local.Z - HalfHeight;
	return Local.X >= -(StandOff + 45.f) && Local.X <= -10.f
		&& FMath::Abs(Local.Y) <= Width * 0.5f + 25.f
		&& FeetZ >= -30.f && FeetZ <= Height - 50.f;
}

ALELadder* ALELadder::FindLadderAt(const UWorld* World, const FVector& Location, float HalfHeight)
{
	for (int32 i = AllLadders.Num() - 1; i >= 0; --i)
	{
		ALELadder* Ladder = AllLadders[i].Get();
		if (!Ladder)
		{
			AllLadders.RemoveAt(i);
			continue;
		}
		if (Ladder->GetWorld() == World && Ladder->CanGrab(Location, HalfHeight))
		{
			return Ladder;
		}
	}
	return nullptr;
}

// ------------------------------------------------------------------------------------------------
// ALEBreakableGlass
// ------------------------------------------------------------------------------------------------

ALEBreakableGlass::ALEBreakableGlass()
{
	bReplicates = true;
	Pane = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pane"));
	RootComponent = Pane;
	Pane->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Pane->SetCanEverAffectNavigation(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		Pane->SetStaticMesh(Cube.Object);
	}
	// Glass is never a ledge: it is broken first, then the window behind it is vaulted or climbed.
	Tags.Add(TEXT("NoParkour"));
}

void ALEBreakableGlass::NotifyCharacterImpact(ACharacter* Character, const FHitResult& Hit, const FVector& Velocity)
{
	ALEBreakableGlass* Glass = Cast<ALEBreakableGlass>(Hit.GetActor());
	if (!Glass || Glass->IsBroken() || !Character)
	{
		return;
	}
	const float Into = FVector::DotProduct(Velocity, -Hit.ImpactNormal);
	if (Into >= Glass->BreakSpeed)
	{
		Glass->BreakGlass(Hit.ImpactPoint, Velocity.GetSafeNormal());
	}
}

void ALEBreakableGlass::BreakGlass(const FVector& ImpactPoint, const FVector& ImpactDirection)
{
	if (IsBroken())
	{
		return;
	}
	BreakPoint = ImpactPoint;
	BreakDirection = ImpactDirection;
	if (HasAuthority())
	{
		bBroken = true;
		ForceNetUpdate();
		ULEZombieStatics::ReportNoise(this, ImpactPoint, NoiseRange, this, TEXT("Glass"));
		UE_LOG(LogTemp, Log, TEXT("[Server] %s broken"), *GetName());
	}
	else
	{
		bBrokenLocally = true; // predicted by the client that ran into it; the server confirms
	}
	ApplyBroken();
}

void ALEBreakableGlass::OnRep_Broken()
{
	if (bBroken)
	{
		ApplyBroken();
	}
}

void ALEBreakableGlass::ApplyBroken()
{
	if (Pane)
	{
		Pane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Pane->SetVisibility(false);
	}
	if (bShardsSpawned || !GetWorld() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	bShardsSpawned = true;
	UStaticMesh* Cube = LEMechanismPrivate::CubeMesh();
	if (!Cube || !Pane)
	{
		return;
	}
	const FBox Box = Pane->Bounds.GetBox();
	const FVector Dir = BreakDirection.IsNearlyZero() ? GetActorForwardVector() : FVector(BreakDirection);
	for (int32 i = 0; i < ShardCount; ++i)
	{
		const FVector P(FMath::FRandRange(Box.Min.X, Box.Max.X), FMath::FRandRange(Box.Min.Y, Box.Max.Y), FMath::FRandRange(Box.Min.Z, Box.Max.Z));
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AStaticMeshActor* Shard = GetWorld()->SpawnActor<AStaticMeshActor>(P, FRotator(FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f), 0.f), SpawnParams);
		if (!Shard)
		{
			continue;
		}
		Shard->SetReplicates(false);
		UStaticMeshComponent* Mesh = Shard->GetStaticMeshComponent();
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(Cube);
		Mesh->SetWorldScale3D(FVector(FMath::FRandRange(0.06f, 0.16f), FMath::FRandRange(0.05f, 0.14f), 0.006f));
		if (UMaterialInterface* Mat = Pane->GetMaterial(0))
		{
			Mesh->SetMaterial(0, Mat);
		}
		Mesh->SetCollisionProfileName(TEXT("PhysicsActor"));
		Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Mesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		Mesh->SetSimulatePhysics(true);
		Mesh->AddImpulse((Dir * FMath::FRandRange(150.f, 350.f) + FVector(0.f, 0.f, FMath::FRandRange(0.f, 120.f))), NAME_None, true);
		Shard->SetLifeSpan(FMath::FRandRange(2.5f, 4.f));
	}
}

float ALEBreakableGlass::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (DamageAmount > 0.f && HasAuthority())
	{
		BreakGlass(DamageCauser ? DamageCauser->GetActorLocation() : GetActorLocation(), DamageCauser ? (GetActorLocation() - DamageCauser->GetActorLocation()).GetSafeNormal() : FVector::ZeroVector);
	}
	return Applied;
}

void ALEBreakableGlass::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALEBreakableGlass, bBroken);
	DOREPLIFETIME(ALEBreakableGlass, BreakPoint);
	DOREPLIFETIME(ALEBreakableGlass, BreakDirection);
}
