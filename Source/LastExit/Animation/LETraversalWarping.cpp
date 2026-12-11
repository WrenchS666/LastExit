#include "Animation/LETraversalWarping.h"

#include "Animation/AnimMontage.h"
#include "Animation/Skeleton.h"
#include "AnimNotifyState_MotionWarping.h"
#include "BoneContainer.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "MotionWarpingComponent.h"
#include "RootMotionModifier.h"

namespace LETraversalWarping
{
	struct FMontageCache
	{
		TArray<FLEWarpWindow> Windows;
	};

	static TMap<TWeakObjectPtr<const UAnimMontage>, FMontageCache>& GetCache()
	{
		static TMap<TWeakObjectPtr<const UAnimMontage>, FMontageCache> Cache;
		return Cache;
	}

	static bool EvaluateBoneCS(const UAnimMontage* Montage, FName BoneName, float Time, FTransform& OutRootCS, FTransform& OutBoneCS)
	{
		USkeleton* Skeleton = Montage ? Montage->GetSkeleton() : nullptr;
		if (!Skeleton)
		{
			return false;
		}
		const FReferenceSkeleton& RefSkeleton = Skeleton->GetReferenceSkeleton();
		const int32 BoneIndex = RefSkeleton.FindBoneIndex(BoneName);
		if (BoneIndex == INDEX_NONE)
		{
			return false;
		}

		TArray<FBoneIndexType> Required = { 0, static_cast<FBoneIndexType>(BoneIndex) };
		RefSkeleton.EnsureParentsExistAndSort(Required);
		FBoneContainer Bones(Required, UE::Anim::FCurveFilterSettings(UE::Anim::ECurveFilterMode::DisallowAll), *Skeleton);

		FCSPose<FCompactPose> Pose;
		UMotionWarpingUtilities::ExtractComponentSpacePose(Montage, Bones, Time, false, Pose);

		const FCompactPoseBoneIndex RootCompact = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(0));
		const FCompactPoseBoneIndex BoneCompact = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(BoneIndex));
		if (!RootCompact.IsValid() || !BoneCompact.IsValid())
		{
			return false;
		}
		OutRootCS = Pose.GetComponentSpaceTransform(RootCompact);
		OutBoneCS = Pose.GetComponentSpaceTransform(BoneCompact);
		return true;
	}

	const TArray<FLEWarpWindow>& GetWindows(const UAnimMontage* Montage)
	{
		static const TArray<FLEWarpWindow> Empty;
		if (!Montage)
		{
			return Empty;
		}
		if (const FMontageCache* Found = GetCache().Find(Montage))
		{
			return Found->Windows;
		}

		FMontageCache& Entry = GetCache().Add(Montage);
		TArray<FMotionWarpingWindowData> RawWindows;
		UMotionWarpingUtilities::GetMotionWarpingWindowsFromAnimation(Montage, RawWindows);
		for (const FMotionWarpingWindowData& Raw : RawWindows)
		{
			const URootMotionModifier_Warp* Warp = Raw.AnimNotify ? Cast<URootMotionModifier_Warp>(Raw.AnimNotify->RootMotionModifier) : nullptr;
			if (!Warp)
			{
				continue;
			}
			FLEWarpWindow& Window = Entry.Windows.AddDefaulted_GetRef();
			Window.TargetName = Warp->WarpTargetName;
			Window.StartTime = Raw.StartTime;
			Window.EndTime = Raw.EndTime;

			if (Warp->WarpPointAnimProvider == EWarpPointAnimProvider::Bone)
			{
				Window.WarpPointBone = Warp->WarpPointAnimBoneName;
				Window.bHasWarpPoint = EvaluateBoneCS(Montage, Warp->WarpPointAnimBoneName, Raw.EndTime, Window.AnimRootCS, Window.AnimWarpPointCS);
			}
			else if (Warp->WarpPointAnimProvider == EWarpPointAnimProvider::Static)
			{
				Window.bHasWarpPoint = true;
				Window.AnimRootCS = UMotionWarpingUtilities::ExtractRootTransformFromAnimation(Montage, Raw.EndTime);
				Window.AnimWarpPointCS = Warp->WarpPointAnimTransform;
			}
		}
		return Entry.Windows;
	}

	const FLEWarpWindow* FindWindow(const UAnimMontage* Montage, FName TargetName)
	{
		for (const FLEWarpWindow& Window : GetWindows(Montage))
		{
			if (Window.TargetName == TargetName)
			{
				return &Window;
			}
		}
		return nullptr;
	}

	static FTransform GetRootRelativeToWarpPoint(const ACharacter& Character, const FLEWarpWindow& Window)
	{
		if (!Window.bHasWarpPoint)
		{
			return FTransform::Identity;
		}
		// Same maths as UMotionWarpingUtilities::CalculateRootTransformRelativeToWarpPointAtTime (Y-forward anim -> X-forward actor).
		const FTransform MeshRotInverse(Character.GetBaseRotationOffset().Inverse());
		const FTransform Root = MeshRotInverse * Window.AnimRootCS;
		const FTransform WarpPoint = MeshRotInverse * Window.AnimWarpPointCS;
		return Root.GetRelativeTransform(WarpPoint);
	}

	FTransform GetRootTargetForWarpPoint(const ACharacter& Character, const FLEWarpWindow& Window, const FTransform& DesiredWarpPoint)
	{
		return GetRootRelativeToWarpPoint(Character, Window) * DesiredWarpPoint;
	}

	FTransform MakeGameWarpTarget(const ACharacter& Character, const FLEWarpWindow& Window, const FTransform& DesiredWarpPoint)
	{
		const USkeletalMeshComponent* Mesh = Character.GetMesh();
		const bool bEngineResolvesBone = Window.WarpPointBone.IsNone() || (Mesh && Mesh->GetBoneIndex(Window.WarpPointBone) != INDEX_NONE);
		if (bEngineResolvesBone)
		{
			return DesiredWarpPoint;
		}
		return GetRootTargetForWarpPoint(Character, Window, DesiredWarpPoint);
	}

	float ComputeStartTime(const ACharacter& Character, const UAnimMontage* Montage, const FLEWarpWindow& Window, const FTransform& DesiredWarpPoint)
	{
		if (!Montage || Window.EndTime <= 0.f)
		{
			return 0.f;
		}
		const FVector RootTarget = GetRootTargetForWarpPoint(Character, Window, DesiredWarpPoint).GetLocation();
		const FVector Feet = Character.GetActorLocation() - FVector(0.f, 0.f, Character.GetSimpleCollisionHalfHeight());
		const float Needed = FVector::Dist2D(RootTarget, Feet);

		const float MaxStart = Window.StartTime > 0.f ? FMath::Min(Window.StartTime, Window.EndTime * 0.8f) : Window.EndTime * 0.5f;
		const float FullTravel = UMotionWarpingUtilities::ExtractRootMotionFromAnimation(Montage, 0.f, Window.EndTime).GetLocation().Size2D();
		if (Needed >= FullTravel || FullTravel < 1.f)
		{
			return 0.f;
		}

		constexpr int32 Steps = 24;
		float PrevTime = 0.f;
		float PrevTravel = FullTravel;
		for (int32 Step = 1; Step <= Steps; ++Step)
		{
			const float Time = MaxStart * Step / Steps;
			const float Travel = UMotionWarpingUtilities::ExtractRootMotionFromAnimation(Montage, Time, Window.EndTime).GetLocation().Size2D();
			if (Travel <= Needed)
			{
				const float Alpha = FMath::IsNearlyEqual(PrevTravel, Travel) ? 0.f : (PrevTravel - Needed) / (PrevTravel - Travel);
				return FMath::Lerp(PrevTime, Time, FMath::Clamp(Alpha, 0.f, 1.f));
			}
			PrevTime = Time;
			PrevTravel = Travel;
		}
		return MaxStart;
	}

	float ComputeExitTime(const UAnimMontage* Montage, bool bOverObstacle, float PostWarpTime)
	{
		if (!Montage)
		{
			return 0.f;
		}
		static TMap<TPair<TWeakObjectPtr<const UAnimMontage>, bool>, float> Cache;
		const TPair<TWeakObjectPtr<const UAnimMontage>, bool> Key(Montage, bOverObstacle);
		if (const float* Found = Cache.Find(Key))
		{
			return *Found;
		}

		const float Length = Montage->GetPlayLength();
		float LastWindowEnd = 0.f;
		for (const FLEWarpWindow& Window : GetWindows(Montage))
		{
			LastWindowEnd = FMath::Max(LastWindowEnd, Window.EndTime);
		}

		float Exit = Length;
		if (bOverObstacle)
		{
			Exit = LastWindowEnd > 0.f ? LastWindowEnd + PostWarpTime : Length;
		}
		else
		{
			const float TotalRise = UMotionWarpingUtilities::ExtractRootMotionFromAnimation(Montage, 0.f, Length).GetLocation().Z;
			if (TotalRise > 10.f)
			{
				for (float Time = LastWindowEnd; Time <= Length; Time += 0.05f)
				{
					if (UMotionWarpingUtilities::ExtractRootMotionFromAnimation(Montage, 0.f, Time).GetLocation().Z >= TotalRise * 0.97f)
					{
						Exit = Time + PostWarpTime;
						break;
					}
				}
			}
		}
		Exit = FMath::Clamp(Exit, FMath::Min(LastWindowEnd + 0.05f, Length), Length);
		Cache.Add(Key, Exit);
		return Exit;
	}
}
