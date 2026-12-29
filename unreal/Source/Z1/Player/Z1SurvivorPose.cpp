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
		const FVector S = T.GetScale3D();
		z1::player::BoneT Bone;
		Bone.q = { Q.X, Q.Y, Q.Z, Q.W };
		Bone.t = { V.X, V.Y, V.Z };
		// only even, positive scales: anything else (a mirrored or squashed bone) is refused by Plausible
		Bone.s = S.X > 0 && S.Equals(FVector(S.X), 0.01 * S.X) ? S.X : -1.0;
		return Bone;
	}

	// which bones are which, once for each mesh
	void Prepare(FZ1PosedBody& Posed, USkeletalMesh* Mesh)
	{
		if (Posed.BuiltFor.Get() == Mesh) return;
		Posed.BuiltFor = Mesh;
		Posed.bComplained = false;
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
		Posed.bUsable = z1::player::Plausible(Posed.Map, Rest);
		if (!Posed.bUsable) UE_LOG(LogTemp, Warning, TEXT("Z1: %s has not the bones expected; its work gestures are off"), *Mesh->GetName());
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

		const bool bPose = Visible && Posed.bUsable && CVarZ1PoseSkeleton.GetValueOnGameThread() != 0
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
				if (z1::player::PoseSkeleton(Posed.Map, Posed.Axes, Base, Act, Arms, Bones))
				{
					for (int32 I = 0; I < Local.Num(); ++I)
					{
						const z1::player::BoneT& Bone = Bones[I];
						Local[I].SetRotation(FQuat(Bone.q.x, Bone.q.y, Bone.q.z, Bone.q.w).GetNormalized());
						Local[I].SetTranslation(FVector(Bone.t.x, Bone.t.y, Bone.t.z));
					}
					Shown->RefreshBoneTransforms(nullptr);
					bShown = true;
				}
				else if (!Posed.bComplained)
				{
					Posed.bComplained = true;
					UE_LOG(LogTemp, Warning, TEXT("Z1: a gesture came out broken on %s; showing the clip"), *Mesh->GetName());
				}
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
