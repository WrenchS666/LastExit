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
#include "Weapon/LEHitEffects.h"

static TAutoConsoleVariable<int32> CVarZombieHitClips(
	TEXT("le.Zombies.HitClips"), 1,
	TEXT("0: hit reactions use only the procedural flinch (no full-body clips). Server-side, for tests and tuning."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarRagdolls(
	TEXT("le.Zombies.Ragdolls"), 1,
	TEXT("0: zombies fall and die by their clips alone. Server-side."),
	ECVF_Default);

namespace
{
	/** Speed (cm/s) a fall starts with, by what caused it. */
	FVector FallPush(ELEHitRegion Region, const FVector& Travel)
	{
		switch (Region)
		{
		case ELEHitRegion::None: return Travel * 150.0 + FVector(0.0, 0.0, 40.0);
		case ELEHitRegion::Head: return Travel * 38.0;
		case ELEHitRegion::Chest: return Travel * 95.0;
		case ELEHitRegion::Belly: return Travel * 32.0;
		case ELEHitRegion::ArmLeft:
		case ELEHitRegion::ArmRight: return Travel * 72.0;
		case ELEHitRegion::Boot: return Travel * 270.0 + FVector(0.0, 0.0, 85.0);
		default: return Travel * 14.0;
		}
	}

	constexpr float RiseDelay = 0.22f; // the limbs draw together before it pushes itself up

	enum class EZombieAction : uint8 { Scream, Alert };
	const TCHAR* ZombieRoot = TEXT("/Game/LastExit/Characters/Zombies/Mixamo");
	/** Our own clips (Tools/zombie: rig.py, clips.py); the travel of the ones that move is in LEZombieClipDrift.h. */
	const TCHAR* AnimRoot = TEXT("/Game/LastExit/Characters/Zombies/Own/Anims");

	TSoftObjectPtr<UAnimSequenceBase> ZombieAnim(const TCHAR* Name)
	{
		return TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(FString::Printf(TEXT("%s/%s.%s"), AnimRoot, Name, Name)));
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

	const TCHAR* RegionName(ELEHitRegion Region)
	{
		switch (Region)
		{
		case ELEHitRegion::Head: return TEXT(" Head");
		case ELEHitRegion::Chest: return TEXT(" Chest");
		case ELEHitRegion::Belly: return TEXT(" Belly");
		case ELEHitRegion::ArmLeft: return TEXT(" ArmLeft");
		case ELEHitRegion::ArmRight: return TEXT(" ArmRight");
		case ELEHitRegion::LegLeft: return TEXT(" LegLeft");
		case ELEHitRegion::LegRight: return TEXT(" LegRight");
		case ELEHitRegion::Boot: return TEXT(" Boot");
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

	enum class ELie : uint8 { Back, Face, Left, Right };

	/** A fall and, by the way it ends up lying, the get-up that starts in that very pose. */
	FLEZombieKnockdownDef MakeKnockdown(const TCHAR* Fall, ELie Lie, std::initializer_list<ELEHitRegion> Regions, std::initializer_list<ELEHitSide> Sides, float Start = 0.f)
	{
		static const TCHAR* GetUps[] = { TEXT("A_Z_GetUp_Back"), TEXT("A_Z_GetUp_Front"), TEXT("A_Z_GetUp_Side"), TEXT("A_Z_GetUp_SideR") };
		static const float Rates[] = { 1.25f, 1.2f, 1.1f, 1.1f };
		FLEZombieKnockdownDef Def;
		Def.Fall = ZombieAnim(Fall);
		Def.GetUp = ZombieAnim(GetUps[static_cast<int32>(Lie)]);
		Def.GetUpRate = Rates[static_cast<int32>(Lie)];
		Def.bFallsBackwards = Lie == ELie::Back;
		Def.StunStart = Start;
		for (const ELEHitRegion Region : Regions) { Def.Regions |= LEZombie::Bit(Region); }
		for (const ELEHitSide Side : Sides) { Def.Sides |= LEZombie::Bit(Side); }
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
	IdleAnim = ZombieAnim(TEXT("A_Z_Idle_A"));
	for (const TCHAR* Name : { TEXT("A_Z_Idle_A"), TEXT("A_Z_Idle_B"), TEXT("A_Z_Idle_C"), TEXT("A_Z_Idle_D") })
	{
		IdleAnims.Add(ZombieAnim(Name));
	}
	FeedingAnims.Add(ZombieAnim(TEXT("A_Z_Feed_A")));
	FeedingAnims.Add(ZombieAnim(TEXT("A_Z_Feed_B")));
	WalkAnim = ZombieAnim(TEXT("A_Z_Walk_C"));
	RunAnim = ZombieAnim(TEXT("A_Z_Run"));
	// Speeds the gaits are made for (clips.py: planted feet move back at exactly this speed). A zombie only gets a walk
	// whose speed range covers its own wander speed.
	// Recorded people (Tools/zombie/recorded.py): dragging a leg, arms out, the classic, hurt, stiff, limping, drunk.
	const TPair<const TCHAR*, float> Walks[] = { { TEXT("A_Z_Walk_A"), 48.f }, { TEXT("A_Z_Walk_B"), 40.f }, { TEXT("A_Z_Walk_C"), 71.f }, { TEXT("A_Z_Walk_D"), 42.f }, { TEXT("A_Z_Walk_E"), 71.f }, { TEXT("A_Z_Walk_F"), 109.f }, { TEXT("A_Z_Walk_G"), 37.f } };
	for (const TPair<const TCHAR*, float>& Walk : Walks)
	{
		WalkAnims.Add(ZombieAnim(Walk.Key));
		WalkAnimSpeeds.Add(Walk.Value);
	}
	RunAnims.Add(ZombieAnim(TEXT("A_Z_Run")));   RunAnimSpeeds.Add(394.f);
	RunAnims.Add(ZombieAnim(TEXT("A_Z_Run_B"))); RunAnimSpeeds.Add(392.f);
	JogAnim = ZombieAnim(TEXT("A_Z_Jog"));
	JogAnimSpeed = 262.f;
	RunAnimSpeed = 394.f;
	TurnAnim = ZombieAnim(TEXT("A_Z_Turn"));
	TurnLeftAnim = ZombieAnim(TEXT("A_Z_TurnL"));
	AlertAnims.Add(ZombieAnim(TEXT("A_Z_Alert_A")));
	AlertAnims.Add(ZombieAnim(TEXT("A_Z_Alert_B")));

	// Melee set: impact times as authored. Walkers: long wind-ups to read; runners lunge in from ~3.5 m during theirs.
	Attacks.Add(MakeAttack(TEXT("A_Z_Attack_Swipe"), 0.80f, 1.6f, 0.75f, 200.f, 175.f, 0.f, MaskWalker));
	Attacks.Add(MakeAttack(TEXT("A_Z_Attack_Grab"), 0.80f, 1.75f, 0.85f, 190.f, 170.f, 0.f, MaskWalker));
	Attacks.Add(MakeAttack(TEXT("A_Z_Attack_Smash"), 0.84f, 1.75f, 0.75f, 190.f, 170.f, 0.f, MaskWalker));
	Attacks.Add(MakeAttack(TEXT("A_Z_Attack_Bite"), 0.86f, 1.7f, 0.8f, 170.f, 145.f, 0.f, MaskWalker, true));
	Attacks.Add(MakeAttack(TEXT("A_Z_Attack_Swipe"), 0.80f, 1.6f, 0.85f, 360.f, 195.f, 650.f, MaskRunner));
	Attacks.Add(MakeAttack(TEXT("A_Z_Attack_Grab"), 0.80f, 1.75f, 0.9f, 330.f, 190.f, 600.f, MaskRunner));

	// Indexed by ELEHitSide (Front, Back, Left, Right).
	HitAnims.Add(ZombieAnim(TEXT("A_Z_Hit_Front")));
	HitAnims.Add(ZombieAnim(TEXT("A_Z_Hit_Back")));
	HitAnims.Add(ZombieAnim(TEXT("A_Z_Hit_Left")));
	HitAnims.Add(ZombieAnim(TEXT("A_Z_Hit_Right")));
	// Heavy hits throw the body about a metre: the capsule follows the clip's path.
	HeavyHitAnims.Add(ZombieAnim(TEXT("A_Z_Stagger_Back")));   // hit from the front
	HeavyHitAnims.Add(ZombieAnim(TEXT("A_Z_Stagger_Front")));  // hit from behind
	HeadHitAnim = ZombieAnim(TEXT("A_Z_Hit_Head"));
	DeathAnims.Add(ZombieAnim(TEXT("A_Z_Death_Back")));
	DeathAnims.Add(ZombieAnim(TEXT("A_Z_Death_Front")));
	ScreamAnim = ZombieAnim(TEXT("A_Z_Scream"));

	Flesh = CreateDefaultSubobject<ULEZombieBody>(TEXT("Flesh"));
	for (const TCHAR* Name : { TEXT("A_Z_GetUp_Back"), TEXT("A_Z_GetUp_Front"), TEXT("A_Z_GetUp_Side"), TEXT("A_Z_GetUp_SideR") })
	{
		GetUps.Add(ZombieAnim(Name));
	}
	GetUpRates = { 1.25f, 1.2f, 1.1f, 1.1f };
	// Share of the damage, balance. A pistol (34): one through the head, three or four in the chest.
	Wounds.SetNum(9);
	auto Place = [this](ELEHitRegion Region, float Damage, float Loss) { Wounds[static_cast<int32>(Region)].Damage = Damage; Wounds[static_cast<int32>(Region)].Balance = Loss; };
	Place(ELEHitRegion::None, 1.f, 60.f);
	Place(ELEHitRegion::Head, 3.2f, 85.f);
	Place(ELEHitRegion::Chest, 0.85f, 40.f);
	Place(ELEHitRegion::Belly, 0.7f, 37.f);
	Place(ELEHitRegion::ArmLeft, 0.4f, 27.f);
	Place(ELEHitRegion::ArmRight, 0.4f, 27.f);
	Place(ELEHitRegion::LegLeft, 0.45f, 58.f);
	Place(ELEHitRegion::LegRight, 0.45f, 58.f);
	Place(ELEHitRegion::Boot, 1.f, 100.f);

	// Where it was hit and from which side decides how it goes down. The plain falls also serve pushes without a place
	// (region None: a player sliding into it), by the direction their body travels.
	{
		using R = ELEHitRegion;
		using S = ELEHitSide;
		const auto Round = { S::Front, S::Back, S::Left, S::Right };
		Knockdowns.Add(MakeKnockdown(TEXT("A_Z_Fall_Back"), ELie::Back, { R::None, R::Chest }, { S::Front }, 0.06f));
		Knockdowns.Add(MakeKnockdown(TEXT("A_Z_Fall_Front"), ELie::Face, { R::None, R::Chest, R::ArmLeft, R::ArmRight }, { S::Back }, 0.06f));
		Knockdowns.Add(MakeKnockdown(TEXT("A_Z_Fall_Side"), ELie::Left, { R::None, R::Chest, R::ArmLeft, R::ArmRight, R::Boot }, { S::Right }, 0.06f));
		Knockdowns.Add(MakeKnockdown(TEXT("A_Z_Fall_SideR"), ELie::Right, { R::None, R::Chest, R::ArmLeft, R::ArmRight, R::Boot }, { S::Left }, 0.06f));
		Knockdowns.Add(MakeKnockdown(TEXT("A_Z_Fall_Head"), ELie::Back, { R::Head }, { S::Front, S::Left, S::Right }));
		Knockdowns.Add(MakeKnockdown(TEXT("A_Z_Fall_HeadB"), ELie::Face, { R::Head }, { S::Back }));
		Knockdowns.Add(MakeKnockdown(TEXT("A_Z_Fall_Chest"), ELie::Back, { R::Chest }, { S::Front }));
		Knockdowns.Add(MakeKnockdown(TEXT("A_Z_Fall_Spine"), ELie::Face, { R::Chest, R::Belly, R::Boot }, { S::Back }));
		Knockdowns.Add(MakeKnockdown(TEXT("A_Z_Fall_Gut"), ELie::Face, { R::Belly }, { S::Front, S::Left, S::Right }));
		Knockdowns.Add(MakeKnockdown(TEXT("A_Z_Fall_ShoulderL"), ELie::Back, { R::ArmLeft }, { S::Front }));
		Knockdowns.Add(MakeKnockdown(TEXT("A_Z_Fall_ShoulderR"), ELie::Back, { R::ArmRight }, { S::Front }));
		Knockdowns.Add(MakeKnockdown(TEXT("A_Z_Fall_LegL"), ELie::Left, { R::LegLeft }, Round));
		Knockdowns.Add(MakeKnockdown(TEXT("A_Z_Fall_LegR"), ELie::Right, { R::LegRight }, Round));
		Knockdowns.Add(MakeKnockdown(TEXT("A_Z_Fall_Kick"), ELie::Back, { R::Boot }, { S::Front }));
	}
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
	DOREPLIFETIME(ALEZombieCharacter, Posture);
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
	if (!HasAuthority())
	{
		// Seen for the first time when it was down already.
		if (IsDead()) { EnterDeathState(); }
		else if (Posture.bDown) { OnRep_Posture(); }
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
	for (const TArray<TSoftObjectPtr<UAnimSequenceBase>>* Set : { &IdleAnims, &WalkAnims, &RunAnims, &AlertAnims, &DeathAnims, &HitAnims, &HeavyHitAnims, &FeedingAnims })
	{
		for (const TSoftObjectPtr<UAnimSequenceBase>& Anim : *Set) { LoadOptional(Anim); }
	}
	for (const FLEZombieAttackDef& Def : Attacks) { LoadOptional(Def.Clip); }
	for (const FLEZombieKnockdownDef& Def : Knockdowns) { LoadOptional(Def.Fall); LoadOptional(Def.GetUp); }
	for (const TSoftObjectPtr<UAnimSequenceBase>& Anim : GetUps) { LoadOptional(Anim); }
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
	const int32 RunPick = RunAnims.Num() > 0 ? VariantSeed % RunAnims.Num() : INDEX_NONE;
	UAnimSequenceBase* OwnRun = RunPick != INDEX_NONE ? LoadOptional(RunAnims[RunPick]) : nullptr;
	Anim->RunSequence = OwnRun ? OwnRun : LoadOptional(RunAnim);
	Anim->RunAnimSpeed = OwnRun ? RunAnimSpeeds[RunPick] : RunAnimSpeed;
	Anim->TurnSequence = LoadOptional(TurnAnim);
	Anim->TurnLeftSequence = LoadOptional(TurnLeftAnim);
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
		Anim->SwingInto(0.18f);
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
	return IsLimp() || bOnGround || (GetWorld() && GetWorld()->GetTimeSeconds() < KnockdownEndTime);
}

bool ALEZombieCharacter::IsLimp() const
{
	return Flesh && Flesh->IsLimp();
}

FVector ALEZombieCharacter::GetBodyLocation() const
{
	return Flesh ? Flesh->GetHips() : GetActorLocation();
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
	const float Arms = (LimbDamage[0] >= LimbHealth ? 0.7f : 1.f) * (LimbDamage[1] >= LimbHealth ? 0.7f : 1.f); // a dead arm hits nobody
	const float Damage = (ZombieType == ELEZombieType::Runner ? RunnerAttackDamage : WalkerAttackDamage) * Def.DamageScale * Arms;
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
			// Only the swing itself: a stagger or fall that arrived with the same packet is playing already.
			if (Attacks.IsValidIndex(Attack.Index) && Anim->GetOneShotName() == Attacks[Attack.Index].Clip.GetAssetName())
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

ELEHitRegion ALEZombieCharacter::ClassifyHit(FName Bone, const FVector& ImpactPoint) const
{
	const FVector Local = GetActorTransform().InverseTransformPositionNoScale(ImpactPoint); // forward, right, up from the middle
	const float Height = static_cast<float>(Local.Z) / FMath::Max(1.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()); // -1 feet .. +1 top
	const FString B = Bone.IsNone() ? FString() : Bone.ToString();
	const bool bRight = B.Contains(TEXT("Right")) || (!B.Contains(TEXT("Left")) && Local.Y > 0.0);
	if (B.Contains(TEXT("Head")) || B.Contains(TEXT("Neck")))
	{
		return ELEHitRegion::Head;
	}
	if (B.Contains(TEXT("Arm")) || B.Contains(TEXT("Hand")) || B.Contains(TEXT("Shoulder")))
	{
		return bRight ? ELEHitRegion::ArmRight : ELEHitRegion::ArmLeft;
	}
	if (B.Contains(TEXT("Leg")) || B.Contains(TEXT("Foot")) || B.Contains(TEXT("Toe")))
	{
		return bRight ? ELEHitRegion::LegRight : ELEHitRegion::LegLeft;
	}
	if (B.EndsWith(TEXT("Hips")) || B.EndsWith(TEXT("Spine")))
	{
		return ELEHitRegion::Belly;
	}
	if (ImpactPoint.IsZero())
	{
		return ELEHitRegion::Chest;
	}
	if (B.IsEmpty())
	{
		// No bone (capsule hit): by height.
		if (Height > 0.62f) { return ELEHitRegion::Head; }
		if (Height < -0.15f) { return bRight ? ELEHitRegion::LegRight : ELEHitRegion::LegLeft; }
		if (Height < 0.18f) { return ELEHitRegion::Belly; }
	}
	if (IsLimp())
	{
		return ELEHitRegion::Chest; // lying: the capsule says nothing about left and right
	}
	// High up and well off the middle: the shoulder takes it.
	return FMath::Abs(Local.Y) > 14.0 ? (bRight ? ELEHitRegion::ArmRight : ELEHitRegion::ArmLeft) : ELEHitRegion::Chest;
}

float ALEZombieCharacter::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	// Only the server applies damage: a client calling this on its proxy changes nothing.
	if (!HasAuthority() || IsDead() || DamageAmount <= 0.f)
	{
		return 0.f;
	}
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	const float Weapon = Applied > 0.f ? Applied : DamageAmount;

	FVector Travel = FVector::ZeroVector;
	ELEHitRegion Region = ELEHitRegion::Chest;
	const bool bRadial = DamageEvent.IsOfType(FRadialDamageEvent::ClassID);
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& Point = static_cast<const FPointDamageEvent&>(DamageEvent);
		Travel = Point.ShotDirection;
		Region = ClassifyHit(Point.HitInfo.BoneName, Point.HitInfo.ImpactPoint);
	}
	else if (bRadial)
	{
		Travel = GetActorLocation() - static_cast<const FRadialDamageEvent&>(DamageEvent).Origin;
		Region = ELEHitRegion::None;
	}
	AActor* Source = DamageCauser ? DamageCauser : (EventInstigator ? EventInstigator->GetPawn() : nullptr);
	if (Travel.IsNearlyZero() && Source)
	{
		Travel = GetActorLocation() - Source->GetActorLocation();
	}
	Travel.Z = 0.0;
	if (!Travel.Normalize())
	{
		Travel = -GetActorForwardVector();
	}
	WoundRegion = static_cast<uint8>(Region);
	WoundTravel = Travel;

	const FLEZombieWound Wound = Wounds.IsValidIndex(WoundRegion) ? Wounds[WoundRegion] : FLEZombieWound();
	const float Amount = Weapon * (bRadial ? 1.f : Wound.Damage);
	Health = FMath::Max(0.f, Health - Amount);
	const int32 Limb = Region == ELEHitRegion::ArmLeft ? 0 : Region == ELEHitRegion::ArmRight ? 1 : Region == ELEHitRegion::LegLeft ? 2 : Region == ELEHitRegion::LegRight ? 3 : INDEX_NONE;
	if (Limb != INDEX_NONE)
	{
		LimbDamage[Limb] += Amount;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (LEZombie::IsLeg(Region))
	{
		LimpEndTime = FMath::Max(LimpEndTime, LimbDamage[Limb] >= LimbHealth ? 1e9 : Now + LimpTime * 2.0); // twice in the same leg: lame for good
		ApplyMovementSpeeds();
	}
	if (Health <= 0.f)
	{
		Kill(DamageCauser);
		return Amount;
	}
	AActor* Attacker = EventInstigator && EventInstigator->GetPawn() ? EventInstigator->GetPawn() : DamageCauser;
	LastAttacker = Attacker;

	if (bOnGround)
	{
		// It lies there: the bullet moves it (Strike), and it takes longer to come back.
		StandAt = FMath::Max(StandAt, Now) + 0.5;
		return Amount;
	}
	// Balance: how heavy the hit is, how hurt it is, and whether it was running.
	const float Hurt = 1.f - Health / FMath::Max(MaxHealth, 1.f);
	const float Force = FMath::Clamp(Weapon / FMath::Max(BalanceDamage, 1.f), 0.4f, 3.f);
	const bool bRising = IsKnockedDown();
	const bool bMoving = GetVelocity().Size2D() > 40.f;
	LoseBalance(Wound.Balance * Force * (1.f + 0.4f * Hurt) * (GetVelocity().Size2D() > 380.0 ? 1.25f : 1.f) * (bRising ? 1.6f : 1.f));

	if (Balance <= 0.f || bRadial)
	{
		if (bRising)
		{
			LastAttacker.Reset();
			EndKnockdown(); // halfway up, and down again
			LastAttacker = Attacker;
		}
		Knockdown(Travel, FMath::Lerp(static_cast<float>(DownTime.X), static_cast<float>(DownTime.Y), Hurt) * FMath::FRandRange(0.85f, 1.2f), Region);
		Balance = 40.f;
		return Amount;
	}
	if (!bRising)
	{
		const bool bReels = Balance < StaggerBalance;
		const bool bAttacking = IsAttacking();
		FLEZombieHitReact React;
		React.DirectionByte = FLEZombieHitReact::QuantizeYaw(static_cast<float>(Travel.Rotation().Yaw - GetActorRotation().Yaw));
		React.Region = Region;
		React.Flags = bReels ? FLEZombieHitReact::FlagHeavy : 0;
		const bool bScreaming = Now < ScreamEndTime;
		if (CVarZombieHitClips.GetValueOnGameThread() != 0 && (bReels || Now - LastHitClipTime >= HitClipCooldown))
		{
			// Reeling takes the whole body and carries it; a lighter hit on a walking zombie leaves its legs alone.
			LastHitClipTime = Now;
			React.Flags |= bReels || (!bMoving && !bAttacking && !bScreaming) ? FLEZombieHitReact::FlagClip : FLEZombieHitReact::FlagUpperBody;
			React.Variant = static_cast<uint8>(FMath::RandRange(0, 7)); // clip variety (same on every machine)
		}
		if (bReels || LEZombie::IsArm(Region))
		{
			CancelAttack(); // that arm was to strike
		}
		if (bReels)
		{
			StaggerEndTime = Now + StaggerTime;
			if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(GetController()))
			{
				AI->NotifyStaggered(StaggerTime);
			}
		}
		PublishHitReact(React);
	}
	if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(GetController()))
	{
		AI->NotifyDamaged(Attacker);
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

bool ALEZombieCharacter::Stun(const FVector& Travel, float StunTime, AActor* Shooter, ELEHitRegion Region)
{
	if (!HasAuthority() || IsDead())
	{
		return false;
	}
	if (bOnGround || (IsKnockedDown() && GetWorld()->GetTimeSeconds() < KnockdownAgainTime))
	{
		return false;
	}
	if (IsKnockedDown())
	{
		EndKnockdown();
	}
	FVector Flat(Travel.X, Travel.Y, 0.0);
	if (!Flat.Normalize())
	{
		Flat = -GetActorForwardVector();
	}
	Knockdown(Flat, StunTime, Region);
	if (IsKnockedDown())
	{
		if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(GetController()))
		{
			AI->NotifyStunned(static_cast<float>(KnockdownEndTime - GetWorld()->GetTimeSeconds()));
		}
	}
	return IsKnockedDown();
}

int32 ALEZombieCharacter::ChooseKnockdown(ELEHitRegion Region, float TravelYaw) const
{
	// Fitting falls: made for a blow at this place from this side. Several: any of them.
	const uint8 Side = LEZombie::Bit(LEZombie::SideFromTravelYaw(TravelYaw));
	auto Usable = [this](int32 i) { return LoadOptional(Knockdowns[i].Fall) && LoadOptional(Knockdowns[i].GetUp); };
	TArray<int32, TInlineAllocator<8>> Fitting;
	if (Region != ELEHitRegion::None)
	{
		for (int32 i = 0; i < Knockdowns.Num(); ++i)
		{
			if ((Knockdowns[i].Regions & LEZombie::Bit(Region)) && (Knockdowns[i].Sides & Side) && Usable(i))
			{
				Fitting.Add(i);
			}
		}
		if (Fitting.Num() > 0)
		{
			return Fitting[FMath::RandRange(0, Fitting.Num() - 1)];
		}
	}
	// A push without a place: the fall whose body travels most along it (extracted root paths).
	const float Yaw = FMath::DegreesToRadians(TravelYaw);
	const FVector2f PushMesh(-FMath::Sin(Yaw), FMath::Cos(Yaw)); // (left, forward)
	int32 Index = INDEX_NONE;
	float Best = -2.f;
	for (int32 i = 0; i < Knockdowns.Num(); ++i)
	{
		if (!(Knockdowns[i].Regions & LEZombie::Bit(ELEHitRegion::None)) || !Usable(i))
		{
			continue;
		}
		const LEZombieDrift::FClip* Data = LEZombieDrift::Find(Knockdowns[i].Fall->GetFName());
		const float Score = (Data ? FVector2f::DotProduct(Data->Points.Last().GetSafeNormal(), PushMesh)
			: (Knockdowns[i].bFallsBackwards == (FMath::Abs(TravelYaw) > 90.f)) ? 0.5f : -0.5f) + FMath::FRandRange(0.f, 0.15f); // close calls vary
		if (Score > Best)
		{
			Best = Score;
			Index = i;
		}
	}
	return Index;
}

void ALEZombieCharacter::Knockdown(const FVector& Travel, float StunTime, ELEHitRegion Region)
{
	if (!HasAuthority() || IsDead() || IsKnockedDown() || Knockdowns.Num() == 0)
	{
		return;
	}
	if (MayFallAsPhysics())
	{
		const float Yaw = FRotator::NormalizeAxis(static_cast<float>(Travel.Rotation().Yaw - GetActorRotation().Yaw));
		const double Now = GetWorld()->GetTimeSeconds();
		CancelAttack();
		Drifts.Reset();
		if (LEZombie::IsLeg(Region))
		{
			LimpEndTime = FMath::Max(LimpEndTime, Now + LimpTime * 5.0);
		}
		GetWorldTimerManager().ClearTimer(KnockdownTimer);
		bOnGround = true;
		DownSince = Now;
		StandAt = Now + 1.1 + FMath::Clamp(StunTime, 0.f, 25.f); // the fall itself
		StaggerEndTime = Now + 1000.0;
		if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(GetController()))
		{
			AI->NotifyStaggered(1000.f);
		}
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->DisableMovement();
		SetNetUpdateFrequency(20.f);

		FLEZombieHitReact React;
		React.DirectionByte = FLEZombieHitReact::QuantizeYaw(Yaw);
		React.Region = Region;
		React.Flags = FLEZombieHitReact::FlagKnockdown | FLEZombieHitReact::FlagHeavy | FLEZombieHitReact::FlagLimp;
		React.Variant = static_cast<uint8>(ChooseKnockdown(Region, Yaw) + 1);
		Posture.Serial = static_cast<uint8>(Posture.Serial == 255 ? 1 : Posture.Serial + 1);
		Posture.bDown = 1;
		PublishHitReact(React);
		if (GetNetMode() == NM_DedicatedServer)
		{
			FallLocal(React);
		}
		return;
	}
	const float RelYaw = FRotator::NormalizeAxis(static_cast<float>(Travel.Rotation().Yaw - GetActorRotation().Yaw));
	const int32 Index = ChooseKnockdown(Region, RelYaw);
	if (Index == INDEX_NONE)
	{
		return;
	}
	const FLEZombieKnockdownDef& Def = Knockdowns[Index];
	const float FallStart = FMath::Max(0.f, Def.StunStart);
	const float FallLength = (Def.FallEnd > 0.f ? Def.FallEnd : GetPlayLength(Def.Fall, 1.5f)) - FallStart;
	const float GetUpLength = GetPlayLength(Def.GetUp, 2.5f) / FMath::Max(Def.GetUpRate, 0.1f);
	const double Now = GetWorld()->GetTimeSeconds();

	CancelAttack();
	StunTime = FMath::Clamp(StunTime, 0.f, 25.f);
	const float DownLength = FallLength + StunTime;
	KnockdownEndTime = Now + DownLength + GetUpLength;
	KnockdownAgainTime = Now + DownLength + GetUpLength * 0.45;
	StaggerEndTime = KnockdownEndTime;
	if (LEZombie::IsLeg(Region))
	{
		LimpEndTime = KnockdownEndTime + LimpTime * 4.f; // up again, but that leg is no good
	}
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
	React.Region = Region;
	React.Flags = FLEZombieHitReact::FlagKnockdown | FLEZombieHitReact::FlagHeavy;
	React.Variant = static_cast<uint8>(Index + 1);
	React.HoldTenths = static_cast<uint8>(FMath::RoundToInt(StunTime * 10.f));
	PublishHitReact(React);
}

void ALEZombieCharacter::EndKnockdown()
{
	KnockdownEndTime = 0.0;
	StaggerEndTime = 0.0;
	ApplyMovementSpeeds();
	if (AActor* Attacker = LastAttacker.Get(); Attacker && !IsDead())
	{
		LastAttacker.Reset();
		if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(GetController()))
		{
			AI->NotifyDamaged(Attacker); // it has not forgotten who did that
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------
// The body as physics (ULEZombieBody): the server decides, every machine lets its own body fall
// ---------------------------------------------------------------------------------------------------------------

bool ALEZombieCharacter::MayFallAsPhysics() const
{
	const ULEZombieSubsystem* Sub = ULEZombieSubsystem::Get(this);
	return Flesh && CVarRagdolls.GetValueOnGameThread() != 0 && GetMesh()->GetPhysicsAsset() && (IsDead() || !Sub || Sub->MayFall());
}

UAnimSequenceBase* ALEZombieCharacter::GetGetUp(ELELie Lie) const
{
	const int32 Index = static_cast<int32>(Lie);
	return GetUps.IsValidIndex(Index) ? LoadOptional(GetUps[Index]) : nullptr;
}

void ALEZombieCharacter::Strike(FName Bone, const FVector& At, const FVector& Direction)
{
	if (Flesh)
	{
		Flesh->Strike(Bone, At, Direction, ClassifyHit(Bone, At));
	}
}

void ALEZombieCharacter::FallLocal(const FLEZombieHitReact& React)
{
	if (!Flesh)
	{
		return;
	}
	const FVector Travel = FRotator(0.f, GetActorRotation().Yaw + React.GetRelativeYaw(), 0.f).Vector();
	const int32 Index = React.Variant - 1;
	ULEZombieAnimInstance* Anim = GetZombieAnim();
	if (Anim && Knockdowns.IsValidIndex(Index) && !Flesh->IsLimp())
	{
		if (UAnimSequenceBase* Fall = LoadOptional(Knockdowns[Index].Fall))
		{
			Anim->PlayOneShot(Fall, true, 1.f, FMath::Max(0.f, Knockdowns[Index].StunStart), nullptr, 1.f, -1.f, 0.f, 0.05f);
			LastActionName = Fall->GetName();
		}
	}
	if (Anim)
	{
		Anim->Wound(React.Region);
	}
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore); // people step over it
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Flesh->GoLimp(FallPush(React.Region, Travel), React.Region, IsDead());
}

void ALEZombieCharacter::FollowBody(const FVector& Hips)
{
	// The floor under the hips; the capsule stands on it.
	const double Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LEZombieFloor), false, this);
	FHitResult Floor;
	FVector To(Hips.X, Hips.Y, Hips.Z);
	if (GetWorld()->LineTraceSingleByObjectType(Floor, Hips + FVector(0.0, 0.0, 25.0), Hips - FVector(0.0, 0.0, 400.0), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		To.Z = Floor.ImpactPoint.Z + Half + 2.0;
	}
	if (FVector::DistSquared(To, GetActorLocation()) > 4.0)
	{
		SetActorLocation(To, false, nullptr, ETeleportType::None);
	}
	if (IsDead() || !bOnGround)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (To.Z < HomeLocation.Z - 6000.0)
	{
		Kill(nullptr); // fell out of the world
	}
	else if (Now >= StandAt && (Flesh->GetRestTime() > 0.15f || Now > StandAt + 3.0))
	{
		StandUp();
	}
}

void ALEZombieCharacter::StandUp()
{
	const ELELie Lie = Flesh->ReadLie();
	const UAnimSequenceBase* Clip = GetGetUp(Lie);
	const float Rate = GetUpRates.IsValidIndex(static_cast<int32>(Lie)) ? FMath::Max(GetUpRates[static_cast<int32>(Lie)], 0.1f) : 1.f;
	FTransform Stance = Flesh->GetStance(Clip);
	// Up against a wall: the nearest place a standing body fits.
	FVector Spot = Stance.GetLocation();
	if (GetWorld()->FindTeleportSpot(this, Spot, Stance.Rotator()))
	{
		Stance.SetLocation(Spot);
	}
	SetActorLocationAndRotation(Stance.GetLocation(), Stance.Rotator(), false, nullptr, ETeleportType::None);
	const double Now = GetWorld()->GetTimeSeconds();
	const float Length = RiseDelay + (Clip ? Clip->GetPlayLength() / Rate : 1.f);
	bOnGround = false;
	KnockdownEndTime = Now + Length;
	KnockdownAgainTime = Now + 0.15;
	StaggerEndTime = KnockdownEndTime;
	Balance = 55.f; // unsteady
	BalanceTime = Now + Length * 0.5;
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Posture.Serial = static_cast<uint8>(Posture.Serial == 255 ? 1 : Posture.Serial + 1);
	Posture.bDown = 0;
	Posture.Lie = static_cast<uint8>(Lie);
	WakeForReplication();
	RiseLocal(Lie);
	ForceNetUpdate();
	Drifts.Reset();
	StartDrift(Clip, Rate, RiseDelay);
	if (ALEZombieAIController* AI = Cast<ALEZombieAIController>(GetController()))
	{
		AI->NotifyStaggered(Length);
	}
	GetWorldTimerManager().SetTimer(KnockdownTimer, this, &ALEZombieCharacter::EndKnockdown, Length, false);
	UE_LOG(LogLastExitGame, Display, TEXT("[Server] %s gets up (lay %d) after %.1f s, health %.0f"), *GetName(), static_cast<int32>(Lie), Now - DownSince, Health);
}

void ALEZombieCharacter::RiseLocal(ELELie Lie)
{
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	if (!Flesh || !Flesh->IsLimp())
	{
		return;
	}
	Flesh->Rise();
	ULEZombieAnimInstance* Anim = GetZombieAnim();
	UAnimSequenceBase* Clip = GetGetUp(Lie);
	if (Anim && Clip)
	{
		const int32 Index = static_cast<int32>(Lie);
		Anim->PlayOneShot(Clip, false, GetUpRates.IsValidIndex(Index) ? GetUpRates[Index] : 1.f, 0.f, nullptr, 1.f, -1.f, 0.f, 0.15f, RiseDelay);
		LastActionName = Clip->GetName();
	}
}

void ALEZombieCharacter::OnRep_Posture()
{
	if (!HasActorBegunPlay() || IsDead())
	{
		return;
	}
	if (Posture.bDown && !IsLimp())
	{
		LastPlayedHitSerial = HitReact.Serial;
		FallLocal(HitReact);
	}
	else if (!Posture.bDown && IsLimp())
	{
		RiseLocal(static_cast<ELELie>(FMath::Min<uint8>(Posture.Lie, 3)));
	}
}

void ALEZombieCharacter::Stomp(const FVector& Travel, float Damage, AController* From)
{
	if (!HasAuthority() || IsDead() || !bOnGround)
	{
		return;
	}
	FLEZombieHitReact React;
	React.DirectionByte = FLEZombieHitReact::QuantizeYaw(static_cast<float>(Travel.Rotation().Yaw - GetActorRotation().Yaw));
	React.Region = ELEHitRegion::Boot;
	PublishHitReact(React);
	Health -= Damage;
	StandAt += 0.8;
	if (Health <= 0.f)
	{
		WoundRegion = static_cast<uint8>(ELEHitRegion::Boot);
		WoundTravel = Travel;
		Kill(From ? From->GetPawn() : nullptr);
	}
}

void ALEZombieCharacter::LoseBalance(float Loss)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const double Rested = FMath::Max(0.0, Now - BalanceTime - BalanceRecovery.Y);
	Balance = FMath::Min(100.f, Balance + static_cast<float>(Rested * BalanceRecovery.X)) - Loss;
	BalanceTime = FMath::Max(BalanceTime, Now);
}

void ALEZombieCharacter::NotifyBodyStill()
{
	if (HasAuthority() && IsDead())
	{
		SetNetDormancy(DORM_DormantAll); // nothing about it changes any more
	}
}

void ALEZombieCharacter::LifeSpanExpired()
{
	// Nobody should see it vanish.
	if (HasAuthority() && IsDead() && GetWorld()->GetTimeSeconds() - DiedAt < 90.0)
	{
		const FVector At = GetBodyLocation();
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			FVector Eye;
			FRotator View;
			if (const APlayerController* PC = It->Get())
			{
				PC->GetPlayerViewPoint(Eye, View);
				const FVector Way = At - Eye;
				if (Way.Size() < 600.0 || (Way.Size() < 6000.0 && FVector::DotProduct(Way.GetSafeNormal(), View.Vector()) > 0.45))
				{
					SetLifeSpan(3.f);
					return;
				}
			}
		}
	}
	Super::LifeSpanExpired();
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
		React.Region = ELEHitRegion::None;
		React.Flags = FLEZombieHitReact::FlagHeavy | FLEZombieHitReact::FlagClip;
		React.Variant = static_cast<uint8>(FMath::RandRange(0, 7));
		PublishHitReact(React);
		return true;
	}
	return false;
}

UAnimSequenceBase* ALEZombieCharacter::ChooseHitClip(const FLEZombieHitReact& React) const
{
	const bool bHead = React.Region == ELEHitRegion::Head;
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
	const bool bHead = React.Region == ELEHitRegion::Head;
	const bool bHeavy = (React.Flags & FLEZombieHitReact::FlagHeavy) != 0;
	const bool bClip = (React.Flags & FLEZombieHitReact::FlagClip) != 0;
	const bool bUpper = (React.Flags & FLEZombieHitReact::FlagUpperBody) != 0;
	const bool bKnockdown = (React.Flags & FLEZombieHitReact::FlagKnockdown) != 0;
	const float RelYaw = React.GetRelativeYaw();
	const FVector Travel = FRotator(0.f, GetActorRotation().Yaw + RelYaw, 0.f).Vector();
	const ELEHitSide Side = LEZombie::SideFromTravelYaw(RelYaw);
	FString Played;

	if (React.Region == ELEHitRegion::Boot)
	{
		LEHitEffects::Boot(this, GetActorLocation() + Travel * -20.0 + FVector(0.0, 0.0, 10.0));
	}
	if (bKnockdown && (React.Flags & FLEZombieHitReact::FlagLimp))
	{
		FallLocal(React);
		Played = LastActionName;
	}
	else if (IsLimp())
	{
		if (React.Region == ELEHitRegion::Boot) { Flesh->Shove(Travel * 210.0 + FVector(0.0, 0.0, 40.0)); }
	}
	else if (bKnockdown)
	{
		const int32 Index = React.Variant - 1;
		if (Knockdowns.IsValidIndex(Index))
		{
			const FLEZombieKnockdownDef& Def = Knockdowns[Index];
			UAnimSequenceBase* Fall = LoadOptional(Def.Fall);
			UAnimSequenceBase* GetUp = LoadOptional(Def.GetUp);
			if (Fall)
			{
				Anim->PlayOneShot(Fall, GetUp == nullptr, 1.f, FMath::Max(0.f, Def.StunStart), GetUp, Def.GetUpRate, Def.FallEnd, React.HoldTenths * 0.1f, 0.035f);
				Anim->Wound(React.Region);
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
	LastHitReactDescription = FString::Printf(TEXT("%s%s%s%s%s%s%s"), SideName(Side), RegionName(React.Region), bHeavy ? TEXT(" Heavy") : TEXT(""),
		bKnockdown ? TEXT(" Knockdown") : TEXT(" flinch"), bUpper ? TEXT(" + upper ") : (Played.IsEmpty() ? TEXT("") : TEXT(" + clip ")),
		*Played, TEXT(""));
	LastActionName = Played;
#if !UE_BUILD_SHIPPING
	if (!HasAuthority())
	{
		UE_LOG(LogLastExitGame, Display, TEXT("[Client] %s reacts: %s"), *GetName(), *LastHitReactDescription);
	}
#endif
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
	DiedAt = GetWorld()->GetTimeSeconds();
	const uint8 Index = DeathAnims.Num() > 0 ? static_cast<uint8>(FMath::RandRange(0, DeathAnims.Num() - 1)) : 0;
	DeathState = static_cast<uint8>(1 + Index);
	// Clients learn from the last reaction where the deadly hit was: the body falls (or gives up, if it lies) by that.
	if (WoundTravel.IsNearlyZero())
	{
		WoundTravel = -GetActorForwardVector();
	}
	FLEZombieHitReact React;
	const float Yaw = FRotator::NormalizeAxis(static_cast<float>(WoundTravel.Rotation().Yaw - GetActorRotation().Yaw));
	React.Serial = static_cast<uint8>(HitReact.Serial == 255 ? 1 : HitReact.Serial + 1);
	React.DirectionByte = FLEZombieHitReact::QuantizeYaw(Yaw);
	React.Region = static_cast<ELEHitRegion>(WoundRegion);
	React.Flags = FLEZombieHitReact::FlagKnockdown | FLEZombieHitReact::FlagHeavy | (MayFallAsPhysics() ? FLEZombieHitReact::FlagLimp : 0);
	React.Variant = static_cast<uint8>(ChooseKnockdown(React.Region, Yaw) + 1);
	HitReact = React;
	LastPlayedHitSerial = React.Serial;
	bOnGround = false;
	EnterDeathState();
	ForceNetUpdate();
	if (ULEZombieSubsystem* Sub = ULEZombieSubsystem::Get(this))
	{
		Sub->LimitCorpses();
	}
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
	if (IsDead() && HasActorBegunPlay())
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
	LastPlayedHitSerial = HitReact.Serial;
	bHitSerialInitialised = true;
	if (Flesh && (IsLimp() || ((HitReact.Flags & FLEZombieHitReact::FlagLimp) && MayFallAsPhysics())))
	{
		if (IsLimp()) { Flesh->Die(HitReact.Region); }
		else { FallLocal(HitReact); }
		++HitReactsPlayed;
		LastHitReactDescription = FString::Printf(TEXT("%s%s dead"), SideName(LEZombie::SideFromTravelYaw(HitReact.GetRelativeYaw())), RegionName(HitReact.Region));
		return;
	}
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
		const bool bLying = Anim->IsPlayingOneShot() && Anim->GetOneShotName().Contains(TEXT("GetUp")) == false
			&& Anim->GetOneShotName().Contains(TEXT("Fall"));
		Anim->PlayOneShot(Death, true, 1.f, bLying ? Death->GetPlayLength() * 0.8f : 0.f); // holds the last frame
		LastActionName = Death->GetName();
	}
}
