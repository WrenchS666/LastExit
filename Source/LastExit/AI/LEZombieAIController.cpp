#include "AI/LEZombieAIController.h"

#include "AI/LEZombieCharacter.h"
#include "AI/LEZombieSubsystem.h"
#include "Core/LETypes.h"
#include "HAL/IConsoleManager.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISense_Hearing.h"
#include "Perception/AISense_Sight.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Player/LECharacter.h"
#include "Player/LEVitalsComponent.h"
#include "TimerManager.h"

static TAutoConsoleVariable<int32> CVarZombieDebug(
	TEXT("le.Zombies.Debug"), 0,
	TEXT("1: log zombie AI state changes."),
	ECVF_Cheat);

ALEZombieAIController::ALEZombieAIController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bWantsPlayerState = false;
	PrimaryActorTick.bCanEverTick = true; // path following / perception components need the controller ticking
	SetGenericTeamId(FGenericTeamId(ALEZombieCharacter::ZombieTeamId));

	Perception = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("Perception"));
	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("Sight"));
	SightConfig->SightRadius = SightRadius;
	SightConfig->LoseSightRadius = LoseSightRadius;
	SightConfig->PeripheralVisionAngleDegrees = SightHalfAngle;
	SightConfig->SetMaxAge(5.f);
	// A target seen a moment ago near where it was is still seen without a new trace.
	SightConfig->AutoSuccessRangeFromLastSeenLocation = 300.f;
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = false;

	HearingConfig = CreateDefaultSubobject<UAISenseConfig_Hearing>(TEXT("Hearing"));
	HearingConfig->HearingRange = HearingRange;
	HearingConfig->SetMaxAge(3.f);
	HearingConfig->DetectionByAffiliation.bDetectEnemies = true;
	HearingConfig->DetectionByAffiliation.bDetectNeutrals = true;
	HearingConfig->DetectionByAffiliation.bDetectFriendlies = false;

	Perception->ConfigureSense(*SightConfig);
	Perception->ConfigureSense(*HearingConfig);
	Perception->SetDominantSense(UAISense_Sight::StaticClass());
	SetPerceptionComponent(*Perception);
}

void ALEZombieAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	Zombie = Cast<ALEZombieCharacter>(InPawn);
	Perception->OnTargetPerceptionUpdated.AddUniqueDynamic(this, &ALEZombieAIController::HandlePerception);
	SetState(ELEZombieState::Idle);
	NextWanderTime = GetWorld()->GetTimeSeconds() + FMath::FRandRange(0.5f, 4.f);
	RestartThinkTimer();
}

void ALEZombieAIController::OnUnPossess()
{
	GetWorldTimerManager().ClearTimer(ThinkTimer);
	GetWorldTimerManager().ClearTimer(StaggerTimer);
	Super::OnUnPossess();
}

void ALEZombieAIController::RestartThinkTimer()
{
	// Random first delay spreads the thinking of many zombies over the frames.
	GetWorldTimerManager().SetTimer(ThinkTimer, this, &ALEZombieAIController::Think, ThinkInterval, true, FMath::FRandRange(0.02f, ThinkInterval));
}

void ALEZombieAIController::ApplyLOD(ELEZombieLOD LOD)
{
	CurrentLOD = LOD;
	static const float Intervals[4] = { 0.2f, 0.35f, 0.8f, 1.5f };
	const float NewInterval = Intervals[FMath::Clamp(static_cast<int32>(LOD), 0, 3)];
	if (!FMath::IsNearlyEqual(NewInterval, ThinkInterval))
	{
		ThinkInterval = NewInterval;
		RestartThinkTimer();
	}
	// Beyond ~50 m no player can be inside the 26 m sight radius: skip the sight queries, keep hearing.
	if (Perception)
	{
		Perception->SetSenseEnabled(UAISense_Sight::StaticClass(), LOD <= ELEZombieLOD::Mid);
	}
}

