#include "Player/LECharacter.h"

#include "Animation/AnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "GameFramework/PlayerController.h"
#include "Movement/LECharacterMovementComponent.h"
#include "Movement/LEParkourComponent.h"
#include "Player/LEBodycamComponent.h"
#include "Core/LEPlayerState.h"
#include "MotionWarpingComponent.h"
#include "AbilitySystemComponent.h"
#include "Abilities/Core/LEAbilitySystemComponent.h"
#include "Abilities/Core/LEGameplayAbility.h"
#include "Abilities/Core/LEGameplayEffects.h"
#include "Abilities/Core/LEGameplayTags.h"
#include "Abilities/Movement/LELandingAbilities.h"
#include "Abilities/Movement/LEMovementAbilities.h"
#include "Abilities/Traversal/LETraversalAbilities.h"
#include "Animation/LETraversalAnimSet.h"
#include "EngineUtils.h"
#include "Animation/AnimMontage.h"
#include "HAL/IConsoleManager.h"
#include "TimerManager.h"
#include "Abilities/Core/LEAttributeSet.h"
#include "Abilities/Core/LETraversalTargetData.h"

// ------------------------------------------------------------------------------------------------
// Test driver: repeatable input for multiplayer tests (all PIE instances live in one process).
// ------------------------------------------------------------------------------------------------
static TAutoConsoleVariable<int32> CVarTestAutoRun(
	TEXT("le.Test.AutoRun"), 0,
	TEXT("Test driver: 1 = every locally controlled LAST EXIT character runs forward, 2 = runs and holds sprint."),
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
		if (IsValid(Character) && Character->GetWorld() && Character->GetWorld()->IsGameWorld() && Character->IsLocallyControlled() && LETestTargets(*Character))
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
		LEForEachLocalCharacter([&](ALECharacter& Character) { Character.DebugPressInput(Action, Hold); });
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
			UAbilitySystemComponent* ASC = Character.GetAbilitySystemComponent();
			if (!ASC)
			{
				return;
			}
			const FVector Forward = Character.GetActorForwardVector().GetSafeNormal2D();
			const float FeetZ = Character.GetActorLocation().Z - Character.GetSimpleCollisionHalfHeight();
			FLETraversalTargetData* Fake = new FLETraversalTargetData();
			Fake->Traversal.Type = ELETraversalType::Mantle;
			Fake->Traversal.ObstacleHeight = 150.f;
			Fake->Traversal.FrontLedgeLocation = Character.GetActorLocation() + Forward * 60.f + FVector(0.f, 0.f, FeetZ + 150.f - Character.GetActorLocation().Z);
			Fake->Traversal.FrontLedgeNormal = -Forward;
			Fake->Traversal.RiseLocation = Fake->Traversal.FrontLedgeLocation + FVector(0.f, 0.f, 100.f);
			Fake->Traversal.CrossLocation = Fake->Traversal.RiseLocation;
			Fake->Traversal.EndLocation = Fake->Traversal.FrontLedgeLocation + Forward * 60.f + FVector(0.f, 0.f, 94.f);
			Fake->Speed = ELETraversalSpeed::Stand;

			FGameplayEventData Payload;
			Payload.EventTag = ULEGA_Traversal::GetEventTag(ELETraversalType::Mantle);
			Payload.Instigator = &Character;
			Payload.Target = &Character;
			Payload.TargetData.Add(Fake);
			const int32 Activated = ASC->HandleGameplayEvent(Payload.EventTag, &Payload);
			UE_LOG(LogLastExitGame, Display, TEXT("[%s] le.Test.FakeTraversal sent by %s (activated locally: %d)"),
				Character.HasAuthority() ? TEXT("Server") : TEXT("Client"), *Character.GetName(), Activated);
		});
	}),
	ECVF_Cheat);

