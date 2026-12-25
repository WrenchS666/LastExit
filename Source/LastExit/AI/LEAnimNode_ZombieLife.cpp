#include "AI/LEAnimNode_ZombieLife.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "BonePose.h"

namespace LEZombieBones
{
	FString Short(const FName& Name)
	{
		FString S = Name.ToString();
		int32 Colon = INDEX_NONE;
		if (S.FindLastChar(TEXT(':'), Colon))
		{
			return S.Mid(Colon + 1);
		}
		S.RemoveFromStart(TEXT("mixamorig_"));
		return S;
	}

	int32 Find(const FReferenceSkeleton& Ref, const TCHAR* Name)
	{
		for (int32 i = 0; i < Ref.GetNum(); ++i)
		{
			if (Short(Ref.GetBoneName(i)).Equals(Name, ESearchCase::IgnoreCase))
			{
				return i;
			}
		}
		return INDEX_NONE;
	}

	FTransform Component(const FCompactPose& P, FCompactPoseBoneIndex Bone)
	{
		FTransform T = P[Bone];
		for (FCompactPoseBoneIndex Parent = P.GetParentBoneIndex(Bone); Parent.GetInt() != INDEX_NONE; Parent = P.GetParentBoneIndex(Parent))
		{
			T = T * P[Parent];
		}
		return T;
	}

	/** Turns a bone (and what hangs on it) by a component-space rotation. */
	void Turn(FCompactPose& P, FCompactPoseBoneIndex Bone, const FQuat& Delta)
	{
		const FCompactPoseBoneIndex Parent = P.GetParentBoneIndex(Bone);
		const FQuat ParentRot = Parent.GetInt() != INDEX_NONE ? Component(P, Parent).GetRotation() : FQuat::Identity;
		P[Bone].SetRotation((ParentRot.Inverse() * Delta * ParentRot * P[Bone].GetRotation()).GetNormalized());
	}

	FQuat Limited(const FVector& From, const FVector& To, float MaxAngle, float Share)
	{
		FVector Axis;
		float Angle;
		FQuat::FindBetweenNormals(From, To).ToAxisAndAngle(Axis, Angle);
		return FQuat(Axis, FMath::Min(FMath::Abs(Angle), MaxAngle) * FMath::Sign(Angle) * Share);
	}
}

FLEGaitClip FLEGaitClip::Measure(const UAnimSequenceBase* Clip)
{
	static TMap<TWeakObjectPtr<const UAnimSequenceBase>, FLEGaitClip> Cache;
	if (const FLEGaitClip* Known = Cache.Find(Clip))
	{
		return *Known;
	}
	FLEGaitClip Out;
	const UAnimSequence* Sequence = Cast<UAnimSequence>(Clip);
	const USkeleton* Skeleton = Sequence ? Sequence->GetSkeleton() : nullptr;
	if (!Skeleton)
	{
		return Out;
	}
	Out.Strides = FMath::Max(1.f, FMath::RoundToFloat(Sequence->GetPlayLength() / 1.2f));
	const FReferenceSkeleton& Ref = Skeleton->GetReferenceSkeleton();
	const int32 Feet[2] = { LEZombieBones::Find(Ref, TEXT("LeftFoot")), LEZombieBones::Find(Ref, TEXT("RightFoot")) };
	if (Feet[0] != INDEX_NONE && Feet[1] != INDEX_NONE)
	{
		constexpr int32 Num = 96;
		float Ahead[Num]; // how far the left foot is in front of the right one
		float Low = MAX_flt, High = -MAX_flt;
		for (int32 i = 0; i < Num; ++i)
		{
			const FAnimExtractContext At(static_cast<double>(Sequence->GetPlayLength() * i / Num), false);
			double Y[2];
			for (int32 s = 0; s < 2; ++s)
			{
				FTransform Foot = FTransform::Identity;
				for (int32 Bone = Feet[s]; Bone != INDEX_NONE; Bone = Ref.GetParentIndex(Bone))
				{
					FTransform Local;
					Sequence->GetBoneTransform(Local, FSkeletonPoseBoneIndex(Bone), At, false);
					Foot = Foot * Local;
				}
				Y[s] = Foot.GetLocation().Y;
			}
			Ahead[i] = static_cast<float>(Y[0] - Y[1]);
			Low = FMath::Min(Low, Ahead[i]);
			High = FMath::Max(High, Ahead[i]);
		}
		// Each time the left foot swings past the right one (with a margin against jitter) a stride begins.
		const float Middle = (Low + High) * 0.5f, Margin = (High - Low) * 0.18f;
		if (High - Low > 8.f)
		{
			int32 Count = 0;
			float First = -1.f;
			bool bBehind = false;
			for (int32 i = 0; i < Num * 2 && i < Num + Num; ++i)
			{
				const float A = Ahead[i % Num] - Middle;
				if (A < -Margin)
				{
					bBehind = true;
				}
				else if (A > Margin && bBehind)
				{
					bBehind = false;
					if (i >= Num) // the second round: every crossing counted once, wherever the clip starts
					{
						++Count;
						if (First < 0.f)
						{
							First = static_cast<float>(i - Num) / Num;
						}
					}
				}
			}
			if (Count > 0)
			{
				Out.Strides = static_cast<float>(Count);
				Out.Offset = FMath::Frac(First * Count);
			}
		}
	}
	Cache.Add(Clip, Out);
	return Out;
}

