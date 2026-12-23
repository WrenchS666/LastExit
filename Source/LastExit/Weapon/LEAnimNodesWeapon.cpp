#include "Weapon/LEAnimNodesWeapon.h"

#include "Animation/AnimInstanceProxy.h"
#include "BonePose.h"
#include "ReferenceSkeleton.h"

namespace
{
	FString ShortName(const FName& Name)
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

	int32 FindShort(const FReferenceSkeleton& Ref, const FString& Name)
	{
		for (int32 i = 0; i < Ref.GetNum(); ++i)
		{
			if (ShortName(Ref.GetBoneName(i)).Equals(Name, ESearchCase::IgnoreCase))
			{
				return i;
			}
		}
		return INDEX_NONE;
	}

	FTransform RefComponentSpace(const FReferenceSkeleton& Ref, int32 Bone)
	{
		FTransform T = FTransform::Identity;
		for (; Bone != INDEX_NONE; Bone = Ref.GetParentIndex(Bone))
		{
			T = T * Ref.GetRefBonePose()[Bone];
		}
		return T;
	}

	const TCHAR* SideName(ELEHand Hand) { return Hand == ELEHand::Right ? TEXT("Right") : TEXT("Left"); }

	/** X along the fingers, Z out of the palm. Across points from the little finger to the index finger. */
	FQuat MakeHandFrame(const FVector& Fingers, const FVector& Across, ELEHand Hand)
	{
		return FRotationMatrix::MakeFromXY(Fingers, Hand == ELEHand::Right ? Across : -Across).ToQuat();
	}

	FTransform ComponentSpace(const FCompactPose& P, FCompactPoseBoneIndex Bone)
	{
		FTransform T = P[Bone];
		for (FCompactPoseBoneIndex Parent = P.GetParentBoneIndex(Bone); Parent.GetInt() != INDEX_NONE; Parent = P.GetParentBoneIndex(Parent))
		{
			T = T * P[Parent];
		}
		return T;
	}

	void SetComponentRotation(FCompactPose& P, FCompactPoseBoneIndex Bone, const FQuat& Rotation)
	{
		const FCompactPoseBoneIndex Parent = P.GetParentBoneIndex(Bone);
		const FQuat ParentRot = Parent.GetInt() != INDEX_NONE ? ComponentSpace(P, Parent).GetRotation() : FQuat::Identity;
		P[Bone].SetRotation((ParentRot.Inverse() * Rotation).GetNormalized());
	}

	/** Turns a bone (shortest way) so that its child lies in direction Dir. */
	void PointBone(FCompactPose& P, FCompactPoseBoneIndex Bone, const FVector& ChildOffset, const FVector& Dir)
	{
		const FTransform T = ComponentSpace(P, Bone);
		const FVector Current = T.GetRotation().RotateVector(ChildOffset).GetSafeNormal();
		SetComponentRotation(P, Bone, FQuat::FindBetweenNormals(Current, Dir.GetSafeNormal()) * T.GetRotation());
	}
}

FLEHandRig FLEHandRig::Measure(const FReferenceSkeleton& Ref, ELEHand Hand)
{
	FLEHandRig Rig;
	const FString Base = FString(SideName(Hand)) + TEXT("Hand");
	const int32 Wrist = FindShort(Ref, Base), Index = FindShort(Ref, Base + TEXT("Index1")),
		Middle = FindShort(Ref, Base + TEXT("Middle1")), Little = FindShort(Ref, Base + TEXT("Pinky1"));
	if (Wrist == INDEX_NONE || Index == INDEX_NONE || Middle == INDEX_NONE || Little == INDEX_NONE)
	{
		return Rig;
	}
	const FTransform W = RefComponentSpace(Ref, Wrist);
	const FVector M = RefComponentSpace(Ref, Middle).GetLocation() - W.GetLocation();
	const FVector Across = RefComponentSpace(Ref, Index).GetLocation() - RefComponentSpace(Ref, Little).GetLocation();
	Rig.WristToKnuckle = static_cast<float>(M.Size());
	Rig.FrameToBone = MakeHandFrame(M, Across, Hand).Inverse() * W.GetRotation();
	Rig.bValid = Rig.WristToKnuckle > 1.f;
	return Rig;
}