static FAutoConsoleCommand CmdTestReport(
	TEXT("le.Test.Report"),
	TEXT("Test driver: logs position, speed, movement state, active tags, stamina and correction count of every LAST EXIT character."),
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
			const UAbilitySystemComponent* ASC = Character->GetAbilitySystemComponent();
			FGameplayTagContainer Owned;
			if (ASC)
			{
				ASC->GetOwnedGameplayTags(Owned);
			}
			const TCHAR* Role = Character->HasAuthority() ? TEXT("Server") : TEXT("Client");
			const TCHAR* Control = Character->IsLocallyControlled() ? TEXT("local") : (Character->GetLocalRole() == ROLE_SimulatedProxy ? TEXT("proxy") : TEXT("remote"));
			UE_LOG(LogLastExitGame, Display, TEXT("[%s] REPORT %s (%s) pos %s speed %.0f mode %s anim %s tags {%s} stamina %.0f hp %.0f corrections %d"),
				Role, *Character->GetName(), Control, *Character->GetActorLocation().ToCompactString(), Character->GetVelocity().Size2D(),
				Move ? *Move->GetMovementName() : TEXT("-"),
				Character->GetMesh() && Character->GetMesh()->GetAnimInstance() && Character->GetMesh()->GetAnimInstance()->GetCurrentActiveMontage()
					? *Character->GetMesh()->GetAnimInstance()->GetCurrentActiveMontage()->GetName() : TEXT("-"),
				*Owned.ToStringSimple(),
				ASC ? ASC->GetNumericAttribute(ULEAttributeSet::GetStaminaAttribute()) : -1.f,
				ASC ? ASC->GetNumericAttribute(ULEAttributeSet::GetHealthAttribute()) : -1.f,
				Move ? Move->GetClientCorrectionCount() : -1);
		}
	}),
	ECVF_Cheat);

ALECharacter::ALECharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<ULECharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	// Ticks only to keep the run cycle's play rate matched to sprint speed (one float per frame, no traces).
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

	// Full body: seen by everyone else; the owner only sees its shadow.
	GetMesh()->SetOwnerNoSee(true);
	GetMesh()->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::WorldSpaceRepresentation;
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -92.f), FRotator(0.f, -90.f, 0.f));
	// The owner never sees its body, but montage root motion and the bodycam's head tracking need its pose every frame.
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	Bodycam = CreateDefaultSubobject<ULEBodycamComponent>(TEXT("Bodycam"));
	Parkour = CreateDefaultSubobject<ULEParkourComponent>(TEXT("Parkour"));

	MotionWarping = CreateDefaultSubobject<UMotionWarpingComponent>(TEXT("MotionWarping"));
	MotionWarping->SetIsReplicated(true);

	// Order matters: GA_Slide before GA_Crouch (same input).
	DefaultAbilities = {
		ULEGA_LowVault::StaticClass(), ULEGA_Vault::StaticClass(), ULEGA_HighVault::StaticClass(),
		ULEGA_Mantle::StaticClass(), ULEGA_Climb::StaticClass(),
		ULEGA_Slide::StaticClass(), ULEGA_Crouch::StaticClass(), ULEGA_Sprint::StaticClass(), ULEGA_Jump::StaticClass(),
		ULEGA_Landing::StaticClass(), ULEGA_FallRecovery::StaticClass()
	};
	DefaultEffects = { ULEGE_StaminaRegen::StaticClass() };

	// Template content shipped with the UE 5.8 First Person template (see Docs/TechnicalArchitecture.md).
	// First-person arms are left empty until the pistol phase supplies arms + weapon (set DefaultArmsMesh in a BP child).
	DefaultBodyMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple")));
	DefaultBodyAnimClass = TSoftClassPtr<UAnimInstance>(FSoftObjectPath(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C")));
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

UAbilitySystemComponent* ALECharacter::GetAbilitySystemComponent() const
{
	const ALEPlayerState* PS = GetPlayerState<ALEPlayerState>();
	return PS ? PS->GetAbilitySystemComponent() : nullptr;
}

ULEAbilitySystemComponent* ALECharacter::GetLEAbilitySystem() const
{
	return Cast<ULEAbilitySystemComponent>(GetAbilitySystemComponent());
}

// ------------------------------------------------------------------------------------------------
// Ability system (ASC on the player state, this character as avatar)
// ------------------------------------------------------------------------------------------------

void ALECharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	InitAbilitySystem(); // server (and listen-server host)
}

void ALECharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	InitAbilitySystem(); // every client, for every character (owner and simulated proxies)
}

void ALECharacter::UnPossessed()
{
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponent(); ASC && ASC->GetAvatarActor() == this)
	{
		ASC->CancelAbilities();
	}
	Super::UnPossessed();
}