void ALEZombieAIController::ApplyBehavior(uint8 InFeedingVariant)
{
	ALEZombieCharacter* Me = Zombie.Get();
	if (!Me)
	{
		return;
	}
	FeedingVariant = InFeedingVariant;
	Me->SetIdleVariant(FeedingVariant);
	if (Me->GetBehavior() == ELEZombieBehavior::Investigator && HearingConfig)
	{
		HearingConfig->HearingRange = HearingRange * 1.5f;
		Perception->ConfigureSense(*HearingConfig);
		Perception->RequestStimuliListenerUpdate();
	}
	// Idlers and guards start at their post; wanderers start moving after a random pause.
	const double Now = GetWorld()->GetTimeSeconds();
	switch (Me->GetBehavior())
	{
	case ELEZombieBehavior::Idler: NextWanderTime = Now + FMath::FRandRange(8.f, 25.f); break;
	case ELEZombieBehavior::Guard: NextWanderTime = Now + FMath::FRandRange(5.f, 15.f); break;
	default: NextWanderTime = Now + FMath::FRandRange(0.5f, 6.f); break;
	}
}

ETeamAttitude::Type ALEZombieAIController::GetTeamAttitudeTowards(const AActor& Other) const
{
	// Zombies are hostile to every player and friendly to each other.
	if (Cast<ALEZombieCharacter>(&Other) || Cast<ALEZombieAIController>(&Other))
	{
		return ETeamAttitude::Friendly;
	}
	return Cast<ALECharacter>(&Other) ? ETeamAttitude::Hostile : ETeamAttitude::Neutral;
}

bool ALEZombieAIController::IsValidTarget(const AActor* Actor) const
{
	const ALECharacter* Player = Cast<ALECharacter>(Actor);
	return IsValid(Player) && !Player->IsDowned();
}

void ALEZombieAIController::HandlePerception(AActor* Actor, FAIStimulus Stimulus)
{
	if (!Zombie.IsValid() || Zombie->IsDead() || !IsValidTarget(Actor))
	{
		return;
	}
	const FAISenseID SightId = UAISense::GetSenseID<UAISense_Sight>();
	if (Stimulus.Type == SightId)
	{
		if (Stimulus.WasSuccessfullySensed())
		{
			LastSeenTime = GetWorld()->GetTimeSeconds();
			LastKnownLocation = Actor->GetActorLocation();
			// Switch target only to a clearly closer player than the current one.
			const AActor* Current = Target.Get();
			const bool bCloser = !Current || FVector::DistSquared(Actor->GetActorLocation(), Zombie->GetActorLocation())
				< FVector::DistSquared(Current->GetActorLocation(), Zombie->GetActorLocation()) * 0.6f;
			if (State != ELEZombieState::Chase && State != ELEZombieState::Attack)
			{
				StartChase(Actor, true);
			}
			else if (bCloser && Actor != Current)
			{
				Target = Actor;
				RequestMoveToActor(Actor);
			}
		}
		else if (Actor == Target.Get())
		{
			LastKnownLocation = Stimulus.StimulusLocation;
		}
	}
	else if (Stimulus.WasSuccessfullySensed() && State != ELEZombieState::Chase && State != ELEZombieState::Attack)
	{
		NoiseLocation = Stimulus.StimulusLocation;
		SetState(ELEZombieState::Investigate);
		Zombie->SetIdleVariant(0);
		RequestMoveToLocation(NoiseLocation, 120.f);
	}
}

void ALEZombieAIController::StartChase(AActor* NewTarget, bool bAlertOthers)
{
	ALEZombieCharacter* Me = Zombie.Get();
	if (!Me)
	{
		return;
	}
	Target = NewTarget;
	LastSeenTime = GetWorld()->GetTimeSeconds();
	LastKnownLocation = NewTarget->GetActorLocation();
	SetState(ELEZombieState::Chase);
	Me->SetIdleVariant(0);
	Me->SetChasing(true);
	if (!bHasScreamed && FMath::FRand() < 0.35f)
	{
		bHasScreamed = true;
		Me->PlayScream();
	}
	if (bAlertOthers)
	{
		if (const ULEZombieSubsystem* Sub = ULEZombieSubsystem::Get(this))
		{
			const FVector MyLocation = Me->GetActorLocation();
			for (const TWeakObjectPtr<ALEZombieCharacter>& Weak : Sub->GetZombies())
			{
				ALEZombieCharacter* Other = Weak.Get();
				if (Other && Other != Me && !Other->IsDead()
					&& FVector::DistSquared(Other->GetActorLocation(), MyLocation) < FMath::Square(AlertRadius))
				{
					if (ALEZombieAIController* OtherAI = Cast<ALEZombieAIController>(Other->GetController()))
					{
						OtherAI->NotifyAlerted(NewTarget, LastKnownLocation);
					}
				}
			}
		}
	}
	RequestMoveToActor(NewTarget);
}

