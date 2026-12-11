#include "Abilities/Movement/LEMovementAbilities.h"

#include "AbilitySystemComponent.h"
#include "Abilities/Core/LEAttributeSet.h"
#include "Abilities/Core/LEGameplayEffects.h"
#include "Abilities/Core/LEGameplayTags.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitAttributeChangeThreshold.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Abilities/Tasks/AbilityTask_WaitInputRelease.h"
#include "Animation/LETraversalAnimSet.h"
#include "Engine/World.h"
#include "Movement/LECharacterMovementComponent.h"
#include "Player/LECharacter.h"
#include "TimerManager.h"

// ================================================================================================
// Sprint
// ================================================================================================

ULEGA_Sprint::ULEGA_Sprint()
{
	InputID = ELEAbilityInputID::Sprint;
	SetAssetTags(FGameplayTagContainer(LETags::Ability_Movement_Sprint));
	ActivationOwnedTags.AddTag(LETags::State_Movement_Sprinting);
	ActivationBlockedTags.AddTag(LETags::State_Movement_Sliding);
	ActivationBlockedTags.AddTag(LETags::State_Movement_Traversing);
	ActivationBlockedTags.AddTag(LETags::State_Movement_Recovering);
	CancelAbilitiesWithTag.AddTag(LETags::Ability_Movement_Crouch);
	CancelAbilitiesWithTag.AddTag(LETags::Ability_Weapon_Reload);
}

bool ULEGA_Sprint::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}
	const UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	return ASC && ASC->GetNumericAttribute(ULEAttributeSet::GetStaminaAttribute()) >= MinStaminaToStart;
}

void ULEGA_Sprint::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ALECharacter* Character = GetLECharacter();
	ULECharacterMovementComponent* Move = GetLEMovement();
	if (!Character || !Move)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (Character->bIsCrouched && !Move->IsSliding() && IsLocallyControlled())
	{
		Character->UnCrouch();
	}
	if (IsLocallyControlled())
	{
		Move->SetSprintInput(true); // replicated to the server inside saved moves (FLAG_Custom_0)
	}

	if (UAbilityTask_WaitInputRelease* Release = UAbilityTask_WaitInputRelease::WaitInputRelease(this, true))
	{
		Release->OnRelease.AddDynamic(this, &ULEGA_Sprint::OnInputReleased);
		Release->ReadyForActivation();
	}
	if (UAbilityTask_WaitAttributeChangeThreshold* Depleted = UAbilityTask_WaitAttributeChangeThreshold::WaitForAttributeChangeThreshold(
		this, ULEAttributeSet::GetStaminaAttribute(), EWaitAttributeChangeComparison::LessThanOrEqualTo, 0.5f, true))
	{
		Depleted->OnChange.AddDynamic(this, &ULEGA_Sprint::OnStaminaDepleted);
		Depleted->ReadyForActivation();
	}

	if (HasAuthority(&ActivationInfo) && GetWorld())
	{
		GetWorld()->GetTimerManager().SetTimer(CostTimer, FTimerDelegate::CreateUObject(this, &ULEGA_Sprint::ApplyStaminaCost), CostInterval, true);
	}
}

void ULEGA_Sprint::ApplyStaminaCost()
{
	const ULECharacterMovementComponent* Move = GetLEMovement();
	if (!IsActive() || !Move || !Move->IsSprinting())
	{
		return;
	}
	FGameplayEffectSpecHandle Spec = MakeOutgoingGameplayEffectSpec(ULEGE_StaminaCost::StaticClass(), 1.f);
	if (Spec.IsValid())
	{
		Spec.Data->SetSetByCallerMagnitude(LETags::SetByCaller_Stamina, -StaminaCostPerSecond * CostInterval);
		ApplyGameplayEffectSpecToOwner(GetCurrentAbilitySpecHandle(), GetCurrentActorInfo(), GetCurrentActivationInfo(), Spec);
	}
}

void ULEGA_Sprint::OnInputReleased(float TimeHeld)
{
	EndSelf();
}

void ULEGA_Sprint::OnStaminaDepleted(bool bMatchesComparison, float CurrentValue)
{
	if (bMatchesComparison)
	{
		EndSelf();
	}
}

void ULEGA_Sprint::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(CostTimer);
	}
	if (ULECharacterMovementComponent* Move = GetLEMovement(); Move && IsLocallyControlled())
	{
		Move->SetSprintInput(false);
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// ================================================================================================
// Jump
// ================================================================================================

ULEGA_Jump::ULEGA_Jump()
{
	InputID = ELEAbilityInputID::Jump;
	SetAssetTags(FGameplayTagContainer(LETags::Ability_Movement_Jump));
	ActivationOwnedTags.AddTag(LETags::State_Movement_Jumping);
	ActivationBlockedTags.AddTag(LETags::State_Movement_Traversing);
	ActivationBlockedTags.AddTag(LETags::State_Movement_Recovering);
	ActivationBlockedTags.AddTag(LETags::State_Movement_Landing);
	CancelAbilitiesWithTag.AddTag(LETags::Ability_Movement_Slide);
}

bool ULEGA_Jump::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}
	const ACharacter* Character = ActorInfo ? Cast<ACharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	if (!Character)
	{
		return false;
	}
	// The jump itself is validated by the server's movement simulation; only the predicting client checks CanJump.
	return !ActorInfo->IsLocallyControlled() || Character->CanJump();
}