void ALECharacter::InitAbilitySystem()
{
	ALEPlayerState* PS = GetPlayerState<ALEPlayerState>();
	ULEAbilitySystemComponent* ASC = PS ? Cast<ULEAbilitySystemComponent>(PS->GetAbilitySystemComponent()) : nullptr;
	if (!ASC)
	{
		return;
	}
	ASC->InitAbilityActorInfo(PS, this);

	if (HasAuthority() && !ASC->bDefaultAbilitiesGranted)
	{
		ASC->bDefaultAbilitiesGranted = true;
		for (const TSubclassOf<ULEGameplayAbility>& AbilityClass : DefaultAbilities)
		{
			if (!AbilityClass)
			{
				continue;
			}
			const ULEGameplayAbility* CDO = AbilityClass->GetDefaultObject<ULEGameplayAbility>();
			const int32 InputID = CDO->InputID == ELEAbilityInputID::None ? INDEX_NONE : static_cast<int32>(CDO->InputID);
			ASC->GiveAbility(FGameplayAbilitySpec(AbilityClass, 1, InputID, this));
		}
		for (const TSubclassOf<UGameplayEffect>& EffectClass : DefaultEffects)
		{
			if (EffectClass)
			{
				const FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
				const FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(EffectClass, 1.f, Context);
				if (Spec.IsValid())
				{
					ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
				}
			}
		}
	}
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
	}
}

void ALECharacter::BeginPlay()
{
	Super::BeginPlay();
	// Load every movement montage once, up front, so no ability ever hitches on a synchronous load.
	ULETraversalAnimSet::Get()->PreloadAll(PreloadedAnimations);
}

void ALECharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateLocomotionPlayRate(DeltaSeconds);
	UpdateTestDriver();
}

void ALECharacter::UpdateTestDriver()
{
#if !UE_BUILD_SHIPPING
	if (!IsLocallyControlled())
	{
		return;
	}
	const int32 Mode = LETestTargets(*this) ? CVarTestAutoRun.GetValueOnGameThread() : 0;
	if (Mode > 0)
	{
		AddMovementInput(GetActorForwardVector(), 1.f);
	}
	const bool bWantSprint = Mode >= 2;
	if (bWantSprint != bTestAutoSprinting)
	{
		bTestAutoSprinting = bWantSprint;
		bWantSprint ? HandleSprintPressed() : HandleSprintReleased();
	}
	else if (bWantSprint && !bSprintInputHeld)
	{
		HandleSprintPressed();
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
}

void ALECharacter::UpdateLocomotionPlayRate(float DeltaSeconds)
{
	// The template locomotion blend space tops out at a run; speed its cycle up while sprinting so feet do not slide.
	USkeletalMeshComponent* Body = GetMesh();
	const UAnimInstance* Anim = Body ? Body->GetAnimInstance() : nullptr;
	const ULECharacterMovementComponent* Move = GetLEMovement();
	float Target = 1.f;
	if (Anim && Move && Move->IsMovingOnGround() && !Move->IsSliding() && !Anim->IsAnyMontagePlaying() && LocomotionRunAnimSpeed > 1.f)
	{
		Target = FMath::Clamp(GetVelocity().Size2D() / LocomotionRunAnimSpeed, 1.f, MaxSprintAnimRate);
	}
	CurrentAnimRate = FMath::FInterpTo(CurrentAnimRate, Target, DeltaSeconds, 6.f);
	if (Body && !FMath::IsNearlyEqual(Body->GlobalAnimRateScale, CurrentAnimRate, 0.001f))
	{
		Body->GlobalAnimRateScale = CurrentAnimRate;
	}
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
	if (!GetMesh()->GetSkeletalMeshAsset() && !DefaultBodyMesh.IsNull())
	{
		if (USkeletalMesh* BodyAsset = DefaultBodyMesh.LoadSynchronous())
		{
			GetMesh()->SetSkeletalMeshAsset(BodyAsset);
		}
	}
	if (!DefaultBodyAnimClass.IsNull())
	{
		if (UClass* AnimClass = DefaultBodyAnimClass.LoadSynchronous())
		{
			GetMesh()->SetAnimInstanceClass(AnimClass);
		}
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

		MappingContext = Context;
	}
}

void ALECharacter::PawnClientRestart()
{
	Super::PawnClientRestart();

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
}

void ALECharacter::HandleMove(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	AddMovementInput(GetActorForwardVector(), Axis.Y);
	AddMovementInput(GetActorRightVector(), Axis.X);
}

void ALECharacter::HandleLook(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>() * MouseSensitivity;
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(Axis.Y);
}

void ALECharacter::HandleJumpPressed()
{
	// Contextual: in front of a valid obstacle Space triggers the matching traversal ability (also mid-air to catch ledges).
	if (Parkour && Parkour->bTraverseOnJump && Parkour->TryTraversal())
	{
		return;
	}
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponent())
	{
		ASC->AbilityLocalInputPressed(static_cast<int32>(ELEAbilityInputID::Jump));
		return;
	}
	Jump(); // no ability system yet (e.g. before the player state replicated)
}

