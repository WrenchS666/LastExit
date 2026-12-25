#include "AI/LEZombieSubsystem.h"

#include "AI/LEHordeDirector.h"
#include "AI/LEZombieAIController.h"
#include "Perception/AISense_Hearing.h"
#include "AI/LEZombieCharacter.h"
#include "AI/LEZombieSpawnZone.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/LETypes.h"
#include "Engine/DamageEvents.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "GameFramework/DamageType.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

static TAutoConsoleVariable<int32> CVarZombiePerfLog(
	TEXT("le.Zombies.PerfLog"), 0,
	TEXT("1: every 5 s each world logs '[LE Perf]' frame time, zombie count, AI cost, net traffic and memory."),
	ECVF_Default);

static TAutoConsoleVariable<float> CVarZombieShadowDistance(
	TEXT("le.Zombies.ShadowDistance"), 3500.f,
	TEXT("Client: zombies further than this from the camera cast no dynamic shadow."),
	ECVF_Scalability);

static TAutoConsoleVariable<float> CVarZombieDrawDistance(
	TEXT("le.Zombies.DrawDistance"), 12000.f,
	TEXT("Client: zombie meshes are culled beyond this distance."),
	ECVF_Scalability);

FLEZombieCost& FLEZombieCost::Get()
{
	static FLEZombieCost Cost;
	return Cost;
}

static UWorld* FindPerfServerWorld()
{
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		UWorld* World = Context.World();
		if (World && World->IsGameWorld() && World->GetNetMode() < NM_Client)
		{
			return World;
		}
	}
	return nullptr;
}

static TAutoConsoleVariable<int32> CVarZombiePerfRunAuto(
	TEXT("le.Zombies.PerfRunAuto"), 0,
	TEXT("Server: N > 0 starts le.Zombies.PerfRun (default stages) once N players are in the game and the nav mesh is ready "
		 "(standalone load tests: pass it with -ExecCmds)."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarZombiePerfQuit(
	TEXT("le.Zombies.PerfQuitWhenDone"), 0,
	TEXT("1: the server quits when le.Zombies.PerfRun has finished."),
	ECVF_Default);

static FAutoConsoleCommand CmdZombiesPerfRun(
	TEXT("le.Zombies.PerfRun"),
	TEXT("le.Zombies.PerfRun [count ...]: server load test. For each count (default 8 16 24 32, then 48 with extraction) the "
		 "players gather in the plaza street, that many zombies attack them (players take no damage), and after a warm-up "
		 "every world logs a '[LE PerfStage]' line."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		UWorld* World = FindPerfServerWorld();
		ULEZombieSubsystem* Sub = World ? World->GetSubsystem<ULEZombieSubsystem>() : nullptr;
		if (!Sub)
		{
			UE_LOG(LogLastExitGame, Warning, TEXT("le.Zombies.PerfRun: no server world."));
			return;
		}
		TArray<int32> Counts;
		for (const FString& A : Args)
		{
			Counts.Add(FCString::Atoi(*A));
		}
		if (Counts.Num() == 0)
		{
			Counts = { 8, 16, 24, 32, -48 }; // negative: with extraction pressure
		}
		Sub->StartPerfRun(Counts, 8.f, 15.f);
	}),
	ECVF_Cheat);

ULEZombieSubsystem* ULEZombieSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<ULEZombieSubsystem>() : nullptr;
}

bool ULEZombieSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

TStatId ULEZombieSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULEZombieSubsystem, STATGROUP_Tickables);
}

void ULEZombieSubsystem::Register(ALEZombieCharacter* Zombie)
{
	Zombies.AddUnique(Zombie);
}

void ULEZombieSubsystem::Unregister(ALEZombieCharacter* Zombie)
{
	Zombies.RemoveSwap(Zombie);
}

