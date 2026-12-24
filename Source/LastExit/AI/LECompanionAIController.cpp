#include "AI/LECompanionAIController.h"

#include "AI/LEZombieSubsystem.h"
#include "LastExit.h"
#include "Movement/LECharacterMovementComponent.h"
#include "Movement/LEParkourComponent.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "Player/LECharacter.h"
#include "EngineUtils.h"
#include "TimerManager.h"

ALECompanionAIController::ALECompanionAIController()
{
	bWantsPlayerState = false;
	PrimaryActorTick.bCanEverTick = false;
}

void ALECompanionAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	if (ALECharacter* Me = Cast<ALECharacter>(InPawn))
	{
		// A teammate turns towards where it runs (players strafe with their view).
		Me->bUseControllerRotationYaw = false;
		if (ULECharacterMovementComponent* Move = Me->GetLEMovement())
		{
			Move->bOrientRotationToMovement = true;
			Move->bUseControllerDesiredRotation = false;
			Move->RotationRate = FRotator(0.f, 540.f, 0.f);
			// Path following as movement input (not a requested velocity): the movement component then has a real
			// acceleration, so sprinting works and GASP plays proper starts / stops.
			Move->GetNavMovementProperties()->bUseAccelerationForPaths = true;
			Move->bRequestedMoveUseAcceleration = true;
		}
	}
	GetWorldTimerManager().SetTimer(ThinkTimer, this, &ALECompanionAIController::Think, 0.2f, true, 0.2f);
}

void ALECompanionAIController::OnUnPossess()
{
	GetWorldTimerManager().ClearTimer(ThinkTimer);
	Super::OnUnPossess();
}

void ALECompanionAIController::SetLeader(ALECharacter* InLeader)
{
	Leader = InLeader;
}

void ALECompanionAIController::SetOrder(ELECompanionOrder NewOrder)
{
	Order = NewOrder;
	OrderTime = GetWorld()->GetTimeSeconds();
	ArrivedTime = -1.0;
	BurstsDone = 0;
	LastGoal = FVector(FLT_MAX);
	if (ALECharacter* Me = Cast<ALECharacter>(GetPawn()))
	{
		Me->UnCrouch(); // it kneels while reviving
		Me->SetCompanionOrderState(NewOrder); // replicated: the leader's HUD shows it
	}
}

FVector ALECompanionAIController::ProjectToNav(const FVector& Point, bool& bOk) const
{
	bOk = false;
	if (const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		FNavLocation Out;
		if (Nav->ProjectPointToNavigation(Point, Out, FVector(300.f, 300.f, 400.f)))
		{
			bOk = true;
			return Out.Location;
		}
	}
	return Point;
}

void ALECompanionAIController::GiveOrder(ELECompanionOrder NewOrder, const FVector& Target)
{
	ALECharacter* Me = Cast<ALECharacter>(GetPawn());
	ALECharacter* Lead = Leader.Get();
	if (!Me || !Lead || Me->IsDowned())
	{
		return;
	}
	if (NewOrder == ELECompanionOrder::MoveHere || NewOrder == ELECompanionOrder::Distract)
	{
		if (FVector::Dist(Target, Lead->GetActorLocation()) > MaxOrderDistance)
		{
			return;
		}
		bool bOk = false;
		OrderTarget = ProjectToNav(Target, bOk);
		if (!bOk)
		{
			UE_LOG(LogLastExitGame, Display, TEXT("[Server] %s: no walkable ground at the ordered point %s"), *Me->GetName(), *Target.ToCompactString());
			return;
		}
	}
	else if (NewOrder == ELECompanionOrder::Revive)
	{
		ALECharacter* Who = FindDowned(Me, Lead);
		if (!Who || (Order == ELECompanionOrder::Revive && Patient.Get() == Who))
		{
			return; // nobody needs it, or already on it
		}
		Patient = Who;
	}
	else if (NewOrder == ELECompanionOrder::Hold && Order == ELECompanionOrder::Hold)
	{
		NewOrder = ELECompanionOrder::Follow; // pressing HOLD again releases it
	}
	SetOrder(NewOrder);
	if (NewOrder == ELECompanionOrder::Hold)
	{
		StopMoving();
		SetFocus(Lead);
	}
	UE_LOG(LogLastExitGame, Display, TEXT("[Server] %s order %s target %s"), *Me->GetName(), *StaticEnum<ELECompanionOrder>()->GetNameStringByValue((int64)NewOrder), *OrderTarget.ToCompactString());
	Think();
}