const FLEGripPose& FLEGripPose::Pistol(ELEHand Hand)
{
	// Tuned in Blender on a Mixamo body with the real pistol mesh (two-handed, thumbs forward, wrists below the line of sight).
	static const FLEGripPose Right = {
		FVector(2.4, 2.7, -2.6), FVector(0.94, 0.32, 0.10), FVector(0.12, 0.0, 0.99), FVector(-0.3, 0.45, -1.0),
		{ { 2.f, 28.f, 22.f }, { 58.f, 135.f, 185.f }, { 62.f, 140.f, 190.f }, { 66.f, 145.f, 195.f } },
		{ FVector(0.55, 0.45, 0.65), FVector(0.85, 0.10, 0.45), FVector(0.97, -0.08, 0.15) } };
	static const FLEGripPose Left = {
		FVector(4.4, -3.5, -4.2), FVector(0.97, 0.05, -0.10), FVector(0.25, 0.0, 0.96), FVector(-0.3, -0.45, -1.0),
		{ { 55.f, 110.f, 150.f }, { 55.f, 110.f, 150.f }, { 55.f, 110.f, 150.f }, { 55.f, 110.f, 150.f } },
		{ FVector(0.70, 0.55, 0.35), FVector(0.93, 0.30, 0.05), FVector(0.96, 0.22, 0.0) } };
	return Hand == ELEHand::Right ? Right : Left;
}

FLEGripPose FLEGripPose::Get(ELEGrip Grip, ELEHand Hand)
{
	if (Grip == ELEGrip::Pistol)
	{
		return Pistol(Hand);
	}
	// Left hand, tuned in Blender from the player's eye (reload, ledges, ladder).
	static const FLEGripPose Magazine = {
		FVector(2.20, -2.60, -6.20), FVector(0.93, 0.12, 0.30), FVector(-0.25, 0.00, 0.97), FVector(-0.30, -0.60, -1.00),
		{ { 62.f, 125.f, 160.f }, { 66.f, 130.f, 165.f }, { 68.f, 132.f, 168.f }, { 70.f, 134.f, 170.f } },
		{ FVector(0.55, 0.55, 0.50), FVector(0.75, 0.55, 0.30), FVector(0.80, 0.55, 0.20) } };
	static const FLEGripPose Push = {
		FVector(2.60, 1.00, -10.60), FVector(0.80, 0.50, -0.05), FVector(0.45, -0.85, 0.00), FVector(-0.20, -0.80, -1.00),
		{ { 12.f, 30.f, 42.f }, { 14.f, 34.f, 48.f }, { 16.f, 38.f, 52.f }, { 18.f, 42.f, 56.f } },
		{ FVector(0.45, 0.80, 0.30), FVector(0.70, 0.65, 0.20), FVector(0.80, 0.55, 0.15) } };
	static const FLEGripPose Slide = {
		FVector(-0.20, -1.60, 5.60), FVector(0.50, 0.84, 0.10), FVector(-0.84, 0.50, 0.12), FVector(-0.40, -0.50, -1.00),
		{ { 30.f, 88.f, 130.f }, { 32.f, 90.f, 132.f }, { 34.f, 92.f, 134.f }, { 36.f, 94.f, 136.f } },
		{ FVector(0.30, 0.55, 0.75), FVector(0.35, 0.10, 0.93), FVector(0.30, -0.10, 0.95) } };
	static const FLEGripPose Flat = {
		FVector(8.50, 0.00, 2.40), FVector(0.97, 0.18, -0.06), FVector(-0.18, 0.97, 0.00), FVector(-0.35, -0.80, -0.50),
		{ { 4.f, 12.f, 18.f }, { 3.f, 10.f, 16.f }, { 4.f, 12.f, 18.f }, { 6.f, 15.f, 22.f } },
		{ FVector(0.45, 0.85, 0.20), FVector(0.55, 0.80, 0.12), FVector(0.60, 0.78, 0.08) } };
	static const FLEGripPose Hang = {
		FVector(-1.60, 0.00, 1.20), FVector(0.30, 0.05, 0.95), FVector(0.00, 1.00, 0.00), FVector(-0.50, -0.80, -0.60),
		{ { 66.f, 84.f, 98.f }, { 66.f, 84.f, 98.f }, { 68.f, 86.f, 100.f }, { 70.f, 88.f, 102.f } },
		{ FVector(0.55, 0.70, 0.40), FVector(0.60, 0.60, 0.50), FVector(0.60, 0.50, 0.60) } };
	static const FLEGripPose Rung = {
		FVector(-1.50, 0.00, 2.60), FVector(0.80, 0.00, 0.35), FVector(0.00, 1.00, 0.00), FVector(-0.50, -0.80, -0.60),
		{ { 60.f, 130.f, 195.f }, { 60.f, 130.f, 195.f }, { 60.f, 130.f, 195.f }, { 62.f, 132.f, 197.f } },
		{ FVector(0.50, 0.50, 0.60), FVector(0.60, 0.00, 0.80), FVector(0.40, -0.40, 0.85) } };
	FLEGripPose Out = Grip == ELEGrip::Magazine ? Magazine : Grip == ELEGrip::Push ? Push : Grip == ELEGrip::Slide ? Slide
		: Grip == ELEGrip::Flat ? Flat : Grip == ELEGrip::Hang ? Hang : Rung;
	if (Hand == ELEHand::Right)
	{
		for (FVector* Vector : { &Out.Knuckle, &Out.Fingers, &Out.Across, &Out.Pole })
		{
			Vector->Y = -Vector->Y;
		}
	}
	return Out;
}

