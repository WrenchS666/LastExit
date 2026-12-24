#include "Movement/LEParkourComponent.h"

#include "Player/LECharacter.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/LEGASPBridge.h"
#include "Animation/LETraversalWarping.h"
#include "Chooser.h"
#include "ChooserFunctionLibrary.h"
#include "ChooserPropertyAccess.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "World/LEMechanism.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"
#include "MotionWarpingComponent.h"
#include "Movement/LECharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "PoseSearch/PoseSearchHistory.h"
#include "TimerManager.h"

static TAutoConsoleVariable<int32> CVarParkourDebug(
	TEXT("le.ParkourDebug"), 0,
	TEXT("1 = draw parkour scans and log why a traversal was rejected or which GASP montage was chosen."),
	ECVF_Cheat);

#define LE_PARKOUR_REJECT(Reason) \
	do { if (bDebug) { UE_LOG(LogLastExitGame, Display, TEXT("[%s] Parkour scan rejected: %s"), \
		OwnerCharacter->HasAuthority() ? TEXT("Server") : TEXT("Client"), TEXT(Reason)); } return Result; } while (0)

const FName ULEParkourComponent::FrontLedgeName(TEXT("FrontLedge"));
const FName ULEParkourComponent::BackLedgeName(TEXT("BackLedge"));
const FName ULEParkourComponent::BackFloorName(TEXT("BackFloor"));

ULEParkourComponent::ULEParkourComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // Event driven: scans only happen on input.
	SetIsReplicatedByDefault(true);
	TraversalChooser = TSoftObjectPtr<UObject>(FSoftObjectPath(LEGASP::TraversalChooserTable));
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
	if (!TraversalChooser.IsNull())
	{
		// Once, up front, and held from here on: never a hitch on a vault, and nothing the garbage collector can take
		// away between two matches (a plain static pointer to these types crashed the second one).
		LoadedChooser = TraversalChooser.LoadSynchronous();
		ChooserInType = LoadObject<UScriptStruct>(nullptr, LEGASP::TraversalChooserInStruct);
		ChooserOutType = LoadObject<UScriptStruct>(nullptr, LEGASP::TraversalChooserOutStruct);
	}
}

void ULEParkourComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(SafetyTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void ULEParkourComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ULEParkourComponent, LastTraversal, COND_SkipOwner);
}

UAnimInstance* ULEParkourComponent::GetAnimInstance() const
{
	return OwnerCharacter && OwnerCharacter->GetMesh() ? OwnerCharacter->GetMesh()->GetAnimInstance() : nullptr;
}

