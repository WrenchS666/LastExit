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

ALECharacter::ALECharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<ULECharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = false; // Character logic is event driven; components tick where needed.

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

	Bodycam = CreateDefaultSubobject<ULEBodycamComponent>(TEXT("Bodycam"));
	Parkour = CreateDefaultSubobject<ULEParkourComponent>(TEXT("Parkour"));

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

void ALECharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	ApplyDefaultVisuals();
	Bodycam->Initialise(Camera, FirstPersonArms);

	if (ULECharacterMovementComponent* Move = GetLEMovement())
	{
		Move->OnTraversalStarted.AddDynamic(this, &ALECharacter::HandleTraversalStarted);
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
	// Jump in front of a valid obstacle vaults/mantles instead (also works mid-air to catch ledges).
	if (Parkour && Parkour->bTraverseOnJump && Parkour->TryTraversal())
	{
		return;
	}
	if (const ULECharacterMovementComponent* Move = GetLEMovement(); Move && Move->IsSliding())
	{
		UnCrouch();
	}
	Jump();
}

void ALECharacter::HandleJumpReleased()
{
	StopJumping();
}

void ALECharacter::HandleSprintPressed()
{
	if (ULECharacterMovementComponent* Move = GetLEMovement())
	{
		if (bIsCrouched && !Move->IsSliding())
		{
			UnCrouch();
		}
		Move->SetSprintInput(true);
	}
}

void ALECharacter::HandleSprintReleased()
{
	if (ULECharacterMovementComponent* Move = GetLEMovement())
	{
		Move->SetSprintInput(false);
	}
}

void ALECharacter::HandleCrouchPressed()
{
	// Crouch while fast = slide (decided inside the movement component, so it is predicted).
	Crouch();
}

void ALECharacter::HandleCrouchReleased()
{
	UnCrouch();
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
	if (Bodycam && IsLocallyControlled())
	{
		if (const ULECharacterMovementComponent* Move = GetLEMovement())
		{
			Bodycam->AddLandingImpact(Move->GetLastLandingImpactSpeed());
		}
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
		Bodycam->AddTraversalJolt(Type == ELETraversalType::Vault ? 2.5f : 4.f);
	}
}