void FLEAnimNode_ZombieLife::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	FAnimNode_Base::Initialize_AnyThread(Context);
	Source.Initialize(Context);
	Last.Reset();
	Before.Reset();
	Settling = 0.f;
	SeenSerial = BlendSerial;
}

void FLEAnimNode_ZombieLife::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context)
{
	Source.CacheBones(Context);
	Last.Reset(); // another set of bones
	Before.Reset();
	Settling = 0.f;
	const FBoneContainer& Bones = Context.AnimInstanceProxy->GetRequiredBones();
	const FReferenceSkeleton& Ref = Bones.GetReferenceSkeleton();
	auto Get = [&](const TCHAR* Name, const TCHAR* Child) -> FBone
	{
		FBone Out;
		const int32 Mesh = LEZombieBones::Find(Ref, Name), Next = LEZombieBones::Find(Ref, Child);
		if (Mesh != INDEX_NONE && Next != INDEX_NONE)
		{
			Out.Index = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh));
			Out.Child = Ref.GetRefBonePose()[Next].GetTranslation();
		}
		return Out;
	};
	Spine[0] = Get(TEXT("Spine"), TEXT("Spine1"));
	Spine[1] = Get(TEXT("Spine1"), TEXT("Spine2"));
	Spine[2] = Get(TEXT("Spine2"), TEXT("Neck"));
	Neck = Get(TEXT("Neck"), TEXT("Head"));
	HeadBone = Get(TEXT("Head"), TEXT("Head"));
	Upper[0] = Get(TEXT("LeftArm"), TEXT("LeftForeArm"));
	Upper[1] = Get(TEXT("RightArm"), TEXT("RightForeArm"));
	Fore[0] = Get(TEXT("LeftForeArm"), TEXT("LeftHand"));
	Fore[1] = Get(TEXT("RightForeArm"), TEXT("RightHand"));
	FTransform T = FTransform::Identity;
	for (int32 Bone = LEZombieBones::Find(Ref, TEXT("Head")); Bone != INDEX_NONE; Bone = Ref.GetParentIndex(Bone))
	{
		T = T * Ref.GetRefBonePose()[Bone];
	}
	FaceLocal = T.GetRotation().UnrotateVector(FVector(0.0, 1.0, 0.0));
}

void FLEAnimNode_ZombieLife::Update_AnyThread(const FAnimationUpdateContext& Context)
{
	Source.Update(Context);
	SinceEvaluated += Context.GetDeltaTime();
	if (SeenSerial != BlendSerial)
	{
		SeenSerial = BlendSerial;
		bTake = true;
	}
}

void FLEAnimNode_ZombieLife::Inertialize(FCompactPose& P)
{
	const int32 Num = P.GetNumBones();
	if (Taken.Num() > 0)
	{
		Last.SetNumUninitialized(Num);
		for (const FCompactPoseBoneIndex Bone : P.ForEachBoneIndex())
		{
			const int32 Mesh = P.GetBoneContainer().MakeMeshPoseIndex(Bone).GetInt();
			Last[Bone.GetInt()] = Taken.IsValidIndex(Mesh) ? Taken[Mesh] : P[Bone];
		}
		Taken.Reset();
		Before.Reset();
		SinceEvaluated = 0.f;
		bTake = true;
	}
	const float Dt = SinceEvaluated;
	SinceEvaluated = 0.f;
	if (Dt > 0.4f || Last.Num() != Num)
	{
		// Nobody has seen it for a while (or never): it simply is where it is.
		bTake = false;
		Settling = 0.f;
		Before.Reset();
	}
	else if (bTake)
	{
		bTake = false;
		const bool bSpeeds = Before.Num() == Num && LastStep > 1e-3f;
		Offsets.SetNum(Num);
		for (const FCompactPoseBoneIndex Bone : P.ForEachBoneIndex())
		{
			const int32 i = Bone.GetInt();
			FOffset& O = Offsets[i];
			FQuat Turn = Last[i].GetRotation() * P[Bone].GetRotation().Inverse();
			Turn.EnforceShortestArcWith(FQuat::Identity);
			O.Turn = FVector3f(Turn.ToRotationVector());
			O.Move = FVector3f(Last[i].GetTranslation() - P[Bone].GetTranslation());
			O.TurnSpeed = O.MoveSpeed = FVector3f::ZeroVector;
			if (bSpeeds)
			{
				FQuat Step = Last[i].GetRotation() * Before[i].GetRotation().Inverse();
				Step.EnforceShortestArcWith(FQuat::Identity);
				O.TurnSpeed = FVector3f(Step.ToRotationVector() / LastStep).GetClampedToMaxSize(9.f);
				O.MoveSpeed = FVector3f((Last[i].GetTranslation() - Before[i].GetTranslation()) / LastStep).GetClampedToMaxSize(220.f);
			}
		}
		Settling = HalfLife * 9.f;
	}
	if (Settling > 0.f && Offsets.Num() == Num)
	{
		Settling -= Dt;
		// Critically damped spring towards zero, exact for any step.
		const float Y = 2.f * UE_LN2 / FMath::Max(HalfLife, 0.005f), E = FMath::Exp(-Y * Dt);
		auto Decay = [Y, E, Dt](FVector3f& X, FVector3f& V)
		{
			const FVector3f J = V + X * Y;
			X = (X + J * Dt) * E;
			V = (V - J * (Y * Dt)) * E;
		};
		for (const FCompactPoseBoneIndex Bone : P.ForEachBoneIndex())
		{
			FOffset& O = Offsets[Bone.GetInt()];
			Decay(O.Turn, O.TurnSpeed);
			Decay(O.Move, O.MoveSpeed);
			P[Bone].SetRotation((FQuat::MakeFromRotationVector(FVector(O.Turn)) * P[Bone].GetRotation()).GetNormalized());
			P[Bone].AddToTranslation(FVector(O.Move));
		}
	}
	if (Dt > 1e-4f)
	{
		Swap(Before, Last);
		LastStep = Dt;
	}
	Last.SetNumUninitialized(Num);
	for (const FCompactPoseBoneIndex Bone : P.ForEachBoneIndex())
	{
		Last[Bone.GetInt()] = P[Bone];
	}
}