bool ULEZombieSubsystem::ClaimAttackSlot(AActor* Target, ALEZombieCharacter* Zombie, int32 MaxSlots, float KeepDistance)
{
	if (!Target || !Zombie)
	{
		return false;
	}
	TArray<TWeakObjectPtr<ALEZombieCharacter>>& Holders = AttackSlots.FindOrAdd(Target);
	const FVector TargetLocation = Target->GetActorLocation();
	Holders.RemoveAll([&](const TWeakObjectPtr<ALEZombieCharacter>& Weak)
	{
		const ALEZombieCharacter* Z = Weak.Get();
		const ALEZombieAIController* AI = Z ? Cast<ALEZombieAIController>(Z->GetController()) : nullptr;
		return !Z || Z->IsDead() || !AI || AI->GetTarget() != Target
			|| FVector::DistSquared2D(Z->GetActorLocation(), TargetLocation) > FMath::Square(KeepDistance);
	});
	if (Holders.Contains(Zombie))
	{
		return true;
	}
	if (Holders.Num() < MaxSlots)
	{
		Holders.Add(Zombie);
		return true;
	}
	// A clearly closer zombie takes over from the farthest holder (it would otherwise wait in front of it).
	const float MyDist = FVector::Dist2D(Zombie->GetActorLocation(), TargetLocation);
	int32 Farthest = INDEX_NONE;
	float FarthestDist = MyDist + 200.f;
	for (int32 i = 0; i < Holders.Num(); ++i)
	{
		const ALEZombieCharacter* Z = Holders[i].Get();
		const float D = FVector::Dist2D(Z->GetActorLocation(), TargetLocation);
		if (D > FarthestDist && !Z->IsAttacking())
		{
			FarthestDist = D;
			Farthest = i;
		}
	}
	if (Farthest != INDEX_NONE)
	{
		Holders[Farthest] = Zombie;
		return true;
	}
	return false;
}

void ULEZombieSubsystem::ReleaseAttackSlot(AActor* Target, ALEZombieCharacter* Zombie)
{
	if (TArray<TWeakObjectPtr<ALEZombieCharacter>>* Holders = AttackSlots.Find(Target))
	{
		Holders->Remove(Zombie);
		if (Holders->Num() == 0)
		{
			AttackSlots.Remove(Target);
		}
	}
}

int32 ULEZombieSubsystem::CountAttackSlots(AActor* Target) const
{
	const TArray<TWeakObjectPtr<ALEZombieCharacter>>* Holders = AttackSlots.Find(Target);
	return Holders ? Holders->Num() : 0;
}

static TAutoConsoleVariable<int32> CVarMaxRagdolls(
	TEXT("le.Zombies.MaxRagdolls"), 12,
	TEXT("Zombies that may be falling or lying as physics at once (server); more than that fall by their clips."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarMaxCorpses(
	TEXT("le.Zombies.MaxCorpses"), 16,
	TEXT("Dead zombies that may lie about (server); the oldest go first."),
	ECVF_Default);

#if !UE_BUILD_SHIPPING
static FAutoConsoleCommandWithWorldAndArgs CmdZombieBodies(
	TEXT("le.Zombies.Bodies"),
	TEXT("Logs where every zombie's body is on this machine, to compare two of them: le.Zombies.Bodies [every seconds] [times]."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const ULEZombieSubsystem* Sub = ULEZombieSubsystem::Get(World);
		if (!Sub)
		{
			return;
		}
		auto Dump = [](const ULEZombieSubsystem* From)
		{
			FString Line;
			for (const TWeakObjectPtr<ALEZombieCharacter>& Z : From->GetZombies())
			{
				if (Z.IsValid())
				{
					const FVector B = Z->GetBodyLocation(), A = Z->GetActorLocation();
					Line += FString::Printf(TEXT(" %d:%s:%.0f,%.0f,%.0f:%.0f"), Z->GetVariantSeed(), Z->IsDead() ? TEXT("dead") : Z->IsLimp() ? TEXT("down") : TEXT("up"), B.X, B.Y, B.Z, FVector::Dist2D(A, B));
				}
			}
			UE_LOG(LogLastExitGame, Display, TEXT("[Bodies] %.2f physics %d corpses %d |%s"), (FDateTime::UtcNow() - FDateTime(2026, 1, 1)).GetTotalSeconds(), From->CountBodies().X, From->CountBodies().Y, *Line);
		};
		Dump(Sub);
		if (Args.Num() > 1)
		{
			TSharedRef<int32> Left = MakeShared<int32>(FCString::Atoi(*Args[1]));
			TSharedRef<FTimerHandle> Handle = MakeShared<FTimerHandle>();
			TWeakObjectPtr<const ULEZombieSubsystem> Weak(Sub);
			World->GetTimerManager().SetTimer(*Handle, FTimerDelegate::CreateLambda([Dump, Left, Handle, Weak]()
			{
				if (Weak.IsValid())
				{
					Dump(Weak.Get());
					if (--*Left <= 0) { Weak->GetWorld()->GetTimerManager().ClearTimer(*Handle); }
				}
			}), FMath::Max(0.1f, FCString::Atof(*Args[0])), true);
		}
	}), ECVF_Cheat);
#endif

FIntPoint ULEZombieSubsystem::CountBodies() const
{
	FIntPoint Out(0, 0);
	for (const TWeakObjectPtr<ALEZombieCharacter>& Z : Zombies)
	{
		if (Z.IsValid())
		{
			Out.X += Z->IsLimp() && !Z->GetFlesh()->IsStill() ? 1 : 0;
			Out.Y += Z->IsDead() ? 1 : 0;
		}
	}
	return Out;
}

bool ULEZombieSubsystem::MayFall() const
{
	return CountBodies().X < CVarMaxRagdolls.GetValueOnGameThread();
}

void ULEZombieSubsystem::LimitCorpses()
{
	ALEZombieCharacter* Oldest = nullptr;
	int32 Count = 0;
	for (const TWeakObjectPtr<ALEZombieCharacter>& Z : Zombies)
	{
		if (Z.IsValid() && Z->IsDead())
		{
			++Count;
			Oldest = !Oldest || Z->GetDiedAt() < Oldest->GetDiedAt() ? Z.Get() : Oldest;
		}
	}
	if (Oldest && Count > CVarMaxCorpses.GetValueOnGameThread())
	{
		Oldest->Destroy();
	}
}

int32 ULEZombieSubsystem::CountAlive() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<ALEZombieCharacter>& Z : Zombies)
	{
		Count += (Z.IsValid() && !Z->IsDead()) ? 1 : 0;
	}
	return Count;
}

void ULEZombieSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown)
	{
		return;
	}
	const int32 Alive = CountAlive();
	SampleWindow(Capture, DeltaTime, Alive);
	SampleWindow(Periodic, DeltaTime, Alive);

	if (World->GetNetMode() != NM_DedicatedServer)
	{
		VisualAccumulator += DeltaTime;
		if (VisualAccumulator >= 0.25f)
		{
			VisualAccumulator = 0.f;
			UpdateVisualLOD();
		}
	}

	// Standalone load test: start once enough players have joined and the director's nav mesh is ready.
	const int32 AutoPlayers = CVarZombiePerfRunAuto.GetValueOnGameThread();
	if (AutoPlayers > 0 && RunStage < 0 && !bAutoRunDone && World->GetNetMode() == NM_ListenServer)
	{
		ALEHordeDirector* Director = nullptr;
		for (TActorIterator<ALEHordeDirector> It(World); It; ++It)
		{
			Director = *It;
			break;
		}
		if (Director && Director->IsNavReady() && World->GetNumPlayerControllers() >= AutoPlayers)
		{
			AutoRunWait += DeltaTime;
			if (AutoRunWait > 10.f)
			{
				bAutoRunDone = true;
				StartPerfRun({ 8, 16, 24, 32, -48 }, 8.f, 15.f);
			}
		}
	}

	if (CVarZombiePerfLog.GetValueOnGameThread() > 0)
	{
		LogAccumulator += DeltaTime;
		if (LogAccumulator >= 5.f)
		{
			LogAccumulator = 0.f;
			EndWindow(Periodic, true);
			BeginWindow(Periodic);
		}
	}
}

void ULEZombieSubsystem::UpdateVisualLOD()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager || Zombies.Num() == 0)
	{
		return;
	}
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	const float ShadowDist = CVarZombieShadowDistance.GetValueOnGameThread();
	const float DrawDist = CVarZombieDrawDistance.GetValueOnGameThread();
	// A quarter of the zombies per update: every zombie is refreshed once a second, the cost stays flat.
	const int32 Slice = FMath::Max(8, Zombies.Num() / 4);
	for (int32 n = 0; n < Slice && Zombies.Num() > 0; ++n)
	{
		VisualCursor = (VisualCursor + 1) % Zombies.Num();
		ALEZombieCharacter* Z = Zombies[VisualCursor].Get();
		if (!Z)
		{
			continue;
		}
		const float Dist = FVector::Dist(Cam, Z->GetActorLocation());
		Z->ApplyVisualLOD(Dist, ShadowDist, DrawDist);
	}
	Zombies.RemoveAll([](const TWeakObjectPtr<ALEZombieCharacter>& Z) { return !Z.IsValid(); });
}

