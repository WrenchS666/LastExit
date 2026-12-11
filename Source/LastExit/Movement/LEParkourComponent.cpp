#include "Movement/LEParkourComponent.h"

#include "Components/CapsuleComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Movement/LECharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "TimerManager.h"
#include "Net/UnrealNetwork.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Abilities/Core/LETraversalTargetData.h"
#include "Abilities/Traversal/LETraversalAbilities.h"
#include "Animation/AnimMontage.h"
#include "Animation/LETraversalAnimSet.h"
#include "Animation/LETraversalWarping.h"

static TAutoConsoleVariable<int32> CVarParkourDebug(
	TEXT("le.ParkourDebug"), 0,
	TEXT("1 = draw parkour scans and log why a traversal was rejected."),
	ECVF_Cheat);

#define LE_PARKOUR_REJECT(Reason) \
	do { if (bDebug) { UE_LOG(LogLastExitGame, Display, TEXT("[%s] Parkour scan rejected: %s"), \
		OwnerCharacter->HasAuthority() ? TEXT("Server") : TEXT("Client"), TEXT(Reason)); } return Result; } while (0)

ULEParkourComponent::ULEParkourComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // Event driven: scans only happen on input.
	SetIsReplicatedByDefault(true);
}

void ULEParkourComponent::BeginPlay()
{
	Super::BeginPlay();
	OwnerCharacter = Cast<ACharacter>(GetOwner());
	Movement = OwnerCharacter ? Cast<ULECharacterMovementComponent>(OwnerCharacter->GetCharacterMovement()) : nullptr;
	if (!Movement)
	{
		UE_LOG(LogLastExitGame, Warning, TEXT("%s: ULEParkourComponent needs a character using ULECharacterMovementComponent."), *GetNameSafe(GetOwner()));
	}
}

void ULEParkourComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ULEParkourComponent, LastTraversal, COND_SkipOwner);
}

bool ULEParkourComponent::IsCapsuleFree(const FVector& Location, float Radius, float HalfHeight) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LEParkourClearance), false, GetOwner());
	return !GetWorld()->OverlapBlockingTestByChannel(Location, FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeCapsule(Radius, HalfHeight), Params);
}

