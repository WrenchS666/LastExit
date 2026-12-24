#include "AI/LEZombieAIController.h"

#include "Core/LESessionSubsystem.h"
#include "AI/LEZombieCharacter.h"
#include "AI/LEZombieSubsystem.h"
#include "Core/LETypes.h"
#include "HAL/IConsoleManager.h"
#include "Navigation/CrowdFollowingComponent.h"
#include "NavigationSystem.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Navigation/PathFollowingComponent.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AIPerceptionSystem.h"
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

static TAutoConsoleVariable<int32> CVarZombieMaxAttackers(
	TEXT("le.Zombies.MaxAttackers"), 2,
	TEXT("Zombies allowed to engage one player at the same time; the others hold a ring around them."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarZombieMaxChasers(
	TEXT("le.Zombies.MaxChasers"), 5,
	TEXT("How many zombies may be after one player at the same time; the others notice but do not join."),
	ECVF_Cheat);

static TAutoConsoleVariable<int32> CVarZombieCrowd(
	TEXT("le.Zombies.Crowd"), 1,
	TEXT("1: zombies steer with the Detour crowd (near / mid LOD), 0: crowd simulation off (profiling A/B)."),
	ECVF_Default);

ALEZombieAIController::ALEZombieAIController(const FObjectInitializer& ObjectInitializer)
	// Detour crowd instead of RVO: zombies steer around each other along the path, a crowd flows down a street
	// instead of jamming in a doorway, and the separation keeps them from merging into one blob.
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UCrowdFollowingComponent>(TEXT("PathFollowingComponent")))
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
	// The fog differs from map to map, and they see no better than the players.
	const float Sight = LEMaps::Of(GetWorld()).ZombieSight;
	if (SightConfig && Perception && !FMath::IsNearlyEqual(SightConfig->SightRadius, Sight))
	{
		SightConfig->SightRadius = Sight;
		SightConfig->LoseSightRadius = Sight * 1.4f;
		Perception->ConfigureSense(*SightConfig);
	}
	if (UCrowdFollowingComponent* Crowd = Cast<UCrowdFollowingComponent>(GetPathFollowingComponent()))
	{
		Crowd->SetCrowdSeparation(true, false);
		Crowd->SetCrowdSeparationWeight(2.f, false);
		Crowd->SetCrowdCollisionQueryRange(450.f, false);
		Crowd->SetCrowdPathOptimizationRange(1200.f, false);
		Crowd->SetCrowdAvoidanceQuality(ECrowdAvoidanceQuality::Medium, false);
		Crowd->SetCrowdAnticipateTurns(true, true);
	}
	Zombie = Cast<ALEZombieCharacter>(InPawn);
	Perception->OnTargetPerceptionUpdated.AddUniqueDynamic(this, &ALEZombieAIController::HandlePerception);
	SetState(ELEZombieState::Idle);
	NextWanderTime = GetWorld()->GetTimeSeconds() + FMath::FRandRange(0.5f, 4.f);
	RestartThinkTimer();
}

void ALEZombieAIController::OnUnPossess()
{
	ReleaseSlot();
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
	// Far away nobody sees the steering: far zombies are only obstacles for the crowd (cheaper simulation).
	ApplyCrowdState();
}

