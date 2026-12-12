#include "AI/LEZombieCharacter.h"

#include "AI/LEZombieAIController.h"
#include "AI/LEZombieAnimInstance.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Core/LETypes.h"
#include "Net/UnrealNetwork.h"
#include "Player/LECharacter.h"
#include "Player/LEVitalsComponent.h"
#include "TimerManager.h"

namespace
{
	enum class EZombieAction : uint8 { Attack, Hit, Scream };
	const TCHAR* ZombieRoot = TEXT("/Game/LastExit/Characters/Zombies/Mixamo");
}

ALEZombieCharacter::ALEZombieCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetNetUpdateFrequency(20.f);
	SetMinNetUpdateFrequency(5.f);

	AIControllerClass = ALEZombieAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	GetCapsuleComponent()->InitCapsuleSize(38.f, 92.f);

	bUseControllerRotationYaw = false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0.f, 300.f, 0.f);
	Move->MaxWalkSpeed = WanderSpeed;
	Move->MaxAcceleration = 900.f;
	Move->BrakingDecelerationWalking = 900.f;
	Move->NavAgentProps.bCanJump = false;
	Move->NavAgentProps.bCanCrouch = false;
	Move->MaxStepHeight = 45.f;
	Move->bUseRVOAvoidance = true;
	Move->AvoidanceConsiderationRadius = 300.f;
	Move->SetWalkableFloorAngle(50.f);

	// Mixamo meshes face +Y and stand on their origin: turn and lower them into the capsule.
	USkeletalMeshComponent* Body = GetMesh();
	Body->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -92.f), FRotator(0.f, -90.f, 0.f));
	Body->SetRelativeScale3D(FVector(0.9f)); // the Warzombie model is ~2.07 m tall
	Body->SetAnimInstanceClass(ULEZombieAnimInstance::StaticClass());
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickMontagesWhenNotRendered;
	Body->SetCollisionProfileName(TEXT("CharacterMesh"));
	Body->bEnableUpdateRateOptimizations = true;

	const FString Root(ZombieRoot);
	ZombieMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(Root + TEXT("/SK_Warzombie.SK_Warzombie")));
	IdleAnim = TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(Root + TEXT("/Anims/A_Zombie_Idle.A_Zombie_Idle")));
	WalkAnim = TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(Root + TEXT("/Anims/A_Zombie_Walk_InPlace.A_Zombie_Walk_InPlace")));
	RunAnim = TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(Root + TEXT("/Anims/A_Zombie_Run_InPlace.A_Zombie_Run_InPlace")));
	AttackAnims.Add(TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(Root + TEXT("/Anims/A_Zombie_Attack.A_Zombie_Attack"))));
	AttackAnims.Add(TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(Root + TEXT("/Anims/A_Zombie_Neck_Bite.A_Zombie_Neck_Bite"))));
	HitAnim = TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(Root + TEXT("/Anims/A_Zombie_Reaction_Hit.A_Zombie_Reaction_Hit")));
	DeathAnims.Add(TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(Root + TEXT("/Anims/A_Zombie_Death.A_Zombie_Death"))));
	DeathAnims.Add(TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(Root + TEXT("/Anims/A_Zombie_Dying.A_Zombie_Dying"))));
	ScreamAnim = TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(Root + TEXT("/Anims/A_Zombie_Scream.A_Zombie_Scream")));
}

void ALEZombieCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALEZombieCharacter, ZombieType);
	DOREPLIFETIME(ALEZombieCharacter, Health);
	DOREPLIFETIME(ALEZombieCharacter, bDead);
	DOREPLIFETIME(ALEZombieCharacter, DeathIndex);
}

void ALEZombieCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	SetupVisuals();
}

void ALEZombieCharacter::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		Health = MaxHealth;
	}
	ApplyMovementSpeeds();
}

