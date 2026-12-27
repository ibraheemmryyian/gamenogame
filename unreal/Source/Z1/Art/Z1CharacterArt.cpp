#include "Art/Z1CharacterArt.h"
#include "Animation/AnimSequence.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Modules/ModuleManager.h"

namespace
{
	TAutoConsoleVariable<float> CVarZ1ArtYaw(TEXT("z1.ArtYaw"), -90.f,
		TEXT("Degrees added to character meshes so they face the way they walk."));

	// Imported asset names carry more than ours (prefixes, suffixes), so a clip is found by the part that is ours,
	// not followed by a letter or digit: A_zombie_01_die must not pick up A_zombie_01_die2.
	bool Names(const FString& Asset, const FString& Ours)
	{
		const int32 At = Asset.Find(Ours, ESearchCase::IgnoreCase);
		if (At == INDEX_NONE) return false;
		const int32 After = At + Ours.Len();
		return After >= Asset.Len() || !FChar::IsAlnum(Asset[After]);
	}

	bool LoadOne(IAssetRegistry& Registry, const FString& Folder, const FString& Slot, FZ1CharacterArt& Out)
	{
		TArray<FAssetData> Found;
		Registry.GetAssetsByPath(FName(*Folder), Found, true);
		static const TCHAR* const ClipNames[] = {
			TEXT("idle"), TEXT("walk"), TEXT("limp"), TEXT("run"), TEXT("crawl"), TEXT("attack"), TEXT("attack2"),
			TEXT("lunge"), TEXT("stagger"), TEXT("die"), TEXT("die2"), TEXT("getup"), TEXT("crouch"), TEXT("work"),
			TEXT("sit"), TEXT("aim"), TEXT("melee"), TEXT("dead")};
		for (const FAssetData& Data : Found)
		{
			if (!Out.Mesh && Data.AssetClassPath == USkeletalMesh::StaticClass()->GetClassPathName())
			{
				Out.Mesh = Cast<USkeletalMesh>(Data.GetAsset());
			}
			else if (Data.AssetClassPath == UAnimSequence::StaticClass()->GetClassPathName())
			{
				const FString Asset = Data.AssetName.ToString();
				for (const TCHAR* Clip : ClipNames)
				{
					if (!Names(Asset, FString::Printf(TEXT("A_%s_%s"), *Slot, Clip))) continue;
					if (UAnimSequence* Sequence = Cast<UAnimSequence>(Data.GetAsset())) Out.Clips.Add(FName(Clip), Sequence);
				}
			}
		}
		return Out.Mesh != nullptr && Out.Clips.Contains(FName(TEXT("idle")));
	}
}

namespace Z1Characters
{
	void Load(const TCHAR* Category, const TCHAR* Prefix, int32 Count, TArray<FZ1CharacterArt>& Out)
	{
		Out.Reset();
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		Registry.ScanPathsSynchronous({FString(TEXT("/Game/Z1"))});
		for (int32 I = 1; I <= Count; ++I)
		{
			const FString Slot = FString::Printf(TEXT("%s%02d"), Prefix, I);
			for (const TCHAR* Root : {TEXT("/Game/Z1/Art/"), TEXT("/Game/Z1/Open/")})
			{
				FZ1CharacterArt Art;
				if (LoadOne(Registry, FString(Root) + Category + TEXT("/SK_") + Slot, Slot, Art))
				{
					Out.Add(MoveTemp(Art));
					break;
				}
			}
		}
	}

	void Wear(AActor* Owner, FZ1CharacterBody& Body, const TArray<FZ1CharacterArt>& Art, int32 Index)
	{
		if (!Body.Component)
		{
			USkeletalMeshComponent* Made = NewObject<USkeletalMeshComponent>(Owner);
			Made->SetMobility(EComponentMobility::Movable);
			Made->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Made->SetCanEverAffectNavigation(false);
			Made->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
			Made->SetupAttachment(Owner->GetRootComponent());
			Made->RegisterComponent();
			Body.Component = Made;
			Body.Art = INDEX_NONE;
		}
		if (Body.Art == Index || !Art.IsValidIndex(Index)) return;
		Body.Art = Index;
		Body.Clip = NAME_None;
		Body.Component->SetSkeletalMeshAsset(Art[Index].Mesh);
		Body.Component->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	}

	float Length(const TArray<FZ1CharacterArt>& Art, int32 Index, const char* Clip)
	{
		if (!Art.IsValidIndex(Index)) return 0.f;
		const TObjectPtr<UAnimSequence>* Found = Art[Index].Clips.Find(FName(ANSI_TO_TCHAR(Clip)));
		return Found && *Found ? (*Found)->GetPlayLength() : 0.f;
	}

	float Pose(FZ1CharacterBody& Body, const TArray<FZ1CharacterArt>& Art, const char* Clip, float Fraction)
	{
		if (!Body.Component || !Art.IsValidIndex(Body.Art)) return 0.f;
		const TMap<FName, TObjectPtr<UAnimSequence>>& Clips = Art[Body.Art].Clips;
		FName Name(ANSI_TO_TCHAR(Clip));
		if (!Clips.Contains(Name)) Name = FName(TEXT("idle"));
		const TObjectPtr<UAnimSequence>* Found = Clips.Find(Name);
		if (!Found || !*Found) return 0.f;
		if (Body.Clip != Name)
		{
			Body.Clip = Name;
			Body.Component->SetAnimation(*Found);
		}
		const float Seconds = (*Found)->GetPlayLength();
		Body.Component->SetPosition(FMath::Clamp(Fraction, 0.f, 1.f) * Seconds, false);
		return Seconds;
	}

	float MeshYaw() { return CVarZ1ArtYaw.GetValueOnGameThread(); }
}
