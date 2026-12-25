#include "Player/LEAbilityComponent.h"

#include "AI/LEZombieCharacter.h"
#include "AI/LEZombieSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/LETypes.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Movement/LECharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "Player/LEBodycamComponent.h"
#include "Player/LECharacter.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "Weapon/LEAnimNodesWeapon.h"
#include "Weapon/LEHitEffects.h"

namespace LEKick
{
	constexpr float Length = 0.62f; // knee up, out, back down
	constexpr float Impact = 0.21f;
}

ULEAbilityComponent::ULEAbilityComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

void ULEAbilityComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ULEAbilityComponent, KickSerial, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(ULEAbilityComponent, RopePoint, COND_SkipOwner);
}

ALECharacter* ULEAbilityComponent::GetLECharacter() const
{
	return Cast<ALECharacter>(GetOwner());
}

void ULEAbilityComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	LatchSound = LoadObject<USoundBase>(nullptr, TEXT("/Game/LastExit/Audio/S_Step_Metal_1.S_Step_Metal_1"));
	Rope = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("GrappleRope"));
	Rope->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	if (UMaterialInterface* Dark = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/LastExit/Environment/ForestCity/Materials/MI_FC_Rust.MI_FC_Rust")))
	{
		Rope->SetMaterial(0, Dark);
	}
	Rope->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Rope->SetCastShadow(false);
	Rope->SetCanEverAffectNavigation(false);
	Rope->SetUsingAbsoluteLocation(true);
	Rope->SetUsingAbsoluteRotation(true);
	Rope->SetUsingAbsoluteScale(true);
	Rope->SetupAttachment(GetOwner()->GetRootComponent());
	Rope->SetVisibility(false);
	Rope->RegisterComponent();
}

void ULEAbilityComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(KickTimer);
		GetWorld()->GetTimerManager().ClearTimer(FeelTimer);
	}
	Super::EndPlay(EndPlayReason);
}

bool ULEAbilityComponent::CanAct() const
{
	const ALECharacter* Character = GetLECharacter();
	const ULECharacterMovementComponent* Move = Character ? Character->GetLEMovement() : nullptr;
	return Move && !Character->IsIncapacitated() && !Move->IsTraversing() && !Move->IsOnLadder();
}

void ULEAbilityComponent::PlayAt(USoundBase* Sound, const FVector& At, float Volume, float Pitch) const
{
	if (Sound && GetNetMode() != NM_DedicatedServer)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, At, FRotator::ZeroRotator, Volume, Pitch);
	}
}

// ------------------------------------------------------------------------------------------------ kick

float ULEAbilityComponent::GetKickCooldownRemaining() const
{
	return GetWorld() ? FMath::Max(0.f, KickCooldown - static_cast<float>(GetWorld()->GetTimeSeconds() - KickStart)) : 0.f;
}

void ULEAbilityComponent::Kick()
{
	ALECharacter* Character = GetLECharacter();
	const ULECharacterMovementComponent* Move = Character ? Character->GetLEMovement() : nullptr;
	if (!CanAct() || Move->IsSliding() || GetKickCooldownRemaining() > 0.f)
	{
		return;
	}
	KickStart = GetWorld()->GetTimeSeconds();
	if (ULEBodycamComponent* Bodycam = Character->FindComponentByClass<ULEBodycamComponent>())
	{
		Bodycam->AddTraversalJolt(-1.6f);
	}
	Server_Kick();
	GetWorld()->GetTimerManager().SetTimer(FeelTimer, this, &ULEAbilityComponent::FeelKick, LEKick::Impact, false);
}

