#include "Player/LECharacter.h"
#include "AI/LECompanionAIController.h"
#include "World/LEMechanism.h"
#include "Core/LEGameMode.h"
#include "Net/UnrealNetwork.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/LEGASPBridge.h"
#include "Animation/LERetargetAnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/LEPlayerController.h"
#include "Core/LEPlayerState.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "MotionWarpingComponent.h"
#include "Movement/LECharacterMovementComponent.h"
#include "Movement/LEParkourComponent.h"
#include "Player/LEBodycamComponent.h"
#include "Player/LEVitalsComponent.h"
#include "Player/LEFlashlightComponent.h"
#include "Player/LEAbilityComponent.h"
#include "Weapon/LEPistolComponent.h"
#include "Perception/AISense_Hearing.h"
#include "Perception/AISense_Sight.h"
#include "Perception/AIPerceptionStimuliSourceComponent.h"
#include "TimerManager.h"

// ------------------------------------------------------------------------------------------------
// Test driver: repeatable input for multiplayer tests (all PIE instances live in one process).
// ------------------------------------------------------------------------------------------------
static TAutoConsoleVariable<int32> CVarTestAutoRun(
	TEXT("le.Test.AutoRun"), 0,
	TEXT("Test driver: 1 = every locally controlled LAST EXIT character runs forward, 2 = runs and holds sprint."),
	ECVF_Cheat);

static TAutoConsoleVariable<float> CVarTestAutoRunYaw(
	TEXT("le.Test.AutoRunYaw"), 0.f,
	TEXT("Test driver: direction of le.Test.AutoRun relative to the facing, in degrees (90 = strafe right, 180 = backwards)."),
	ECVF_Cheat);

static TAutoConsoleVariable<int32> CVarTestTarget(
	TEXT("le.Test.Target"), 0,
	TEXT("Test driver target: 0 = every local player, 1 = only the listen-server host, 2 = only clients."),
	ECVF_Cheat);

static bool LETestTargets(const ALECharacter& Character)
{
	const int32 Target = CVarTestTarget.GetValueOnGameThread();
	return Target == 0 || (Target == 1 && Character.HasAuthority()) || (Target == 2 && !Character.HasAuthority());
}

static void LEForEachLocalCharacter(TFunctionRef<void(ALECharacter&)> Fn)
{
	for (TObjectIterator<ALECharacter> It; It; ++It)
	{
		ALECharacter* Character = *It;
		if (IsValid(Character) && Character->GetWorld() && Character->GetWorld()->IsGameWorld() && Character->IsLocallyControlled() && Character->IsPlayerControlled() && LETestTargets(*Character))
		{
			Fn(*Character);
		}
	}
}

static FAutoConsoleCommand CmdTestPress(
	TEXT("le.Test.Press"),
	TEXT("Test driver: le.Test.Press <Jump|Sprint|Crouch> [HoldSeconds=0.15] - presses the input on every locally controlled character."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		if (Args.Num() < 1)
		{
			return;
		}
		const FName Action(*Args[0]);
		const float Hold = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.15f;
		// Queued and pressed on the character's next tick: a console command runs outside the client world's tick,
		// where the server RPCs a press can start (traversal, interaction) are not sent.
		LEForEachLocalCharacter([&](ALECharacter& Character) { Character.QueueDebugPress(Action, Hold); });
	}),
	ECVF_Cheat);

static FAutoConsoleCommand CmdTestSlide(
	TEXT("le.Test.Slide"),
	TEXT("Test driver: le.Test.Slide <Yaw> [RunSeconds=1.0] [CrouchHold=0.9] - targeted local players face Yaw, sprint forward for RunSeconds, press crouch (slide) and stop running after the hold."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		const float Yaw = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 180.f;
		const float Run = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 1.f;
		const float Hold = Args.Num() > 2 ? FCString::Atof(*Args[2]) : 0.9f;
		LEForEachLocalCharacter([&](ALECharacter& Character)
		{
			if (AController* Controller = Character.GetController())
			{
				Controller->SetControlRotation(FRotator(0.f, Yaw, 0.f));
			}
			UWorld* World = Character.GetWorld();
			if (!World)
			{
				return;
			}
			CVarTestAutoRun->Set(2, ECVF_SetByConsole);
			TWeakObjectPtr<ALECharacter> Weak(&Character);
			FTimerHandle PressHandle;
			World->GetTimerManager().SetTimer(PressHandle, FTimerDelegate::CreateLambda([Weak, Hold]()
			{
				if (ALECharacter* C = Weak.Get())
				{
					UE_LOG(LogLastExitGame, Display, TEXT("[%s] le.Test.Slide: crouch pressed at speed %.0f"), C->HasAuthority() ? TEXT("Server") : TEXT("Client"), C->GetVelocity().Size2D());
					C->DebugPressInput(TEXT("Crouch"), Hold);
				}
			}), FMath::Max(0.05f, Run), false);
			FTimerHandle StopHandle;
			World->GetTimerManager().SetTimer(StopHandle, FTimerDelegate::CreateLambda([]()
			{
				CVarTestAutoRun->Set(0, ECVF_SetByConsole);
			}), FMath::Max(0.05f, Run) + Hold + 0.2f, false);
		});
	}),
	ECVF_Cheat);

static FAutoConsoleCommand CmdTestFace(
	TEXT("le.Test.Face"),
	TEXT("Test driver: le.Test.Face <Yaw> [Pitch=0] - sets the view/facing of every locally controlled character."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		const float Yaw = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 0.f;
		const float Pitch = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.f;
		LEForEachLocalCharacter([&](ALECharacter& Character)
		{
			if (AController* Controller = Character.GetController())
			{
				Controller->SetControlRotation(FRotator(Pitch, Yaw, 0.f));
			}
		});
	}),
	ECVF_Cheat);

static FAutoConsoleCommand CmdCompanionOrder(
	TEXT("le.Companion.Order"),
	TEXT("le.Companion.Order <1-5> - gives the AI teammate an order as if key 1-5 was pressed (local players, le.Test.Target filter): 1 move here, 2 hold, 3 regroup, 4 distract, 5 revive."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		const int32 Key = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 3;
		// Queued and sent from the character's tick: console commands run outside the client world's network context
		// in single-process PIE, where a server RPC would not go out.
		LEForEachLocalCharacter([Key](ALECharacter& Character) { Character.QueueCompanionOrder(Key); });
	}),
	ECVF_Default);

#if !UE_BUILD_SHIPPING
static FAutoConsoleCommandWithWorldAndArgs CmdTestDown(
	TEXT("le.Test.Down"),
	TEXT("Test driver (server): le.Test.Down <me|mate|all> - 0 HP for the host's own character, their AI teammate, or every player."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		const ALECharacter* Mine = PC ? Cast<ALECharacter>(PC->GetPawn()) : nullptr;
		const FString Who = Args.Num() > 0 ? Args[0] : FString(TEXT("me"));
		if (!Mine || !Mine->HasAuthority())
		{
			return;
		}
		for (TActorIterator<ALECharacter> It(World); It; ++It)
		{
			if (It->GetVitals() && (Who == TEXT("all") ? !It->IsCompanion() : *It == (Who == TEXT("mate") ? Mine->GetCompanion() : Mine)))
			{
				if (It->IsCompanion())
				{
					It->SetActorLocation(Mine->GetActorLocation() + Mine->GetActorForwardVector() * 150.f, false, nullptr, ETeleportType::TeleportPhysics);
				}
				It->GetVitals()->ApplyDamage(1000.f);
			}
		}
	}),
	ECVF_Cheat);
#endif

static FAutoConsoleCommand CmdTestLaunch(
	TEXT("le.Test.Launch"),
	TEXT("Test driver (server): le.Test.Launch <UpSpeed> [ForwardSpeed=0] - launches the targeted players' pawns from the server (landing / fall tests)."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		const float Up = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 1000.f;
		const float Forward = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.f;
		for (TObjectIterator<ALECharacter> It; It; ++It)
		{
			ALECharacter* Character = *It;
			if (!IsValid(Character) || !Character->GetWorld() || !Character->GetWorld()->IsGameWorld() || !Character->HasAuthority())
			{
				continue;
			}
			// Target filter on the server copy: 1 = host's own pawn, 2 = remote clients' pawns.
			const bool bHostPawn = Character->IsLocallyControlled();
			const int32 Target = CVarTestTarget.GetValueOnGameThread();
			if ((Target == 1 && !bHostPawn) || (Target == 2 && bHostPawn))
			{
				continue;
			}
			Character->LaunchCharacter(Character->GetActorForwardVector() * Forward + FVector(0.f, 0.f, Up), true, true);
		}
	}),
	ECVF_Cheat);

static FAutoConsoleCommand CmdTestFakeTraversal(
	TEXT("le.Test.FakeTraversal"),
	TEXT("Test driver (cheat simulation): the targeted local players request a Mantle onto a ledge that does not exist. The server must reject it."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		LEForEachLocalCharacter([](ALECharacter& Character)
		{
			if (ULEParkourComponent* Parkour = Character.GetParkour())
			{
				Parkour->DebugSendFakeTraversal();
			}
		});
	}),
	ECVF_Cheat);

static FAutoConsoleCommand CmdDebugChooserSweep(
	TEXT("le.Debug.ChooserSweep"),
	TEXT("Debug: evaluates the GASP traversal chooser over a grid of heights/depths/gaits/speeds for the targeted local players and logs every answer."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		LEForEachLocalCharacter([](ALECharacter& Character)
		{
			if (const ULEParkourComponent* Parkour = Character.FindComponentByClass<ULEParkourComponent>())
			{
				Parkour->DebugChooserSweep();
			}
		});
	}),
	ECVF_Cheat);

