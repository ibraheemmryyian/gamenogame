#include "City/Z1CityMeshes.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"

namespace
{
	const FName CitySlots[2] = {FName(TEXT("Wall")), FName(TEXT("Trim"))};

	void DescribeOne(const z1::city::Mesh& From, FMeshDescription& Out)
	{
		FStaticMeshAttributes Attributes(Out);
		Attributes.Register();
		TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector3f> Tangents = Attributes.GetVertexInstanceTangents();
		TVertexInstanceAttributesRef<float> Signs = Attributes.GetVertexInstanceBinormalSigns();
		TVertexInstanceAttributesRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
		TPolygonGroupAttributesRef<FName> SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();
		// 0 place on the face, 1 what it is made of, 2 and 3 its colour and dirt: UVs, not vertex colours, because
		// those would be squeezed into 8 bits with a gamma curve on the way
		UVs.SetNumChannels(4);

		FPolygonGroupID Groups[2];
		for (int32 S = 0; S < 2; ++S)
		{
			Groups[S] = Out.CreatePolygonGroup();
			SlotNames[Groups[S]] = CitySlots[S];
		}
		const int32 Count = static_cast<int32>(From.Verts.size());
		Out.ReserveNewVertices(Count);
		Out.ReserveNewVertexInstances(Count);
		Out.ReserveNewTriangles(From.Triangles());
		TArray<FVertexInstanceID> Corners;
		Corners.Reserve(Count);
		for (const z1::city::Vert& V : From.Verts)
		{
			const FVertexID Vertex = Out.CreateVertex();
			Positions[Vertex] = FVector3f(V.X, V.Y, V.Z);
			const FVertexInstanceID Corner = Out.CreateVertexInstance(Vertex);
			const FVector3f Normal(V.Nx, V.Ny, V.Nz);
			Normals[Corner] = Normal;
			Tangents[Corner] = FVector3f::CrossProduct(Normal, FMath::Abs(Normal.Z) < 0.9f ? FVector3f(0, 0, 1) : FVector3f(1, 0, 0)).GetSafeNormal();
			Signs[Corner] = 1.0f;
			UVs.Set(Corner, 0, FVector2f(V.U, V.V));
			UVs.Set(Corner, 1, FVector2f(V.Kind, V.Gloss));
			UVs.Set(Corner, 2, FVector2f(V.R, V.G));
			UVs.Set(Corner, 3, FVector2f(V.B, V.Grime));
			Corners.Add(Corner);
		}
		TArray<FVertexInstanceID> Three;
		Three.SetNum(3);
		for (int32 T = 0; T < From.Triangles(); ++T)
		{
			for (int32 K = 0; K < 3; ++K) Three[K] = Corners[From.Tris[T * 3 + K]];
			Out.CreateTriangle(Groups[From.Slots[T] ? 1 : 0], Three);
		}
	}

	template <typename T>
	T* LoadIfThere(const FString& Package, const FString& Name)
	{
		if (!FPackageName::DoesPackageExist(Package)) return nullptr;
		return LoadObject<T>(nullptr, *(Package + TEXT(".") + Name));
	}
	const TCHAR* const CityRoots[] = {TEXT("/Game/Z1/Art/"), TEXT("/Game/Z1/Open/")};
}

namespace Z1CityMeshes
{
	void Describe(const TArray<z1::city::Mesh>& Levels, TArray<FMeshDescription>& Out)
	{
		Out.Reset();
		Out.SetNum(Levels.Num());
		for (int32 L = 0; L < Levels.Num(); ++L) DescribeOne(Levels[L], Out[L]);
	}

	UStaticMesh* Make(const TArray<z1::city::Mesh>& Levels, double Near, double Far)
	{
		TArray<FMeshDescription> Described;
		Describe(Levels, Described);
		return Build(Described, Near, Far);
	}

	UStaticMesh* Build(const TArray<FMeshDescription>& Levels, double Near, double Far)
	{
		UStaticMesh* Mesh = NewObject<UStaticMesh>(GetTransientPackage(), NAME_None, RF_Transient);
		for (const FName& Name : CitySlots)
		{
			FStaticMaterial Part(nullptr, Name);
#if WITH_EDITORONLY_DATA
			Part.ImportedMaterialSlotName = Name;  // a packaged game has no such field
#endif
			Mesh->GetStaticMaterials().Add(Part);
		}

		TArray<const FMeshDescription*> List;
		for (const FMeshDescription& Level : Levels) List.Add(&Level);
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bBuildSimpleCollision = false;
		Params.bFastBuild = true;
		Params.bCommitMeshDescription = false;  // the editor would pack away a copy of every wall as if to save it
		Params.bMarkPackageDirty = false;
		Mesh->BuildFromMeshDescriptions(List, Params);

		// a level is used while the mesh is smaller on screen than its size here: about 2.2 x radius / distance
		if (FStaticMeshRenderData* Data = Mesh->GetRenderData())
		{
			const double Radius = Mesh->GetBounds().SphereRadius;
			const double At[3] = {0.0, Near, Far};
			for (int32 L = 1; L < Levels.Num() && L < 3; ++L) Data->ScreenSize[L].Default = static_cast<float>(2.2 * Radius / FMath::Max(1.0, At[L]));
			Data->ScreenSize[0].Default = FMath::Max(8.0f, Levels.Num() > 1 ? Data->ScreenSize[1].Default * 2.0f : 1.0f);
		}
		return Mesh;
	}

	void Slot(const char* Category, const char* Name, TArray<UStaticMesh*>& Out)
	{
		Out.Reset();
		for (const TCHAR* Root : CityRoots)
		{
			for (int32 Variant = 0; Variant <= 10; ++Variant)
			{
				const FString Asset = Variant == 0 ? FString(UTF8_TO_TCHAR(Name)) : FString::Printf(TEXT("%s_%02d"), UTF8_TO_TCHAR(Name), Variant);
				if (UStaticMesh* Found = LoadIfThere<UStaticMesh>(FString(Root) + UTF8_TO_TCHAR(Category) + TEXT("/") + Asset, Asset)) Out.Add(Found);
			}
			if (Out.Num() > 0) return;
		}
	}

	UMaterialInterface* SlotMaterial(const FString& Name)
	{
		for (const TCHAR* Root : CityRoots)
		{
			if (UMaterialInterface* Found = LoadIfThere<UMaterialInterface>(FString(Root) + TEXT("Buildings/") + Name, Name)) return Found;
		}
		return nullptr;
	}

	UMaterialInterface* Generated(const TCHAR* Name)
	{
		// the folder number is VERSION in the plugin's init_unreal.py, which the graphics folder raises now and then
		for (int32 Version = 30; Version > 0; --Version)
		{
			if (UMaterialInterface* Found = LoadIfThere<UMaterialInterface>(FString::Printf(TEXT("/Z1Graphics/Materials/V%d/%s"), Version, Name), Name)) return Found;
		}
		return nullptr;
	}
}
