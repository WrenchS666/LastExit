#include "AI/LEZombieCharacter.h"

#include "AI/LEZombieAIController.h"
#include "AI/LEZombieAnimInstance.h"
#include "AI/LEZombieClipDrift.h"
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
#include "Misc/PackageName.h"
#include "Net/UnrealNetwork.h"
#include "Player/LECharacter.h"
#include "Movement/LECharacterMovementComponent.h"
#include "Player/LEVitalsComponent.h"
#include "TimerManager.h"

static TAutoConsoleVariable<int32> CVarZombieHitClips(
	TEXT("le.Zombies.HitClips"), 1,
	TEXT("0: hit reactions use only the procedural flinch (no full-body clips). Server-side, for tests and tuning."),
	ECVF_Default);

namespace
{
	enum class EZombieAction : uint8 { Scream, Alert };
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
		if (Ref.IsNull() || (Missing.Contains(Ref.ToSoftObjectPath())
			// In the editor it may have been imported since (a play session before the import must not hide it until a restart).
			&& !(GIsEditor && FPackageName::DoesPackageExist(Ref.ToSoftObjectPath().GetLongPackageName()))))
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

	const TCHAR* PartName(ELEHitPart Part)
	{
		switch (Part)
		{
		case ELEHitPart::Head: return TEXT(" Head");
		case ELEHitPart::Arm: return TEXT(" Arm");
		case ELEHitPart::Leg: return TEXT(" Leg");
		default: return TEXT("");
		}
	}

	FLEZombieAttackDef MakeAttack(const TCHAR* Clip, float Impact, float End, float Rate, float StartRange, float Reach, float Lunge, uint8 Mask, bool bSlowOnly = false)
	{
		FLEZombieAttackDef Def;
		Def.Clip = ZombieAnim(Clip);
		Def.ImpactTime = Impact;
		Def.EndTime = End;
		Def.PlayRate = Rate;
		Def.StartRange = StartRange;
		Def.Reach = Reach;
		Def.LungeSpeed = Lunge;
		Def.TypeMask = Mask;
		Def.bOnlySlowTargets = bSlowOnly;
		return Def;
	}

	FLEZombieKnockdownDef MakeKnockdown(const TCHAR* Fall, float FallEnd, const TCHAR* GetUp, float GetUpRate, bool bBackwards)
	{
		FLEZombieKnockdownDef Def;
		Def.Fall = ZombieAnim(Fall);
		Def.FallEnd = FallEnd;
		Def.GetUp = ZombieAnim(GetUp);
		Def.GetUpRate = GetUpRate;
		Def.bFallsBackwards = bBackwards;
		return Def;
	}

	constexpr uint8 MaskWalker = 1;
	constexpr uint8 MaskRunner = 2;
}

ALEZombieCharacter::ALEZombieCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Ticks only while it turns towards something on the server (FaceTowards); otherwise off.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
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
	Move->RotationRate = FRotator(0.f, 220.f, 0.f);
	Move->MaxWalkSpeed = 90.f;
	Move->MaxAcceleration = 500.f;
	Move->BrakingDecelerationWalking = 650.f;
	Move->GroundFriction = 6.f;
	Move->NavAgentProps.bCanJump = false;
	Move->NavAgentProps.bCanCrouch = false;
	Move->MaxStepHeight = 45.f;
	// Avoidance is done by the crowd manager (ALEZombieAIController uses UCrowdFollowingComponent); RVO would fight it.
	Move->bUseRVOAvoidance = false;
	Move->SetWalkableFloorAngle(50.f);
	// Path following accelerates and brakes like a walking body instead of jumping to full speed.
	Move->bRequestedMoveUseAcceleration = true;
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
	Body->bEnableUpdateRateOptimizations = true;
	Body->bComponentUseFixedSkelBounds = true;
	Body->LDMaxDrawDistance = 12000.f;
	Body->SetCachedMaxDrawDistance(12000.f);
	Body->bCastDynamicShadow = true;
	Body->bAffectDistanceFieldLighting = false;

	const FString Root(ZombieRoot);
	ZombieMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(Root + TEXT("/SK_Warzombie.SK_Warzombie")));
	for (const TCHAR* Name : { TEXT("SK_Z_Civil"), TEXT("SK_Z_Bare"), TEXT("SK_Z_Patient"), TEXT("SK_Z_Worker") })
	{
		ZombieMeshes.Add(TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(FString::Printf(TEXT("/Game/LastExit/Characters/Zombies/Own/%s.%s"), Name, Name))));
	}
	IdleAnim = ZombieAnim(TEXT("A_Zombie_Idle"));
	for (const TCHAR* Name : { TEXT("A_Zombie_Idle"), TEXT("A_ZP_Idle_A"), TEXT("A_ZP_Idle_B"), TEXT("A_ZP_Idle_C"), TEXT("A_ZP_Idle_D"), TEXT("A_ZP_Scratch_Idle") })
	{
		IdleAnims.Add(ZombieAnim(Name));
	}
	FeedingAnims.Add(ZombieAnim(TEXT("A_Zombie_Biting")));
	FeedingAnims.Add(ZombieAnim(TEXT("A_Zombie_Biting_2")));
	WalkAnim = ZombieAnim(TEXT("A_Zombie_Walk_InPlace"));
	RunAnim = ZombieAnim(TEXT("A_Zombie_Run_InPlace"));
	// Authored speeds: hips travel per second of the root-motion originals, measured by Tools/zombie_anim_prep.py
	// (A_Zombie_Walk / _Run were downloaded in place only: their speeds are the stride-matched values from the
	// first zombie session). A zombie only gets a walk whose speed range covers its own wander speed.
	WalkAnims.Add(ZombieAnim(TEXT("A_Zombie_Walk_InPlace")));       WalkAnimSpeeds.Add(110.f);
	WalkAnims.Add(ZombieAnim(TEXT("A_ZP_Walking_A_InPlace")));      WalkAnimSpeeds.Add(54.f);
	WalkAnims.Add(ZombieAnim(TEXT("A_ZP_Walking_B_InPlace")));      WalkAnimSpeeds.Add(34.f);
	JogAnim = ZombieAnim(TEXT("A_ZP_Running_InPlace"));
	JogAnimSpeed = 299.f;
	RunAnimSpeed = 450.f;
	TurnAnim = ZombieAnim(TEXT("A_ZP_Turn"));
	AlertAnims.Add(ZombieAnim(TEXT("A_ZP_Transition_A")));
	AlertAnims.Add(ZombieAnim(TEXT("A_ZP_Transition_B")));

	// Melee set: impact times measured by Tools/zombie_anim_prep.py (the hand / foot / head reaching furthest forward);
	// long clip tails are cut (EndTime) so the recovery is a short, readable window, not a minute of flailing.
	// Walkers: wind-ups of 0.5-1.3 s; runners lunge in from ~3.5 m during the swipe's wind-up.
	Attacks.Add(MakeAttack(TEXT("A_ZP_Attack_Swipe"), 1.46f, 2.4f, 1.1f, 200.f, 175.f, 0.f, MaskWalker));
	Attacks.Add(MakeAttack(TEXT("A_ZP_Punch_A"), 0.34f, 1.03f, 0.7f, 180.f, 160.f, 0.f, MaskWalker));
	Attacks.Add(MakeAttack(TEXT("A_Zombie_Attack"), 1.08f, 2.0f, 1.0f, 200.f, 170.f, 0.f, MaskWalker));
	Attacks.Add(MakeAttack(TEXT("A_ZP_Headbutt"), 1.3f, 2.2f, 1.0f, 170.f, 145.f, 0.f, MaskWalker, true));
	Attacks.Add(MakeAttack(TEXT("A_ZP_Attack_Swipe"), 1.46f, 2.3f, 1.25f, 360.f, 195.f, 650.f, MaskRunner));
	Attacks.Add(MakeAttack(TEXT("A_Zombie_Attack"), 1.08f, 1.9f, 1.15f, 330.f, 190.f, 600.f, MaskRunner));

	// Indexed by ELEHitSide (Front, Back, Left, Right).
	HitAnims.Add(ZombieAnim(TEXT("A_Zombie_Hit_Front")));
	HitAnims.Add(ZombieAnim(TEXT("A_Zombie_Hit_Back")));
	HitAnims.Add(ZombieAnim(TEXT("A_Zombie_Hit_Left")));
	HitAnims.Add(ZombieAnim(TEXT("A_Zombie_Hit_Right")));
	// Heavy clips travel (the body is thrown back 1-1.6 m): their root-extracted versions, the capsule follows the path.
	HeavyHitAnims.Add(ZombieAnim(TEXT("A_Zombie_Hit_Heavy_Front_InPlace")));
	HeavyHitAnims.Add(ZombieAnim(TEXT("A_Zombie_Hit_Heavy_Back_InPlace")));
	HeavyHitAnims.Add(ZombieAnim(TEXT("A_ZP_Reaction_A")));            // extra heavy-front variants (zombie stagger)
	HeavyHitAnims.Add(ZombieAnim(TEXT("A_ZP_Reaction_B_InPlace")));
	HeadHitAnim = ZombieAnim(TEXT("A_Zombie_Hit_Head"));
	DeathAnims.Add(ZombieAnim(TEXT("A_Zombie_Death")));
	DeathAnims.Add(ZombieAnim(TEXT("A_Zombie_Dying")));
	ScreamAnim = ZombieAnim(TEXT("A_Zombie_Scream"));

	// Falls and get-ups: each get-up is the one whose first pose is closest to the fall's last pose (pose distance
	// measured by Tools/zombie_anim_prep.py: Death->StandUp_B 25, Dying->StandUp_C 25, Stumble->StandUp_A 41). The
	// direction a fall travels picks it (pushed backwards -> falls backwards, etc.).
	Knockdowns.Add(MakeKnockdown(TEXT("A_Zombie_Death_InPlace"), -1.f, TEXT("A_ZP_StandUp_B_InPlace"), 1.5f, true));
	Knockdowns.Add(MakeKnockdown(TEXT("A_Zombie_Dying_InPlace"), -1.f, TEXT("A_ZP_StandUp_C_InPlace"), 1.5f, false));
	Knockdowns.Add(MakeKnockdown(TEXT("A_ZP_Stumble_Fall_InPlace"), -1.f, TEXT("A_ZP_StandUp_A_InPlace"), 1.1f, false));
	Knockdowns[0].StunStart = 1.12f;
	Knockdowns[1].StunStart = -1.f; // kneels for a second first: too slow for a shot
	Knockdowns[2].StunStart = 1.72f;
}

void ALEZombieCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ALEZombieCharacter, ZombieType, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ALEZombieCharacter, VariantSeed, COND_InitialOnly);
	DOREPLIFETIME(ALEZombieCharacter, DeathState);
	DOREPLIFETIME(ALEZombieCharacter, IdleVariant);
	DOREPLIFETIME(ALEZombieCharacter, HitReact);
	DOREPLIFETIME(ALEZombieCharacter, Attack);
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
		// Reactions / attacks that happened before this client received the zombie are not replayed.
		LastPlayedHitSerial = HitReact.Serial;
		bHitSerialInitialised = true;
		LastPlayedAttackSerial = Attack.Serial;
		bAttackSerialInitialised = true;
	}
	ApplyVariant();
	ApplyMovementSpeeds();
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

ULEZombieAnimInstance* ALEZombieCharacter::GetZombieAnim() const
{
	return GetMesh() ? Cast<ULEZombieAnimInstance>(GetMesh()->GetAnimInstance()) : nullptr;
}

float ALEZombieCharacter::GetPlayLength(const TSoftObjectPtr<UAnimSequenceBase>& Clip, float Fallback) const
{
	const UAnimSequenceBase* Seq = LoadOptional(Clip);
	return Seq ? Seq->GetPlayLength() : Fallback;
}

void ALEZombieCharacter::SetupVisuals()
{
	USkeletalMeshComponent* Body = GetMesh();
	USkeletalMesh* ZombieAsset = nullptr;
	for (const TSoftObjectPtr<USkeletalMesh>& Own : ZombieMeshes)
	{
		USkeletalMesh* Loaded = LoadOptional(Own); // all of them now: no hitch when the first of each kind appears
		ZombieAsset = ZombieAsset ? ZombieAsset : Loaded;
	}
	if (!ZombieAsset)
	{
		ZombieAsset = ZombieMesh.LoadSynchronous();
	}
	if (ZombieAsset)
	{
		Body->SetSkeletalMeshAsset(ZombieAsset);
	}
	else
	{
		UE_LOG(LogLastExitGame, Warning, TEXT("Zombie mesh %s is missing (run Tools/import_mixamo.py)."), *ZombieMesh.ToString());
	}
	// Preload everything once per process (LoadOptional remembers missing optional clips) so the first attack / hit
	// does not hitch; the server needs the lengths for its timelines too.
	LoadOptional(IdleAnim);
	LoadOptional(WalkAnim);
	LoadOptional(RunAnim);
	LoadOptional(JogAnim);
	LoadOptional(TurnAnim);
	for (const TArray<TSoftObjectPtr<UAnimSequenceBase>>* Set : { &IdleAnims, &WalkAnims, &AlertAnims, &DeathAnims, &HitAnims, &HeavyHitAnims, &FeedingAnims })
	{
		for (const TSoftObjectPtr<UAnimSequenceBase>& Anim : *Set) { LoadOptional(Anim); }
	}
	for (const FLEZombieAttackDef& Def : Attacks) { LoadOptional(Def.Clip); }
	for (const FLEZombieKnockdownDef& Def : Knockdowns) { LoadOptional(Def.Fall); LoadOptional(Def.GetUp); }
	LoadOptional(HeadHitAnim);
	LoadOptional(ScreamAnim);
}

