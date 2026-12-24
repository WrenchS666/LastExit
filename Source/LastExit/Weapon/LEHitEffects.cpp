#include "Weapon/LEHitEffects.h"

#include "Audio/LEWorldSoundSubsystem.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/LECharacter.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Weapon/LEPistolComponent.h"

static TAutoConsoleVariable<int32> CVarBlood(
	TEXT("le.Weapon.Blood"), 1,
	TEXT("0: no blood (drops, mist, stains, holes)."),
	ECVF_Default);

namespace LEBlood
{
	enum class EStain : uint8 { Splash, Spray, Pool, Hole }; // cells of T_LE_Blood (Tools/make_blood.py)
	constexpr int32 MaxStains = 48;
	constexpr int32 MaxHoles = 5; // on one body
	constexpr float StainLife = 45.f;

	template <typename T>
	T* Asset(const TCHAR* Name)
	{
		static TMap<FString, TWeakObjectPtr<UObject>> Known;
		TWeakObjectPtr<UObject>& Slot = Known.FindOrAdd(Name);
		if (!Slot.IsValid())
		{
			Slot = LoadObject<T>(nullptr, *FString::Printf(TEXT("/Game/LastExit/Weapons/Pistol/%s.%s"), Name, Name));
		}
		return Cast<T>(Slot.Get());
	}

	UDecalComponent* Dress(UDecalComponent* Decal, EStain Kind)
	{
		if (Decal)
		{
			if (UMaterialInstanceDynamic* MID = Decal->CreateDynamicMaterialInstance())
			{
				MID->SetScalarParameterValue(TEXT("Cell"), static_cast<float>(Kind));
			}
			Decal->SetFadeScreenSize(0.004f);
			Decal->SetFadeOut(StainLife * 0.8f, StainLife * 0.2f, false);
		}
		return Decal;
	}

	/** On walls and floors; the oldest make room. */
	void Stain(UWorld* World, const FHitResult& Hit, EStain Kind, float Radius)
	{
		static TArray<TWeakObjectPtr<UDecalComponent>> Ring;
		UMaterialInterface* Material = Asset<UMaterialInterface>(TEXT("M_LE_Blood"));
		if (!Material || !Hit.bBlockingHit)
		{
			return;
		}
		const FRotator Into = FRotationMatrix::MakeFromX(-Hit.ImpactNormal).Rotator();
		UDecalComponent* Decal = Dress(UGameplayStatics::SpawnDecalAtLocation(World, Material, FVector(12.0, Radius, Radius), Hit.ImpactPoint,
			FRotator(Into.Pitch, Into.Yaw, FMath::FRandRange(0.f, 360.f)), StainLife), Kind);
		if (!Decal)
		{
			return;
		}
		Ring.RemoveAll([](const TWeakObjectPtr<UDecalComponent>& D) { return !D.IsValid(); });
		if (Ring.Num() >= MaxStains)
		{
			Ring[0]->DestroyComponent();
			Ring.RemoveAt(0);
		}
		Ring.Add(Decal);
	}

	bool Trace(UWorld* World, const FVector& From, const FVector& To, const AActor* Ignore, FHitResult& Out)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LEBlood), false, Ignore);
		return World->LineTraceSingleByObjectType(Out, From, To, FCollisionObjectQueryParams(ECC_WorldStatic), Params);
	}

	void Mist(UWorld* World, const FVector& At, const FVector& Velocity, float Size, float Life, float Alpha)
	{
		static const TCHAR* PlanePath = TEXT("/Engine/BasicShapes/Plane.Plane");
		UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, PlanePath);
		UMaterialInterface* Material = Asset<UMaterialInterface>(TEXT("M_LE_Puff"));
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ALEImpactPuff* Puff = Plane && Material ? World->SpawnActor<ALEImpactPuff>(At, FRotator::ZeroRotator, Params) : nullptr)
		{
			Puff->Setup(Plane, Material, FLinearColor(0.07f, 0.006f, 0.005f, Alpha), Size, Life, Velocity);
		}
	}
}