bool ULEParkourComponent::IsCapsuleFree(const FVector& Location, float Radius, float HalfHeight) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LEParkourClearance), false, GetOwner());
	for (const TWeakObjectPtr<AActor>& Glass : ScanIgnoredGlass)
	{
		Params.AddIgnoredActor(Glass.Get());
	}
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
	// Glass panes nearby do not block a traversal: diving through a window breaks them (StartTraversal).
	ScanIgnoredGlass.Reset();
	for (TActorIterator<ALEBreakableGlass> It(GetWorld()); It; ++It)
	{
		if (!It->IsBroken() && FVector::DistSquared(It->GetActorLocation(), OwnerCharacter->GetActorLocation()) < FMath::Square(400.f))
		{
			ScanIgnoredGlass.Add(*It);
			Params.AddIgnoredActor(*It);
		}
	}

	// Looking up means "climb up onto it", not "go through it" (a jump at a window dives through): a window sill is then a
	// ledge to stand on instead of a window to vault through (facade climbing, sill to sill).
	const float ViewPitch = FRotator::NormalizeAxis(OwnerCharacter->GetControlRotation().Pitch);
	const bool bPreferUp = ViewPitch >= LookUpClimbPitch;

	// 1) Find a facing wall within reach, in the vertical band where traversal is possible.
	// In the air an obstacle whose top is just above the feet (a window sill met in a dive) is still vaulted.
	const float MinHeight = Movement->IsFalling() ? AirMinTraversalHeight : MinTraversalHeight;
	const float BandBottom = FeetZ + MinHeight;
	float BandTop = FeetZ + ClimbMaxHeight;
	float SweepHalfHeight = FMath::Max(10.f, (BandTop - BandBottom) * 0.5f);
	FVector SweepCentre(Location.X, Location.Y, (BandBottom + BandTop) * 0.5f);
	const float SpeedReach = Movement->IsMovingOnGround()
		? SprintExtraReach * FMath::Clamp((Movement->Velocity.Size2D() - 300.f) / 400.f, 0.f, 1.f) : 0.f;
	const float Reach = ReachDistance + SpeedReach + FMath::Max(0.f, ExtraReach);
	FHitResult WallHit;
	bool bWall = World->SweepSingleByChannel(WallHit, SweepCentre, SweepCentre + Forward * Reach, FQuat::Identity,
		ECC_Visibility, FCollisionShape::MakeCapsule(12.f, SweepHalfHeight), Params) && !WallHit.bStartPenetrating;
	bool bFacadeClimb = false;
	if (!bWall && bPreferUp && bAllowFacadeClimb)
	{
		// Standing in a window opening (on the sill) the wall above starts inside the sweep. Sweep again from just
		// outside the facade, behind us, so the next sill up is found on the outer face. The lintel keeps us from
		// jumping in the opening, so this climb reaches a full floor (sill to sill) from standing.
		bFacadeClimb = true;
		BandTop = FeetZ + FMath::Max(ClimbMaxHeight, FacadeClimbMaxHeight);
		SweepHalfHeight = FMath::Max(10.f, (BandTop - BandBottom) * 0.5f);
		SweepCentre.Z = (BandBottom + BandTop) * 0.5f;
		const FVector Back = SweepCentre - Forward * (Radius + FacadePullBack);
		bWall = World->SweepSingleByChannel(WallHit, Back, Back + Forward * (Reach + Radius + FacadePullBack), FQuat::Identity,
			ECC_Visibility, FCollisionShape::MakeCapsule(12.f, SweepHalfHeight), Params) && !WallHit.bStartPenetrating;
	}
	if (!bWall)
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
	const bool bClimbable = HitActor->ActorHasTag(ClimbableTag) || (WallHit.GetComponent() && WallHit.GetComponent()->ComponentHasTag(ClimbableTag));
	// Standing: only vaults and low mantles; in the air: what the arms reach. The server's validation scan (ExtraReach)
	// allows both, since its copy may land or take off a frame apart from the client's.
	const float GroundMax = FMath::Min(ClimbMaxHeight, GroundTraversalMaxHeight);
	const float AirMax = FMath::Min(ClimbMaxHeight, AirReachHeight);
	const float MaxHeight = (bFacadeClimb && bClimbable) ? FMath::Max(ClimbMaxHeight, FacadeClimbMaxHeight)
		: ExtraReach > 0.f ? FMath::Max(GroundMax, AirMax)
		: Movement->IsFalling() ? AirMax : GroundMax;
	if (Height < MinHeight || Height > MaxHeight)
	{
		LE_PARKOUR_REJECT("obstacle height outside traversal range");
	}

	if (Height > MantleMaxHeight && !bClimbable && bRequireClimbableTagForClimb)
	{
		LE_PARKOUR_REJECT("too tall to mantle and not tagged Climbable");
	}

	// Ledge on the near face, shared by every traversal type (motion-warping "FrontLedge").
	const FVector FrontLedge(WallHit.ImpactPoint.X, WallHit.ImpactPoint.Y, TopZ);

	// Signed distance along the climb direction (negative when we already stand inside the wall's thickness).
	const float WallDistance = FMath::Max(0.f, FVector::DotProduct(FVector(WallPoint.X - Location.X, WallPoint.Y - Location.Y, 0.f), Into));
	const float RiseHalfHeight = StandingHalfHeight;
	const FVector RiseXY = FVector(Location.X, Location.Y, 0.f) + Into * FMath::Max(0.f, WallDistance - Radius - 3.f);
	const FVector Rise(RiseXY.X, RiseXY.Y, TopZ + RiseHalfHeight + TopClearance);

	// 3) Vault check: does the obstacle end within VaultMaxDepth, with free ground beyond it?
	//    Probes record the tallest point crossed so the path clears all of it.
	// Looking up at a sill means "stand on it"; at a parapet with open sky above it still means "over it".
	bool bStandOnSill = bPreferUp && bClimbable;
	if (bStandOnSill)
	{
		FHitResult Overhead;
		const FVector Above(TopProbe.X, TopProbe.Y, TopZ + 5.f);
		bStandOnSill = World->LineTraceSingleByChannel(Overhead, Above, Above + FVector(0.f, 0.f, 260.f), ECC_Visibility, Params);
	}
	// Flying at a parapet: anything thin within arms' reach is crossed in one go, not stood on.
	const float VaultHeightLimit = (Movement->IsFalling() || ExtraReach > 0.f) ? FMath::Max(HighVaultMaxHeight, AirReachHeight) : HighVaultMaxHeight;
	if (Height <= VaultHeightLimit && !bStandOnSill)
	{
		float FarEdgeDistance = -1.f;
		float CrossTopZ = TopZ;
		float LastTopZ = TopZ;
		const float MaxCrossTopZ = FeetZ + FMath::Max(VaultMaxHeight + VaultCrossExtraHeight, Height + 25.f);
		for (float Depth = 30.f; Depth <= VaultMaxDepth + 15.f; Depth += 15.f)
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

			// The probes step 15 cm, so the far edge can lie past VaultMaxDepth: deeper than a vault is a mantle.
			const bool bTooDeep = BackFaceDistance > VaultMaxDepth + 2.f;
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
			const bool bDropBehind = !bLandGround || LandZ < TopZ - 250.f;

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
			if (bRiseFree && bCrossFree && bLandFree && !bTooDeep)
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
				// With a drop behind there is no floor to put the feet on: stay up at the ledge (the vault ends in a leap).
				Result.BackFloorLocation = FVector(LandXY.X, LandXY.Y, bDropBehind ? LastTopZ - 30.f : LandZ);
				Result.bDropBehind = bDropBehind;
			}
		}
	}

	// 4) Mantle / climb onto the top.
	if (!Result.IsValid() && Height <= MaxHeight)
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
		// Narrow ledge on a Climbable facade (window sill, AC unit, cornice): stand on it, partly overhanging,
		// as long as the capsule fits (in a window opening, or in front of the wall above the ledge).
		bool bLedgeStand = false;
		if (!bEndFree && bClimbable)
		{
			float LedgeDepth = 0.f;
			for (float Depth = 5.f; Depth <= 80.f; Depth += 5.f)
			{
				const FVector P = WallPoint + Into * Depth;
				FHitResult LedgeHit;
				if (!World->LineTraceSingleByChannel(LedgeHit, FVector(P.X, P.Y, TopZ + 10.f), FVector(P.X, P.Y, TopZ - 10.f), ECC_Visibility, Params)
					|| LedgeHit.bStartPenetrating)
				{
					break;
				}
				LedgeDepth = Depth;
			}
			if (LedgeDepth >= MinLedgeDepth)
			{
				for (const float Inset : { LedgeDepth * 0.5f, LedgeDepth - Radius * 0.9f - 1.f })
				{
					if (Inset < 4.f)
					{
						continue;
					}
					const FVector TopXY = WallPoint + Into * Inset;
					const FVector Candidate(TopXY.X, TopXY.Y, TopZ + StandingHalfHeight + 2.f);
					if (IsCapsuleFree(Candidate, Radius * 0.9f, StandingHalfHeight))
					{
						End = Candidate;
						bEndFree = true;
						bLedgeStand = true;
						break;
					}
				}
			}
			if (bDebug)
			{
				UE_LOG(LogLastExitGame, Display, TEXT("  ledge: depth %.0f stand %d"), LedgeDepth, bLedgeStand);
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
			// Depth of the top surface: the GASP chooser picks its mantle rows by obstacle depth (>= 60 cm), so measure
			// where the top ends (capped at MantleDepthProbe: "deep" is all the chooser needs to know).
			Result.ObstacleDepth = MantleDepthProbe;
			for (float Depth = 30.f; !bLedgeStand && Depth <= MantleDepthProbe; Depth += 15.f)
			{
				const FVector P = WallPoint + Into * Depth;
				FHitResult DepthHit;
				if (!World->LineTraceSingleByChannel(DepthHit, FVector(P.X, P.Y, TopZ + 30.f), FVector(P.X, P.Y, TopZ - 30.f), ECC_Visibility, Params))
				{
					Result.ObstacleDepth = Depth;
					break;
				}
			}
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


// ------------------------------------------------------------------------------------------------
// Animation selection: the Game Animation Sample's traversal chooser
// ------------------------------------------------------------------------------------------------

bool ULEParkourComponent::ChooseTraversalMontage(const FLETraversalData& Data, FLETraversalChoice& OutChoice) const
{
	if (!OwnerCharacter)
	{
		return false;
	}
	const bool bVault = Data.IsVaultFamily();
	FLEChooserQuery Query;
	Query.bHasFrontLedge = true;
	Query.bHasBackLedge = bVault;
	Query.bHasBackFloor = bVault;
	// Facade climbs (sill to sill) are taller than the tallest sample climb: pick it, motion warping lifts it.
	// Parapets caught in the air can be higher than the sample's vaults: same treatment.
	Query.ObstacleHeight = FMath::Min(Data.ObstacleHeight, bVault ? 150.f : ClimbMaxHeight - 15.f);
	// Concrete barriers are up to VaultMaxDepth deep; the sample's vault rows stop at 60 cm, so ask with at most 55.
	Query.ObstacleDepth = bVault ? FMath::Min(Data.ObstacleDepth, 55.f) : Data.ObstacleDepth;
	// Height of the back ledge above the floor behind it (a drop on the far side picks the GASP "vault" family).
	Query.BackLedgeHeight = Data.bDropBehind ? 100.f : bVault ? FMath::Max(0.f, static_cast<float>(Data.BackLedgeLocation.Z - Data.BackFloorLocation.Z)) : 0.f;
	Query.DistanceToLedge = FVector::Dist2D(OwnerCharacter->GetActorLocation(), Data.FrontLedgeLocation);
	Query.Speed = OwnerCharacter->GetVelocity().Size2D();
	Query.MovementMode = FName(Movement && Movement->IsFalling() ? TEXT("InAir") : TEXT("OnGround"));
	Query.Gait = FName(Movement && Movement->IsSprinting() ? TEXT("Sprint") : TEXT("Run"));
	bool bChosen = EvaluateTraversalChooser(Query, OutChoice);
	if (!bChosen && Query.MovementMode == TEXT("InAir"))
	{
		// Ledge caught in the air (facade climbing): the sample has few in-air rows; the grounded mantle/climb
		// animations fit once warped onto the ledge.
		Query.MovementMode = TEXT("OnGround");
		Query.Speed = FMath::Min(Query.Speed, 150.f);
		bChosen = EvaluateTraversalChooser(Query, OutChoice);
	}
	if (bDrawDebug || CVarParkourDebug.GetValueOnGameThread() > 0)
	{
		UE_LOG(LogLastExitGame, Display, TEXT("[%s] GASP chooser: height %.0f depth %.0f backLedge %.0f dist %.0f speed %.0f -> %s (%s) start %.2f"),
			OwnerCharacter->HasAuthority() ? TEXT("Server") : TEXT("Client"), Query.ObstacleHeight, Query.ObstacleDepth,
			Query.BackLedgeHeight, Query.DistanceToLedge, Query.Speed, *GetNameSafe(OutChoice.Montage), *OutChoice.ActionType, OutChoice.StartTime);
	}
	return bChosen;
}

bool ULEParkourComponent::EvaluateTraversalChooser(const FLEChooserQuery& Query, FLETraversalChoice& OutChoice) const
{
	UChooserTable* Table = Cast<UChooserTable>(LoadedChooser);
	const UScriptStruct* InType = ChooserInType;
	const UScriptStruct* OutType = ChooserOutType;
	if (!Table || !InType || !OutType || !OwnerCharacter)
	{
		UE_LOG(LogLastExitGame, Warning, TEXT("GASP traversal chooser or its structs are missing (migrate the Game Animation Sample content)."));
		return false;
	}

	const LEGASP::FDynamicStruct In(InType);
	const LEGASP::FDynamicStruct Out(OutType);
	In.SetBool(TEXT("HasFrontLedge"), Query.bHasFrontLedge);
	In.SetBool(TEXT("HasBackLedge"), Query.bHasBackLedge);
	In.SetBool(TEXT("HasBackFloor"), Query.bHasBackFloor);
	In.SetNumber(TEXT("ObstacleHeight"), Query.ObstacleHeight);
	In.SetNumber(TEXT("ObstacleDepth"), Query.ObstacleDepth);
	In.SetNumber(TEXT("BackLedgeHeight"), Query.BackLedgeHeight);
	In.SetNumber(TEXT("DistanceToLedge"), Query.DistanceToLedge);
	In.SetNumber(TEXT("Speed"), Query.Speed);
	In.SetEnumByName(TEXT("MovementMode"), *Query.MovementMode.ToString());
	In.SetEnumByName(TEXT("Gait"), *Query.Gait.ToString());

	// Pose history from the Anim Blueprint (its Get_PoseHistory interface function), for the pose-match column.
	UAnimInstance* Anim = GetAnimInstance();
	if (Anim)
	{
		// FPoseHistoryReference is not exported by the PoseSearch module: look its type up by path.
		static const UScriptStruct* HistoryType = FindObject<UScriptStruct>(nullptr, TEXT("/Script/PoseSearch.PoseHistoryReference"));
		FPoseHistoryReference History;
		if (HistoryType && LEGASP::CallGetter(Anim, TEXT("Get_PoseHistory"), HistoryType, &History))
		{
			In.SetStructRaw(TEXT("PoseHistory"), HistoryType, &History);
		}
	}

	// Parameters in the order the table declares them (input struct, output struct, or an object).
	FChooserEvaluationContext Context;
	for (const FInstancedStruct& Param : Table->GetContextData())
	{
		const FContextObjectTypeStruct* StructParam = Param.GetPtr<FContextObjectTypeStruct>();
		if (StructParam && StructParam->Struct == InType)
		{
			Context.AddStructViewParam(FStructView(InType, In.GetMemory()));
		}
		else if (StructParam && StructParam->Struct == OutType)
		{
			Context.AddStructViewParam(FStructView(OutType, Out.GetMemory()));
		}
		else
		{
			// Object parameter: GASP's traversal table declares the Anim Blueprint (AnimInstance) here, which its
			// pose-history column reads. Pass whatever the declared class accepts: the driver's anim instance or the pawn.
			const FContextObjectTypeClass* ClassParam = Param.GetPtr<FContextObjectTypeClass>();
			UObject* ObjectParam = OwnerCharacter;
			if (ClassParam && ClassParam->Class && ClassParam->Class->IsChildOf(UAnimInstance::StaticClass()))
			{
				ObjectParam = Anim;
			}
			else if (ClassParam && ClassParam->Class && !OwnerCharacter->IsA(ClassParam->Class))
			{
				UE_LOG(LogLastExitGame, Warning, TEXT("GASP traversal chooser wants a %s context object; passing the character."),
					*ClassParam->Class->GetName());
			}
			Context.AddObjectParam(ObjectParam);
		}
	}

	const FInstancedStruct Chooser = UChooserFunctionLibrary::MakeEvaluateChooser(Table);
	UAnimMontage* Montage = Cast<UAnimMontage>(UChooserFunctionLibrary::EvaluateObjectChooserBase(Context, Chooser, UAnimMontage::StaticClass(), false));
	OutChoice.Montage = Montage;
	OutChoice.StartTime = static_cast<float>(Out.GetNumber(TEXT("MontageStartTime"), 0.0));
	OutChoice.ActionType = Out.GetEnumName(TEXT("ActionType"));
	if (!Montage || !Montage->HasRootMotion())
	{
		return false;
	}
	OutChoice.StartTime = FMath::Clamp(OutChoice.StartTime, 0.f, Montage->GetPlayLength() * 0.6f);
	return true;
}

void ULEParkourComponent::DebugChooserSweep() const
{
	const TCHAR* Role = OwnerCharacter && OwnerCharacter->HasAuthority() ? TEXT("Server") : TEXT("Client");
	int32 Hits = 0, Total = 0;
	for (const float Height : { 60.f, 90.f, 120.f, 150.f, 180.f, 220.f, 260.f, 300.f })
	{
		for (const bool bBack : { false, true })
		{
			for (const float Depth : { 0.f, 30.f, 60.f, 120.f, 300.f })
			{
				if (bBack && Depth <= 0.f)
				{
					continue;
				}
				for (const FName Gait : { FName(TEXT("Walk")), FName(TEXT("Run")), FName(TEXT("Sprint")) })
				{
					for (const float Speed : { 0.f, 200.f, 450.f, 700.f })
					{
						for (const FName Mode : { FName(TEXT("OnGround")), FName(TEXT("InAir")) })
						{
							FLEChooserQuery Q;
							Q.bHasBackLedge = bBack;
							Q.bHasBackFloor = bBack;
							Q.ObstacleHeight = Height;
							Q.ObstacleDepth = Depth;
							Q.BackLedgeHeight = bBack ? Height : 0.f;
							Q.DistanceToLedge = 40.f;
							Q.Speed = Speed;
							Q.Gait = Gait;
							Q.MovementMode = Mode;
							FLETraversalChoice Choice;
							EvaluateTraversalChooser(Q, Choice);
							++Total;
							if (Choice.Montage)
							{
								++Hits;
								UE_LOG(LogLastExitGame, Display, TEXT("[%s] SWEEP h %.0f back %d depth %.0f gait %s speed %.0f %s -> %s (%s)"), Role,
									Height, bBack ? 1 : 0, Depth, *Gait.ToString(), Speed, *Mode.ToString(), *Choice.Montage->GetName(), *Choice.ActionType);
							}
						}
					}
				}
			}
		}
	}
	UE_LOG(LogLastExitGame, Display, TEXT("[%s] SWEEP done: %d of %d queries returned a montage"), Role, Hits, Total);
}

bool ULEParkourComponent::IsAllowedTraversalMontage(const UAnimMontage* Montage) const
{
	// Only the sample's traversal montages (what the chooser can return) may be requested by a client.
	return Montage && Montage->HasRootMotion()
		&& Montage->GetPathName().StartsWith(TEXT("/Game/Characters/UEFN_Mannequin/Animations/Traversal/"));
}

// ------------------------------------------------------------------------------------------------
// Execution
// ------------------------------------------------------------------------------------------------

void ULEParkourComponent::ApplyWarpTargets(UAnimMontage* Montage, const FLETraversalData& Data) const
{
	UMotionWarpingComponent* Warping = OwnerCharacter ? OwnerCharacter->FindComponentByClass<UMotionWarpingComponent>() : nullptr;
	if (!Warping || !Montage)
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
			Warping->RemoveWarpTarget(Window.TargetName); // unused target: that window does not warp
			continue;
		}
		const FTransform Game = LETraversalWarping::MakeGameWarpTarget(*OwnerCharacter, Window, FTransform(Facing, Location));
		Warping->AddOrUpdateWarpTargetFromLocationAndRotation(Window.TargetName, Game.GetLocation(), Game.Rotator());
	}
}

