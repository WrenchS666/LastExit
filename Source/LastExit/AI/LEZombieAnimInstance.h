// LAST EXIT - native animation graph for zombies (Mixamo skeleton).

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNode_SequencePlayer.h"
#include "AnimNodes/AnimNode_LayeredBoneBlend.h"
#include "AnimNodes/AnimNode_TwoWayBlend.h"
#include "AI/LEAnimNode_HitFlinch.h"
#include "AI/LEAnimNode_ZombieLife.h"
#include "AI/LEZombieTypes.h"
#include "LEZombieAnimInstance.generated.h"

class UAnimSequenceBase;

/**
 * Graph (no Anim Blueprint; montage slots need Anim Blueprint subsystems a native graph does not have):
 *
 *   Life( Flinch( Lean( Action( Upper( Locomotion, UpperClip ), OneShot ) ) ) )
 *
 *   Locomotion = Blend( IdleOrTurn, Gait )
 *     IdleOrTurn = Blend( Idle, Turn )              turn-in-place clip / shuffle when the zombie rotates standing still
 *     Gait       = Blend( Blend( Walk, Jog ), Run ) three gaits weighted by the real ground speed, all driven by
 *                                                   one stride clock: the same foot is in front in every clip, so
 *                                                   blending them never tangles the legs, and one stride covers the
 *                                                   ground the blended clips cover (no sliding)
 *   Upper     = layered blend from the spine up: a hit clip on a moving zombie plays on the upper body while the
 *               legs keep walking / running
 *   Action    = full-body one-shots (attack wind-up / strike / recovery, standing hit clips, scream, knockdown fall +
 *               get-up chain, death), in and out at full weight: Life swings the body from one into the other. Placed by
 *               the world clock, so a zombie that comes into view is where the server has it
 *   Lean      = procedural lean into turns and accelerations
 *   Flinch    = procedural directional flinch on every hit (secondary detail on top of the clips)
 *   Life      = inertialization, then this zombie's own posture, twitches, looking and reaching at its prey
 */
struct FLEZombieAnimInstanceProxy : public FAnimInstanceProxy
{
	FLEZombieAnimInstanceProxy() = default;
	explicit FLEZombieAnimInstanceProxy(UAnimInstance* InAnimInstance) : FAnimInstanceProxy(InAnimInstance) {}

	virtual void Initialize(UAnimInstance* InAnimInstance) override;
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual FAnimNode_Base* GetCustomRootNode() override { return &Life; }
	virtual void GetCustomNodes(TArray<FAnimNode_Base*>& OutNodes) override;

	FAnimNode_SequencePlayer_Standalone Idle;
	FAnimNode_SequencePlayer_Standalone Turn;
	FAnimNode_SequencePlayer_Standalone Walk;
	FAnimNode_SequencePlayer_Standalone Jog;
	FAnimNode_SequencePlayer_Standalone Run;
	FAnimNode_SequencePlayer_Standalone UpperClip;
	FAnimNode_SequencePlayer_Standalone OneShot;
	FAnimNode_TwoWayBlend IdleTurnBlend;  // A = idle, B = turn
	FAnimNode_TwoWayBlend WalkJogBlend;   // A = walk, B = jog
	FAnimNode_TwoWayBlend GaitBlend;      // A = WalkJog, B = run
	FAnimNode_TwoWayBlend LocoBlend;      // A = IdleTurn, B = gait
	FAnimNode_LayeredBoneBlend UpperLayer; // base = locomotion, layer 0 = UpperClip from the spine up
	FAnimNode_TwoWayBlend ActionBlend;    // A = UpperLayer, B = OneShot
	FLEAnimNode_HitFlinch Lean;           // Source = ActionBlend
	FLEAnimNode_HitFlinch Flinch;         // Source = Lean
	FLEAnimNode_ZombieLife Life;          // Source = Flinch (root)
	uint32 PlayedOneShotSerial = 0;
	uint32 PlayedUpperSerial = 0;
	bool bPhaseApplied = false;
	bool bUpperLayerReady = false;
};

