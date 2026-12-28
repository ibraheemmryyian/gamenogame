#include "City/Z1CityModule.h"
#include "City/Z1CityMeshes.h"
#include "Z1.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

using namespace z1::city;

namespace
{
	constexpr int32 REVISION = 1;  // as in Plugins/Z1Graphics/Content/Python/z1_city.py

	UMaterialInterface* Look(const TCHAR* Name) { return Z1CityMeshes::Generated(*FString::Printf(TEXT("%s_r%d"), Name, REVISION)); }

	TAutoConsoleVariable<int32> CVarZ1City(TEXT("z1.City"), 1,
		TEXT("Read when Play starts. 0: old plain buildings, 1: the first finished block, 2: all of downtown."));

	/** the photo wall made by unreal/Tools/import_art.py for one kind of surface */
	const TCHAR* PhotoName(Skin Kind)
	{
		switch (Kind)
		{
		case Skin::Brick:    return TEXT("M_city_brick");
		case Skin::Concrete: return TEXT("M_city_concrete");
		case Skin::Stucco:   return TEXT("M_city_stucco");
		case Skin::Ribbed:   return TEXT("M_city_ribbed");
		default:             return nullptr;
		}
	}

	FTransform At(const Placed& P)
	{
		return FTransform(FRotator(0.0, P.Yaw, 0.0), Z1Coords::ToUE(P.X, P.Y, P.Z), FVector(P.Sx, P.Sy, P.Sz));
	}
}

void AZ1CityModule::InitModule(UZ1GameSubsystem& Game)
{
	if (!Game.IsWorldLoaded()) return;
	const int32 HowMuch = CVarZ1City.GetValueOnGameThread();
	if (HowMuch <= 0) return;
	const double Start = FPlatformTime::Seconds();
	z1::World& Rules = Game.Rules();
	const Area Within = HowMuch == 1 ? FirstBlock() : WholeCity();
	for (int32 K = 0; K < 2; ++K)
	{
		Rules.DressedLo[K] = Within.Lo[K];
		Rules.DressedHi[K] = Within.Hi[K];
	}

	std::vector<Plan> Neighbours;
	HouseOf.Init(-1, static_cast<int32>(Rules.Buildings.size()));
	for (z1::Building& B : Rules.Buildings)
	{
		B.OwnShell = false;
		if (!Draws(B.Type) || !WholeCity().Holds(B.Cx, B.Cz)) continue;
		Neighbours.push_back(Survey(Rules, B));
		if (!Within.Holds(B.Cx, B.Cz)) continue;
		B.OwnShell = true;
		HouseOf[B.Id] = static_cast<int32>(Plans.size());
		Plans.push_back(Neighbours.back());
	}
	LoadLooks();

	Houses.SetNum(static_cast<int32>(Plans.size()));
	std::vector<Placed> All;
	for (int32 I = 0; I < Houses.Num(); ++I)
	{
		BuildShell(I);
		BuildPanes(I);
		DressBuilding(Plans[I], All);
	}

	std::vector<Prop> Props;
	for (const FZ1Prop& P : Game.Data().Props)
	{
		Prop Out{Part::Barrier, P.Pos.X, P.Pos.Y, P.Pos.Z, P.Rot};
		const FString Slot = TEXT("SM_") + P.Model;
		for (uint8 K = 0; K < static_cast<uint8>(Part::Count); ++K)
		{
			if (Slot == UTF8_TO_TCHAR(Info(static_cast<Part>(K)).Slot)) Out.What = static_cast<Part>(K);
		}
		Props.push_back(Out);
	}
	DressStreets(Rules, Within, Game.Data().Surface.GetData(), Neighbours, Props, All);
	BuildPieces(All);
	BuildDoors();

	Game.OnWorldReset.AddUObject(this, &AZ1CityModule::HandleReset);
	Game.OnEdgeChanged.AddUObject(this, &AZ1CityModule::HandleEdge);
	bReady = true;
	UE_LOG(LogZ1, Log, TEXT("z1 city: %d buildings and %d pieces in %.1f s, materials %s"), Houses.Num(), static_cast<int32>(All.size()),
		FPlatformTime::Seconds() - Start, CityLook ? TEXT("found") : TEXT("missing, using flat colours"));
}

