#include "Animation/LETraversalAnimSet.h"

#include "Animation/AnimMontage.h"

namespace LEAnimPaths
{
	static TSoftObjectPtr<UAnimMontage> Montage(const TCHAR* Folder, const TCHAR* Name)
	{
		return TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(FString::Printf(TEXT("%s/%s.%s"), Folder, Name, Name)));
	}

	static const TCHAR* Traversal = TEXT("/Game/Characters/UEFN_Mannequin/Animations/Traversal");
	static const TCHAR* LEMontages = TEXT("/Game/LastExit/Animation/Montages");
}

const TSoftObjectPtr<UAnimMontage>& FLESpeedMontages::Get(ELETraversalSpeed Speed) const
{
	switch (Speed)
	{
	case ELETraversalSpeed::Stand: return Stand;
	case ELETraversalSpeed::Walk:  return Walk;
	default:                       return Run;
	}
}

ULETraversalAnimSet::ULETraversalAnimSet()
{
	using namespace LEAnimPaths;
	const FString Hurdle = FString(Traversal) + TEXT("/Hurdle");
	const FString MantleDir = FString(Traversal) + TEXT("/Mantle");
	const FString ClimbDir = FString(Traversal) + TEXT("/Climb");

	LowVault.Stand = Montage(*Hurdle, TEXT("AM_M_Neutral_Traversal_Hurdle_1_0_stand_F_V2_Lfoot"));
	LowVault.Walk  = Montage(*Hurdle, TEXT("AM_M_Neutral_Traversal_Hurdle_1_0_walk_F_Lfoot"));
	LowVault.Run   = Montage(*Hurdle, TEXT("AM_M_Neutral_Traversal_Hurdle_1_0_run_F_Lfoot"));

	// The GASP "Vault" montages vault over an edge and DROP (root falls 5-12 m: built for ledges with no floor behind),
	// so ground-level vaults use the hurdle animation warped to the obstacle height instead.
	Vault = LowVault;
	HighVault = LowVault;

	Mantle.Stand = Montage(*MantleDir, TEXT("AM_M_Neutral_Traversal_Mantle_1_0_stand_F_Lfoot"));
	Mantle.Walk  = Montage(*MantleDir, TEXT("AM_M_Neutral_Traversal_Mantle_1_0_walk_F_Lfoot"));
	Mantle.Run   = Montage(*MantleDir, TEXT("AM_M_Neutral_Traversal_Mantle_1_0_run_F_Lfoot"));

	Climb.Stand = Montage(*ClimbDir, TEXT("AM_M_Neutral_Traversal_Climb_Start_2_5_stand_F_Lfoot"));
	Climb.Walk  = Montage(*ClimbDir, TEXT("AM_M_Neutral_Traversal_Climb_Start_2_5_walk_F_Lfoot"));
	Climb.Run   = Montage(*ClimbDir, TEXT("AM_M_Neutral_Traversal_Climb_Start_2_5_run_F_Lfoot"));
	HighMantle = Climb;

	SlideEnter = Montage(LEMontages, TEXT("AM_LE_Slide_Enter"));
	SlideLoop  = Montage(LEMontages, TEXT("AM_LE_Slide_Loop"));
	SlideExit  = Montage(LEMontages, TEXT("AM_LE_Slide_Exit"));

	LandLightMoving     = Montage(LEMontages, TEXT("AM_LE_Land_Light_Moving"));
	LandLightStanding   = Montage(LEMontages, TEXT("AM_LE_Land_Light_Standing"));
	LandHeavyMoving     = Montage(LEMontages, TEXT("AM_LE_Land_Heavy_Moving"));
	LandHeavyStanding   = Montage(LEMontages, TEXT("AM_LE_Land_Heavy_Standing"));
	FallRecoveryRoll    = Montage(LEMontages, TEXT("AM_LE_FallRecovery_Roll"));
	FallRecoveryStumble = Montage(LEMontages, TEXT("AM_LE_FallRecovery_Stumble"));
}

const ULETraversalAnimSet* ULETraversalAnimSet::Get()
{
	return GetDefault<ULETraversalAnimSet>();
}

UAnimMontage* ULETraversalAnimSet::Resolve(const TSoftObjectPtr<UAnimMontage>& Ref)
{
	if (Ref.IsNull())
	{
		return nullptr;
	}
	if (UAnimMontage* Loaded = Ref.Get())
	{
		return Loaded;
	}
	// Remember missing assets so a missing montage is reported (and searched for) only once.
	static TSet<FSoftObjectPath> Missing;
	if (Missing.Contains(Ref.ToSoftObjectPath()))
	{
		return nullptr;
	}
	UAnimMontage* Loaded = Ref.LoadSynchronous();
	if (!Loaded)
	{
		Missing.Add(Ref.ToSoftObjectPath());
		UE_LOG(LogLastExitGame, Warning, TEXT("Animation montage missing: %s (falls back to procedural motion / no animation)."), *Ref.ToString());
	}
	return Loaded;
}

UAnimMontage* ULETraversalAnimSet::GetTraversalMontage(ELETraversalType Type, ELETraversalSpeed Speed, float ObstacleHeight) const
{
	switch (Type)
	{
	case ELETraversalType::LowVault:  return Resolve(LowVault.Get(Speed));
	case ELETraversalType::Vault:     return Resolve(Vault.Get(Speed));
	case ELETraversalType::HighVault: return Resolve(HighVault.Get(Speed));
	case ELETraversalType::Mantle:
		return Resolve(ObstacleHeight >= HighMantleMinHeight ? HighMantle.Get(Speed) : Mantle.Get(Speed));
	case ELETraversalType::Climb:     return Resolve(Climb.Get(Speed));
	default:                          return nullptr;
	}
}

void ULETraversalAnimSet::PreloadAll(TArray<TObjectPtr<UObject>>& OutLoaded) const
{
	auto Add = [&OutLoaded](const TSoftObjectPtr<UAnimMontage>& Ref)
	{
		if (UAnimMontage* M = Resolve(Ref))
		{
			OutLoaded.AddUnique(M);
		}
	};
	for (const FLESpeedMontages* Set : { &LowVault, &Vault, &HighVault, &Mantle, &HighMantle, &Climb })
	{
		Add(Set->Stand);
		Add(Set->Walk);
		Add(Set->Run);
	}
	for (const TSoftObjectPtr<UAnimMontage>* Ref : { &SlideEnter, &SlideLoop, &SlideExit, &LandLightMoving, &LandLightStanding,
		&LandHeavyMoving, &LandHeavyStanding, &FallRecoveryRoll, &FallRecoveryStumble })
	{
		Add(*Ref);
	}
}

ELETraversalSpeed ULETraversalAnimSet::SpeedFromVelocity(float Speed2D)
{
	if (Speed2D < 150.f)
	{
		return ELETraversalSpeed::Stand;
	}
	return Speed2D < 520.f ? ELETraversalSpeed::Walk : ELETraversalSpeed::Run;
}