static FAutoConsoleCommand CmdTestReport(
	TEXT("le.Test.Report"),
	TEXT("Test driver: logs position, speed, movement state, GASP gait/mode, montage, stamina and correction count of every LAST EXIT character."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		for (TObjectIterator<ALECharacter> It; It; ++It)
		{
			ALECharacter* Character = *It;
			if (!IsValid(Character) || !Character->GetWorld() || !Character->GetWorld()->IsGameWorld())
			{
				continue;
			}
			const ULECharacterMovementComponent* Move = Character->GetLEMovement();
			const ULEVitalsComponent* Vitals = Character->GetVitals();
			const UAnimInstance* Anim = Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
			const TCHAR* Role = Character->HasAuthority() ? TEXT("Server") : TEXT("Client");
			const TCHAR* Control = Character->IsLocallyControlled() ? TEXT("local") : (Character->GetLocalRole() == ROLE_SimulatedProxy ? TEXT("proxy") : TEXT("remote"));
			// Motion matching state of the GASP Anim Blueprint (its own variables): which database / animation it picked.
			auto ReadObjectVar = [Anim](const TCHAR* Name) -> FString
			{
				const FObjectPropertyBase* Prop = Anim ? CastField<FObjectPropertyBase>(Anim->GetClass()->FindPropertyByName(Name)) : nullptr;
				return Prop ? GetNameSafe(Prop->GetObjectPropertyValue_InContainer(Anim)) : FString(TEXT("-"));
			};
			UE_LOG(LogLastExitGame, Display, TEXT("[%s] REPORT %s (%s) MM database %s anim %s"), Role, *Character->GetName(), Control,
				*ReadObjectVar(TEXT("CurrentSelectedDatabase")), *ReadObjectVar(TEXT("CurrentSelectedAnim")));
			UE_LOG(LogLastExitGame, Display, TEXT("[%s] REPORT %s (%s) pos %s speed %.0f mode %s gasp %s/%s anim %s montage %s stamina %.0f hp %.0f corrections %d"),
				Role, *Character->GetName(), Control, *Character->GetActorLocation().ToCompactString(), Character->GetVelocity().Size2D(),
				Move ? *Move->GetMovementName() : TEXT("-"), Character->GetGASPMovementModeName(), Character->GetGaitName(),
				Anim ? *Anim->GetClass()->GetName() : TEXT("-"),
				Anim && Anim->GetCurrentActiveMontage() ? *Anim->GetCurrentActiveMontage()->GetName() : TEXT("-"),
				Vitals ? Vitals->GetStamina() : -1.f, Vitals ? Vitals->GetHealth() : -1.f,
				Move ? Move->GetClientCorrectionCount() : -1);
		}
	}),
	ECVF_Cheat);

static TAutoConsoleVariable<int32> CVarGASPDebug(
	TEXT("le.GASPDebug"), 0,
	TEXT("1 = log the GASP properties sent to the Anim Blueprint for locally controlled characters (once per second)."),
	ECVF_Cheat);

ALECharacter::ALECharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<ULECharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(34.f, 92.f);
	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;
	BaseEyeHeight = StandingEyeHeight;
	CrouchedEyeHeight = StandingEyeHeight - CrouchedEyeHeightOffset;

	// Camera sits on the capsule (not on a head bone) so animation never shakes the replicated view direction.
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("BodycamCamera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(8.f, 0.f, StandingEyeHeight));
	Camera->bUsePawnControlRotation = true;
	Camera->bEnableFirstPersonFieldOfView = true;
	Camera->FirstPersonFieldOfView = 75.f;
	Camera->bEnableFirstPersonScale = true;
	Camera->FirstPersonScale = 0.6f;

	FirstPersonArms = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonArms"));
	FirstPersonArms->SetupAttachment(Camera);
	FirstPersonArms->SetOnlyOwnerSee(true);
	FirstPersonArms->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	FirstPersonArms->SetCollisionProfileName(TEXT("NoCollision"));
	FirstPersonArms->CastShadow = false;
	FirstPersonArms->SetRelativeLocationAndRotation(FVector(-8.f, 0.f, -158.f), FRotator(0.f, -90.f, 0.f));

	// GASP driver: the sample's UEFN mannequin with the motion-matching Anim Blueprint. Never rendered; its pose drives
	// root motion, the bodycam head tracking and the visible body. It must tick even though nobody sees it.
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -92.f), FRotator(0.f, -90.f, 0.f));
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	GetMesh()->SetHiddenInGame(true);
	GetMesh()->CastShadow = false;
	GetMesh()->SetCollisionProfileName(TEXT("NoCollision"));

	// Visible LAST EXIT body, retargeted from the driver. Everyone else sees it; the owner only sees its shadow.
	VisibleBody = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("VisibleBody"));
	VisibleBody->SetupAttachment(GetMesh());
	VisibleBody->SetOwnerNoSee(true);
	VisibleBody->bCastHiddenShadow = true;
	VisibleBody->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::WorldSpaceRepresentation;
	VisibleBody->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	VisibleBody->SetCollisionProfileName(TEXT("CharacterMesh"));
	VisibleBody->SetAnimInstanceClass(ULERetargetAnimInstance::StaticClass());

	Bodycam = CreateDefaultSubobject<ULEBodycamComponent>(TEXT("Bodycam"));
	Parkour = CreateDefaultSubobject<ULEParkourComponent>(TEXT("Parkour"));
	Vitals = CreateDefaultSubobject<ULEVitalsComponent>(TEXT("Vitals"));
	Pistol = CreateDefaultSubobject<ULEPistolComponent>(TEXT("Pistol"));
	Flashlight = CreateDefaultSubobject<ULEFlashlightComponent>(TEXT("Flashlight"));
	Abilities = CreateDefaultSubobject<ULEAbilityComponent>(TEXT("Abilities"));

	// Players are the only sight targets of the zombies (DefaultEngine.ini turns off automatic registration of every
	// pawn, so zombies do not run sight queries against each other).
	PerceptionSource = CreateDefaultSubobject<UAIPerceptionStimuliSourceComponent>(TEXT("PerceptionSource"));

	MotionWarping = CreateDefaultSubobject<UMotionWarpingComponent>(TEXT("MotionWarping"));
	MotionWarping->SetIsReplicated(true);

	// LAST EXIT player model (UE 5.8 First Person template mannequin) and the GASP driver (Game Animation Sample 5.8).
	DefaultBodyMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple")));
	PlayerBodyMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/LastExit/Characters/Player/Mixamo/SK_GasMask.SK_GasMask")));
	PlayerBodyRetargeter = TSoftObjectPtr<UIKRetargeter>(FSoftObjectPath(TEXT("/Game/LastExit/Characters/Player/Mixamo/RTG_UEFN_to_GasMask.RTG_UEFN_to_GasMask")));
	DriverMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin.SKM_UEFN_Mannequin")));
	DriverAnimClass = TSoftClassPtr<UAnimInstance>(FSoftObjectPath(TEXT("/Game/LastExit/Animation/GASP/ABP_LE_GASP.ABP_LE_GASP_C")));

	auto Clip = [](const TCHAR* Name)
	{
		return TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(FString::Printf(TEXT("/Game/LastExit/Characters/Zombies/Own/Anims/%s.%s"), Name, Name)));
	};
	KnockdownFall[0] = Clip(TEXT("A_Z_Fall_Front"));
	KnockdownGetUp[0] = Clip(TEXT("A_Z_GetUp_Front"));
	KnockdownFall[1] = Clip(TEXT("A_Z_Fall_Back"));
	KnockdownGetUp[1] = Clip(TEXT("A_Z_GetUp_Back"));

	SlideEnterMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/LastExit/Animation/Montages/AM_LE_Slide_Enter.AM_LE_Slide_Enter")));
	SlideLoopMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/LastExit/Animation/Montages/AM_LE_Slide_Loop.AM_LE_Slide_Loop")));
	SlideExitMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/LastExit/Animation/Montages/AM_LE_Slide_Exit.AM_LE_Slide_Exit")));
}

ULECharacterMovementComponent* ALECharacter::GetLEMovement() const
{
	return Cast<ULECharacterMovementComponent>(GetCharacterMovement());
}

uint8 ALECharacter::GetTeamId() const
{
	const ALEPlayerState* PS = GetPlayerState<ALEPlayerState>();
	return PS ? PS->GetTeamId() : FGenericTeamId::NoTeam.GetId();
}

FGenericTeamId ALECharacter::GetGenericTeamId() const
{
	return FGenericTeamId(GetTeamId());
}

void ALECharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	ApplyDefaultVisuals();
	Bodycam->Initialise(Camera, FirstPersonArms);
	Bodycam->SetBodyMesh(GetMesh());

	if (ULECharacterMovementComponent* Move = GetLEMovement())
	{
		Move->OnTraversalStarted.AddDynamic(this, &ALECharacter::HandleTraversalStarted);
		Move->OnSlideStateChanged.AddDynamic(this, &ALECharacter::HandleSlideStateChanged);
	}
}