void ULEAbilityComponent::FeelKick()
{
	// The kicker's own machine does not wait for the server to feel the boot land.
	TArray<APawn*> Targets;
	if (!CanAct() || !FindKickTargets(Targets))
	{
		return;
	}
	ALECharacter* Character = GetLECharacter();
	LEHitEffects::Boot(this, FMath::Lerp(Character->GetActorLocation(), Targets[0]->GetActorLocation(), 0.6), true);
	if (ULEBodycamComponent* Bodycam = Character->FindComponentByClass<ULEBodycamComponent>())
	{
		Bodycam->AddTraversalJolt(2.9f);
		Bodycam->AddWeaponJolt(1.4f);
	}
}

void ULEAbilityComponent::Server_Kick_Implementation()
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (!CanAct() || Now - LastServerKick < KickCooldown - 0.4f)
	{
		return;
	}
	LastServerKick = Now;
	KickStart = Now;
	KickSerial = KickSerial == 255 ? 1 : KickSerial + 1;
	GetWorld()->GetTimerManager().SetTimer(KickTimer, this, &ULEAbilityComponent::ApplyKickHit, LEKick::Impact, false);
}

void ULEAbilityComponent::OnRep_KickSerial()
{
	KickStart = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
}

bool ULEAbilityComponent::FindKickTargets(TArray<APawn*>& Targets) const
{
	const ALECharacter* Character = GetLECharacter();
	const FVector From = Character->GetActorLocation();
	const FVector Forward = FRotator(0.0, Character->GetBaseAimRotation().Yaw, 0.0).Vector();
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LEKick), false, Character);
	GetWorld()->OverlapMultiByObjectType(Overlaps, From + Forward * (KickReach * 0.55f), FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(KickReach * 0.7f), Params);
	for (const FOverlapResult& O : Overlaps)
	{
		APawn* Pawn = Cast<APawn>(O.GetActor());
		if (!Pawn || Targets.Contains(Pawn))
		{
			continue;
		}
		const FVector To = Pawn->GetActorLocation() - From;
		const float Dist = static_cast<float>(To.Size2D());
		if (Dist > KickReach || FMath::Abs(To.Z) > 120.0 || (Dist > 60.f && FVector::DotProduct(To.GetSafeNormal2D(), Forward) < 0.4))
		{
			continue;
		}
		FHitResult Wall;
		if (GetWorld()->LineTraceSingleByObjectType(Wall, From, Pawn->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			continue;
		}
		Targets.Add(Pawn);
	}
	Targets.Sort([&From](const APawn& A, const APawn& B) { return FVector::DistSquared(A.GetActorLocation(), From) < FVector::DistSquared(B.GetActorLocation(), From); });
	return Targets.Num() > 0;
}

void ULEAbilityComponent::ApplyKickHit()
{
	ALECharacter* Character = GetLECharacter();
	if (!CanAct())
	{
		return;
	}
	const FVector From = Character->GetActorLocation();
	const FVector Forward = FRotator(0.0, Character->GetBaseAimRotation().Yaw, 0.0).Vector();
	TArray<APawn*> Targets;
	FindKickTargets(Targets);
	int32 Down = 0;
	for (APawn* Pawn : Targets)
	{
		if (Down >= KickMaxTargets)
		{
			break;
		}
		const FVector Push = (Forward + (Pawn->GetActorLocation() - From).GetSafeNormal2D()).GetSafeNormal2D();
		if (ALEZombieCharacter* Zombie = Cast<ALEZombieCharacter>(Pawn))
		{
			if (Zombie->IsLimp())
			{
				Zombie->Stomp(Push, 30.f, Character->GetController());
				++Down;
			}
			else
			{
				Down += Zombie->Stun(Push, KickStunTime, Character, ELEHitRegion::Boot) ? 1 : 0;
			}
		}
		else if (ALECharacter* Other = Cast<ALECharacter>(Pawn))
		{
			Down += !Character->IsFriendlyTo(Other) && Other->ApplyKnockdown(Push, 0.2f) ? 1 : 0;
		}
	}
	KickHits += Down;
	ULEZombieStatics::ReportNoise(this, From, 700.f, Character, TEXT("Footstep"));
	UE_LOG(LogLastExitGame, Display, TEXT("[Server] %s kicked: %d in reach, %d down"), *Character->GetName(), Targets.Num(), Down);
}