void ALEZombieCharacter::ApplyVariant()
{
	// Same seed on every machine -> the same zombie looks and moves the same for everyone.
	FRandomStream Rng(VariantSeed * 7919 + 13);
	const float Scale = Rng.FRandRange(0.84f, 0.97f);
	GetMesh()->SetRelativeScale3D(FVector(Scale));
	// Which body, and how dirty and faded it is.
	FRandomStream Look(VariantSeed * 104729 + 7);
	TArray<USkeletalMesh*> Bodies;
	for (const TSoftObjectPtr<USkeletalMesh>& Own : ZombieMeshes)
	{
		if (USkeletalMesh* Loaded = LoadOptional(Own)) { Bodies.Add(Loaded); }
	}
	if (Bodies.Num() > 0)
	{
		USkeletalMesh* Picked = Bodies[Look.RandRange(0, Bodies.Num() - 1)];
		if (GetMesh()->GetSkeletalMeshAsset() != Picked)
		{
			GetMesh()->SetSkeletalMeshAsset(Picked);
		}
	}
	const float Fade = Look.FRandRange(0.36f, 0.66f);
	GetMesh()->SetCustomPrimitiveDataFloat(0, Look.FRandRange(0.5f, 0.8f)); // skin
	GetMesh()->SetCustomPrimitiveDataFloat(1, Fade * Look.FRandRange(0.88f, 1.08f)); // cloth, red green blue
	GetMesh()->SetCustomPrimitiveDataFloat(2, Fade * Look.FRandRange(0.9f, 1.05f));
	GetMesh()->SetCustomPrimitiveDataFloat(3, Fade * Look.FRandRange(0.85f, 1.1f));
	const float SpeedPick = Rng.FRand();
	const bool bRunner = ZombieType == ELEZombieType::Runner;
	const FVector2D Wander = bRunner ? RunnerWanderSpeed : WalkerWanderSpeed;
	const FVector2D Chase = bRunner ? RunnerChaseSpeed : WalkerChaseSpeed;
	WanderSpeed = FMath::Lerp(Wander.X, Wander.Y, SpeedPick);
	ChaseSpeed = FMath::Lerp(Chase.X, Chase.Y, SpeedPick);

	ULEZombieAnimInstance* Anim = GetZombieAnim();
	if (!Anim)
	{
		return;
	}
	Anim->RateScale = Rng.FRandRange(0.9f, 1.1f);
	Anim->PhaseOffset = Rng.FRand();
	// Walk cycle: one of the imported walks whose stride fits this zombie's wander speed (play rate 0.7-1.45),
	// so the shamble never slides; the fastest walk is the fallback.
	TArray<int32> Walks;
	int32 Fastest = INDEX_NONE;
	for (int32 i = 0; i < WalkAnims.Num(); ++i)
	{
		if (!LoadOptional(WalkAnims[i]) || !WalkAnimSpeeds.IsValidIndex(i)) { continue; }
		if (Fastest == INDEX_NONE || WalkAnimSpeeds[i] > WalkAnimSpeeds[Fastest]) { Fastest = i; }
		if (WanderSpeed >= WalkAnimSpeeds[i] * 0.7f && WanderSpeed <= WalkAnimSpeeds[i] * 1.45f) { Walks.Add(i); }
	}
	if (Walks.Num() == 0 && Fastest != INDEX_NONE)
	{
		Walks.Add(Fastest);
	}
	const int32 WalkPick = Walks.Num() > 0 ? Walks[Rng.RandRange(0, Walks.Num() - 1)] : INDEX_NONE;
	Anim->WalkSequence = WalkPick != INDEX_NONE ? WalkAnims[WalkPick].Get() : LoadOptional(WalkAnim);
	Anim->WalkAnimSpeed = WalkPick != INDEX_NONE && WalkAnimSpeeds.IsValidIndex(WalkPick) ? WalkAnimSpeeds[WalkPick] : WalkAnimSpeed;
	Anim->JogSequence = LoadOptional(JogAnim);
	Anim->JogAnimSpeed = JogAnimSpeed;
	Anim->RunSequence = LoadOptional(RunAnim);
	Anim->RunAnimSpeed = RunAnimSpeed;
	Anim->TurnSequence = LoadOptional(TurnAnim);
	Anim->TurnAnimYawRate = TurnAnimYawRate;
	Anim->SetPersonality(Look, FMath::Max(WanderSpeed * 1.35f, 60.f));
	ApplyIdleVariant();
	if (GetNetMode() != NM_DedicatedServer && GetMesh()->GetSkeletalMeshAsset())
	{
		// The first picture shows it standing, not the reference pose with its arms spread.
		GetMesh()->TickAnimation(0.f, false);
		GetMesh()->RefreshBoneTransforms();
	}
}

void ALEZombieCharacter::OnRep_VariantSeed()
{
	ApplyVariant();
	ApplyMovementSpeeds();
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
	ULEZombieAnimInstance* Anim = GetZombieAnim();
	if (!Anim)
	{
		return;
	}
	UAnimSequenceBase* Sequence = nullptr;
	if (IdleVariant > 0 && FeedingAnims.IsValidIndex(IdleVariant - 1))
	{
		Sequence = LoadOptional(FeedingAnims[IdleVariant - 1]);
	}
	if (!Sequence)
	{
		// Standing idle: one of the set, fixed per zombie (seed), so neighbours twitch / sway / scratch differently.
		TArray<UAnimSequenceBase*> Idles;
		for (const TSoftObjectPtr<UAnimSequenceBase>& Idle : IdleAnims)
		{
			if (UAnimSequenceBase* Seq = LoadOptional(Idle)) { Idles.Add(Seq); }
		}
		Sequence = Idles.Num() > 0 ? Idles[(VariantSeed * 31 + 7) % Idles.Num()] : LoadOptional(IdleAnim);
	}
	if (Anim->IdleSequence && Anim->IdleSequence != Sequence)
	{
		Anim->FadeFromCurrentPose(0.45f);
	}
	Anim->IdleSequence = Sequence;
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
	ApplyVariant();
	ApplyMovementSpeeds();
}

void ALEZombieCharacter::OnRep_ZombieType()
{
	ApplyVariant();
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
	const bool bRunner = ZombieType == ELEZombieType::Runner;
	const FVector& Tuning = bRunner ? RunnerAccelBrakeTurn : WalkerAccelBrakeTurn;
	const UWorld* World = GetWorld();
	const bool bLimping = World && World->GetTimeSeconds() < LimpEndTime;
	float Speed = bChasingSpeed ? ChaseSpeed : WanderSpeed;
	if (bLimping)
	{
		Speed *= LimpSpeedScale;
	}
	if (World && IsAttacking())
	{
		// Wind-up: the zombie keeps closing in slowly instead of stopping dead (players read the slowdown as the tell);
		// Tick brings the cap down gradually from the current speed.
		Speed = FMath::Min(Speed, FMath::Max(bRunner ? 160.f : 70.f, static_cast<float>(GetVelocity().Size2D())));
	}
	Move->MaxWalkSpeed = Speed;
	Move->MaxAcceleration = Tuning.X * (bLimping ? 0.7f : 1.f);
	Move->BrakingDecelerationWalking = Tuning.Y;
	TurnRate = Tuning.Z;
	Move->RotationRate = FRotator(0.f, TurnRate, 0.f);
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
	if (HasAuthority() && NetDormancy == DORM_Awake && !IsDead() && GetVelocity().IsNearlyZero(1.f) && !IsKnockedDown() && !IsAttacking())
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

// ---------------------------------------------------------------------------------------------------------------
// Facing (server): gradual turns instead of SetActorRotation snaps
// ---------------------------------------------------------------------------------------------------------------

void ALEZombieCharacter::FaceTowards(AActor* Target)
{
	if (!HasAuthority() || !Target || IsDead())
	{
		return;
	}
	FaceTarget = Target;
	SetActorTickEnabled(true);
}

void ALEZombieCharacter::StartDrift(const UAnimSequenceBase* Clip, float Rate, float Delay, float EndTime)
{
	const LEZombieDrift::FClip* Data = Clip && HasAuthority() ? LEZombieDrift::Find(Clip->GetFName()) : nullptr;
	if (!Data || Data->Points.Num() < 2)
	{
		return;
	}
	FDriftSegment Seg;
	Seg.Points = &Data->Points;
	Seg.Step = Data->Step;
	Seg.Rate = FMath::Max(Rate, 0.1f);
	Seg.EndTime = EndTime > 0.f ? EndTime : Data->Length;
	Seg.Start = GetWorld()->GetTimeSeconds() + Delay;
	// Mesh space: +Y is the zombie's forward, +X its left (the mesh is turned -90 in the capsule); the mesh scale
	// shrinks the travel with the body.
	const float Scale = static_cast<float>(GetMesh()->GetRelativeScale3D().X);
	Seg.Forward = GetActorForwardVector() * Scale;
	Seg.Right = -GetActorRightVector() * Scale;
	Drifts.Add(Seg);
	// The body is carried by the clip: it must not turn towards the travel direction (a backwards fall would spin it).
	GetCharacterMovement()->bOrientRotationToMovement = false;
	SetActorTickEnabled(true);
}

void ALEZombieCharacter::UpdateDrift(double Now)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	while (Drifts.Num() > 0 && (Now - Drifts[0].Start) * Drifts[0].Rate >= Drifts[0].EndTime)
	{
		Drifts.RemoveAt(0);
		if (Drifts.Num() == 0)
		{
			ApplyMovementSpeeds();
			Move->bOrientRotationToMovement = !IsAttacking();
		}
	}
	if (Drifts.Num() == 0 || Now < Drifts[0].Start)
	{
		return;
	}
	const FDriftSegment& Seg = Drifts[0];
	auto Sample = [&Seg](float T)
	{
		const float F = FMath::Clamp(T / Seg.Step, 0.f, static_cast<float>(Seg.Points->Num() - 1));
		const int32 I = FMath::Min(FMath::FloorToInt(F), Seg.Points->Num() - 2);
		return FMath::Lerp((*Seg.Points)[I], (*Seg.Points)[I + 1], F - static_cast<float>(I));
	};
	const float T = static_cast<float>(Now - Seg.Start) * Seg.Rate;
	const FVector2f D = (Sample(T + 0.05f) - Sample(T)) / 0.05f * Seg.Rate; // mesh-space cm/s
	const FVector V = Seg.Right * D.X + Seg.Forward * D.Y;
	// The clip's travel replaces walking (the AI's path following is paused meanwhile); walls still stop it. Driven
	// as movement input with a very high acceleration and the speed cap at the path's speed, so the body moves at the
	// path's speed (a velocity written directly would be eaten by ground friction / braking within the frame).
	SteerAt(V);
}

