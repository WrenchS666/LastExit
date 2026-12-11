#include "Abilities/Core/LEAbilitySystemComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"
#include "Core/LETypes.h"

static TAutoConsoleVariable<int32> CVarAbilityDebug(
	TEXT("le.AbilityDebug"), 0,
	TEXT("1 = log every ability activation / failure / end with the machine it ran on (Server/Client)."),
	ECVF_Default);

namespace
{
	FString LEAbilityContext(const UAbilitySystemComponent& ASC)
	{
		const AActor* Avatar = ASC.GetAvatarActor_Direct();
		const TCHAR* Role = !Avatar ? TEXT("?") : Avatar->HasAuthority() ? TEXT("Server") : TEXT("Client");
		return FString::Printf(TEXT("[%s] %s"), Role, *GetNameSafe(Avatar));
	}
}

void ULEAbilitySystemComponent::NotifyAbilityActivated(const FGameplayAbilitySpecHandle Handle, UGameplayAbility* Ability)
{
	Super::NotifyAbilityActivated(Handle, Ability);
	if (CVarAbilityDebug.GetValueOnGameThread() > 0)
	{
		UE_LOG(LogLastExitGame, Display, TEXT("%s ability ACTIVATED: %s"), *LEAbilityContext(*this), *GetNameSafe(Ability ? Ability->GetClass() : nullptr));
	}
}

void ULEAbilitySystemComponent::NotifyAbilityFailed(const FGameplayAbilitySpecHandle Handle, UGameplayAbility* Ability, const FGameplayTagContainer& FailureReason)
{
	Super::NotifyAbilityFailed(Handle, Ability, FailureReason);
	if (CVarAbilityDebug.GetValueOnGameThread() > 0)
	{
		UE_LOG(LogLastExitGame, Display, TEXT("%s ability FAILED: %s (%s)"), *LEAbilityContext(*this), *GetNameSafe(Ability ? Ability->GetClass() : nullptr), *FailureReason.ToStringSimple());
	}
}

void ULEAbilitySystemComponent::NotifyAbilityEnded(FGameplayAbilitySpecHandle Handle, UGameplayAbility* Ability, bool bWasCancelled)
{
	Super::NotifyAbilityEnded(Handle, Ability, bWasCancelled);
	if (CVarAbilityDebug.GetValueOnGameThread() > 0)
	{
		UE_LOG(LogLastExitGame, Display, TEXT("%s ability %s: %s"), *LEAbilityContext(*this), bWasCancelled ? TEXT("CANCELLED") : TEXT("ended"), *GetNameSafe(Ability ? Ability->GetClass() : nullptr));
	}
}

ULEAbilitySystemComponent::ULEAbilitySystemComponent()
{
	SetIsReplicatedByDefault(true);
	SetReplicationMode(EGameplayEffectReplicationMode::Mixed);
}

void ULEAbilitySystemComponent::InitAbilityActorInfo(AActor* InOwnerActor, AActor* InAvatarActor)
{
	Super::InitAbilityActorInfo(InOwnerActor, InAvatarActor);

	if (const ACharacter* Character = Cast<ACharacter>(InAvatarActor); Character && AbilityActorInfo.IsValid())
	{
		AbilityActorInfo->SkeletalMeshComponent = Character->GetMesh();
		AbilityActorInfo->AnimInstance = Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	}
}
