#include "Audio/LEWorldSoundSubsystem.h"

#include "AI/LEZombieAnimInstance.h"
#include "AI/LEZombieCharacter.h"
#include "AI/LEZombieSubsystem.h"
#include "Animation/AnimSequenceBase.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Core/LEUserSettings.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Player/LECharacter.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"
#include "World/LEStormWeather.h"

namespace
{
	constexpr float HearRange = 4200.f;
	const TCHAR* VoiceNames[] = { TEXT("Idle"), TEXT("Chase"), TEXT("Attack"), TEXT("Hurt"), TEXT("Death"), TEXT("Scream"), TEXT("Feed") };
	// How urgent, how loud, how far.
	constexpr int32 VoicePriority[] = { 1, 2, 4, 5, 9, 7, 1 };
	constexpr float VoiceVolume[] = { 0.55f, 0.8f, 1.f, 0.9f, 0.9f, 1.2f, 0.6f };
	constexpr float VoiceRange[] = { 1900.f, 3200.f, 3000.f, 3000.f, 2800.f, 7500.f, 1500.f };

	/** When the body meets the ground in a fall (Tools/zombie/clips.py), seconds into the clip; below 0: not a fall. */
	float LandingTime(const FString& Clip)
	{
		static const TMap<FString, float> Times = {
			{ TEXT("A_Z_Fall_Back"), 0.78f }, { TEXT("A_Z_Fall_Front"), 0.84f }, { TEXT("A_Z_Fall_Side"), 0.82f }, { TEXT("A_Z_Fall_SideR"), 0.82f },
			{ TEXT("A_Z_Fall_Head"), 0.74f }, { TEXT("A_Z_Fall_HeadB"), 0.84f }, { TEXT("A_Z_Fall_Gut"), 1.62f }, { TEXT("A_Z_Fall_Chest"), 1.04f },
			{ TEXT("A_Z_Fall_Spine"), 1.12f }, { TEXT("A_Z_Fall_Kick"), 0.54f }, { TEXT("A_Z_Fall_ShoulderL"), 0.80f }, { TEXT("A_Z_Fall_ShoulderR"), 0.80f },
			{ TEXT("A_Z_Fall_LegL"), 0.90f }, { TEXT("A_Z_Fall_LegR"), 0.90f } };
		const float* Found = Times.Find(Clip);
		return Found ? *Found : -100.f;
	}

	TArray<TObjectPtr<USoundBase>> LoadSet(const FString& Prefix)
	{
		TArray<TObjectPtr<USoundBase>> Out;
		for (int32 i = 1; i <= 12; ++i)
		{
			const FString Name = FString::Printf(TEXT("%s_%d"), *Prefix, i);
			const FString Package = TEXT("/Game/LastExit/Audio/") + Name;
			if (!FPackageName::DoesPackageExist(Package))
			{
				break;
			}
			if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *(Package + TEXT(".") + Name)))
			{
				Out.Add(Sound);
			}
		}
		return Out;
	}

	/** What is underfoot, told by the material's name (the levels here share a handful of clearly named ones). */
	FName SurfaceOf(const FHitResult& Hit)
	{
		int32 Section = 0;
		const UPrimitiveComponent* Comp = Hit.GetComponent();
		const UMaterialInterface* Mat = Comp ? (Hit.FaceIndex != INDEX_NONE ? Comp->GetMaterialFromCollisionFaceIndex(Hit.FaceIndex, Section) : Comp->GetMaterial(0)) : nullptr;
		const FString Name = (Mat ? Mat->GetName() : FString()) + (Comp && Comp->GetOwner() ? Comp->GetOwner()->GetName() : FString());
		struct FWord { const TCHAR* Key; const TCHAR* Value; };
		static const FWord Words[] = {
			{ TEXT("Leaves"), TEXT("Leaves") }, { TEXT("Forest"), TEXT("Leaves") }, { TEXT("Grass"), TEXT("Grass") }, { TEXT("Moss"), TEXT("Grass") },
			{ TEXT("Mud"), TEXT("Dirt") }, { TEXT("Dirt"), TEXT("Dirt") }, { TEXT("Gravel"), TEXT("Dirt") }, { TEXT("Trail"), TEXT("Dirt") },
			{ TEXT("Wood"), TEXT("Wood") }, { TEXT("Plank"), TEXT("Wood") }, { TEXT("Metal"), TEXT("Metal") }, { TEXT("Rust"), TEXT("Metal") }, { TEXT("Steel"), TEXT("Metal") } };
		for (const FWord& Word : Words)
		{
			if (Name.Contains(Word.Key))
			{
				return FName(Word.Value);
			}
		}
		return FName(TEXT("Concrete"));
	}
}

