#include "Core/Z1Shapes.h"
#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"

using z1::models::Figure;
using z1::models::TreeKind;

namespace
{
	const FName Z1Slot[2] = {FName(TEXT("First")), FName(TEXT("Second"))};

	void Describe(const z1::models::Mesh& From, int32 SlotCount, FMeshDescription& Out)
	{
		FStaticMeshAttributes Attributes(Out);
		Attributes.Register();
		TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector3f> Tangents = Attributes.GetVertexInstanceTangents();
		TVertexInstanceAttributesRef<float> Signs = Attributes.GetVertexInstanceBinormalSigns();
		TVertexInstanceAttributesRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
		TVertexInstanceAttributesRef<FVector4f> Colours = Attributes.GetVertexInstanceColors();
		TPolygonGroupAttributesRef<FName> SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();

		TArray<FPolygonGroupID> Groups;
		for (int32 S = 0; S < SlotCount; ++S)
		{
			const FPolygonGroupID Group = Out.CreatePolygonGroup();
			SlotNames[Group] = Z1Slot[S];
			Groups.Add(Group);
		}
		TArray<FVertexInstanceID> Corners;
		Corners.Reserve(static_cast<int32>(From.Verts.size()));
		for (const z1::models::Vertex& V : From.Verts)
		{
			const FVertexID Vertex = Out.CreateVertex();
			Positions[Vertex] = FVector3f(V.X, V.Y, V.Z);
			const FVertexInstanceID Corner = Out.CreateVertexInstance(Vertex);
			const FVector3f Normal(V.Nx, V.Ny, V.Nz);
			Normals[Corner] = Normal;
			Tangents[Corner] = FVector3f::CrossProduct(Normal, FMath::Abs(Normal.Z) < 0.9f ? FVector3f(0, 0, 1) : FVector3f(1, 0, 0)).GetSafeNormal();
			Signs[Corner] = 1.0f;
			UVs.Set(Corner, 0, FVector2f(V.U, V.V));
			Colours[Corner] = FVector4f(V.Shade, V.Shade, V.Shade, 1.0f);
			Corners.Add(Corner);
		}
		for (int32 T = 0; T < From.Triangles(); ++T)
		{
			TArray<FVertexInstanceID> Three;
			for (int32 K = 0; K < 3; ++K) Three.Add(Corners[From.Tris[T * 3 + K]]);
			Out.CreateTriangle(Groups[FMath::Min<int32>(From.Slots[T], SlotCount - 1)], Three);
		}
	}

	/** kept for the life of the process: the meshes hold no materials and nothing of any world */
	UStaticMesh* Make(uint32 Key, TFunctionRef<z1::models::Mesh(int32)> Level, int32 Levels, int32 SlotCount)
	{
		static TMap<uint32, UStaticMesh*> Made;
		if (UStaticMesh** Known = Made.Find(Key)) return *Known;

		UStaticMesh* Mesh = NewObject<UStaticMesh>(GetTransientPackage(), NAME_None, RF_Transient);
		for (int32 S = 0; S < SlotCount; ++S)
		{
			FStaticMaterial Slot(nullptr, Z1Slot[S]);
#if WITH_EDITORONLY_DATA
			Slot.ImportedMaterialSlotName = Z1Slot[S];  // a packaged game has no such field
#endif
			Mesh->GetStaticMaterials().Add(Slot);
		}

		TArray<FMeshDescription> Descriptions;
		Descriptions.SetNum(Levels);
		TArray<const FMeshDescription*> List;
		for (int32 L = 0; L < Levels; ++L)
		{
			Describe(Level(L), SlotCount, Descriptions[L]);
			List.Add(&Descriptions[L]);
		}
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bBuildSimpleCollision = false;
		Params.bFastBuild = true;
		Mesh->BuildFromMeshDescriptions(List, Params);

		// how large on screen each level of detail still is
		static const float Sizes[] = {1.0f, 0.35f, 0.11f};
		if (FStaticMeshRenderData* Data = Mesh->GetRenderData())
		{
			for (int32 L = 0; L < Levels && L < 3; ++L) Data->ScreenSize[L].Default = Sizes[L];
		}
		Mesh->AddToRoot();
		Made.Add(Key, Mesh);
		return Mesh;
	}

	UStaticMesh* One(uint32 Key, TFunctionRef<z1::models::Mesh()> Build, int32 SlotCount = 1)
	{
		return Make(Key, [&Build](int32) { return Build(); }, 1, SlotCount);
	}
}

namespace Z1Shapes
{
	UStaticMesh* Tree(TreeKind Kind, int32 Variant)
	{
		return Make(100 + static_cast<uint32>(Kind) * 16 + Variant, [Kind, Variant](int32 Lod) { return z1::models::Tree(Kind, Variant, Lod); },
			3, Kind == TreeKind::Dead ? 1 : 2);
	}
	UStaticMesh* Bush(int32 Variant) { return One(200 + Variant, [Variant] { return z1::models::Bush(Variant); }); }
	UStaticMesh* Fern(int32 Variant) { return One(300 + Variant, [Variant] { return z1::models::Fern(Variant); }); }
	UStaticMesh* Rock(int32 Variant) { return One(400 + Variant, [Variant] { return z1::models::Rock(Variant); }); }
	UStaticMesh* Person(Figure Part) { return One(500 + static_cast<uint32>(Part), [Part] { return z1::models::Person(Part); }); }
	UStaticMesh* Lying() { return One(600, [] { return z1::models::Lying(); }); }
	UStaticMesh* Arm() { return One(601, [] { return z1::models::Arm(); }); }
	UStaticMesh* Hair() { return One(602, [] { return z1::models::Hair(); }); }
	UStaticMesh* SoftBox() { return One(603, [] { return z1::models::SoftBox(); }); }
	UStaticMesh* CarBody() { return One(604, [] { return z1::models::CarBody(); }); }
	UStaticMesh* CarCab() { return One(605, [] { return z1::models::CarCab(); }); }
}