void ULEAbilityComponent::AddToPose(FLEWeaponBodyPose& Pose) const
{
	const float T = GetWorld() ? static_cast<float>(GetWorld()->GetTimeSeconds() - KickStart) : 1000.f;
	if (T < 0.f || T > LEKick::Length)
	{
		return;
	}
	// Right ankle in the space of the visible body (faces +Y, its right is -X, feet at 0).
	const FVector Rest(-12.0, 0.0, 9.0), Knee(-11.0, 22.0, 62.0), Out(-5.0, 86.0, 92.0);
	const float Up = FMath::SmoothStep(0.f, 0.12f, T), Extend = FMath::SmoothStep(0.10f, LEKick::Impact, T) * (1.f - FMath::SmoothStep(0.30f, 0.44f, T));
	const float Lower = FMath::SmoothStep(0.40f, LEKick::Length, T);
	Pose.Kick = FMath::Min(Up, 1.f - FMath::SmoothStep(0.50f, LEKick::Length, T));
	Pose.KickFoot = FMath::Lerp(FMath::Lerp(FMath::Lerp(Rest, Knee, static_cast<double>(Up)), Out, static_cast<double>(Extend)), Rest, static_cast<double>(Lower));
}

// ------------------------------------------------------------------------------------------------ hook

void ULEAbilityComponent::Grapple()
{
	ALECharacter* Character = GetLECharacter();
	ULECharacterMovementComponent* Move = Character ? Character->GetLEMovement() : nullptr;
	FVector Point;
	if (!CanAct() || Move->IsGrappling() || Move->GetGrappleCooldownRemaining() > 0.f || !Move->FindGrapplePoint(Point))
	{
		return;
	}
	Move->SetGrappleInput(true);
}

void ULEAbilityComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const ALECharacter* Character = GetLECharacter();
	const ULECharacterMovementComponent* Move = Character ? Character->GetLEMovement() : nullptr;
	if (!Move)
	{
		return;
	}
	const bool bKnows = Character->HasAuthority() || Character->IsLocallyControlled();
	const FVector Point = bKnows ? (Move->IsGrappling() ? Move->GetGrapplePoint() : FVector::ZeroVector) : FVector(RopePoint);
	if (Character->HasAuthority() && !FVector(RopePoint).Equals(Point, 2.0))
	{
		RopePoint = Point;
	}
	UpdateRope(Point);
}

void ULEAbilityComponent::UpdateRope(const FVector& Point)
{
	if (!Rope)
	{
		return;
	}
	const bool bOut = !Point.IsNearlyZero();
	if (bOut && !bRopeOut)
	{
		PlayAt(LatchSound, Point, 1.f, 0.9f);
	}
	bRopeOut = bOut;
	Rope->SetVisibility(bOut);
	if (!bOut)
	{
		return;
	}
	const ALECharacter* Character = GetLECharacter();
	const FRotator Look = Character->IsLocallyControlled() ? Character->GetCamera()->GetComponentRotation() : Character->GetBaseAimRotation();
	const FVector Hand = Character->IsLocallyControlled()
		? Character->GetCamera()->GetComponentLocation() + Look.RotateVector(FVector(24.0, -20.0, -26.0))
		: Character->GetActorLocation() + FRotator(0.0, Look.Yaw, 0.0).RotateVector(FVector(30.0, -20.0, 35.0));
	const FVector Along = Point - Hand;
	const double Length = Along.Size();
	if (Length < 5.0)
	{
		Rope->SetVisibility(false);
		return;
	}
	Rope->SetWorldLocationAndRotation(Hand + Along * 0.5, FRotationMatrix::MakeFromZ(Along).ToQuat());
	Rope->SetWorldScale3D(FVector(0.016, 0.016, Length / 100.0)); // the engine cylinder is 1 m in every direction
}