UCLASS(Transient, NotBlueprintable)
class LASTEXIT_API ULEZombieAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> IdleSequence;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> TurnSequence;   // turning right in place
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> TurnLeftSequence;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> WalkSequence;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> JogSequence;
	UPROPERTY(Transient) TObjectPtr<UAnimSequenceBase> RunSequence;

	/** Speeds (cm/s) the gait clips are authored at; the play rate follows the real speed. */
	float WalkAnimSpeed = 110.f;
	float JogAnimSpeed = 260.f;
	float RunAnimSpeed = 450.f;
	/** Degrees per second the turn clip turns at. */
	float TurnAnimYawRate = 90.f;

	/** Per-zombie variety (from the replicated variant seed): playback rate scale and idle start phase. */
	float RateScale = 1.f;
	float PhaseOffset = 0.f;

	/** Posture and habits of this zombie, the same on every machine (seeded stream). */
	void SetPersonality(FRandomStream& Rng, float InHuntSpeed);

	/** The next pose takes over from the one on screen with its momentum (FLEAnimNode_ZombieLife). HalfLife in seconds: a blow
	 *  0.035, an attack 0.08, back to walking 0.12. */
	void SwingInto(float HalfLife) { PoseHalfLife = HalfLife; ++PoseSwingSerial; }

	/** The next pose takes over from this one (local transforms by mesh bone): a body that was physics until now. */
	void TakePose(TArray<FTransform>&& Local) { TakenPose = MoveTemp(Local); }
	TArray<FTransform> TakenPose;

	/** What a shot leaves behind for as long as it stands: a leg that limps, an arm that hangs, a head on one side. */
	void Wound(ELEHitRegion Region);

	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie") float GetLookAlpha() const { return LookAlpha; }
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie") float GetReachAlpha() const { return ReachAlpha; }

	/** Starts the procedural flinch. TravelDirection: world direction the hit travelled (from the shooter). */
	void TriggerFlinch(const FVector& TravelDirection, bool bHead, bool bHeavy);

	/** Full-body one-shot. StartTime skips into the clip; Next (optional) plays right after it (fall -> get up). */
	void PlayOneShot(UAnimSequenceBase* Sequence, bool bHoldLastFrame, float PlayRate = 1.f, float StartTime = 0.f,
		UAnimSequenceBase* Next = nullptr, float NextRate = 1.f, float EndTime = -1.f, float NextDelay = 0.f, float HalfLife = 0.08f, float Delay = 0.f);

	/** Ends the current one-shot early with a blend out (cancelled attack). */
	void StopOneShot(float BlendOut = 0.2f);

	/** Hit clip on the upper body only (legs keep the locomotion). */
	void PlayUpperBody(UAnimSequenceBase* Sequence, float PlayRate = 1.f);

	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	bool IsPlayingOneShot() const { return OneShotSequence != nullptr && (bOneShotHold || OneShotElapsed < OneShotLength || QueuedSequence != nullptr); }

	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	FString GetOneShotName() const { return IsPlayingOneShot() ? OneShotSequence->GetName() : FString(); }

	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	float GetTimeSinceFlinch() const { return FlinchTime; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	float GetFlinchAngle() const { return FMath::RadiansToDegrees(FlinchAngle); }

	/** Gait weights for tests: walk, jog, run (sum 1 while moving) and the walk play rate. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	FVector GetGaitWeights() const { return GaitWeights; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	float GetDominantGaitRate() const { return DominantRate; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	float GetTurnAlpha() const { return TurnAlpha; }

	/** Ground speed the feet show (blend of each gait's play rate x authored speed); vs. the real speed = foot sliding. */
	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	float GetAnimatedGroundSpeed() const { return AnimatedGroundSpeed; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	float GetLocomotionAlpha() const { return LocoAlpha; }

	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	FString GetIdleName() const { return IdleSequence ? IdleSequence->GetName() : FString(); }

	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	FString GetUpperBodyName() const { return UpperSequence && UpperElapsed < UpperLength ? UpperSequence->GetName() : FString(); }

	UFUNCTION(BlueprintPure, Category = "LastExit|Zombie")
	float GetUpperBodyAlpha() const { return UpperAlpha; }

	// Read by the proxy (game thread -> worker thread copy in PreUpdate).
	float Speed = 0.f;
	float YawRate = 0.f;
	float ActionAlpha = 0.f;
	float UpperAlpha = 0.f;
	float TurnAlpha = 0.f;
	float WalkJogAlpha = 0.f;
	float GaitAlpha = 0.f;
	float LocoAlpha = 0.f;
	float WalkRate = 1.f, JogRate = 1.f, RunRate = 1.f, TurnRate = 1.f;
	bool bTurnLeft = false;
	FVector GaitWeights = FVector::ZeroVector;
	float DominantRate = 1.f;
	float AnimatedGroundSpeed = 0.f;
	FVector FlinchAxis = FVector::RightVector;
	float FlinchAngle = 0.f;
	float FlinchTwist = 0.f;
	float FlinchHeadBias = 0.f;
	FVector LeanAxis = FVector::RightVector;
	float LeanAngle = 0.f;
	double StrideClock = 0.0; // strides since it began to move
	FLEGaitClip WalkGait, JogGait, RunGait;
	uint32 PoseSwingSerial = 0;
	float PoseHalfLife = 0.1f;
	float LifeWeight = 1.f;
	float Hunch = 0.f, Slant = 0.f;
	FVector HeadTurn = FVector::ZeroVector;
	FVector LookPoint = FVector::ZeroVector;  // component space
	FVector ReachPoint = FVector::ZeroVector;
	float LookAlpha = 0.f;
	float ReachAlpha = 0.f;
	float ReachArms[2] = { 1.f, 1.f };
	float DeadArms[2] = { 0.f, 0.f }; // 1: hangs, never reaches

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> OneShotSequence;
	float OneShotRate = 1.f;
	float OneShotStart = 0.f;
	float OneShotTime = 0.f; // where in the clip it is
	uint32 OneShotSerial = 0;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> UpperSequence;
	float UpperRate = 1.f;
	uint32 UpperSerial = 0;

	/** Name of the first spine bone (upper-body layer branch), found from the mesh. */
	FName SpineBone;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FLEZombieAnimInstanceProxy(this); }
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	void UpdateLife(float Dt);

	float HuntSpeed = 120.f;      // faster than its stroll: it is after somebody
	float BaseHunch = 0.f, BaseSlant = 0.f, Limp = 0.f, TwitchEvery = 5.f;
	float LimpSide = 1.f;
	FVector BaseHead = FVector::ZeroVector;
	FVector Twitch = FVector::ZeroVector, TwitchAim = FVector::ZeroVector;
	float TwitchTimer = 3.f, TwitchHold = 0.f, LifeTime = 0.f, SearchTimer = 0.f;
	TWeakObjectPtr<const AActor> Prey;

	float OneShotElapsed = 0.f;
	float OneShotLength = 0.f;
	float OneShotEnd = 0.f; // where in the clip it stops
	bool bOneShotHold = false;
	double OneShotBegan = 0.0; // world time
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> QueuedSequence;
	float QueuedRate = 1.f;

	float UpperElapsed = 0.f;
	double UpperBegan = 0.0;
	float UpperLength = 0.f;

	float LastYaw = 0.f;
	bool bHasLastYaw = false;
	FVector LastVelocity = FVector::ZeroVector;
	float SmoothedAccel = 0.f;

	// Flinch envelope (game thread)
	float FlinchTime = 1000.f;
	float FlinchRise = 0.07f;
	float FlinchDecay = 0.35f;
	float FlinchMaxAngle = 0.f;
	float FlinchMaxTwist = 0.f;
};