void ULEParkourComponent::ClearWarpTargets() const
{
	if (UMotionWarpingComponent* Warping = OwnerCharacter ? OwnerCharacter->FindComponentByClass<UMotionWarpingComponent>() : nullptr)
	{
		Warping->RemoveWarpTarget(FrontLedgeName);
		Warping->RemoveWarpTarget(BackLedgeName);
		Warping->RemoveWarpTarget(BackFloorName);
	}
}

bool ULEParkourComponent::StartTraversal(const FLETraversalData& Data, UAnimMontage* Montage, float StartTime, float ClientTimeStamp)
{
	UAnimInstance* Anim = GetAnimInstance();
	if (!Movement || !Anim || !Montage || !Montage->HasRootMotion() || !LETraversalWarping::FindWindow(Montage, FrontLedgeName))
	{
		return false;
	}
	if (bTraversalActive)
	{
		EndTraversal(true);
	}

	// Break the glass on the way (window dives): the owning client predicts it, the server replicates it.
	for (TActorIterator<ALEBreakableGlass> It(GetWorld()); It; ++It)
	{
		if (It->IsBroken())
		{
			continue;
		}
		const FVector P = It->GetActorLocation();
		const float D = FMath::Min3(FVector::Dist(P, Data.RiseLocation), FVector::Dist(P, Data.CrossLocation), FVector::Dist(P, Data.EndLocation));
		if (D < 130.f)
		{
			It->BreakGlass(P, (FVector(Data.EndLocation) - FVector(Data.RiseLocation)).GetSafeNormal());
		}
	}
	ApplyWarpTargets(Montage, Data);
	bEndInFalling = Data.IsVaultFamily();
	CurrentType = Data.Type;
	CurrentMontage = Montage;
	bTraversalActive = true;

	// The movement component ends the traversal itself when the montage reaches its exit point (move-synchronised).
	const float Exit = LETraversalWarping::ComputeExitTime(Montage, Data.IsVaultFamily(), PostTraversalTime);
	Movement->OnTraversalFinished.AddUniqueDynamic(this, &ULEParkourComponent::OnMovementTraversalFinished);
	Movement->BeginMontageTraversal(Data, Montage, FMath::Max(Exit, StartTime + 0.1f), bEndInFalling, ClientTimeStamp);

	if (Anim->Montage_Play(Montage, GetTraversalPlayRate(Data.Type), EMontagePlayReturnType::MontageLength, StartTime, true) <= 0.f)
	{
		EndTraversal(true);
		return false;
	}
	FOnMontageBlendingOutStarted BlendOut = FOnMontageBlendingOutStarted::CreateUObject(this, &ULEParkourComponent::OnMontageBlendingOut);
	Anim->Montage_SetBlendingOutDelegate(BlendOut, Montage);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(SafetyTimer, FTimerDelegate::CreateUObject(this, &ULEParkourComponent::OnSafetyTimeout),
			Montage->GetPlayLength() - StartTime + SafetyTimeoutPadding + 0.5f, false);
	}
	NotifyTraversalStarted(Data, Montage, StartTime);
	return true;
}