void ALEZombieCharacter::SteerAt(const FVector& Velocity)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const float Speed = static_cast<float>(Velocity.Size2D());
	if (Speed < 1.f)
	{
		Move->MaxWalkSpeed = 1.f;
		return;
	}
	Move->MaxWalkSpeed = Speed;
	Move->MaxAcceleration = 20000.f;
	AddMovementInput(Velocity.GetSafeNormal2D(), 1.f, true);
}

void ALEZombieCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const AActor* Target = FaceTarget.Get();
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const double Now = GetWorld()->GetTimeSeconds();
	if (HasAuthority())
	{
		UpdateDrift(Now);
	}
	if (Drifts.Num() > 0)
	{
		return; // a reaction / fall moves the body; facing waits
	}
	if (HasAuthority() && IsAttacking())
	{
		if (LungeStartTime >= 0.0 && Attacks.IsValidIndex(CurrentAttack))
		{
			const float Lunge = Attacks[CurrentAttack].LungeSpeed;
			const float A = FMath::SmoothStep(0.f, 1.f, static_cast<float>(Now - LungeStartTime) / 0.15f);
			SteerAt(GetActorForwardVector() * FMath::Max(60.f, Lunge * A));
		}
		else if (Now < AttackImpactTime)
		{
			// Wind-up: the speed cap comes down at the braking rate (path following would otherwise drop the body to the
			// wind-up speed within a few frames through ground friction).
			const float Brake = ZombieType == ELEZombieType::Runner ? RunnerAccelBrakeTurn.Y : WalkerAccelBrakeTurn.Y;
			const float Floor = ZombieType == ELEZombieType::Runner ? 160.f : 70.f;
			Move->MaxWalkSpeed = FMath::Max(Floor, FMath::FInterpConstantTo(static_cast<float>(Move->Velocity.Size2D()), Floor, DeltaSeconds, Brake));
		}
	}
	// Turn only while standing (moving zombies turn along their path) or during the wind-up; never during the
	// strike / recovery (committed) or on the ground.
	const bool bCommitted = IsAttacking() && Now >= AttackImpactTime - 0.1;
	if (!Target || IsDead() || IsKnockedDown() || bCommitted)
	{
		if (!IsAttacking())
		{
			FaceTarget.Reset();
			Move->bOrientRotationToMovement = true;
			SetActorTickEnabled(false);
		}
		return;
	}
	const float Desired = static_cast<float>((Target->GetActorLocation() - GetActorLocation()).Rotation().Yaw);
	const float Current = static_cast<float>(GetActorRotation().Yaw);
	const float Delta = FMath::FindDeltaAngleDegrees(Current, Desired);
	const float Rate = IsAttacking() ? TurnRate * 0.8f : TurnRate * 0.6f;
	const float Step = FMath::Clamp(Delta, -Rate * DeltaSeconds, Rate * DeltaSeconds);
	if (IsAttacking() || GetVelocity().Size2D() < 60.f)
	{
		Move->bOrientRotationToMovement = false;
		SetActorRotation(FRotator(0.f, Current + Step, 0.f));
	}
	if (!IsAttacking() && FMath::Abs(Delta) < 3.f)
	{
		FaceTarget.Reset();
		Move->bOrientRotationToMovement = true;
		SetActorTickEnabled(false);
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Attacks: wind-up -> strike -> recovery, replicated as state
// ---------------------------------------------------------------------------------------------------------------

bool ALEZombieCharacter::IsAttacking() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < AttackEndTime;
}

int32 ALEZombieCharacter::GetAttackPhase() const
{
	if (!IsAttacking())
	{
		return 0;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < AttackImpactTime) { return 1; }
	return Now < AttackImpactTime + 0.15 ? 2 : 3;
}

bool ALEZombieCharacter::IsStaggered() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < StaggerEndTime;
}

bool ALEZombieCharacter::IsKnockedDown() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < KnockdownEndTime;
}

FString ALEZombieCharacter::GetCurrentActionName() const
{
	if (HasAuthority() && Attacks.IsValidIndex(CurrentAttack) && IsAttacking())
	{
		return Attacks[CurrentAttack].Clip.GetAssetName();
	}
	return LastActionName;
}

float ALEZombieCharacter::GetAttackStartRange() const
{
	const uint8 Mask = ZombieType == ELEZombieType::Runner ? MaskRunner : MaskWalker;
	float Range = AttackRange;
	for (const FLEZombieAttackDef& Def : Attacks)
	{
		if ((Def.TypeMask & Mask) && LoadOptional(Def.Clip))
		{
			Range = FMath::Max(Range, Def.StartRange);
		}
	}
	return Range;
}

bool ALEZombieCharacter::IsInAttackRange(const AActor* Target) const
{
	if (!Target)
	{
		return false;
	}
	const FVector Delta = Target->GetActorLocation() - GetActorLocation();
	return Delta.Size2D() <= GetAttackStartRange() && FMath::Abs(Delta.Z) < 110.f;
}

