// Materials, trees and rocks. Ground cover is in Z1GroundCover.cpp.
#include "Graphics/Z1DressingModule.h"
#include "Graphics/Z1Graphics.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

using z1::look::Surface;

namespace
{
	/** how the generated masters should treat one kind of surface */
	struct FFinish
	{
		const TCHAR* Master;
		float Roughness;
		float Pattern;    // 0 plain, 1 boards, 2 bricks, 3 panels, 4 ribbed metal, 5 slabs
		float Variation;  // patchiness of the colour
		float Bump;
		float Metal;
	};

	FFinish FinishFor(Surface What, const FString& Building)
	{
		switch (What)
		{
		case Surface::Grass:        return {TEXT("M_Z1_Ground"), 0.92f, 0.0f, 0.65f, 1.0f, 0.0f};
		case Surface::Rock:         return {TEXT("M_Z1_Ground"), 0.82f, 0.0f, 0.45f, 1.6f, 0.0f};
		case Surface::Sand:         return {TEXT("M_Z1_Ground"), 0.90f, 0.0f, 0.25f, 0.6f, 0.0f};
		case Surface::Asphalt:      return {TEXT("M_Z1_Ground"), 0.78f, 0.0f, 0.30f, 0.5f, 0.0f};
		case Surface::Dirt:         return {TEXT("M_Z1_Ground"), 0.88f, 0.0f, 0.55f, 1.2f, 0.0f};
		case Surface::Pavement:     return {TEXT("M_Z1_Ground"), 0.82f, 5.0f, 0.30f, 0.4f, 0.0f};
		case Surface::WallWood:     return {TEXT("M_Z1_Surface"), 0.80f, 1.0f, 0.45f, 1.0f, 0.0f};
		case Surface::WallBrick:    return {TEXT("M_Z1_Surface"), 0.85f, 2.0f, 0.35f, 1.0f, 0.0f};
		case Surface::WallPlaster:
			return {TEXT("M_Z1_Surface"), 0.86f, Building == TEXT("house") ? 1.0f : 0.0f, 0.30f, 0.5f, 0.0f};
		case Surface::WallConcrete:
			if (Building == TEXT("warehouse") || Building == TEXT("barracks")) return {TEXT("M_Z1_Surface"), 0.55f, 4.0f, 0.35f, 1.0f, 0.4f};
			if (Building == TEXT("tower")) return {TEXT("M_Z1_Surface"), 0.35f, 3.0f, 0.15f, 0.4f, 0.5f};
			return {TEXT("M_Z1_Surface"), 0.84f, 3.0f, 0.35f, 0.5f, 0.0f};
		case Surface::Floor:        return {TEXT("M_Z1_Surface"), 0.75f, 1.0f, 0.40f, 0.6f, 0.0f};
		case Surface::Trim:         return {TEXT("M_Z1_Surface"), 0.70f, 1.0f, 0.40f, 0.8f, 0.0f};
		case Surface::Bark:         return {TEXT("M_Z1_Surface"), 0.95f, 4.0f, 0.50f, 2.0f, 0.0f};
		case Surface::Stone:        return {TEXT("M_Z1_Surface"), 0.85f, 0.0f, 0.50f, 1.8f, 0.0f};
		case Surface::Metal:        return {TEXT("M_Z1_Surface"), 0.45f, 0.0f, 0.30f, 0.3f, 0.7f};
		case Surface::Paint:        return {TEXT("M_Z1_Surface"), 0.40f, 0.0f, 0.20f, 0.2f, 0.0f};
		case Surface::Glass:        return {TEXT("M_Z1_Glass"), 0.06f, 0.0f, 0.0f, 0.0f, 0.0f};
		case Surface::Water:        return {TEXT("M_Z1_Water"), 0.04f, 0.0f, 0.0f, 1.0f, 0.0f};
		case Surface::Needles:      return {TEXT("M_Z1_Canopy"), 0.80f, 0.0f, 0.45f, 0.0f, 0.0f};
		case Surface::Leaves:       return {TEXT("M_Z1_Canopy"), 0.75f, 0.0f, 0.45f, 0.0f, 0.0f};
		default:                    return {nullptr, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
		}
	}

	bool IsWall(Surface What)
	{
		return What == Surface::WallWood || What == Surface::WallBrick || What == Surface::WallPlaster || What == Surface::WallConcrete;
	}

	// --- placeholder trees: stacked tiers, sized like the art slots expect (metres at scale 1)
	struct FTier { double Bottom, Height, Width, Offset; };
	const FTier PineTiers[] = {{3.6, 5.2, 5.2, 0.0}, {6.2, 4.6, 4.2, 0.0}, {8.7, 4.0, 3.1, 0.0}, {11.0, 4.0, 1.9, 0.0}};
	const FTier FirTiers[] = {{2.4, 5.6, 4.6, 0.0}, {5.2, 5.2, 3.8, 0.0}, {8.2, 4.8, 2.9, 0.0}, {11.3, 5.2, 1.8, 0.0}};
	const FTier LeafTiers[] = {{5.0, 5.4, 7.0, 0.0}, {7.2, 4.4, 4.6, 1.6}, {6.0, 3.8, 4.2, -1.8}};
	const double TreeHeight[4] = {15.0, 16.5, 12.0, 9.0};
}

AZ1DressingModule::AZ1DressingModule()
{
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

void AZ1DressingModule::InitModule(UZ1GameSubsystem& Game)
{
	Map = Z1Graphics::WorldActor(this);
	if (!Map || !Game.IsWorldLoaded()) return;
	FlatMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	GrassMaterial = Z1Graphics::Generated(TEXT("M_Z1_Grass"));

	static const TCHAR* const TreeSlots[4] = {TEXT("SM_tree_pine"), TEXT("SM_tree_fir"), TEXT("SM_tree_broadleaf"), TEXT("SM_tree_dead")};
	for (int32 K = 0; K < 4; ++K) Z1Graphics::SlotMeshes(TEXT("Trees"), TreeSlots[K], TreeArt[K].Meshes);
	static const TCHAR* const CoverSlots[5] = {TEXT("SM_grass"), TEXT("SM_bush"), TEXT("SM_fern"), TEXT("SM_pebble"), TEXT("SM_deadfall")};
	for (int32 K = 0; K < 5; ++K) Z1Graphics::SlotMeshes(TEXT("Foliage"), CoverSlots[K], CoverArt[K].Meshes);
	Z1Graphics::SlotMeshes(TEXT("Rocks"), TEXT("SM_rock"), RockArt.Meshes);

	// is there anything to paint with: the generated materials, or ground and building materials from a pack
	bCanPaint = Z1Graphics::Generated(TEXT("M_Z1_Ground")) != nullptr;
	for (int32 I = 0; I < static_cast<int32>(Surface::Count) && !bCanPaint; ++I)
	{
		const Surface What = static_cast<Surface>(I);
		bCanPaint = Z1Graphics::SlotMaterial(UTF8_TO_TCHAR(z1::look::SlotCategory(What)), UTF8_TO_TCHAR(z1::look::SlotName(What))) != nullptr;
	}

	// trees first: it reads the flat colours the repaint replaces
	TakeOverTrees();
	TakeOverRocks();
	Repaint();

	Game.OnTreeFelled.AddUObject(this, &AZ1DressingModule::HandleTree);
	Game.OnWorldReset.AddUObject(this, &AZ1DressingModule::HandleReset);
}

void AZ1DressingModule::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Map) return;
	// the world folder rebuilds ground chunks as the viewer moves, each time with fresh flat materials
	Repaint();
	UpdateGround();
}