bool ULEWorldSoundSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

TStatId ULEWorldSoundSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULEWorldSoundSubsystem, STATGROUP_Tickables);
}

void ULEWorldSoundSubsystem::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	if (World.GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	for (int32 i = 0; i < static_cast<int32>(ELEZombieVoice::Num); ++i)
	{
		Voices[i] = LoadSet(FString(TEXT("S_Z_")) + VoiceNames[i]);
		All.Append(Voices[i]);
	}
	for (const TCHAR* Surface : { TEXT("Leaves"), TEXT("Grass"), TEXT("Dirt"), TEXT("Concrete"), TEXT("Wood"), TEXT("Metal") })
	{
		All.Append(Steps.Add(FName(Surface), LoadSet(FString(TEXT("S_Step_")) + Surface)));
	}
	All.Append(Falls = LoadSet(TEXT("S_Body_Fall")));
	All.Append(Creaks = LoadSet(TEXT("S_Forest_Creak")));
	All.Append(Branches = LoadSet(TEXT("S_Forest_Branch")));
	All.Append(Flesh = LoadSet(TEXT("S_Hit_Flesh")));
	All.Append(Skull = LoadSet(TEXT("S_Hit_Head")));
	All.Append(Limb = LoadSet(TEXT("S_Hit_Limb")));
	All.Append(Boot = LoadSet(TEXT("S_Hit_Kick")));
	All.Append(Splats = LoadSet(TEXT("S_Blood_Splat")));
	NumLoaded = All.Num();

	auto Limit = [this](int32 Count)
	{
		USoundConcurrency* New = NewObject<USoundConcurrency>(this);
		New->Concurrency.MaxCount = Count;
		New->Concurrency.ResolutionRule = EMaxConcurrentResolutionRule::StopFarthestThenOldest;
		return New;
	};
	VoiceLimit = Limit(9);
	StepLimit = Limit(14);

	for (TActorIterator<AActor> It(&World); It; ++It)
	{
		if (It->ActorHasTag(TEXT("LE_Forest")))
		{
			bForest = true;
			break;
		}
	}
	const TCHAR* WindPath = TEXT("/Game/LastExit/Audio/S_Forest_Wind");
	if (bForest && FPackageName::DoesPackageExist(WindPath))
	{
		if (USoundBase* Bed = LoadObject<USoundBase>(nullptr, TEXT("/Game/LastExit/Audio/S_Forest_Wind.S_Forest_Wind")))
		{
			Wind = UGameplayStatics::SpawnSound2D(this, Bed, 0.3f, 1.f, 0.f, nullptr, false, false);
		}
	}
}

USoundAttenuation* ULEWorldSoundSubsystem::GetAttenuation(float Range)
{
	TObjectPtr<USoundAttenuation>& Slot = Attenuations.FindOrAdd(FMath::RoundToInt(Range));
	if (!Slot)
	{
		Slot = NewObject<USoundAttenuation>(this);
		FSoundAttenuationSettings& A = Slot->Attenuation;
		A.bAttenuate = A.bSpatialize = true;
		A.AttenuationShape = EAttenuationShape::Sphere;
		A.AttenuationShapeExtents = FVector(Range * 0.05f);
		A.FalloffDistance = Range;
		A.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		A.dBAttenuationAtMax = -48.f;
		// Distance takes the top end, walls take most of it.
		A.bAttenuateWithLPF = true;
		A.LPFRadiusMin = Range * 0.15f;
		A.LPFRadiusMax = Range;
		A.LPFFrequencyAtMin = 20000.f;
		A.LPFFrequencyAtMax = 2200.f;
		A.bEnableOcclusion = true;
		A.OcclusionTraceChannel = ECC_Visibility;
		A.OcclusionLowPassFilterFrequency = 900.f;
		A.OcclusionVolumeAttenuation = 0.55f;
		A.OcclusionInterpolationTime = 0.25f;
	}
	return Slot;
}