bool ALEZombieCharacter::TryAttack(AActor* Target)
{
	UWorld* World = GetWorld();
	if (!HasAuthority() || IsDead() || !World || !Target || IsStaggered() || IsKnockedDown())
	{
		return false;
	}
	const double Now = World->GetTimeSeconds();
	if (Now - LastAttackTime < AttackCooldown || IsAttacking() || Now < ScreamEndTime)
	{
		return false;
	}
	const FVector Delta = Target->GetActorLocation() - GetActorLocation();
	const float Dist = static_cast<float>(Delta.Size2D());
	if (FMath::Abs(Delta.Z) > 110.f)
	{
		return false; // on a car roof / ledge above: no swing at the shins
	}
	// Facing: the wind-up turns the zombie, but it does not start a swing at a player behind it.
	const float Facing = static_cast<float>(FVector::DotProduct(Delta.GetSafeNormal2D(), GetActorForwardVector()));
	const float TargetSpeed = static_cast<float>(Target->GetVelocity().Size2D());
	const uint8 Mask = ZombieType == ELEZombieType::Runner ? MaskRunner : MaskWalker;
	TArray<int32> Options;
	for (int32 i = 0; i < Attacks.Num(); ++i)
	{
		const FLEZombieAttackDef& Def = Attacks[i];
		if (!(Def.TypeMask & Mask) || Dist > Def.StartRange || !LoadOptional(Def.Clip))
		{
			continue;
		}
		if (Def.bOnlySlowTargets && TargetSpeed > 150.f)
		{
			continue;
		}
		// Lunges need some distance and a target ahead; close-range swings need the target roughly in front.
		if (Def.LungeSpeed > 0.f ? (Dist < 200.f || Facing < 0.7f) : Facing < 0.3f)
		{
			continue;
		}
		Options.Add(i);
	}
	if (Options.Num() == 0)
	{
		return false;
	}
	const int32 Index = Options[FMath::RandRange(0, Options.Num() - 1)];
	const FLEZombieAttackDef& Def = Attacks[Index];
	const float Rate = FMath::Max(Def.PlayRate, 0.1f);
	const float ClipLength = GetPlayLength(Def.Clip, 1.4f);
	const float End = Def.EndTime > 0.f ? FMath::Min(Def.EndTime, ClipLength) : ClipLength;
	const float Impact = FMath::Clamp(Def.ImpactTime, 0.2f, End - 0.1f);

	LastAttackTime = Now;
	CurrentAttack = Index;
	AttackImpactTime = Now + Impact / Rate;
	AttackEndTime = Now + End / Rate;
	++AttacksStarted;
	WakeForReplication();
	ApplyMovementSpeeds(); // wind-up slowdown (braking, not a stop)
	FaceTowards(Target);

	FLEZombieAttackRep Rep;
	Rep.Serial = static_cast<uint8>(Attack.Serial == 255 ? 1 : Attack.Serial + 1);
	Rep.Index = static_cast<uint8>(Index);
	Rep.bCancelled = 0;
	Attack = Rep;
	ForceNetUpdate();
	if (GetNetMode() != NM_DedicatedServer)
	{
		PlayAttackLocal(Rep); // listen server
	}
	LastPlayedAttackSerial = Rep.Serial;

	FTimerManager& Timers = World->GetTimerManager();
	Timers.SetTimer(AttackHitTimer, FTimerDelegate::CreateUObject(this, &ALEZombieCharacter::ApplyAttackHit, TWeakObjectPtr<AActor>(Target)), Impact / Rate, false);
	if (Def.LungeSpeed > 0.f)
	{
		// The lunge starts just early enough to close the gap to ~1.2 m by the blow (the wind-up crouch is the tell,
		// then the distance closes fast): a player who steps aside or keeps running is not where it lands.
		const float Lead = FMath::Clamp((Dist - 100.f) / Def.LungeSpeed + 0.1f, 0.15f, Impact / Rate - 0.05f);
		Timers.SetTimer(LungeTimer, this, &ALEZombieCharacter::AttackLunge, FMath::Max(0.05f, Impact / Rate - Lead), false);
	}
	// Recovery done: normal speed again.
	Timers.SetTimer(StaggerTimer, FTimerDelegate::CreateWeakLambda(this, [this]() { ApplyMovementSpeeds(); }), End / Rate + 0.02f, false);
	return true;
}

void ALEZombieCharacter::AttackLunge()
{
	if (!Attacks.IsValidIndex(CurrentAttack) || !IsAttacking() || IsDead())
	{
		return;
	}
	// Ground velocity (no launch, the zombie stays walking), ramped in by Tick over 0.15 s until the blow; braking
	// takes it down afterwards.
	LungeStartTime = GetWorld()->GetTimeSeconds();
	SetActorTickEnabled(true);
}

void ALEZombieCharacter::ApplyAttackHit(TWeakObjectPtr<AActor> Target)
{
	LungeStartTime = -1.0;
	ApplyMovementSpeeds(); // lunge over
	AActor* Victim = Target.Get();
	if (IsDead() || !Victim || !Attacks.IsValidIndex(CurrentAttack))
	{
		return;
	}
	const FLEZombieAttackDef& Def = Attacks[CurrentAttack];
	// The blow lands only if the player is still in reach, in front and at the zombie's height: sidestepping,
	// sliding past, jumping onto something or vaulting away during the wind-up dodges it.
	const FVector To = Victim->GetActorLocation() - GetActorLocation();
	const bool bInFront = FVector::DotProduct(To.GetSafeNormal2D(), GetActorForwardVector()) > 0.35f;
	if (!bInFront || To.Size2D() > Def.Reach || To.Z > 90.f || To.Z < -110.f)
	{
		++AttacksDodged;
		LastMissReason = FString::Printf(TEXT("%s dist=%.0f reach=%.0f dz=%.0f facing=%.2f"), !bInFront ? TEXT("front") : (To.Size2D() > Def.Reach ? TEXT("range") : TEXT("height")),
			To.Size2D(), Def.Reach, To.Z, FVector::DotProduct(To.GetSafeNormal2D(), GetActorForwardVector()));
		return;
	}
	++AttacksLanded;
	const float Damage = (ZombieType == ELEZombieType::Runner ? RunnerAttackDamage : WalkerAttackDamage) * Def.DamageScale;
	if (ULEVitalsComponent* Vitals = Victim->FindComponentByClass<ULEVitalsComponent>())
	{
		Vitals->ApplyDamage(Damage);
		UE_LOG(LogLastExitGame, Verbose, TEXT("[Server] %s hit %s for %.0f (hp now %.0f)"), *GetName(), *Victim->GetName(), Damage, Vitals->GetHealth());
	}
}

void ALEZombieCharacter::CancelAttack()
{
	if (!HasAuthority() || !IsAttacking())
	{
		return;
	}
	FTimerManager& Timers = GetWorldTimerManager();
	Timers.ClearTimer(AttackHitTimer); // the blow never lands
	Timers.ClearTimer(LungeTimer);
	LungeStartTime = -1.0;
	AttackEndTime = GetWorld()->GetTimeSeconds();
	FLEZombieAttackRep Rep = Attack;
	Rep.bCancelled = 1;
	Attack = Rep;
	ApplyMovementSpeeds();
}

void ALEZombieCharacter::OnRep_Attack()
{
	if (!bAttackSerialInitialised || !HasActorBegunPlay())
	{
		LastPlayedAttackSerial = Attack.Serial;
		bAttackSerialInitialised = true;
		return;
	}
	if (Attack.bCancelled)
	{
		if (ULEZombieAnimInstance* Anim = GetZombieAnim())
		{
			// A heavy-hit / knockdown clip replaces it in the same update when one is coming; otherwise blend out.
			if (Anim->GetOneShotName() == LastActionName)
			{
				Anim->StopOneShot(0.15f);
			}
		}
		LastPlayedAttackSerial = Attack.Serial;
		return;
	}
	if (Attack.Serial != LastPlayedAttackSerial)
	{
		LastPlayedAttackSerial = Attack.Serial;
		PlayAttackLocal(Attack);
	}
}