void FLEAnimNode_ZombieLife::Evaluate_AnyThread(FPoseContext& Output)
{
	Source.Evaluate(Output);
	FCompactPose& P = Output.Pose;
	Inertialize(P);
	if (Weight <= 0.01f || !HeadBone.IsValid() || !Neck.IsValid())
	{
		return;
	}

	const FVector Left(1.0, 0.0, 0.0), Face(0.0, 1.0, 0.0), Up(0.0, 0.0, 1.0);
	for (const FBone& Bone : Spine)
	{
		if (Bone.IsValid())
		{
			LEZombieBones::Turn(P, Bone.Index, FQuat(Left, -Hunch * Weight / 3.f) * FQuat(Face, Slant * Weight / 3.f));
		}
	}
	// A bent back does not lower the eyes.
	LEZombieBones::Turn(P, Neck.Index, FQuat(Left, Hunch * Weight * 0.6f));
	const FQuat Tilt = FQuat(Up, -Head.Z * Weight) * FQuat(Left, -Head.Y * Weight) * FQuat(Face, Head.X * Weight);
	LEZombieBones::Turn(P, Neck.Index, FQuat::Slerp(FQuat::Identity, Tilt, 0.4f));
	LEZombieBones::Turn(P, HeadBone.Index, FQuat::Slerp(FQuat::Identity, Tilt, 0.6f));

	if (const float W = LookWeight * Weight; W > 0.01f)
	{
		const FBone* Chain[3] = { &Spine[2], &Neck, &HeadBone };
		const float Share[3] = { 0.18f, 0.45f, 0.8f };
		for (int32 i = 0; i < 3; ++i)
		{
			if (Chain[i]->IsValid())
			{
				const FTransform At = LEZombieBones::Component(P, HeadBone.Index);
				const FVector Want = (LookAt - At.GetLocation()).GetSafeNormal();
				LEZombieBones::Turn(P, Chain[i]->Index, LEZombieBones::Limited(At.GetRotation().RotateVector(FaceLocal), Want, FMath::DegreesToRadians(60.f), Share[i] * W));
			}
		}
	}
	for (int32 s = 0; s < 2; ++s)
	{
		const float W = Reach[s] * Weight;
		if (W <= 0.01f || !Upper[s].IsValid() || !Fore[s].IsValid())
		{
			continue;
		}
		const FTransform Shoulder = LEZombieBones::Component(P, Upper[s].Index);
		const FVector Wide = Left * (s == 0 ? 9.0 : -9.0);
		const FVector To = (ReachAt + Wide - Shoulder.GetLocation()).GetSafeNormal();
		LEZombieBones::Turn(P, Upper[s].Index, LEZombieBones::Limited(Shoulder.TransformVectorNoScale(Upper[s].Child).GetSafeNormal(), (To - Up * 0.28 + Wide * 0.02).GetSafeNormal(), UE_PI, 0.85f * W));
		const FTransform Elbow = LEZombieBones::Component(P, Fore[s].Index);
		LEZombieBones::Turn(P, Fore[s].Index, LEZombieBones::Limited(Elbow.TransformVectorNoScale(Fore[s].Child).GetSafeNormal(), (ReachAt + Wide - Elbow.GetLocation()).GetSafeNormal(), UE_PI, 0.75f * W));
	}
}