void ALECharacter::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority() && Vitals)
	{
		Vitals->OnHealthChanged.AddDynamic(this, &ALECharacter::HandleHealthChanged);
	}
	if (HasAuthority() && PerceptionSource)
	{
		PerceptionSource->RegisterForSense(UAISense_Sight::StaticClass());
	}
	for (const TSoftObjectPtr<UAnimMontage>* Montage : { &SlideEnterMontage, &SlideLoopMontage, &SlideExitMontage })
	{
		if (UAnimMontage* Loaded = Montage->LoadSynchronous())
		{
			PreloadedAnimations.Add(Loaded);
		}
	}
	for (int32 i = 0; i < 2; ++i)
	{
		for (const TSoftObjectPtr<UAnimSequenceBase>* Clip : { &KnockdownFall[i], &KnockdownGetUp[i] })
		{
			if (UAnimSequenceBase* Loaded = Clip->LoadSynchronous())
			{
				PreloadedAnimations.Add(Loaded);
			}
		}
	}
}

void ALECharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	JustLandedRemaining = FMath::Max(0.f, JustLandedRemaining - DeltaSeconds);
	UpdateNoise(DeltaSeconds);
	UpdateTestDriver();
	if (!PendingDebugPress.IsNone())
	{
		const FName Action = PendingDebugPress;
		PendingDebugPress = NAME_None;
		DebugPressInput(Action, PendingDebugHold);
	}
	UpdateKnockdown();
	UpdateRevive(DeltaSeconds);
	UpdateAirLedgeCatch();
	UpdateBufferedInput();
	if (PendingCompanionOrder > 0)
	{
		const int32 Key = PendingCompanionOrder;
		PendingCompanionOrder = 0;
		IssueCompanionOrder(Key);
	}
	UpdateMovementRequests();
	UpdateSlideAnimation();
	UpdateGASPProperties();
	UpdateOwnBodyFacing();
}

void ALECharacter::ApplyDefaultVisuals()
{
	if (!FirstPersonArms->GetSkeletalMeshAsset() && !DefaultArmsMesh.IsNull())
	{
		if (USkeletalMesh* ArmsAsset = DefaultArmsMesh.LoadSynchronous())
		{
			FirstPersonArms->SetSkeletalMeshAsset(ArmsAsset);
		}
	}
	if (!DefaultArmsAnimClass.IsNull())
	{
		if (UClass* AnimClass = DefaultArmsAnimClass.LoadSynchronous())
		{
			FirstPersonArms->SetAnimInstanceClass(AnimClass);
		}
	}
	if (!GetMesh()->GetSkeletalMeshAsset() && !DriverMesh.IsNull())
	{
		if (USkeletalMesh* Driver = DriverMesh.LoadSynchronous())
		{
			GetMesh()->SetSkeletalMeshAsset(Driver);
		}
	}
	if (!GetMesh()->GetAnimClass() && !DriverAnimClass.IsNull())
	{
		if (UClass* AnimClass = DriverAnimClass.LoadSynchronous())
		{
			GetMesh()->SetAnimInstanceClass(AnimClass);
		}
		else
		{
			UE_LOG(LogLastExitGame, Warning, TEXT("%s: GASP Anim Blueprint %s not found (run Tools/setup_gasp_character.py)."), *GetName(), *DriverAnimClass.ToString());
		}
	}
	if (VisibleBody && !VisibleBody->GetSkeletalMeshAsset())
	{
		// The player character when both its mesh and its retargeter exist; otherwise the UE5 Manny fallback.
		USkeletalMesh* BodyAsset = PlayerBodyMesh.LoadSynchronous();
		bUsingPlayerBody = BodyAsset && PlayerBodyRetargeter.LoadSynchronous();
		if (!bUsingPlayerBody)
		{
			BodyAsset = DefaultBodyMesh.LoadSynchronous();
		}
		if (BodyAsset)
		{
			VisibleBody->SetSkeletalMeshAsset(BodyAsset);
		}
	}
}

// ------------------------------------------------------------------------------------------------
// GASP bridge: what the sample's Anim Blueprint reads through BPI_SandboxCharacter_Pawn
// ------------------------------------------------------------------------------------------------

const TCHAR* ALECharacter::GetGaitName() const
{
	const ULECharacterMovementComponent* Move = GetLEMovement();
	return Move && Move->IsSprinting() ? TEXT("Sprint") : TEXT("Run");
}

const TCHAR* ALECharacter::GetGASPMovementModeName() const
{
	const ULECharacterMovementComponent* Move = GetLEMovement();
	if (!Move)
	{
		return TEXT("OnGround");
	}
	if (Move->IsTraversing() || (Parkour && Parkour->IsDoingTraversal()))
	{
		return TEXT("Traversing");
	}
	if (Move->IsSliding())
	{
		return TEXT("Sliding");
	}
	return Move->IsFalling() || Move->IsGrappling() ? TEXT("InAir") : TEXT("OnGround");
}

void ALECharacter::UpdateGASPProperties()
{
	const ULECharacterMovementComponent* Move = GetLEMovement();
	if (!Move)
	{
		return;
	}
	const FName VarName(*(GASPVariablePrefix + TEXT("Get_PropertiesForAnimation_ReturnValue")));
	const UScriptStruct* Type = nullptr;
	uint8* Props = LEGASP::FindStructVariable(this, VarName, Type);
	if (!Props)
	{
		if (!bWarnedMissingBridge)
		{
			bWarnedMissingBridge = true;
			UE_LOG(LogLastExitGame, Warning, TEXT("%s: no %s variable: the GASP Anim Blueprint gets no character data. Use BP_LE_Character (Tools/setup_gasp_character.py)."), *GetName(), *VarName.ToString());
		}
		return;
	}

	const bool bCrouched = (bIsCrouched && !Move->IsSliding()) || IsDowned(); // downed: low crouch-crawl
	LEGASP::SetEnumByName(Type, Props, TEXT("MovementMode"), GetGASPMovementModeName());
	// First person: the body faces the view; AI teammates face where they run.
	LEGASP::SetEnumByName(Type, Props, TEXT("RotationMode"), IsCompanion() ? TEXT("OrientToMovement") : TEXT("Strafe"));
	LEGASP::SetEnumByName(Type, Props, TEXT("Gait"), GetGaitName());
	LEGASP::SetEnumByName(Type, Props, TEXT("Stance"), bCrouched ? TEXT("Crouch") : TEXT("Stand"));
	LEGASP::SetTransform(Type, Props, TEXT("ActorTransform"), GetActorTransform());
	LEGASP::SetVector(Type, Props, TEXT("Velocity"), GetVelocity());
	LEGASP::SetVector(Type, Props, TEXT("InputAcceleration"), Move->GetCurrentAcceleration());
	LEGASP::SetNumber(Type, Props, TEXT("CurrentMaxAcceleration"), Move->GetMaxAcceleration());
	LEGASP::SetNumber(Type, Props, TEXT("CurrentMaxDeceleration"), Move->GetMaxBrakingDeceleration());
	LEGASP::SetRotator(Type, Props, TEXT("AimingRotation"), GetBaseAimRotation());
	LEGASP::SetBool(Type, Props, TEXT("JustLanded"), JustLandedRemaining > 0.f);
	LEGASP::SetVector(Type, Props, TEXT("LandVelocity"), LandVelocity);
	const FRotator Facing(0.f, GetActorRotation().Yaw, 0.f);
	if (!LEGASP::SetVector(Type, Props, TEXT("OrientationIntent"), Facing.Vector()))
	{
		LEGASP::SetRotator(Type, Props, TEXT("OrientationIntent"), Facing);
	}
	const FHitResult& Floor = Move->CurrentFloor.HitResult;
	LEGASP::SetVector(Type, Props, TEXT("GroundLocation"), Floor.bBlockingHit ? FVector(Floor.ImpactPoint) : GetActorLocation() - FVector(0.f, 0.f, GetSimpleCollisionHalfHeight()));
	LEGASP::SetVector(Type, Props, TEXT("GroundNormal"), Floor.bBlockingHit ? FVector(Floor.ImpactNormal) : FVector::UpVector);

	// Nested input state (what the player wants this frame).
	if (FStructProperty* InputProp = CastField<FStructProperty>(LEGASP::FindField(Type, TEXT("InputState"))))
	{
		void* Input = InputProp->ContainerPtrToValuePtr<void>(Props);
		const bool bLocal = IsLocallyControlled();
		LEGASP::SetBool(InputProp->Struct, Input, TEXT("WantsToSprint"), bLocal && IsPlayerControlled() ? bSprintInputHeld : Move->IsSprinting());
		LEGASP::SetBool(InputProp->Struct, Input, TEXT("WantsToWalk"), false);
		LEGASP::SetBool(InputProp->Struct, Input, TEXT("WantsToStrafe"), !IsCompanion());
		LEGASP::SetBool(InputProp->Struct, Input, TEXT("WantsToAim"), false);
		LEGASP::SetBool(InputProp->Struct, Input, TEXT("WantsToCrouch"), bCrouched);
	}

	// Traversal properties (used by the sample's own traversal component; kept consistent for any GASP Blueprint).
	const FName TraversalVar(*(GASPVariablePrefix + TEXT("Get_PropertiesForTraversal_ReturnValue")));
	const UScriptStruct* TraversalType = nullptr;
	if (uint8* Traversal = LEGASP::FindStructVariable(this, TraversalVar, TraversalType))
	{
		LEGASP::SetObject(TraversalType, Traversal, TEXT("Capsule"), GetCapsuleComponent());
		LEGASP::SetObject(TraversalType, Traversal, TEXT("Mesh"), GetMesh());
		LEGASP::SetObject(TraversalType, Traversal, TEXT("MotionWarping"), MotionWarping);
		LEGASP::SetEnumByName(TraversalType, Traversal, TEXT("MovementMode"), GetGASPMovementModeName());
		LEGASP::SetEnumByName(TraversalType, Traversal, TEXT("Gait"), GetGaitName());
		LEGASP::SetNumber(TraversalType, Traversal, TEXT("Speed"), GetVelocity().Size2D());
	}

#if !UE_BUILD_SHIPPING
	if (CVarGASPDebug.GetValueOnGameThread() > 0 && IsLocallyControlled() && GFrameCounter % 60 == 0)
	{
		UE_LOG(LogLastExitGame, Display, TEXT("[%s] GASP props: mode %s gait %s stance %s speed %.0f accel %.0f justLanded %d"),
			HasAuthority() ? TEXT("Server") : TEXT("Client"), *LEGASP::GetEnumName(Type, Props, TEXT("MovementMode")),
			*LEGASP::GetEnumName(Type, Props, TEXT("Gait")), *LEGASP::GetEnumName(Type, Props, TEXT("Stance")),
			GetVelocity().Size2D(), Move->GetCurrentAcceleration().Size(), JustLandedRemaining > 0.f ? 1 : 0);
	}
#endif
}

