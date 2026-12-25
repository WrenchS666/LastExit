#include "AI/LEZombieBody.h"

#include "AI/LEZombieAnimInstance.h"
#include "AI/LEZombieCharacter.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/LETypes.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/ConstraintInstance.h"
#include "PhysicsEngine/PhysicsAsset.h"

static TAutoConsoleVariable<float> CVarHitForce(
	TEXT("le.Zombies.HitForce"), 1.f,
	TEXT("Scale of the push a bullet gives the part of the body it hits."),
	ECVF_Default);

static TAutoConsoleVariable<float> CVarMuscles(
	TEXT("le.Zombies.Muscles"), 1.f,
	TEXT("Scale of the strength a falling zombie's muscles start with (0: a rag doll)."),
	ECVF_Default);

namespace
{
	int32 FindBone(const FReferenceSkeleton& Ref, const TCHAR* Name)
	{
		for (int32 i = 0; i < Ref.GetNum(); ++i)
		{
			FString S = Ref.GetBoneName(i).ToString();
			int32 Colon = INDEX_NONE;
			if (S.FindLastChar(TEXT(':'), Colon)) { S = S.Mid(Colon + 1); }
			S.RemoveFromStart(TEXT("mixamorig_"));
			if (S.Equals(Name, ESearchCase::IgnoreCase)) { return i; }
		}
		return INDEX_NONE;
	}

	/** Motor settings of one joint. Acceleration mode: the same numbers for a hand and for a thigh. */
	void Drive(FConstraintInstance& Joint, float Strength)
	{
		Joint.SetAngularDriveParams(Strength, 30.f * FMath::Sqrt(FMath::Max(Strength, 12.f) / 600.f), 0.f);
	}
}

FLELyingPose FLELyingPose::Measure(const UAnimSequenceBase* Clip)
{
	static TMap<TWeakObjectPtr<const UAnimSequenceBase>, FLELyingPose> Cache;
	if (const FLELyingPose* Known = Cache.Find(Clip))
	{
		return *Known;
	}
	FLELyingPose Out;
	const UAnimSequence* Sequence = Cast<UAnimSequence>(Clip);
	const USkeleton* Skeleton = Sequence ? Sequence->GetSkeleton() : nullptr;
	if (!Skeleton)
	{
		return Out;
	}
	const FReferenceSkeleton& Ref = Skeleton->GetReferenceSkeleton();
	const FAnimExtractContext At(0.0, false);
	auto Place = [&](const TCHAR* Name)
	{
		FTransform T = FTransform::Identity;
		for (int32 Bone = FindBone(Ref, Name); Bone != INDEX_NONE; Bone = Ref.GetParentIndex(Bone))
		{
			FTransform Local;
			Sequence->GetBoneTransform(Local, FSkeletonPoseBoneIndex(Bone), At, false);
			T = T * Local;
		}
		return T.GetLocation();
	};
	const FVector Hips = Place(TEXT("Hips")), Neck = Place(TEXT("Neck"));
	Out.Hips = FVector2D(Hips.X, Hips.Y);
	Out.Yaw = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Neck.Y - Hips.Y, Neck.X - Hips.X)));
	Cache.Add(Clip, Out);
	return Out;
}

ULEZombieBody::ULEZombieBody()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PrePhysics; // before the mesh is posed (prerequisite set in Prepare)
}

ALEZombieCharacter* ULEZombieBody::GetZombie() const
{
	return Cast<ALEZombieCharacter>(GetOwner());
}

USkeletalMeshComponent* ULEZombieBody::GetBody() const
{
	const ALEZombieCharacter* Zombie = GetZombie();
	return Zombie ? Zombie->GetMesh() : nullptr;
}

