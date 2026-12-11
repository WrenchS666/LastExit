#include "Abilities/Traversal/LETraversalAbilities.h"

#include "Abilities/Core/LEGameplayTags.h"
#include "Abilities/Core/LETraversalTargetData.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Animation/AnimMontage.h"
#include "Animation/LETraversalAnimSet.h"
#include "Animation/LETraversalWarping.h"
#include "MotionWarpingComponent.h"
#include "Movement/LECharacterMovementComponent.h"
#include "Movement/LEParkourComponent.h"
#include "Player/LECharacter.h"

const FName ULEGA_Traversal::FrontLedgeName(TEXT("FrontLedge"));
const FName ULEGA_Traversal::BackLedgeName(TEXT("BackLedge"));
const FName ULEGA_Traversal::BackFloorName(TEXT("BackFloor"));

ULEGA_Traversal::ULEGA_Traversal()
{
	ActivationOwnedTags.AddTag(LETags::State_Movement_Traversing);
	ActivationBlockedTags.AddTag(LETags::State_Movement_Traversing);
	ActivationBlockedTags.AddTag(LETags::State_Movement_Recovering);
	ActivationBlockedTags.AddTag(LETags::State_Movement_Landing);
	CancelAbilitiesWithTag.AddTag(LETags::Ability_Movement_Slide);
	CancelAbilitiesWithTag.AddTag(LETags::Ability_Movement_Jump);
	CancelAbilitiesWithTag.AddTag(LETags::Ability_Movement_Crouch);
	CancelAbilitiesWithTag.AddTag(LETags::Ability_Weapon_Reload);
	BlockAbilitiesWithTag.AddTag(LETags::Ability_Traversal);
	BlockAbilitiesWithTag.AddTag(LETags::Ability_Movement_Slide);
	BlockAbilitiesWithTag.AddTag(LETags::Ability_Movement_Jump);
	BlockAbilitiesWithTag.AddTag(LETags::Ability_Movement_Crouch);
	BlockAbilitiesWithTag.AddTag(LETags::Ability_Weapon_Reload);
}

void ULEGA_Traversal::InitTraversal(ELETraversalType Type, const FGameplayTag& AbilityTag, const FGameplayTag& StateTag, bool bFall)
{
	TraversalType = Type;
	bEndInFalling = bFall;

	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(LETags::Ability_Traversal);
	AssetTags.AddTag(AbilityTag);
	SetAssetTags(AssetTags);
	ActivationOwnedTags.AddTag(StateTag);

	FAbilityTriggerData Trigger;
	Trigger.TriggerTag = GetEventTag(Type);
	Trigger.TriggerSource = EGameplayAbilityTriggerSource::GameplayEvent;
	AbilityTriggers.Add(Trigger);
}

FGameplayTag ULEGA_Traversal::GetEventTag(ELETraversalType Type)
{
	switch (Type)
	{
	case ELETraversalType::LowVault:  return LETags::Event_Traversal_LowVault;
	case ELETraversalType::Vault:     return LETags::Event_Traversal_Vault;
	case ELETraversalType::HighVault: return LETags::Event_Traversal_HighVault;
	case ELETraversalType::Mantle:    return LETags::Event_Traversal_Mantle;
	case ELETraversalType::Climb:     return LETags::Event_Traversal_Climb;
	default:                          return FGameplayTag();
	}
}

const FLETraversalTargetData* ULEGA_Traversal::GetTargetData(const FGameplayEventData* Payload)
{
	if (!Payload || !Payload->TargetData.IsValid(0))
	{
		return nullptr;
	}
	const FGameplayAbilityTargetData* Raw = Payload->TargetData.Get(0);
	if (!Raw || Raw->GetScriptStruct() != FLETraversalTargetData::StaticStruct())
	{
		return nullptr;
	}
	return static_cast<const FLETraversalTargetData*>(Raw);
}

