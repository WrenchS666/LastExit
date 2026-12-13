#include "AI/LEZombieCharacter.h"

#include "AI/LEZombieAIController.h"
#include "AI/LEZombieAnimInstance.h"
#include "AI/LEZombieSpawnZone.h"
#include "AI/LEZombieSubsystem.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/LETypes.h"
#include "Engine/DamageEvents.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "Net/UnrealNetwork.h"
#include "Player/LECharacter.h"
#include "Player/LEVitalsComponent.h"
#include "TimerManager.h"

static TAutoConsoleVariable<int32> CVarZombieHitClips(
	TEXT("le.Zombies.HitClips"), 1,
	TEXT("0: hit reactions use only the procedural flinch (no full-body clips). Server-side, for tests and tuning."),
	ECVF_Default);

namespace
{
	enum class EZombieAction : uint8 { Attack, Scream };
	const TCHAR* ZombieRoot = TEXT("/Game/LastExit/Characters/Zombies/Mixamo");

	TSoftObjectPtr<UAnimSequenceBase> ZombieAnim(const TCHAR* Name)
	{
		return TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(FString::Printf(TEXT("%s/Anims/%s.%s"), ZombieRoot, Name, Name)));
	}

	/** Loads a soft reference once per process; a missing optional asset (e.g. a hit clip that was never imported)
	 *  is remembered so it is not searched for, and warned about, on every spawn. */
	template <typename T>
	T* LoadOptional(const TSoftObjectPtr<T>& Ref)
	{
		static TSet<FSoftObjectPath> Missing;
		if (Ref.IsNull() || Missing.Contains(Ref.ToSoftObjectPath()))
		{
			return nullptr;
		}
		if (T* Loaded = Ref.Get())
		{
			return Loaded;
		}
		T* Loaded = Ref.LoadSynchronous();
		if (!Loaded)
		{
			Missing.Add(Ref.ToSoftObjectPath());
		}
		return Loaded;
	}

	const TCHAR* SideName(ELEHitSide Side)
	{
		switch (Side)
		{
		case ELEHitSide::Front: return TEXT("Front");
		case ELEHitSide::Back: return TEXT("Back");
		case ELEHitSide::Left: return TEXT("Left");
		default: return TEXT("Right");
		}
	}
}

ALEZombieCharacter::ALEZombieCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetNetUpdateFrequency(20.f);
	SetMinNetUpdateFrequency(4.f);
	// Clients more than 130 m away never receive this zombie (the director keeps the population within ~110 m).
	SetNetCullDistanceSquared(FMath::Square(13000.f));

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
	// A zombie standing on the floor does not need to re-find it every frame.
	Move->bAlwaysCheckFloor = false;

	// Mixamo meshes face +Y and stand on their origin: turn and lower them into the capsule.
	USkeletalMeshComponent* Body = GetMesh();
	Body->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -92.f), FRotator(0.f, -90.f, 0.f));
	Body->SetRelativeScale3D(FVector(0.9f)); // the Warzombie model is ~2.07 m tall
	Body->SetAnimInstanceClass(ULEZombieAnimInstance::StaticClass());
	// Not rendered -> no pose update (one-shots are not montages, so they pause as well; the server never needs the pose).
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickMontagesWhenNotRendered;
	Body->SetCollisionProfileName(TEXT("CharacterMesh"));
	// Update rate optimisation: distant / small-on-screen zombies evaluate their animation less often and interpolate.
	Body->bEnableUpdateRateOptimizations = true;
	// Bounds from the physics asset instead of every bone every frame.
	Body->bComponentUseFixedSkelBounds = true;
	Body->LDMaxDrawDistance = 12000.f;
	Body->SetCachedMaxDrawDistance(12000.f);
	Body->bCastDynamicShadow = true;
	Body->bAffectDistanceFieldLighting = false;

	const FString Root(ZombieRoot);
	ZombieMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(Root + TEXT("/SK_Warzombie.SK_Warzombie")));
	IdleAnim = ZombieAnim(TEXT("A_Zombie_Idle"));
	FeedingAnims.Add(ZombieAnim(TEXT("A_Zombie_Biting")));
	FeedingAnims.Add(ZombieAnim(TEXT("A_Zombie_Biting_2")));
	WalkAnim = ZombieAnim(TEXT("A_Zombie_Walk_InPlace"));
	RunAnim = ZombieAnim(TEXT("A_Zombie_Run_InPlace"));
	AttackAnims.Add(ZombieAnim(TEXT("A_Zombie_Attack")));
	AttackAnims.Add(ZombieAnim(TEXT("A_Zombie_Neck_Bite")));
	// Indexed by ELEHitSide (Front, Back, Left, Right).
	HitAnims.Add(ZombieAnim(TEXT("A_Zombie_Hit_Front")));
	HitAnims.Add(ZombieAnim(TEXT("A_Zombie_Hit_Back")));
	HitAnims.Add(ZombieAnim(TEXT("A_Zombie_Hit_Left")));
	HitAnims.Add(ZombieAnim(TEXT("A_Zombie_Hit_Right")));
	HeavyHitAnims.Add(ZombieAnim(TEXT("A_Zombie_Hit_Heavy_Front")));
	HeavyHitAnims.Add(ZombieAnim(TEXT("A_Zombie_Hit_Heavy_Back")));
	HeadHitAnim = ZombieAnim(TEXT("A_Zombie_Hit_Head"));
	DeathAnims.Add(ZombieAnim(TEXT("A_Zombie_Death")));
	DeathAnims.Add(ZombieAnim(TEXT("A_Zombie_Dying")));
	ScreamAnim = ZombieAnim(TEXT("A_Zombie_Scream"));
}

void ALEZombieCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ALEZombieCharacter, ZombieType, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ALEZombieCharacter, VariantSeed, COND_InitialOnly);
	DOREPLIFETIME(ALEZombieCharacter, DeathState);
	DOREPLIFETIME(ALEZombieCharacter, IdleVariant);
	DOREPLIFETIME(ALEZombieCharacter, HitReact);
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
		if (VariantSeed == 0)
		{
			VariantSeed = static_cast<uint8>(FMath::RandRange(1, 255));
		}
	}
	else
	{
		// Reactions that happened before this client received the zombie are not replayed.
		LastPlayedHitSerial = HitReact.Serial;
		bHitSerialInitialised = true;
	}
	ApplyMovementSpeeds();
	ApplyVariant();
	ApplyIdleVariant();
	if (ULEZombieSubsystem* Sub = ULEZombieSubsystem::Get(this))
	{
		Sub->Register(this);
	}
}

void ALEZombieCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ULEZombieSubsystem* Sub = ULEZombieSubsystem::Get(this))
	{
		Sub->Unregister(this);
	}
	Super::EndPlay(EndPlayReason);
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
	// Preload the one-shot animations so the first attack / hit does not hitch (once per process, see LoadOptional).
	for (const TSoftObjectPtr<UAnimSequenceBase>& Anim : AttackAnims) { LoadOptional(Anim); }
	for (const TSoftObjectPtr<UAnimSequenceBase>& Anim : DeathAnims) { LoadOptional(Anim); }
	for (const TSoftObjectPtr<UAnimSequenceBase>& Anim : HitAnims) { LoadOptional(Anim); }
	for (const TSoftObjectPtr<UAnimSequenceBase>& Anim : HeavyHitAnims) { LoadOptional(Anim); }
	for (const TSoftObjectPtr<UAnimSequenceBase>& Anim : FeedingAnims) { LoadOptional(Anim); }
	LoadOptional(HeadHitAnim);
	LoadOptional(ScreamAnim);
}

void ALEZombieCharacter::ApplyVariant()
{
	// Same seed on every machine -> the same zombie looks and moves the same for everyone.
	FRandomStream Rng(VariantSeed * 7919 + 13);
	const float Scale = Rng.FRandRange(0.84f, 0.97f);
	GetMesh()->SetRelativeScale3D(FVector(Scale));
	if (ULEZombieAnimInstance* Anim = Cast<ULEZombieAnimInstance>(GetMesh()->GetAnimInstance()))
	{
		Anim->RateScale = Rng.FRandRange(0.88f, 1.12f);
		Anim->PhaseOffset = Rng.FRand();
	}
}

void ALEZombieCharacter::OnRep_VariantSeed()
{
	ApplyVariant();
}

void ALEZombieCharacter::SetIdleVariant(uint8 Variant)
{
	if (!HasAuthority() || Variant == IdleVariant)
	{
		return;
	}
	WakeForReplication();
	IdleVariant = Variant;
	ApplyIdleVariant();
}

void ALEZombieCharacter::OnRep_IdleVariant()
{
	ApplyIdleVariant();
}