bool ULEZombieBody::Prepare()
{
	USkeletalMeshComponent* Body = GetBody();
	const USkeletalMesh* Asset = Body ? Body->GetSkeletalMeshAsset() : nullptr;
	if (!Asset || !Body->GetPhysicsAsset() || Body->Bodies.Num() == 0)
	{
		return false;
	}
	if (bPrepared)
	{
		return true;
	}
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	auto Name = [&Ref](const TCHAR* Bone) { const int32 i = FindBone(Ref, Bone); return i != INDEX_NONE ? Ref.GetBoneName(i) : FName(); };
	HipsBone = Name(TEXT("Hips"));
	HeadBone = Name(TEXT("Head"));
	Parts[0].Root = Name(TEXT("Spine"));
	Parts[1].Root = Name(TEXT("LeftUpLeg"));
	Parts[2].Root = Name(TEXT("RightUpLeg"));
	for (const FPart& Part : Parts)
	{
		if (!Body->GetBodyInstance(Part.Root)) { return false; }
	}
	if (!Body->GetBodyInstance(HipsBone))
	{
		return false;
	}
	const FQuat Rest = Ref.GetRefBonePose()[FindBone(Ref, TEXT("Hips"))].GetRotation();
	FrontLocal = Rest.UnrotateVector(FVector(0.0, 1.0, 0.0));
	LeftLocal = Rest.UnrotateVector(FVector(1.0, 0.0, 0.0));
	Groups.Reset();
	for (const FConstraintInstance* Joint : Body->Constraints)
	{
		const FString B = Joint->ConstraintBone1.ToString();
		const bool bLeft = B.Contains(TEXT("Left"));
		Groups.Add(B.Contains(TEXT("Arm")) || B.Contains(TEXT("Hand")) ? (bLeft ? EGroup::ArmLeft : EGroup::ArmRight)
			: B.Contains(TEXT("Leg")) || B.Contains(TEXT("Foot")) ? (bLeft ? EGroup::LegLeft : EGroup::LegRight)
			: B.Contains(TEXT("Neck")) || B.Contains(TEXT("Head")) ? EGroup::Head : EGroup::Trunk);
	}
	Body->AddTickPrerequisiteComponent(this);
	bPrepared = true;
	return true;
}

float ULEZombieBody::MassAt(FName Bone) const
{
	const FBodyInstance* B = GetBody() ? GetBody()->GetBodyInstance(Bone) : nullptr;
	return B ? B->GetBodyMass() : 1.f;
}

void ULEZombieBody::StartMotors()
{
	USkeletalMeshComponent* Body = GetBody();
	Body->bUpdateJointsFromAnimation = true;
	for (FConstraintInstance* Joint : Body->Constraints)
	{
		Joint->SetAngularDriveMode(EAngularDriveMode::SLERP);
		Joint->SetOrientationDriveSLERP(true);
		Joint->SetAngularVelocityDriveSLERP(true);
		Joint->SetAngularVelocityTarget(FVector::ZeroVector);
	}
}

void ULEZombieBody::SetMuscles(TFunctionRef<float(EGroup)> Strength)
{
	const USkeletalMeshComponent* Body = GetBody();
	for (int32 i = 0; i < Body->Constraints.Num() && i < Groups.Num(); ++i)
	{
		Drive(*Body->Constraints[i], Strength(Groups[i]));
	}
}

// ------------------------------------------------------------------------------------------------ one blow

void ULEZombieBody::Strike(FName Bone, const FVector& At, const FVector& Direction, ELEHitRegion Region)
{
	USkeletalMeshComponent* Body = GetBody();
	if (!Body || (GetNetMode() == NM_DedicatedServer && !IsLimp()) || !Prepare())
	{
		return;
	}
	// A bone without a body of its own (a finger, a collar bone): the next one up.
	while (!Bone.IsNone() && !Body->GetBodyInstance(Bone))
	{
		Bone = Body->GetParentBone(Bone);
	}
	if (Bone.IsNone())
	{
		Bone = Parts[0].Root;
	}
	if (!IsLimp())
	{
		if (!Body->bRecentlyRendered)
		{
			return; // nobody sees it, and its pose is old
		}
		const int32 Index = Region == ELEHitRegion::LegLeft ? 1 : Region == ELEHitRegion::LegRight ? 2 : 0;
		if (Index == 0 && Bone == HipsBone)
		{
			Bone = Parts[0].Root;
		}
		if (Mode != EMode::Struck)
		{
			Mode = EMode::Struck;
			Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			StartMotors();
			SetComponentTickEnabled(true);
		}
		FPart& Part = Parts[Index];
		if (!Part.bOn)
		{
			Part.bOn = true;
			Body->SetAllBodiesBelowSimulatePhysics(Part.Root, true, true);
			Body->SetEnableGravityOnAllBodiesBelow(false, Part.Root, true); // the motors only have to undo the blow
			Body->SetAllBodiesBelowLinearVelocity(Part.Root, GetOwner()->GetVelocity(), true);
		}
		Part.Age = 0.f;
		Part.Length = Index == 0 ? 0.6f : 0.42f;
		SetMuscles([](EGroup) { return 260.f; });
	}
	else
	{
		Wake();
	}
	// kg cm/s. No bullet throws a man; these are what a hit looks like it does. Light parts get what they can take.
	const float Mass = MassAt(Bone);
	const float Speed = Region == ELEHitRegion::Head ? 560.f : LEZombie::IsLeg(Region) ? 420.f : LEZombie::IsArm(Region) ? 620.f : 330.f;
	const FVector Impulse = Direction * FMath::Min(Mass * Speed, 6200.f) * CVarHitForce.GetValueOnGameThread() * (IsLimp() ? 0.75f : 1.f);
	if (FBodyInstance* Hit = Body->GetBodyInstance(Bone))
	{
		Hit->AddImpulseAtPosition(Impulse, At);
	}
}