void ULEGA_Jump::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	ALECharacter* Character = GetLECharacter();
	if (!Character)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (IsLocallyControlled())
	{
		Character->Jump(); // CMC jump flag -> predicted and replayed by the server
	}
	Character->LandedDelegate.AddUniqueDynamic(this, &ULEGA_Jump::OnLanded);

	if (UAbilityTask_WaitInputRelease* Release = UAbilityTask_WaitInputRelease::WaitInputRelease(this, true))
	{
		Release->OnRelease.AddDynamic(this, &ULEGA_Jump::OnInputReleased);
		Release->ReadyForActivation();
	}
	// If the character never left the ground (blocked jump), end shortly after.
	if (UAbilityTask_WaitDelay* Check = UAbilityTask_WaitDelay::WaitDelay(this, 0.3f))
	{
		Check->OnFinish.AddDynamic(this, &ULEGA_Jump::OnAirborneCheck);
		Check->ReadyForActivation();
	}
}

void ULEGA_Jump::OnInputReleased(float TimeHeld)
{
	if (ALECharacter* Character = GetLECharacter(); Character && IsLocallyControlled())
	{
		Character->StopJumping();
	}
}

void ULEGA_Jump::OnAirborneCheck()
{
	const ULECharacterMovementComponent* Move = GetLEMovement();
	if (!Move || !Move->IsFalling())
	{
		EndSelf();
	}
}

void ULEGA_Jump::OnLanded(const FHitResult& Hit)
{
	EndSelf();
}

void ULEGA_Jump::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (ALECharacter* Character = GetLECharacter())
	{
		Character->LandedDelegate.RemoveDynamic(this, &ULEGA_Jump::OnLanded);
		if (IsLocallyControlled())
		{
			Character->StopJumping();
		}
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// ================================================================================================
// Crouch
// ================================================================================================

ULEGA_Crouch::ULEGA_Crouch()
{
	InputID = ELEAbilityInputID::Crouch;
	SetAssetTags(FGameplayTagContainer(LETags::Ability_Movement_Crouch));
	ActivationOwnedTags.AddTag(LETags::State_Movement_Crouching);
	ActivationBlockedTags.AddTag(LETags::State_Movement_Sliding);
	ActivationBlockedTags.AddTag(LETags::State_Movement_Traversing);
	CancelAbilitiesWithTag.AddTag(LETags::Ability_Movement_Sprint);
}

void ULEGA_Crouch::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	if (ALECharacter* Character = GetLECharacter(); Character && IsLocallyControlled())
	{
		Character->Crouch(); // CMC crouch flag -> predicted
	}
	if (UAbilityTask_WaitInputRelease* Release = UAbilityTask_WaitInputRelease::WaitInputRelease(this, true))
	{
		Release->OnRelease.AddDynamic(this, &ULEGA_Crouch::OnInputReleased);
		Release->ReadyForActivation();
	}
}

void ULEGA_Crouch::OnInputReleased(float TimeHeld)
{
	EndSelf();
}

void ULEGA_Crouch::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	ALECharacter* Character = GetLECharacter();
	if (Character && IsLocallyControlled())
	{
		const ULECharacterMovementComponent* Move = Character->GetLEMovement();
		if (!Move || !Move->IsSliding())
		{
			Character->UnCrouch();
		}
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);

	// Released crouch while still holding sprint: sprint again (crouching cancelled it).
	if (Character && IsLocallyControlled() && !bWasCancelled && Character->IsSprintInputHeld())
	{
		if (UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr)
		{
			ASC->TryActivateAbilitiesByTag(FGameplayTagContainer(LETags::Ability_Movement_Sprint));
		}
	}
}

// ================================================================================================
// Slide
// ================================================================================================

ULEGA_Slide::ULEGA_Slide()
{
	InputID = ELEAbilityInputID::Crouch;
	SetAssetTags(FGameplayTagContainer(LETags::Ability_Movement_Slide));
	ActivationOwnedTags.AddTag(LETags::State_Movement_Sliding);
	ActivationBlockedTags.AddTag(LETags::State_Movement_Traversing);
	ActivationBlockedTags.AddTag(LETags::State_Movement_Recovering);
	ActivationBlockedTags.AddTag(LETags::State_Movement_Landing);
	CancelAbilitiesWithTag.AddTag(LETags::Ability_Movement_Sprint);
	CancelAbilitiesWithTag.AddTag(LETags::Ability_Movement_Crouch);
	CancelAbilitiesWithTag.AddTag(LETags::Ability_Weapon_Reload);
	BlockAbilitiesWithTag.AddTag(LETags::Ability_Movement_Sprint);
	BlockAbilitiesWithTag.AddTag(LETags::Ability_Movement_Crouch);
}