// ------------------------------------------------------------------------------------------------
// Movement requests (native; the movement component predicts and replicates them through saved moves)
// ------------------------------------------------------------------------------------------------

void ALECharacter::UpdateMovementRequests()
{
	ULECharacterMovementComponent* Move = GetLEMovement();
	if (!Move || !IsLocallyControlled() || !IsPlayerControlled())
	{
		return; // AI teammates: their controller sets the sprint request
	}
	const bool bBusy = Move->IsTraversing() || Move->IsSliding() || Move->IsRecoveringFromLanding();
	// Sprint: held key, enough stamina, not crouched/sliding/traversing. Stamina is spent on the server (vitals).
	// Shooting, aiming and reloading need both hands: the sprint pauses and resumes by itself.
	const bool bWantSprint = bSprintInputHeld && !bBusy && !bIsCrouched && !IsIncapacitated() && Vitals && !(Pistol && Pistol->WantsGunUp())
		&& (Move->IsSprinting() ? Vitals->HasStaminaToSprint() : Vitals->CanStartSprint());
	Move->SetSprintInput(bWantSprint);
}

void ALECharacter::HandleSlideStateChanged(bool bIsSliding)
{
	if (bIsSliding && HasAuthority())
	{
		ReportMovementNoise(800.f, TEXT("Slide"));
	}
	if (!bIsSliding)
	{
		StopSlideAnimation(true);
		if (IsLocallyControlled())
		{
			if (ULECharacterMovementComponent* Move = GetLEMovement())
			{
				Move->SetSlideInput(false);
				if (!bCrouchInputHeld && !Move->IsTraversing())
				{
					UnCrouch();
				}
			}
		}
	}
}

void ALECharacter::UpdateSlideAnimation()
{
	const ULECharacterMovementComponent* Move = GetLEMovement();
	UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!Move || !Anim)
	{
		return;
	}
	UAnimMontage* Exit = SlideExitMontage.Get();
	if (Move->IsSliding())
	{
		UAnimMontage* Enter = SlideEnterMontage.Get();
		UAnimMontage* Loop = SlideLoopMontage.Get();
		if (!bSlideAnimating)
		{
			bSlideAnimating = true;
			if (Enter)
			{
				// The clip opens with a run-up; the body is already sliding, so start where it drops.
				Anim->Montage_Play(Enter, SlideEnterPlayRate, EMontagePlayReturnType::MontageLength, SlideEnterStartTime);
			}
		}
		else if (Loop && !Anim->Montage_IsPlaying(Loop)
			&& (!Enter || !Anim->Montage_IsPlaying(Enter) || Anim->Montage_GetPosition(Enter) >= SlideEnterEndTime))
		{
			Anim->Montage_Play(Loop, 1.f);
		}
		return;
	}
	if (bSlideAnimating)
	{
		StopSlideAnimation(true);
	}
	// The get-up clip is long: hand the body back to motion matching as soon as it is up, or at once when the player
	// moves on, jumps or falls (otherwise the feet skate through a get-up while running).
	if (Exit && Anim->Montage_IsPlaying(Exit)
		&& (Anim->Montage_GetPosition(Exit) >= SlideExitEndTime || !Move->IsMovingOnGround() || Move->IsTraversing()
			|| (GetVelocity().Size2D() > 260.f && Anim->Montage_GetPosition(Exit) > SlideExitStartTime + 0.15f)))
	{
		Anim->Montage_Stop(0.25f, Exit);
	}
}