FLEGripPose FLEGripPose::Lerp(const FLEGripPose& A, const FLEGripPose& B, float Alpha)
{
	FLEGripPose Out;
	Out.Knuckle = FMath::Lerp(A.Knuckle, B.Knuckle, Alpha);
	// Directions go round, not through each other.
	const FQuat Turn = FQuat::Slerp(FRotationMatrix::MakeFromXY(A.Fingers, A.Across).ToQuat(), FRotationMatrix::MakeFromXY(B.Fingers, B.Across).ToQuat(), Alpha);
	Out.Fingers = Turn.GetAxisX();
	Out.Across = Turn.GetAxisY();
	Out.Pole = FMath::Lerp(A.Pole, B.Pole, Alpha);
	for (int32 f = 0; f < 4; ++f)
	{
		for (int32 j = 0; j < 3; ++j)
		{
			Out.Curl[f][j] = FMath::Lerp(A.Curl[f][j], B.Curl[f][j], Alpha);
		}
	}
	for (int32 j = 0; j < 3; ++j)
	{
		Out.Thumb[j] = FMath::Lerp(A.Thumb[j], B.Thumb[j], Alpha);
	}
	return Out;
}

FQuat FLEGripPose::FrameRotation(ELEHand Hand) const
{
	return MakeHandFrame(Fingers, Across, Hand);
}

FTransform FLEGripPose::HandInWeapon(const FLEHandRig& Rig, ELEHand Hand, float BodyScale) const
{
	return FTransform(FrameRotation(Hand) * Rig.FrameToBone, Knuckle - Fingers.GetSafeNormal() * Rig.WristToKnuckle * BodyScale);
}

// ---------------------------------------------------------------------------------------------- body action

void FLEAnimNode_BodyAction::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	FAnimNode_Base::Initialize_AnyThread(Context);
	Base.Initialize(Context);
	Clip.Initialize(Context);
}

