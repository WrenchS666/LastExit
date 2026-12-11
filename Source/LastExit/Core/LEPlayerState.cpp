#include "Core/LEPlayerState.h"

#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Abilities/Core/LEAbilitySystemComponent.h"
#include "Abilities/Core/LEAttributeSet.h"

ALEPlayerState::ALEPlayerState()
{
	// The ASC lives here, so ability/montage/tag replication runs at the player state's rate: keep it high.
	SetNetUpdateFrequency(100.f);

	AbilitySystem = CreateDefaultSubobject<ULEAbilitySystemComponent>(TEXT("AbilitySystem"));
	AttributeSet = CreateDefaultSubobject<ULEAttributeSet>(TEXT("AttributeSet"));
}

UAbilitySystemComponent* ALEPlayerState::GetAbilitySystemComponent() const
{
	return AbilitySystem;
}

void ALEPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALEPlayerState, TeamId);
	DOREPLIFETIME(ALEPlayerState, LifeState);
	DOREPLIFETIME(ALEPlayerState, bExtracted);
	DOREPLIFETIME(ALEPlayerState, ApproxLocation);
}

bool ALEPlayerState::IsTeammateOf(const APlayerState* Other) const
{
	const ALEPlayerState* OtherLE = Cast<ALEPlayerState>(Other);
	return OtherLE && OtherLE != this && HasTeam() && OtherLE->TeamId == TeamId;
}

void ALEPlayerState::SetTeamId(uint8 NewTeamId)
{
	if (HasAuthority() && TeamId != NewTeamId)
	{
		TeamId = NewTeamId;
		OnRep_TeamId(); // listen-server host does not receive OnRep
	}
}

void ALEPlayerState::SetLifeState(ELELifeState NewState)
{
	if (HasAuthority())
	{
		LifeState = NewState;
	}
}

void ALEPlayerState::SetExtracted(bool bNewExtracted)
{
	if (HasAuthority())
	{
		bExtracted = bNewExtracted;
	}
}

void ALEPlayerState::UpdateApproxLocation()
{
	if (HasAuthority())
	{
		if (const APawn* Pawn = GetPawn())
		{
			ApproxLocation = Pawn->GetActorLocation();
		}
	}
}

void ALEPlayerState::OnRep_TeamId()
{
	OnTeamChanged.Broadcast(TeamId);
}

void ALEPlayerState::CopyProperties(APlayerState* PlayerState)
{
	Super::CopyProperties(PlayerState);
	if (ALEPlayerState* Target = Cast<ALEPlayerState>(PlayerState))
	{
		Target->TeamId = TeamId;
	}
}