void ALECharacter::StopSlideAnimation(bool bPlayExit)
{
	if (!bSlideAnimating)
	{
		return;
	}
	bSlideAnimating = false;
	UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	const ULECharacterMovementComponent* Move = GetLEMovement();
	if (!Anim)
	{
		return;
	}
	if (bPlayExit && SlideExitMontage.Get() && Move && !Move->IsTraversing() && !Move->IsFalling())
	{
		Anim->Montage_Play(SlideExitMontage.Get(), SlideExitPlayRate, EMontagePlayReturnType::MontageLength, SlideExitStartTime); // replaces enter/loop
	}
	else
	{
		for (UAnimMontage* Montage : { SlideEnterMontage.Get(), SlideLoopMontage.Get() })
		{
			if (Montage && Anim->Montage_IsPlaying(Montage))
			{
				Anim->Montage_Stop(0.2f, Montage);
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------
// Test driver
// ------------------------------------------------------------------------------------------------

void ALECharacter::UpdateTestDriver()
{
#if !UE_BUILD_SHIPPING
	if (!IsLocallyControlled() || !IsPlayerControlled())
	{
		return;
	}
	const int32 Mode = LETestTargets(*this) ? CVarTestAutoRun.GetValueOnGameThread() : 0;
	if (Mode > 0)
	{
		AddMovementInput(GetActorForwardVector().RotateAngleAxis(CVarTestAutoRunYaw.GetValueOnGameThread(), FVector::UpVector), 1.f);
	}
	const bool bWantSprint = Mode >= 2;
	if (bWantSprint != bTestAutoSprinting)
	{
		bTestAutoSprinting = bWantSprint;
		bWantSprint ? HandleSprintPressed() : HandleSprintReleased();
	}
#endif
}

void ALECharacter::DebugPressInput(FName Action, float HoldTime)
{
	if (Action == TEXT("Jump"))
	{
		HandleJumpPressed();
	}
	else if (Action == TEXT("Sprint"))
	{
		HandleSprintPressed();
	}
	else if (Action == TEXT("Crouch"))
	{
		HandleCrouchPressed();
	}
	else if (Action == TEXT("Interact"))
	{
		HandleInteract();
		return;
	}
	else if (Action == TEXT("Fire"))
	{
		HandleFirePressed();
	}
	else if (Action == TEXT("Aim"))
	{
		HandleAimPressed();
	}
	else if (Action == TEXT("Reload"))
	{
		HandleReload();
		return;
	}
	else if (Action == TEXT("Holster"))
	{
		HandleHolster();
		return;
	}
	else if (Action == TEXT("Kick"))
	{
		HandleKick();
		return;
	}
	else if (Action == TEXT("Grapple"))
	{
		HandleGrapple();
		return;
	}
	else if (Action == TEXT("Flashlight"))
	{
		HandleFlashlight();
		return;
	}
	else
	{
		UE_LOG(LogLastExitGame, Warning, TEXT("le.Test.Press: unknown action %s (Jump, Sprint, Crouch)."), *Action.ToString());
		return;
	}
	if (HoldTime > 0.f && GetWorld())
	{
		FTimerHandle Handle;
		GetWorld()->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, Action]() { DebugReleaseInput(Action); }), HoldTime, false);
	}
}

void ALECharacter::DebugReleaseInput(FName Action)
{
	if (Action == TEXT("Jump"))
	{
		HandleJumpReleased();
	}
	else if (Action == TEXT("Sprint"))
	{
		HandleSprintReleased();
	}
	else if (Action == TEXT("Crouch"))
	{
		HandleCrouchReleased();
	}
	else if (Action == TEXT("Fire"))
	{
		HandleFireReleased();
	}
	else if (Action == TEXT("Aim"))
	{
		HandleAimReleased();
	}
}

// ------------------------------------------------------------------------------------------------
// Input
// ------------------------------------------------------------------------------------------------

namespace LEInput
{
	static UInputAction* MakeAction(UObject* Outer, const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* Action = NewObject<UInputAction>(Outer, Name, RF_Transient);
		Action->ValueType = Type;
		return Action;
	}

	static void MapAxisKey(UInputMappingContext* Context, UInputAction* Action, const FKey& Key, bool bSwizzleToY, bool bNegate)
	{
		FEnhancedActionKeyMapping& Mapping = Context->MapKey(Action, Key);
		if (bSwizzleToY)
		{
			UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(Context);
			Swizzle->Order = EInputAxisSwizzle::YXZ;
			Mapping.Modifiers.Add(Swizzle);
		}
		if (bNegate)
		{
			Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(Context));
		}
	}
}
void ALECharacter::EnsureDefaultInput()
{
	if (!MoveAction)   { MoveAction = LEInput::MakeAction(this, TEXT("IA_LE_Move"), EInputActionValueType::Axis2D); }
	if (!LookAction)   { LookAction = LEInput::MakeAction(this, TEXT("IA_LE_Look"), EInputActionValueType::Axis2D); }
	if (!JumpAction)   { JumpAction = LEInput::MakeAction(this, TEXT("IA_LE_Jump"), EInputActionValueType::Boolean); }
	if (!SprintAction) { SprintAction = LEInput::MakeAction(this, TEXT("IA_LE_Sprint"), EInputActionValueType::Boolean); }
	if (!CrouchAction) { CrouchAction = LEInput::MakeAction(this, TEXT("IA_LE_Crouch"), EInputActionValueType::Boolean); }
	if (!InteractAction) { InteractAction = LEInput::MakeAction(this, TEXT("IA_LE_Interact"), EInputActionValueType::Boolean); }
	if (!FireAction)   { FireAction = LEInput::MakeAction(this, TEXT("IA_LE_Fire"), EInputActionValueType::Boolean); }
	if (!AimAction)    { AimAction = LEInput::MakeAction(this, TEXT("IA_LE_Aim"), EInputActionValueType::Boolean); }
	if (!ReloadAction) { ReloadAction = LEInput::MakeAction(this, TEXT("IA_LE_Reload"), EInputActionValueType::Boolean); }
	if (!FlashlightAction) { FlashlightAction = LEInput::MakeAction(this, TEXT("IA_LE_Flashlight"), EInputActionValueType::Boolean); }
	if (!KickAction) { KickAction = LEInput::MakeAction(this, TEXT("IA_LE_Kick"), EInputActionValueType::Boolean); }
	if (!GrappleAction) { GrappleAction = LEInput::MakeAction(this, TEXT("IA_LE_Grapple"), EInputActionValueType::Boolean); }
	if (!HolsterAction) { HolsterAction = LEInput::MakeAction(this, TEXT("IA_LE_Holster"), EInputActionValueType::Boolean); }

	if (!MappingContext)
	{
		UInputMappingContext* Context = NewObject<UInputMappingContext>(this, TEXT("IMC_LE_Default"), RF_Transient);

		LEInput::MapAxisKey(Context, MoveAction, EKeys::W, true, false);
		LEInput::MapAxisKey(Context, MoveAction, EKeys::S, true, true);
		LEInput::MapAxisKey(Context, MoveAction, EKeys::D, false, false);
		LEInput::MapAxisKey(Context, MoveAction, EKeys::A, false, true);
		LEInput::MapAxisKey(Context, MoveAction, EKeys::Gamepad_Left2D, false, false);

		{
			FEnhancedActionKeyMapping& Mouse = Context->MapKey(LookAction, EKeys::Mouse2D);
			UInputModifierNegate* NegateY = NewObject<UInputModifierNegate>(Context);
			NegateY->bX = false;
			NegateY->bY = true;
			NegateY->bZ = false;
			Mouse.Modifiers.Add(NegateY);
		}
		{
			FEnhancedActionKeyMapping& Stick = Context->MapKey(LookAction, EKeys::Gamepad_Right2D);
			UInputModifierNegate* NegateY = NewObject<UInputModifierNegate>(Context);
			NegateY->bX = false;
			NegateY->bY = true;
			NegateY->bZ = false;
			Stick.Modifiers.Add(NegateY);
		}

		Context->MapKey(JumpAction, EKeys::SpaceBar);
		Context->MapKey(JumpAction, EKeys::Gamepad_FaceButton_Bottom);
		Context->MapKey(SprintAction, EKeys::LeftShift);
		Context->MapKey(SprintAction, EKeys::Gamepad_LeftThumbstick);
		Context->MapKey(CrouchAction, EKeys::LeftControl);
		Context->MapKey(CrouchAction, EKeys::C);
		Context->MapKey(CrouchAction, EKeys::Gamepad_FaceButton_Right);
		Context->MapKey(InteractAction, EKeys::E);
		Context->MapKey(InteractAction, EKeys::Gamepad_FaceButton_Left);

		Context->MapKey(FireAction, EKeys::LeftMouseButton);
		Context->MapKey(FireAction, EKeys::Gamepad_RightTrigger);
		Context->MapKey(AimAction, EKeys::RightMouseButton);
		Context->MapKey(AimAction, EKeys::Gamepad_LeftTrigger);
		Context->MapKey(ReloadAction, EKeys::R);
		Context->MapKey(ReloadAction, EKeys::Gamepad_RightShoulder);
		Context->MapKey(FlashlightAction, EKeys::F);
		Context->MapKey(FlashlightAction, EKeys::Gamepad_RightThumbstick);
		Context->MapKey(HolsterAction, EKeys::H);
		Context->MapKey(KickAction, EKeys::V);
		Context->MapKey(GrappleAction, EKeys::Q);
		Context->MapKey(GrappleAction, EKeys::Gamepad_LeftShoulder);
		Context->MapKey(HolsterAction, EKeys::Gamepad_FaceButton_Top);

		// AI teammate orders: 1 move here, 2 hold, 3 regroup, 4 distract, 5 revive (d-pad on a gamepad;
		// revive has no pad button of its own: while somebody is down, d-pad down calls for it).
		const FKey OrderKeys[5] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five };
		const FKey PadKeys[4] = { EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_DPad_Right };
		CompanionOrderActions.Reset();
		for (int32 i = 0; i < 5; ++i)
		{
			UInputAction* Action = LEInput::MakeAction(this, *FString::Printf(TEXT("IA_LE_CompanionOrder%d"), i + 1), EInputActionValueType::Boolean);
			Context->MapKey(Action, OrderKeys[i]);
			if (i < 4)
			{
				Context->MapKey(Action, PadKeys[i]);
			}
			CompanionOrderActions.Add(Action);
		}

		MappingContext = Context;
	}
}

void ALECharacter::EnableFirstPersonBody()
{
	// The owner sees their own body (legs, torso, arms when looking down) with the head hidden, so the view and the
	// body are one: the camera rides on the animated head (ULEBodycamComponent::bFollowHead). Done on the owning
	// machine only: everyone else's copy of this pawn keeps its head.
	if (!VisibleBody || !bShowOwnBody || !IsLocallyControlled())
	{
		return;
	}
	VisibleBody->SetOwnerNoSee(false);
	VisibleBody->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::None;
	if (const USkeletalMesh* Asset = VisibleBody->GetSkeletalMeshAsset())
	{
		const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
		for (int32 i = 0; i < Ref.GetNum(); ++i)
		{
			FString Name = Ref.GetBoneName(i).ToString();
			int32 Sep;
			if (Name.FindLastChar(TEXT(':'), Sep)) { Name = Name.Mid(Sep + 1); }
			Name.RemoveFromStart(TEXT("mixamorig_"));
			if (Name.Equals(TEXT("Head"), ESearchCase::IgnoreCase))
			{
				VisibleBody->HideBoneByName(Ref.GetBoneName(i), PBO_None);
				break;
			}
		}
	}
	VisibleBody->MarkRenderStateDirty();

	// The camera rides on this body's head (not the hidden driver's), so the view and the body the player sees are
	// one even while UpdateOwnBodyFacing turns the body with the view.
	OwnBodyBaseRotation = VisibleBody->GetRelativeRotation();
	bOwnBodyFacing = true;
	if (Bodycam && VisibleBody->GetBoneIndex(Bodycam->HeadBoneName) != INDEX_NONE)
	{
		Bodycam->SetBodyMesh(VisibleBody);
	}
}

void ALECharacter::UpdateOwnBodyFacing()
{
	// Turning in place, the animation keeps the feet planted and rotates the root bone against the capsule (GASP
	// offset root). Seen from the eyes, the shoulders and chest then swing through the camera. On the owning machine
	// only, turn the visible body back by that offset: the body always faces where the player looks.
	if (!bOwnBodyFacing || !VisibleBody || !IsLocallyControlled())
	{
		return;
	}
	const USkeletalMeshComponent* Driver = GetMesh();
	if (!Driver || Driver->GetNumBones() == 0)
	{
		return;
	}
	const FRotator RootCS = Driver->GetSocketTransform(Driver->GetBoneName(0), RTS_Component).Rotator();
	VisibleBody->SetRelativeRotation(FRotator(OwnBodyBaseRotation.Pitch, OwnBodyBaseRotation.Yaw - RootCS.Yaw, OwnBodyBaseRotation.Roll));
}

void ALECharacter::PawnClientRestart()
{
	Super::PawnClientRestart();
	EnableFirstPersonBody();

	EnsureDefaultInput();
	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			Subsystem->AddMappingContext(MappingContext, 0);
		}
	}
}

void ALECharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	EnsureDefaultInput();

	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!Input)
	{
		UE_LOG(LogLastExitGame, Error, TEXT("%s requires the Enhanced Input component."), *GetName());
		return;
	}

	Input->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ALECharacter::HandleMove);
	Input->BindAction(LookAction, ETriggerEvent::Triggered, this, &ALECharacter::HandleLook);
	Input->BindAction(JumpAction, ETriggerEvent::Started, this, &ALECharacter::HandleJumpPressed);
	Input->BindAction(JumpAction, ETriggerEvent::Completed, this, &ALECharacter::HandleJumpReleased);
	Input->BindAction(SprintAction, ETriggerEvent::Started, this, &ALECharacter::HandleSprintPressed);
	Input->BindAction(SprintAction, ETriggerEvent::Completed, this, &ALECharacter::HandleSprintReleased);
	Input->BindAction(CrouchAction, ETriggerEvent::Started, this, &ALECharacter::HandleCrouchPressed);
	Input->BindAction(CrouchAction, ETriggerEvent::Completed, this, &ALECharacter::HandleCrouchReleased);
	Input->BindAction(FireAction, ETriggerEvent::Started, this, &ALECharacter::HandleFirePressed);
	Input->BindAction(FireAction, ETriggerEvent::Completed, this, &ALECharacter::HandleFireReleased);
	Input->BindAction(AimAction, ETriggerEvent::Started, this, &ALECharacter::HandleAimPressed);
	Input->BindAction(AimAction, ETriggerEvent::Completed, this, &ALECharacter::HandleAimReleased);
	Input->BindAction(ReloadAction, ETriggerEvent::Started, this, &ALECharacter::HandleReload);
	Input->BindAction(FlashlightAction, ETriggerEvent::Started, this, &ALECharacter::HandleFlashlight);
	Input->BindAction(HolsterAction, ETriggerEvent::Started, this, &ALECharacter::HandleHolster);
	Input->BindAction(KickAction, ETriggerEvent::Started, this, &ALECharacter::HandleKick);
	Input->BindAction(GrappleAction, ETriggerEvent::Started, this, &ALECharacter::HandleGrapple);
	if (InteractAction)
	{
		Input->BindAction(InteractAction, ETriggerEvent::Started, this, &ALECharacter::HandleInteract);
	}
	if (CompanionOrderActions.Num() == 5)
	{
		Input->BindAction(CompanionOrderActions[0], ETriggerEvent::Started, this, &ALECharacter::HandleCompanionOrder1);
		Input->BindAction(CompanionOrderActions[1], ETriggerEvent::Started, this, &ALECharacter::HandleCompanionOrder2);
		Input->BindAction(CompanionOrderActions[2], ETriggerEvent::Started, this, &ALECharacter::HandleCompanionOrder3);
		Input->BindAction(CompanionOrderActions[3], ETriggerEvent::Started, this, &ALECharacter::HandleCompanionOrder4);
		Input->BindAction(CompanionOrderActions[4], ETriggerEvent::Started, this, &ALECharacter::HandleCompanionOrder5);
	}
}

ALECharacter* ALECharacter::GetCompanion() const
{
	if (ALECharacter* Mine = Companion.Get())
	{
		return Mine;
	}
	// Fallback: the teammate whose leader is this pawn (replicated, so it also works on clients).
	for (TActorIterator<ALECharacter> It(GetWorld()); It; ++It)
	{
		if (It->GetCompanionLeader() == this)
		{
			return *It;
		}
	}
	return nullptr;
}

void ALECharacter::IssueCompanionOrder(int32 OrderKey)
{
	if (!IsLocallyControlled() || IsCompanion() || OrderKey < 1 || OrderKey > 5)
	{
		return;
	}
	if (OrderKey == 3)
	{
		// "Come back to me" from somebody who is down, or to a teammate who is down, means: revive.
		const ALECharacter* Mine = GetCompanion();
		OrderKey = IsDowned() || (Mine && Mine->IsDowned()) ? 5 : 3;
	}
	// The point under the crosshair (MOVE HERE / DISTRACT): view trace up to 60 m, else 15 m ahead.
	FVector ViewLocation;
	FRotator ViewRotation;
	if (const AController* C = GetController())
	{
		C->GetPlayerViewPoint(ViewLocation, ViewRotation);
	}
	else
	{
		return;
	}
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LECompanionAim), false, this);
	if (ALECharacter* Mine = GetCompanion())
	{
		Params.AddIgnoredActor(Mine);
	}
	const FVector End = ViewLocation + ViewRotation.Vector() * 6000.f;
	const FVector Target = GetWorld()->LineTraceSingleByChannel(Hit, ViewLocation, End, ECC_Visibility, Params)
		? FVector(Hit.ImpactPoint) : ViewLocation + ViewRotation.Vector() * 1500.f;
	UE_LOG(LogLastExitGame, Display, TEXT("[%s] %s: teammate order %d at %s"), HasAuthority() ? TEXT("Server") : TEXT("Client"), *GetName(), OrderKey, *Target.ToCompactString());
	if (ALEPlayerController* PC = Cast<ALEPlayerController>(GetController()))
	{
		PC->Server_CompanionOrder(static_cast<uint8>(OrderKey), Target);
	}
}

void ALECharacter::ApplyCompanionOrder(uint8 OrderKey, const FVector& Target)
{
	ALECharacter* Mine = GetCompanion();
	ALECompanionAIController* AI = Mine ? Cast<ALECompanionAIController>(Mine->GetController()) : nullptr;
	if (Mine && OrderKey == 5 && Mine->IsDowned() && !IsDowned())
	{
		Mine->StartReviveBy(this); // the teammate is the one who needs help
		return;
	}
	if (!AI || (IsDowned() && OrderKey != 5))
	{
		UE_LOG(LogLastExitGame, Display, TEXT("[%s] %s: teammate order %d ignored (teammate %s, controller %s, downed %d)"), HasAuthority() ? TEXT("Server") : TEXT("Client"), *GetName(), OrderKey,
			*GetNameSafe(Mine), Mine ? *GetNameSafe(Mine->GetController()) : TEXT("-"), IsDowned() ? 1 : 0);
		return;
	}
	static const ELECompanionOrder Orders[6] = { ELECompanionOrder::Follow, ELECompanionOrder::MoveHere, ELECompanionOrder::Hold,
		ELECompanionOrder::Regroup, ELECompanionOrder::Distract, ELECompanionOrder::Revive };
	AI->GiveOrder(Orders[FMath::Clamp<int32>(OrderKey, 0, 5)], Target);
}

void ALECharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ALECharacter, CompanionLeader, COND_InitialOnly);
	DOREPLIFETIME(ALECharacter, CompanionOrderState);
	DOREPLIFETIME(ALECharacter, Knockdown);
	DOREPLIFETIME(ALECharacter, ReviveProgress);
}

void ALECharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	// A player gets their AI teammate when they first spawn (ALEGameMode::SpawnCompanionFor, le.Companion.Enable).
	if (HasAuthority() && Cast<APlayerController>(NewController) && !Companion.IsValid())
	{
		if (ALEGameMode* GM = GetWorld()->GetAuthGameMode<ALEGameMode>())
		{
			GM->SpawnCompanionFor(this);
		}
	}
}

void ALECharacter::HandleMove(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	AddMovementInput(GetActorForwardVector(), Axis.Y);
	AddMovementInput(GetActorRightVector(), Axis.X);
}

void ALECharacter::HandleLook(const FInputActionValue& Value)
{
	FVector2D Axis = Value.Get<FVector2D>() * MouseSensitivity;
	if (IsKnockedDown())
	{
		Axis *= 0.35; // dazed
	}
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(bInvertLook ? -Axis.Y : Axis.Y);
}

void ALECharacter::FaceRotation(FRotator NewControlRotation, float DeltaTime)
{
	// Turning the capsule mid-traversal would turn the montage's root motion with it (and the server's copy would turn
	// differently): looking back during a vault sent the body sideways. Hold the heading until the traversal ends.
	if (const ULECharacterMovementComponent* Move = GetLEMovement())
	{
		if (Move->IsTraversing() || Move->IsOnLadder())
		{
			return;
		}
	}
	Super::FaceRotation(NewControlRotation, DeltaTime);
}

void ALECharacter::GetHeavyAssets(TArray<FSoftObjectPath>& Out) const
{
	for (const FSoftObjectPath& Path : { DriverAnimClass.ToSoftObjectPath(), DriverMesh.ToSoftObjectPath(), PlayerBodyMesh.ToSoftObjectPath(), PlayerBodyRetargeter.ToSoftObjectPath() })
	{
		if (Path.IsValid())
		{
			Out.Add(Path);
		}
	}
}

ALEButton* ALECharacter::FindInteractTarget() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	FVector ViewLoc;
	FRotator ViewRot;
	GetActorEyesViewPoint(ViewLoc, ViewRot);
	if (const AController* C = GetController())
	{
		C->GetPlayerViewPoint(ViewLoc, ViewRot);
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LEInteract), false, this);
	FHitResult Hit;
	const FVector End = ViewLoc + ViewRot.Vector() * 300.f;
	if (World->SweepSingleByChannel(Hit, ViewLoc, End, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(12.f), Params))
	{
		if (ALEButton* Button = Cast<ALEButton>(Hit.GetActor()))
		{
			return Button;
		}
	}
	// Forgiving fallback: the nearest button within reach roughly in front of us.
	ALEButton* Best = nullptr;
	float BestDist = 230.f;
	for (TActorIterator<ALEButton> It(World); It; ++It)
	{
		const FVector To = It->GetActorLocation() - GetActorLocation();
		const float Dist = To.Size();
		if (Dist < BestDist && FVector::DotProduct(To.GetSafeNormal2D(), ViewRot.Vector().GetSafeNormal2D()) > 0.3f)
		{
			Best = *It;
			BestDist = Dist;
		}
	}
	return Best;
}

void ALECharacter::HandleInteract()
{
	if (IsIncapacitated() || !IsLocallyControlled())
	{
		return;
	}
	ALEButton* Button = FindInteractTarget();
	if (!Button)
	{
		return;
	}
	UE_LOG(LogLastExitGame, Display, TEXT("[%s] %s: interact %s"), HasAuthority() ? TEXT("Server") : TEXT("Client"), *GetName(), *Button->GetName());
	if (ALEPlayerController* PC = Cast<ALEPlayerController>(GetController()))
	{
		PC->Server_Interact(Button);
	}
}

