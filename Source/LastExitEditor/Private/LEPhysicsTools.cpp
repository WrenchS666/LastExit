// LAST EXIT - ULEGraphTools::BuildPhysicsBody: a body measured outside Unreal becomes a physics asset.

#include "LEGraphTools.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Dom/JsonObject.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/PhysicsConstraintTemplate.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"

namespace
{
	FVector ReadVector(const TSharedPtr<FJsonObject>& O, const TCHAR* Field)
	{
		const TArray<TSharedPtr<FJsonValue>>& V = O->GetArrayField(Field);
		return FVector(V[0]->AsNumber(), V[1]->AsNumber(), V[2]->AsNumber());
	}

	/** Frame from its X and Y axis. */
	FQuat ReadFrame(const TSharedPtr<FJsonObject>& O, const TCHAR* X, const TCHAR* Y)
	{
		const FVector AxisX = ReadVector(O, X).GetSafeNormal(), AxisY = ReadVector(O, Y).GetSafeNormal();
		return FMatrix(AxisX, AxisY, FVector::CrossProduct(AxisX, AxisY), FVector::ZeroVector).ToQuat().GetNormalized();
	}
}

FString ULEGraphTools::BuildPhysicsBody(const TArray<USkeletalMesh*>& Meshes, const FString& AssetPath, const FString& JsonFile)
{
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (Meshes.Num() == 0 || !Meshes[0] || !FFileHelper::LoadFileToString(Text, *JsonFile)
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		return TEXT("no mesh or no readable file");
	}
	const FReferenceSkeleton& Ref = Meshes[0]->GetRefSkeleton();
	auto FindBone = [&Ref](const FString& Name)
	{
		for (int32 i = 0; i < Ref.GetNum(); ++i)
		{
			FString S = Ref.GetBoneName(i).ToString();
			int32 Colon = INDEX_NONE;
			if (S.FindLastChar(TEXT(':'), Colon)) { S = S.Mid(Colon + 1); }
			S.RemoveFromStart(TEXT("mixamorig_"));
			if (S.Equals(Name, ESearchCase::IgnoreCase)) { return i; }
		}
		return static_cast<int32>(INDEX_NONE);
	};
	auto Rest = [&Ref](int32 Bone)
	{
		FTransform T = FTransform::Identity;
		for (; Bone != INDEX_NONE; Bone = Ref.GetParentIndex(Bone))
		{
			T = T * Ref.GetRefBonePose()[Bone];
		}
		return T;
	};

	const FString Name = FPackageName::GetShortName(AssetPath);
	UPackage* Package = CreatePackage(*AssetPath);
	Package->FullyLoad();
	UPhysicsAsset* Asset = FindObject<UPhysicsAsset>(Package, *Name);
	const bool bNew = Asset == nullptr;
	if (bNew)
	{
		Asset = NewObject<UPhysicsAsset>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
		FAssetRegistryModule::AssetCreated(Asset);
	}
	Asset->PreEditChange(nullptr);
	Asset->SkeletalBodySetups.Empty();
	Asset->ConstraintSetup.Empty();
	Asset->CollisionDisableTable.Empty();

	TMap<FString, int32> Index;
	double Worst = 0.0;
	float Mass = 0.f;
	for (const TSharedPtr<FJsonValue>& Value : Root->GetArrayField(TEXT("bodies")))
	{
		const TSharedPtr<FJsonObject> B = Value->AsObject();
		const FString BoneText = B->GetStringField(TEXT("bone"));
		const int32 Bone = FindBone(BoneText);
		if (Bone == INDEX_NONE)
		{
			return TEXT("no bone ") + BoneText;
		}
		const FTransform BoneAt = Rest(Bone);
		USkeletalBodySetup* Setup = NewObject<USkeletalBodySetup>(Asset, NAME_None, RF_Transactional);
		Setup->BoneName = Ref.GetBoneName(Bone);
		Setup->CollisionTraceFlag = CTF_UseSimpleAsComplex;
		Setup->PhysicsType = PhysType_Default;
		Setup->bConsiderForBounds = true;
		const float Scale = static_cast<float>(BoneAt.GetScale3D().X);
		FKSphylElem Capsule(static_cast<float>(B->GetNumberField(TEXT("radius"))) / Scale, static_cast<float>(B->GetNumberField(TEXT("length"))) / Scale);
		const FVector Axis = BoneAt.GetRotation().UnrotateVector(ReadVector(B, TEXT("axis"))).GetSafeNormal();
		Capsule.Center = BoneAt.InverseTransformPosition(ReadVector(B, TEXT("center")));
		Capsule.Rotation = FRotationMatrix::MakeFromZ(Axis).Rotator();
		Setup->AggGeom.SphylElems.Add(Capsule);
		const float Kilo = static_cast<float>(B->GetNumberField(TEXT("mass")));
		Mass += Kilo;
		Setup->DefaultInstance.SetMassOverride(Kilo, true);
		Setup->DefaultInstance.LinearDamping = 0.02f;
		Setup->DefaultInstance.AngularDamping = 0.6f;
		Setup->InvalidatePhysicsData();
		Setup->CreatePhysicsMeshes();
		Index.Add(BoneText, Asset->SkeletalBodySetups.Add(Setup));

		FString Parent;
		if (!B->TryGetStringField(TEXT("parent"), Parent))
		{
			continue;
		}
		const int32 ParentBone = FindBone(Parent);
		if (ParentBone == INDEX_NONE)
		{
			return TEXT("no bone ") + Parent;
		}
		const FVector At = ReadVector(B, TEXT("at"));
		Worst = FMath::Max(Worst, FVector::Dist(At, BoneAt.GetLocation()));
		const FTransform ParentAt = Rest(ParentBone);
		UPhysicsConstraintTemplate* Joint = NewObject<UPhysicsConstraintTemplate>(Asset, NAME_None, RF_Transactional);
		FConstraintInstance& C = Joint->DefaultInstance;
		C.JointName = Setup->BoneName;
		C.ConstraintBone1 = Setup->BoneName;
		C.ConstraintBone2 = Ref.GetBoneName(ParentBone);
		C.SetRefFrame(EConstraintFrame::Frame1, FTransform(BoneAt.GetRotation().Inverse() * ReadFrame(B, TEXT("child_x"), TEXT("child_y")), FVector::ZeroVector));
		C.SetRefFrame(EConstraintFrame::Frame2, FTransform(ParentAt.GetRotation().Inverse() * ReadFrame(B, TEXT("parent_x"), TEXT("parent_y")), ParentAt.InverseTransformPosition(BoneAt.GetLocation())));
		const TArray<TSharedPtr<FJsonValue>>& Limits = B->GetArrayField(TEXT("limits"));
		C.SetAngularSwing1Limit(ACM_Limited, static_cast<float>(Limits[0]->AsNumber()));
		C.SetAngularSwing2Limit(ACM_Limited, static_cast<float>(Limits[1]->AsNumber()));
		C.SetAngularTwistLimit(ACM_Limited, static_cast<float>(Limits[2]->AsNumber()));
		C.SetDisableCollision(true);
		Joint->SetDefaultProfile(C);
		Asset->ConstraintSetup.Add(Joint);
	}
	Asset->UpdateBodySetupIndexMap();
	Asset->UpdateBoundsBodiesArray();

	TSet<FIntPoint> Touch;
	for (const TSharedPtr<FJsonValue>& Value : Root->GetArrayField(TEXT("touch")))
	{
		const TArray<TSharedPtr<FJsonValue>>& Pair = Value->AsArray();
		const int32 A = Index.FindRef(Pair[0]->AsString()), B = Index.FindRef(Pair[1]->AsString());
		Touch.Add(FIntPoint(FMath::Min(A, B), FMath::Max(A, B)));
	}
	for (int32 A = 0; A < Asset->SkeletalBodySetups.Num(); ++A)
	{
		for (int32 B = A + 1; B < Asset->SkeletalBodySetups.Num(); ++B)
		{
			if (!Touch.Contains(FIntPoint(A, B)))
			{
				Asset->DisableCollision(A, B);
			}
		}
	}
	Asset->SetPreviewMesh(Meshes[0]);
	Asset->PostEditChange();
	Asset->MarkPackageDirty();
	for (USkeletalMesh* Mesh : Meshes)
	{
		if (Mesh)
		{
			Mesh->SetPhysicsAsset(Asset);
			Mesh->MarkPackageDirty();
		}
	}
	return FString::Printf(TEXT("%s %s: %d bodies, %.1f kg, %d joints, joints at most %.2f cm from the measured place"), Worst < 3.0 ? TEXT("ok") : TEXT("DOES NOT FIT"),
		*Name, Asset->SkeletalBodySetups.Num(), Mass, Asset->ConstraintSetup.Num(), Worst);
}