void ULEZombieBody::TickStruck(float Dt)
{
	USkeletalMeshComponent* Body = GetBody();
	bool bAny = false;
	float Youngest = 10.f;
	for (FPart& Part : Parts)
	{
		if (!Part.bOn)
		{
			continue;
		}
		Part.Age += Dt;
		if (Part.Age >= Part.Length)
		{
			Part.bOn = false;
			Body->SetEnableGravityOnAllBodiesBelow(true, Part.Root, true);
			Body->SetAllBodiesBelowSimulatePhysics(Part.Root, false, true);
			continue;
		}
		bAny = true;
		Youngest = FMath::Min(Youngest, Part.Age);
		// All physics at first, handed back to the clip once the motors have brought it near.
		Body->SetAllBodiesBelowPhysicsBlendWeight(Part.Root, 1.f - FMath::SmoothStep(Part.Length * 0.35f, Part.Length, Part.Age), false, true);
	}
	if (!bAny)
	{
		StopStruck();
		return;
	}
	const float S = FMath::Lerp(260.f, 1500.f, FMath::SmoothStep(0.06f, 0.3f, Youngest));
	SetMuscles([S](EGroup) { return S; });
}

void ULEZombieBody::StopStruck()
{
	USkeletalMeshComponent* Body = GetBody();
	for (FPart& Part : Parts)
	{
		if (Part.bOn)
		{
			Part.bOn = false;
			Body->SetEnableGravityOnAllBodiesBelow(true, Part.Root, true);
			Body->SetAllBodiesBelowSimulatePhysics(Part.Root, false, true);
		}
	}
	Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Body->bUpdateJointsFromAnimation = false;
	Mode = EMode::Animated;
	SetComponentTickEnabled(false);
}

// ------------------------------------------------------------------------------------------------ the whole body

void ULEZombieBody::GoLimp(const FVector& Push, ELEHitRegion Region, bool bNowDead)
{
	USkeletalMeshComponent* Body = GetBody();
	ALEZombieCharacter* Zombie = GetZombie();
	if (IsLimp())
	{
		Shove(Push * 0.5);
		if (bNowDead) { Die(Region); }
		return;
	}
	if (!Body || !Prepare())
	{
		return;
	}
	if (!Body->bRecentlyRendered)
	{
		// Out of sight it was not posed: start from where the clips have it now.
		Body->TickAnimation(0.f, false);
		Body->RefreshBoneTransforms();
	}
	OldTickOption = static_cast<uint8>(Body->VisibilityBasedAnimTickOption);
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Body->bEnableUpdateRateOptimizations = false;
	Zombie->GetCharacterMovement()->NetworkSmoothingMode = ENetworkSmoothingMode::Disabled; // it would move the mesh about
	Body->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);

	// The world and other bodies stop it; players walk over it, bullets still find it (ULEPistolComponent::TraceShot).
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionObjectType(ECC_PhysicsBody);
	Body->SetCollisionResponseToAllChannels(ECR_Block);
	Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	const FVector Walking = Zombie->GetVelocity();
	TArray<bool, TInlineAllocator<24>> Flying; // struck parts keep the speed they have
	for (const FBodyInstance* B : Body->Bodies)
	{
		Flying.Add(B && B->bSimulatePhysics);
	}
	for (FPart& Part : Parts)
	{
		Part.bOn = false;
	}
	Body->SetAllBodiesSimulatePhysics(true);
	Body->SetAllBodiesPhysicsBlendWeight(1.f);
	for (int32 i = 0; i < Body->Bodies.Num(); ++i)
	{
		if (FBodyInstance* B = Body->Bodies[i])
		{
			B->SetEnableGravity(true);
			B->SetMaxDepenetrationVelocity(120.f);
			B->SetLinearVelocity(Push + (Flying[i] ? FVector::ZeroVector : Walking), Flying[i]);
		}
	}
	StartMotors();
	Mode = EMode::Limp;
	Wound = Region;
	bDead = bNowDead;
	Age = MuscleAge = RestTime = 0.f;
	Freezing = 0;
	SetComponentTickEnabled(true);
	TickLimp(0.f);
}