FLETraversalData ULEParkourComponent::ScanForTraversalWithReach(float ExtraReach) const
{
	FLETraversalData Result;
	if (!OwnerCharacter || !Movement || !GetWorld())
	{
		return Result;
	}
	const bool bDebug = bDrawDebug || CVarParkourDebug.GetValueOnGameThread() > 0;
	if (Movement->IsTraversing() || !(Movement->IsMovingOnGround() || Movement->IsFalling()))
	{
		LE_PARKOUR_REJECT("not walking/falling or already traversing");
	}

	UWorld* World = GetWorld();
	const UCapsuleComponent* Capsule = OwnerCharacter->GetCapsuleComponent();
	// Use standing dimensions: traversal always ends standing.
	const float Radius = Capsule->GetUnscaledCapsuleRadius() * Capsule->GetShapeScale();
	const ACharacter* DefaultChar = OwnerCharacter->GetClass()->GetDefaultObject<ACharacter>();
	const float StandingHalfHeight = DefaultChar->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();

	const FVector Location = OwnerCharacter->GetActorLocation();
	const float FeetZ = Location.Z - Capsule->GetScaledCapsuleHalfHeight();
	const FVector Forward = OwnerCharacter->GetActorForwardVector().GetSafeNormal2D();

	FCollisionQueryParams Params(SCENE_QUERY_STAT(LEParkourScan), false, OwnerCharacter);

	// 1) Find a facing wall within reach, in the vertical band where traversal is possible.
	const float BandBottom = FeetZ + MinTraversalHeight;
	const float BandTop = FeetZ + ClimbMaxHeight;
	const float SweepHalfHeight = FMath::Max(10.f, (BandTop - BandBottom) * 0.5f);
	const FVector SweepCentre(Location.X, Location.Y, (BandBottom + BandTop) * 0.5f);
	FHitResult WallHit;
	if (!World->SweepSingleByChannel(WallHit, SweepCentre, SweepCentre + Forward * (ReachDistance + FMath::Max(0.f, ExtraReach)), FQuat::Identity,
		ECC_Visibility, FCollisionShape::MakeCapsule(12.f, SweepHalfHeight), Params) || WallHit.bStartPenetrating)
	{
		LE_PARKOUR_REJECT("no obstacle within reach");
	}

	const FVector WallNormal2D = FVector(WallHit.ImpactNormal.X, WallHit.ImpactNormal.Y, 0.f).GetSafeNormal();
	if (FMath::Abs(WallHit.ImpactNormal.Z) > 0.5f || FVector::DotProduct(-WallNormal2D, Forward) < 0.5f)
	{
		LE_PARKOUR_REJECT("not facing the obstacle (angle > 60 deg)");
	}
	AActor* HitActor = WallHit.GetActor();
	if (!HitActor || HitActor->ActorHasTag(NoParkourTag) || Cast<APawn>(HitActor))
	{
		LE_PARKOUR_REJECT("obstacle is a pawn or tagged NoParkour");
	}

	const FVector Into = -WallNormal2D;
	const FVector WallPoint(WallHit.ImpactPoint.X, WallHit.ImpactPoint.Y, FeetZ);

	// 2) Find the top surface just behind the wall face. The downward trace must start in free space: above the
	//    obstacle, or under whatever overhangs it (window lintel, beam, slab). The sweep's impact point can lie on
	//    the sill or on the lintel, so instead of tracing up from it, step the start down from the top of the band
	//    until it is outside any geometry; the first surface below that start is the top.
	const FVector TopProbe = WallPoint + Into * 15.f;
	const FVector TopEnd(TopProbe.X, TopProbe.Y, BandBottom - 5.f);
	FHitResult TopHit;
	bool bTopHit = false;
	for (float StartZ = BandTop + 50.f; StartZ > BandBottom; StartZ -= 15.f)
	{
		FHitResult Probe;
		if (World->LineTraceSingleByChannel(Probe, FVector(TopProbe.X, TopProbe.Y, StartZ), TopEnd, ECC_Visibility, Params))
		{
			if (Probe.bStartPenetrating || Probe.Distance < 0.5f)
			{
				continue; // started inside the obstacle or an overhang: try lower
			}
			TopHit = Probe;
			bTopHit = true;
		}
		break; // free start: the hit below it (if any) is the top
	}
	if (!bTopHit || TopHit.ImpactNormal.Z < Movement->GetWalkableFloorZ())
	{
		LE_PARKOUR_REJECT("no walkable top surface");
	}

	const float TopZ = TopHit.ImpactPoint.Z;
	const float Height = TopZ - FeetZ;
	if (Height < MinTraversalHeight || Height > ClimbMaxHeight)
	{
		LE_PARKOUR_REJECT("obstacle height outside traversal range");
	}

	const bool bClimbable = HitActor->ActorHasTag(ClimbableTag) || (WallHit.GetComponent() && WallHit.GetComponent()->ComponentHasTag(ClimbableTag));
	if (Height > MantleMaxHeight && !bClimbable)
	{
		LE_PARKOUR_REJECT("too tall to mantle and not tagged Climbable");
	}

	// Ledge on the near face, shared by every traversal type (motion-warping "FrontLedge").
	const FVector FrontLedge(WallHit.ImpactPoint.X, WallHit.ImpactPoint.Y, TopZ);

	const float WallDistance = FVector::Dist2D(Location, WallPoint);
	const float RiseHalfHeight = StandingHalfHeight;
	const FVector RiseXY = FVector(Location.X, Location.Y, 0.f) + Into * FMath::Max(0.f, WallDistance - Radius - 3.f);
	const FVector Rise(RiseXY.X, RiseXY.Y, TopZ + RiseHalfHeight + TopClearance);

	// 3) Vault check: does the obstacle end within VaultMaxDepth, with free ground beyond it?
	//    Probes record the tallest point crossed so the path clears all of it.
	if (Height <= HighVaultMaxHeight)
	{
		float FarEdgeDistance = -1.f;
		float CrossTopZ = TopZ;
		float LastTopZ = TopZ;
		const float MaxCrossTopZ = FeetZ + FMath::Max(VaultMaxHeight + VaultCrossExtraHeight, Height + 25.f);
		for (float Depth = 30.f; Depth <= VaultMaxDepth + 1.f; Depth += 15.f)
		{
			const FVector Probe = WallPoint + Into * Depth;
			FHitResult ProbeHit;
			const bool bHit = World->LineTraceSingleByChannel(ProbeHit, FVector(Probe.X, Probe.Y, MaxCrossTopZ + 30.f),
				FVector(Probe.X, Probe.Y, TopZ - 40.f), ECC_Visibility, Params);
			if (bHit && ProbeHit.bStartPenetrating)
			{
				CrossTopZ = MaxCrossTopZ + 100.f; // something taller than we can vault over
				break;
			}
			if (!bHit)
			{
				FarEdgeDistance = Depth;
				break;
			}
			CrossTopZ = FMath::Max(CrossTopZ, ProbeHit.ImpactPoint.Z);
			LastTopZ = ProbeHit.ImpactPoint.Z;
		}

		if (bDebug && !(FarEdgeDistance > 0.f && CrossTopZ <= MaxCrossTopZ))
		{
			UE_LOG(LogLastExitGame, Display, TEXT("  vault: no far edge within %.0f (edge %.0f) or too tall (crossTop %.0f)"),
				VaultMaxDepth, FarEdgeDistance, CrossTopZ - FeetZ);
		}
		if (FarEdgeDistance > 0.f && CrossTopZ <= MaxCrossTopZ)
		{
			// Find the exact far face: trace back towards the wall just below the last top we crossed.
			float BackFaceDistance = FarEdgeDistance - 7.5f;
			{
				const FVector BackStart = WallPoint + Into * (FarEdgeDistance + 5.f);
				const FVector BackEnd = WallPoint + Into * FMath::Max(0.f, FarEdgeDistance - 20.f);
				FHitResult BackHit;
				const float BackZ = LastTopZ - 4.f;
				if (World->LineTraceSingleByChannel(BackHit, FVector(BackStart.X, BackStart.Y, BackZ), FVector(BackEnd.X, BackEnd.Y, BackZ), ECC_Visibility, Params)
					&& !BackHit.bStartPenetrating)
				{
					BackFaceDistance = FVector::Dist2D(WallPoint, BackHit.ImpactPoint);
				}
			}

			const float CrossZ = CrossTopZ + RiseHalfHeight + TopClearance;
			const FVector VaultRise(Rise.X, Rise.Y, CrossZ);
			const FVector LandXY = WallPoint + Into * (BackFaceDistance + Radius + 25.f);
			FHitResult LandHit;
			float LandZ = FeetZ;
			const bool bLandGround = World->LineTraceSingleByChannel(LandHit, FVector(LandXY.X, LandXY.Y, CrossTopZ + 10.f),
				FVector(LandXY.X, LandXY.Y, FeetZ - 300.f), ECC_Visibility, Params);
			if (bLandGround)
			{
				LandZ = LandHit.ImpactPoint.Z;
			}

			const FVector Cross = FVector(WallPoint.X, WallPoint.Y, 0.f) + Into * (BackFaceDistance + Radius * 0.5f);
			const FVector CrossLoc(Cross.X, Cross.Y, CrossZ);
			// End at the higher of the landing ground and a point just below the crossing height, so the
			// capsule drops naturally after the movement ends (vaults finish in Falling).
			const FVector End(LandXY.X, LandXY.Y, FMath::Max(LandZ + StandingHalfHeight + 2.f, CrossZ - 60.f));

			const bool bRiseFree = IsCapsuleFree(VaultRise, Radius * 0.9f, RiseHalfHeight);
			const bool bCrossFree = IsCapsuleFree(CrossLoc, Radius * 0.9f, RiseHalfHeight);
			const bool bLandFree = IsCapsuleFree(End, Radius * 0.9f, StandingHalfHeight);
			if (bDebug)
			{
				UE_LOG(LogLastExitGame, Display, TEXT("  vault: depth %.0f crossTop %.0f land %s riseFree %d crossFree %d landFree %d"),
					BackFaceDistance, CrossTopZ - FeetZ, bLandGround ? TEXT("ground") : TEXT("drop"), bRiseFree, bCrossFree, bLandFree);
			}
			if (bRiseFree && bCrossFree && bLandFree)
			{
				Result.Type = Height <= LowVaultMaxHeight ? ELETraversalType::LowVault
					: Height <= VaultMaxHeight ? ELETraversalType::Vault : ELETraversalType::HighVault;
				Result.RiseLocation = VaultRise;
				Result.CrossLocation = CrossLoc;
				Result.EndLocation = End;
				Result.ObstacleHeight = Height;
				Result.ObstacleDepth = BackFaceDistance;
				const FVector BackLedgeXY = WallPoint + Into * BackFaceDistance;
				Result.BackLedgeLocation = FVector(BackLedgeXY.X, BackLedgeXY.Y, LastTopZ);
				Result.BackFloorLocation = FVector(LandXY.X, LandXY.Y, LandZ);
			}
		}
	}

	// 4) Mantle / climb onto the top.
	if (!Result.IsValid() && Height <= ClimbMaxHeight)
	{
		// Try a few landing spots on top (the first may be blocked by something standing on the obstacle).
		FVector End = FVector::ZeroVector;
		bool bEndFree = false;
		for (const float Inset : { Radius + 15.f, Radius + 45.f, Radius + 80.f })
		{
			const FVector TopXY = WallPoint + Into * Inset;
			FHitResult EndTop;
			if (!World->LineTraceSingleByChannel(EndTop, FVector(TopXY.X, TopXY.Y, TopZ + 30.f), FVector(TopXY.X, TopXY.Y, TopZ - 30.f), ECC_Visibility, Params))
			{
				break; // ran off the far side
			}
			const FVector Candidate(TopXY.X, TopXY.Y, EndTop.ImpactPoint.Z + StandingHalfHeight + 2.f);
			if (IsCapsuleFree(Candidate, Radius * 0.9f, StandingHalfHeight))
			{
				End = Candidate;
				bEndFree = true;
				break;
			}
		}
		const bool bMantleRiseFree = IsCapsuleFree(Rise, Radius * 0.9f, RiseHalfHeight);
		if (bDebug)
		{
			UE_LOG(LogLastExitGame, Display, TEXT("  mantle: endFree %d riseFree %d"), bEndFree, bMantleRiseFree);
		}
		if (bEndFree && bMantleRiseFree)
		{
			Result.Type = Height > MantleMaxHeight ? ELETraversalType::Climb : ELETraversalType::Mantle;
			Result.RiseLocation = Rise;
			Result.CrossLocation = Rise;
			Result.EndLocation = End;
			Result.ObstacleHeight = Height;
			Result.ObstacleDepth = 0.f;
		}
	}

	if (Result.IsValid())
	{
		Result.FrontLedgeLocation = FrontLedge;
		Result.FrontLedgeNormal = WallNormal2D;
		Result.ObstacleActor = HitActor;
	}

	if (bDebug)
	{
		UE_LOG(LogLastExitGame, Display, TEXT("[%s] Parkour scan: height %.0f -> %s"), OwnerCharacter->HasAuthority() ? TEXT("Server") : TEXT("Client"),
			Height, *UEnum::GetValueAsString(Result.Type));
	}

#if ENABLE_DRAW_DEBUG
	if (bDebug)
	{
		const FColor Colour = Result.IsVaultFamily() ? FColor::Green
			: Result.Type == ELETraversalType::Mantle ? FColor::Yellow
			: Result.Type == ELETraversalType::Climb ? FColor::Orange : FColor::Red;
		DrawDebugPoint(World, WallHit.ImpactPoint, 12.f, Colour, false, 2.f);
		DrawDebugPoint(World, TopHit.ImpactPoint, 12.f, Colour, false, 2.f);
		if (Result.IsValid())
		{
			DrawDebugSphere(World, Result.FrontLedgeLocation, 6.f, 8, FColor::Cyan, false, 3.f);
			if (Result.IsVaultFamily())
			{
				DrawDebugSphere(World, Result.BackLedgeLocation, 6.f, 8, FColor::Blue, false, 3.f);
				DrawDebugSphere(World, Result.BackFloorLocation, 6.f, 8, FColor::Magenta, false, 3.f);
			}
			DrawDebugLine(World, Location, Result.RiseLocation, Colour, false, 2.f, 0, 2.f);
			DrawDebugLine(World, Result.RiseLocation, Result.CrossLocation, Colour, false, 2.f, 0, 2.f);
			DrawDebugLine(World, Result.CrossLocation, Result.EndLocation, Colour, false, 2.f, 0, 2.f);
		}
	}
#endif

	return Result;
}