void FLEAnimNode_BodyAction::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context)
{
	Base.CacheBones(Context);
	Clip.CacheBones(Context);
	const FBoneContainer& Bones = Context.AnimInstanceProxy->GetRequiredBones();
	const int32 Mesh = FindShort(Bones.GetReferenceSkeleton(), TEXT("Hips"));
	Hips = Mesh != INDEX_NONE ? Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh)) : FCompactPoseBoneIndex(INDEX_NONE);
}

void FLEAnimNode_BodyAction::Update_AnyThread(const FAnimationUpdateContext& Context)
{
	Base.Update(Context);
	if (Alpha > 0.f)
	{
		Clip.Update(Context.FractionalWeight(Alpha));
	}
}

void FLEAnimNode_BodyAction::Evaluate_AnyThread(FPoseContext& Output)
{
	Base.Evaluate(Output);
	if (Alpha <= 0.001f || Hips.GetInt() == INDEX_NONE)
	{
		return;
	}
	FPoseContext ClipPose(Output);
	Clip.Evaluate(ClipPose);
	const float A = FMath::Clamp(Alpha, 0.f, 1.f);
	for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
	{
		FTransform& Out = Output.Pose[Bone];
		Out.SetRotation(FQuat::Slerp(Out.GetRotation(), ClipPose.Pose[Bone].GetRotation(), A));
	}
	FTransform& Pelvis = Output.Pose[Hips];
	Pelvis.SetTranslation(FMath::Lerp(Pelvis.GetTranslation(), ClipPose.Pose[Hips].GetTranslation(), A));
}

// ---------------------------------------------------------------------------------------------- weapon arms

void FLEAnimNode_WeaponArms::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	FAnimNode_Base::Initialize_AnyThread(Context);
	Source.Initialize(Context);
}

void FLEAnimNode_WeaponArms::Update_AnyThread(const FAnimationUpdateContext& Context)
{
	Source.Update(Context);
}

void FLEAnimNode_WeaponArms::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context)
{
	Source.CacheBones(Context);
	const FBoneContainer& Bones = Context.AnimInstanceProxy->GetRequiredBones();
	const FReferenceSkeleton& Ref = Bones.GetReferenceSkeleton();
	auto Find = [&](const FString& Name, const FString& Child) -> FBone
	{
		FBone Out;
		const int32 Mesh = FindShort(Ref, Name);
		if (Mesh == INDEX_NONE)
		{
			return Out;
		}
		Out.Index = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh));
		const int32 ChildMesh = Child.IsEmpty() ? INDEX_NONE : FindShort(Ref, Child);
		// The child's reference offset; a fingertip without an end bone continues its own segment.
		Out.ChildOffset = ChildMesh != INDEX_NONE ? Ref.GetRefBonePose()[ChildMesh].GetTranslation() : Ref.GetRefBonePose()[Mesh].GetTranslation();
		return Out;
	};
	for (int32 s = 0; s < 2; ++s)
	{
		const ELEHand Hand = s == 0 ? ELEHand::Right : ELEHand::Left;
		const FString Side = SideName(Hand);
		FArm& Arm = Arms[s];
		Arm.Shoulder = Find(Side + TEXT("Shoulder"), Side + TEXT("Arm"));
		Arm.Upper = Find(Side + TEXT("Arm"), Side + TEXT("ForeArm"));
		Arm.Fore = Find(Side + TEXT("ForeArm"), Side + TEXT("Hand"));
		Arm.Hand = Find(Side + TEXT("Hand"), Side + TEXT("HandMiddle1"));
		static const TCHAR* Names[5] = { TEXT("Thumb"), TEXT("Index"), TEXT("Middle"), TEXT("Ring"), TEXT("Pinky") };
		for (int32 f = 0; f < 5; ++f)
		{
			for (int32 j = 0; j < 3; ++j)
			{
				const FString Stem = Side + TEXT("Hand") + Names[f];
				Arm.Fingers[f][j] = Find(FString::Printf(TEXT("%s%d"), *Stem, j + 1), FString::Printf(TEXT("%s%d"), *Stem, j + 2));
			}
		}
		Arm.Rig = FLEHandRig::Measure(Ref, Hand);
		Arm.bValid = Arm.Rig.bValid && Arm.Shoulder.IsValid() && Arm.Upper.IsValid() && Arm.Fore.IsValid() && Arm.Hand.IsValid();
	}
	Spine[0] = Find(TEXT("Spine1"), TEXT("Spine2"));
	Spine[1] = Find(TEXT("Spine2"), TEXT("Neck"));
	for (int32 s = 0; s < 2; ++s)
	{
		const FString Side = SideName(s == 0 ? ELEHand::Right : ELEHand::Left);
		Legs[s].Upper = Find(Side + TEXT("UpLeg"), Side + TEXT("Leg"));
		Legs[s].Lower = Find(Side + TEXT("Leg"), Side + TEXT("Foot"));
		Legs[s].Foot = Find(Side + TEXT("Foot"), Side + TEXT("ToeBase"));
		const int32 Foot = FindShort(Ref, Side + TEXT("Foot"));
		Legs[s].FootRest = Foot != INDEX_NONE ? RefComponentSpace(Ref, Foot).GetRotation() : FQuat::Identity;
	}
	Hips = Find(TEXT("Hips"), TEXT("Spine"));
	const int32 HipsMesh = FindShort(Ref, TEXT("Hips"));
	HipsRest = HipsMesh != INDEX_NONE ? RefComponentSpace(Ref, HipsMesh).GetRotation() : FQuat::Identity;
	Torso.Reset();
	for (const TCHAR* Name : { TEXT("Spine"), TEXT("Spine1"), TEXT("Spine2"), TEXT("Neck"), TEXT("Head") })
	{
		if (const FBone Bone = Find(Name, FString()); Bone.IsValid())
		{
			Torso.Add(Bone.Index);
		}
	}
}