float ULEParkourComponent::GetTraversalPlayRate(ELETraversalType Type) const
{
	const bool bVault = Type == ELETraversalType::Vault || Type == ELETraversalType::LowVault || Type == ELETraversalType::HighVault;
	return FMath::Clamp(bVault ? VaultPlayRate : MantlePlayRate, 0.5f, 3.f);
}

void ULEParkourComponent::EndTraversal(bool bCancelled)
{
	if (!bTraversalActive)
	{
		return;
	}
	bTraversalActive = false;
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(SafetyTimer);
	}
	if (Movement)
	{
		Movement->ClearPendingServerTraversal();
		Movement->OnTraversalFinished.RemoveDynamic(this, &ULEParkourComponent::OnMovementTraversalFinished);
		const bool bRemoteOnServer = OwnerCharacter && OwnerCharacter->HasAuthority() && !OwnerCharacter->IsLocallyControlled();
		if (bRemoteOnServer && !bCancelled && Movement->IsMontageTraversing())
		{
			// The server's copy of the montage ran out before the client's moves left the traversal: let the moves end it.
			Movement->DeferServerTraversalEnd();
		}
		else if (Movement->IsMontageTraversing())
		{
			Movement->EndMontageTraversal(bEndInFalling);
		}
	}
	if (CurrentMontage)
	{
		// Also on a normal end: the rest of the clip (standing up, settling) would hold the body and the head camera
		// while the player is already running again.
		if (UAnimInstance* Anim = GetAnimInstance(); Anim && Anim->Montage_IsPlaying(CurrentMontage))
		{
			Anim->Montage_Stop(0.2f, CurrentMontage);
		}
	}
	ClearWarpTargets();
	CurrentMontage = nullptr;
}