// ------------------------------------------------------------------------------------------------ materials

void AZ1DressingModule::Repaint()
{
	if (!bCanPaint || !Map) return;
	if (Map->GetComponents().Num() != ComponentsSeen)
	{
		ComponentsSeen = Map->GetComponents().Num();
		TInlineComponentArray<UMeshComponent*> Found(Map.Get());
		MapMeshes.Reset();
		for (UMeshComponent* Component : Found) MapMeshes.Add(Component);
	}
	for (UMeshComponent* Component : MapMeshes)
	{
		if (!Component) continue;
		const int32 Count = Component->GetNumMaterials();
		for (int32 Slot = 0; Slot < Count; ++Slot)
		{
			UMaterialInstanceDynamic* Flat = Cast<UMaterialInstanceDynamic>(Component->GetMaterial(Slot));
			if (Flat && Flat->Parent == FlatMaterial && !LeftAlone.Contains(Flat)) Paint(Component, Slot, Flat);
		}
	}
}

void AZ1DressingModule::Paint(UMeshComponent* Component, int32 Slot, UMaterialInstanceDynamic* Flat)
{
	const FLinearColor Colour = Flat->K2_GetVectorParameterValue(TEXT("Color"));
	const Surface What = SurfaceOf(Component, Colour);
	UMaterialInterface* Look = nullptr;
	if (What != Surface::None) Look = MaterialFor(What, Colour, IsWall(What) ? BuildingAt(Component) : FString());
	if (Look) Component->SetMaterial(Slot, Look);
	else LeftAlone.Add(Flat);
}