float ULEParkourComponent::GetDuration(const FLETraversalData& Data) const
{
	switch (Data.Type)
	{
	case ELETraversalType::LowVault:
	case ELETraversalType::Vault:
	case ELETraversalType::HighVault:
		return VaultDuration;
	case ELETraversalType::Mantle:
		return MantleBaseDuration + DurationPerMeter * (Data.ObstacleHeight / 100.f);
	case ELETraversalType::Climb:
		return (MantleBaseDuration + DurationPerMeter * (Data.ObstacleHeight / 100.f)) * ClimbDurationMultiplier;
	default:
		return 0.f;
	}
}

bool ULEParkourComponent::ExecuteLegacyTraversal(const FLETraversalData& Data)
{
	if (!Movement)
	{
		return false;
	}
	const float RiseFraction = Data.IsVaultFamily() ? 0.3f : (Data.Type == ELETraversalType::Climb ? 0.7f : 0.6f);
	return Movement->StartTraversal(Data, GetDuration(Data), RiseFraction);
}

void ULEParkourComponent::NotifyTraversalStarted(const FLETraversalData& Data)
{
	if (GetOwner()->HasAuthority())
	{
		LastTraversal.Type = Data.Type;
		LastTraversal.ObstacleHeight = Data.ObstacleHeight;
		LastTraversal.Counter++;
	}
	OnParkourAction.Broadcast(Data.Type, Data.ObstacleHeight);
}