void ULEParkourComponent::OnMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted)
{
	if (Montage != CurrentMontage || !bTraversalActive)
	{
		return;
	}
	// A remote client's traversal on the server ends when the client's moves leave it (movement component), not when
	// the server's own copy of the montage blends out: that copy started later.
	const bool bRemoteOnServer = OwnerCharacter && OwnerCharacter->HasAuthority() && !OwnerCharacter->IsLocallyControlled();
	if (bRemoteOnServer)
	{
		if (bInterrupted)
		{
			EndTraversal(false); // the clip was cut on the server's copy: keep following the client's moves to their end
		}
		return;
	}
	if (Movement && Movement->IsMontageTraversing())
	{
		// This runs in the pose tick, before this frame's move (GASP's blend-out notifies stop the mantle clips early):
		// ending here would let the clip's last root motion replace the exit velocity. The movement component sees that
		// the clip no longer plays and ends the traversal right after the move.
		return;
	}
	EndTraversal(bInterrupted);
}

void ULEParkourComponent::OnMovementTraversalFinished()
{
	EndTraversal(false);
}

void ULEParkourComponent::OnSafetyTimeout()
{
	UE_LOG(LogLastExitGame, Warning, TEXT("%s: traversal safety timeout, force-ending"), *GetNameSafe(GetOwner()));
	EndTraversal(true);
}