Surface AZ1DressingModule::SurfaceOf(const UMeshComponent* Component, const FLinearColor& Flat) const
{
	using z1::look::Shape;
	Shape Of = Shape::Cube;
	if (Component->IsA<UProceduralMeshComponent>()) Of = Shape::Ground;
	else if (const UStaticMeshComponent* Static = Cast<UStaticMeshComponent>(Component))
	{
		const UStaticMesh* Mesh = Static->GetStaticMesh();
		if (Mesh == Z1Art::Cube()) Of = Shape::Cube;
		else if (Mesh == Z1Art::Cylinder()) Of = Shape::Cylinder;
		else if (Mesh == Z1Art::Cone()) Of = Shape::Cone;
		else if (Mesh == Z1Art::Sphere()) Of = Shape::Sphere;
		else if (Mesh == Z1Art::Plane()) Of = Shape::Plane;
		else return Surface::None;
	}
	else return Surface::None;
	return z1::look::Classify(Of, Flat.R, Flat.G, Flat.B);
}

FString AZ1DressingModule::BuildingAt(const UMeshComponent* Component) const
{
	UZ1GameSubsystem* Game = GameState();
	// a building's walls are centred on it; the fences are one component spread over the whole map
	const FBoxSphereBounds Bounds = Component->Bounds;
	if (!Game || Bounds.BoxExtent.X > 6000.0 || Bounds.BoxExtent.Y > 6000.0) return FString();
	const z1::World& Rules = Game->Rules();
	const int32 Index = Rules.BOf[Rules.GroundCell(Bounds.Origin.X / Z1Coords::CM, Bounds.Origin.Y / Z1Coords::CM)];
	return Index >= 0 ? FString(UTF8_TO_TCHAR(Rules.Buildings[Index].Type.c_str())) : FString();
}

UMaterialInterface* AZ1DressingModule::MaterialFor(Surface What, const FLinearColor& Flat, const FString& Building)
{
	const FString Key = FString::Printf(TEXT("%d:%s:%s"), static_cast<int32>(What), *Flat.ToFColor(true).ToHex(), *Building);
	if (const TObjectPtr<UMaterialInterface>* Known = Looks.Find(Key)) return *Known;

	UMaterialInterface* Result = nullptr;
	const FString Category = UTF8_TO_TCHAR(z1::look::SlotCategory(What));
	if (!Category.IsEmpty())
	{
		// a pack's material wins: first the one for this building type, then the one for the kind of surface
		if (IsWall(What) && !Building.IsEmpty()) Result = Z1Graphics::SlotMaterial(*Category, TEXT("M_wall_") + Building);
		if (!Result) Result = Z1Graphics::SlotMaterial(*Category, UTF8_TO_TCHAR(z1::look::SlotName(What)));
	}
	if (!Result)
	{
		const FFinish Finish = FinishFor(What, Building);
		if (UMaterialInterface* Master = Finish.Master ? Z1Graphics::Generated(Finish.Master) : nullptr)
		{
			UMaterialInstanceDynamic* Made = UMaterialInstanceDynamic::Create(Master, this);
			Made->SetVectorParameterValue(TEXT("Tint"), Flat);
			Made->SetScalarParameterValue(TEXT("Roughness"), Finish.Roughness);
			Made->SetScalarParameterValue(TEXT("Pattern"), Finish.Pattern);
			Made->SetScalarParameterValue(TEXT("Variation"), Finish.Variation);
			Made->SetScalarParameterValue(TEXT("Bump"), Finish.Bump);
			Made->SetScalarParameterValue(TEXT("Metal"), Finish.Metal);
			Result = Made;
		}
	}
	Looks.Add(Key, Result);
	return Result;
}

// ------------------------------------------------------------------------------------------------ trees and rocks

UInstancedStaticMeshComponent* AZ1DressingModule::NewInstances(UStaticMesh* Mesh, bool bShadows)
{
	// unlike Z1Art::Instances, keeps the mesh's own materials
	UHierarchicalInstancedStaticMeshComponent* Component = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetStaticMesh(Mesh);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCastShadow(bShadows);
	Component->SetupAttachment(RootComponent);
	Component->RegisterComponent();
	return Component;
}