void ALEZombieAIController::NotifyAlerted(AActor* NewTarget, const FVector& Location)
{
	if (!Zombie.IsValid() || Zombie->IsDead() || State == ELEZombieState::Chase || State == ELEZombieState::Attack || !IsValidTarget(NewTarget))
	{
		return;
	}
	bHasScreamed = true;
	StartChase(NewTarget, false);
	LastKnownLocation = Location;
}

void ALEZombieAIController::NotifyDamaged(AActor* Attacker)
{
	if (IsValidTarget(Attacker) && State != ELEZombieState::Attack && (State != ELEZombieState::Chase || Target.Get() != Attacker))
	{
		StartChase(Attacker, true);
	}
}

void ALEZombieAIController::NotifyStaggered(float Duration)
{
	if (UPathFollowingComponent* PF = GetPathFollowingComponent())
	{
		if (PF->GetStatus() == EPathFollowingStatus::Moving)
		{
			PauseMove(GetCurrentMoveRequestID());
		}
	}
	GetWorldTimerManager().SetTimer(StaggerTimer, this, &ALEZombieAIController::EndStagger, Duration, false);
}

void ALEZombieAIController::EndStagger()
{
	if (UPathFollowingComponent* PF = GetPathFollowingComponent())
	{
		if (PF->GetStatus() == EPathFollowingStatus::Paused)
		{
			ResumeMove(GetCurrentMoveRequestID());
		}
	}
}

bool ALEZombieAIController::CanSeeTarget() const
{
	const AActor* Current = Target.Get();
	if (!Current || !Perception)
	{
		return false;
	}
	FActorPerceptionBlueprintInfo Info;
	if (Perception->GetActorsPerception(const_cast<AActor*>(Current), Info))
	{
		const FAISenseID SightId = UAISense::GetSenseID<UAISense_Sight>();
		for (const FAIStimulus& Stimulus : Info.LastSensedStimuli)
		{
			if (Stimulus.Type == SightId && Stimulus.WasSuccessfullySensed() && !Stimulus.IsExpired())
			{
				return true;
			}
		}
	}
	return false;
}

void ALEZombieAIController::RequestMoveToActor(AActor* Goal)
{
	ALEZombieCharacter* Me = Zombie.Get();
	if (!Me || !Goal)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bSameGoal = MoveGoalActor.Get() == Goal
		&& (GetMoveStatus() != EPathFollowingStatus::Idle || Now - LastMoveRequestTime < 0.75); // back-off after a failed path
	if (bSameGoal)
	{
		// The path following component already re-paths when the goal actor moves.
		++FLEZombieCost::Get().PathRequestsSkipped;
		return;
	}
	Me->WakeForReplication();
	MoveGoalActor = Goal;
	MoveGoalLocation = FVector(FLT_MAX);
	LastMoveRequestTime = Now;
	++FLEZombieCost::Get().PathRequests;
	MoveToActor(Goal, Me->AttackRange * 0.5f, true, true, true, nullptr, true);
}

void ALEZombieAIController::RequestMoveToLocation(const FVector& Goal, float Acceptance)
{
	ALEZombieCharacter* Me = Zombie.Get();
	if (!Me)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bSameGoal = !MoveGoalActor.IsValid() && FVector::DistSquared(Goal, MoveGoalLocation) < FMath::Square(150.f)
		&& (GetMoveStatus() != EPathFollowingStatus::Idle || Now - LastMoveRequestTime < 0.75);
	if (bSameGoal)
	{
		++FLEZombieCost::Get().PathRequestsSkipped;
		return;
	}
	Me->WakeForReplication();
	MoveGoalActor.Reset();
	MoveGoalLocation = Goal;
	LastMoveRequestTime = Now;
	++FLEZombieCost::Get().PathRequests;
	MoveToLocation(Goal, Acceptance, true, true, true, true);
}