ALEBloodSpray::ALEBloodSpray()
{
	PrimaryActorTick.bCanEverTick = true;
	Drops = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Drops"));
	RootComponent = Drops;
	Drops->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Drops->SetCastShadow(false);
	Drops->SetCanEverAffectNavigation(false);
	Drops->bAffectDistanceFieldLighting = false;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Ball(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	Drops->SetStaticMesh(Ball.Object);
	SetLifeSpan(1.2f);
}

void ALEBloodSpray::Burst(const FVector& Direction, int32 Count, const FVector2f& Speed, float Cone)
{
	Drops->SetMaterial(0, LEBlood::Asset<UMaterialInterface>(TEXT("M_LE_BloodDrop")));
	for (int32 i = 0; i < Count; ++i)
	{
		FDrop D;
		D.Velocity = FMath::VRandCone(Direction, FMath::DegreesToRadians(Cone)) * FMath::FRandRange(Speed.X, Speed.Y) + FVector(0.0, 0.0, FMath::FRandRange(20.f, 110.f));
		D.Place = GetActorLocation() + D.Velocity * 0.012;
		D.Size = 0.35f + 1.25f * FMath::Square(FMath::FRand());
		Flying.Add(D);
		Drops->AddInstance(FTransform(FQuat::Identity, D.Place, FVector(D.Size / 100.f)), true);
	}
	Tick(0.f);
}

void ALEBloodSpray::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	const float Left = 1.f - FMath::SmoothStep(0.55f, 1.05f, Age);
	for (int32 i = 0; i < Flying.Num(); ++i)
	{
		FDrop& D = Flying[i];
		D.Velocity += FVector(0.0, 0.0, -980.0 * DeltaSeconds) - D.Velocity * (0.9 * DeltaSeconds);
		D.Place += D.Velocity * DeltaSeconds;
		// Long while it is fast, round when it slows down.
		const double Long = 1.0 + FMath::Min(5.0, D.Velocity.Size() / 110.0), S = D.Size * Left / 100.0;
		Drops->UpdateInstanceTransform(i, FTransform(FRotationMatrix::MakeFromX(D.Velocity).ToQuat(), D.Place, FVector(S * Long, S * 0.8, S * 0.8)), true, i == Flying.Num() - 1, true);
	}
}