void ULEZombieSubsystem::SampleWindow(FWindow& W, float DeltaTime, int32 Alive)
{
	W.FrameTimes.Add(DeltaTime);
	if (W.FrameTimes.Num() > 20000)
	{
		W.FrameTimes.RemoveAt(0, 10000);
	}
	++W.ZombieSamples;
	W.ZombieSampleSum += Alive;
}

void ULEZombieSubsystem::BeginWindow(FWindow& W)
{
	W.FrameTimes.Reset();
	W.Start = FPlatformTime::Seconds();
	W.CostAtStart = FLEZombieCost::Get();
	W.ZombieSamples = 0;
	W.ZombieSampleSum = 0;
	if (const UNetDriver* Driver = GetWorld() ? GetWorld()->GetNetDriver() : nullptr)
	{
		W.NetOutStart = Driver->OutTotalBytes;
		W.NetInStart = Driver->InTotalBytes;
	}
}

FString ULEZombieSubsystem::EndWindow(FWindow& W, bool bLog)
{
	UWorld* World = GetWorld();
	const double Elapsed = FMath::Max(FPlatformTime::Seconds() - W.Start, 0.001);
	TArray<float> Sorted = W.FrameTimes;
	Sorted.Sort();
	double Sum = 0.0;
	for (float F : Sorted)
	{
		Sum += F;
	}
	const int32 N = Sorted.Num();
	const double AvgMs = N > 0 ? Sum / N * 1000.0 : 0.0;
	const double P95Ms = N > 0 ? Sorted[FMath::Clamp(FMath::FloorToInt(N * 0.95f), 0, N - 1)] * 1000.0 : 0.0;
	const double P99Ms = N > 0 ? Sorted[FMath::Clamp(FMath::FloorToInt(N * 0.99f), 0, N - 1)] * 1000.0 : 0.0;
	const double MaxMs = N > 0 ? Sorted.Last() * 1000.0 : 0.0;
	const double Fps = AvgMs > 0.0 ? 1000.0 / AvgMs : 0.0;

	const FLEZombieCost& Now = FLEZombieCost::Get();
	const double Frames = FMath::Max(N, 1);
	const double AiMs = (Now.ThinkSeconds - W.CostAtStart.ThinkSeconds) * 1000.0 / Frames;
	const double DirMs = (Now.DirectorSeconds - W.CostAtStart.DirectorSeconds) * 1000.0 / Frames;
	const int32 Thinks = Now.Thinks - W.CostAtStart.Thinks;
	const int32 Paths = Now.PathRequests - W.CostAtStart.PathRequests;
	const int32 PathsSkipped = Now.PathRequestsSkipped - W.CostAtStart.PathRequestsSkipped;
	const int32 Unstucks = Now.Unstucks - W.CostAtStart.Unstucks;

	double OutKBps = 0.0, InKBps = 0.0;
	if (const UNetDriver* Driver = World ? World->GetNetDriver() : nullptr)
	{
		OutKBps = (static_cast<double>(Driver->OutTotalBytes) - W.NetOutStart) / 1024.0 / Elapsed;
		InKBps = (static_cast<double>(Driver->InTotalBytes) - W.NetInStart) / 1024.0 / Elapsed;
	}
	const double MemMB = FPlatformMemory::GetStats().UsedPhysical / (1024.0 * 1024.0);
	const double AvgZombies = W.ZombieSamples > 0 ? static_cast<double>(W.ZombieSampleSum) / W.ZombieSamples : 0.0;
	const TCHAR* Role = !World ? TEXT("none") : World->GetNetMode() == NM_Client ? TEXT("client") : World->GetNetMode() == NM_DedicatedServer ? TEXT("dedicated") : TEXT("server");

	const FString Line = FString::Printf(
		TEXT("role=%s zombies=%.1f frames=%d secs=%.1f fps=%.1f avg_ms=%.2f p95_ms=%.2f p99_ms=%.2f max_ms=%.2f ai_ms=%.3f director_ms=%.3f thinks_per_s=%.0f paths_per_s=%.1f paths_skipped_per_s=%.1f unstuck=%d net_out_kbps=%.1f net_in_kbps=%.1f mem_mb=%.0f"),
		Role, AvgZombies, N, Elapsed, Fps, AvgMs, P95Ms, P99Ms, MaxMs, AiMs, DirMs, Thinks / Elapsed, Paths / Elapsed, PathsSkipped / Elapsed, Unstucks, OutKBps, InKBps, MemMB);
	if (bLog)
	{
		UE_LOG(LogLastExitGame, Display, TEXT("[LE Perf] %s"), *Line);
	}
	return Line;
}

