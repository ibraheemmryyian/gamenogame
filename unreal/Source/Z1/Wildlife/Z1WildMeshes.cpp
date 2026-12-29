#include "Wildlife/Z1WildMeshes.h"
#include "Animation/AnimSequence.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"

namespace
{
	TAutoConsoleVariable<float> CVarZ1WildYaw(TEXT("z1.WildYaw"), -90.f, TEXT("Degrees added to imported animals so they face the way they walk."));
	const FName WildSlot(TEXT("Wild"));

	void Describe(const z1::wild::Mesh& From, FMeshDescription& Out)
	{
		FStaticMeshAttributes Attributes(Out);
		Attributes.Register();
		TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector3f> Tangents = Attributes.GetVertexInstanceTangents();
		TVertexInstanceAttributesRef<float> Signs = Attributes.GetVertexInstanceBinormalSigns();
		TVertexInstanceAttributesRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
		TPolygonGroupAttributesRef<FName> SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();
		UVs.SetNumChannels(3);   // 0 place, 1 red and green, 2 blue and roughness: as UVs, which keep their precision

		const FPolygonGroupID Group = Out.CreatePolygonGroup();
		SlotNames[Group] = WildSlot;
		const int32 Count = static_cast<int32>(From.Verts.size());
		Out.ReserveNewVertices(Count);
		Out.ReserveNewVertexInstances(Count);
		Out.ReserveNewTriangles(From.Triangles());
		TArray<FVertexInstanceID> Corners;
		Corners.Reserve(Count);
		for (const z1::wild::Vert& V : From.Verts)
		{
			const FVertexID Vertex = Out.CreateVertex();
			Positions[Vertex] = FVector3f(V.X, V.Y, V.Z);
			const FVertexInstanceID Corner = Out.CreateVertexInstance(Vertex);
			const FVector3f Normal(V.Nx, V.Ny, V.Nz);
			Normals[Corner] = Normal;
			Tangents[Corner] = FVector3f::CrossProduct(Normal, FMath::Abs(Normal.Z) < 0.9f ? FVector3f(0, 0, 1) : FVector3f(1, 0, 0)).GetSafeNormal();
			Signs[Corner] = 1.0f;
			UVs.Set(Corner, 0, FVector2f(V.U, V.V));
			UVs.Set(Corner, 1, FVector2f(V.R, V.G));
			UVs.Set(Corner, 2, FVector2f(V.B, V.Rough));
			Corners.Add(Corner);
		}
		TArray<FVertexInstanceID> Three;
		Three.SetNum(3);
		for (int32 T = 0; T < From.Triangles(); ++T)
		{
			for (int32 K = 0; K < 3; ++K) Three[K] = Corners[From.Tris[T * 3 + K]];
			Out.CreateTriangle(Group, Three);
		}
	}

	/** the shortest name that has the animal's word and one of the clip's words, and none that mean another clip */
	UAnimSequence* Clip(const TArray<FAssetData>& Found, const TCHAR* Animal, std::initializer_list<const TCHAR*> Words)
	{
		const FAssetData* Best = nullptr;
		for (const FAssetData& Data : Found)
		{
			if (Data.AssetClassPath != UAnimSequence::StaticClass()->GetClassPathName()) continue;
			const FString Name = Data.AssetName.ToString().ToLower();
			if (!Name.Contains(Animal)) continue;
			bool bOther = false, bIs = false;
			for (const TCHAR* Not : {TEXT("left"), TEXT("right"), TEXT("back"), TEXT("turn"), TEXT("jump"), TEXT("swim"), TEXT("start"), TEXT("stop")}) bOther |= Name.Contains(Not);
			for (const TCHAR* Word : Words) bIs |= Name.Contains(Word);
			if (bIs && !bOther && (!Best || Data.AssetName.ToString().Len() < Best->AssetName.ToString().Len())) Best = &Data;
		}
		return Best ? Cast<UAnimSequence>(Best->GetAsset()) : nullptr;
	}
}

namespace Z1WildMeshes
{
	UStaticMesh* Make(const TArray<z1::wild::Mesh>& Levels, double Near, double Far)
	{
		UStaticMesh* Mesh = NewObject<UStaticMesh>(GetTransientPackage(), NAME_None, RF_Transient);
		FStaticMaterial Part(nullptr, WildSlot);
#if WITH_EDITORONLY_DATA
		Part.ImportedMaterialSlotName = WildSlot;
#endif
		Mesh->GetStaticMaterials().Add(Part);
		TArray<FMeshDescription> Descriptions;
		Descriptions.SetNum(Levels.Num());
		TArray<const FMeshDescription*> List;
		for (int32 L = 0; L < Levels.Num(); ++L)
		{
			Describe(Levels[L], Descriptions[L]);
			List.Add(&Descriptions[L]);
		}
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bBuildSimpleCollision = false;
		Params.bFastBuild = true;
		Mesh->BuildFromMeshDescriptions(List, Params);
		// a level is used while the mesh is smaller on screen than its size here: about 2.2 x radius / distance
		if (FStaticMeshRenderData* Data = Levels.Num() > 1 ? Mesh->GetRenderData() : nullptr)
		{
			const double Radius = Mesh->GetBounds().SphereRadius;
			const double At[3] = {0.0, Near, Far};
			for (int32 L = 1; L < Levels.Num() && L < 3; ++L) Data->ScreenSize[L].Default = static_cast<float>(2.2 * Radius / FMath::Max(1.0, At[L]));
			Data->ScreenSize[0].Default = FMath::Max(8.0f, Data->ScreenSize[1].Default * 2.0f);
		}
		return Mesh;
	}