void AZ1CityModule::LoadLooks()
{
	CityLook = Look(TEXT("M_Z1_City"));
	if (UMaterialInterface* Glass = Look(TEXT("M_Z1_CityGlass")))
	{
		WholeLook = Glass;
		UMaterialInstanceDynamic* Gone = UMaterialInstanceDynamic::Create(Glass, this);
		Gone->SetScalarParameterValue(TEXT("Broken"), 1.0f);
		BrokenLook = Gone;
	}
	else
	{
		WholeLook = Z1Art::Color(this, FLinearColor(0.03f, 0.04f, 0.045f));
		BrokenLook = Z1Art::Color(this, FLinearColor(0.004f, 0.004f, 0.004f));
	}
	// without it the panes near the viewer are simply left out, which shows the room just as well
	ClearLook = Look(TEXT("M_Z1_CityPane"));

	TArray<Mesh> One;
	One.Add(Pane());
	PaneMesh = Z1CityMeshes::Make(One, 0.0, 0.0);
	One[0] = Shards(0);
	TeethMesh = Z1CityMeshes::Make(One, 0.0, 0.0);
}

// ------------------------------------------------------------------------------------------------ one building

void AZ1CityModule::BuildShell(int32 House)
{
	const Plan& P = Plans[House];
	TArray<Mesh> Levels;
	for (int32 L = 0; L < 3; ++L) Levels.Add(Shell(P, L));
	const double Size = FMath::Max(P.W, P.D) * 50.0;  // half the footprint, cm

	UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(this);
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetStaticMesh(Z1CityMeshes::Make(Levels, Size + 5500.0, Size + 20000.0));
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	const Style& L = P.Look;
	UMaterialInterface* Trim = CityLook ? CityLook.Get() : Z1Art::Color(this, FLinearColor(L.Trim.Tint.R, L.Trim.Tint.G, L.Trim.Tint.B));
	// the wall: a photo surface that still takes our colour and dirt, else a pack's own wall, else ours
	UMaterialInterface* Wall = CityLook && PhotoName(L.Wall.Kind) ? Z1CityMeshes::SlotMaterial(PhotoName(L.Wall.Kind)) : nullptr;
	if (!Wall && !CityLook) Wall = Z1CityMeshes::SlotMaterial(TEXT("M_wall_") + FString(UTF8_TO_TCHAR(P.Type.c_str())));
	if (!Wall) Wall = CityLook ? CityLook.Get() : Z1Art::Color(this, FLinearColor(L.Wall.Tint.R, L.Wall.Tint.G, L.Wall.Tint.B));
	Component->SetMaterial(SlotWall, Wall);
	Component->SetMaterial(SlotTrim, Trim);
	Component->SetupAttachment(RootComponent);
	Component->RegisterComponent();
	Component->SetWorldLocation(Z1Coords::ToUE(P.X0, P.BaseY, P.Z0));
	Houses[House].Shell = Component;
}

