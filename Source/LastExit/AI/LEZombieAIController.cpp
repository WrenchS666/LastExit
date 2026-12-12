#include "AI/LEZombieAIController.h"

#include "AI/LEZombieCharacter.h"
#include "Core/LETypes.h"
#include "EngineUtils.h"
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
	SetGenericTeamId(FGenericTeamId(ALEZombieCharacter::ZombieTeamId));

	Perception = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("Perception"));
	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("Sight"));
	SightConfig->SightRadius = SightRadius;
	SightConfig->LoseSightRadius = LoseSightRadius;
	SightConfig->PeripheralVisionAngleDegrees = SightHalfAngle;
	SightConfig->SetMaxAge(5.f);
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
	// Spread the thinking of many zombies over the frame budget.
	GetWorldTimerManager().SetTimer(ThinkTimer, this, &ALEZombieAIController::Think, 0.2f, true, FMath::FRandRange(0.05f, 0.25f));
}

void ALEZombieAIController::OnUnPossess()
{
	GetWorldTimerManager().ClearTimer(ThinkTimer);
	Super::OnUnPossess();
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
	if (!IsValid(Player))
	{
		return false;
	}
	const ULEVitalsComponent* Vitals = Player->FindComponentByClass<ULEVitalsComponent>();
	return !Vitals || Vitals->GetHealth() > 0.f;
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
			// Switch target only to a closer player than the current one.
			const AActor* Current = Target.Get();
			const bool bCloser = !Current || FVector::DistSquared(Actor->GetActorLocation(), Zombie->GetActorLocation())
				< FVector::DistSquared(Current->GetActorLocation(), Zombie->GetActorLocation()) * 0.6f;
			if (State != ELEZombieState::Chase && State != ELEZombieState::Attack)
			{
				StartChase(Actor, true);
			}
			else if (bCloser)
			{
				Target = Actor;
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
		MoveToLocation(NoiseLocation, 120.f, true, true, true, false);
	}
}

void ALEZombieAIController::StartChase(AActor* NewTarget, bool bAlertOthers)
{
	Target = NewTarget;
	LastSeenTime = GetWorld()->GetTimeSeconds();
	LastKnownLocation = NewTarget->GetActorLocation();
	SetState(ELEZombieState::Chase);
	Zombie->SetChasing(true);
	if (!bHasScreamed && FMath::FRand() < 0.35f)
	{
		bHasScreamed = true;
		Zombie->PlayScream();
	}
	if (bAlertOthers)
	{
		for (TActorIterator<ALEZombieCharacter> It(GetWorld()); It; ++It)
		{
			ALEZombieCharacter* Other = *It;
			if (Other != Zombie.Get() && !Other->IsDead()
				&& FVector::DistSquared(Other->GetActorLocation(), Zombie->GetActorLocation()) < FMath::Square(AlertRadius))
			{
				if (ALEZombieAIController* OtherAI = Cast<ALEZombieAIController>(Other->GetController()))
				{
					OtherAI->NotifyAlerted(NewTarget, LastKnownLocation);
				}
			}
		}
	}
	MoveToActor(NewTarget, Zombie->AttackRange * 0.5f, true, true, true, nullptr, true);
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
	if (IsValidTarget(Attacker) && State != ELEZombieState::Attack)
	{
		StartChase(Attacker, true);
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

void ALEZombieAIController::MoveToRandomPoint(const FVector& Center, float Radius)
{
	if (const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		FNavLocation Point;
		if (Nav->GetRandomReachablePointInRadius(Center, Radius, Point))
		{
			MoveToLocation(Point.Location, 80.f, true, true, true, false);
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
	State = NewState;
	StateStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
}

void ALEZombieAIController::Think()
{
	ALEZombieCharacter* Me = Zombie.Get();
	UWorld* World = GetWorld();
	if (!Me || Me->IsDead() || !World)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	const double InState = Now - StateStartTime;

	switch (State)
	{
	case ELEZombieState::Idle:
		if (Now >= NextWanderTime)
		{
			SetState(ELEZombieState::Wander);
			Me->SetChasing(false);
			MoveToRandomPoint(Me->GetActorLocation(), WanderRadius);
		}
		break;

	case ELEZombieState::Wander:
	case ELEZombieState::Investigate:
		if (GetMoveStatus() == EPathFollowingStatus::Idle || InState > 20.0)
		{
			SetState(ELEZombieState::Idle);
			NextWanderTime = Now + FMath::FRandRange(2.f, 7.f);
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
			MoveToLocation(LastKnownLocation, 100.f, true, true, true, false);
			break;
		}

		if (Me->IsAttacking())
		{
			break;
		}
		if (Me->IsInAttackRange(Victim))
		{
			StopMovement();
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
			// Keep pathing: towards the player while seen, to the last known spot otherwise. A player standing on
			// something the nav mesh cannot reach (a roof they mantled onto) leaves the zombie waiting below.
			if (GetMoveStatus() == EPathFollowingStatus::Idle || InState > 1.0)
			{
				if (Now - LastSeenTime < 0.5)
				{
					MoveToActor(Victim, Me->AttackRange * 0.5f, true, true, true, nullptr, true);
				}
				else
				{
					MoveToLocation(LastKnownLocation, 80.f, true, true, true, true);
				}
				StateStartTime = Now;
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