bool ULEParkourComponent::GetActiveLedge(FVector& OutLocation, FVector& OutNormal, ELETraversalType& OutType, int32& OutSerial) const
{
	const UAnimInstance* Anim = GetAnimInstance();
	const bool bProxy = OwnerCharacter && OwnerCharacter->GetLocalRole() == ROLE_SimulatedProxy;
	if (!Anim || !HandLedgeMontage || !(bTraversalActive || bProxy) || !Anim->Montage_IsActive(HandLedgeMontage))
	{
		return false;
	}
	OutLocation = HandLedge;
	OutNormal = HandLedgeNormal;
	OutType = HandLedgeType;
	OutSerial = HandLedgeSerial;
	return true;
}

bool ULEParkourComponent::WillFlyOver(const FLETraversalData& Data) const
{
	const float Speed = static_cast<float>(Movement->Velocity.Size2D());
	if (Speed < 300.f)
	{
		return false;
	}
	const UCapsuleComponent* Capsule = OwnerCharacter->GetCapsuleComponent();
	const FVector Location = OwnerCharacter->GetActorLocation();
	const float Radius = Capsule->GetScaledCapsuleRadius(), HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const float Time = FMath::Max(0.f, static_cast<float>(FVector::Dist2D(Location, Data.FrontLedgeLocation)) - Radius) / Speed;
	const float Feet = static_cast<float>(Location.Z) - HalfHeight + static_cast<float>(Movement->Velocity.Z) * Time + 0.5f * Movement->GetGravityZ() * Time * Time;
	const float Top = static_cast<float>(Data.FrontLedgeLocation.Z);
	if (Feet < Top - Movement->AirStepHeight * 0.45f) // well within the air step
	{
		return false;
	}
	// Room for the whole body above the edge (a window's lintel would stop it).
	const FVector Into = -FVector(Data.FrontLedgeNormal.X, Data.FrontLedgeNormal.Y, 0.0).GetSafeNormal();
	const FVector Above(Data.FrontLedgeLocation.X + Into.X * 15.0, Data.FrontLedgeLocation.Y + Into.Y * 15.0, FMath::Max(Feet, Top + 3.f) + HalfHeight);
	return IsCapsuleFree(Above, Radius * 0.95f, HalfHeight);
}