void ALEZombieAIController::ApplyCrowdState()
{
	UCrowdFollowingComponent* Crowd = Cast<UCrowdFollowingComponent>(GetPathFollowingComponent());
	if (!Crowd)
	{
		return;
	}
	const int32 Mode = CVarZombieCrowd.GetValueOnGameThread();
	const ECrowdSimulationState Wanted = Mode == 0 ? ECrowdSimulationState::ObstacleOnly
		: (CurrentLOD <= ELEZombieLOD::Mid ? ECrowdSimulationState::Enabled : ECrowdSimulationState::ObstacleOnly);
	if (Wanted != AppliedCrowdState)
	{
		AppliedCrowdState = Wanted;
		Crowd->SetCrowdSimulationState(Wanted);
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

bool ALEZombieAIController::MayChase(const AActor* Player) const
{
	const ALEZombieCharacter* Me = Zombie.Get();
	const UWorld* World = GetWorld();
	if (!Me || !World || !Player)
	{
		return false;
	}
	const double Now = World->GetTimeSeconds();
	const float Dist = static_cast<float>(FVector::Dist2D(Player->GetActorLocation(), Me->GetActorLocation()));
	const float Up = static_cast<float>(FMath::Abs(Player->GetActorLocation().Z - Me->GetActorLocation().Z));
	if (Now < DazedUntil && Dist > DazedSightRange)
	{
		return false;
	}
	if (Now < IgnoreUntil && IgnoredPlayer.Get() == Player && (Up > 180.f || Dist > 600.f))
	{
		return false;
	}
	if (Dist < 350.f && Up < 150.f)
	{
		return true; // bumping into one always wakes it
	}
	if (Me->IsHordeMember())
	{
		return true;
	}
	int32 After = 0;
	if (const ULEZombieSubsystem* Sub = ULEZombieSubsystem::Get(this))
	{
		for (const TWeakObjectPtr<ALEZombieCharacter>& Weak : Sub->GetZombies())
		{
			const ALEZombieCharacter* Other = Weak.Get();
			const ALEZombieAIController* AI = Other && Other != Me && !Other->IsDead() ? Cast<ALEZombieAIController>(Other->GetController()) : nullptr;
			After += AI && AI->Target.Get() == Player && (AI->State == ELEZombieState::Chase || AI->State == ELEZombieState::Attack) ? 1 : 0;
		}
	}
	return After < FMath::Max(1, CVarZombieMaxChasers.GetValueOnGameThread());
}

void ALEZombieAIController::HandlePerception(AActor* Actor, FAIStimulus Stimulus)
{
	if (CVarZombieDebug.GetValueOnGameThread() > 0 && Zombie.IsValid())
	{
		UE_LOG(LogLastExitGame, Display, TEXT("[Server] %s perceived %s: sense %s tag %s sensed %d valid target %d"), *Zombie->GetName(), *GetNameSafe(Actor),
			*GetNameSafe(UAIPerceptionSystem::GetSenseClassForStimulus(this, Stimulus).Get()), *Stimulus.Tag.ToString(),
			Stimulus.WasSuccessfullySensed() ? 1 : 0, IsValidTarget(Actor) ? 1 : 0);
	}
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
				if (MayChase(Actor))
				{
					StartChase(Actor, true);
				}
				else if (State == ELEZombieState::Idle)
				{
					Zombie->FaceTowards(Actor); // watches, does not join
				}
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
		if (GetWorld()->GetTimeSeconds() < DazedUntil || Zombie->IsKnockedDown() || !MayChase(Actor))
		{
			return; // enough of them are on the way already
		}
		NoiseLocation = Stimulus.StimulusLocation;
		SetState(ELEZombieState::Investigate);
		Zombie->SetIdleVariant(0);
		// Gunshots / explosions draw zombies at chase speed; footsteps and landings at a curious walk.
		const bool bShot = Stimulus.Tag == TEXT("Gunshot") || Stimulus.Tag == TEXT("Explosion");
		// "Distraction" (an AI teammate banging on something): loud, but the zombies go for the spot, not the source.
		const bool bLoud = bShot || Stimulus.Tag == TEXT("Distraction");
		LastNoiseTag = Stimulus.Tag;
		// A shot close by gives the shooter away: chase them directly (sight takes over once they are seen).
		if (bShot && FVector::Dist(Stimulus.StimulusLocation, Zombie->GetActorLocation()) < CloseShotRadius)
		{
			StartChase(Actor, false);
			return;
		}
		Zombie->SetChasing(bLoud && !bShot); // towards a shot they come walking: time to be somewhere else
		// Noises from roofs / balconies: walk to the closest reachable spot (below it), not to an unreachable point
		// that would end the investigation at once.
		if (const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
		{
			FNavLocation Point;
			if (Nav->ProjectPointToNavigation(NoiseLocation, Point, FVector(400.f, 400.f, 1500.f)))
			{
				NoiseLocation = Point.Location;
			}
		}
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
	UnreachableSince = -1.0;
	if (!bHasScreamed && FMath::FRand() < 0.35f)
	{
		bHasScreamed = true;
		Me->PlayScream();
	}
	else if (bAlertOthers)
	{
		Me->PlayAlert(); // a short jolt towards the player instead of standing through a scream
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
	if (!Zombie.IsValid() || Zombie->IsDead() || State == ELEZombieState::Chase || State == ELEZombieState::Attack || !IsValidTarget(NewTarget)
		|| Zombie->IsKnockedDown() || !MayChase(NewTarget))
	{
		return;
	}
	bHasScreamed = true;
	StartChase(NewTarget, false);
	LastKnownLocation = Location;
}

void ALEZombieAIController::ReleaseSlot()
{
	if (bHasSlot && SlotTarget.IsValid())
	{
		if (ULEZombieSubsystem* Sub = ULEZombieSubsystem::Get(this))
		{
			Sub->ReleaseAttackSlot(SlotTarget.Get(), Zombie.Get());
		}
	}
	bHasSlot = false;
	SlotTarget.Reset();
}

void ALEZombieAIController::CheckPlayerCollisions(ALEZombieCharacter* Me)
{
	// Players running or sliding into the zombie (server). Few players: a plain loop is cheaper than any query.
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ALECharacter* Player = It->IsValid() ? Cast<ALECharacter>((*It)->GetPawn()) : nullptr;
		if (Player && FVector::DistSquared(Player->GetActorLocation(), Me->GetActorLocation()) < FMath::Square(130.f))
		{
			if (Me->HandlePlayerCollision(Player))
			{
				if (IsValidTarget(Player) && State != ELEZombieState::Chase && State != ELEZombieState::Attack)
				{
					StartChase(Player, false);
				}
				return;
			}
		}
	}
}

bool ALEZombieAIController::IsTargetUnreachable(const AActor* Victim) const
{
	// The path ends short of the player and the player is above: on a roof / container / ledge zombies cannot climb.
	const UPathFollowingComponent* PF = GetPathFollowingComponent();
	const FNavPathSharedPtr Path = PF ? PF->GetPath() : nullptr;
	if (!Path.IsValid() || !Path->IsValid() || !Victim)
	{
		return false;
	}
	const FVector End = Path->GetEndLocation();
	return Path->IsPartial() && FVector::Dist2D(End, Victim->GetActorLocation()) > 150.f
		? true : (Victim->GetActorLocation().Z - End.Z > 220.f && FVector::Dist2D(End, Victim->GetActorLocation()) < 400.f);
}

void ALEZombieAIController::ThinkChase(ALEZombieCharacter* Me, AActor* Victim, double Now)
{
	const FVector MyLocation = Me->GetActorLocation();
	const FVector TargetLocation = Victim->GetActorLocation();
	const float Dist = static_cast<float>(FVector::Dist2D(MyLocation, TargetLocation));
	const float StartRange = Me->GetAttackStartRange();
	ULEZombieSubsystem* Sub = ULEZombieSubsystem::Get(this);

	// Melee slots: within 6 m a zombie needs one of the few slots on this player to go in; without one it holds a
	// ring at 3-4.5 m (keeps the pressure, leaves gaps to slip through, does not wall off a corridor).
	const float EngageDistance = 600.f;
	if (Dist < EngageDistance && Sub)
	{
		const bool bClaimed = Sub->ClaimAttackSlot(Victim, Me, FMath::Max(1, CVarZombieMaxAttackers.GetValueOnGameThread() + (Me->IsHordeMember() ? 1 : 0)), 900.f);
		if (bClaimed && !bHasSlot)
		{
			bHasSlot = true;
			SlotTarget = Victim;
		}
		else if (!bClaimed)
		{
			bHasSlot = false;
			SlotTarget.Reset();
		}
	}
	else if (bHasSlot && Dist > 900.f)
	{
		ReleaseSlot();
	}

	if (Me->IsAttacking())
	{
		// Wind-up: walkers keep shuffling in (slowly, see ALEZombieCharacter::ApplyMovementSpeeds); runners stop and lunge.
		if (Me->GetAttackPhase() == 1 && Me->GetZombieType() == ELEZombieType::Walker && Dist > 110.f)
		{
			RequestMoveToActor(Victim);
		}
		else if (GetMoveStatus() == EPathFollowingStatus::Moving)
		{
			StopMovement(); // path following stops; the movement component brakes the body (no snap)
			MoveGoalActor.Reset();
		}
		return;
	}
	if (State == ELEZombieState::Attack)
	{
		SetState(ELEZombieState::Chase);
	}

	if (Dist <= StartRange && (bHasSlot || Dist < 120.f))
	{
		Me->FaceTowards(Victim);
		if (Me->TryAttack(Victim))
		{
			SetState(ELEZombieState::Attack);
			return;
		}
		if (Dist < 110.f)
		{
			// Too close to keep walking into the player: stand, face them and wait for the cooldown.
			if (GetMoveStatus() == EPathFollowingStatus::Moving)
			{
				StopMovement();
				MoveGoalActor.Reset();
			}
			return;
		}
	}

	CheckStuck(Me, Now);
	Me->SetChasing(Dist > EngageDistance || bHasSlot || Dist < 120.f); // the ones waiting their turn walk
	if (Dist < EngageDistance && !bHasSlot)
	{
		// Not its turn: it walks up to about 4 m and stands there watching. No circling, no backing off: whoever is
		// nearer simply waits where it is, and steps in when a slot gets free.
		const float Hold = 340.f + static_cast<float>(GetUniqueID() % 5) * 35.f;
		if (Dist > Hold + 60.f)
		{
			RequestMoveToActor(Victim);
		}
		else
		{
			if (GetMoveStatus() == EPathFollowingStatus::Moving)
			{
				StopMovement();
				MoveGoalActor.Reset();
			}
			Me->FaceTowards(Victim);
		}
		return;
	}

	// While the target is seen, follow it (one request, the path follows the actor); otherwise go to the last
	// known spot.
	if (Now - LastSeenTime < 0.6)
	{
		RequestMoveToActor(Victim);
	}
	else
	{
		RequestMoveToLocation(LastKnownLocation, 80.f);
	}

	// A player on a roof the nav mesh cannot reach: wait below looking up for a while, then give up (search) so
	// climbing stays a real escape instead of a siege.
	if (IsTargetUnreachable(Victim))
	{
		if (UnreachableSince < 0.0)
		{
			UnreachableSince = Now;
		}
		if (GetMoveStatus() != EPathFollowingStatus::Moving || FVector::Dist2D(MyLocation, TargetLocation) < 500.f)
		{
			Me->FaceTowards(Victim);
		}
		if (Now - UnreachableSince > UnreachableGiveUpTime)
		{
			ReleaseSlot();
			IgnoredPlayer = Victim;
			IgnoreUntil = Now + UnreachableIgnoreTime;
			Target.Reset();
			LastKnownLocation = MyLocation;
			SetState(ELEZombieState::Search);
			Me->SetChasing(false);
			MoveToRandomPoint(MyLocation, 900.f);
		}
	}
	else
	{
		UnreachableSince = -1.0;
	}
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

void ALEZombieAIController::NotifyStunned(float Duration)
{
	ReleaseSlot();
	StopMovement();
	MoveGoalActor.Reset();
	MoveGoalLocation = FVector(FLT_MAX);
	Target.Reset();
	DazedUntil = GetWorld()->GetTimeSeconds() + Duration + 6.0;
	if (Zombie.IsValid())
	{
		LastKnownLocation = Zombie->GetActorLocation();
		Zombie->SetChasing(false);
	}
	SetState(ELEZombieState::Search);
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
	ApplyCrowdState();
	if (CurrentLOD == ELEZombieLOD::Near)
	{
		CheckPlayerCollisions(Me);
	}
	if (Me->IsStaggered() || Me->IsKnockedDown())
	{
		return; // the reaction plays out; the state machine continues afterwards where it was
	}
	if (State != ELEZombieState::Chase && State != ELEZombieState::Attack && CurrentLOD <= ELEZombieLOD::Mid && Perception)
	{
		// Perception only reports changes. A player who was in view all along (this zombie was dazed, or enough others were
		// after them) has to be looked at again.
		TArray<AActor*> Seen;
		Perception->GetCurrentlyPerceivedActors(UAISense_Sight::StaticClass(), Seen);
		for (AActor* Actor : Seen)
		{
			if (IsValidTarget(Actor) && MayChase(Actor))
			{
				StartChase(Actor, true);
				return;
			}
		}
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
			Me->SetChasing(false);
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
			ReleaseSlot();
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
			ReleaseSlot();
			SetState(ELEZombieState::Search);
			Me->SetChasing(false);
			RequestMoveToLocation(LastKnownLocation, 100.f);
			break;
		}

		ThinkChase(Me, Victim, Now);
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
