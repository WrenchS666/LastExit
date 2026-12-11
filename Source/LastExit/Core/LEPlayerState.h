// LAST EXIT - per-player replicated state: team, life state, extraction, approximate position for teammates.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "AbilitySystemInterface.h"
#include "Core/LETypes.h"
#include "LEPlayerState.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLEOnTeamChanged, uint8, NewTeamId);

class ULEAbilitySystemComponent;
class ULEAttributeSet;

/**
 * Also owns the player's ability system component and attribute set, so granted abilities and attributes
 * persist across respawns (the character is only the avatar).
 */
UCLASS()
class LASTEXIT_API ALEPlayerState : public APlayerState, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ALEPlayerState();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	UFUNCTION(BlueprintPure, Category = "LastExit|Abilities")
	ULEAttributeSet* GetAttributeSet() const { return AttributeSet; }

	static constexpr uint8 NoTeam = 255;

	UFUNCTION(BlueprintPure, Category = "LastExit|Team")
	uint8 GetTeamId() const { return TeamId; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Team")
	bool HasTeam() const { return TeamId != NoTeam; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Team")
	bool IsTeammateOf(const APlayerState* Other) const;

	UFUNCTION(BlueprintPure, Category = "LastExit|Team")
	ELELifeState GetLifeState() const { return LifeState; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Team")
	bool HasExtracted() const { return bExtracted; }

	/** Server-updated position (~2 Hz). Lets teammates track each other beyond pawn relevancy range. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Team")
	FVector GetApproxLocation() const { return ApproxLocation; }

	// ---- Server only ----
	void SetTeamId(uint8 NewTeamId);
	void SetLifeState(ELELifeState NewState);
	void SetExtracted(bool bNewExtracted);
	void UpdateApproxLocation();

	UPROPERTY(BlueprintAssignable, Category = "LastExit|Team")
	FLEOnTeamChanged OnTeamChanged;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void CopyProperties(APlayerState* PlayerState) override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LastExit|Abilities")
	TObjectPtr<ULEAbilitySystemComponent> AbilitySystem;

	UPROPERTY(Transient)
	TObjectPtr<ULEAttributeSet> AttributeSet;

	UFUNCTION()
	void OnRep_TeamId();

	UPROPERTY(ReplicatedUsing = OnRep_TeamId)
	uint8 TeamId = NoTeam;

	UPROPERTY(Replicated)
	ELELifeState LifeState = ELELifeState::Alive;

	UPROPERTY(Replicated)
	bool bExtracted = false;

	UPROPERTY(Replicated)
	FVector_NetQuantize ApproxLocation = FVector::ZeroVector;
};