void AZ1DressingModule::TakeOverTrees()
{
	const bool bArt = TreeArt[0].Meshes.Num() + TreeArt[1].Meshes.Num() + TreeArt[2].Meshes.Num() + TreeArt[3].Meshes.Num() > 0;
	if (!bArt && !Z1Graphics::Generated(TEXT("M_Z1_Canopy"))) return;  // nothing better: leave the world's trees

	// hide the world folder's trunks and crowns
	TInlineComponentArray<UStaticMeshComponent*> Found(Map.Get());
	for (UStaticMeshComponent* Component : Found)
	{
		UMaterialInstanceDynamic* Flat = Cast<UMaterialInstanceDynamic>(Component->GetMaterial(0));
		if (!Flat || Flat->Parent != FlatMaterial) continue;
		const Surface What = SurfaceOf(Component, Flat->K2_GetVectorParameterValue(TEXT("Color")));
		if (What == Surface::Bark || What == Surface::Needles || What == Surface::Leaves) Component->SetVisibility(false);
	}

	const z1::World& Rules = GameState()->Rules();
	const FLinearColor Bark(0.07f, 0.04f, 0.02f), Pine(0.018f, 0.06f, 0.028f), Fir(0.012f, 0.042f, 0.024f), Leaf(0.055f, 0.115f, 0.022f);

	// gather every transform per component, then add them in one go
	TArray<UInstancedStaticMeshComponent*> Components;
	TArray<TArray<FTransform>> Pending;
	auto Track = [&Components, &Pending](UInstancedStaticMeshComponent* Component)
	{
		Pending.AddDefaulted();
		return Components.Add(Component);
	};
	auto Placeholder = [this, &Track](UStaticMesh* Mesh, const FLinearColor& Colour, Surface What)
	{
		UInstancedStaticMeshComponent* Component = NewInstances(Mesh, true);
		UMaterialInterface* Look = MaterialFor(What, Colour, FString());
		if (!Look) Look = Z1Art::Color(Component, Colour);
		Component->SetMaterial(0, Look);
		return Track(Component);
	};
	const int32 Trunks = Placeholder(Z1Art::Cylinder(), Bark, Surface::Bark);
	const int32 Pines = Placeholder(Z1Art::Cone(), Pine, Surface::Needles);
	const int32 Firs = Placeholder(Z1Art::Cone(), Fir, Surface::Needles);
	const int32 Crowns = Placeholder(Z1Art::Sphere(), Leaf, Surface::Leaves);

	TArray<int32> Art[4];
	for (int32 K = 0; K < 4; ++K)
	{
		for (UStaticMesh* Mesh : TreeArt[K].Meshes) Art[K].Add(Track(NewInstances(Mesh, true)));
	}

	auto Put = [this, &Components, &Pending](int32 Tree, int32 Into, const FTransform& At)
	{
		TreeParts.FindOrAdd(Tree).Add({Components[Into], Pending[Into].Num(), At});
		Pending[Into].Add(At);
	};

	for (const z1::Tree& T : Rules.Trees)
	{
		const int32 Kind = FMath::Clamp<int32>(T.Kind, 0, 3);
		const double S = T.S;
		const double Yaw = Z1Coords::YawToUE(T.Rot);
		if (Art[Kind].Num() > 0)
		{
			// scaled to the slot's height, whatever size the pack made it
			const int32 Variant = static_cast<int32>((static_cast<uint32>(T.Id) * 2654435761u >> 16) % static_cast<uint32>(Art[Kind].Num()));
			const UStaticMesh* Mesh = TreeArt[Kind].Meshes[Variant];
			const double Scale = TreeHeight[Kind] * Z1Coords::CM * S / FMath::Max(1.0, static_cast<double>(Mesh->GetBoundingBox().Max.Z));
			Put(T.Id, Art[Kind][Variant], FTransform(FRotator(0.0, Yaw, 0.0), Z1Coords::ToUE(T.X, T.Y, T.Z), FVector(Scale)));
			continue;
		}

		const double Trunk = (Kind == 3 ? 8.0 : (Kind == 2 ? 6.5 : 11.0)) * S;
		Put(T.Id, Trunks, Z1Art::Box(FVector(T.X, T.Y + Trunk * 0.5 - 0.3, T.Z), FVector(0.45 * S, Trunk, 0.45 * S)));
		if (Kind == 3) continue;
		const FTier* Tiers = Kind == 0 ? PineTiers : (Kind == 1 ? FirTiers : LeafTiers);
		const int32 Count = Kind == 2 ? 3 : 4;
		const int32 Into = Kind == 0 ? Pines : (Kind == 1 ? Firs : Crowns);
		const double Turn = FMath::DegreesToRadians(Yaw);
		for (int32 I = 0; I < Count; ++I)
		{
			const FTier& Tier = Tiers[I];
			const FVector Centre(T.X + FMath::Cos(Turn) * Tier.Offset * S, T.Y + (Tier.Bottom + Tier.Height * 0.5) * S, T.Z + FMath::Sin(Turn) * Tier.Offset * S);
			Put(T.Id, Into, Z1Art::Box(Centre, FVector(Tier.Width * S, Tier.Height * S, Tier.Width * S), Yaw + I * 37.0));
		}
	}

	for (int32 I = 0; I < Components.Num(); ++I)
	{
		if (Pending[I].Num() > 0) Components[I]->AddInstances(Pending[I], false, true, false);
	}
	HandleReset();  // trees already felled
}

