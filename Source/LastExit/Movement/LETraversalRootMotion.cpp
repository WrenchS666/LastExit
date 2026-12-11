#include "Movement/LETraversalRootMotion.h"

#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

FLERootMotionSource_Traversal::FLERootMotionSource_Traversal()
{
}

FVector FLERootMotionSource_Traversal::Evaluate(float Fraction) const
{
	const int32 Num = FMath::Min(Points.Num(), Fractions.Num());
	if (Num == 0)
	{
		return FVector::ZeroVector;
	}
	if (Fraction <= Fractions[0])
	{
		return Points[0];
	}
	for (int32 i = 0; i < Num - 1; ++i)
	{
		if (Fraction <= Fractions[i + 1])
		{
			const float Span = FMath::Max(Fractions[i + 1] - Fractions[i], UE_KINDA_SMALL_NUMBER);
			const float Alpha = (Fraction - Fractions[i]) / Span;
			return FMath::Lerp(FVector(Points[i]), FVector(Points[i + 1]), Alpha);
		}
	}
	return Points[Num - 1];
}

FRootMotionSource* FLERootMotionSource_Traversal::Clone() const
{
	return new FLERootMotionSource_Traversal(*this);
}

bool FLERootMotionSource_Traversal::Matches(const FRootMotionSource* Other) const
{
	if (!FRootMotionSource::Matches(Other))
	{
		return false;
	}
	const FLERootMotionSource_Traversal* OtherCast = static_cast<const FLERootMotionSource_Traversal*>(Other);
	return OtherCast->Points.Num() == Points.Num() && OtherCast->Fractions.Num() == Fractions.Num();
}

bool FLERootMotionSource_Traversal::MatchesAndHasSameState(const FRootMotionSource* Other) const
{
	if (!FRootMotionSource::MatchesAndHasSameState(Other))
	{
		return false;
	}
	const FLERootMotionSource_Traversal* OtherCast = static_cast<const FLERootMotionSource_Traversal*>(Other);
	for (int32 i = 0; i < Points.Num(); ++i)
	{
		if (!FVector(Points[i]).Equals(FVector(OtherCast->Points[i]), 1.f))
		{
			return false;
		}
	}
	return true;
}

bool FLERootMotionSource_Traversal::UpdateStateFrom(const FRootMotionSource* SourceToTakeStateFrom, bool bMarkForSimulatedCatchup)
{
	if (!FRootMotionSource::UpdateStateFrom(SourceToTakeStateFrom, bMarkForSimulatedCatchup))
	{
		return false;
	}
	const FLERootMotionSource_Traversal* Other = static_cast<const FLERootMotionSource_Traversal*>(SourceToTakeStateFrom);
	Points = Other->Points;
	Fractions = Other->Fractions;
	return true;
}

void FLERootMotionSource_Traversal::PrepareRootMotion(float SimulationTime, float MovementTickTime, const ACharacter& Character, const UCharacterMovementComponent& MoveComponent)
{
	RootMotionParams.Clear();

	if (Duration > UE_SMALL_NUMBER && MovementTickTime > UE_SMALL_NUMBER && Points.Num() >= 2)
	{
		const float MoveFraction = FMath::Clamp((GetTime() + SimulationTime) / Duration, 0.f, 1.f);
		const FVector Target = Evaluate(MoveFraction);
		FVector Velocity = (Target - Character.GetActorLocation()) / MovementTickTime;

		// Never exceed a sane multiple of the expected path speed (protects against spikes after a collision).
		float PathLength = 0.f;
		for (int32 i = 1; i < Points.Num(); ++i)
		{
			PathLength += FVector::Dist(Points[i - 1], Points[i]);
		}
		const float MaxSpeed = 3.f * PathLength / Duration;
		Velocity = Velocity.GetClampedToMaxSize(MaxSpeed);

		RootMotionParams.Set(FTransform(Velocity));
	}

	SetTime(GetTime() + SimulationTime);
}

bool FLERootMotionSource_Traversal::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
	if (!FRootMotionSource::NetSerialize(Ar, Map, bOutSuccess))
	{
		return false;
	}

	uint8 Num = static_cast<uint8>(FMath::Min(Points.Num(), 8));
	Ar << Num;
	if (Ar.IsLoading())
	{
		Points.SetNum(Num);
		Fractions.SetNum(Num);
	}
	for (int32 i = 0; i < Num; ++i)
	{
		bool bPointOk = true;
		Points[i].NetSerialize(Ar, Map, bPointOk);
		Ar << Fractions[i];
	}

	bOutSuccess = true;
	return true;
}

UScriptStruct* FLERootMotionSource_Traversal::GetScriptStruct() const
{
	return FLERootMotionSource_Traversal::StaticStruct();
}

FString FLERootMotionSource_Traversal::ToSimpleString() const
{
	return FString::Printf(TEXT("[ID:%u]FLERootMotionSource_Traversal %s (%d points)"), LocalID, *InstanceName.GetPlainNameString(), Points.Num());
}
