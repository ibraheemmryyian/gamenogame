#include "Z1SurvivorPose.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "ReferenceSkeleton.h"

namespace
{
	TAutoConsoleVariable<int32> CVarZ1PoseSkeleton(TEXT("z1.PoseSkeleton"), 1,
		TEXT("1: work and fight gestures move the bones of imported characters. 0: clips only."));

	z1::player::BoneT ToBone(const FTransform& T)
	{
		const FQuat Q = T.GetRotation();
		const FVector V = T.GetTranslation();
		z1::player::BoneT Bone;
		Bone.q = { Q.X, Q.Y, Q.Z, Q.W };
		Bone.t = { V.X, V.Y, V.Z };
		Bone.s = T.GetScale3D().X;
		return Bone;
	}

	// which bones are which, once for each mesh
	void Prepare(FZ1PosedBody& Posed, USkeletalMesh* Mesh)
	{
		if (Posed.BuiltFor.Get() == Mesh) return;
		Posed.BuiltFor = Mesh;
		const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
		std::vector<std::string> Names;
		std::vector<int> Parents;
		std::vector<z1::player::BoneT> Rest;
		for (int32 I = 0; I < Ref.GetRawBoneNum(); ++I)
		{
			Names.push_back(std::string(TCHAR_TO_UTF8(*Ref.GetBoneName(I).ToString())));
			Parents.push_back(Ref.GetParentIndex(I));
			Rest.push_back(ToBone(Ref.GetRefBonePose()[I]));
		}
		Posed.Map = z1::player::MapBones(Names, Parents);
		Posed.Axes = z1::player::AxesOf(Posed.Map, Rest);
		const int Hand = Posed.Map.At(z1::player::Limb::HandR), Fore = Posed.Map.At(z1::player::Limb::ForeR);
		Posed.HandBone = Hand >= 0 ? Ref.GetBoneName(Hand) : NAME_None;
		Posed.ForeBone = Fore >= 0 ? Ref.GetBoneName(Fore) : NAME_None;
	}
}

namespace Z1SurvivorPose
{
	void Update(AActor* Owner, FZ1PosedBody& Posed, USkeletalMeshComponent* Clip, const z1::player::Rig& Base,
		const z1::player::Rig& Act, const z1::player::ArmWeights& Arms, bool bGesture, bool Visible)
	{
		if (!Owner || !Clip) return;
		USkeletalMesh* Mesh = Clip->GetSkeletalMeshAsset();
		if (!Mesh) return;
		Prepare(Posed, Mesh);

		const bool bPose = Visible && Posed.Map.Valid() && CVarZ1PoseSkeleton.GetValueOnGameThread() != 0
			&& (bGesture || Arms.right > 0 || Arms.left > 0);
		if (bPose && !Posed.Shown)
		{
			UPoseableMeshComponent* Made = NewObject<UPoseableMeshComponent>(Owner);
			Made->SetMobility(EComponentMobility::Movable);
			Made->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Made->SetCanEverAffectNavigation(false);
			Made->SetupAttachment(Clip->GetAttachParent());
			Made->RegisterComponent();
			Posed.Shown = Made;
			// the hidden clip must go on moving: it is what the poseable copies
			Clip->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		}

		bool bShown = false;
		if (bPose)
		{
			UPoseableMeshComponent* Shown = Posed.Shown;
			if (Shown->GetSkinnedAsset() != Mesh)
			{
				Shown->SetSkinnedAssetAndUpdate(Mesh);
				for (int32 I = 0; I < Clip->GetNumMaterials(); ++I) Shown->SetMaterial(I, Clip->GetMaterial(I));
			}
			Shown->SetRelativeTransform(Clip->GetRelativeTransform());
			Shown->CopyPoseFromSkeletalComponent(Clip);
			TArray<FTransform>& Local = Shown->BoneSpaceTransforms;
			if (Local.Num() == static_cast<int32>(Posed.Map.parent.size()))
			{
				std::vector<z1::player::BoneT> Bones;
				Bones.reserve(Local.Num());
				for (const FTransform& T : Local) Bones.push_back(ToBone(T));
				z1::player::PoseSkeleton(Posed.Map, Posed.Axes, Base, Act, Arms, Bones);
				for (int32 I = 0; I < Local.Num(); ++I)
				{
					const z1::player::BoneT& Bone = Bones[I];
					Local[I].SetRotation(FQuat(Bone.q.x, Bone.q.y, Bone.q.z, Bone.q.w).GetNormalized());
					Local[I].SetTranslation(FVector(Bone.t.x, Bone.t.y, Bone.t.z));
				}
				Shown->RefreshBoneTransforms(nullptr);
				bShown = true;
			}
		}
		if (Posed.Shown) Posed.Shown->SetVisibility(bShown);
		Clip->SetVisibility(Visible && !bShown);
	}

	bool HandR(const FZ1PosedBody& Posed, const USkeletalMeshComponent* Clip, FVector& Out)
	{
		if (!Clip || Posed.HandBone.IsNone() || Posed.ForeBone.IsNone()) return false;
		const USkinnedMeshComponent* Seen = Posed.Shown && Posed.Shown->IsVisible()
			? static_cast<const USkinnedMeshComponent*>(Posed.Shown.Get()) : Clip;
		const FVector Wrist = Seen->GetSocketLocation(Posed.HandBone);
		// the grip is in the palm, a little past the wrist
		Out = Wrist + (Wrist - Seen->GetSocketLocation(Posed.ForeBone)).GetSafeNormal() * 7.0;
		return true;
	}
}