void AZ1DressingModule::HandleTree(int32 TreeId)
{
	if (const TArray<FTreePart>* Parts = TreeParts.Find(TreeId))
	{
		for (const FTreePart& Part : *Parts)
		{
			FTransform Gone = Part.Transform;
			Gone.SetScale3D(FVector::ZeroVector);
			Part.Component->UpdateInstanceTransform(Part.Index, Gone, true, true, true);
		}
	}
}

void AZ1DressingModule::HandleReset()
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game) return;
	const z1::World& Rules = Game->Rules();
	TSet<UInstancedStaticMeshComponent*> Changed;
	for (const TPair<int32, TArray<FTreePart>>& Pair : TreeParts)
	{
		const bool bFelled = Rules.Trees[Pair.Key].Felled;
		for (const FTreePart& Part : Pair.Value)
		{
			FTransform Transform = Part.Transform;
			if (bFelled) Transform.SetScale3D(FVector::ZeroVector);
			// redraw once at the end, not for every one of thousands of trees
			Part.Component->UpdateInstanceTransform(Part.Index, Transform, true, false, true);
			Changed.Add(Part.Component);
		}
	}
	for (UInstancedStaticMeshComponent* Component : Changed) Component->MarkRenderStateDirty();
}

void AZ1DressingModule::TakeOverRocks()
{
	if (RockArt.Meshes.Num() == 0) return;
	TInlineComponentArray<UStaticMeshComponent*> Found(Map.Get());
	for (UStaticMeshComponent* Component : Found)
	{
		UMaterialInstanceDynamic* Flat = Cast<UMaterialInstanceDynamic>(Component->GetMaterial(0));
		if (Flat && Flat->Parent == FlatMaterial && SurfaceOf(Component, Flat->K2_GetVectorParameterValue(TEXT("Color"))) == Surface::Stone)
		{
			Component->SetVisibility(false);
		}
	}
	TArray<UInstancedStaticMeshComponent*> Components;
	TArray<TArray<FTransform>> Pending;
	for (UStaticMesh* Mesh : RockArt.Meshes)
	{
		Components.Add(NewInstances(Mesh, true));
		Pending.AddDefaulted();
	}
	int32 I = 0;
	for (const FZ1Rock& Rock : GameState()->Data().Rocks)
	{
		const int32 Variant = I++ % Components.Num();
		const FBox Box = RockArt.Meshes[Variant]->GetBoundingBox();
		const double Scale = 1.6 * Z1Coords::CM * Rock.Scale / FMath::Max(1.0, FMath::Max(Box.GetSize().X, Box.GetSize().Y));
		// bedded a little into the ground
		const FVector At = Z1Coords::ToUE(Rock.Pos) - FVector(0.0, 0.0, Box.Min.Z * Scale + 10.0);
		Pending[Variant].Add(FTransform(FRotator(0.0, Z1Coords::YawToUE(Rock.Rot), 0.0), At, FVector(Scale)));
	}
	for (int32 V = 0; V < Components.Num(); ++V)
	{
		if (Pending[V].Num() > 0) Components[V]->AddInstances(Pending[V], false, true, false);
	}
}