USoundBase* ULEWorldSoundSubsystem::Pick(const TArray<TObjectPtr<USoundBase>>& From)
{
	if (From.IsEmpty())
	{
		return nullptr;
	}
	int32 Index = FMath::RandHelper(From.Num());
	if (From[Index] == LastPicked.Get())
	{
		Index = (Index + 1) % From.Num(); // never the same recording twice in a row
	}
	LastPicked = From[Index].Get();
	return From[Index];
}

void ULEWorldSoundSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager || NumLoaded == 0 || !World->HasBegunPlay())
	{
		return;
	}
	const FVector Ear = PC->PlayerCameraManager->GetCameraLocation();
	if (const ULEZombieSubsystem* Sub = ULEZombieSubsystem::Get(this))
	{
		for (const TWeakObjectPtr<ALEZombieCharacter>& Weak : Sub->GetZombies())
		{
			ALEZombieCharacter* Zombie = Weak.Get();
			if (Zombie && FVector::DistSquared(Zombie->GetActorLocation(), Ear) < FMath::Square(static_cast<double>(HearRange)))
			{
				UpdateZombie(Zombie, Zombies.FindOrAdd(Weak), Ear, DeltaTime);
			}
		}
	}
	UpdatePlayers(Ear);
	if (bForest)
	{
		UpdateForest(Ear, DeltaTime);
	}
	SweepTimer -= DeltaTime;
	if (SweepTimer < 0.f)
	{
		SweepTimer = 5.f;
		for (auto It = Zombies.CreateIterator(); It; ++It) { if (!It->Key.IsValid()) { It.RemoveCurrent(); } }
		for (auto It = LastStep.CreateIterator(); It; ++It) { if (!It->Key.IsValid()) { It.RemoveCurrent(); } }
	}
}

void ULEWorldSoundSubsystem::UpdateZombie(ALEZombieCharacter* Zombie, FZombie& State, const FVector& Ear, float DeltaTime)
{
	const ULEZombieAnimInstance* Anim = Cast<ULEZombieAnimInstance>(Zombie->GetMesh()->GetAnimInstance());
	if (!Anim)
	{
		return;
	}
	const uint32 ClipSerial = Anim->OneShotSerial;
	const int32 HitSerial = Zombie->GetHitReactSerial();
	const float Speed = static_cast<float>(Zombie->GetVelocity().Size2D());
	const int64 StepIndex = FMath::FloorToInt64(Anim->StrideClock * 2.0);
	if (!State.bKnown)
	{
		State.bKnown = true;
		State.Pitch = FMath::FRandRange(0.86f, 1.12f);
		State.NextVoice = FMath::FRandRange(0.5f, 7.f);
		State.ClipSerial = ClipSerial;
		State.HitSerial = HitSerial;
		State.Step = StepIndex;
		State.bDead = Zombie->IsDead();
		return;
	}
	if (Zombie->IsDead())
	{
		if (!State.bDead)
		{
			State.bDead = true;
			State.NextVoice = 0.75f;
			Speak(Zombie, State, ELEZombieVoice::Death, Ear);
		}
		else if (!State.bFell && (State.NextVoice -= DeltaTime) < 0.f)
		{
			State.bFell = true;
			UGameplayStatics::PlaySoundAtLocation(this, Pick(Falls), Zombie->GetActorLocation(), FRotator::ZeroRotator, 0.7f, FMath::FRandRange(0.9f, 1.1f), 0.f, GetAttenuation(2200.f), StepLimit);
		}
		return;
	}
	if (HitSerial != State.HitSerial)
	{
		State.HitSerial = HitSerial;
		Speak(Zombie, State, ELEZombieVoice::Hurt, Ear);
	}
	if (ClipSerial != State.ClipSerial)
	{
		State.ClipSerial = ClipSerial;
		const FString Clip = Anim->OneShotSequence ? Anim->OneShotSequence->GetName() : FString();
		if (Clip.Contains(TEXT("Scream")))
		{
			Speak(Zombie, State, ELEZombieVoice::Scream, Ear);
		}
		else if (Clip.Contains(TEXT("Attack")) || Clip.Contains(TEXT("Punch")) || Clip.Contains(TEXT("Headbutt")) || Clip.Contains(TEXT("Swipe")))
		{
			Speak(Zombie, State, ELEZombieVoice::Attack, Ear);
		}
		State.Landing = LandingTime(Clip) - static_cast<float>(Anim->OneShotStart);
	}
	if (State.Landing > 0.f && (State.Landing -= DeltaTime) <= 0.f)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Pick(Falls), Zombie->GetActorLocation(), FRotator::ZeroRotator, 0.75f, FMath::FRandRange(0.88f, 1.08f), 0.f, GetAttenuation(2200.f), StepLimit);
	}
	const bool bFeeding = Zombie->GetIdleVariant() != 0 && Speed < 10.f;
	const bool bHunting = Speed > 160.f;
	State.NextVoice -= DeltaTime * (bHunting ? 2.6f : 1.f);
	if (State.NextVoice < 0.f)
	{
		State.NextVoice = bFeeding ? FMath::FRandRange(2.5f, 5.f) : FMath::FRandRange(5.f, 15.f);
		Speak(Zombie, State, bFeeding ? ELEZombieVoice::Feed : bHunting ? ELEZombieVoice::Chase : ELEZombieVoice::Idle, Ear);
	}
	if (StepIndex != State.Step)
	{
		State.Step = StepIndex;
		if (Speed > 25.f)
		{
			const FVector Feet = Zombie->GetActorLocation() - FVector(0.0, 0.0, Zombie->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
			Step(Zombie, Feet, FMath::GetMappedRangeValueClamped(FVector2f(40.f, 550.f), FVector2f(0.3f, 0.85f), Speed), 2600.f, false);
		}
	}
}

