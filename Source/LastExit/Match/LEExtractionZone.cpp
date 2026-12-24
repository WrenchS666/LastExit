#include "Match/LEExtractionZone.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/LEGameMode.h"
#include "Core/LEGameState.h"
#include "Core/LEPlayerState.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"
#include "Player/LECharacter.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

ALEExtractionZone::ALEExtractionZone()
{
	bReplicates = true;
	bAlwaysRelevant = true; // every team needs to see the helicopter
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false; // only ticks while the helicopter is moving

	Zone = CreateDefaultSubobject<UBoxComponent>(TEXT("Zone"));
	Zone->SetBoxExtent(FVector(1000.f, 1000.f, 400.f));
	Zone->SetCollisionProfileName(TEXT("Trigger"));
	Zone->SetGenerateOverlapEvents(true);
	Zone->ShapeColor = FColor::Green;
	RootComponent = Zone;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	Helipad = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Helipad"));
	Helipad->SetupAttachment(Zone);
	Helipad->SetRelativeLocation(FVector(0.f, 0.f, -395.f));
	Helipad->SetRelativeScale3D(FVector(16.f, 16.f, 0.1f));
	Helipad->SetCollisionProfileName(TEXT("BlockAll"));
	if (Cylinder.Succeeded())
	{
		Helipad->SetStaticMesh(Cylinder.Object);
	}

	Helicopter = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Helicopter"));
	Helicopter->SetupAttachment(Zone);
	Helicopter->SetRelativeLocation(FVector(0.f, 0.f, -390.f)); // skids on the pad
	Helicopter->SetCollisionProfileName(TEXT("NoCollision"));
	Helicopter->SetVisibility(false);
	MainRotor = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MainRotor"));
	MainRotor->SetupAttachment(Helicopter);
	MainRotor->SetRelativeLocation(FVector(30.f, 0.f, 376.f));
	TailRotor = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TailRotor"));
	TailRotor->SetupAttachment(Helicopter);
	TailRotor->SetRelativeLocation(FVector(-812.f, -12.f, 300.f));
	for (UStaticMeshComponent* Part : { Helicopter.Get(), MainRotor.Get(), TailRotor.Get() })
	{
		Part->SetCollisionProfileName(TEXT("NoCollision"));
		Part->SetVisibility(false);
	}
	// -LEArt: the editor is about to rebuild the materials of these meshes (Tools/forestcity/build_map.py), which a class default must not hold.
	if (!FParse::Param(FCommandLine::Get(), TEXT("LEArt")))
	{
		static ConstructorHelpers::FObjectFinder<UStaticMesh> Hull(TEXT("/Game/LastExit/Environment/ForestCity/Meshes/SM_FC_Helicopter.SM_FC_Helicopter"));
		static ConstructorHelpers::FObjectFinder<UStaticMesh> Rotor(TEXT("/Game/LastExit/Environment/ForestCity/Meshes/SM_FC_HeliRotor.SM_FC_HeliRotor"));
		static ConstructorHelpers::FObjectFinder<UStaticMesh> Tail(TEXT("/Game/LastExit/Environment/ForestCity/Meshes/SM_FC_HeliTailRotor.SM_FC_HeliTailRotor"));
		Helicopter->SetStaticMesh(Hull.Object);
		MainRotor->SetStaticMesh(Rotor.Object);
		TailRotor->SetStaticMesh(Tail.Object);
	}
}

void ALEExtractionZone::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALEExtractionZone, HelicopterState);
	DOREPLIFETIME(ALEExtractionZone, CallingTeam);
	DOREPLIFETIME(ALEExtractionZone, ArrivalServerTime);
}

void ALEExtractionZone::BeginPlay()
{
	Super::BeginPlay();
	HelicopterLandedRelative = Helicopter->GetRelativeLocation();
	if (HasAuthority())
	{
		GetWorldTimerManager().SetTimer(EvaluateTimer, this, &ALEExtractionZone::EvaluateServer, 0.25f, true);
	}
}

bool ALEExtractionZone::TeamQualifies(uint8 TeamId, bool& bOutEnemyInside) const
{
	bOutEnemyInside = false;
	const ALEGameState* GS = GetWorld()->GetGameState<ALEGameState>();
	if (!GS)
	{
		return false;
	}

	int32 Inside = 0;
	TArray<AActor*> Overlapping;
	Zone->GetOverlappingActors(Overlapping, ALECharacter::StaticClass());
	for (const AActor* Actor : Overlapping)
	{
		const ALECharacter* Character = Cast<ALECharacter>(Actor);
		const ALEPlayerState* PS = Character ? Character->GetPlayerState<ALEPlayerState>() : nullptr;
		if (!PS || PS->GetLifeState() != ELELifeState::Alive)
		{
			continue;
		}
		if (PS->GetTeamId() == TeamId)
		{
			++Inside;
		}
		else
		{
			bOutEnemyInside = true;
		}
	}

	int32 Required = MinMembersRequired;
	if (bRequireAllLivingTeammates)
	{
		int32 Living = 0;
		for (const ALEPlayerState* Member : GS->GetTeamMembers(TeamId))
		{
			Living += Member->GetLifeState() != ELELifeState::Eliminated ? 1 : 0;
		}
		Required = FMath::Max(Required, Living);
	}
	return Inside >= Required;
}