void ULEZombieBody::Die(ELEHitRegion Region)
{
	if (IsLimp() && !bDead)
	{
		Wake();
		bDead = true;
		Wound = Region;
		MuscleAge = 0.f;
	}
}

void ULEZombieBody::Shove(const FVector& Speed)
{
	if (IsLimp())
	{
		Wake();
		GetBody()->SetAllPhysicsLinearVelocity(Speed, true);
	}
}

void ULEZombieBody::Wake()
{
	USkeletalMeshComponent* Body = GetBody();
	Freezing = 0;
	RestTime = 0.f;
	if (Mode == EMode::Still)
	{
		Mode = EMode::Limp;
		Body->SetAllBodiesSimulatePhysics(true);
		Body->SetAllBodiesPhysicsBlendWeight(1.f);
		Age = FMath::Max(Age, 2.f);
		SetComponentTickEnabled(true);
	}
	Body->bNoSkeletonUpdate = false;
	Body->WakeAllRigidBodies();
}

void ULEZombieBody::Freeze()
{
	// First no new poses, a few frames later no physics: the last physics pose stays on screen.
	USkeletalMeshComponent* Body = GetBody();
	Body->bNoSkeletonUpdate = true;
	if (++Freezing > 4)
	{
		Body->SetAllBodiesSimulatePhysics(false);
		Mode = EMode::Still;
		SetComponentTickEnabled(false);
		if (ALEZombieCharacter* Zombie = GetZombie())
		{
			Zombie->NotifyBodyStill();
		}
	}
}

void ULEZombieBody::TickLimp(float Dt)
{
	USkeletalMeshComponent* Body = GetBody();
	ALEZombieCharacter* Zombie = GetZombie();
	Age += Dt;
	MuscleAge += Dt;

	// Muscles: from holding a man up to nothing much. (Found in a simulation of this very body: Tools/zombie/fall_sim.py.)
	if (MuscleAge < 1.6f)
	{
		const bool bHead = Wound == ELEHitRegion::Head;
		const float Start = (bDead ? (bHead ? 1100.f : 1700.f) : 3000.f) * CVarMuscles.GetValueOnGameThread();
		const float Half = bDead ? (bHead ? 0.05f : 0.1f) : 0.17f, Rest = bDead ? 9.f : 55.f;
		const float Left = FMath::Pow(0.5f, MuscleAge / Half);
		const EGroup Bad = Wound == ELEHitRegion::LegLeft ? EGroup::LegLeft : EGroup::LegRight;
		const bool bLeg = LEZombie::IsLeg(Wound);
		SetMuscles([=](EGroup Group)
		{
			const float From = Start * (bLeg && Group == Bad ? 0.03f : 1.f);
			return Rest + FMath::Max(0.f, From - Rest) * Left;
		});
	}

	const FBodyInstance* Hips = Body->GetBodyInstance(HipsBone);
	const FBodyInstance* Head = Body->GetBodyInstance(HeadBone);
	const double Moving = FMath::Max(Hips ? Hips->GetUnrealWorldVelocity().Size() : 0.0, Head ? Head->GetUnrealWorldVelocity().Size() : 0.0);
	RestTime = Moving < 14.0 ? RestTime + Dt : 0.f;

	if (Zombie->HasAuthority())
	{
		Zombie->FollowBody(GetHips());
	}
	else if (Age > 0.3f && Hips)
	{
		// Where the server has it. A little pull while it moves; a body at rest is only disturbed when it lies well off.
		FVector Off = Zombie->GetActorLocation() - GetHips();
		Off.Z = 0.0;
		const double Far = Off.Size();
		if (Far > (RestTime > 0.4f ? 40.0 : 8.0))
		{
			if (!Hips->IsInstanceAwake()) { Body->WakeAllRigidBodies(); }
			Body->SetAllPhysicsLinearVelocity(Off.GetClampedToMaxSize(90.0) * (14.0 * Dt), true);
		}
	}
	if (bDead && Dt > 0.f && Age > 1.2f && (RestTime > 0.7f || Age > 9.f || Freezing > 0))
	{
		Freeze();
	}
}

FVector ULEZombieBody::GetHips() const
{
	const FBodyInstance* Hips = GetBody() ? GetBody()->GetBodyInstance(HipsBone) : nullptr;
	return Hips && Hips->IsValidBodyInstance() ? Hips->GetUnrealWorldTransform().GetLocation() : GetOwner()->GetActorLocation();
}

