#include "Abilities/Core/LEGameplayAbility.h"

#include "Abilities/Core/LEGameplayTags.h"
#include "Movement/LECharacterMovementComponent.h"
#include "Movement/LEParkourComponent.h"
#include "Player/LECharacter.h"

ULEGameplayAbility::ULEGameplayAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
	ReplicationPolicy = EGameplayAbilityReplicationPolicy::ReplicateNo;
	NetSecurityPolicy = EGameplayAbilityNetSecurityPolicy::ClientOrServer;

	ActivationBlockedTags.AddTag(LETags::State_Dead);
	ActivationBlockedTags.AddTag(LETags::State_Downed);
}

ALECharacter* ULEGameplayAbility::GetLECharacter() const
{
	return Cast<ALECharacter>(GetAvatarActorFromActorInfo());
}

ULECharacterMovementComponent* ULEGameplayAbility::GetLEMovement() const
{
	const ALECharacter* Character = GetLECharacter();
	return Character ? Character->GetLEMovement() : nullptr;
}

ULEParkourComponent* ULEGameplayAbility::GetParkour() const
{
	const ALECharacter* Character = GetLECharacter();
	return Character ? Character->GetParkour() : nullptr;
}

void ULEGameplayAbility::EndSelf(bool bWasCancelled)
{
	if (IsActive())
	{
		EndAbility(GetCurrentAbilitySpecHandle(), GetCurrentActorInfo(), GetCurrentActivationInfo(), true, bWasCancelled);
	}
}