bool ULEGA_Slide::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}
	const ALECharacter* Character = ActorInfo ? Cast<ALECharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	const ULECharacterMovementComponent* Move = Character ? Character->GetLEMovement() : nullptr;
	return Move && Move->CanStartSlide(ActorInfo->IsLocallyControlled() ? 1.f : ServerSpeedTolerance);
}

void ULEGA_Slide::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	ULECharacterMovementComponent* Move = GetLEMovement();
	if (!Move)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	bSlideStarted = Move->IsSliding();
	Move->OnSlideStateChanged.AddUniqueDynamic(this, &ULEGA_Slide::OnSlideStateChanged);
	if (IsLocallyControlled())
	{
		Move->SetSlideInput(true); // replicated in saved moves (FLAG_Custom_1); PhysSlide runs on both machines
	}

	if (UAnimMontage* Enter = ULETraversalAnimSet::Resolve(ULETraversalAnimSet::Get()->SlideEnter))
	{
		if (UAbilityTask_PlayMontageAndWait* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this, TEXT("SlideEnter"), Enter, 1.f, NAME_None, true))
		{
			Task->OnCompleted.AddDynamic(this, &ULEGA_Slide::OnEnterMontageDone);
			Task->OnBlendOut.AddDynamic(this, &ULEGA_Slide::OnEnterMontageDone);
			Task->ReadyForActivation();
		}
	}

	if (UAbilityTask_WaitInputRelease* Release = UAbilityTask_WaitInputRelease::WaitInputRelease(this, true))
	{
		Release->OnRelease.AddDynamic(this, &ULEGA_Slide::OnInputReleased);
		Release->ReadyForActivation();
	}
	if (UAbilityTask_WaitDelay* Timeout = UAbilityTask_WaitDelay::WaitDelay(this, 0.35f))
	{
		Timeout->OnFinish.AddDynamic(this, &ULEGA_Slide::OnStartTimeout);
		Timeout->ReadyForActivation();
	}
}

void ULEGA_Slide::OnEnterMontageDone()
{
	PlayLoop();
}

void ULEGA_Slide::OnLoopMontageDone()
{
	PlayLoop();
}

void ULEGA_Slide::PlayLoop()
{
	const ULECharacterMovementComponent* Move = GetLEMovement();
	if (!IsActive() || !Move || !Move->IsSliding())
	{
		return;
	}
	if (UAnimMontage* Loop = ULETraversalAnimSet::Resolve(ULETraversalAnimSet::Get()->SlideLoop))
	{
		if (UAbilityTask_PlayMontageAndWait* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this, TEXT("SlideLoop"), Loop, 1.f, NAME_None, true))
		{
			Task->OnCompleted.AddDynamic(this, &ULEGA_Slide::OnLoopMontageDone);
			Task->ReadyForActivation();
		}
	}
}

void ULEGA_Slide::OnInputReleased(float TimeHeld)
{
	EndSelf();
}

void ULEGA_Slide::OnSlideStateChanged(bool bIsSliding)
{
	if (bIsSliding)
	{
		bSlideStarted = true;
	}
	else
	{
		EndSelf();
	}
}

void ULEGA_Slide::OnStartTimeout()
{
	const ULECharacterMovementComponent* Move = GetLEMovement();
	if (!bSlideStarted && (!Move || !Move->IsSliding()))
	{
		EndSelf(true);
	}
}

void ULEGA_Slide::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	ALECharacter* Character = GetLECharacter();
	ULECharacterMovementComponent* Move = GetLEMovement();
	if (Move)
	{
		Move->OnSlideStateChanged.RemoveDynamic(this, &ULEGA_Slide::OnSlideStateChanged);
	}

	// Exit animation: replaces the loop montage (so the montage task below does not stop it) and plays out on its own.
	UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	if (ASC && bSlideStarted && !bWasCancelled)
	{
		if (UAnimMontage* Exit = ULETraversalAnimSet::Resolve(ULETraversalAnimSet::Get()->SlideExit))
		{
			ASC->PlayMontage(this, ActivationInfo, Exit, 1.f);
		}
	}

	const bool bInputStillHeld = GetCurrentAbilitySpec() && GetCurrentAbilitySpec()->InputPressed;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);

	if (Character && Move && ASC && Character->IsLocallyControlled())
	{
		Move->SetSlideInput(false);
		const bool bTraversing = Move->IsTraversing();
		bool bStayedCrouched = false;
		if (bInputStillHeld && !bTraversing)
		{
			// Still holding crouch: stay low (crouch wins over a held sprint key).
			bStayedCrouched = ASC->TryActivateAbilitiesByTag(FGameplayTagContainer(LETags::Ability_Movement_Crouch));
		}
		if (!bStayedCrouched && !bTraversing)
		{
			Character->UnCrouch();
			if (Character->IsSprintInputHeld())
			{
				ASC->TryActivateAbilitiesByTag(FGameplayTagContainer(LETags::Ability_Movement_Sprint));
			}
		}
	}
	bSlideStarted = false;
}