void ULEWorldSoundSubsystem::Speak(ALEZombieCharacter* Zombie, FZombie& State, ELEZombieVoice Voice, const FVector& Ear)
{
	const int32 V = static_cast<int32>(Voice);
	if (FVector::DistSquared(Zombie->GetActorLocation(), Ear) > FMath::Square(static_cast<double>(VoiceRange[V] * 1.1f)))
	{
		return;
	}
	if (UAudioComponent* Mouth = State.Mouth.Get(); Mouth && Mouth->IsPlaying())
	{
		if (State.Priority >= VoicePriority[V])
		{
			return;
		}
		Mouth->FadeOut(0.06f, 0.f);
	}
	USoundBase* Sound = Pick(Voices[V]);
	if (!Sound)
	{
		return;
	}
	const FName Head = Zombie->GetMesh()->DoesSocketExist(TEXT("mixamorig_Head")) ? FName(TEXT("mixamorig_Head")) : NAME_None;
	State.Mouth = UGameplayStatics::SpawnSoundAttached(Sound, Zombie->GetMesh(), Head, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, false,
		VoiceVolume[V] * FMath::FRandRange(0.85f, 1.1f), State.Pitch * FMath::FRandRange(0.95f, 1.05f), 0.f, GetAttenuation(VoiceRange[V]), VoiceLimit);
	State.Priority = VoicePriority[V];
	++VoicesPlayed;
}

void ULEWorldSoundSubsystem::PlayHit(ELEHitRegion Region, const FVector& At, bool bOwn)
{
	const bool bLimb = LEZombie::IsArm(Region) || LEZombie::IsLeg(Region);
	USoundBase* Sound = Pick(Region == ELEHitRegion::Boot ? Boot : Region == ELEHitRegion::Head ? Skull : bLimb ? Limb : Flesh);
	if (!Sound)
	{
		return;
	}
	const float Pitch = FMath::FRandRange(0.93f, 1.07f);
	UGameplayStatics::PlaySoundAtLocation(this, Sound, At, FRotator::ZeroRotator, 1.f, Pitch, 0.f, GetAttenuation(Region == ELEHitRegion::Head ? 3600.f : 2800.f));
	if (bOwn)
	{
		// The shot rings in the shooter's ears: the hit is laid over it, dry and close, so that it is never in doubt.
		UGameplayStatics::PlaySound2D(this, Sound, Region == ELEHitRegion::Head ? 0.5f : 0.36f, Pitch * 0.96f);
	}
}