void ALEZombieCharacter::ApplyIdleVariant()
{
	ULEZombieAnimInstance* Anim = GetMesh() ? Cast<ULEZombieAnimInstance>(GetMesh()->GetAnimInstance()) : nullptr;
	if (!Anim)
	{
		return;
	}
	UAnimSequenceBase* Sequence = nullptr;
	if (IdleVariant > 0 && FeedingAnims.IsValidIndex(IdleVariant - 1))
	{
		Sequence = LoadOptional(FeedingAnims[IdleVariant - 1]);
	}
	Anim->IdleSequence = Sequence ? Sequence : IdleAnim.Get();
}

void ALEZombieCharacter::SetSpawnInfo(ALEZombieSpawnZone* InZone, ELEZombieBehavior InBehavior, const FVector& Home, float Leash, ALEZombieCharacter* Leader)
{
	Zone = InZone;
	Behavior = InBehavior;
	HomeLocation = Home;
	LeashRadius = Leash;
	GroupLeader = Leader;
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

void ALEZombieCharacter::WakeForReplication()
{
	if (HasAuthority() && NetDormancy != DORM_Awake)
	{
		SetNetDormancy(DORM_Awake);
	}
}

void ALEZombieCharacter::TrySleepForReplication()
{
	if (HasAuthority() && NetDormancy == DORM_Awake && !IsDead() && GetVelocity().IsNearlyZero(1.f))
	{
		// Clients keep the last replicated state (position, idle pose); any change wakes the zombie first.
		SetNetDormancy(DORM_DormantAll);
	}
}

void ALEZombieCharacter::SetLOD(ELEZombieLOD NewLOD)
{
	if (NewLOD == LOD)
	{
		return;
	}
	LOD = NewLOD;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	switch (LOD)
	{
	case ELEZombieLOD::Near:
		SetNetUpdateFrequency(20.f);
		Move->SetComponentTickInterval(0.f);
		break;
	case ELEZombieLOD::Mid:
		SetNetUpdateFrequency(10.f);
		Move->SetComponentTickInterval(0.f);
		break;
	case ELEZombieLOD::Far:
		SetNetUpdateFrequency(5.f);
		Move->SetComponentTickInterval(0.05f);
		break;
	case ELEZombieLOD::Dormant:
		SetNetUpdateFrequency(2.f);
		Move->SetComponentTickInterval(0.1f);
		break;
	}
	if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(GetController()))
	{
		AI->ApplyLOD(LOD);
	}
}

void ALEZombieCharacter::ApplyVisualLOD(float CameraDistance, float ShadowDistance, float DrawDistance)
{
	USkeletalMeshComponent* Body = GetMesh();
	if (!Body)
	{
		return;
	}
	if (!FMath::IsNearlyEqual(Body->LDMaxDrawDistance, DrawDistance))
	{
		Body->LDMaxDrawDistance = DrawDistance;
		Body->SetCachedMaxDrawDistance(DrawDistance);
	}
	// Skinned shadows are the most expensive part of a distant crowd: only near zombies cast them.
	const int8 Tier = CameraDistance < ShadowDistance ? 0 : 1;
	if (Tier != VisualTier)
	{
		VisualTier = Tier;
		Body->SetCastShadow(Tier == 0);
	}
}

bool ALEZombieCharacter::IsAttacking() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < AttackEndTime;
}

bool ALEZombieCharacter::IsStaggered() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < StaggerEndTime;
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
	if (!HasAuthority() || IsDead() || !World || !IsInAttackRange(Target) || IsStaggered())
	{
		return false;
	}
	const double Now = World->GetTimeSeconds();
	if (Now - LastAttackTime < AttackCooldown || IsAttacking())
	{
		return false;
	}
	LastAttackTime = Now;
	WakeForReplication();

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
	if (IsDead() || !Victim)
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
		UE_LOG(LogLastExitGame, Verbose, TEXT("[Server] %s hit %s for %.0f (hp now %.0f)"), *GetName(), *Victim->GetName(), Damage, Vitals->GetHealth());
	}
}

void ALEZombieCharacter::PlayScream()
{
	if (HasAuthority() && !IsDead() && !ScreamAnim.IsNull())
	{
		WakeForReplication();
		if (const UAnimSequenceBase* Seq = ScreamAnim.Get())
		{
			ScreamEndTime = GetWorld()->GetTimeSeconds() + Seq->GetPlayLength();
		}
		Multicast_PlayAction(static_cast<uint8>(EZombieAction::Scream), 0);
	}
}