void ALEZombieCharacter::SetupVisuals()
{
	USkeletalMeshComponent* Body = GetMesh();
	if (USkeletalMesh* ZombieAsset = ZombieMesh.LoadSynchronous())
	{
		Body->SetSkeletalMeshAsset(ZombieAsset);
	}
	else
	{
		UE_LOG(LogLastExitGame, Warning, TEXT("Zombie mesh %s is missing (run Tools/import_mixamo.py)."), *ZombieMesh.ToString());
	}
	if (ULEZombieAnimInstance* Anim = Cast<ULEZombieAnimInstance>(Body->GetAnimInstance()))
	{
		Anim->IdleSequence = IdleAnim.LoadSynchronous();
		Anim->WalkSequence = WalkAnim.LoadSynchronous();
		Anim->RunSequence = RunAnim.LoadSynchronous();
		Anim->WalkAnimSpeed = WalkAnimSpeed;
		Anim->RunAnimSpeed = RunAnimSpeed;
	}
	// Preload the one-shot animations so the first attack does not hitch.
	for (const TSoftObjectPtr<UAnimSequenceBase>& Anim : AttackAnims) { Anim.LoadSynchronous(); }
	for (const TSoftObjectPtr<UAnimSequenceBase>& Anim : DeathAnims) { Anim.LoadSynchronous(); }
	HitAnim.LoadSynchronous();
	ScreamAnim.LoadSynchronous();
}

void ALEZombieCharacter::SetZombieType(ELEZombieType NewType)
{
	ZombieType = NewType;
	ApplyMovementSpeeds();
}

void ALEZombieCharacter::OnRep_ZombieType()
{
	ApplyMovementSpeeds();
}

void ALEZombieCharacter::SetChasing(bool bChasing)
{
	bChasingSpeed = bChasing;
	ApplyMovementSpeeds();
}

void ALEZombieCharacter::ApplyMovementSpeeds()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move)
	{
		return;
	}
	const float Chase = ZombieType == ELEZombieType::Runner ? RunnerChaseSpeed : WalkerChaseSpeed;
	Move->MaxWalkSpeed = bChasingSpeed ? Chase : WanderSpeed;
	Move->MaxAcceleration = ZombieType == ELEZombieType::Runner ? 1600.f : 700.f;
}

bool ALEZombieCharacter::IsAttacking() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < AttackEndTime;
}

bool ALEZombieCharacter::IsInAttackRange(const AActor* Target) const
{
	if (!Target)
	{
		return false;
	}
	const FVector Delta = Target->GetActorLocation() - GetActorLocation();
	return Delta.Size2D() <= AttackRange && FMath::Abs(Delta.Z) < 120.f;
}

bool ALEZombieCharacter::TryAttack(AActor* Target)
{
	UWorld* World = GetWorld();
	if (!HasAuthority() || bDead || !World || !IsInAttackRange(Target))
	{
		return false;
	}
	const double Now = World->GetTimeSeconds();
	if (Now - LastAttackTime < AttackCooldown || IsAttacking())
	{
		return false;
	}
	LastAttackTime = Now;

	// Face the target, stop, and play the swing everywhere.
	FRotator Face = (Target->GetActorLocation() - GetActorLocation()).Rotation();
	SetActorRotation(FRotator(0.f, Face.Yaw, 0.f));
	GetCharacterMovement()->StopMovementImmediately();
	const uint8 Index = AttackAnims.Num() > 0 ? static_cast<uint8>(FMath::RandRange(0, AttackAnims.Num() - 1)) : 0;
	float Length = 1.2f;
	if (AttackAnims.IsValidIndex(Index))
	{
		if (const UAnimSequenceBase* Seq = AttackAnims[Index].Get())
		{
			Length = FMath::Clamp(Seq->GetPlayLength(), 0.6f, 2.5f);
		}
	}
	AttackEndTime = Now + Length;
	Multicast_PlayAction(static_cast<uint8>(EZombieAction::Attack), Index);

	World->GetTimerManager().SetTimer(AttackHitTimer, FTimerDelegate::CreateUObject(this, &ALEZombieCharacter::ApplyAttackHit, TWeakObjectPtr<AActor>(Target)),
		FMath::Min(AttackHitDelay, Length * 0.6f), false);
	return true;
}