void ALEZombieCharacter::PlayAttackLocal(const FLEZombieAttackRep& Rep)
{
	if (IsDead() || GetNetMode() == NM_DedicatedServer || !Attacks.IsValidIndex(Rep.Index))
	{
		return;
	}
	const FLEZombieAttackDef& Def = Attacks[Rep.Index];
	ULEZombieAnimInstance* Anim = GetZombieAnim();
	UAnimSequenceBase* Clip = LoadOptional(Def.Clip);
	if (!Anim || !Clip)
	{
		return;
	}
	Anim->PlayOneShot(Clip, false, Def.PlayRate, 0.f, nullptr, 1.f, Def.EndTime);
	LastActionName = Clip->GetName();
}

void ALEZombieCharacter::PlayScream()
{
	if (HasAuthority() && !IsDead() && !ScreamAnim.IsNull())
	{
		WakeForReplication();
		if (const UAnimSequenceBase* Seq = ScreamAnim.Get())
		{
			// The scream is a full-body clip: the zombie stands for it (path following paused), then sets off.
			const float Length = Seq->GetPlayLength();
			ScreamEndTime = GetWorld()->GetTimeSeconds() + Length;
			if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(GetController()))
			{
				AI->NotifyStaggered(Length * 0.85f);
			}
		}
		Multicast_PlayAction(static_cast<uint8>(EZombieAction::Scream), 0);
	}
}

void ALEZombieCharacter::PlayAlert()
{
	if (!HasAuthority() || IsDead() || AlertAnims.Num() == 0 || GetVelocity().Size2D() > 80.f)
	{
		return; // only from a standstill: a walking zombie simply speeds up
	}
	const uint8 Index = static_cast<uint8>(FMath::RandRange(0, AlertAnims.Num() - 1));
	if (!LoadOptional(AlertAnims[Index]))
	{
		return;
	}
	WakeForReplication();
	Multicast_PlayAction(static_cast<uint8>(EZombieAction::Alert), Index);
}

void ALEZombieCharacter::Multicast_PlayAction_Implementation(uint8 Action, uint8 Index)
{
	PlayActionLocal(Action, Index);
}

void ALEZombieCharacter::PlayActionLocal(uint8 Action, uint8 Index)
{
	if (IsDead() || GetNetMode() == NM_DedicatedServer || IsKnockedDown())
	{
		return;
	}
	ULEZombieAnimInstance* Anim = GetZombieAnim();
	if (!Anim)
	{
		return;
	}
	switch (static_cast<EZombieAction>(Action))
	{
	case EZombieAction::Scream:
		if (UAnimSequenceBase* Seq = LoadOptional(ScreamAnim))
		{
			Anim->PlayOneShot(Seq, false);
			LastActionName = Seq->GetName();
		}
		break;
	case EZombieAction::Alert:
		// Upper body only: the legs already start walking towards the player.
		if (UAnimSequenceBase* Seq = AlertAnims.IsValidIndex(Index) ? LoadOptional(AlertAnims[Index]) : nullptr)
		{
			Anim->PlayUpperBody(Seq, 1.2f);
			LastActionName = Seq->GetName();
		}
		break;
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Damage and hit reactions (server decides, every machine plays)
// ---------------------------------------------------------------------------------------------------------------

ELEHitPart ALEZombieCharacter::ClassifyHit(FName Bone, const FVector& ImpactPoint) const
{
	if (!Bone.IsNone())
	{
		const FString B = Bone.ToString();
		if (B.Contains(TEXT("Head")) || B.Contains(TEXT("Neck"))) { return ELEHitPart::Head; }
		if (B.Contains(TEXT("Arm")) || B.Contains(TEXT("Hand")) || B.Contains(TEXT("Shoulder"))) { return ELEHitPart::Arm; }
		if (B.Contains(TEXT("Leg")) || B.Contains(TEXT("Foot")) || B.Contains(TEXT("Toe"))) { return ELEHitPart::Leg; }
		return ELEHitPart::Torso;
	}
	if (ImpactPoint.IsZero())
	{
		return ELEHitPart::Torso;
	}
	// No bone (capsule hit): by height in the capsule.
	const float HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Rel = static_cast<float>(ImpactPoint.Z - GetActorLocation().Z) / HalfHeight; // -1 feet .. +1 top
	if (Rel > 0.62f) { return ELEHitPart::Head; }
	if (Rel < -0.15f) { return ELEHitPart::Leg; }
	return ELEHitPart::Torso;
}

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

	FVector Travel = FVector::ZeroVector;
	ELEHitPart Part = ELEHitPart::Torso;
	bool bHeavy = Amount >= HeavyHitDamage;
	bool bRadial = false;
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& Point = static_cast<const FPointDamageEvent&>(DamageEvent);
		Travel = Point.ShotDirection;
		Part = ClassifyHit(Point.HitInfo.BoneName, Point.HitInfo.ImpactPoint);
	}
	else if (DamageEvent.IsOfType(FRadialDamageEvent::ClassID))
	{
		const FRadialDamageEvent& Radial = static_cast<const FRadialDamageEvent&>(DamageEvent);
		Travel = GetActorLocation() - Radial.Origin;
		bHeavy = bRadial = true;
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
	Travel.Z = 0.f;
	Travel.Normalize();

	if (Health <= 0.f)
	{
		Kill(DamageCauser);
		return Amount;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	if (IsKnockedDown())
	{
		// On the ground: damage only (a flinch on top of the get-up would look like a glitch).
		return Amount;
	}
	const bool bMoving = GetVelocity().Size2D() > 40.f;
	const bool bAttacking = IsAttacking();
	const bool bScreaming = Now < ScreamEndTime;

	// Leg hits: limp (slower, the walk clip slows down with it).
	if (Part == ELEHitPart::Leg)
	{
		LimpEndTime = Now + LimpTime * (bHeavy ? 1.5f : 1.f);
		ApplyMovementSpeeds();
	}
	// Knockdown: heavy explosive hits always, heavy leg / head hits by chance.
	const bool bKnockdown = bHeavy && Knockdowns.Num() > 0 && (bRadial
		|| (Part == ELEHitPart::Leg && FMath::FRand() < HeavyLegKnockdownChance)
		|| (Part == ELEHitPart::Head && FMath::FRand() < HeavyHeadKnockdownChance));

	FLEZombieHitReact React;
	React.DirectionByte = FLEZombieHitReact::QuantizeYaw(static_cast<float>(Travel.Rotation().Yaw - GetActorRotation().Yaw));
	React.Flags = (Part == ELEHitPart::Head ? FLEZombieHitReact::FlagHead : 0) | (bHeavy ? FLEZombieHitReact::FlagHeavy : 0)
		| (Part == ELEHitPart::Leg ? FLEZombieHitReact::FlagLeg : 0) | (Part == ELEHitPart::Arm ? FLEZombieHitReact::FlagArm : 0);

	if (bKnockdown)
	{
		Knockdown(Travel);
	}
	else
	{
		// Clip choice: heavy hits -> full body (interrupts the attack); light hits on a standing, idle zombie -> full body;
		// light hits while it walks / attacks / screams -> upper body only (the legs keep their rhythm).
		const bool bClipsOn = CVarZombieHitClips.GetValueOnGameThread() != 0 && (Now - LastHitClipTime >= HitClipCooldown || bHeavy);
		if (bClipsOn)
		{
			LastHitClipTime = Now;
			const bool bFull = bHeavy || (!bMoving && !bAttacking && !bScreaming);
			React.Flags |= bFull ? FLEZombieHitReact::FlagClip : FLEZombieHitReact::FlagUpperBody;
			React.Variant = static_cast<uint8>(FMath::RandRange(0, 7)); // clip variety (same on every machine)
		}
		if (bHeavy)
		{
			CancelAttack();
			StaggerEndTime = Now + StaggerTime;
			// Pushed back by the heavy clip's own travel (StartDrift in PublishHitReact).
			if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(GetController()))
			{
				AI->NotifyStaggered(StaggerTime);
			}
		}
		PublishHitReact(React);
	}

	if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(GetController()))
	{
		AI->NotifyDamaged(EventInstigator ? EventInstigator->GetPawn() : DamageCauser);
	}
	return Amount;
}

