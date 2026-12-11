// LAST EXIT - traversal abilities: low vault, vault, high vault, mantle, climb.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/Core/LEGameplayAbility.h"
#include "Core/LETypes.h"
#include "LETraversalAbilities.generated.h"

class UAnimMontage;
struct FLETraversalTargetData;

/**
 * Base traversal ability. Triggered by an Event.Traversal.* gameplay event that the owning client sends with a
 * FLETraversalTargetData payload (ULEParkourComponent::TryTraversal). Flow:
 *   client: predicts activation -> motion-warp targets from the scan -> CMC Flying + ignore obstacle -> montage with root motion
 *   server: receives the same event data, RE-SCANS from its own state and cancels (client rolls back) when it disagrees,
 *           otherwise runs the same warped montage. Simulated proxies get the montage from GAS and the warp targets
 *           from the replicated motion-warping component.
 * If no montage is available the ability falls back to the procedural root-motion-source path (legacy, tested).
 */
UCLASS(Abstract)
class LASTEXIT_API ULEGA_Traversal : public ULEGameplayAbility
{
	GENERATED_BODY()

public:
	ULEGA_Traversal();

	/** Which scan result this ability handles. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Traversal")
	ELETraversalType TraversalType = ELETraversalType::None;

	/** Leave the character falling (true for vaults) or walking (mantle/climb) when the montage ends. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Traversal")
	bool bEndInFalling = false;

	/** Seconds after the traversal part of the montage (see LETraversalWarping::ComputeExitTime) before control returns. */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Traversal")
	float PostTraversalTime = 0.2f;

	/** Extra seconds after the montage length before the ability force-ends (safety net). */
	UPROPERTY(EditDefaultsOnly, Category = "LastExit|Traversal")
	float SafetyTimeoutPadding = 1.f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	/** Gameplay event tag for a traversal type. */
	static FGameplayTag GetEventTag(ELETraversalType Type);

	/** Motion-warping target names used by the Game Animation Sample montages. */
	static const FName FrontLedgeName;
	static const FName BackLedgeName;
	static const FName BackFloorName;

protected:
	virtual bool ShouldAbilityRespondToEvent(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayEventData* Payload) const override;

	void InitTraversal(ELETraversalType Type, const FGameplayTag& AbilityTag, const FGameplayTag& StateTag, bool bFall);
	static const FLETraversalTargetData* GetTargetData(const FGameplayEventData* Payload);

	bool StartMontageTraversal(UAnimMontage* Montage, const FLETraversalData& Data, float StartTime, float ClientTimeStamp = -1.f);
	void StartTraversalOrFallback(UAnimMontage* Montage, const FLETraversalData& Data, float StartTime, float ClientTimeStamp);
	bool StartLegacyTraversal(const FLETraversalData& Data);
	void ApplyWarpTargets(UAnimMontage* Montage, const FLETraversalData& Data);
	void ClearWarpTargets();

	UFUNCTION()
	void OnMontageFinished();

	UFUNCTION()
	void OnMontageAborted();

	/** The movement component finished the traversal (montage reached its exit time, or the legacy path ended). */
	UFUNCTION()
	void OnMovementTraversalFinished();

	UFUNCTION()
	void OnSafetyTimeout();


	bool bUsingMontage = false;
	bool bUsingLegacy = false;
};

/** 45-95 cm thin obstacles (fences, barriers, low walls): hurdle animation, keeps momentum. */
UCLASS()
class LASTEXIT_API ULEGA_LowVault : public ULEGA_Traversal
{
	GENERATED_BODY()
public:
	ULEGA_LowVault();
};

/** 95-125 cm thin obstacles: hands-on vault. */
UCLASS()
class LASTEXIT_API ULEGA_Vault : public ULEGA_Traversal
{
	GENERATED_BODY()
public:
	ULEGA_Vault();
};

/** 125-160 cm thin obstacles: vault animation warped onto the higher ledge (no dedicated animation exists). */
UCLASS()
class LASTEXIT_API ULEGA_HighVault : public ULEGA_Traversal
{
	GENERATED_BODY()
public:
	ULEGA_HighVault();
};

/** Up to 210 cm with room on top: mantle (1 m mantle animation below 150 cm, 2.5 m climb-up animation above). */
UCLASS()
class LASTEXIT_API ULEGA_Mantle : public ULEGA_Traversal
{
	GENERATED_BODY()
public:
	ULEGA_Mantle();
};

/** 210-320 cm structures tagged Climbable: climb-up animation. */
UCLASS()
class LASTEXIT_API ULEGA_Climb : public ULEGA_Traversal
{
	GENERATED_BODY()
public:
	ULEGA_Climb();
};