void ALEZombieCharacter::ApplyAttackHit(TWeakObjectPtr<AActor> Target)
{
	AActor* Victim = Target.Get();
	if (bDead || !Victim)
	{
		return;
	}
	// The hit lands only if the player is still in reach and in front: sidestepping or vaulting away dodges it.
	const FVector To = Victim->GetActorLocation() - GetActorLocation();
	const bool bInFront = FVector::DotProduct(To.GetSafeNormal2D(), GetActorForwardVector()) > 0.25f;
	if (!bInFront || To.Size2D() > AttackRange + 30.f || FMath::Abs(To.Z) > 130.f)
	{
		return;
	}
	const float Damage = ZombieType == ELEZombieType::Runner ? RunnerAttackDamage : WalkerAttackDamage;
	if (ULEVitalsComponent* Vitals = Victim->FindComponentByClass<ULEVitalsComponent>())
	{
		Vitals->ApplyDamage(Damage);
		UE_LOG(LogLastExitGame, Display, TEXT("[Server] %s hit %s for %.0f (hp now %.0f)"), *GetName(), *Victim->GetName(), Damage, Vitals->GetHealth());
	}
}

void ALEZombieCharacter::PlayScream()
{
	if (HasAuthority() && !bDead && !ScreamAnim.IsNull())
	{
		Multicast_PlayAction(static_cast<uint8>(EZombieAction::Scream), 0);
	}
}

void ALEZombieCharacter::Multicast_PlayAction_Implementation(uint8 Action, uint8 Index)
{
	PlayActionLocal(Action, Index);
}

void ALEZombieCharacter::PlayActionLocal(uint8 Action, uint8 Index)
{
	if (bDead || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	ULEZombieAnimInstance* Anim = GetMesh() ? Cast<ULEZombieAnimInstance>(GetMesh()->GetAnimInstance()) : nullptr;
	if (!Anim)
	{
		return;
	}
	UAnimSequenceBase* Sequence = nullptr;
	switch (static_cast<EZombieAction>(Action))
	{
	case EZombieAction::Attack: Sequence = AttackAnims.IsValidIndex(Index) ? AttackAnims[Index].Get() : nullptr; break;
	case EZombieAction::Hit: Sequence = HitAnim.Get(); break;
	case EZombieAction::Scream: Sequence = ScreamAnim.Get(); break;
	}
	Anim->PlayOneShot(Sequence, false);
}

float ALEZombieCharacter::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (!HasAuthority() || bDead || DamageAmount <= 0.f)
	{
		return 0.f;
	}
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	Health = FMath::Max(0.f, Health - DamageAmount);
	if (Health <= 0.f)
	{
		Kill(DamageCauser);
	}
	else
	{
		Multicast_PlayAction(static_cast<uint8>(EZombieAction::Hit), 0);
		if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(GetController()))
		{
			AI->NotifyDamaged(EventInstigator ? EventInstigator->GetPawn() : DamageCauser);
		}
	}
	return Applied > 0.f ? Applied : DamageAmount;
}

void ALEZombieCharacter::Kill(AActor* Killer)
{
	if (!HasAuthority() || bDead)
	{
		return;
	}
	Health = 0.f;
	DeathIndex = DeathAnims.Num() > 0 ? static_cast<uint8>(FMath::RandRange(0, DeathAnims.Num() - 1)) : 0;
	bDead = true;
	EnterDeathState();
	OnDied.Broadcast(this);
	if (AController* AI = GetController())
	{
		AI->UnPossess();
		AI->Destroy();
	}
	SetLifeSpan(CorpseLifeSpan);
}

void ALEZombieCharacter::OnRep_Dead()
{
	if (bDead)
	{
		EnterDeathState();
	}
}

void ALEZombieCharacter::EnterDeathState()
{
	GetWorldTimerManager().ClearTimer(AttackHitTimer);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	ULEZombieAnimInstance* Anim = Cast<ULEZombieAnimInstance>(GetMesh()->GetAnimInstance());
	UAnimSequenceBase* Death = DeathAnims.IsValidIndex(DeathIndex) ? DeathAnims[DeathIndex].Get() : nullptr;
	if (Anim && Death)
	{
		Anim->PlayOneShot(Death, true); // holds the last frame until the corpse is removed
	}
	else
	{
		GetMesh()->SetCollisionProfileName(TEXT("Ragdoll"));
		GetMesh()->SetSimulatePhysics(true);
	}
}
