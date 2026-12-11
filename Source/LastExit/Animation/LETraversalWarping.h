// LAST EXIT - helpers that line traversal montages up with obstacle geometry (motion warping + distance matching).

#pragma once

#include "CoreMinimal.h"

class ACharacter;
class UAnimMontage;

/** A motion-warping window found in a montage, plus the animation-space root/warp-point pose at its end. */
struct FLEWarpWindow
{
	FName TargetName;
	float StartTime = 0.f;
	float EndTime = 0.f;

	/** Warp point bone named by the notify (e.g. "attach"), or None. */
	FName WarpPointBone;

	/** True when AnimRootCS/AnimWarpPointCS are valid (bone or static warp point). */
	bool bHasWarpPoint = false;

	/** Component-space root and warp point at EndTime, evaluated on the montage's own skeleton. */
	FTransform AnimRootCS = FTransform::Identity;
	FTransform AnimWarpPointCS = FTransform::Identity;
};

namespace LETraversalWarping
{
	/** Motion-warping windows of a montage (cached per montage; computed once). */
	LASTEXIT_API const TArray<FLEWarpWindow>& GetWindows(const UAnimMontage* Montage);

	/** First window warping to TargetName, or null. */
	LASTEXIT_API const FLEWarpWindow* FindWindow(const UAnimMontage* Montage, FName TargetName);

	/**
	 * Root transform the animation expects at the end of Window when its warp point sits at DesiredWarpPoint.
	 */
	LASTEXIT_API FTransform GetRootTargetForWarpPoint(const ACharacter& Character, const FLEWarpWindow& Window, const FTransform& DesiredWarpPoint);

	/**
	 * Transform to hand to UMotionWarpingComponent for Window. The GASP montages define their warp point with the UEFN
	 * skeleton's "attach" bone; when the character's mesh has no such bone the engine cannot resolve it (it falls back to
	 * warping the root), so the root/warp-point offset is applied here instead, evaluated on the montage's own skeleton.
	 */
	LASTEXIT_API FTransform MakeGameWarpTarget(const ACharacter& Character, const FLEWarpWindow& Window, const FTransform& DesiredWarpPoint);

	/**
	 * Distance matching: the montage time at which the remaining animated root travel up to the end of Window
	 * matches the character's actual distance to where the root must be. Returns 0 when the character is further away
	 * than the animation covers (motion warping stretches the approach instead).
	 */
	LASTEXIT_API float ComputeStartTime(const ACharacter& Character, const UAnimMontage* Montage, const FLEWarpWindow& Window, const FTransform& DesiredWarpPoint);

	/**
	 * Montage time at which the traversal itself is over and control can return to the player. The Game Animation
	 * Sample montages keep running (or falling) for seconds after the traversal; GASP ends them with a Blueprint
	 * blend-out notify that is not part of this project, so the exit point is derived from the data instead:
	 *  - over an obstacle (bOverObstacle): the end of the last warping window + PostWarpTime
	 *  - onto a ledge: when the root has completed 97% of its total climb + PostWarpTime
	 * Cached per montage.
	 */
	LASTEXIT_API float ComputeExitTime(const UAnimMontage* Montage, bool bOverObstacle, float PostWarpTime = 0.2f);
}