	UMaterialInterface* Material()
	{
		// REVISION in the plugin's z1_wild.py; the folder number is VERSION in its init_unreal.py
		const FString Name(TEXT("M_Z1_Wild_r2"));
		for (int32 Version = 30; Version > 0; --Version)
		{
			const FString Package = FString::Printf(TEXT("/Z1Graphics/Materials/V%d/%s"), Version, *Name);
			if (!FPackageName::DoesPackageExist(Package)) continue;
			if (UMaterialInterface* Found = LoadObject<UMaterialInterface>(nullptr, *(Package + TEXT(".") + Name))) return Found;
		}
		return nullptr;
	}

	void LoadReal(TArray<FZ1CharacterArt>& Out, int32 (&At)[6][2])
	{
		Out.Reset();
		for (auto& Row : At) for (int32& Index : Row) Index = INDEX_NONE;
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		// the Fab pack first, if the player added it, then the game's own (ArtSource/Animals) for what it lacks;
		// one folder at a time, so a mesh never gets another skeleton's movements
		for (const TCHAR* Folder : {TEXT("/Game/AnimalVarietyPack"), TEXT("/Game/Z1/Art/Animals")})
		{
			Registry.ScanPathsSynchronous({FString(Folder)});
			TArray<FAssetData> Found;
			Registry.GetAssetsByPath(FName(Folder), Found, true);
			if (Found.Num() == 0) continue;
			// which word in an asset's name fills which animal: the pack's wolf stands in for the dog, its pig for the boar
			struct FMatch { const TCHAR* Word; int32 Beast, Variant; };
			for (const FMatch& M : {FMatch{TEXT("stag"), 0, 0}, FMatch{TEXT("doe"), 0, 1}, FMatch{TEXT("boar"), 1, 0}, FMatch{TEXT("pig"), 1, 0}, FMatch{TEXT("rabbit"), 2, 0},
				FMatch{TEXT("fox"), 3, 0}, FMatch{TEXT("dog"), 4, 0}, FMatch{TEXT("wolf"), 4, 0}, FMatch{TEXT("rat"), 5, 0}})
			{
				if (At[M.Beast][M.Variant] != INDEX_NONE) continue;
				FZ1CharacterArt Art;
				for (const FAssetData& Data : Found)
				{
					if (Data.AssetClassPath != USkeletalMesh::StaticClass()->GetClassPathName() || !Data.AssetName.ToString().ToLower().Contains(M.Word)) continue;
					Art.Mesh = Cast<USkeletalMesh>(Data.GetAsset());
					if (Art.Mesh) break;
				}
				if (!Art.Mesh) continue;
				const auto Add = [&](const TCHAR* Ours, std::initializer_list<const TCHAR*> Words)
				{
					if (UAnimSequence* Sequence = Clip(Found, M.Word, Words)) Art.Clips.Add(FName(Ours), Sequence);
				};
				Add(TEXT("idle"), {TEXT("idle")});
				Add(TEXT("walk"), {TEXT("walk")});
				Add(TEXT("run"), {TEXT("run"), TEXT("gallop")});
				Add(TEXT("graze"), {TEXT("graz"), TEXT("eat"), TEXT("feed")});
				Add(TEXT("attack"), {TEXT("attack"), TEXT("bite")});
				Add(TEXT("rest"), {TEXT("sleep"), TEXT("lie"), TEXT("rest"), TEXT("sit")});
				Add(TEXT("dead"), {TEXT("death"), TEXT("die")});
				// it has to stand, walk and lie dead, or the one made in code is better
				if (!Art.Clips.Contains(FName(TEXT("idle"))) || !Art.Clips.Contains(FName(TEXT("walk"))) || !Art.Clips.Contains(FName(TEXT("dead")))) continue;
				At[M.Beast][M.Variant] = Out.Add(MoveTemp(Art));
			}
		}
		for (auto& Row : At)   // one of a kind does for both coats
		{
			if (Row[0] == INDEX_NONE) Row[0] = Row[1];
			if (Row[1] == INDEX_NONE) Row[1] = Row[0];
		}
	}

	double MeshYaw() { return CVarZ1WildYaw.GetValueOnGameThread(); }
}