void LEHitEffects::Bullet(const UObject* WorldContext, const FVector& At, const FVector& Normal, const FVector& Direction, AActor* Target, FName Bone, ELEHitRegion Region, bool bOwnShot)
{
	using namespace LEBlood;
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (ULEWorldSoundSubsystem* Sound = World->GetSubsystem<ULEWorldSoundSubsystem>())
	{
		Sound->PlayHit(Region, At, bOwnShot);
	}
	const APlayerController* PC = World->GetFirstPlayerController();
	const double Away = PC && PC->PlayerCameraManager ? FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), At) : 0.0;
	if (CVarBlood.GetValueOnGameThread() == 0 || Away > 4500.0)
	{
		return;
	}
	const bool bHead = Region == ELEHitRegion::Head;
	const float Much = bHead ? 1.5f : LEZombie::IsArm(Region) || LEZombie::IsLeg(Region) ? 0.7f : 1.f;
	const FVector Exit = At + Direction * (bHead ? 17.0 : 24.0);
	Mist(World, At + Normal * 3.0, Normal * 90.0 + FMath::VRand() * 20.0, FMath::FRandRange(9.f, 14.f), 0.26f, 0.75f);
	Mist(World, Exit, Direction * 190.0 + FMath::VRand() * 30.0, FMath::FRandRange(18.f, 26.f) * Much, 0.42f, 0.7f);
	Mist(World, Exit, Direction * 330.0 + FMath::VRand() * 50.0, FMath::FRandRange(24.f, 36.f) * Much, 0.6f, 0.4f);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ALEBloodSpray* Spray = Away < 2500.0 ? World->SpawnActor<ALEBloodSpray>(Exit, FRotator::ZeroRotator, Params) : nullptr)
	{
		Spray->Burst(Direction, FMath::RoundToInt(16.f * Much), FVector2f(160.f, 620.f), 24.f);
	}
	if (ALEBloodSpray* Back = Away < 1200.0 ? World->SpawnActor<ALEBloodSpray>(At + Normal * 2.0, FRotator::ZeroRotator, Params) : nullptr)
	{
		Back->Burst(Normal, FMath::RoundToInt(6.f * Much), FVector2f(90.f, 260.f), 38.f);
	}

	// What stands and lies behind it.
	FHitResult Hit;
	if (Trace(World, At, At + (Direction - FVector(0.0, 0.0, 0.08)) * 420.0, Target, Hit))
	{
		Stain(World, Hit, EStain::Spray, FMath::Clamp(22.f + 0.12f * Hit.Distance, 24.f, 62.f) * FMath::Sqrt(Much));
		if (ULEWorldSoundSubsystem* Sound = Hit.Distance < 250.f ? World->GetSubsystem<ULEWorldSoundSubsystem>() : nullptr)
		{
			Sound->PlaySplat(Hit.ImpactPoint);
		}
	}
	for (int32 i = 0; i < 2; ++i)
	{
		const FVector From = At + Direction * FMath::FRandRange(35.f, 150.f) + FMath::VRand() * 18.0;
		if (Trace(World, From, From - FVector(0.0, 0.0, 260.0), Target, Hit))
		{
			Stain(World, Hit, EStain::Splash, FMath::FRandRange(9.f, 21.f) * Much);
		}
	}

	// The hole goes with the body.
	const ACharacter* Body = Cast<ACharacter>(Target);
	const ALECharacter* Player = Cast<ALECharacter>(Target);
	USkeletalMeshComponent* Mesh = Player ? Player->GetVisibleBody() : Body ? Body->GetMesh() : nullptr;
	UMaterialInterface* Material = Asset<UMaterialInterface>(TEXT("M_LE_Blood"));
	if (Mesh && Material && !Bone.IsNone() && Mesh->GetBoneIndex(Bone) != INDEX_NONE && !(Player && Player->IsLocallyControlled()))
	{
		TArray<UDecalComponent*> Holes;
		for (USceneComponent* Child : Mesh->GetAttachChildren())
		{
			if (UDecalComponent* D = Cast<UDecalComponent>(Child)) { Holes.Add(D); }
		}
		if (Holes.Num() >= MaxHoles)
		{
			Holes[0]->DestroyComponent();
		}
		const FRotator Into = FRotationMatrix::MakeFromX(Direction).Rotator();
		const float Radius = (bHead ? 7.f : 11.f) * FMath::FRandRange(0.85f, 1.2f);
		// The hit shapes stand off the skin by some centimetres: deep enough to reach it.
		Dress(UGameplayStatics::SpawnDecalAttached(Material, FVector(20.0, Radius, Radius), Mesh, Bone, At + Direction * 9.0, FRotator(Into.Pitch, Into.Yaw, FMath::FRandRange(0.f, 360.f)),
			EAttachLocation::KeepWorldPosition, StainLife), EStain::Hole);
	}

	// It bleeds where it comes to lie.
	if (Body && !Player)
	{
		FTimerHandle Handle;
		TWeakObjectPtr<const ACharacter> Weak(Body);
		World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([Weak, Bone]()
		{
			FHitResult Ground;
			const ACharacter* Down = Weak.Get();
			const FVector From = Down ? (Bone.IsNone() ? Down->GetActorLocation() : Down->GetMesh()->GetSocketLocation(Bone)) + FVector(0.0, 0.0, 30.0) : FVector::ZeroVector;
			if (Down && Trace(Down->GetWorld(), From, From - FVector(0.0, 0.0, 250.0), Down, Ground))
			{
				Stain(Down->GetWorld(), Ground, EStain::Pool, FMath::FRandRange(26.f, 42.f));
			}
		}), 2.2f, false);
	}
}

void LEHitEffects::Boot(const UObject* WorldContext, const FVector& At, bool bPredicted)
{
	static double LastPredicted = -10.0;
	static FVector LastPlace = FVector::ZeroVector;
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	if (!bPredicted && Now - LastPredicted < 0.7 && Now >= LastPredicted && FVector::Dist(At, LastPlace) < 400.0)
	{
		return; // the kicker has heard it
	}
	if (bPredicted)
	{
		LastPredicted = Now;
		LastPlace = At;
	}
	if (ULEWorldSoundSubsystem* Sound = World->GetSubsystem<ULEWorldSoundSubsystem>())
	{
		Sound->PlayHit(ELEHitRegion::Boot, At, bPredicted);
	}
}