ELELie ULEZombieBody::ReadLie() const
{
	const FBodyInstance* Hips = GetBody()->GetBodyInstance(HipsBone);
	const FQuat Turn = Hips ? Hips->GetUnrealWorldTransform().GetRotation() : FQuat::Identity;
	const double Front = Turn.RotateVector(FrontLocal).Z, Left = Turn.RotateVector(LeftLocal).Z;
	if (FMath::Abs(Front) > 0.55)
	{
		return Front > 0.0 ? ELELie::Back : ELELie::Face;
	}
	return Left < 0.0 ? ELELie::Left : ELELie::Right;
}

FTransform ULEZombieBody::GetStance(const UAnimSequenceBase* Clip) const
{
	const FLELyingPose Pose = FLELyingPose::Measure(Clip);
	const USkeletalMeshComponent* Body = GetBody();
	const FVector Hips = GetHips();
	const FVector Along = Body->GetBoneLocation(HeadBone) - Hips;
	const float Facing = Along.Size2D() > 12.0 ? static_cast<float>(Along.Rotation().Yaw) - Pose.Yaw : static_cast<float>(GetOwner()->GetActorRotation().Yaw) - 90.f;
	const FVector Shift = FRotator(0.f, Facing, 0.f).RotateVector(FVector(Pose.Hips.X, Pose.Hips.Y, 0.0) * Body->GetComponentScale().X);
	// (The mesh is turned -90 in the capsule.)
	return FTransform(FRotator(0.f, Facing + 90.f, 0.f), FVector(Hips.X - Shift.X, Hips.Y - Shift.Y, GetOwner()->GetActorLocation().Z));
}

void ULEZombieBody::Rise()
{
	USkeletalMeshComponent* Body = GetBody();
	ALEZombieCharacter* Zombie = GetZombie();
	if (!IsLimp() || !Body)
	{
		return;
	}
	Body->bNoSkeletonUpdate = false;
	const TArray<FTransform> Shown = Body->GetComponentSpaceTransforms();
	const FTransform Was = Body->GetComponentTransform();
	const FVector Scale = Body->GetComponentScale();
	Body->SetAllBodiesSimulatePhysics(false);
	Body->SetCollisionProfileName(TEXT("CharacterMesh"));
	Body->bUpdateJointsFromAnimation = false;
	Body->AttachToComponent(Zombie->GetCapsuleComponent(), FAttachmentTransformRules::KeepWorldTransform);
	Body->SetRelativeLocationAndRotation(FVector(0.0, 0.0, -92.0), FRotator(0.0, -90.0, 0.0), false, nullptr, ETeleportType::TeleportPhysics);
	Body->SetWorldScale3D(Scale);
	const FTransform Is = Body->GetComponentTransform();

	// The pose it lies in, bone by bone: the clip takes over from there.
	const FReferenceSkeleton& Ref = Body->GetSkeletalMeshAsset()->GetRefSkeleton();
	TArray<FTransform> Local;
	Local.SetNum(FMath::Min(Shown.Num(), Ref.GetNum()));
	for (int32 i = 0; i < Local.Num(); ++i)
	{
		const int32 Parent = Ref.GetParentIndex(i);
		Local[i] = Parent == INDEX_NONE ? (Shown[i] * Was).GetRelativeTransform(Is) : Shown[i].GetRelativeTransform(Shown[Parent]);
	}
	if (ULEZombieAnimInstance* Anim = Cast<ULEZombieAnimInstance>(Body->GetAnimInstance()))
	{
		Anim->TakePose(MoveTemp(Local));
	}
	Body->VisibilityBasedAnimTickOption = static_cast<EVisibilityBasedAnimTickOption>(OldTickOption);
	Body->bEnableUpdateRateOptimizations = true;
	Zombie->GetCharacterMovement()->NetworkSmoothingMode = ENetworkSmoothingMode::Exponential;
	Mode = EMode::Animated;
	SetComponentTickEnabled(false);
}

void ULEZombieBody::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!GetBody() || GetBody()->Bodies.Num() == 0)
	{
		return;
	}
	if (Mode == EMode::Struck)
	{
		TickStruck(DeltaTime);
	}
	else if (Mode == EMode::Limp)
	{
		TickLimp(DeltaTime);
	}
}

void ULEZombieBody::OnComponentDestroyed(bool bDestroyingHierarchy)
{
	Mode = EMode::Animated;
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}
