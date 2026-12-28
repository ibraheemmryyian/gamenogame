// Materials, trees and rocks. Ground cover is in Z1GroundCover.cpp.
#include "Graphics/Z1DressingModule.h"
#include "Graphics/Z1Graphics.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Core/Z1Shapes.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstance.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "SceneTypes.h"
#include "UObject/UnrealType.h"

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
	LeafMaterial = Z1Graphics::Generated(TEXT("M_Z1_Leaves"));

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

	FillOwnShapes();
	BuildTrees();
	TakeOverRocks();
	BuildStreets();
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
		FString Slot = UTF8_TO_TCHAR(z1::look::SlotName(What));
		if (IsWall(What) && !Building.IsEmpty())
		{
			Slot = TEXT("M_wall_") + Building;
			Result = Z1Graphics::SlotMaterial(*Category, Slot);
		}
		if (!Result) Result = Z1Graphics::SlotMaterial(*Category, UTF8_TO_TCHAR(z1::look::SlotName(What)));
		// Packs hand out material instances. The plain materials import_art.py makes for the photo textures give way
		// to our own, which reads the same textures and also knows rain, occlusion and how not to look tiled.
		if (!Cast<UMaterialInstance>(Result))
		{
			if (UMaterialInterface* Photo = PhotoLook(What, Flat, Slot)) Result = Photo;
		}
	}
	if (!Result)
	{
		const FFinish Finish = FinishFor(What, Building);
		if (UMaterialInterface* Master = Finish.Master ? Z1Graphics::Generated(Finish.Master) : nullptr)
		{
			UMaterialInstanceDynamic* Made = UMaterialInstanceDynamic::Create(Master, this);
			// the paving slabs glare next to the road at their flat colour
			Made->SetVectorParameterValue(TEXT("Tint"), What == Surface::Pavement ? Flat * 0.65f : Flat);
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

UMaterialInterface* AZ1DressingModule::PhotoLook(Surface What, const FLinearColor& Flat, const FString& Slot)
{
	UMaterialInterface* Master = Z1Graphics::Generated(TEXT("M_Z1_Photo"));
	const z1::look::Photo* Set = z1::look::PhotoFor(TCHAR_TO_UTF8(*Slot));
	if (!Master || !Set) return nullptr;
	const FString Asset = UTF8_TO_TCHAR(Set->Asset);
	UTexture2D* Colour = Z1Graphics::PhotoTexture(*Asset, TEXT("Color"));
	UTexture2D* Normal = Z1Graphics::PhotoTexture(*Asset, TEXT("NormalDX"));
	UTexture2D* Rough = Z1Graphics::PhotoTexture(*Asset, TEXT("Roughness"));
	if (!Colour || !Normal || !Rough) return nullptr;
	UTexture2D* Occlusion = Z1Graphics::PhotoTexture(*Asset, TEXT("AmbientOcclusion"));

	UMaterialInstanceDynamic* Made = UMaterialInstanceDynamic::Create(Master, this);
	Made->SetTextureParameterValue(TEXT("ColourMap"), Colour);
	Made->SetTextureParameterValue(TEXT("NormalMap"), Normal);
	Made->SetTextureParameterValue(TEXT("RoughMap"), Rough);
	if (Occlusion) Made->SetTextureParameterValue(TEXT("AOMap"), Occlusion);
	Made->SetScalarParameterValue(TEXT("AOStrength"), Occlusion ? 1.0f : 0.0f);
	Made->SetScalarParameterValue(TEXT("Tile"), static_cast<float>(Set->TileCm));
	// walls keep a little of the game's colour, so two brick blocks side by side are not the same brick
	FLinearColor Tint = FLinearColor::White;
	if (IsWall(What))
	{
		const float Light = FMath::Max(0.05f, Flat.GetLuminance());
		Tint = FMath::Lerp(FLinearColor::White, FLinearColor(Flat.R / Light, Flat.G / Light, Flat.B / Light), 0.3f);
	}
	Made->SetVectorParameterValue(TEXT("Tint"), Tint);
	Made->SetScalarParameterValue(TEXT("Metal"), Asset.StartsWith(TEXT("CorrugatedSteel")) ? 0.6f : 0.0f);
	// only the ground collects puddles
	Made->SetScalarParameterValue(TEXT("Puddles"), Slot.StartsWith(TEXT("M_ground_")) ? 1.0f : 0.0f);
	return Made;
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
	// swaying leaves would otherwise redraw every shadow every frame. The property is protected, so set it by name.
	if (const FEnumProperty* Caching = FindFProperty<FEnumProperty>(UPrimitiveComponent::StaticClass(), TEXT("ShadowCacheInvalidationBehavior")))
	{
		Caching->GetUnderlyingProperty()->SetIntPropertyValue(Caching->ContainerPtrToValuePtr<void>(Component),
			static_cast<int64>(EShadowCacheInvalidationBehavior::Rigid));
	}
	Component->SetupAttachment(RootComponent);
	Component->RegisterComponent();
	return Component;
}

UMaterialInterface* AZ1DressingModule::LeafLook(const FLinearColor& Tint)
{
	UMaterialInterface* Master = LeafMaterial ? LeafMaterial.Get() : GrassMaterial.Get();
	if (!Master) return Z1Art::Color(this, Tint);
	UMaterialInstanceDynamic* Made = UMaterialInstanceDynamic::Create(Master, this);
	Made->SetVectorParameterValue(TEXT("Tint"), Tint);
	return Made;
}

void AZ1DressingModule::FillOwnShapes()
{
	using z1::models::TreeKind;
	const FLinearColor Bark(0.07f, 0.042f, 0.024f);
	const FLinearColor Crown[3] = {FLinearColor(0.040f, 0.095f, 0.040f), FLinearColor(0.022f, 0.068f, 0.036f), FLinearColor(0.075f, 0.140f, 0.028f)};
	UMaterialInterface* BarkLook = MaterialFor(Surface::Bark, Bark, FString());
	if (!BarkLook) BarkLook = Z1Art::Color(this, Bark);
	for (int32 K = 0; K < 4; ++K)
	{
		FZ1Variants& Art = TreeArt[K];
		if (Art.Meshes.Num() > 0) continue;
		for (int32 V = 0; V < (K == 3 ? 2 : 3); ++V) Art.Meshes.Add(Z1Shapes::Tree(static_cast<TreeKind>(K), V));
		Art.First = BarkLook;
		if (K < 3) Art.Second = LeafLook(Crown[K]);
	}

	FZ1Variants& Bushes = CoverArt[static_cast<int32>(z1::scatter::Kind::Bush)];
	if (Bushes.Meshes.Num() == 0)
	{
		for (int32 V = 0; V < 3; ++V) Bushes.Meshes.Add(Z1Shapes::Bush(V));
		Bushes.First = LeafLook(FLinearColor(0.060f, 0.115f, 0.030f));
	}
	FZ1Variants& Ferns = CoverArt[static_cast<int32>(z1::scatter::Kind::Fern)];
	if (Ferns.Meshes.Num() == 0)
	{
		for (int32 V = 0; V < 3; ++V) Ferns.Meshes.Add(Z1Shapes::Fern(V));
		Ferns.First = LeafLook(FLinearColor(0.070f, 0.145f, 0.032f));
	}

	if (RockArt.Meshes.Num() == 0)
	{
		const FLinearColor Stone(0.16f, 0.15f, 0.14f);
		for (int32 V = 0; V < 3; ++V) RockArt.Meshes.Add(Z1Shapes::Rock(V));
		RockArt.First = MaterialFor(Surface::Stone, Stone, FString());
		if (!RockArt.First) RockArt.First = Z1Art::Color(this, Stone);
	}
}

UInstancedStaticMeshComponent* AZ1DressingModule::NewInstances(const FZ1Variants& Art, int32 Variant, bool bShadows)
{
	UInstancedStaticMeshComponent* Component = NewInstances(Art.Meshes[Variant].Get(), bShadows);
	if (Art.First) Component->SetMaterial(0, Art.First);
	if (Art.Second) Component->SetMaterial(1, Art.Second);
	return Component;
}

void AZ1DressingModule::BuildTrees()
{
	const z1::World& Rules = GameState()->Rules();
	// gather every transform per component, then add them in one go
	TArray<UInstancedStaticMeshComponent*> Components;
	TArray<TArray<FTransform>> Pending;
	TArray<int32> Kinds[4];
	for (int32 K = 0; K < 4; ++K)
	{
		for (int32 V = 0; V < TreeArt[K].Meshes.Num(); ++V)
		{
			Kinds[K].Add(Components.Add(NewInstances(TreeArt[K], V, true)));
			Pending.AddDefaulted();
		}
	}

	for (const z1::Tree& T : Rules.Trees)
	{
		const int32 Kind = FMath::Clamp<int32>(T.Kind, 0, 3);
		if (Kinds[Kind].Num() == 0) continue;
		// scaled to the slot's height, whatever size the mesh was made
		const int32 Variant = static_cast<int32>((static_cast<uint32>(T.Id) * 2654435761u >> 16) % static_cast<uint32>(Kinds[Kind].Num()));
		const UStaticMesh* Mesh = TreeArt[Kind].Meshes[Variant];
		const double Scale = TreeHeight[Kind] * Z1Coords::CM * T.S / FMath::Max(1.0, static_cast<double>(Mesh->GetBoundingBox().Max.Z));
		const int32 Into = Kinds[Kind][Variant];
		const FTransform At(FRotator(0.0, Z1Coords::YawToUE(T.Rot), 0.0), Z1Coords::ToUE(T.X, T.Y, T.Z), FVector(Scale));
		TreeParts.FindOrAdd(T.Id).Add({Components[Into], Pending[Into].Num(), At});
		Pending[Into].Add(At);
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
	for (int32 V = 0; V < RockArt.Meshes.Num(); ++V)
	{
		Components.Add(NewInstances(RockArt, V, true));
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
