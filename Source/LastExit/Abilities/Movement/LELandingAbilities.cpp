#include "Abilities/Movement/LELandingAbilities.h"

#include "AbilitySystemComponent.h"
#include "Abilities/Core/LEGameplayTags.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Animation/LETraversalAnimSet.h"
#include "Movement/LECharacterMovementComponent.h"
#include "Player/LECharacter.h"

ULEGA_LandingBase::ULEGA_LandingBase()
{
	FAbilityTriggerData Trigger;
	Trigger.TriggerTag = LETags::Event_Movement_LandingImpact;
	Trigger.TriggerSource = EGameplayAbilityTriggerSource::GameplayEvent;
	AbilityTriggers.Add(Trigger);

	ActivationBlockedTags.AddTag(LETags::State_Movement_Traversing);
	ActivationBlockedTags.AddTag(LETags::State_Movement_Sliding);
}

bool ULEGA_LandingBase::ShouldAbilityRespondToEvent(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayEventData* Payload) const
{
	return Payload && RespondsToImpact(Payload->EventMagnitude) && Super::ShouldAbilityRespondToEvent(ActorInfo, Payload);
}

void ULEGA_LandingBase::PlayReaction(UAnimMontage* Montage, float MinDuration)
{
	bMontageDone = Montage == nullptr;
	bMinDurationDone = MinDuration <= 0.f;

	if (Montage)
	{
		if (UAbilityTask_PlayMontageAndWait* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this, TEXT("LandingReaction"), Montage, 1.f, NAME_None, true))
		{
			Task->OnBlendOut.AddDynamic(this, &ULEGA_LandingBase::OnReactionMontageDone);
			Task->OnCompleted.AddDynamic(this, &ULEGA_LandingBase::OnReactionMontageDone);
			Task->OnInterrupted.AddDynamic(this, &ULEGA_LandingBase::OnReactionMontageDone);
			Task->OnCancelled.AddDynamic(this, &ULEGA_LandingBase::OnReactionMontageDone);
			Task->ReadyForActivation();
		}
		else
		{
			bMontageDone = true;
		}
	}
	if (!bMinDurationDone)
	{
		if (UAbilityTask_WaitDelay* Delay = UAbilityTask_WaitDelay::WaitDelay(this, MinDuration))
		{
			Delay->OnFinish.AddDynamic(this, &ULEGA_LandingBase::OnMinDurationElapsed);
			Delay->ReadyForActivation();
		}
		else
		{
			bMinDurationDone = true;
		}
	}
	if (bMontageDone && bMinDurationDone)
	{
		EndSelf();
	}
}

void ULEGA_LandingBase::OnReactionMontageDone()
{
	bMontageDone = true;
	if (bMinDurationDone)
	{
		EndSelf();
	}
}

void ULEGA_LandingBase::OnMinDurationElapsed()
{
	bMinDurationDone = true;
	if (bMontageDone)
	{
		EndSelf();
	}
}

// ================================================================================================

ULEGA_Landing::ULEGA_Landing()
{
	SetAssetTags(FGameplayTagContainer(LETags::Ability_Movement_Landing));
}

bool ULEGA_Landing::RespondsToImpact(float ImpactSpeed) const
{
	return ImpactSpeed >= LightLandingSpeed && ImpactSpeed < DangerousLandingSpeed;
}

void ULEGA_Landing::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo) || !TriggerEventData)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	const ALECharacter* Character = GetLECharacter();
	const ULECharacterMovementComponent* Move = GetLEMovement();
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	if (!Character || !Move || !ASC)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	const float Impact = TriggerEventData->EventMagnitude;
	const bool bHeavy = Impact >= HeavyLandingSpeed;
	const bool bMoving = Character->GetVelocity().Size2D() >= MovingSpeed;
	const ULETraversalAnimSet* Anims = ULETraversalAnimSet::Get();

	UAnimMontage* Montage = nullptr;
	float MinDuration = 0.f;
	if (bHeavy)
	{
		ASC->AddLooseGameplayTag(LETags::State_Movement_Landing);
		bAddedHeavyTag = true;
		Montage = ULETraversalAnimSet::Resolve(bMoving ? Anims->LandHeavyMoving : Anims->LandHeavyStanding);
		MinDuration = FMath::Max(0.25f, Move->GetLandingRecoveryRemaining());
	}
	else if (!bMoving || bPlayLightMontageWhenMoving)
	{
		Montage = ULETraversalAnimSet::Resolve(bMoving ? Anims->LandLightMoving : Anims->LandLightStanding);
	}
	PlayReaction(Montage, MinDuration);
}

void ULEGA_Landing::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (bAddedHeavyTag)
	{
		if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
		{
			ASC->RemoveLooseGameplayTag(LETags::State_Movement_Landing);
		}
		bAddedHeavyTag = false;
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// ================================================================================================

ULEGA_FallRecovery::ULEGA_FallRecovery()
{
	SetAssetTags(FGameplayTagContainer(LETags::Ability_Movement_FallRecovery));
	ActivationOwnedTags.AddTag(LETags::State_Movement_Recovering);
	ActivationOwnedTags.AddTag(LETags::State_Movement_Landing);
	CancelAbilitiesWithTag.AddTag(LETags::Ability_Movement_Sprint);
	CancelAbilitiesWithTag.AddTag(LETags::Ability_Movement_Slide);
	CancelAbilitiesWithTag.AddTag(LETags::Ability_Weapon_Reload);
	BlockAbilitiesWithTag.AddTag(LETags::Ability_Movement_Landing);
}

bool ULEGA_FallRecovery::RespondsToImpact(float ImpactSpeed) const
{
	return ImpactSpeed >= DangerousLandingSpeed;
}

void ULEGA_FallRecovery::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo) || !TriggerEventData)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	const ALECharacter* Character = GetLECharacter();
	const ULECharacterMovementComponent* Move = GetLEMovement();
	if (!Character || !Move)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// Fall damage is applied by the server from its own landing simulation (ALECharacter::Landed -> ApplyFallDamage),
	// never from the speed reported by the client.

	const bool bMoving = Character->GetVelocity().Size2D() >= MovingSpeed;
	const ULETraversalAnimSet* Anims = ULETraversalAnimSet::Get();
	UAnimMontage* Montage = ULETraversalAnimSet::Resolve(bMoving ? Anims->FallRecoveryRoll : Anims->FallRecoveryStumble);
	PlayReaction(Montage, FMath::Max(MinRecoveryTime, Move->GetLandingRecoveryRemaining()));
}