// ---------------------------------------------------------------------------------------------------------------
// Perf run (server): stage = gather players, spawn N attacking zombies, warm up, sample, log; repeat.
// ---------------------------------------------------------------------------------------------------------------

void ULEZombieSubsystem::StartPerfRun(const TArray<int32>& Counts, float WarmUp, float Sample)
{
	RunCounts = Counts;
	RunStage = 0;
	RunPhase = 0;
	RunWarmUp = WarmUp;
	RunSample = Sample;
	if (IConsoleVariable* NoDamage = IConsoleManager::Get().FindConsoleVariable(TEXT("le.Cheat.NoDamage")))
	{
		NoDamage->Set(1, ECVF_SetByCode);
	}
	UE_LOG(LogLastExitGame, Display, TEXT("[LE PerfRun] start: %d stages, warm-up %.0f s, sample %.0f s"), Counts.Num(), WarmUp, Sample);
	PerfRunStep();
}

void ULEZombieSubsystem::PerfRunStep()
{
	UWorld* World = GetWorld();
	ALEHordeDirector* Director = nullptr;
	for (TActorIterator<ALEHordeDirector> It(World); It; ++It)
	{
		Director = *It;
		break;
	}
	if (!Director || !RunCounts.IsValidIndex(RunStage))
	{
		if (Director)
		{
			Director->EndScenario();
		}
		if (IConsoleVariable* NoDamage = IConsoleManager::Get().FindConsoleVariable(TEXT("le.Cheat.NoDamage")))
		{
			NoDamage->Set(0, ECVF_SetByCode);
		}
		UE_LOG(LogLastExitGame, Display, TEXT("[LE PerfRun] done"));
		RunStage = -1;
		if (CVarZombiePerfQuit.GetValueOnGameThread() > 0)
		{
			GEngine->Exec(World, TEXT("quit"));
		}
		return;
	}
	const int32 Raw = RunCounts[RunStage];
	const int32 Count = FMath::Abs(Raw);
	const bool bExtraction = Raw < 0;
	float Delay = 1.f;
	switch (RunPhase)
	{
	case 0:
		Director->RunScenario(Count, bExtraction);
		UE_LOG(LogLastExitGame, Display, TEXT("[LE PerfStage] begin stage=%d zombies=%d extraction=%d"), RunStage, Count, bExtraction ? 1 : 0);
		Delay = RunWarmUp;
		RunPhase = 1;
		break;
	case 1:
		BeginCapture();
		GEngine->Exec(World, TEXT("csvprofile start"));
		Delay = RunSample;
		RunPhase = 2;
		break;
	default:
		GEngine->Exec(World, TEXT("csvprofile stop"));
		UE_LOG(LogLastExitGame, Display, TEXT("[LE PerfStage] result stage=%d target=%d extraction=%d %s"), RunStage, Count, bExtraction ? 1 : 0, *EndCapture(false));
		RunPhase = 0;
		++RunStage;
		Delay = 3.f;
		break;
	}
	World->GetTimerManager().SetTimer(RunTimer, FTimerDelegate::CreateUObject(this, &ULEZombieSubsystem::PerfRunStep), Delay, false);
}

// ---------------------------------------------------------------------------------------------------------------
// Statics
// ---------------------------------------------------------------------------------------------------------------

