#include "World/LERoofBreaker.h"

#include "AI/LEZombieSubsystem.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/LETypes.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace LERoof
{
	UPointLightComponent* Light(AActor* Owner, const TCHAR* Name, float Candela, float Radius)
	{
		UPointLightComponent* L = Owner->CreateDefaultSubobject<UPointLightComponent>(Name);
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetIntensity(Candela);
		L->SetAttenuationRadius(Radius);
		L->SetCastShadows(false);
		return L;
	}
}

// ------------------------------------------------------------------------------------------------ way up

ALEWayUp::ALEWayUp()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	Lamp = LERoof::Light(this, TEXT("Lamp"), 4.5f, 700.f);
	RootComponent = Lamp;
	Lamp->SetLightColor(FLinearColor(0.55f, 1.f, 0.42f));
	Lamp->SetVolumetricScatteringIntensity(1.8f); // a glow in the fog
	Lamp->MaxDrawDistance = 6000.f;
	Lamp->MaxDistanceFadeRange = 1200.f;
}

const ALEWayUp* ALEWayUp::Nearest(const UWorld* World, const FVector& To, double Within)
{
	const ALEWayUp* Best = nullptr;
	double Least = FMath::Square(Within);
	for (TActorIterator<ALEWayUp> It(World); It; ++It)
	{
		const double D = FVector::DistSquared2D(It->GetActorLocation(), To);
		if (D < Least)
		{
			Least = D;
			Best = *It;
		}
	}
	return Best;
}

// ------------------------------------------------------------------------------------------------ breaker

ALERoofBreaker::ALERoofBreaker()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.05f;
	bAlwaysRelevant = true; // every squad sees which ones are on
	Rack = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Rack"));
	Rack->SetupAttachment(RootComponent);
	Rack->SetCollisionProfileName(TEXT("BlockAll"));
	Beacon = LERoof::Light(this, TEXT("Beacon"), 9.f, 1500.f);
	Beacon->SetupAttachment(RootComponent);
	Beacon->SetRelativeLocation(FVector(-70.f, -66.f, 352.f));
	Beacon->SetVolumetricScatteringIntensity(5.f); // seen from the street as a glow over the roof, without painting the roof
	Glow = LERoof::Light(this, TEXT("Glow"), 1.1f, 320.f);
	Glow->SetupAttachment(RootComponent);
	Glow->SetRelativeLocation(FVector(95.f, 0.f, 62.f));

	// -LEArt: see LEExtractionZone.cpp.
	if (!FParse::Param(FCommandLine::Get(), TEXT("LEArt")))
	{
		static ConstructorHelpers::FObjectFinder<UStaticMesh> Box(TEXT("/Game/LastExit/Environment/ForestCity/Meshes/SM_FC_PowerBox.SM_FC_PowerBox"));
		static ConstructorHelpers::FObjectFinder<UStaticMesh> Lever(TEXT("/Game/LastExit/Environment/ForestCity/Meshes/SM_FC_PowerLever.SM_FC_PowerLever"));
		static ConstructorHelpers::FObjectFinder<UStaticMesh> Frame(TEXT("/Game/LastExit/Environment/ForestCity/Meshes/SM_FC_RoofRack.SM_FC_RoofRack"));
		Post->SetStaticMesh(Box.Object);
		Knob->SetStaticMesh(Lever.Object);
		Rack->SetStaticMesh(Frame.Object);
	}
}

void ALERoofBreaker::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	// The base class is a plain button on a post: these parts are modelled at full size.
	Post->SetRelativeScale3D(FVector::OneVector);
	Post->EmptyOverrideMaterials();
	Knob->SetWorldScale3D(FVector::OneVector);
	Knob->EmptyOverrideMaterials();
	Knob->SetRelativeLocation(FVector(17.f, 0.f, -11.f));
}

void ALERoofBreaker::BeginPlay()
{
	Super::BeginPlay();
	OnRep_On();
}

bool ALERoofBreaker::Press(AActor* PressedBy)
{
	if (!HasAuthority() || bOn)
	{
		return false;
	}
	Super::Press(PressedBy);
	bOn = true;
	OnRep_On();
	ForceNetUpdate();
	ULEZombieStatics::ReportNoise(this, GetActorLocation(), NoiseRange, PressedBy, TEXT("Generator"));
	UE_LOG(LogLastExitGame, Display, TEXT("[Server] %s: on, thrown by %s"), *GetName(), *GetNameSafe(PressedBy));
	return true;
}

void ALERoofBreaker::OnRep_On()
{
	const FLinearColor Colour = bOn ? FLinearColor(0.1f, 1.f, 0.2f) : FLinearColor(1.f, 0.05f, 0.02f);
	Beacon->SetLightColor(Colour);
	Glow->SetLightColor(Colour);
	Beacon->SetIntensity(bOn ? 6.f : 9.f);
	Knob->SetRelativeRotation(FRotator(bOn ? 30.f : -45.f, 0.f, 0.f));
	SetActorTickEnabled(!bOn);
	if (bOn && bShown && GetNetMode() != NM_DedicatedServer)
	{
		if (USoundBase* Clack = LoadObject<USoundBase>(nullptr, TEXT("/Game/LastExit/Audio/S_Relay_On.S_Relay_On")))
		{
			UGameplayStatics::PlaySoundAtLocation(this, Clack, GetActorLocation());
		}
	}
	bShown = true;
}

void ALERoofBreaker::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// An aviation light: a slow swell, out of step with the others.
	const float T = GetWorld()->GetTimeSeconds() * 0.55f + static_cast<float>(FMath::Frac(GetActorLocation().X * 0.00137));
	const float Swell = FMath::Pow(FMath::Max(0.f, FMath::Sin(FMath::Frac(T) * UE_PI)), 3.f);
	Beacon->SetIntensity(1.f + 13.f * Swell);
}

void ALERoofBreaker::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALERoofBreaker, bOn);
}