void ALECharacter::UpdateAirLedgeCatch()
{
	// Holding jump after a jump keeps catching Climbable ledges in the air (sill to sill up a facade): the climb
	// starts as soon as the next sill is within reach, which is usually on the way up, not at the jump press.
	// Pushing forward while in the air does the same for any ledge in reach (THE FINALS-style auto mantle).
	if (!Parkour || !IsLocallyControlled() || !IsPlayerControlled() || IsIncapacitated())
	{
		return;
	}
	const ULECharacterMovementComponent* Move = GetLEMovement();
	const UWorld* World = GetWorld();
	if (!Move || !World || !Move->IsFalling() || Parkour->IsDoingTraversal())
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	const bool bJumpCatch = bJumpInputHeld && Now - JumpPressTime <= Parkour->AirCatchWindow;
	const FVector Input = GetLastMovementInputVector().GetSafeNormal2D();
	const FVector Facing = GetActorForwardVector().GetSafeNormal2D();
	const bool bForwardCatch = Parkour->bAirMantleOnForward && FVector::DotProduct(Input, Facing) > 0.6f;
	// Only catch ledges we are actually flying towards: jumping off a roof and turning round must not pull us back
	// onto the edge we just left.
	const FVector Vel2D = GetVelocity() * FVector(1.f, 1.f, 0.f);
	const bool bMovingTowards = Vel2D.Size() < 150.f || FVector::DotProduct(Vel2D.GetSafeNormal(), Facing) > 0.3f;
	if (!(bJumpCatch || bForwardCatch) || !bMovingTowards || Now - LastAirCatchScanTime < 0.06)
	{
		return;
	}
	LastAirCatchScanTime = Now;
	Parkour->TryTraversal(true);
}

void ALECharacter::HandleJumpPressed()
{
	bJumpInputHeld = true;
	JumpPressTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (IsIncapacitated())
	{
		return;
	}
	// Contextual: in front of a valid obstacle Space starts the GASP traversal (also mid-air to catch ledges).
	if (Parkour && Parkour->bTraverseOnJump && Parkour->TryTraversal())
	{
		return;
	}
	const ULECharacterMovementComponent* Move = GetLEMovement();
	if (Move && (Move->IsTraversing() || Move->IsRecoveringFromLanding() || (Move->IsFalling() && !Move->HasCoyoteTime())))
	{
		JumpBufferTime = JumpPressTime; // too early: jump as soon as we are back on the ground (UpdateBufferedInput)
		return;
	}
	Jump(); // CMC jump flag -> predicted and replayed by the server; GASP's jump databases animate it
}

void ALECharacter::UpdateBufferedInput()
{
	const UWorld* World = GetWorld();
	ULECharacterMovementComponent* Move = GetLEMovement();
	if (!World || !Move || !IsLocallyControlled() || !IsPlayerControlled())
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	// A slide request outlives a tapped crouch key for a moment (it starts on the next move and, after a server
	// correction, may have to start again); then it is dropped.
	if (Move->WantsToSlide() && !Move->IsSliding() && !bCrouchInputHeld && Now - SlideRequestTime > 0.35)
	{
		Move->SetSlideInput(false);
		UnCrouch();
	}
	if (Move->IsTraversing() || !Move->IsMovingOnGround())
	{
		return;
	}
	if (Now - JumpBufferTime <= JumpBufferWindow && !Move->IsRecoveringFromLanding())
	{
		JumpBufferTime = -10.0;
		bSlideOnLanding = false;
		const bool bHeld = bJumpInputHeld;
		HandleJumpPressed();
		bJumpInputHeld = bHeld;
		return;
	}
	if (bSlideOnLanding)
	{
		bSlideOnLanding = false;
		if (bCrouchInputHeld)
		{
			HandleCrouchPressed();
		}
	}
}

void ALECharacter::HandleJumpReleased()
{
	bJumpInputHeld = false;
	StopJumping();
}

void ALECharacter::HandleSprintPressed()
{
	bSprintInputHeld = true;
	if (bIsCrouched && GetLEMovement() && !GetLEMovement()->IsSliding())
	{
		UnCrouch(); // sprinting stands the character up
	}
}

void ALECharacter::HandleSprintReleased()
{
	bSprintInputHeld = false;
}

void ALECharacter::HandleCrouchPressed()
{
	bCrouchInputHeld = true;
	ULECharacterMovementComponent* Move = GetLEMovement();
	if (!Move || Move->IsTraversing() || IsIncapacitated())
	{
		return;
	}
	// Fast enough: slide (predicted custom movement mode); otherwise crouch.
	if (Move->IsFalling() && GetVelocity().Size2D() >= Move->SlideEnterMinSpeed)
	{
		bSlideOnLanding = true; // land straight into a slide
		return;
	}
	if (Move->CanStartSlide())
	{
		SlideRequestTime = GetWorld()->GetTimeSeconds();
		Move->SetSlideInput(true);
		return;
	}
	Crouch();
}

void ALECharacter::HandleCrouchReleased()
{
	bCrouchInputHeld = false;
	ULECharacterMovementComponent* Move = GetLEMovement();
	if (!Move)
	{
		return;
	}
	if (Move->IsSliding())
	{
		// A slide runs out on its own (speed, slope, jump): letting go of crouch does not cut it short.
		// HandleSlideStateChanged clears the request and stands up when it ends.
		return;
	}
	bSlideOnLanding = false;
	if (Move->WantsToSlide())
	{
		return; // about to start: a tap is enough (UpdateBufferedInput drops the request if no slide comes of it)
	}
	UnCrouch();
}

bool ALECharacter::CanJumpInternal_Implementation() const
{
	const ULECharacterMovementComponent* Move = GetLEMovement();
	if ((Move && Move->IsTraversing()) || IsKnockedDown())
	{
		return false;
	}
	if (Move && Move->IsSliding())
	{
		return JumpIsAllowedInternal(); // slide-jump: crouched capsule is allowed to jump
	}
	if (Move && Move->HasCoyoteTime() && !bIsCrouched)
	{
		return true; // just ran off an edge: the jump still counts
	}
	return Super::CanJumpInternal_Implementation();
}

// ------------------------------------------------------------------------------------------------
// Landing, crouch and traversal hooks
// ------------------------------------------------------------------------------------------------

void ALECharacter::OnJumped_Implementation()
{
	Super::OnJumped_Implementation();
	if (HasAuthority())
	{
		// Pushing off is audible nearby (the landing that follows is louder, see Landed).
		ReportMovementNoise(GetVelocity().Size2D() > 450.f ? 900.f : 600.f, TEXT("Jump"));
	}
}

void ALECharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	const ULECharacterMovementComponent* Move = GetLEMovement();
	if (!Move || bClientUpdating)
	{
		return; // ignore landings re-simulated during client move replays
	}
	const float Impact = Move->GetLastLandingImpactSpeed();
	// Stepping down a stair or off a kerb is a "landing" of a few cm: no landing animation (it ducks the head) and no
	// camera dip for those, only for real drops.
	const bool bRealLanding = Impact >= MinLandingReactionSpeed;
	// GASP landing animation: the Anim Blueprint picks light/heavy land databases from JustLanded + LandVelocity.
	// Running out of an ordinary jump: no landing clip either (it squats the body for half a second at full speed); motion
	// matching goes from the fall straight into the stride. The sample's thresholds are for normal gravity.
	const bool bRunsOut = Impact < RunOutLandingSpeed && Move->GetCurrentAcceleration().Size2D() > 1.f && GetVelocity().Size2D() > 300.f;
	if (bRealLanding && !bRunsOut)
	{
		JustLandedRemaining = JustLandedTime;
		LandVelocity = FVector(GetVelocity().X, GetVelocity().Y, -Impact / FMath::Sqrt(FMath::Max(1.f, Move->GravityScale)));
	}

	if (bRealLanding && IsLocallyControlled() && Bodycam)
	{
		Bodycam->AddLandingImpact(Impact);
	}
	if (HasAuthority() && Vitals)
	{
		Vitals->ApplyFallDamage(Impact); // server's own landing simulation, never a client-reported speed
	}
	if (HasAuthority() && Impact > 350.f)
	{
		ReportMovementNoise(FMath::Clamp(Impact * 1.2f, 600.f, 2200.f), TEXT("Landing"));
	}
}

void ALECharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	if (Bodycam)
	{
		Bodycam->SetTargetEyeHeight(StandingEyeHeight - CrouchedEyeHeightOffset, ScaledHalfHeightAdjust);
	}
}

void ALECharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	if (Bodycam)
	{
		Bodycam->SetTargetEyeHeight(StandingEyeHeight, -ScaledHalfHeightAdjust);
	}
}

void ALECharacter::HandleTraversalStarted(ELETraversalType Type, float ObstacleHeight)
{
	if (HasAuthority())
	{
		ReportMovementNoise(900.f, TEXT("Traversal"));
	}
	if (Bodycam && IsLocallyControlled())
	{
		Bodycam->OnTraversalStarted(Type, ObstacleHeight);
	}
}

// ------------------------------------------------------------------------------------------------
// Weapon input and knock-down
// ------------------------------------------------------------------------------------------------

void ALECharacter::HandleFirePressed()
{
	if (Pistol && !IsIncapacitated())
	{
		Pistol->PressFire();
	}
}

void ALECharacter::HandleFireReleased()
{
	if (Pistol)
	{
		Pistol->ReleaseFire();
	}
}

void ALECharacter::HandleAimPressed()
{
	if (Pistol)
	{
		Pistol->SetAimHeld(true);
	}
}

