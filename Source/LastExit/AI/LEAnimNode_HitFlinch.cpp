#include "AI/LEAnimNode_HitFlinch.h"

#include "Animation/AnimInstanceProxy.h"
#include "BonePose.h"

namespace
{
	/** Mixamo bones import as "mixamorig:Spine1" (or with '_' in place of ':'); compare the part after the prefix. */
	FString ShortBoneName(const FName& Name)
	{
		FString S = Name.ToString();
		int32 Colon = INDEX_NONE;
		if (S.FindLastChar(TEXT(':'), Colon))
		{
			return S.Mid(Colon + 1);
		}
		if (S.StartsWith(TEXT("mixamorig_")))
		{
			return S.Mid(10);
		}
		return S;
	}

	// Share of the bend each bone takes: torso hits / head hits. Each column sums to 1.
	constexpr float TorsoWeights[5] = { 0.15f, 0.20f, 0.25f, 0.15f, 0.25f };
	constexpr float HeadWeights[5] = { 0.04f, 0.06f, 0.10f, 0.30f, 0.50f };
	constexpr float TwistWeights[5] = { 0.30f, 0.35f, 0.35f, 0.f, 0.f };
}

void FLEAnimNode_HitFlinch::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	FAnimNode_Base::Initialize_AnyThread(Context);
	Source.Initialize(Context);
}

void FLEAnimNode_HitFlinch::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context)
{
	Source.CacheBones(Context);
	Chain.Reset();
	const FBoneContainer& Bones = Context.AnimInstanceProxy->GetRequiredBones();
	const FReferenceSkeleton& Ref = Bones.GetReferenceSkeleton();
	static const TCHAR* Names[5] = { TEXT("Spine"), TEXT("Spine1"), TEXT("Spine2"), TEXT("Neck"), TEXT("Head") };
	for (int32 k = 0; k < 5; ++k)
	{
		for (int32 i = 0; i < Ref.GetNum(); ++i)
		{
			if (ShortBoneName(Ref.GetBoneName(i)).Equals(Names[k], ESearchCase::IgnoreCase))
			{
				const FCompactPoseBoneIndex Compact = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(i));
				if (Compact.GetInt() != INDEX_NONE)
				{
					FChainEntry Entry;
					Entry.Index = Compact;
					Entry.Kind = static_cast<EChainBone>(k);
					Chain.Add(Entry);
				}
				break;
			}
		}
	}
	// Parents first (the bend accumulates down the chain).
	Chain.Sort([](const FChainEntry& A, const FChainEntry& B) { return A.Index.GetInt() < B.Index.GetInt(); });
}

void FLEAnimNode_HitFlinch::Update_AnyThread(const FAnimationUpdateContext& Context)
{
	Source.Update(Context);
}

void FLEAnimNode_HitFlinch::Evaluate_AnyThread(FPoseContext& Output)
{
	Source.Evaluate(Output);
	if (Chain.Num() == 0 || (FMath::Abs(Angle) < 0.002f && FMath::Abs(Twist) < 0.002f))
	{
		return;
	}
	// Component-space rotations of the unmodified pose: each bone's local delta is the component-space bend
	// expressed in its parent's frame, so the bend adds up along the chain like a real lean.
	FCSPose<FCompactPose> CSPose;
	CSPose.InitPose(Output.Pose);
	const FVector Up = FVector::UpVector;
	const float Bias = FMath::Clamp(HeadBias, 0.f, 1.f);
	for (const FChainEntry& Entry : Chain)
	{
		const int32 k = static_cast<int32>(Entry.Kind);
		const float W = FMath::Lerp(TorsoWeights[k], HeadWeights[k], Bias);
		const FQuat Bend(Axis, Angle * W);
		const FQuat Turn(Up, Twist * TwistWeights[k]);
		const FQuat Delta = Turn * Bend;
		const FCompactPoseBoneIndex Parent = Output.Pose.GetParentBoneIndex(Entry.Index);
		const FQuat ParentRot = Parent.GetInt() != INDEX_NONE ? CSPose.GetComponentSpaceTransform(Parent).GetRotation() : FQuat::Identity;
		const FQuat LocalDelta = ParentRot.Inverse() * Delta * ParentRot;
		FTransform& Bone = Output.Pose[Entry.Index];
		Bone.SetRotation((LocalDelta * Bone.GetRotation()).GetNormalized());
	}
}
