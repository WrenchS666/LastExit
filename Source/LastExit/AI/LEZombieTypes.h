// LAST EXIT - shared zombie types (population zones, behaviours, replicated hit reactions).

#pragma once

#include "CoreMinimal.h"
#include "LEZombieTypes.generated.h"

/** Kind of place a population zone covers. The director scales each zone's numbers by a per-area density. */
UENUM(BlueprintType)
enum class ELEZoneArea : uint8
{
	Street,
	Intersection,
	Alley,
	Apartment,      // apartment interior, one storey
	Shop,           // shop floor / upstairs corridor
	Industrial,     // warehouse floor and mezzanine
	Yard,           // container yards, loading docks
	Parking,        // wreck clusters / vehicle lots
	Rooftop,
	Shanty,
	Plaza,
	Guard           // a small zone around an important location
};

/** What a zombie does while it has no target. Chase/attack/search are the same for all of them. */
UENUM(BlueprintType)
enum class ELEZombieBehavior : uint8
{
	Wanderer,      // walks between random points around its home
	Idler,         // stands (or feeds) on the spot, turns now and then
	Group,         // follows a group leader through the streets
	Guard,         // stays near its post, short patrols
	Investigator   // wanders, hears further, drifts towards noises
};

/** Weights of the behaviours a zone spawns (normalised when used). */
USTRUCT(BlueprintType)
struct FLEZombieBehaviorMix
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie") float Wanderer = 0.4f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie") float Idler = 0.3f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie") float Group = 0.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie") float Guard = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Zombie") float Investigator = 0.1f;

	ELEZombieBehavior Pick(FRandomStream& Rng) const;
};

/** Distance tier the server assigns to every zombie (0 = near a player / in combat ... 3 = far). */
UENUM(BlueprintType)
enum class ELEZombieLOD : uint8
{
	Near,
	Mid,
	Far,
	Dormant
};

/**
 * Last hit reaction, replicated as state (not an RPC): Serial changes on every reaction, so every client plays each
 * one it receives, late joiners do not replay old ones (the serial is remembered when it first arrives) and nothing is
 * lost to an unreliable multicast being dropped. 4 bytes.
 */
USTRUCT(BlueprintType)
struct FLEZombieHitReact
{
	GENERATED_BODY()

	/** Incremented by the server for each reaction (0 = none yet). */
	UPROPERTY()
	uint8 Serial = 0;

	/** Direction the hit travelled, as yaw relative to the zombie's facing, quantised to 256 steps. */
	UPROPERTY()
	uint8 DirectionByte = 0;

	/** Bit 0: head, 1: heavy, 2: full-body clip, 3: knockdown (fall + get up), 4: leg, 5: arm, 6: upper-body clip
	 *  (moving zombie: clip on the spine only, legs keep walking). */
	UPROPERTY()
	uint8 Flags = 0;

	/** Knockdown variant (which fall / get-up pair) or 0. */
	UPROPERTY()
	uint8 Variant = 0;

	/** Knockdown: tenths of a second the zombie lies stunned between the fall and the get-up. */
	UPROPERTY()
	uint8 HoldTenths = 0;

	static constexpr uint8 FlagHead = 1;
	static constexpr uint8 FlagHeavy = 2;
	static constexpr uint8 FlagClip = 4;
	static constexpr uint8 FlagKnockdown = 8;
	static constexpr uint8 FlagLeg = 16;
	static constexpr uint8 FlagArm = 32;
	static constexpr uint8 FlagUpperBody = 64;

	float GetRelativeYaw() const { return static_cast<float>(DirectionByte) * (360.f / 256.f); }
	static uint8 QuantizeYaw(float Yaw) { return static_cast<uint8>(FMath::RoundToInt(FRotator::ClampAxis(Yaw) * (256.f / 360.f)) & 0xFF); }
};

/** Which side the hit came from, derived from the relative yaw of the shot direction. */
UENUM(BlueprintType)
enum class ELEHitSide : uint8
{
	Front,  // shot from the front (travels backwards through the zombie)
	Back,
	Left,
	Right
};

namespace LEZombie
{
	/** RelativeYaw: yaw of the shot's travel direction relative to the zombie's facing (0 = travelling forward,
	 *  i.e. shot from behind). */
	inline ELEHitSide SideFromTravelYaw(float RelativeYaw)
	{
		const float Y = static_cast<float>(FRotator::NormalizeAxis(RelativeYaw));
		if (FMath::Abs(Y) >= 135.f) { return ELEHitSide::Front; }   // travelling backwards: came from the front
		if (FMath::Abs(Y) <= 45.f) { return ELEHitSide::Back; }
		return Y > 0.f ? ELEHitSide::Left : ELEHitSide::Right;     // travelling to the right: came from the left
	}
}

/** Body part a hit landed on (from the hit bone, or the impact height when there is none). */
enum class ELEHitPart : uint8
{
	Torso,
	Head,
	Arm,
	Leg
};

/**
 * Replicated attack state: which attack and when its phases change, so every machine plays the same wind-up /
 * strike / recovery without an RPC per phase. 3 bytes.
 */
USTRUCT(BlueprintType)
struct FLEZombieAttackRep
{
	GENERATED_BODY()

	/** Changes on every attack (0 = none yet). */
	UPROPERTY()
	uint8 Serial = 0;

	/** Index into the zombie's attack set (see ALEZombieCharacter::Attacks). */
	UPROPERTY()
	uint8 Index = 0;

	/** 1 = the attack was cancelled (heavy hit / knockdown): clients stop the clip. */
	UPROPERTY()
	uint8 bCancelled = 0;
};