void FLEAnimNode_WeaponArms::SolveArm(FCompactPose& P, const FArm& Arm, ELEHand Hand, const FLEGripPose& Grip, const FTransform& Weapon, float ArmWeight, float FingerWeight) const
{
	if (!Arm.bValid || (ArmWeight <= 0.001f && FingerWeight <= 0.001f))
	{
		return;
	}
	const FCompactPoseBoneIndex Chain[4] = { Arm.Shoulder.Index, Arm.Upper.Index, Arm.Fore.Index, Arm.Hand.Index };

	if (ArmWeight > 0.001f)
	{
		FQuat Before[4];
		for (int32 i = 0; i < 4; ++i)
		{
			Before[i] = P[Chain[i]].GetRotation();
		}
		const FQuat Frame = Weapon.GetRotation() * Grip.FrameRotation(Hand);
		const FVector Wrist = Weapon.TransformPosition(Grip.Knuckle) - Frame.GetAxisX() * Arm.Rig.WristToKnuckle;
		const FVector Pole = Weapon.GetRotation().RotateVector(Grip.Pole);

		const FVector ShoulderAt = ComponentSpace(P, Arm.Shoulder.Index).GetLocation();
		FVector UpperAt = ComponentSpace(P, Arm.Upper.Index).GetLocation();
		const float L1 = static_cast<float>(FVector::Dist(UpperAt, ComponentSpace(P, Arm.Fore.Index).GetLocation()));
		const float L2 = static_cast<float>(FVector::Dist(ComponentSpace(P, Arm.Fore.Index).GetLocation(), ComponentSpace(P, Arm.Hand.Index).GetLocation()));

		// The shoulder comes forward the more the arm has to reach.
		const FVector D0 = (UpperAt - ShoulderAt).GetSafeNormal();
		const FVector ToTarget = (Wrist - ShoulderAt).GetSafeNormal();
		const float Need = FMath::Max(0.f, static_cast<float>(FVector::Dist(Wrist, UpperAt)) - 0.93f * (L1 + L2));
		const float Limit = FMath::DegreesToRadians(32.f) * FMath::Min(1.f, 0.25f + Need / 10.f);
		const float Angle = FMath::Min(Limit, FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(D0, ToTarget)), -1.f, 1.f)));
		const FVector Axis = FVector::CrossProduct(D0, ToTarget).GetSafeNormal();
		if (!Axis.IsNearlyZero())
		{
			PointBone(P, Arm.Shoulder.Index, Arm.Shoulder.ChildOffset, FQuat(Axis, Angle).RotateVector(D0));
		}

		// Two-bone arm with the elbow towards the pole.
		UpperAt = ComponentSpace(P, Arm.Upper.Index).GetLocation();
		const FVector To = Wrist - UpperAt;
		const float L = FMath::Clamp(static_cast<float>(To.Size()), FMath::Abs(L1 - L2) + 0.5f, (L1 + L2) * 0.999f);
		const FVector Dir = To.GetSafeNormal();
		const FVector Out = (Pole - Dir * FVector::DotProduct(Pole, Dir)).GetSafeNormal();
		const float Cos = FMath::Clamp((L1 * L1 + L * L - L2 * L2) / (2.f * L1 * L), -1.f, 1.f);
		const FVector Elbow = UpperAt + Dir * (L1 * Cos) + Out * (L1 * FMath::Sqrt(FMath::Max(0.f, 1.f - Cos * Cos)));
		PointBone(P, Arm.Upper.Index, Arm.Upper.ChildOffset, Elbow - UpperAt);
		PointBone(P, Arm.Fore.Index, Arm.Fore.ChildOffset, UpperAt + Dir * L - ComponentSpace(P, Arm.Fore.Index).GetLocation());
		SetComponentRotation(P, Arm.Hand.Index, Frame * Arm.Rig.FrameToBone);

		if (ArmWeight < 0.999f)
		{
			// Blend the wrist's path, not only the joints: slerping each joint is close enough for the short raise / lower.
			for (int32 i = 0; i < 4; ++i)
			{
				P[Chain[i]].SetRotation(FQuat::Slerp(Before[i], P[Chain[i]].GetRotation(), ArmWeight));
			}
		}
	}

	if (FingerWeight > 0.001f)
	{
		// The hand frame of the hand as it is now: the fingers close around the grip wherever the arm is.
		const FQuat Frame = ComponentSpace(P, Arm.Hand.Index).GetRotation() * Arm.Rig.FrameToBone.Inverse();
		const FVector X = Frame.GetAxisX(), Z = Frame.GetAxisZ();
		const FVector Across = Hand == ELEHand::Right ? Frame.GetAxisY() : -Frame.GetAxisY();
		for (int32 f = 0; f < 5; ++f)
		{
			for (int32 j = 0; j < 3; ++j)
			{
				const FBone& Bone = Arm.Fingers[f][j];
				if (!Bone.IsValid())
				{
					break;
				}
				const FQuat Before = P[Bone.Index].GetRotation();
				FVector Dir;
				if (f == 0)
				{
					Dir = X * Grip.Thumb[j].X + Across * Grip.Thumb[j].Y + Z * Grip.Thumb[j].Z;
				}
				else
				{
					float Degrees = Grip.Curl[f - 1][j];
					if (f == 1 && Hand == ELEHand::Right)
					{
						static const float OnTrigger[3] = { 14.f, 62.f, 88.f };
						Degrees = FMath::Lerp(Degrees, OnTrigger[j], Pose.Trigger);
					}
					float Sin, Cos;
					FMath::SinCos(&Sin, &Cos, FMath::DegreesToRadians(Degrees));
					Dir = X * Cos + Z * Sin;
				}
				PointBone(P, Bone.Index, Bone.ChildOffset, Dir);
				P[Bone.Index].SetRotation(FQuat::Slerp(Before, P[Bone.Index].GetRotation(), FingerWeight));
			}
		}
	}
}

