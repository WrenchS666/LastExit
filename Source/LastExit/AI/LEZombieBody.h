// LAST EXIT - a zombie's body as physics: takes bullets where they land, falls, lies, dies, gets up.

#pragma once

#include "CoreMinimal.h"
#include "AI/LEZombieTypes.h"
#include "Components/ActorComponent.h"
#include "LEZombieBody.generated.h"

class ALEZombieCharacter;
class UAnimSequenceBase;
class USkeletalMeshComponent;

/** How a body lies, in the order of ALEZombieCharacter::GetUps. */
UENUM(BlueprintType)
enum class ELELie : uint8 { Back, Face, Left, Right };

/** The first pose of a get-up clip, in component space: where its hips are and which way the head lies from them. */
struct FLELyingPose
{
	FVector2D Hips = FVector2D::ZeroVector;
	float Yaw = 90.f;
	static FLELyingPose Measure(const UAnimSequenceBase* Clip);
};

/**
 * Physics of one zombie on this machine. Asleep (no tick, no cost) until something hits it.
 *
 *   Animated  the clips have the body
 *   Struck    the part that was hit (all above the hips, or one leg) is physics for half a second: motors in its joints pull it
 *             back into the clip, so an arm flies off its line and returns, a chest is punched back
 *   Limp      the whole body is physics. Its muscles (the same motors) still follow the fall clip chosen for the wound and let go
 *             within tenths of a second: it folds round a belly shot and drops straight down from one through the head
 *   Still     a corpse that has come to rest: frozen until the next bullet
 *
 * Who falls, dies and gets up is the server's decision (ALEZombieCharacter). While limp, the server's capsule follows its
 * hips; on clients the hips are drawn towards the replicated capsule, so everyone has the body in the same place.
 */
UCLASS(Transient)
class LASTEXIT_API ULEZombieBody : public UActorComponent
{
	GENERATED_BODY()

public:
	ULEZombieBody();

	/** A bullet (or anything with a point and a direction) meets the body. Cosmetic, each machine for itself. */
	void Strike(FName Bone, const FVector& At, const FVector& Direction, ELEHitRegion Region);

	/** The body stops standing. Push: speed (cm/s) the blow gives all of it. */
	void GoLimp(const FVector& Push, ELEHitRegion Region, bool bDead);

	/** Limp already, and now nothing holds it any more. */
	void Die(ELEHitRegion Region);

	/** Moves a limp body (a boot). */
	void Shove(const FVector& Speed);

	/** Back to the clips, from the pose it lies in. The capsule stands where the clip needs it (GetStance). */
	void Rise();

	bool IsLimp() const { return Mode == EMode::Limp || Mode == EMode::Still; }
	bool IsSimulating() const { return Mode == EMode::Struck || Mode == EMode::Limp; }
	bool IsStill() const { return Mode == EMode::Still; }
	/** Seconds the limp body has hardly moved. */
	float GetRestTime() const { return RestTime; }
	float GetLimpTime() const { return IsLimp() ? Age : 0.f; }

	ELELie ReadLie() const;
	/** Where the actor has to stand, and face, for Clip to begin in the pose the body lies in. */
	FTransform GetStance(const UAnimSequenceBase* Clip) const;
	FVector GetHips() const;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;

private:
	enum class EMode : uint8 { Animated, Struck, Limp, Still };
	enum class EGroup : uint8 { Trunk, Head, ArmLeft, ArmRight, LegLeft, LegRight };
	struct FPart { FName Root; float Age = 0.f; float Length = 0.5f; bool bOn = false; };

	ALEZombieCharacter* GetZombie() const;
	USkeletalMeshComponent* GetBody() const;
	bool Prepare();
	void StartMotors();
	void SetMuscles(TFunctionRef<float(EGroup)> Strength);
	void StopStruck();
	void TickStruck(float Dt);
	void TickLimp(float Dt);
	void Wake();
	void Freeze();
	float MassAt(FName Bone) const;

	EMode Mode = EMode::Animated;
	FPart Parts[3]; // above the hips, left leg, right leg
	FName HipsBone, HeadBone;
	TArray<EGroup> Groups; // of each constraint
	FVector FrontLocal = FVector::ForwardVector, LeftLocal = FVector::RightVector; // the hips' front and left, in their bone's space
	ELEHitRegion Wound = ELEHitRegion::None;
	float Age = 0.f;
	float RestTime = 0.f;
	float MuscleAge = 0.f;
	int32 Freezing = 0;
	bool bDead = false;
	bool bPrepared = false;
	uint8 OldTickOption = 0;
};