bool ULEParkourComponent::SendTraversalEvent(const FLETraversalData& Data)
{
	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(OwnerCharacter);
	if (!ASC)
	{
		return false;
	}

	FLETraversalTargetData* Target = new FLETraversalTargetData();
	Target->Traversal = Data;
	Target->Speed = ULETraversalAnimSet::SpeedFromVelocity(OwnerCharacter->GetVelocity().Size2D());

	// Distance matching: start the montage where its animated approach matches the real distance to the ledge.
	if (UAnimMontage* Montage = ULETraversalAnimSet::Get()->GetTraversalMontage(Data.Type, Target->Speed, Data.ObstacleHeight))
	{
		if (const FLEWarpWindow* Window = LETraversalWarping::FindWindow(Montage, ULEGA_Traversal::FrontLedgeName))
		{
			const FVector Into = -FVector(Data.FrontLedgeNormal.X, Data.FrontLedgeNormal.Y, 0.f).GetSafeNormal();
			Target->MontageStartTime = LETraversalWarping::ComputeStartTime(*OwnerCharacter, Montage, *Window,
				FTransform(Into.ToOrientationQuat(), Data.FrontLedgeLocation));
		}
	}

	if (!OwnerCharacter->HasAuthority() && Movement)
	{
		if (const FNetworkPredictionData_Client_Character* ClientData = Movement->GetPredictionData_Client_Character())
		{
			Target->ClientTimeStamp = ClientData->CurrentTimeStamp;
		}
	}

	FGameplayEventData Payload;
	Payload.EventTag = ULEGA_Traversal::GetEventTag(Data.Type);
	Payload.Instigator = OwnerCharacter;
	Payload.Target = OwnerCharacter;
	Payload.EventMagnitude = Data.ObstacleHeight;
	Payload.TargetData.Add(Target);
	return ASC->HandleGameplayEvent(Payload.EventTag, &Payload) > 0;
}

