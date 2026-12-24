#include "World/LEPowerStation.h"

#include "AI/LEZombieSubsystem.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/LEGameState.h"
#include "Core/LETypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "World/LERoofBreaker.h"

ALEPowerStation::ALEPowerStation()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.05f;
	bAlwaysRelevant = true; // every team sees how many are running
	StatusLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("StatusLight"));
	StatusLight->SetupAttachment(RootComponent);
	StatusLight->SetUsingAbsoluteScale(true);
	StatusLight->SetRelativeLocation(FVector(0.f, 0.f, 75.f));
	StatusLight->SetMobility(EComponentMobility::Movable);
	StatusLight->SetIntensityUnits(ELightUnits::Candelas);
	StatusLight->SetIntensity(6.f);
	StatusLight->SetAttenuationRadius(700.f);
	StatusLight->SetCastShadows(false);
	StatusLight->SetLightColor(FLinearColor(1.f, 0.05f, 0.02f));

	// Switch cabinet with a hand lever (Tools/forestcity/machines.py). -LEArt: see LEExtractionZone.cpp.
	if (!FParse::Param(FCommandLine::Get(), TEXT("LEArt")))
	{
		static ConstructorHelpers::FObjectFinder<UStaticMesh> Box(TEXT("/Game/LastExit/Environment/ForestCity/Meshes/SM_FC_PowerBox.SM_FC_PowerBox"));
		static ConstructorHelpers::FObjectFinder<UStaticMesh> Lever(TEXT("/Game/LastExit/Environment/ForestCity/Meshes/SM_FC_PowerLever.SM_FC_PowerLever"));
		Post->SetStaticMesh(Box.Object);
		Knob->SetStaticMesh(Lever.Object);
	}
}

void ALEPowerStation::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	// Older maps saved the size of the plain button; the modelled parts are full size.
	Post->SetRelativeScale3D(FVector::OneVector);
	Post->EmptyOverrideMaterials();
	Knob->SetWorldScale3D(FVector::OneVector);
	Knob->EmptyOverrideMaterials();
	Knob->SetRelativeLocation(FVector(17.f, 0.f, -11.f));
	StatusLight->SetRelativeLocation(FVector(110.f, 0.f, 85.f));
}

void ALEPowerStation::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		UpdateGrid();
	}
	OnRep_State();
}

bool ALEPowerStation::IsLocked() const
{
	return Breaker && !Breaker->IsOn();
}

bool ALEPowerStation::Press(AActor* PressedBy)
{
	if (!HasAuthority() || State != ELEPowerState::Off || IsLocked())
	{
		return false;
	}
	Super::Press(PressedBy);
	Starter = PressedBy;
	SpinUpElapsed = 0.f;
	State = ELEPowerState::Starting;
	OnRep_State();
	ForceNetUpdate();
	UE_LOG(LogLastExitGame, Display, TEXT("[Server] %s: cranking, started by %s"), *GetName(), *GetNameSafe(PressedBy));
	GetWorldTimerManager().SetTimer(SpinUpTimer, this, &ALEPowerStation::UpdateSpinUp, 1.f, true, 0.1f);
	return true;
}

void ALEPowerStation::UpdateSpinUp()
{
	SpinUpElapsed += 1.f;
	ULEZombieStatics::ReportNoise(this, GetActorLocation(), StartNoiseRange, Starter.Get(), TEXT("Generator"));
	if (SpinUpElapsed < SpinUpTime)
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(SpinUpTimer);
	State = ELEPowerState::On;
	OnRep_State();
	ForceNetUpdate();
	UpdateGrid();
}

void ALEPowerStation::UpdateGrid()
{
	int32 Running = 0, Total = 0;
	TArray<ALEMechanism*> ToOpen;
	for (TActorIterator<ALEPowerStation> It(GetWorld()); It; ++It)
	{
		++Total;
		Running += It->State == ELEPowerState::On ? 1 : 0;
		for (ALEMechanism* Gate : It->Gates)
		{
			ToOpen.AddUnique(Gate);
		}
	}
	const int32 Required = FMath::Min(StationsRequired, Total);
	if (ALEGameState* GS = GetWorld()->GetGameState<ALEGameState>())
	{
		GS->SetPower(Running, Required);
	}
	if (Running >= Required)
	{
		for (ALEMechanism* Gate : ToOpen)
		{
			if (Gate)
			{
				Gate->MoveTo(true);
			}
		}
		UE_LOG(LogLastExitGame, Display, TEXT("[Server] power is back (%d of %d stations): %d gates open"), Running, Total, ToOpen.Num());
	}
}

void ALEPowerStation::OnRep_State()
{
	const FLinearColor Colours[3] = { FLinearColor(1.f, 0.05f, 0.02f), FLinearColor(1.f, 0.55f, 0.05f), FLinearColor(0.1f, 1.f, 0.2f) };
	StatusLight->SetLightColor(Colours[static_cast<int32>(State)]);
	if (State != ELEPowerState::Off && EngineSound && !Engine && GetNetMode() != NM_DedicatedServer)
	{
		Engine = UGameplayStatics::SpawnSoundAttached(EngineSound, RootComponent, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, false, 1.f, 0.6f);
	}
	if (Engine)
	{
		Engine->SetPitchMultiplier(State == ELEPowerState::On ? 1.f : 0.6f);
	}
	SetActorTickEnabled(State == ELEPowerState::Starting);
	Knob->SetRelativeRotation(FRotator(State == ELEPowerState::Off ? -45.f : 30.f, 0.f, 0.f)); // thrown up
	StatusLight->SetIntensity(State == ELEPowerState::On ? 9.f : 6.f);
}

void ALEPowerStation::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Cranking: the lamp stutters, the engine hunts.
	const float T = GetWorld()->GetTimeSeconds();
	StatusLight->SetIntensity(FMath::Frac(T * 2.3f) < 0.5f ? 9.f : 1.f);
	if (Engine)
	{
		Engine->SetPitchMultiplier(0.62f + 0.14f * FMath::Sin(T * 5.f));
	}
}

float ALEPowerStation::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	return 0.f; // no starting it with a bullet from across the square
}

void ALEPowerStation::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALEPowerStation, State);
}