void ULEZombieStatics::BeginPerfCapture(UObject* WorldContext)
{
	if (ULEZombieSubsystem* Sub = ULEZombieSubsystem::Get(WorldContext))
	{
		Sub->BeginCapture();
	}
}

FString ULEZombieStatics::EndPerfCapture(UObject* WorldContext)
{
	ULEZombieSubsystem* Sub = ULEZombieSubsystem::Get(WorldContext);
	return Sub ? Sub->EndCapture(true) : FString();
}

float ULEZombieStatics::DamageZombie(UObject* WorldContext, ALEZombieCharacter* Zombie, float Amount, FVector ShotFrom, FName HitBone, AActor* Instigator)
{
	if (!IsValid(Zombie) || !Zombie->HasAuthority())
	{
		return 0.f;
	}
	FVector Target = Zombie->GetActorLocation();
	if (!HitBone.IsNone() && Zombie->GetMesh())
	{
		Target = Zombie->GetMesh()->GetSocketLocation(HitBone);
	}
	const FVector Dir = (Target - ShotFrom).GetSafeNormal();
	FHitResult Hit;
	Hit.Location = Hit.ImpactPoint = Target;
	Hit.ImpactNormal = Hit.Normal = -Dir;
	Hit.BoneName = HitBone;
	Hit.Component = Zombie->GetMesh();
	FPointDamageEvent Event(Amount, Hit, Dir, UDamageType::StaticClass());
	APawn* Pawn = Cast<APawn>(Instigator);
	return Zombie->TakeDamage(Amount, Event, Pawn ? Pawn->GetController() : nullptr, Instigator);
}

void ULEZombieStatics::ReportNoise(UObject* WorldContext, FVector Location, float Range, AActor* Instigator, FName Tag)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (World && World->GetNetMode() != NM_Client)
	{
		UAISense_Hearing::ReportNoiseEvent(World, Location, 1.f, Instigator, Range, Tag);
	}
}

FString ULEZombieStatics::DescribeZombie(ALEZombieCharacter* Zombie)
{
	if (!IsValid(Zombie))
	{
		return FString();
	}
	const ALEZombieAIController* AI = Cast<ALEZombieAIController>(Zombie->GetController());
	const FVector V = Zombie->GetVelocity();
	return FString::Printf(TEXT("state=%s target=%s speed=%.0f maxspeed=%.0f attacking=%d phase=%d staggered=%d knockdown=%d slot=%d miss=%s"),
		AI ? *StaticEnum<ELEZombieState>()->GetNameStringByValue(static_cast<int64>(AI->GetState())) : TEXT("none"),
		AI ? *GetNameSafe(AI->GetTarget()) : TEXT("none"), V.Size2D(), Zombie->GetCharacterMovement()->MaxWalkSpeed,
		Zombie->IsAttacking() ? 1 : 0, Zombie->GetAttackPhase(), Zombie->IsStaggered() ? 1 : 0, Zombie->IsKnockedDown() ? 1 : 0,
		AI && AI->HasAttackSlot() ? 1 : 0, *Zombie->GetLastMissReason());
}

FString ULEZombieStatics::DescribePopulation(UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!World)
	{
		return FString();
	}
	TArray<FString> Lines;
	int32 Zones = 0, Start = 0, Alive = 0, Active = 0, Killed = 0;
	TMap<FString, int32> ByArea;
	for (TActorIterator<ALEZombieSpawnZone> It(World); It; ++It)
	{
		++Zones;
		Start += It->GetPopulationAtStart();
		Alive += It->GetTotalAlive();
		Active += It->GetActiveCount();
		Killed += It->GetKilled();
		ByArea.FindOrAdd(StaticEnum<ELEZoneArea>()->GetNameStringByValue(static_cast<int64>(It->Area))) += It->GetPopulationAtStart();
		Lines.Add(It->Describe());
	}
	FString Areas;
	for (const TPair<FString, int32>& P : ByArea)
	{
		Areas += FString::Printf(TEXT("%s=%d "), *P.Key, P.Value);
	}
	Lines.Insert(FString::Printf(TEXT("TOTAL zones=%d population_at_start=%d alive=%d active=%d killed=%d by_area: %s"), Zones, Start, Alive, Active, Killed, *Areas), 0);
	return FString::Join(Lines, TEXT("\n"));
}