void ULEParkourComponent::NotifyTraversalStarted(const FLETraversalData& Data, UAnimMontage* Montage, float StartTime)
{
	HandLedge = Data.FrontLedgeLocation;
	HandLedgeNormal = Data.FrontLedgeNormal;
	HandLedgeType = Data.Type;
	HandLedgeMontage = Montage;
	++HandLedgeSerial;
	if (GetOwner()->HasAuthority())
	{
		LastTraversal.Type = Data.Type;
		LastTraversal.ObstacleHeight = Data.ObstacleHeight;
		LastTraversal.Montage = Montage;
		LastTraversal.StartTime = StartTime;
		LastTraversal.FrontLedgeLocation = Data.FrontLedgeLocation;
		LastTraversal.FrontLedgeNormal = Data.FrontLedgeNormal;
		LastTraversal.BackLedgeLocation = Data.BackLedgeLocation;
		LastTraversal.BackFloorLocation = Data.BackFloorLocation;
		LastTraversal.Counter++;
	}
	OnParkourAction.Broadcast(Data.Type, Data.ObstacleHeight);
}

void ULEParkourComponent::OnRep_LastTraversal()
{
	// Simulated proxies: same montage and warp targets; their position comes from replicated movement.
	if (LastTraversal.Montage && OwnerCharacter && OwnerCharacter->GetLocalRole() == ROLE_SimulatedProxy)
	{
		FLETraversalData Data;
		Data.Type = LastTraversal.Type;
		Data.ObstacleHeight = LastTraversal.ObstacleHeight;
		Data.FrontLedgeLocation = LastTraversal.FrontLedgeLocation;
		Data.FrontLedgeNormal = LastTraversal.FrontLedgeNormal;
		Data.BackLedgeLocation = LastTraversal.BackLedgeLocation;
		Data.BackFloorLocation = LastTraversal.BackFloorLocation;
		ApplyWarpTargets(LastTraversal.Montage, Data);
		HandLedge = Data.FrontLedgeLocation;
		HandLedgeNormal = Data.FrontLedgeNormal;
		HandLedgeType = Data.Type;
		HandLedgeMontage = LastTraversal.Montage;
		++HandLedgeSerial;
		if (UAnimInstance* Anim = GetAnimInstance())
		{
			Anim->Montage_Play(LastTraversal.Montage, GetTraversalPlayRate(LastTraversal.Type), EMontagePlayReturnType::MontageLength, LastTraversal.StartTime, true);
		}
	}
	OnParkourAction.Broadcast(LastTraversal.Type, LastTraversal.ObstacleHeight);
}

// ------------------------------------------------------------------------------------------------
// Requests and networking
// ------------------------------------------------------------------------------------------------

bool ULEParkourComponent::TryTraversal(bool bAutomatic)
{
	if (!OwnerCharacter || !OwnerCharacter->IsLocallyControlled() || bTraversalActive || IsOwnerDowned())
	{
		return false;
	}
	const FLETraversalData Data = ScanForTraversal();
	if (!Data.IsValid() || (bAutomatic && Movement->IsFalling() && WillFlyOver(Data)))
	{
		return false;
	}
	FLETraversalChoice Choice;
	if (!ChooseTraversalMontage(Data, Choice))
	{
		return false;
	}

	// The clips begin with a run-up. Start where the way left in the clip is the way left to the obstacle: from its first
	// frame the body would run on through the wall and be pulled back onto the ledge by the warp.
	if (const FLEWarpWindow* Window = LETraversalWarping::FindWindow(Choice.Montage, FrontLedgeName))
	{
		const FVector Into = -FVector(Data.FrontLedgeNormal.X, Data.FrontLedgeNormal.Y, 0.f).GetSafeNormal();
		const float Fits = LETraversalWarping::ComputeStartTime(*OwnerCharacter, Choice.Montage, *Window, FTransform(Into.ToOrientationQuat(), Data.FrontLedgeLocation));
		Choice.StartTime = FMath::Clamp(FMath::Max(Choice.StartTime, Fits), 0.f, Choice.Montage->GetPlayLength() * 0.6f);
	}

	float ClientStamp = -1.f;
	if (!OwnerCharacter->HasAuthority() && Movement)
	{
		if (const FNetworkPredictionData_Client_Character* ClientData = Movement->GetPredictionData_Client_Character())
		{
			ClientStamp = ClientData->CurrentTimeStamp;
		}
	}
	if (!StartTraversal(Data, Choice.Montage, Choice.StartTime, -1.f))
	{
		return false;
	}
	if (!OwnerCharacter->HasAuthority())
	{
		Server_RequestTraversal(Data, Choice.Montage, Choice.StartTime, ClientStamp);
	}
	return true;
}