bool ULEParkourComponent::TryTraversal()
{
	if (!OwnerCharacter || !OwnerCharacter->IsLocallyControlled())
	{
		return false;
	}

	const FLETraversalData Data = ScanForTraversal();
	if (!Data.IsValid())
	{
		return false;
	}

	if (UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(OwnerCharacter))
	{
		return SendTraversalEvent(Data);
	}

	// No ability system (e.g. a future AI pawn): legacy predicted RPC path.
	if (!ExecuteLegacyTraversal(Data))
	{
		return false;
	}
	NotifyTraversalStarted(Data);
	if (!OwnerCharacter->HasAuthority())
	{
		Server_RequestTraversal(Data);
	}
	return true;
}

bool ULEParkourComponent::ValidateTraversalRequest(const FLETraversalData& ClientData, FLETraversalData& OutServerData) const
{
	if (!ClientData.IsValid())
	{
		return false;
	}
	OutServerData = ScanForTraversalWithReach(ServerExtraReach);

	const bool bSameFamily = OutServerData.IsValid() && (OutServerData.Type == ClientData.Type
		|| (OutServerData.IsVaultFamily() && ClientData.IsVaultFamily()));
	const bool bSameLedge = OutServerData.IsValid()
		&& FVector::Dist(OutServerData.FrontLedgeLocation, ClientData.FrontLedgeLocation) <= ServerValidationTolerance;
	if (!bSameFamily || !bSameLedge)
	{
		UE_LOG(LogLastExitGame, Log, TEXT("%s: traversal request rejected by server (client %s, server %s, ledge distance %.0f)."), *GetNameSafe(GetOwner()),
			*UEnum::GetValueAsString(ClientData.Type), *UEnum::GetValueAsString(OutServerData.Type),
			OutServerData.IsValid() ? FVector::Dist(OutServerData.FrontLedgeLocation, ClientData.FrontLedgeLocation) : -1.f);
		return false;
	}
	return true;
}