void FLEAnimNode_WeaponArms::SolveClimb(FCompactPose& P) const
{
	const float W = FMath::SmoothStep(0.f, 1.f, Pose.Climb);
	if (W <= 0.001f || !Hips.IsValid())
	{
		return;
	}
	const FVector Forward = FVector(Pose.FootForward.X, Pose.FootForward.Y, 0.0).GetSafeNormal();
	if (Forward.IsNearlyZero())
	{
		return;
	}
	// The body underneath plays a fall: hold it upright, square to the ladder, leaning in a little. (Mixamo bodies face +Y.)
	const FQuat Turn = FRotationMatrix::MakeFromYZ(Forward, FVector::UpVector).ToQuat();
	const FVector Side = Turn.GetAxisX();
	const FTransform HipsBefore = P[Hips.Index];
	SetComponentRotation(P, Hips.Index, FQuat(Side, FMath::DegreesToRadians(-7.f)) * Turn * HipsRest);
	P[Hips.Index].SetRotation(FQuat::Slerp(HipsBefore.GetRotation(), P[Hips.Index].GetRotation(), W));
	P[Hips.Index].SetTranslation(FMath::Lerp(HipsBefore.GetTranslation(), P.GetRefPose(Hips.Index).GetTranslation(), W));
	for (const FCompactPoseBoneIndex Bone : Torso)
	{
		P[Bone].SetRotation(FQuat::Slerp(P[Bone].GetRotation(), P.GetRefPose(Bone).GetRotation(), W));
	}
	for (int32 s = 0; s < 2; ++s)
	{
		const FLeg& Leg = Legs[s];
		if (!Leg.Upper.IsValid() || !Leg.Lower.IsValid() || !Leg.Foot.IsValid())
		{
			continue;
		}
		const FQuat Before[3] = { P[Leg.Upper.Index].GetRotation(), P[Leg.Lower.Index].GetRotation(), P[Leg.Foot.Index].GetRotation() };
		const FVector A = ComponentSpace(P, Leg.Upper.Index).GetLocation();
		const FVector K = ComponentSpace(P, Leg.Lower.Index).GetLocation();
		const FVector F = ComponentSpace(P, Leg.Foot.Index).GetLocation();
		const float L1 = static_cast<float>(FVector::Dist(A, K)), L2 = static_cast<float>(FVector::Dist(K, F));
		const FVector To = Pose.Foot[s] - A;
		const float L = FMath::Clamp(static_cast<float>(To.Size()), FMath::Abs(L1 - L2) + 1.f, (L1 + L2) * 0.995f);
		const FVector Dir = To.GetSafeNormal();
		// Knees forward and a little apart. (Seen from above, +X of the turned body is its left.)
		const FVector Pole = Forward + Side * (s == 0 ? -0.45 : 0.45);
		const FVector Out = (Pole - Dir * FVector::DotProduct(Pole, Dir)).GetSafeNormal();
		const float Cos = FMath::Clamp((L1 * L1 + L * L - L2 * L2) / (2.f * L1 * L), -1.f, 1.f);
		const FVector Knee = A + Dir * (L1 * Cos) + Out * (L1 * FMath::Sqrt(FMath::Max(0.f, 1.f - Cos * Cos)));
		PointBone(P, Leg.Upper.Index, Leg.Upper.ChildOffset, Knee - A);
		PointBone(P, Leg.Lower.Index, Leg.Lower.ChildOffset, A + Dir * L - ComponentSpace(P, Leg.Lower.Index).GetLocation());
		SetComponentRotation(P, Leg.Foot.Index, Turn * Leg.FootRest);
		const FCompactPoseBoneIndex Chain[3] = { Leg.Upper.Index, Leg.Lower.Index, Leg.Foot.Index };
		for (int32 i = 0; i < 3; ++i)
		{
			P[Chain[i]].SetRotation(FQuat::Slerp(Before[i], P[Chain[i]].GetRotation(), W));
		}
	}
}