void ALEZombieAIController::MoveToRandomPoint(const FVector& Center, float Radius)
{
	if (const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		FNavLocation Point;
		if (Nav->GetRandomReachablePointInRadius(Center, Radius, Point))
		{
			RequestMoveToLocation(Point.Location, 80.f);
		}
	}
}

void ALEZombieAIController::SetState(ELEZombieState NewState)
{
	if (State != NewState && CVarZombieDebug.GetValueOnGameThread() > 0 && Zombie.IsValid())
	{
		UE_LOG(LogLastExitGame, Display, TEXT("[Server] %s: %s -> %s (target %s)"), *Zombie->GetName(),
			*UEnum::GetValueAsString(State), *UEnum::GetValueAsString(NewState), *GetNameSafe(Target.Get()));
	}
	if (State != NewState && Zombie.IsValid())
	{
		Zombie->WakeForReplication();
	}
	State = NewState;
	StateStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	StuckCheckTime = StateStartTime;
	StuckCheckLocation = Zombie.IsValid() ? Zombie->GetActorLocation() : FVector::ZeroVector;
}

void ALEZombieAIController::CheckStuck(ALEZombieCharacter* Me, double Now)
{
	// Moving for 5 s without covering 60 cm: give up this path (the next think picks a new goal).
	if (GetMoveStatus() != EPathFollowingStatus::Moving || Me->IsStaggered() || Me->IsAttacking())
	{
		StuckCheckTime = Now;
		StuckCheckLocation = Me->GetActorLocation();
		return;
	}
	if (Now - StuckCheckTime < 5.0)
	{
		return;
	}
	if (FVector::DistSquared2D(Me->GetActorLocation(), StuckCheckLocation) < FMath::Square(60.f))
	{
		++FLEZombieCost::Get().Unstucks;
		StopMovement();
		MoveGoalActor.Reset();
		MoveGoalLocation = FVector(FLT_MAX);
		if (CVarZombieDebug.GetValueOnGameThread() > 0)
		{
			UE_LOG(LogLastExitGame, Display, TEXT("[Server] %s stuck at %s, new goal"), *Me->GetName(), *Me->GetActorLocation().ToCompactString());
		}
	}
	StuckCheckTime = Now;
	StuckCheckLocation = Me->GetActorLocation();
}

void ALEZombieAIController::ThinkIdle(ALEZombieCharacter* Me, double Now)
{
	const FVector Home = Me->GetHomeLocation().IsZero() ? Me->GetActorLocation() : Me->GetHomeLocation();
	const float Leash = FMath::Max(Me->GetLeashRadius(), 300.f);
	const float FromHome = FVector::Dist2D(Me->GetActorLocation(), Home);
	switch (Me->GetBehavior())
	{
	case ELEZombieBehavior::Idler:
	case ELEZombieBehavior::Guard:
	{
		const bool bGuard = Me->GetBehavior() == ELEZombieBehavior::Guard;
		if (FromHome > (bGuard ? 350.f : 250.f))
		{
			// Back to the post after a chase / investigation.
			SetState(ELEZombieState::Wander);
			RequestMoveToLocation(Home, 80.f);
			break;
		}
		if (FeedingVariant != 0 && Me->GetIdleVariant() != FeedingVariant)
		{
			Me->SetIdleVariant(FeedingVariant); // kneels back down over its meal
		}
		if (Now >= NextWanderTime)
		{
			// Guards patrol a few metres around the post, idlers shuffle now and then (never in lock-step).
			NextWanderTime = Now + (bGuard ? FMath::FRandRange(8.f, 16.f) : FMath::FRandRange(15.f, 35.f));
			if (bGuard || FeedingVariant == 0)
			{
				SetState(ELEZombieState::Wander);
				Me->SetChasing(false);
				MoveToRandomPoint(Home, bGuard ? 500.f : 220.f);
			}
		}
		else if (Now - StateStartTime > 3.0)
		{
			Me->TrySleepForReplication();
		}
		break;
	}
	case ELEZombieBehavior::Group:
	{
		ALEZombieCharacter* Leader = Me->GetGroupLeader();
		if (Leader && Leader != Me && !Leader->IsDead())
		{
			if (FVector::Dist2D(Leader->GetActorLocation(), Me->GetActorLocation()) > 450.f)
			{
				SetState(ELEZombieState::Wander);
				Me->SetChasing(false);
				MoveToRandomPoint(Leader->GetActorLocation(), 260.f);
			}
			break;
		}
	}
	// no leader (or the leader itself): wander like a wanderer
	[[fallthrough]];
	case ELEZombieBehavior::Wanderer:
	case ELEZombieBehavior::Investigator:
	default:
		if (Now >= NextWanderTime)
		{
			SetState(ELEZombieState::Wander);
			Me->SetChasing(false);
			// Around home (not around the current spot): the zombie stays in its building / street.
			MoveToRandomPoint(FromHome > Leash ? Home : Me->GetActorLocation(), FMath::Min(WanderRadius, Leash));
		}
		break;
	}
}