bool ULEGA_Traversal::ShouldAbilityRespondToEvent(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayEventData* Payload) const
{
	const FLETraversalTargetData* Data = GetTargetData(Payload);
	return Data && Data->Traversal.Type == TraversalType && Super::ShouldAbilityRespondToEvent(ActorInfo, Payload);
}

void ULEGA_Traversal::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	bUsingMontage = false;
	bUsingLegacy = false;

	ALECharacter* Character = GetLECharacter();
	ULEParkourComponent* Parkour = GetParkour();
	const FLETraversalTargetData* Target = GetTargetData(TriggerEventData);
	if (!Character || !Parkour || !Target || Target->Traversal.Type != TraversalType || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		CancelAbility(Handle, ActorInfo, ActivationInfo, true);
		return;
	}

	FLETraversalData Data = Target->Traversal;
	if (Character->HasAuthority() && !Character->IsLocallyControlled())
	{
		// Server authority: the client's request must match what the server sees, or the prediction is rolled back.
		FLETraversalData ServerData;
		if (!Parkour->ValidateTraversalRequest(Data, ServerData))
		{
			CancelAbility(Handle, ActorInfo, ActivationInfo, true);
			return;
		}
		Data.ObstacleActor = ServerData.ObstacleActor;
	}

	UAnimMontage* Montage = ULETraversalAnimSet::Get()->GetTraversalMontage(Data.Type, Target->Speed, Data.ObstacleHeight);
	const float StartTime = Montage ? FMath::Clamp(Target->MontageStartTime, 0.f, Montage->GetPlayLength() * 0.6f) : 0.f;

	const float Timeout = (Montage ? Montage->GetPlayLength() - StartTime : 2.f) + SafetyTimeoutPadding + 0.5f;
	if (UAbilityTask_WaitDelay* Safety = UAbilityTask_WaitDelay::WaitDelay(this, Timeout))
	{
		Safety->OnFinish.AddDynamic(this, &ULEGA_Traversal::OnSafetyTimeout);
		Safety->ReadyForActivation();
	}

	// Server copy of a remote client's predicted traversal: line it up with the client's move stream.
	ULECharacterMovementComponent* Move = GetLEMovement();
	const FNetworkPredictionData_Server_Character* ServerData = Move ? Move->GetPredictionData_Server_Character() : nullptr;
	if (Character->HasAuthority() && !Character->IsLocallyControlled() && Montage && ServerData && Target->ClientTimeStamp >= 0.f)
	{
		const float AlreadySimulated = ServerData->CurrentClientTimeStamp - Target->ClientTimeStamp;
		if (AlreadySimulated < 0.f && AlreadySimulated > -1.f)
		{
			// The client's traversal moves have not been simulated yet: start on the first of them.
			TWeakObjectPtr<ULEGA_Traversal> WeakThis(this);
			const float ClientStamp = Target->ClientTimeStamp;
			Move->SetPendingServerTraversal(ClientStamp, [WeakThis, Montage, Data, StartTime, ClientStamp]()
			{
				if (ULEGA_Traversal* Ability = WeakThis.Get(); Ability && Ability->IsActive())
				{
					Ability->StartTraversalOrFallback(Montage, Data, StartTime, ClientStamp);
				}
			});
			return;
		}
		// Some of the client's traversal moves were already simulated without it: skip that much of the montage.
		const float Skip = (AlreadySimulated > 0.f && AlreadySimulated < 1.f) ? AlreadySimulated : 0.f;
		UE_LOG(LogTemp, Verbose, TEXT("[LE] %s: server traversal starts immediately (client moves %.3f s ahead)"), *GetName(), AlreadySimulated);
		StartTraversalOrFallback(Montage, Data, FMath::Clamp(StartTime + Skip, 0.f, Montage->GetPlayLength() * 0.6f), Target->ClientTimeStamp);
		return;
	}

	StartTraversalOrFallback(Montage, Data, StartTime, -1.f);
}