void ALECharacter::HandleJumpReleased()
{
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponent())
	{
		ASC->AbilityLocalInputReleased(static_cast<int32>(ELEAbilityInputID::Jump));
	}
	StopJumping();
}

void ALECharacter::HandleSprintPressed()
{
	bSprintInputHeld = true;
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponent())
	{
		ASC->AbilityLocalInputPressed(static_cast<int32>(ELEAbilityInputID::Sprint));
	}
}

void ALECharacter::HandleSprintReleased()
{
	bSprintInputHeld = false;
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponent())
	{
		ASC->AbilityLocalInputReleased(static_cast<int32>(ELEAbilityInputID::Sprint));
	}
}

void ALECharacter::HandleCrouchPressed()
{
	// GA_Slide (granted first) activates when moving fast enough; otherwise GA_Crouch does.
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponent())
	{
		ASC->AbilityLocalInputPressed(static_cast<int32>(ELEAbilityInputID::Crouch));
	}
}

void ALECharacter::HandleCrouchReleased()
{
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponent())
	{
		ASC->AbilityLocalInputReleased(static_cast<int32>(ELEAbilityInputID::Crouch));
	}
}

bool ALECharacter::CanJumpInternal_Implementation() const
{
	const ULECharacterMovementComponent* Move = GetLEMovement();
	if (Move && Move->IsTraversing())
	{
		return false;
	}
	if (Move && Move->IsSliding())
	{
		return JumpIsAllowedInternal(); // slide-jump: crouched capsule is allowed to jump
	}
	return Super::CanJumpInternal_Implementation();
}

// ------------------------------------------------------------------------------------------------
// Camera feedback hooks
// ------------------------------------------------------------------------------------------------

void ALECharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	const ULECharacterMovementComponent* Move = GetLEMovement();
	if (!Move || bClientUpdating)
	{
		return; // ignore landings re-simulated during client move replays
	}
	const float Impact = Move->GetLastLandingImpactSpeed();

	if (IsLocallyControlled())
	{
		if (Bodycam)
		{
			Bodycam->AddLandingImpact(Impact);
		}
		// GA_Landing / GA_FallRecovery pick the event up by speed band (predicted; activated on the server via GAS).
		if (UAbilitySystemComponent* ASC = GetAbilitySystemComponent())
		{
			FGameplayEventData Payload;
			Payload.EventTag = LETags::Event_Movement_LandingImpact;
			Payload.Instigator = this;
			Payload.Target = this;
			Payload.EventMagnitude = Impact;
			ASC->HandleGameplayEvent(Payload.EventTag, &Payload);
		}
	}

	if (HasAuthority())
	{
		ApplyFallDamage(Impact);
	}
}

void ALECharacter::ApplyFallDamage(float ImpactSpeed)
{
	// Server-authoritative: uses the server's own landing simulation, never a client-reported speed.
	const ULEGA_FallRecovery* Rules = GetDefault<ULEGA_FallRecovery>();
	UAbilitySystemComponent* ASC = GetAbilitySystemComponent();
	if (!ASC || ImpactSpeed < Rules->DangerousLandingSpeed)
	{
		return;
	}
	const FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(ULEGE_FallDamage::StaticClass(), 1.f, ASC->MakeEffectContext());
	if (Spec.IsValid())
	{
		const float Damage = Rules->BaseDamage + (ImpactSpeed - Rules->DangerousLandingSpeed) * Rules->DamagePerSpeed;
		Spec.Data->SetSetByCallerMagnitude(LETags::SetByCaller_Damage, -Damage);
		ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
		UE_LOG(LogLastExitGame, Log, TEXT("%s: dangerous landing at %.0f cm/s -> %.0f fall damage."), *GetName(), ImpactSpeed, Damage);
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
	if (Bodycam && IsLocallyControlled())
	{
		const bool bVault = Type == ELETraversalType::Vault || Type == ELETraversalType::LowVault || Type == ELETraversalType::HighVault;
		Bodycam->AddTraversalJolt(bVault ? 2.f : (Type == ELETraversalType::Climb ? 4.5f : 3.5f));
	}
}