bool ALECompanionAIController::MoveTowards(const FVector& Goal, float Acceptance, bool bSprint)
{
	ALECharacter* Me = Cast<ALECharacter>(GetPawn());
	if (!Me)
	{
		return false;
	}
	if (ULECharacterMovementComponent* Move = Me->GetLEMovement())
	{
		Move->SetSprintInput(bSprint);
	}
	ClearFocus(EAIFocusPriority::Gameplay);
	const bool bMoving = GetMoveStatus() == EPathFollowingStatus::Moving;
	if (bMoving && FVector::DistSquared(Goal, LastGoal) < FMath::Square(120.f))
	{
		return true; // same goal: keep the current path
	}
	FAIMoveRequest Request(Goal);
	Request.SetAcceptanceRadius(Acceptance);
	Request.SetAllowPartialPath(true);
	Request.SetUsePathfinding(true);
	Request.SetCanStrafe(false);
	const FPathFollowingRequestResult Result = MoveTo(Request);
	LastGoal = Goal;
	return Result.Code != EPathFollowingRequestResult::Failed;
}

void ALECompanionAIController::StopMoving()
{
	StopMovement();
	LastGoal = FVector(FLT_MAX);
	if (ALECharacter* Me = Cast<ALECharacter>(GetPawn()))
	{
		if (ULECharacterMovementComponent* Move = Me->GetLEMovement())
		{
			Move->SetSprintInput(false);
		}
	}
}

void ALECompanionAIController::CheckStuck(ALECharacter* Me, double Now)
{
	// Moving but not getting anywhere: an obstacle the nav mesh routes over (low wall, car, window): vault it like a
	// player would. Checked every 0.6 s.
	if (Now - StuckCheckTime < 0.6)
	{
		return;
	}
	const bool bMoving = GetMoveStatus() == EPathFollowingStatus::Moving;
	const float Moved = static_cast<float>(FVector::Dist2D(Me->GetActorLocation(), StuckCheckLocation));
	StuckCheckTime = Now;
	StuckCheckLocation = Me->GetActorLocation();
	if (bMoving && Moved < 60.f && Now - LastTraversalTry > 1.0)
	{
		LastTraversalTry = Now;
		if (ULEParkourComponent* Parkour = Me->GetParkour())
		{
			if (Parkour->TryTraversal())
			{
				return;
			}
		}
		Me->Jump(); // last resort: small hop over a kerb / debris
	}
}

void ALECompanionAIController::ThinkFollow(ALECharacter* Me, ALECharacter* Lead, bool bHurry)
{
	// Spot behind the leader (behind their movement when they run, behind their view when they stand), a bit to the
	// side so the teammate is visible in the corner of the eye and does not block a doorway behind them.
	const FVector LeadVel = Lead->GetVelocity();
	const FVector Back = LeadVel.Size2D() > 150.f ? -LeadVel.GetSafeNormal2D() : -Lead->GetActorForwardVector().GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Back) * FollowSideOffset;
	bool bOk = false;
	FVector Spot = ProjectToNav(Lead->GetActorLocation() + Back * FollowDistance + Side, bOk);
	if (!bOk)
	{
		Spot = Lead->GetActorLocation();
	}
	const float ToSpot = static_cast<float>(FVector::Dist2D(Me->GetActorLocation(), Spot));
	const float ToLead = static_cast<float>(FVector::Dist2D(Me->GetActorLocation(), Lead->GetActorLocation()));
	const ULECharacterMovementComponent* LeadMove = Lead->GetLEMovement();
	const bool bLeadFast = LeadMove && (LeadMove->IsSprinting() || LeadVel.Size2D() > 550.f);

	if (!bHurry && ToSpot < 150.f && ToLead < FollowDistance + 250.f && LeadVel.Size2D() < 100.f)
	{
		// Close and the leader stands: stop and look where they look.
		if (GetMoveStatus() == EPathFollowingStatus::Moving)
		{
			StopMoving();
		}
		SetFocalPoint(Lead->GetActorLocation() + Lead->GetActorForwardVector() * 1000.f);
		return;
	}
	MoveTowards(Spot, 60.f, bHurry || bLeadFast || ToSpot > SprintDistance);
}

ALECharacter* ALECompanionAIController::FindDowned(const ALECharacter* Me, ALECharacter* Lead) const
{
	if (Lead->IsDowned())
	{
		return Lead;
	}
	ALECharacter* Best = nullptr;
	double BestDist = MaxOrderDistance;
	for (TActorIterator<ALECharacter> It(GetWorld()); It; ++It)
	{
		const double Dist = FVector::Dist(It->GetActorLocation(), Me->GetActorLocation());
		if (*It != Me && It->IsDowned() && Me->IsFriendlyTo(*It) && Dist < BestDist)
		{
			Best = *It;
			BestDist = Dist;
		}
	}
	return Best;
}