void AZ1CityModule::BuildPanes(int32 House)
{
	const z1::World& Rules = GameState()->Rules();
	const Plan& P = Plans[House];
	const z1::Building& B = Rules.Buildings[P.Id];
	FZ1CityHouse& View = Houses[House];
	TArray<FTransform> Whole, Broken, Clear, Teeth;
	for (int32 Side = 0; Side < 4; ++Side)
	{
		const Frame F = P.Side(Side);
		const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(F.Oz, F.Ox));
		for (int32 Floor = 0; Floor < P.Floors; ++Floor)
		{
			const bool bNear = View.ClearFloor >= 0 && FMath::Abs(Floor - View.ClearFloor) <= 1;
			for (int32 S = 0; S < P.Len(Side); ++S)
			{
				if (!IsWindow(P.Kind(Side, Floor, S))) continue;
				int32 X, Z;
				P.Cell(Side, S, X, Z);
				const uint8 Now = Rules.EdgeKind(Rules.BNode(B, Floor, X, Z), Side);
				const V3 Spot = F.At(S + 0.5, Floor * z1::FLOOR_H, P.Look.Glass);
				const FTransform Place(FRotator(0.0, Yaw, 0.0), Z1Coords::ToUE(P.X0 + Spot.X, P.BaseY + Spot.Y, P.Z0 + Spot.Z));
				const bool bGlass = Now == z1::Edge::WINDOW;
				if (bNear) { if (bGlass) Clear.Add(Place); }
				else (bGlass ? Whole : Broken).Add(Place);
				if (Now == z1::Edge::WINDOW_BROKEN) Teeth.Add(Place);
			}
		}
	}
	auto Fill = [this](TObjectPtr<UInstancedStaticMeshComponent>& Component, const TArray<FTransform>& List, UStaticMesh* Mesh, UMaterialInterface* Look, double Seen)
	{
		if (!Component)
		{
			if (List.Num() == 0 || !Look) return;
			Component = NewCopies(Mesh, Look, false, Seen);
		}
		Component->ClearInstances();
		if (List.Num() > 0) Component->AddInstances(List, false, true, false);
	};
	Fill(View.Whole, Whole, PaneMesh, WholeLook, 0.0);
	Fill(View.Broken, Broken, PaneMesh, BrokenLook, 0.0);
	Fill(View.Clear, Clear, PaneMesh, ClearLook, 0.0);
	Fill(View.Teeth, Teeth, TeethMesh, CityLook, 120.0);
}

void AZ1CityModule::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UZ1GameSubsystem* Game = GameState();
	if (!bReady || !Game) return;

	// where the viewer can look into (or out of) real rooms, the painted ones give way to clear glass
	const FVector Viewer = Game->ViewerGamePos();
	for (int32 I = 0; I < Houses.Num(); ++I)
	{
		const Plan& P = Plans[I];
		const double Dx = FMath::Max3(P.X0 - Viewer.X, 0.0, Viewer.X - P.X0 - P.W), Dz = FMath::Max3(P.Z0 - Viewer.Z, 0.0, Viewer.Z - P.Z0 - P.D);
		const double Reach = Houses[I].ClearFloor >= 0 ? 30.0 : 24.0;
		const int32 Want = Dx * Dx + Dz * Dz < Reach * Reach
			? FMath::Clamp(FMath::FloorToInt32((Viewer.Y - P.BaseY + 0.3) / z1::FLOOR_H), 0, P.Floors - 1) : -1;
		if (Want != Houses[I].ClearFloor)
		{
			Houses[I].ClearFloor = Want;
			Dirty.Add(I);
			break;  // one a frame
		}
	}
	for (const int32 House : Dirty) BuildPanes(House);
	Dirty.Reset();
	if (bDoorsDirty) BuildDoors();
}

void AZ1CityModule::HandleReset()
{
	for (int32 I = 0; I < Houses.Num(); ++I) Dirty.Add(I);
	bDoorsDirty = true;
}

void AZ1CityModule::HandleEdge(int32 Node, int32 Dir)
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game) return;
	const z1::World& Rules = Game->Rules();
	if (Node < 0 || Node >= Rules.NodeCount) return;
	for (const int32 Cell : {Node, Rules.Neighbor(Node, Dir)})
	{
		const int32 Building = Cell >= 0 ? Rules.BOf[Cell] : -1;
		if (Building < 0 || HouseOf[Building] < 0) continue;
		Dirty.Add(HouseOf[Building]);
		bDoorsDirty = true;
	}
}