void ALEZombieCharacter::PublishHitReact(FLEZombieHitReact React)
{
	WakeForReplication();
	React.Serial = static_cast<uint8>(HitReact.Serial == 255 ? 1 : HitReact.Serial + 1);
	HitReact = React;
	ForceNetUpdate();
	if ((React.Flags & FLEZombieHitReact::FlagClip) && !(React.Flags & FLEZombieHitReact::FlagKnockdown))
	{
		// Same clip choice as every client: the capsule follows that clip's travel.
		Drifts.Reset();
		const float Rate = (React.Flags & FLEZombieHitReact::FlagHeavy) ? 0.95f : 1.15f;
		const UAnimSequenceBase* Clip = ChooseHitClip(React);
		StartDrift(Clip, Rate, 0.f);
		if (Clip && (React.Flags & FLEZombieHitReact::FlagHeavy))
		{
			// The stagger lasts as long as the clip shows it (up to its blend-out), not a fixed time.
			const float Hold = FMath::Min(Clip->GetPlayLength() / Rate * 0.8f, 1.8f);
			const double Now = GetWorld()->GetTimeSeconds();
			if (Now + Hold > StaggerEndTime)
			{
				StaggerEndTime = Now + Hold;
				if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(GetController()))
				{
					AI->NotifyStaggered(Hold);
				}
			}
		}
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		PlayHitReactLocal(React); // listen server: OnRep does not run here
	}
	LastPlayedHitSerial = React.Serial;
}

bool ALEZombieCharacter::Stun(const FVector& Travel, float StunTime, AActor* Shooter)
{
	if (!HasAuthority() || IsDead())
	{
		return false;
	}
	if (IsKnockedDown())
	{
		if (GetWorld()->GetTimeSeconds() < KnockdownAgainTime)
		{
			return false;
		}
		EndKnockdown();
	}
	FVector Flat(Travel.X, Travel.Y, 0.0);
	if (!Flat.Normalize())
	{
		Flat = -GetActorForwardVector();
	}
	if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(GetController()))
	{
		AI->NotifyDamaged(Shooter);
	}
	Knockdown(Flat, StunTime);
	return IsKnockedDown();
}

void ALEZombieCharacter::Knockdown(const FVector& Travel, float StunTime)
{
	if (!HasAuthority() || IsDead() || IsKnockedDown() || Knockdowns.Num() == 0)
	{
		return;
	}
	// The fall whose body travel points most along the push (extracted root paths); without path data: backwards
	// falls for pushes from the front, forwards otherwise.
	const float RelYaw = FRotator::NormalizeAxis(static_cast<float>(Travel.Rotation().Yaw - GetActorRotation().Yaw));
	const FVector2f PushMesh(-FMath::Sin(FMath::DegreesToRadians(RelYaw)), FMath::Cos(FMath::DegreesToRadians(RelYaw))); // (left, forward)
	int32 Index = INDEX_NONE;
	float Best = -2.f;
	for (int32 i = 0; i < Knockdowns.Num(); ++i)
	{
		UAnimSequenceBase* Fall = LoadOptional(Knockdowns[i].Fall);
		if (!Fall || !LoadOptional(Knockdowns[i].GetUp) || (StunTime > 0.f && Knockdowns[i].StunStart < 0.f))
		{
			continue;
		}
		float Score;
		if (const LEZombieDrift::FClip* Data = LEZombieDrift::Find(Fall->GetFName()))
		{
			Score = FVector2f::DotProduct(Data->Points.Last().GetSafeNormal(), PushMesh);
		}
		else
		{
			Score = (Knockdowns[i].bFallsBackwards == (FMath::Abs(RelYaw) > 90.f)) ? 0.5f : -0.5f;
		}
		Score += FMath::FRandRange(0.f, 0.15f); // close calls vary
		if (Score > Best)
		{
			Best = Score;
			Index = i;
		}
	}
	if (Index == INDEX_NONE)
	{
		return;
	}
	const FLEZombieKnockdownDef& Def = Knockdowns[Index];
	const float FallStart = StunTime > 0.f ? Def.StunStart : 0.f;
	const float FallLength = (Def.FallEnd > 0.f ? Def.FallEnd : GetPlayLength(Def.Fall, 1.5f)) - FallStart;
	const float GetUpLength = GetPlayLength(Def.GetUp, 2.5f) / FMath::Max(Def.GetUpRate, 0.1f);
	const double Now = GetWorld()->GetTimeSeconds();

	CancelAttack();
	StunTime = FMath::Clamp(StunTime, 0.f, 25.f);
	const float DownLength = FallLength + StunTime;
	KnockdownEndTime = Now + DownLength + GetUpLength;
	KnockdownAgainTime = Now + DownLength + GetUpLength * 0.45;
	StaggerEndTime = KnockdownEndTime;
	// The capsule follows the fall, then the get-up (root paths of both clips): the body ends where it lies.
	Drifts.Reset();
	StartDrift(LoadOptional(Def.Fall), 1.f, -FallStart, Def.FallEnd);
	StartDrift(LoadOptional(Def.GetUp), Def.GetUpRate, DownLength);
	if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(GetController()))
	{
		AI->NotifyStaggered(DownLength + GetUpLength);
	}
	GetWorldTimerManager().SetTimer(KnockdownTimer, this, &ALEZombieCharacter::EndKnockdown, DownLength + GetUpLength, false);

	FLEZombieHitReact React;
	React.DirectionByte = FLEZombieHitReact::QuantizeYaw(RelYaw);
	React.Flags = FLEZombieHitReact::FlagKnockdown | FLEZombieHitReact::FlagHeavy;
	React.Variant = static_cast<uint8>(Index + 1);
	React.HoldTenths = static_cast<uint8>(FMath::RoundToInt(StunTime * 10.f));
	PublishHitReact(React);
}

void ALEZombieCharacter::EndKnockdown()
{
	KnockdownEndTime = 0.0;
	StaggerEndTime = 0.0;
}

void ALEZombieCharacter::NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp, bool bSelfMoved,
	FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit)
{
	Super::NotifyHit(MyComp, Other, OtherComp, bSelfMoved, HitLocation, HitNormal, NormalImpulse, Hit);
	// The moment of contact, as the server replays the player's move (the AI's 5 Hz check would usually miss it).
	if (HasAuthority() && !bSelfMoved)
	{
		if (ALECharacter* Player = Cast<ALECharacter>(Other))
		{
			if (HandlePlayerCollision(Player))
			{
				if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(GetController()))
				{
					AI->NotifyDamaged(Player); // turns on whoever bowled it over
				}
			}
		}
	}
}