void FLEAnimNode_WeaponArms::SolveKick(FCompactPose& P) const
{
	const float W = FMath::Clamp(Pose.Kick, 0.f, 1.f);
	const FLeg& Leg = Legs[0];
	if (W <= 0.001f || !Leg.Upper.IsValid() || !Leg.Lower.IsValid() || !Leg.Foot.IsValid())
	{
		return;
	}
	const FCompactPoseBoneIndex Chain[3] = { Leg.Upper.Index, Leg.Lower.Index, Leg.Foot.Index };
	const FQuat Before[3] = { P[Chain[0]].GetRotation(), P[Chain[1]].GetRotation(), P[Chain[2]].GetRotation() };
	const FVector A = ComponentSpace(P, Leg.Upper.Index).GetLocation();
	const FVector K = ComponentSpace(P, Leg.Lower.Index).GetLocation();
	const FVector F = ComponentSpace(P, Leg.Foot.Index).GetLocation();
	const float L1 = static_cast<float>(FVector::Dist(A, K)), L2 = static_cast<float>(FVector::Dist(K, F));
	const FVector To = Pose.KickFoot - A;
	const float L = FMath::Clamp(static_cast<float>(To.Size()), FMath::Abs(L1 - L2) + 1.f, (L1 + L2) * 0.99f);
	const FVector Dir = To.GetSafeNormal();
	const FVector Pole(-0.1, 0.8, 1.0); // the knee comes up and forward
	const FVector Out = (Pole - Dir * FVector::DotProduct(Pole, Dir)).GetSafeNormal();
	const float Cos = FMath::Clamp((L1 * L1 + L * L - L2 * L2) / (2.f * L1 * L), -1.f, 1.f);
	const FVector Knee = A + Dir * (L1 * Cos) + Out * (L1 * FMath::Sqrt(FMath::Max(0.f, 1.f - Cos * Cos)));
	PointBone(P, Leg.Upper.Index, Leg.Upper.ChildOffset, Knee - A);
	PointBone(P, Leg.Lower.Index, Leg.Lower.ChildOffset, A + Dir * L - ComponentSpace(P, Leg.Lower.Index).GetLocation());
	// Sole towards the target: the toes turn up with the height of the foot. (The body faces +Y, its side axis is X.)
	const float Toes = FMath::Clamp(static_cast<float>((Pose.KickFoot.Z - 9.0) / 75.0), 0.f, 1.f) * 62.f;
	SetComponentRotation(P, Leg.Foot.Index, FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Toes)) * Leg.FootRest);
	for (int32 i = 0; i < 3; ++i)
	{
		P[Chain[i]].SetRotation(FQuat::Slerp(Before[i], P[Chain[i]].GetRotation(), W));
	}
}