void ULEWorldSoundSubsystem::PlaySplat(const FVector& At)
{
	if (USoundBase* Sound = Pick(Splats))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, At, FRotator::ZeroRotator, 0.55f, FMath::FRandRange(0.9f, 1.15f), 0.f, GetAttenuation(1300.f), StepLimit);
	}
}

void ULEWorldSoundSubsystem::UpdatePlayers(const FVector& Ear)
{
	// Hard floors already sound through the foley of the motion matching clips: only the forest floor is added here.
	for (TActorIterator<ALECharacter> It(GetWorld()); It; ++It)
	{
		const UCharacterMovementComponent* Move = It->GetCharacterMovement();
		const FVector At = It->GetActorLocation();
		if (!Move || !Move->IsMovingOnGround() || FVector::DistSquared(At, Ear) > FMath::Square(3000.0))
		{
			continue;
		}
		const float Speed = static_cast<float>(It->GetVelocity().Size2D());
		FVector& Last = LastStep.FindOrAdd(TWeakObjectPtr<AActor>(*It), At);
		const double Stride = FMath::GetMappedRangeValueClamped(FVector2f(100.f, 700.f), FVector2f(62.f, 175.f), Speed);
		if (FVector::DistSquared2D(Last, At) >= FMath::Square(Stride))
		{
			Last = At;
			const float Volume = FMath::GetMappedRangeValueClamped(FVector2f(80.f, 650.f), FVector2f(0.16f, 0.6f), Speed) * (It->bIsCrouched ? 0.45f : 1.f);
			Step(*It, At - FVector(0.0, 0.0, It->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), Volume, 2400.f, true);
		}
	}
}

void ULEWorldSoundSubsystem::Step(const AActor* Walker, const FVector& Feet, float Volume, float Range, bool bSoftOnly)
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LEStepSurface), true, Walker);
	Params.bReturnFaceIndex = true;
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Feet + FVector(0.0, 0.0, 30.0), Feet - FVector(0.0, 0.0, 40.0), ECC_Visibility, Params))
	{
		return;
	}
	const FName Surface = SurfaceOf(Hit);
	static const FName Leaves(TEXT("Leaves")), Grass(TEXT("Grass")), Dirt(TEXT("Dirt"));
	if (bSoftOnly && Surface != Leaves && Surface != Grass && Surface != Dirt)
	{
		return;
	}
	const TArray<TObjectPtr<USoundBase>>* Set = Steps.Find(Surface);
	if (USoundBase* Sound = Set ? Pick(*Set) : nullptr)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Hit.ImpactPoint, FRotator::ZeroRotator, Volume, FMath::FRandRange(0.88f, 1.1f), 0.f, GetAttenuation(Range), StepLimit);
		++StepsPlayed;
	}
}

void ULEWorldSoundSubsystem::UpdateForest(const FVector& Ear, float DeltaTime)
{
	if (Wind)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LEForestCover), false);
		const bool bRoof = GetWorld()->LineTraceTestByChannel(Ear + FVector(0.0, 0.0, 40.0), Ear + FVector(0.0, 0.0, 900.0), ECC_Visibility, Params);
		// Under the rain, not on top of it.
		const ULEUserSettings* Settings = ULEUserSettings::Get();
		const float Volume = (bRoof ? 0.1f : 0.38f) * (Settings ? FMath::Clamp(Settings->WeatherVolume, 0.f, 1.f) : 0.8f);
		Wind->SetVolumeMultiplier(FMath::Max(0.001f, FMath::FInterpTo(Wind->VolumeMultiplier, Volume, DeltaTime, 2.f)));
	}
	ForestTimer -= DeltaTime;
	if (ForestTimer > 0.f)
	{
		return;
	}
	ForestTimer = FMath::FRandRange(5.f, 19.f);
	const FVector At = Ear + FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector() * FMath::FRandRange(900.f, 2600.f) + FVector(0.0, 0.0, FMath::FRandRange(0.f, 700.f));
	UGameplayStatics::PlaySoundAtLocation(this, Pick(FMath::FRand() < 0.65f ? Creaks : Branches), At, FRotator::ZeroRotator, FMath::FRandRange(0.5f, 1.f), FMath::FRandRange(0.8f, 1.1f), 0.f, GetAttenuation(4500.f));
}