void ALEZombieCharacter::Multicast_PlayAction_Implementation(uint8 Action, uint8 Index)
{
	PlayActionLocal(Action, Index);
}

void ALEZombieCharacter::PlayActionLocal(uint8 Action, uint8 Index)
{
	if (IsDead() || GetNetMode() == NM_DedicatedServer)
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
	case EZombieAction::Scream: Sequence = ScreamAnim.Get(); break;
	}
	Anim->PlayOneShot(Sequence, false);
}

// ---------------------------------------------------------------------------------------------------------------
// Damage and hit reactions (server decides, every machine plays)
// ---------------------------------------------------------------------------------------------------------------

float ALEZombieCharacter::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	// Only the server applies damage: a client calling this on its proxy changes nothing.
	if (!HasAuthority() || IsDead() || DamageAmount <= 0.f)
	{
		return 0.f;
	}
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	const float Amount = Applied > 0.f ? Applied : DamageAmount;
	Health = FMath::Max(0.f, Health - Amount);

	// Direction the hit travelled, head / heavy classification.
	FVector Travel = FVector::ZeroVector;
	bool bHead = false;
	bool bHeavy = Amount >= HeavyHitDamage;
	const double HeadHeight = GetActorLocation().Z + GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * 0.62f;
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& Point = static_cast<const FPointDamageEvent&>(DamageEvent);
		Travel = Point.ShotDirection;
		const FString Bone = Point.HitInfo.BoneName.ToString();
		bHead = Bone.Contains(TEXT("Head")) || Bone.Contains(TEXT("Neck"))
			|| (Point.HitInfo.ImpactPoint.Z > HeadHeight && !Point.HitInfo.ImpactPoint.IsZero());
	}
	else if (DamageEvent.IsOfType(FRadialDamageEvent::ClassID))
	{
		const FRadialDamageEvent& Radial = static_cast<const FRadialDamageEvent&>(DamageEvent);
		Travel = GetActorLocation() - Radial.Origin;
		bHeavy = true;
	}
	AActor* Source = DamageCauser ? DamageCauser : (EventInstigator ? EventInstigator->GetPawn() : nullptr);
	if (Travel.IsNearlyZero() && Source)
	{
		Travel = GetActorLocation() - Source->GetActorLocation();
	}
	if (Travel.IsNearlyZero())
	{
		Travel = -GetActorForwardVector();
	}

	if (Health <= 0.f)
	{
		Kill(DamageCauser);
		return Amount;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const bool bAttacking = IsAttacking();
	const bool bMoving = GetVelocity().Size2D() > 40.f;
	const bool bScreaming = Now < ScreamEndTime;
	// Full-body clip: heavy hits always (they interrupt an attack), light hits only when the zombie stands still and
	// is not busy with an attack or scream; otherwise the flinch alone keeps locomotion and actions intact.
	const bool bClip = CVarZombieHitClips.GetValueOnGameThread() != 0
		&& (bHeavy || (!bMoving && !bAttacking && !bScreaming)) && (Now - LastHitClipTime >= HitClipCooldown);
	if (bClip)
	{
		LastHitClipTime = Now;
	}
	if (bHeavy)
	{
		GetWorldTimerManager().ClearTimer(AttackHitTimer); // the swing is cancelled, its damage never lands
		AttackEndTime = FMath::Min(AttackEndTime, Now);
		StaggerEndTime = Now + StaggerTime;
		GetCharacterMovement()->StopMovementImmediately();
		if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(GetController()))
		{
			AI->NotifyStaggered(StaggerTime);
		}
	}

	WakeForReplication();
	FLEZombieHitReact React;
	React.Serial = static_cast<uint8>(HitReact.Serial == 255 ? 1 : HitReact.Serial + 1);
	React.DirectionByte = FLEZombieHitReact::QuantizeYaw(static_cast<float>(Travel.Rotation().Yaw - GetActorRotation().Yaw));
	React.Flags = (bHead ? FLEZombieHitReact::FlagHead : 0) | (bHeavy ? FLEZombieHitReact::FlagHeavy : 0) | (bClip ? FLEZombieHitReact::FlagClip : 0);
	HitReact = React;
	ForceNetUpdate();
	if (GetNetMode() != NM_DedicatedServer)
	{
		PlayHitReactLocal(React); // listen server: OnRep does not run here
	}
	LastPlayedHitSerial = React.Serial;

	// Behaviour stays as it is, except that the zombie turns on whoever shot it (existing AI rule).
	if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(GetController()))
	{
		AI->NotifyDamaged(EventInstigator ? EventInstigator->GetPawn() : DamageCauser);
	}
	return Amount;
}

