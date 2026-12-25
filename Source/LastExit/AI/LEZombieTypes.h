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

/** Where a hit landed, or what else threw the body. Left and right are the zombie's own. */
UENUM(BlueprintType)
enum class ELEHitRegion : uint8
{
	None,       // no single place: swept off its feet, an explosion
	Head,
	Chest,
	Belly,
	ArmLeft,
	ArmRight,
	LegLeft,
	LegRight,
	Boot        // a player's kick
};

/**
 * Last hit reaction, replicated as state (not an RPC): Serial changes on every reaction, so every client plays each
 * one it receives, late joiners do not replay old ones (the serial is remembered when it first arrives) and nothing is
 * lost to an unreliable multicast being dropped. 6 bytes.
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

	/** Bit 0: heavy, 1: full-body clip, 2: knockdown (fall + get up), 3: upper-body clip (moving zombie: clip on the
	 *  spine only, legs keep walking). */
	UPROPERTY()
	uint8 Flags = 0;

	UPROPERTY()
	ELEHitRegion Region = ELEHitRegion::None;

	/** Knockdown variant (which fall / get-up pair) or 0. */
	UPROPERTY()
	uint8 Variant = 0;

	/** Knockdown: tenths of a second the zombie lies stunned between the fall and the get-up. */
	UPROPERTY()
	uint8 HoldTenths = 0;

	static constexpr uint8 FlagHeavy = 1;
	static constexpr uint8 FlagClip = 2;
	static constexpr uint8 FlagKnockdown = 4;
	static constexpr uint8 FlagUpperBody = 8;
	static constexpr uint8 FlagLimp = 16; // the fall is physics (ULEZombieBody); Variant: the clip its muscles follow

	float GetRelativeYaw() const { return static_cast<float>(DirectionByte) * (360.f / 256.f); }
	static uint8 QuantizeYaw(float Yaw) { return static_cast<uint8>(FMath::RoundToInt(FRotator::ClampAxis(Yaw) * (256.f / 360.f)) & 0xFF); }
};

/**
 * Whether the body is on the ground as physics, and how it got up: state, so a client that missed the fall (or has only just
 * seen this zombie) ends up with the same thing. The place comes with the actor's own movement. 3 bytes.
 */
USTRUCT(BlueprintType)
struct FLEZombiePosture
{
	GENERATED_BODY()

	UPROPERTY()
	uint8 Serial = 0;

	UPROPERTY()
	uint8 bDown = 0;

	/** ELELie it got up from. */
	UPROPERTY()
	uint8 Lie = 0;
};

/** What a hit in one place does: share of the weapon's damage, and of the balance (100) it costs. */
USTRUCT(BlueprintType)
struct FLEZombieWound
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Zombie") float Damage = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Zombie") float Balance = 35.f;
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

	inline bool IsLeg(ELEHitRegion R) { return R == ELEHitRegion::LegLeft || R == ELEHitRegion::LegRight; }
	inline bool IsArm(ELEHitRegion R) { return R == ELEHitRegion::ArmLeft || R == ELEHitRegion::ArmRight; }
	constexpr uint16 Bit(ELEHitRegion R) { return static_cast<uint16>(1u << static_cast<uint8>(R)); }
	constexpr uint8 Bit(ELEHitSide S) { return static_cast<uint8>(1u << static_cast<uint8>(S)); }
}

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