void ALEZombieAIController::Think()
{
	ALEZombieCharacter* Me = Zombie.Get();
	UWorld* World = GetWorld();
	if (!Me || Me->IsDead() || !World)
	{
		return;
	}
	FLEZombieCost& Cost = FLEZombieCost::Get();
	FLEZombieCostScope Scope(Cost.ThinkSeconds);
	++Cost.Thinks;

	const double Now = World->GetTimeSeconds();
	const double InState = Now - StateStartTime;
	if (Me->IsStaggered())
	{
		return; // the reaction plays out; the state machine continues afterwards where it was
	}

	switch (State)
	{
	case ELEZombieState::Idle:
		ThinkIdle(Me, Now);
		break;

	case ELEZombieState::Wander:
	case ELEZombieState::Investigate:
		CheckStuck(Me, Now);
		if (GetMoveStatus() == EPathFollowingStatus::Idle || InState > 20.0)
		{
			SetState(ELEZombieState::Idle);
			const ELEZombieBehavior B = Me->GetBehavior();
			NextWanderTime = Now + (B == ELEZombieBehavior::Group ? FMath::FRandRange(1.f, 3.f)
				: B == ELEZombieBehavior::Investigator ? FMath::FRandRange(1.f, 4.f) : FMath::FRandRange(2.f, 7.f));
		}
		break;

	case ELEZombieState::Chase:
	case ELEZombieState::Attack:
	{
		AActor* Victim = Target.Get();
		if (!IsValidTarget(Victim))
		{
			Target.Reset();
			SetState(ELEZombieState::Search);
			Me->SetChasing(false);
			MoveToRandomPoint(LastKnownLocation, 600.f);
			break;
		}
		if (CanSeeTarget())
		{
			LastSeenTime = Now;
			LastKnownLocation = Victim->GetActorLocation();
		}
		else if (Now - LastSeenTime > LoseSightTime)
		{
			SetState(ELEZombieState::Search);
			Me->SetChasing(false);
			RequestMoveToLocation(LastKnownLocation, 100.f);
			break;
		}

		if (Me->IsAttacking())
		{
			break;
		}
		if (Me->IsInAttackRange(Victim))
		{
			StopMovement();
			MoveGoalActor.Reset();
			if (Me->TryAttack(Victim))
			{
				SetState(ELEZombieState::Attack);
			}
		}
		else
		{
			if (State == ELEZombieState::Attack)
			{
				SetState(ELEZombieState::Chase);
			}
			CheckStuck(Me, Now);
			// While the target is seen, follow it (one request, the path follows the actor); otherwise go to the
			// last known spot. A player standing where the nav mesh cannot reach (a roof they mantled onto)
			// leaves the zombie waiting below.
			if (Now - LastSeenTime < 0.6)
			{
				RequestMoveToActor(Victim);
			}
			else
			{
				RequestMoveToLocation(LastKnownLocation, 80.f);
			}
		}
		break;
	}

	case ELEZombieState::Search:
		if (InState > SearchDuration)
		{
			Target.Reset();
			SetState(ELEZombieState::Idle);
			NextWanderTime = Now + FMath::FRandRange(1.f, 4.f);
		}
		else if (GetMoveStatus() == EPathFollowingStatus::Idle)
		{
			MoveToRandomPoint(LastKnownLocation, 700.f);
		}
		break;
	}
}