void ALEExtractionZone::EvaluateServer()
{
	ALEGameMode* GM = GetWorld()->GetAuthGameMode<ALEGameMode>();
	const ALEGameState* GS = GetWorld()->GetGameState<ALEGameState>();
	if (!GM || !GS)
	{
		return;
	}
	const float Step = GetWorldTimerManager().GetTimerRate(EvaluateTimer);
	const ELEMatchPhase Phase = GS->GetMatchPhase();

	if (Phase == ELEMatchPhase::ExtractionAvailable)
	{
		for (int32 Team = 0; Team < GS->GetNumTeams(); ++Team)
		{
			bool bEnemyInside = false;
			if (!GS->GetTeamMembers(static_cast<uint8>(Team)).IsEmpty() && TeamQualifies(static_cast<uint8>(Team), bEnemyInside))
			{
				CallingTeam = static_cast<uint8>(Team);
				OutOfZoneTime = 0.f;
				ArrivalServerTime = static_cast<float>(GS->GetServerWorldTimeSeconds()) + HelicopterArrivalTime;
				SetHelicopterState(ELEHelicopterState::Arriving);
				GM->NotifyExtractionCalled(this, CallingTeam, HelicopterArrivalTime);
				break;
			}
		}
	}
	else if (Phase == ELEMatchPhase::ExtractionInProgress && CallingTeam != 255)
	{
		bool bEnemyInside = false;
		const bool bQualifies = TeamQualifies(CallingTeam, bEnemyInside);
		OutOfZoneTime = bQualifies ? 0.f : OutOfZoneTime + Step;

		if (OutOfZoneTime > AbortGraceTime)
		{
			const uint8 Aborted = CallingTeam;
			CallingTeam = 255;
			ArrivalServerTime = -1.f;
			SetHelicopterState(ELEHelicopterState::Away);
			GM->NotifyExtractionAborted(this, Aborted);
			return;
		}

		const bool bArrived = GS->GetServerWorldTimeSeconds() >= ArrivalServerTime;
		if (bArrived && HelicopterState == ELEHelicopterState::Arriving)
		{
			SetHelicopterState(ELEHelicopterState::Landed);
		}
		if (bArrived && bQualifies && !(bContestBlocksExtraction && bEnemyInside))
		{
			for (ALEPlayerState* Member : GS->GetTeamMembers(CallingTeam))
			{
				Member->SetExtracted(true);
			}
			SetHelicopterState(ELEHelicopterState::Departed);
			GM->NotifyTeamExtracted(this, CallingTeam);
		}
	}
}

void ALEExtractionZone::SetHelicopterState(ELEHelicopterState NewState)
{
	HelicopterState = NewState;
	OnRep_HelicopterState();
}

void ALEExtractionZone::OnRep_HelicopterState()
{
	const bool bHere = HelicopterState == ELEHelicopterState::Arriving || HelicopterState == ELEHelicopterState::Landed;
	Helicopter->SetVisibility(bHere, true);
	SetActorTickEnabled(bHere); // the rotors keep turning on the pad
	if (HelicopterState == ELEHelicopterState::Landed)
	{
		Helicopter->SetRelativeLocation(HelicopterLandedRelative);
	}
	OnExtractionStateChanged.Broadcast(CallingTeam, HelicopterState);
}

void ALEExtractionZone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	MainRotor->AddLocalRotation(FRotator(0.f, 1300.f * DeltaSeconds, 0.f));
	TailRotor->AddLocalRotation(FRotator(-2300.f * DeltaSeconds, 0.f, 0.f));
	if (HelicopterState != ELEHelicopterState::Arriving)
	{
		return;
	}

	// Cosmetic descent, driven by replicated arrival time so every client agrees.
	const ALEGameState* GS = GetWorld()->GetGameState<ALEGameState>();
	if (!GS || ArrivalServerTime < 0.f)
	{
		return;
	}
	const float Remaining = FMath::Max(0.f, ArrivalServerTime - static_cast<float>(GS->GetServerWorldTimeSeconds()));
	const float Alpha = FMath::Clamp(Remaining / FMath::Max(1.f, HelicopterArrivalTime), 0.f, 1.f);
	const float Height = HelicopterStartHeight * FMath::Square(Alpha);
	Helicopter->SetRelativeLocation(HelicopterLandedRelative + FVector(0.f, 0.f, Height));
}