void ALEZombieCharacter::OnRep_HitReact()
{
	if (!bHitSerialInitialised || !HasActorBegunPlay())
	{
		LastPlayedHitSerial = HitReact.Serial;
		bHitSerialInitialised = true;
		return;
	}
	if (HitReact.Serial != LastPlayedHitSerial)
	{
		LastPlayedHitSerial = HitReact.Serial;
		PlayHitReactLocal(HitReact);
	}
}

void ALEZombieCharacter::PlayHitReactLocal(const FLEZombieHitReact& React)
{
	if (IsDead() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	ULEZombieAnimInstance* Anim = GetMesh() ? Cast<ULEZombieAnimInstance>(GetMesh()->GetAnimInstance()) : nullptr;
	if (!Anim)
	{
		return;
	}
	const bool bHead = (React.Flags & FLEZombieHitReact::FlagHead) != 0;
	const bool bHeavy = (React.Flags & FLEZombieHitReact::FlagHeavy) != 0;
	const bool bClip = (React.Flags & FLEZombieHitReact::FlagClip) != 0;
	const float RelYaw = React.GetRelativeYaw();
	const FVector Travel = FRotator(0.f, GetActorRotation().Yaw + RelYaw, 0.f).Vector();
	Anim->TriggerFlinch(Travel, bHead, bHeavy);

	const ELEHitSide Side = LEZombie::SideFromTravelYaw(RelYaw);
	FString Played;
	if (bClip)
	{
		UAnimSequenceBase* Clip = nullptr;
		if (bHead)
		{
			Clip = LoadOptional(HeadHitAnim);
		}
		if (!Clip && bHeavy && (Side == ELEHitSide::Front || Side == ELEHitSide::Back))
		{
			// Heavy clips exist for front and back; side hits use the side clip (with the bigger heavy flinch on top).
			const int32 HeavyIndex = Side == ELEHitSide::Back ? 1 : 0;
			Clip = HeavyHitAnims.IsValidIndex(HeavyIndex) ? LoadOptional(HeavyHitAnims[HeavyIndex]) : nullptr;
		}
		const int32 SideIndex = static_cast<int32>(Side);
		if (!Clip && HitAnims.IsValidIndex(SideIndex))
		{
			Clip = LoadOptional(HitAnims[SideIndex]);
		}
		if (Clip)
		{
			Anim->PlayOneShot(Clip, false, bHeavy ? 0.9f : 1.15f);
			Played = Clip->GetName();
		}
	}
	++HitReactsPlayed;
	LastHitReactDescription = FString::Printf(TEXT("%s%s%s flinch%s%s"), SideName(Side), bHead ? TEXT(" Head") : TEXT(""), bHeavy ? TEXT(" Heavy") : TEXT(""),
		Played.IsEmpty() ? TEXT("") : TEXT(" + clip "), *Played);
}

void ALEZombieCharacter::EndStagger()
{
	StaggerEndTime = 0.0;
}

void ALEZombieCharacter::Kill(AActor* Killer)
{
	if (!HasAuthority() || IsDead())
	{
		return;
	}
	WakeForReplication();
	Health = 0.f;
	const uint8 Index = DeathAnims.Num() > 0 ? static_cast<uint8>(FMath::RandRange(0, DeathAnims.Num() - 1)) : 0;
	DeathState = static_cast<uint8>(1 + Index);
	EnterDeathState();
	OnDied.Broadcast(this);
	if (AController* AI = GetController())
	{
		AI->UnPossess();
		AI->Destroy();
	}
	SetLifeSpan(CorpseLifeSpan);
}

void ALEZombieCharacter::OnRep_DeathState()
{
	if (IsDead())
	{
		EnterDeathState();
	}
}

void ALEZombieCharacter::EnterDeathState()
{
	GetWorldTimerManager().ClearTimer(AttackHitTimer);
	GetWorldTimerManager().ClearTimer(StaggerTimer);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	GetCharacterMovement()->SetComponentTickEnabled(false);
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	ULEZombieAnimInstance* Anim = Cast<ULEZombieAnimInstance>(GetMesh()->GetAnimInstance());
	const int32 DeathIndex = DeathState - 1;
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