void ULEParkourComponent::NotifyMovementBlocked(const FHitResult& Impact)
{
	if (!bAutoTraverseWhenSprinting || !OwnerCharacter || !Movement || !OwnerCharacter->IsLocallyControlled()
		|| OwnerCharacter->bClientUpdating || !Movement->IsSprinting())
	{
		return;
	}
	// Only react to things roughly in front of us (not walls we are sliding along).
	const FVector Normal2D = FVector(Impact.ImpactNormal.X, Impact.ImpactNormal.Y, 0.f).GetSafeNormal();
	if (FVector::DotProduct(-Normal2D, OwnerCharacter->GetActorForwardVector().GetSafeNormal2D()) < 0.6f)
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastAutoScanTime < AutoTraverseScanInterval)
	{
		return;
	}
	LastAutoScanTime = Now;
	// We are inside a movement update here; start the traversal on the next tick, outside the physics step.
	GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		TryTraversal();
	}));
}

void ULEParkourComponent::Server_RequestTraversal_Implementation(const FLETraversalData& ClientData)
{
	if (!Movement || !ClientData.IsValid())
	{
		return;
	}

	// The server never trusts the client's path blindly: it re-scans and compares.
	FLETraversalData ServerData;
	if (!ValidateTraversalRequest(ClientData, ServerData))
	{
		return; // Client will be corrected by normal movement reconciliation.
	}

	// Use the client's (validated) path so the prediction matches and corrections stay small.
	if (ExecuteLegacyTraversal(ClientData))
	{
		NotifyTraversalStarted(ClientData);
	}
}

void ULEParkourComponent::OnRep_LastTraversal()
{
	OnParkourAction.Broadcast(LastTraversal.Type, LastTraversal.ObstacleHeight);
}