// ------------------------------------------------------------------------------------------------ shared pieces

UInstancedStaticMeshComponent* AZ1CityModule::NewCopies(UStaticMesh* Mesh, UMaterialInterface* Look, bool bShadow, double SeenMetres)
{
	// hierarchical, so far copies use coarser shapes than near ones
	UHierarchicalInstancedStaticMeshComponent* Component = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetStaticMesh(Mesh);
	if (Look) for (int32 Slot = 0; Slot < Component->GetNumMaterials(); ++Slot) Component->SetMaterial(Slot, Look);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCastShadow(bShadow);
	if (SeenMetres > 0.0) Component->SetCullDistances(static_cast<int32>(SeenMetres * 80.0), static_cast<int32>(SeenMetres * 100.0));
	Component->SetupAttachment(RootComponent);
	Component->RegisterComponent();
	return Component;
}

FZ1CityPiece& AZ1CityModule::PieceFor(Part What)
{
	FZ1CityPiece& Piece = Pieces.FindOrAdd(static_cast<uint8>(What));
	if (Piece.Meshes.Num() > 0) return Piece;
	const PartInfo& About = Info(What);
	TArray<UStaticMesh*> Pack;
	Z1CityMeshes::Slot(About.Category, About.Slot, Pack);
	Piece.bOurs = Pack.Num() == 0;
	if (Piece.bOurs)
	{
		for (int32 V = 0; V < About.Variants; ++V)
		{
			TArray<Mesh> Levels;
			for (int32 L = 0; L < 3; ++L) Levels.Add(z1::city::Piece(What, V, L));
			// small things coarsen sooner
			const double Near = FMath::Clamp(About.Seen * 12.0, 1400.0, 5500.0);
			Pack.Add(Z1CityMeshes::Make(Levels, Near, Near * 3.0));
		}
	}
	for (UStaticMesh* Mesh : Pack) Piece.Meshes.Add(Mesh);
	Piece.Copies.SetNum(Piece.Meshes.Num());
	return Piece;
}

UInstancedStaticMeshComponent* AZ1CityModule::Copies(FZ1CityPiece& Piece, Part What, int32 Variant)
{
	if (!Piece.Copies[Variant])
	{
		const PartInfo& About = Info(What);
		UMaterialInterface* Look = !Piece.bOurs ? nullptr : CityLook ? CityLook.Get() : Z1Art::Color(this, FLinearColor(0.12f, 0.115f, 0.105f));
		Piece.Copies[Variant] = NewCopies(Piece.Meshes[Variant], Look, About.Shadow, About.Seen);
	}
	return Piece.Copies[Variant];
}

void AZ1CityModule::BuildPieces(const std::vector<Placed>& All)
{
	TMap<UInstancedStaticMeshComponent*, TArray<FTransform>> Pending;
	for (const Placed& P : All)
	{
		FZ1CityPiece& Piece = PieceFor(P.What);
		Pending.FindOrAdd(Copies(Piece, P.What, P.Variant % Piece.Meshes.Num())).Add(At(P));
	}
	for (const TPair<UInstancedStaticMeshComponent*, TArray<FTransform>>& Pair : Pending) Pair.Key->AddInstances(Pair.Value, false, true, false);
}

void AZ1CityModule::BuildDoors()
{
	bDoorsDirty = false;
	for (const Part What : {Part::DoorShop, Part::DoorPanel, Part::DoorSteel})
	{
		if (FZ1CityPiece* Piece = Pieces.Find(static_cast<uint8>(What)))
		{
			for (UInstancedStaticMeshComponent* Component : Piece->Copies) if (Component) Component->ClearInstances();
		}
	}
	std::vector<Placed> Leaves;
	for (const Plan& P : Plans) DoorLeaves(P, GameState()->Rules(), Leaves);
	BuildPieces(Leaves);
}