void ALECharacter::HandleAimReleased()
{
	if (Pistol)
	{
		Pistol->SetAimHeld(false);
	}
}

void ALECharacter::HandleReload()
{
	if (Pistol)
	{
		Pistol->PressReload();
	}
}

void ALECharacter::HandleKick()
{
	if (Abilities)
	{
		Abilities->Kick();
	}
}

void ALECharacter::HandleGrapple()
{
	if (Abilities)
	{
		Abilities->Grapple();
	}
}

void ALECharacter::HandleFlashlight()
{
	if (Flashlight)
	{
		Flashlight->Toggle();
	}
}

void ALECharacter::HandleHolster()
{
	if (Pistol && !IsIncapacitated())
	{
		Pistol->ToggleHolster();
	}
}

bool ALECharacter::IsKnockedDown() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < KnockdownEnd;
}

bool ALECharacter::IsFriendlyTo(const ALECharacter* Other) const
{
	if (!Other || Other == this)
	{
		return true;
	}
	const ALECharacter* Mine = CompanionLeader ? CompanionLeader.Get() : this;
	const ALECharacter* Theirs = Other->CompanionLeader ? Other->CompanionLeader.Get() : Other;
	return Mine == Theirs || (Mine->GetTeamId() != FGenericTeamId::NoTeam.GetId() && Mine->GetTeamId() == Theirs->GetTeamId());
}

bool ALECharacter::ApplyKnockdown(FVector Travel, float HoldTime)
{
	const ULECharacterMovementComponent* Move = GetLEMovement();
	if (!HasAuthority() || !Move || IsDowned() || bKnockdownPending || GetWorld()->GetTimeSeconds() < KnockdownEnd + KnockdownProtection)
	{
		return false;
	}
	if (Move->IsTraversing() || Move->IsOnLadder())
	{
		// In the middle of a vault or on a ladder: falls as soon as the hands are off (UpdateKnockdown).
		bKnockdownPending = true;
		PendingKnockdownTravel = Travel;
		PendingKnockdownHold = HoldTime;
		return true;
	}
	Knockdown.Serial = Knockdown.Serial == 255 ? 1 : Knockdown.Serial + 1;
	Knockdown.bBackwards = FVector::DotProduct(Travel.GetSafeNormal2D(), GetActorForwardVector()) < 0.0 ? 1 : 0;
	Knockdown.HoldTenths = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(HoldTime * 10.f), 0, 255));
	ForceNetUpdate();
	StartKnockdown();
	return true;
}

void ALECharacter::OnRep_Knockdown()
{
	if (Knockdown.Serial != 0)
	{
		StartKnockdown();
	}
}

void ALECharacter::StartKnockdown()
{
	const int32 Side = Knockdown.bBackwards ? 1 : 0;
	UAnimSequenceBase* Fall = KnockdownFall[Side].LoadSynchronous();
	UAnimSequenceBase* GetUp = KnockdownGetUp[Side].LoadSynchronous();
	const float Hold = Knockdown.HoldTenths * 0.1f;
	// The same length on every machine, with or without the clips.
	const FVector2D FallPart = KnockdownFallPart[Side], GetUpPart = KnockdownGetUpPart[Side];
	const float Length = static_cast<float>(FallPart.Y - FallPart.X) / KnockdownFallRate + Hold + static_cast<float>(GetUpPart.Y - GetUpPart.X) / KnockdownGetUpRate;
	// Free to move while the last bit of the get-up blends into the first step.
	KnockdownEnd = GetWorld()->GetTimeSeconds() + FMath::Max(0.5f, Length - 0.35f);
	if (ULERetargetAnimInstance* Anim = VisibleBody ? Cast<ULERetargetAnimInstance>(VisibleBody->GetAnimInstance()) : nullptr)
	{
		Anim->PlayKnockdown(Fall, FallPart, KnockdownFallRate, Hold, GetUp, GetUpPart, KnockdownGetUpRate);
	}
	StopJumping();
	JumpBufferTime = -10.0;
	bSlideOnLanding = false;
	if (ULECharacterMovementComponent* Move = GetLEMovement())
	{
		if (IsLocallyControlled())
		{
			Move->SetSprintInput(false);
			Move->SetSlideInput(false);
			UnCrouch();
		}
	}
	UE_LOG(LogLastExitGame, Display, TEXT("[%s] %s knocked down (%s) for %.1f s"), HasAuthority() ? TEXT("Server") : TEXT("Client"), *GetName(),
		Side ? TEXT("backwards") : TEXT("forwards"), static_cast<float>(KnockdownEnd - GetWorld()->GetTimeSeconds()));
}

void ALECharacter::UpdateKnockdown()
{
	if (bKnockdownPending && HasAuthority())
	{
		const ULECharacterMovementComponent* Move = GetLEMovement();
		if (Move && !Move->IsTraversing() && !Move->IsOnLadder())
		{
			bKnockdownPending = false;
			ApplyKnockdown(PendingKnockdownTravel, PendingKnockdownHold);
		}
	}
}

bool ALECharacter::IsDowned() const
{
	return Vitals && Vitals->GetHealth() <= 0.f;
}

bool ALECharacter::CanRevive(const ALECharacter* Downed) const
{
	if (!Downed || Downed == this || !Downed->IsDowned() || IsIncapacitated() || !IsFriendlyTo(Downed)
		|| FVector::Dist(GetActorLocation(), Downed->GetActorLocation()) > Downed->ReviveRange)
	{
		return false;
	}
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LERevive), false, this);
	Params.AddIgnoredActor(Downed);
	FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	return !GetWorld()->LineTraceSingleByObjectType(Hit, GetActorLocation(), Downed->GetActorLocation(), Solid, Params);
}

bool ALECharacter::StartReviveBy(ALECharacter* Helper)
{
	if (!HasAuthority() || !Helper || !Helper->CanRevive(this))
	{
		return false;
	}
	if (ReviveHelper.Get() == Helper)
	{
		return true;
	}
	if (const ALECharacter* Other = ReviveHelper.Get(); Other && Other->CanRevive(this))
	{
		return false; // somebody is on it
	}
	ReviveHelper = Helper;
	ReviveElapsed = 0.f;
	UE_LOG(LogLastExitGame, Display, TEXT("[Server] %s is reviving %s"), *Helper->GetName(), *GetName());
	return true;
}

void ALECharacter::UpdateRevive(float DeltaSeconds)
{
	if (!HasAuthority() || (ReviveElapsed <= 0.f && !ReviveHelper.IsValid()))
	{
		return;
	}
	const ALECharacter* Helper = ReviveHelper.Get();
	if (!Helper || !Helper->CanRevive(this))
	{
		ReviveHelper.Reset();
		ReviveElapsed = 0.f;
		ReviveProgress = 0;
		return;
	}
	ReviveElapsed += DeltaSeconds;
	ReviveProgress = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(100.f * ReviveElapsed / FMath::Max(0.1f, ReviveTime)), 1, 100));
	if (ReviveElapsed >= ReviveTime)
	{
		UE_LOG(LogLastExitGame, Display, TEXT("[Server] %s got %s back up"), *Helper->GetName(), *GetName());
		ReviveHelper.Reset();
		ReviveElapsed = 0.f;
		ReviveProgress = 0;
		Vitals->Revive(ReviveHealth, ReviveProtection);
	}
}

void ALECharacter::HandleHealthChanged(float NewHealth, float OldHealth)
{
	// Server: 0 HP puts the player down (crawling, no sprint or parkour). A teammate gets them up again (StartReviveBy).
	if (NewHealth <= 0.f && OldHealth > 0.f)
	{
		if (ALEPlayerState* PS = GetPlayerState<ALEPlayerState>())
		{
			PS->SetLifeState(ELELifeState::Downed);
		}
		if (ULECharacterMovementComponent* Move = GetLEMovement())
		{
			Move->SetSprintInput(false);
		}
		UE_LOG(LogLastExitGame, Display, TEXT("[Server] %s is down."), *GetName());
	}
	else if (NewHealth > 0.f && OldHealth <= 0.f)
	{
		if (ALEPlayerState* PS = GetPlayerState<ALEPlayerState>())
		{
			PS->SetLifeState(ELELifeState::Alive);
		}
	}
}

void ALECharacter::ReportMovementNoise(float Range, FName Tag)
{
	// Heard by zombies (AI perception hearing). Server only: the server's simulation of every player makes the noise.
	UAISense_Hearing::ReportNoiseEvent(this, GetActorLocation(), 1.f, this, Range, Tag);
}

void ALECharacter::UpdateNoise(float DeltaSeconds)
{
	if (!HasAuthority())
	{
		return;
	}
	const ULECharacterMovementComponent* Move = GetLEMovement();
	if (!Move || !Move->IsMovingOnGround())
	{
		return;
	}
	const float Speed = GetVelocity().Size2D();
	FootstepNoiseCooldown -= DeltaSeconds;
	if (FootstepNoiseCooldown > 0.f || Speed < 250.f || bIsCrouched)
	{
		return; // walking and crouching are quiet
	}
	const bool bSprint = Move->IsSprinting();
	ReportMovementNoise(bSprint ? 1400.f : 600.f, TEXT("Footstep"));
	FootstepNoiseCooldown = bSprint ? 0.35f : 0.5f;
}

UIKRetargeter* ALECharacter::GetBodyRetargeter() const
{
	return bUsingPlayerBody ? PlayerBodyRetargeter.Get() : ULERetargetAnimInstance::GetDefaultRetargeter().LoadSynchronous();
}
