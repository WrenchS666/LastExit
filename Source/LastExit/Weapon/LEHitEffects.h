// LAST EXIT - what a hit looks and sounds like on this machine: blood, holes, the slap of it. Cosmetic, never replicated.

#pragma once

#include "CoreMinimal.h"
#include "AI/LEZombieTypes.h"
#include "GameFramework/Actor.h"
#include "LEHitEffects.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;

/** A burst of blood drops: they fly, fall and are gone. */
UCLASS(NotPlaceable, Transient)
class LASTEXIT_API ALEBloodSpray : public AActor
{
	GENERATED_BODY()

public:
	ALEBloodSpray();
	void Burst(const FVector& Direction, int32 Count, const FVector2f& Speed, float Cone);
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Drops;
	struct FDrop { FVector Place; FVector Velocity; float Size; };
	TArray<FDrop> Flying;
	float Age = 0.f;
};

namespace LEHitEffects
{
	/** A bullet goes into a body: mist and drops both ways, a hole that stays on it, the wall and the ground behind it, and
	 *  the sound of the place that was hit. bOwnShot: the shooter's own machine hears it over the shot. */
	void Bullet(const UObject* WorldContext, const FVector& At, const FVector& Normal, const FVector& Direction, AActor* Target, FName Bone, ELEHitRegion Region, bool bOwnShot);

	/** A boot meets a body. The kicker hears it at once (bPredicted); the answer of the server then stays silent for them. */
	void Boot(const UObject* WorldContext, const FVector& At, bool bPredicted = false);
}