void ULEGA_Traversal::StartTraversalOrFallback(UAnimMontage* Montage, const FLETraversalData& Data, float StartTime, float ClientTimeStamp)
{
	const bool bStarted = (Montage && StartMontageTraversal(Montage, Data, StartTime, ClientTimeStamp)) || StartLegacyTraversal(Data);
	if (!bStarted)
	{
		EndSelf(true);
		return;
	}
	if (ULEParkourComponent* Parkour = GetParkour())
	{
		Parkour->NotifyTraversalStarted(Data);
	}
}

void ULEGA_Traversal::ApplyWarpTargets(UAnimMontage* Montage, const FLETraversalData& Data)
{
	const ALECharacter* Character = GetLECharacter();
	UMotionWarpingComponent* Warping = Character ? Character->GetMotionWarping() : nullptr;
	if (!Warping)
	{
		return;
	}

	const FVector Into = -FVector(Data.FrontLedgeNormal.X, Data.FrontLedgeNormal.Y, 0.f).GetSafeNormal();
	const FQuat Facing = Into.ToOrientationQuat();
	for (const FLEWarpWindow& Window : LETraversalWarping::GetWindows(Montage))
	{
		FVector Location;
		if (Window.TargetName == FrontLedgeName)
		{
			Location = Data.FrontLedgeLocation;
		}
		else if (Window.TargetName == BackLedgeName && Data.IsVaultFamily())
		{
			Location = Data.BackLedgeLocation;
		}
		else if (Window.TargetName == BackFloorName && Data.IsVaultFamily())
		{
			Location = Data.BackFloorLocation;
		}
		else
		{
			continue; // unknown/unused target: the engine disables that warp window
		}
		const FTransform Game = LETraversalWarping::MakeGameWarpTarget(*Character, Window, FTransform(Facing, Location));
		Warping->AddOrUpdateWarpTargetFromLocationAndRotation(Window.TargetName, Game.GetLocation(), Game.Rotator());
	}
}

void ULEGA_Traversal::ClearWarpTargets()
{
	if (const ALECharacter* Character = GetLECharacter())
	{
		if (UMotionWarpingComponent* Warping = Character->GetMotionWarping())
		{
			Warping->RemoveWarpTarget(FrontLedgeName);
			Warping->RemoveWarpTarget(BackLedgeName);
			Warping->RemoveWarpTarget(BackFloorName);
		}
	}
}

bool ULEGA_Traversal::StartMontageTraversal(UAnimMontage* Montage, const FLETraversalData& Data, float StartTime, float ClientTimeStamp)
{
	ULECharacterMovementComponent* Move = GetLEMovement();
	if (!Move || !Montage->HasRootMotion() || !LETraversalWarping::FindWindow(Montage, FrontLedgeName))
	{
		return false;
	}

	ApplyWarpTargets(Montage, Data);
	// The movement component ends the traversal itself when the montage reaches its exit point (move-synchronised).
	const float Exit = LETraversalWarping::ComputeExitTime(Montage, Data.IsVaultFamily(), PostTraversalTime);
	Move->OnTraversalFinished.AddUniqueDynamic(this, &ULEGA_Traversal::OnMovementTraversalFinished);
	Move->BeginMontageTraversal(Data, Montage, FMath::Max(Exit, StartTime + 0.1f), bEndInFalling, ClientTimeStamp);
	bUsingMontage = true;

	UAbilityTask_PlayMontageAndWait* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, TEXT("Traversal"), Montage, 1.f, NAME_None, true, 1.f, StartTime);
	if (!Task)
	{
		return false;
	}
	Task->OnBlendOut.AddDynamic(this, &ULEGA_Traversal::OnMontageFinished);
	Task->OnCompleted.AddDynamic(this, &ULEGA_Traversal::OnMontageFinished);
	Task->OnInterrupted.AddDynamic(this, &ULEGA_Traversal::OnMontageAborted);
	Task->OnCancelled.AddDynamic(this, &ULEGA_Traversal::OnMontageAborted);
	Task->ReadyForActivation();
	return true;
}