bool ULEParkourComponent::ValidateTraversalRequest(const FLETraversalData& ClientData, FLETraversalData& OutServerData) const
{
	if (!ClientData.IsValid() || IsOwnerDowned())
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

void ULEParkourComponent::Server_RequestTraversal_Implementation(const FLETraversalData& ClientData, UAnimMontage* Montage, float StartTime, float ClientTimeStamp)
{
	if (!Movement || !ClientData.IsValid() || !IsAllowedTraversalMontage(Montage))
	{
		UE_LOG(LogLastExitGame, Log, TEXT("%s: traversal request rejected by server (invalid data or montage %s)."), *GetNameSafe(GetOwner()), *GetNameSafe(Montage));
		return;
	}

	// The server never trusts the client's path blindly: it re-scans its own world and compares.
	FLETraversalData ServerData;
	if (!ValidateTraversalRequest(ClientData, ServerData))
	{
		return; // the client is corrected by normal movement reconciliation
	}
	FLETraversalData Data = ClientData; // the client's (validated) path keeps prediction and server in step
	Data.ObstacleActor = ServerData.ObstacleActor;
	const float Start = FMath::Clamp(StartTime, 0.f, Montage->GetPlayLength() * 0.6f);

	// Line the server's copy up with the client's move stream (the client started it at ClientTimeStamp).
	const FNetworkPredictionData_Server_Character* ServerMoves = Movement->GetPredictionData_Server_Character();
	if (ServerMoves && ClientTimeStamp >= 0.f)
	{
		const float AlreadySimulated = ServerMoves->CurrentClientTimeStamp - ClientTimeStamp;
		if (AlreadySimulated < 0.f && AlreadySimulated > -1.f)
		{
			// The client's traversal moves have not been simulated yet: start on the first of them.
			TWeakObjectPtr<ULEParkourComponent> WeakThis(this);
			Movement->SetPendingServerTraversal(ClientTimeStamp, [WeakThis, Data, Montage, Start, ClientTimeStamp]()
			{
				if (ULEParkourComponent* Self = WeakThis.Get())
				{
					Self->StartTraversal(Data, Montage, Start, ClientTimeStamp);
				}
			});
			return;
		}
		// Some of the client's traversal moves were already simulated without it: skip that much of the montage.
		const float Skip = (AlreadySimulated > 0.f && AlreadySimulated < 1.f) ? AlreadySimulated * GetTraversalPlayRate(Data.Type) : 0.f;
		StartTraversal(Data, Montage, FMath::Clamp(Start + Skip, 0.f, Montage->GetPlayLength() * 0.6f), ClientTimeStamp);
		return;
	}
	StartTraversal(Data, Montage, Start, ClientTimeStamp);
}

void ULEParkourComponent::NotifyMovementBlocked(const FHitResult& Impact)
{
	if (!bAutoTraverseWhenSprinting || !OwnerCharacter || !Movement || !OwnerCharacter->IsLocallyControlled()
		|| OwnerCharacter->bClientUpdating || !Movement->IsSprinting() || bTraversalActive)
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

void ULEParkourComponent::DebugSendFakeTraversal()
{
	if (!OwnerCharacter)
	{
		return;
	}
	const FVector Forward = OwnerCharacter->GetActorForwardVector().GetSafeNormal2D();
	const FVector Location = OwnerCharacter->GetActorLocation();
	const float FeetZ = Location.Z - OwnerCharacter->GetSimpleCollisionHalfHeight();
	FLETraversalData Fake;
	Fake.Type = ELETraversalType::Mantle;
	Fake.ObstacleHeight = 150.f;
	Fake.FrontLedgeLocation = FVector(Location.X, Location.Y, FeetZ + 150.f) + Forward * 60.f;
	Fake.FrontLedgeNormal = -Forward;
	Fake.EndLocation = Fake.FrontLedgeLocation + Forward * 60.f + FVector(0.f, 0.f, 94.f);
	UAnimMontage* Montage = LoadObject<UAnimMontage>(nullptr, TEXT("/Game/Characters/UEFN_Mannequin/Animations/Traversal/Mantle/AM_M_Neutral_Traversal_Mantle_1_0_stand_F_Lfoot.AM_M_Neutral_Traversal_Mantle_1_0_stand_F_Lfoot"));
	UE_LOG(LogLastExitGame, Display, TEXT("[%s] le.Test.FakeTraversal: requesting a mantle onto a ledge that does not exist"),
		OwnerCharacter->HasAuthority() ? TEXT("Server") : TEXT("Client"));
	Server_RequestTraversal(Fake, Montage, 0.f, -1.f);
}

bool ULEParkourComponent::IsOwnerDowned() const
{
	const ALECharacter* Character = Cast<ALECharacter>(OwnerCharacter);
	return Character && Character->IsIncapacitated();
}