bool ALEZombieCharacter::HandlePlayerCollision(ALECharacter* Player)
{
	if (!HasAuthority() || !Player || IsDead() || IsKnockedDown())
	{
		return false;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastCollisionTime < 1.5)
	{
		return false;
	}
	const FVector Rel = GetActorLocation() - Player->GetActorLocation();
	if (Rel.Size2D() > 120.f || FMath::Abs(Rel.Z) > 100.f)
	{
		return false;
	}
	const FVector PlayerVelocity = Player->GetVelocity();
	// Closing speed of the player towards the zombie.
	const float Closing = static_cast<float>(FVector::DotProduct(PlayerVelocity - GetVelocity(), Rel.GetSafeNormal2D()));
	const ULECharacterMovementComponent* Move = Player->GetLEMovement();
	const bool bSliding = Move && Move->IsSliding();
	if (bSliding && Closing > SlideKnockdownSpeed)
	{
		LastCollisionTime = Now;
		Knockdown(PlayerVelocity.GetSafeNormal2D()); // swept off its feet
		return true;
	}
	if (Closing > ShoveSpeed)
	{
		// Shoulder-barge: a shove reaction and a stumble, no knockdown (sprinting through a crowd stays a gamble).
		LastCollisionTime = Now;
		const FVector Travel = PlayerVelocity.GetSafeNormal2D();
		CancelAttack();
		StaggerEndTime = Now + StaggerTime * 0.8f;
		if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(GetController()))
		{
			AI->NotifyStaggered(StaggerTime * 0.8f);
		}
		FLEZombieHitReact React;
		React.DirectionByte = FLEZombieHitReact::QuantizeYaw(static_cast<float>(Travel.Rotation().Yaw - GetActorRotation().Yaw));
		React.Flags = FLEZombieHitReact::FlagHeavy | FLEZombieHitReact::FlagClip;
		React.Variant = static_cast<uint8>(FMath::RandRange(0, 7));
		PublishHitReact(React);
		return true;
	}
	return false;
}

UAnimSequenceBase* ALEZombieCharacter::ChooseHitClip(const FLEZombieHitReact& React) const
{
	const bool bHead = (React.Flags & FLEZombieHitReact::FlagHead) != 0;
	const bool bHeavy = (React.Flags & FLEZombieHitReact::FlagHeavy) != 0;
	const bool bUpper = (React.Flags & FLEZombieHitReact::FlagUpperBody) != 0;
	const ELEHitSide Side = LEZombie::SideFromTravelYaw(React.GetRelativeYaw());
	UAnimSequenceBase* Clip = nullptr;
	if (bHead && !bHeavy)
	{
		Clip = LoadOptional(HeadHitAnim);
	}
	if (!Clip && bHeavy && !bUpper && (Side == ELEHitSide::Front || Side == ELEHitSide::Back))
	{
		// Heavy front hits pick among the front clips (variety, same pick everywhere via Variant); back hits the back clip.
		TArray<UAnimSequenceBase*> Options;
		for (int32 i = 0; i < HeavyHitAnims.Num(); ++i)
		{
			if ((Side == ELEHitSide::Back) != (i == 1)) { continue; }
			if (UAnimSequenceBase* Seq = LoadOptional(HeavyHitAnims[i])) { Options.Add(Seq); }
		}
		Clip = Options.Num() > 0 ? Options[React.Variant % Options.Num()] : nullptr;
	}
	// Side hits (and arm hits, which turn the shoulders the same way) use the side clip.
	const int32 SideIndex = static_cast<int32>(Side);
	if (!Clip && HitAnims.IsValidIndex(SideIndex))
	{
		Clip = LoadOptional(HitAnims[SideIndex]);
	}
	return Clip;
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
	ULEZombieAnimInstance* Anim = GetZombieAnim();
	if (!Anim)
	{
		return;
	}
	const bool bHead = (React.Flags & FLEZombieHitReact::FlagHead) != 0;
	const bool bHeavy = (React.Flags & FLEZombieHitReact::FlagHeavy) != 0;
	const bool bClip = (React.Flags & FLEZombieHitReact::FlagClip) != 0;
	const bool bUpper = (React.Flags & FLEZombieHitReact::FlagUpperBody) != 0;
	const bool bKnockdown = (React.Flags & FLEZombieHitReact::FlagKnockdown) != 0;
	const ELEHitPart Part = bHead ? ELEHitPart::Head : (React.Flags & FLEZombieHitReact::FlagLeg) ? ELEHitPart::Leg
		: (React.Flags & FLEZombieHitReact::FlagArm) ? ELEHitPart::Arm : ELEHitPart::Torso;
	const float RelYaw = React.GetRelativeYaw();
	const FVector Travel = FRotator(0.f, GetActorRotation().Yaw + RelYaw, 0.f).Vector();
	const ELEHitSide Side = LEZombie::SideFromTravelYaw(RelYaw);
	FString Played;

	if (bKnockdown)
	{
		const int32 Index = React.Variant - 1;
		if (Knockdowns.IsValidIndex(Index))
		{
			const FLEZombieKnockdownDef& Def = Knockdowns[Index];
			UAnimSequenceBase* Fall = LoadOptional(Def.Fall);
			UAnimSequenceBase* GetUp = LoadOptional(Def.GetUp);
			if (Fall)
			{
				Anim->PlayOneShot(Fall, GetUp == nullptr, 1.f, React.HoldTenths > 0 ? FMath::Max(0.f, Def.StunStart) : 0.f, GetUp, Def.GetUpRate, Def.FallEnd, React.HoldTenths * 0.1f);
				Played = Fall->GetName() + (GetUp ? TEXT(" > ") + GetUp->GetName() : FString());
			}
		}
	}
	else
	{
		// Small procedural flinch on top of the clip (the clip carries the reaction, the flinch the instant of impact).
		Anim->TriggerFlinch(Travel, bHead, bHeavy);
		if (bClip || bUpper)
		{
			UAnimSequenceBase* Clip = ChooseHitClip(React);
			if (Clip)
			{
				const float Rate = bHeavy ? 0.95f : 1.15f;
				if (bUpper)
				{
					Anim->PlayUpperBody(Clip, Rate * 1.1f);
				}
				else
				{
					Anim->PlayOneShot(Clip, false, Rate);
				}
				Played = Clip->GetName();
			}
		}
	}
	++HitReactsPlayed;
	LastHitReactDescription = FString::Printf(TEXT("%s%s%s%s%s%s%s"), SideName(Side), PartName(Part), bHeavy ? TEXT(" Heavy") : TEXT(""),
		bKnockdown ? TEXT(" Knockdown") : TEXT(" flinch"), bUpper ? TEXT(" + upper ") : (Played.IsEmpty() ? TEXT("") : TEXT(" + clip ")),
		*Played, TEXT(""));
	LastActionName = Played;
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
	CancelAttack();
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
	FTimerManager& Timers = GetWorldTimerManager();
	Timers.ClearTimer(AttackHitTimer);
	Timers.ClearTimer(LungeTimer);
	Timers.ClearTimer(StaggerTimer);
	Timers.ClearTimer(KnockdownTimer);
	SetActorTickEnabled(false);
	Drifts.Reset();
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	GetCharacterMovement()->SetComponentTickEnabled(false);
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	ULEZombieAnimInstance* Anim = GetZombieAnim();
	const int32 DeathIndex = DeathState - 1;
	UAnimSequenceBase* Death = DeathAnims.IsValidIndex(DeathIndex) ? LoadOptional(DeathAnims[DeathIndex]) : nullptr;
	if (Anim && Death)
	{
		// From a knockdown the zombie is already on the ground: start the death clip near its end (no second fall).
		const bool bOnGround = Anim->IsPlayingOneShot() && Anim->GetOneShotName().Contains(TEXT("StandUp")) == false
			&& Anim->GetOneShotName().Contains(TEXT("Fall"));
		Anim->PlayOneShot(Death, true, 1.f, bOnGround ? Death->GetPlayLength() * 0.8f : 0.f); // holds the last frame
		LastActionName = Death->GetName();
	}
	else
	{
		GetMesh()->SetCollisionProfileName(TEXT("Ragdoll"));
		GetMesh()->SetSimulatePhysics(true);
	}
}