bool ULEGA_Traversal::StartLegacyTraversal(const FLETraversalData& Data)
{
	ULECharacterMovementComponent* Move = GetLEMovement();
	ULEParkourComponent* Parkour = GetParkour();
	if (!Move || !Parkour)
	{
		return false;
	}
	if (bUsingMontage)
	{
		Move->EndMontageTraversal(false);
		bUsingMontage = false;
	}
	Move->OnTraversalFinished.AddUniqueDynamic(this, &ULEGA_Traversal::OnMovementTraversalFinished);
	bUsingLegacy = Parkour->ExecuteLegacyTraversal(Data);
	if (!bUsingLegacy)
	{
		Move->OnTraversalFinished.RemoveDynamic(this, &ULEGA_Traversal::OnMovementTraversalFinished);
	}
	return bUsingLegacy;
}

void ULEGA_Traversal::OnMontageFinished()
{
	// A remote client's traversal on the server ends when the client's moves leave it (movement component),
	// not when the server's own copy of the montage finishes: that copy started later.
	const ALECharacter* Character = GetLECharacter();
	if (bUsingMontage && Character && Character->HasAuthority() && !Character->IsLocallyControlled())
	{
		return;
	}
	EndSelf(false);
}

void ULEGA_Traversal::OnMontageAborted()
{
	EndSelf(true);
}

void ULEGA_Traversal::OnMovementTraversalFinished()
{
	EndSelf(false);
}

void ULEGA_Traversal::OnSafetyTimeout()
{
	UE_LOG(LogTemp, Warning, TEXT("[LE] %s: traversal safety timeout, force-ending"), *GetName());
	EndSelf(true);
}

void ULEGA_Traversal::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (ULECharacterMovementComponent* Move = GetLEMovement())
	{
		Move->ClearPendingServerTraversal();
		if (bUsingMontage)
		{
			const ACharacter* Character = GetLECharacter();
			const bool bRemoteOnServer = Character && Character->HasAuthority() && !Character->IsLocallyControlled();
			if (bRemoteOnServer && !bWasCancelled && Move->IsMontageTraversing())
			{
				// The client's predicted end arrived before its moves left the traversal: let the moves end it.
				Move->DeferServerTraversalEnd();
			}
			else
			{
				Move->EndMontageTraversal(bEndInFalling);
			}
		}
		Move->OnTraversalFinished.RemoveDynamic(this, &ULEGA_Traversal::OnMovementTraversalFinished);
	}
	if (bUsingMontage)
	{
		ClearWarpTargets();
	}
	bUsingMontage = false;
	bUsingLegacy = false;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// ================================================================================================

ULEGA_LowVault::ULEGA_LowVault()
{
	InitTraversal(ELETraversalType::LowVault, LETags::Ability_Traversal_LowVault, LETags::State_Movement_Vaulting, true);
}

ULEGA_Vault::ULEGA_Vault()
{
	InitTraversal(ELETraversalType::Vault, LETags::Ability_Traversal_Vault, LETags::State_Movement_Vaulting, true);
}

ULEGA_HighVault::ULEGA_HighVault()
{
	InitTraversal(ELETraversalType::HighVault, LETags::Ability_Traversal_HighVault, LETags::State_Movement_Vaulting, true);
}

ULEGA_Mantle::ULEGA_Mantle()
{
	InitTraversal(ELETraversalType::Mantle, LETags::Ability_Traversal_Mantle, LETags::State_Movement_Mantling, false);
}

ULEGA_Climb::ULEGA_Climb()
{
	InitTraversal(ELETraversalType::Climb, LETags::Ability_Traversal_Climb, LETags::State_Movement_Climbing, false);
}