void FLEAnimNode_WeaponArms::Evaluate_AnyThread(FPoseContext& Output)
{
	Source.Evaluate(Output);
	SolveClimb(Output.Pose);
	SolveKick(Output.Pose);
	if (FMath::Max(FMath::Max(Pose.RightArm, Pose.LeftArm), FMath::Max(Pose.RightFingers, Pose.LeftFingers)) <= 0.001f)
	{
		return;
	}
	FCompactPose& P = Output.Pose;
	// The torso takes part of the aim pitch (looking up / down), as seen by other players.
	if (Pose.SpineAim > 0.001f && Spine[0].IsValid() && Spine[1].IsValid())
	{
		const FVector Aim = Pose.Weapon.GetRotation().GetAxisX();
		const FVector Flat = FVector(Aim.X, Aim.Y, 0.0).GetSafeNormal();
		if (!Flat.IsNearlyZero())
		{
			const FQuat Bend = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Flat, Aim), Pose.SpineAim * 0.5f);
			for (const FBone& Bone : Spine)
			{
				SetComponentRotation(P, Bone.Index, Bend * ComponentSpace(P, Bone.Index).GetRotation());
			}
		}
	}
	SolveArm(P, Arms[0], ELEHand::Right, Pose.RightGrip, Pose.Weapon, Pose.RightArm, Pose.RightFingers);
	SolveArm(P, Arms[1], ELEHand::Left, Pose.LeftGrip, Pose.LeftWeapon, Pose.LeftArm, Pose.LeftFingers);
}