void ALECompanionAIController::ThinkRevive(ALECharacter* Me, ALECharacter* Lead, double Now)
{
	ALECharacter* Who = Patient.Get();
	if (!Who || !Who->IsDowned())
	{
		SetOrder(ELECompanionOrder::Follow); // done (or somebody else was faster)
		return;
	}
	const FVector To = Who->GetActorLocation();
	const bool bNear = FVector::Dist(Me->GetActorLocation(), To) < Who->ReviveRange - 50.f || ArrivedTime >= 0.0;
	if (bNear && Who->StartReviveBy(Me))
	{
		if (ArrivedTime < 0.0)
		{
			ArrivedTime = Now;
			StopMoving();
			SetFocus(Who);
			Me->Crouch();
		}
		return;
	}
	if (ArrivedTime >= 0.0)
	{
		// They crawled off or it was knocked over: go after them again.
		ArrivedTime = -1.0;
		OrderTime = Now;
		Me->UnCrouch();
	}
	MoveTowards(To, 60.f, true);
	if (Now - OrderTime > 40.0)
	{
		SetOrder(ELECompanionOrder::Returning); // no way to them
	}
}

void ALECompanionAIController::Think()
{
	ALECharacter* Me = Cast<ALECharacter>(GetPawn());
	ALECharacter* Lead = Leader.Get();
	if (!Me || !Lead)
	{
		return;
	}
	if (Me->IsDowned() != bWasDown)
	{
		// Down: stays where it fell. Back up: starts over with following.
		bWasDown = Me->IsDowned();
		StopMoving();
		ClearFocus(EAIFocusPriority::Gameplay);
		SetOrder(ELECompanionOrder::Follow);
	}
	if (bWasDown)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	CheckStuck(Me, Now);
	const float ToTarget = static_cast<float>(FVector::Dist2D(Me->GetActorLocation(), OrderTarget));
	const float ToLead = static_cast<float>(FVector::Dist2D(Me->GetActorLocation(), Lead->GetActorLocation()));

	switch (Order)
	{
	case ELECompanionOrder::Follow:
		ThinkFollow(Me, Lead, false);
		break;

	case ELECompanionOrder::MoveHere:
	case ELECompanionOrder::Distract:
		if (ArrivedTime < 0.0)
		{
			// Arrived: close, or the path ended near the point (the projected point can sit beside an obstacle).
			const bool bPathDone = GetMoveStatus() == EPathFollowingStatus::Idle && Now - OrderTime > 0.5;
			if (ToTarget < 180.f || (bPathDone && ToTarget < 450.f))
			{
				ArrivedTime = Now;
				StopMoving();
				SetFocus(Lead);
			}
			else
			{
				MoveTowards(OrderTarget, 80.f, Order == ELECompanionOrder::Distract || ToTarget > SprintDistance);
				// A target it cannot reach (path blocked) does not keep it forever.
				if (Now - OrderTime > 25.0)
				{
					SetOrder(ELECompanionOrder::Returning);
				}
			}
		}
		else if (Order == ELECompanionOrder::Distract)
		{
			// Noise bursts: zombies within DistractNoiseRange come to this spot at chase speed.
			if (BurstsDone < DistractBursts && Now - ArrivedTime >= BurstsDone * 1.0)
			{
				ULEZombieStatics::ReportNoise(this, Me->GetActorLocation(), DistractNoiseRange, Me, TEXT("Distraction"));
				++BurstsDone;
			}
			else if (BurstsDone >= DistractBursts)
			{
				SetOrder(ELECompanionOrder::Returning); // and get out of there
			}
		}
		else if (Now - ArrivedTime > MoveHereWaitTime)
		{
			SetOrder(ELECompanionOrder::Returning);
		}
		break;

	case ELECompanionOrder::Hold:
		if (Now - OrderTime > HoldTime)
		{
			ClearFocus(EAIFocusPriority::Gameplay);
			SetOrder(ELECompanionOrder::Returning);
		}
		break;

	case ELECompanionOrder::Revive:
		ThinkRevive(Me, Lead, Now);
		break;

	case ELECompanionOrder::Regroup:
	case ELECompanionOrder::Returning:
		ThinkFollow(Me, Lead, true);
		if (ToLead < FollowDistance + 150.f)
		{
			SetOrder(ELECompanionOrder::Follow);
		}
		break;
	}
}
