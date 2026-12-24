#include "Player/LEVitalsComponent.h"

#include "Core/LETypes.h"
#include "GameFramework/Character.h"
#include "Movement/LECharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "Net/UnrealNetwork.h"

static TAutoConsoleVariable<int32> CVarNoDamage(
	TEXT("le.Cheat.NoDamage"), 0,
	TEXT("1: players take no damage (load tests: zombies keep attacking instead of switching to search)."),
	ECVF_Cheat);

ULEVitalsComponent::ULEVitalsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.1f; // stamina bookkeeping, not per frame
	SetIsReplicatedByDefault(true);
}

void ULEVitalsComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		SetHealth(MaxHealth);
		SetStamina(MaxStamina);
	}
}

void ULEVitalsComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULEVitalsComponent, Health);
	DOREPLIFETIME(ULEVitalsComponent, Stamina);
}

void ULEVitalsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	const ULECharacterMovementComponent* Move = Character ? Cast<ULECharacterMovementComponent>(Character->GetCharacterMovement()) : nullptr;
	// The server's own movement simulation decides whether this character is sprinting.
	if (!bInfiniteStamina && Move && Move->IsSprinting() && Character->GetVelocity().Size2D() > 50.f)
	{
		SetStamina(Stamina - SprintStaminaPerSecond * DeltaTime);
	}
	else if (Stamina < MaxStamina)
	{
		SetStamina(Stamina + StaminaRegenPerSecond * DeltaTime);
	}
}

void ULEVitalsComponent::ApplyDamage(float Amount)
{
	if (GetOwner() && GetOwner()->HasAuthority() && Amount > 0.f && CVarNoDamage.GetValueOnGameThread() == 0
		&& GetWorld()->GetTimeSeconds() >= ProtectedUntil)
	{
		SetHealth(Health - Amount);
	}
}

void ULEVitalsComponent::Revive(float NewHealth, float ProtectTime)
{
	if (GetOwner() && GetOwner()->HasAuthority() && Health <= 0.f)
	{
		ProtectedUntil = GetWorld()->GetTimeSeconds() + ProtectTime;
		SetHealth(FMath::Max(1.f, NewHealth));
	}
}

float ULEVitalsComponent::ApplyFallDamage(float ImpactSpeed)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || ImpactSpeed < DangerousLandingSpeed)
	{
		return 0.f;
	}
	const float Damage = FallDamageBase + (ImpactSpeed - DangerousLandingSpeed) * FallDamagePerSpeed;
	ApplyDamage(Damage);
	UE_LOG(LogLastExitGame, Log, TEXT("%s: dangerous landing at %.0f cm/s -> %.0f fall damage."), *GetNameSafe(GetOwner()), ImpactSpeed, Damage);
	return Damage;
}

void ULEVitalsComponent::SetHealth(float NewValue)
{
	const float Old = Health;
	Health = FMath::Clamp(NewValue, 0.f, MaxHealth);
	if (!FMath::IsNearlyEqual(Old, Health))
	{
		OnHealthChanged.Broadcast(Health, Old);
	}
}

void ULEVitalsComponent::SetStamina(float NewValue)
{
	const float Old = Stamina;
	Stamina = FMath::Clamp(NewValue, 0.f, MaxStamina);
	if (!FMath::IsNearlyEqual(Old, Stamina))
	{
		OnStaminaChanged.Broadcast(Stamina, Old);
	}
}

void ULEVitalsComponent::OnRep_Health(float OldValue)
{
	OnHealthChanged.Broadcast(Health, OldValue);
}

void ULEVitalsComponent::OnRep_Stamina(float OldValue)
{
	OnStaminaChanged.Broadcast(Stamina, OldValue);
}
