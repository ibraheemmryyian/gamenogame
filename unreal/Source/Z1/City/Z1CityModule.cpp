#include "City/Z1CityModule.h"
#include "City/Z1CityMeshes.h"
#include "Z1.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Async/ParallelFor.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/UnrealType.h"

namespace city = z1::city;

namespace
{
	constexpr int32 REVISION = 2;  // as in Plugins/Z1Graphics/Content/Python/z1_city.py

	UMaterialInterface* OurLook(const TCHAR* Name) { return Z1CityMeshes::Generated(*FString::Printf(TEXT("%s_r%d"), Name, REVISION)); }

	TAutoConsoleVariable<int32> CVarZ1City(TEXT("z1.City"), 2,
		TEXT("Read when Play starts. 0: old plain buildings, 1: only the first finished block, 2: every building on the map."));

	/** the photo wall made by unreal/Tools/import_art.py for one kind of surface */
	const TCHAR* PhotoName(city::Skin Kind)
	{
		switch (Kind)
		{
		case city::Skin::Brick:    return TEXT("M_city_brick");
		case city::Skin::Concrete: return TEXT("M_city_concrete");
		case city::Skin::Stucco:   return TEXT("M_city_stucco");
		case city::Skin::Ribbed:   return TEXT("M_city_ribbed");
		default:             return nullptr;
		}
	}

	/** the map's street furniture, by the piece that stands for each model */
	std::vector<city::Prop> StreetProps(const FZ1WorldData& Data)
	{
		std::vector<city::Prop> Props;
		for (const FZ1Prop& P : Data.Props)
		{
			city::Prop Out{city::Part::Barrier, P.Pos.X, P.Pos.Y, P.Pos.Z, P.Rot};
			const FString Slot = TEXT("SM_") + P.Model;
			bool bPiece = false;
			for (uint8 K = 0; K <= static_cast<uint8>(city::Part::Searchlight); ++K)  // the street furniture comes first in Part
			{
				if (Slot != UTF8_TO_TCHAR(city::Info(static_cast<city::Part>(K)).Slot)) continue;
				Out.What = static_cast<city::Part>(K);
				bPiece = true;
			}
			if (bPiece) Props.push_back(Out);  // what stands at the outer places is World/'s to draw
		}
		return Props;
	}

	FTransform PlaceOf(const city::Placed& P)
	{
		return FTransform(FRotator(P.Pitch, P.Yaw, P.Roll), Z1Coords::ToUE(P.X, P.Y, P.Z), FVector(P.Sx, P.Sy, P.Sz));
	}
}

void AZ1CityModule::InitModule(UZ1GameSubsystem& Game)
{
	if (!Game.IsWorldLoaded()) return;
	const int32 HowMuch = CVarZ1City.GetValueOnGameThread();
	if (HowMuch <= 0) return;
	const double Start = FPlatformTime::Seconds();
	z1::World& Rules = Game.Rules();
	const city::Area Within = HowMuch == 1 ? city::FirstBlock() : city::WholeCity();
	for (int32 K = 0; K < 2; ++K)
	{
		Rules.DressedLo[K] = Within.Lo[K];
		Rules.DressedHi[K] = Within.Hi[K];
	}

	std::vector<city::Plan> Neighbours;
	HouseOf.Init(-1, static_cast<int32>(Rules.Buildings.size()));
	for (z1::Building& B : Rules.Buildings)
	{
		B.OwnShell = false;
		if (!city::Draws(B.Type)) continue;
		// every town and farm on the map, wherever it stands; only the first block when that is asked for
		const bool bDowntown = city::WholeCity().Holds(B.Cx, B.Cz);
		if (!bDowntown && HowMuch == 1) continue;
		Neighbours.push_back(city::Survey(Rules, B));
		if (HowMuch == 1 && !Within.Holds(B.Cx, B.Cz)) continue;
		B.OwnShell = true;
		HouseOf[B.Id] = static_cast<int32>(Plans.size());
		Plans.push_back(Neighbours.back());
	}
	LoadLooks();

	Houses.SetNum(static_cast<int32>(Plans.size()));
	std::vector<city::Placed> Everything;
	std::vector<city::Claim> Claims;
	std::vector<city::Prop> Props = StreetProps(Game.Data());
	std::vector<city::Car> Cars;
	for (int32 I = 0; I < Game.Data().Cars.Num(); ++I)
	{
		const FZ1Car& Parked = Game.Data().Cars[I];
		Cars.push_back({I, Parked.Pos.X, Parked.Pos.Y, Parked.Pos.Z, Parked.Rot});
	}
	city::TellStories(Rules, Within, Game.Data().Surface.GetData(), Plans, Cars, Props, Everything, Claims);
	BuildShells();
	const double Walls = FPlatformTime::Seconds();
	for (int32 I = 0; I < Houses.Num(); ++I)
	{
		BuildPanes(I);
		city::DressBuilding(Plans[I], Claims, Everything);
	}

	city::DressStreets(Rules, Within, Game.Data().Surface.GetData(), Neighbours, Props, Everything);
	if (HowMuch > 1)
	{
		city::DressFences(Rules, Everything);
		Rules.OwnFences = true;
	}
	BuildPieces(Everything);
	BuildDoors();
	BuildRooms();

	Game.OnWorldReset.AddUObject(this, &AZ1CityModule::HandleReset);
	Game.OnEdgeChanged.AddUObject(this, &AZ1CityModule::HandleEdge);
	Game.OnMessage.AddUObject(this, &AZ1CityModule::HandleMessage);
	bReady = true;
	UE_LOG(LogZ1, Log, TEXT("z1 city: %d buildings and %d pieces in %.1f s (%.1f s of it walls), materials %s"), Houses.Num(), static_cast<int32>(Everything.size()),
		FPlatformTime::Seconds() - Start, Walls - Start, CityLook ? TEXT("found") : TEXT("missing, using flat colours"));
}

void AZ1CityModule::LoadLooks()
{
	CityLook = OurLook(TEXT("M_Z1_City"));
	if (UMaterialInterface* Glass = OurLook(TEXT("M_Z1_CityGlass")))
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
	ClearLook = OurLook(TEXT("M_Z1_CityPane"));

	TArray<city::Mesh> One;
	One.Add(city::Pane());
	PaneMesh = Z1CityMeshes::Make(One, 0.0, 0.0);
	One[0] = city::Shards(0);
	TeethMesh = Z1CityMeshes::Make(One, 0.0, 0.0);
}

// ------------------------------------------------------------------------------------------------ one building

void AZ1CityModule::BuildShells()
{
	// shaping the walls is most of the wait, and runs on every core, a few buildings at a time to keep memory down
	constexpr int32 Batch = 16;
	for (int32 From = 0; From < Houses.Num(); From += Batch)
	{
		TArray<TArray<FMeshDescription>> Ready;
		Ready.SetNum(FMath::Min(Batch, Houses.Num() - From));
		ParallelFor(Ready.Num(), [this, &Ready, From](int32 K)
		{
			TArray<city::Mesh> Levels;
			for (int32 L = 0; L < 3; ++L) Levels.Add(city::Shell(Plans[From + K], L));
			Z1CityMeshes::Describe(Levels, Ready[K]);
		});
		for (int32 K = 0; K < Ready.Num(); ++K) BuildShell(From + K, Ready[K]);
	}
}

void AZ1CityModule::BuildShell(int32 House, const TArray<FMeshDescription>& Levels)
{
	const city::Plan& P = Plans[House];
	const double Size = FMath::Max(P.W, P.D) * 50.0;  // half the footprint, cm

	UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(this);
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetStaticMesh(Z1CityMeshes::Build(Levels, Size + 5500.0, Size + 20000.0));
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	const city::Style& L = P.Look;
	UMaterialInterface* Trim = CityLook ? CityLook.Get() : Z1Art::Color(this, FLinearColor(L.Trim.Tint.R, L.Trim.Tint.G, L.Trim.Tint.B));
	// the wall: a photo surface that still takes our colour and dirt, else a pack's own wall, else ours
	UMaterialInterface* Wall = CityLook && PhotoName(L.Wall.Kind) ? Z1CityMeshes::SlotMaterial(PhotoName(L.Wall.Kind)) : nullptr;
	if (!Wall && !CityLook) Wall = Z1CityMeshes::SlotMaterial(TEXT("M_wall_") + FString(UTF8_TO_TCHAR(P.Type.c_str())));
	if (!Wall) Wall = CityLook ? CityLook.Get() : Z1Art::Color(this, FLinearColor(L.Wall.Tint.R, L.Wall.Tint.G, L.Wall.Tint.B));
	Component->SetMaterial(city::SlotWall, Wall);
	Component->SetMaterial(city::SlotTrim, Trim);
	Component->SetupAttachment(RootComponent);
	Component->RegisterComponent();
	Component->SetWorldLocation(Z1Coords::ToUE(P.X0, P.BaseY, P.Z0));
	Houses[House].Shell = Component;
	BuildBulk(House);
}

void AZ1CityModule::BuildBulk(int32 House)
{
	// Lumen's light bounces off distance fields, which meshes made while playing do not have. Plain boxes in the same
	// place, never drawn, stand in for the walls there, or daylight would pour through them into the rooms.
	const FBoolProperty* WhileHidden = FindFProperty<FBoolProperty>(UPrimitiveComponent::StaticClass(), TEXT("bAffectIndirectLightingWhileHidden"));
	if (!WhileHidden) return;
	const city::Plan& P = Plans[House];
	const city::Rgb& Tint = P.Look.Wall.Tint;
	UInstancedStaticMeshComponent* Boxes = NewObject<UInstancedStaticMeshComponent>(this);
	Boxes->SetMobility(EComponentMobility::Movable);
	Boxes->SetStaticMesh(Z1Art::Cube());
	Boxes->SetMaterial(0, Z1Art::Color(this, FLinearColor(Tint.R, Tint.G, Tint.B)));
	Boxes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Boxes->SetCastShadow(false);
	WhileHidden->SetPropertyValue_InContainer(Boxes, true);
	Boxes->SetHiddenInGame(true);
	Boxes->SetupAttachment(RootComponent);
	Boxes->RegisterComponent();

	TArray<FTransform> List;
	for (int32 Side = 0; Side < 4; ++Side)
	{
		const city::Frame F = P.Side(Side);
		const int32 Length = P.Len(Side);
		auto Slab = [&](double S0, double S1, double Y0, double Y1)
		{
			const city::V3 Mid = F.At((S0 + S1) * 0.5, (Y0 + Y1) * 0.5, 0.03);
			const double Long = S1 - S0;
			const FVector Size = Side & 1 ? FVector(0.26, Y1 - Y0, Long) : FVector(Long, Y1 - Y0, 0.26);
			List.Add(Z1Art::Box(FVector(P.X0 + Mid.X, P.BaseY + Mid.Y, P.Z0 + Mid.Z), Size));
		};
		// high up one slab does: only the light in the lowest storeys is worth the detail
		constexpr int32 Detailed = 3;
		if (P.Floors > Detailed) Slab(0.0, Length, Detailed * z1::FLOOR_H, P.Top());
		for (int32 Floor = 0; Floor < FMath::Min(P.Floors, Detailed); ++Floor)
		{
			// runs of wall, of windows and of doors, as the shell has them
			const double Y = Floor * z1::FLOOR_H;
			auto ClassOf = [&](int32 S) { const uint8 K = P.Kind(Side, Floor, S); return city::IsWindow(K) ? 1 : city::IsDoor(K) ? 2 : 0; };
			for (int32 S = 0; S < Length;)
			{
				const int32 Class = ClassOf(S);
				int32 End = S + 1;
				while (End < Length && ClassOf(End) == Class) ++End;
				if (Class == 0) Slab(S, End, Y, Y + z1::FLOOR_H);
				else
				{
					if (Class == 1) Slab(S, End, Y, Y + z1::SILL_H);
					Slab(S, End, Y + (Class == 1 ? z1::WIN_TOP : z1::DOOR_H), Y + z1::FLOOR_H);
				}
				S = End;
			}
		}
	}
	List.Add(Z1Art::Box(FVector(P.X0 + P.W * 0.5, P.BaseY + P.Top() - 0.1, P.Z0 + P.D * 0.5), FVector(P.W, 0.24, P.D)));
	Boxes->AddInstances(List, false, true, false);
}

void AZ1CityModule::BuildPanes(int32 House)
{
	const z1::World& Rules = GameState()->Rules();
	const city::Plan& P = Plans[House];
	const z1::Building& B = Rules.Buildings[P.Id];
	FZ1CityHouse& View = Houses[House];
	TArray<FTransform> Whole, Broken, Clear, Teeth, Lying[2];
	std::vector<city::Placed> Spilt;
	for (int32 Side = 0; Side < 4; ++Side)
	{
		const city::Frame F = P.Side(Side);
		const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(F.Oz, F.Ox));
		for (int32 Floor = 0; Floor < P.Floors; ++Floor)
		{
			const bool bNear = View.ClearFloor >= 0 && FMath::Abs(Floor - View.ClearFloor) <= 1;
			for (int32 S = 0; S < P.Len(Side); ++S)
			{
				if (!city::IsWindow(P.Kind(Side, Floor, S))) continue;
				int32 X, Z;
				P.Cell(Side, S, X, Z);
				const uint8 Now = Rules.EdgeKind(Rules.BNode(B, Floor, X, Z), Side);
				const city::V3 Spot = F.At(S + 0.5, Floor * z1::FLOOR_H, P.Look.Glass);
				const FTransform Place(FRotator(0.0, Yaw, 0.0), Z1Coords::ToUE(P.X0 + Spot.X, P.BaseY + Spot.Y, P.Z0 + Spot.Z));
				const bool bGlass = Now == z1::Edge::WINDOW;
				if (bNear) { if (bGlass) Clear.Add(Place); }
				else (bGlass ? Whole : Broken).Add(Place);
				if (Now != z1::Edge::WINDOW_BROKEN) continue;
				// every other one the other way round, so that neighbours differ
				Teeth.Add((S * 7 + Floor * 3 + Side) % 5 < 2 ? Place : FTransform(FRotator(0.0, Yaw, 0.0), Z1Coords::ToUE(P.X0 + Spot.X, P.BaseY + Spot.Y, P.Z0 + Spot.Z), FVector(1.0, -1.0, 1.0)));
				city::Spilled(P, Rules, Side, Floor, S, Spilt);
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
	if (!Spilt.empty() || View.Spill.Num() > 0)
	{
		FZ1CityPiece& Kit = PieceFor(city::Part::GlassSpill);
		for (const city::Placed& Q : Spilt) Lying[Q.Variant & 1].Add(PlaceOf(Q));
		View.Spill.SetNum(2);
		for (int32 V = 0; V < 2; ++V) Fill(View.Spill[V], Lying[V], Kit.Meshes[V % Kit.Meshes.Num()], Kit.bOurs ? CityLook.Get() : Kit.Meshes[V % Kit.Meshes.Num()]->GetMaterial(0), city::Info(city::Part::GlassSpill).Seen);
	}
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
		const city::Plan& P = Plans[I];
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
	MoveBroken(DeltaSeconds);
	UpdateRooms();
}

void AZ1CityModule::HandleReset()
{
	for (int32 I = 0; I < Houses.Num(); ++I) Dirty.Add(I);
	// a new world, or the same one again: everything stands as the server has it, at once
	const z1::World& Rules = GameState()->Rules();
	for (int32 I = 0; I < static_cast<int32>(Leaves.size()); ++I)
	{
		city::Notice(Leaves[I], Rules);
		city::Settle(Leaves[I]);
		ShowLeaf(I);
	}
	Swinging.Reset();
	Flying.clear();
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
	}
	const int32 Door = LeafAt(Node, Dir);
	if (Door >= 0 && city::Notice(Leaves[Door], Rules)) Swinging.Add(Door);
}

// ------------------------------------------------------------------------------------------------ rooms

void AZ1CityModule::BuildRooms()
{
	z1::World& Rules = GameState()->Rules();
	const double Start = FPlatformTime::Seconds();
	Layouts.resize(Rules.Buildings.size());
	ParallelFor(static_cast<int32>(Layouts.size()), [this, &Rules](int32 I) { Layouts[I] = city::LayoutRooms(Rules.Buildings[I]); });
	int32 Furnished = 0;
	for (z1::Building& B : Rules.Buildings)
	{
		B.OwnStairs = !Layouts[B.Id].Rooms.empty();
		Furnished += static_cast<int32>(Layouts[B.Id].Furniture.size());
	}
	UE_LOG(LogZ1, Log, TEXT("z1 city: %d pieces of furniture placed in %.2f s"), Furnished, FPlatformTime::Seconds() - Start);
}

void AZ1CityModule::UpdateRooms()
{
	UZ1GameSubsystem* Game = GameState();
	const z1::World& Rules = Game->Rules();
	const FVector Viewer = Game->ViewerGamePos();
	const double Now = FPlatformTime::Seconds();

	// what can be looked into from here: the viewer's storey, then those above and below it
	int32 NextBuilding = -1, NextFloor = 0;
	double Best = 1.0e9;
	bool bChanged = false;
	for (const z1::Building& B : Rules.Buildings)
	{
		if (Layouts[B.Id].Rooms.empty()) continue;
		const double X0 = B.Cx - z1::MAP_HALF, Z0 = B.Cz - z1::MAP_HALF;
		const double Dx = FMath::Max3(X0 - Viewer.X, 0.0, Viewer.X - X0 - B.W), Dz = FMath::Max3(Z0 - Viewer.Z, 0.0, Viewer.Z - Z0 - B.D);
		const double Away = FMath::Sqrt(Dx * Dx + Dz * Dz);
		if (Away > 30.0) continue;
		const int32 Here = FMath::Clamp(FMath::FloorToInt32((Viewer.Y - B.BaseY + 0.3) / z1::FLOOR_H), 0, B.Floors - 1);
		for (int32 Floor = FMath::Max(0, Here - 1); Floor <= FMath::Min(B.Floors - 1, Here + 1); ++Floor)
		{
			const bool bClose = Floor == Here && Away < 9.0;
			FZ1CityStorey* Have = Storeys.FindByPredicate([&](const FZ1CityStorey& S) { return S.Building == B.Id && S.Floor == Floor; });
			if (Have)
			{
				if (Have->Seen < Now - 0.5 && !Have->Finish->IsVisible()) { Have->Finish->SetVisibility(true); bChanged = true; }
				if (Have->bClose != bClose && (bClose || Away > 11.0 || Floor != Here)) { Have->bClose = bClose; bChanged = true; }
				Have->Seen = Now;
				continue;
			}
			const double Rank = Away + 6.0 * FMath::Abs(Floor - Here);
			if (Away < 26.0 && Rank < Best) { Best = Rank; NextBuilding = B.Id; NextFloor = Floor; }
		}
	}
	for (int32 I = Storeys.Num() - 1; I >= 0; --I)
	{
		FZ1CityStorey& S = Storeys[I];
		if (S.Seen > Now - 1.0) continue;
		// put away, and kept for a while in case the viewer turns back
		if (S.Finish->IsVisible()) { S.Finish->SetVisibility(false); bChanged = true; }
		if (S.Seen < Now - 60.0 || Storeys.Num() > 48)
		{
			S.Finish->DestroyComponent();
			Storeys.RemoveAt(I);
		}
	}
	if (NextBuilding >= 0) { MakeStorey(NextBuilding, NextFloor); bChanged = true; }  // one a frame
	if (bChanged) bFurnitureDirty = true;
	else if (bFurnitureDirty) PlaceFurniture();  // once the last storey is up
}

void AZ1CityModule::MakeStorey(int32 Building, int32 Floor)
{
	const z1::World& Rules = GameState()->Rules();
	const z1::Building& B = Rules.Buildings[Building];
	TArray<city::Mesh> One;
	One.Add(city::Inside(Rules, B, Layouts[Building], Floor));
	UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(this);
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetStaticMesh(Z1CityMeshes::Make(One, 0.0, 0.0));
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCastShadow(false);  // the walls behind it do
	UMaterialInterface* Look = CityLook ? CityLook.Get() : Z1Art::Color(this, FLinearColor(0.24f, 0.225f, 0.19f));
	for (int32 Slot = 0; Slot < 2; ++Slot) Component->SetMaterial(Slot, Look);
	Component->SetupAttachment(RootComponent);
	Component->RegisterComponent();
	Component->SetWorldLocation(Z1Coords::ToUE(B.Cx - z1::MAP_HALF, B.BaseY, B.Cz - z1::MAP_HALF));
	FZ1CityStorey& S = Storeys.AddDefaulted_GetRef();
	S.Finish = Component;
	S.Building = Building;
	S.Floor = Floor;
	S.Seen = FPlatformTime::Seconds();
	city::FurnishStorey(Rules, B, Layouts[Building], Floor, S.Things);
}

void AZ1CityModule::PlaceFurniture()
{
	bFurnitureDirty = false;
	TMap<UInstancedStaticMeshComponent*, TArray<FTransform>> Pending;
	for (const FZ1CityStorey& S : Storeys)
	{
		if (!S.Finish->IsVisible()) continue;
		for (const city::Placed& P : S.Things)
		{
			const city::PartInfo& About = city::Info(P.What);
			const int32 Lod = S.bClose ? 0 : 1;
			FZ1CityPiece& Kit = Indoors.FindOrAdd(static_cast<int32>(P.What) + 1000 * Lod);
			if (Kit.Meshes.Num() == 0)
			{
				TArray<UStaticMesh*> Pack;
				Z1CityMeshes::Slot(About.Category, About.Slot, Pack);
				Kit.bOurs = Pack.Num() == 0;
				for (int32 V = 0; Kit.bOurs && V < About.Variants; ++V)
				{
					TArray<city::Mesh> One;
					One.Add(city::Piece(P.What, V, Lod));
					Pack.Add(Z1CityMeshes::Make(One, 0.0, 0.0));
				}
				for (UStaticMesh* Mesh : Pack) Kit.Meshes.Add(Mesh);
				Kit.Copies.SetNum(Kit.Meshes.Num());
			}
			const int32 Variant = P.Variant % Kit.Meshes.Num();
			if (!Kit.Copies[Variant])
			{
				UMaterialInterface* Look = !Kit.bOurs ? nullptr : CityLook ? CityLook.Get() : Z1Art::Color(this, FLinearColor(0.12f, 0.10f, 0.08f));
				Kit.Copies[Variant] = NewCopies(Kit.Meshes[Variant], Look, About.Shadow && Lod == 0, 0.0, false);
			}
			Pending.FindOrAdd(Kit.Copies[Variant]).Add(PlaceOf(P));
		}
	}
	for (TPair<int32, FZ1CityPiece>& Pair : Indoors)
	{
		for (UInstancedStaticMeshComponent* Component : Pair.Value.Copies)
		{
			if (!Component) continue;
			Component->ClearInstances();
			if (const TArray<FTransform>* List = Pending.Find(Component)) Component->AddInstances(*List, false, true, false);
		}
	}
}

// ------------------------------------------------------------------------------------------------ shared pieces

UInstancedStaticMeshComponent* AZ1CityModule::NewCopies(UStaticMesh* Mesh, UMaterialInterface* Look, bool bShadow, double SeenMetres, bool bSettled)
{
	// hierarchical, so far copies use coarser shapes than near ones. That kind rebuilds its tree in the background and
	// blinks when copies change, so what comes and goes with the viewer uses the plain kind
	UInstancedStaticMeshComponent* Component = bSettled ? NewObject<UHierarchicalInstancedStaticMeshComponent>(this) : NewObject<UInstancedStaticMeshComponent>(this);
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

FZ1CityPiece& AZ1CityModule::PieceFor(city::Part What)
{
	FZ1CityPiece& Kit = Pieces.FindOrAdd(static_cast<uint8>(What));
	if (Kit.Meshes.Num() > 0) return Kit;
	const city::PartInfo& About = city::Info(What);
	TArray<UStaticMesh*> Pack;
	Z1CityMeshes::Slot(About.Category, About.Slot, Pack);
	Kit.bOurs = Pack.Num() == 0;
	if (Kit.bOurs)
	{
		for (int32 V = 0; V < About.Variants; ++V)
		{
			TArray<city::Mesh> Levels;
			for (int32 L = 0; L < 3; ++L) Levels.Add(city::Piece(What, V, L));
			// small things coarsen sooner
			const double Near = FMath::Clamp(About.Seen * 12.0, 1400.0, 5500.0);
			Pack.Add(Z1CityMeshes::Make(Levels, Near, Near * 3.0));
		}
	}
	for (UStaticMesh* Mesh : Pack) Kit.Meshes.Add(Mesh);
	Kit.Copies.SetNum(Kit.Meshes.Num());
	return Kit;
}

UInstancedStaticMeshComponent* AZ1CityModule::Copies(FZ1CityPiece& Kit, city::Part What, int32 Variant)
{
	if (!Kit.Copies[Variant])
	{
		const city::PartInfo& About = city::Info(What);
		UMaterialInterface* Look = !Kit.bOurs ? nullptr : CityLook ? CityLook.Get() : Z1Art::Color(this, FLinearColor(0.12f, 0.115f, 0.105f));
		// doors move, so theirs is the kind whose copies can be moved one by one
		const bool bMoves = What == city::Part::DoorShop || What == city::Part::DoorPanel || What == city::Part::DoorSteel;
		Kit.Copies[Variant] = NewCopies(Kit.Meshes[Variant], Look, About.Shadow, About.Seen, !bMoves);
	}
	return Kit.Copies[Variant];
}

void AZ1CityModule::BuildPieces(const std::vector<city::Placed>& Everything)
{
	TMap<UInstancedStaticMeshComponent*, TArray<FTransform>> Pending;
	for (const city::Placed& P : Everything)
	{
		FZ1CityPiece& Kit = PieceFor(P.What);
		Pending.FindOrAdd(Copies(Kit, P.What, P.Variant % Kit.Meshes.Num())).Add(PlaceOf(P));
	}
	for (const TPair<UInstancedStaticMeshComponent*, TArray<FTransform>>& Pair : Pending) Pair.Key->AddInstances(Pair.Value, false, true, false);
}

void AZ1CityModule::BuildDoors()
{
	const z1::World& Rules = GameState()->Rules();
	Leaves = city::HangDoors(Rules, Plans);
	TMap<UInstancedStaticMeshComponent*, TArray<FTransform>> Pending;
	for (int32 I = 0; I < static_cast<int32>(Leaves.size()); ++I)
	{
		const city::Leaf& L = Leaves[I];
		FZ1CityPiece& Kit = PieceFor(L.What);
		UInstancedStaticMeshComponent* Component = Copies(Kit, L.What, L.Variant % Kit.Meshes.Num());
		TArray<FTransform>& List = Pending.FindOrAdd(Component);
		LeafCopy.Emplace(Component, List.Num());
		LeafOf.Add(static_cast<int64>(L.Node) * 4 + L.Dir, I);
		List.Add(PlaceOf(city::Pose(L)));
	}
	for (const TPair<UInstancedStaticMeshComponent*, TArray<FTransform>>& Pair : Pending) Pair.Key->AddInstances(Pair.Value, false, true, false);

	auto BitsOf = [this](bool bWood)
	{
		TArray<city::Mesh> One;
		One.Add(city::ShardMesh(bWood));
		UMaterialInterface* Look = CityLook ? CityLook.Get() : Z1Art::Color(this, bWood ? FLinearColor(0.17f, 0.115f, 0.065f) : FLinearColor(0.19f, 0.235f, 0.225f));
		return NewCopies(Z1CityMeshes::Make(One, 0.0, 0.0), Look, false, 0.0, false);
	};
	GlassBits = BitsOf(false);
	WoodBits = BitsOf(true);
}

// ------------------------------------------------------------------------------------------------ what breaks

int32 AZ1CityModule::LeafAt(int32 Node, int32 Dir) const
{
	// an edge can be named from either side of it
	if (const int32* Found = LeafOf.Find(static_cast<int64>(Node) * 4 + Dir)) return *Found;
	const int32 Across = GameState()->Rules().Neighbor(Node, Dir);
	const int32* Found = Across >= 0 ? LeafOf.Find(static_cast<int64>(Across) * 4 + (Dir + 2) % 4) : nullptr;
	return Found ? *Found : -1;
}

void AZ1CityModule::ShowLeaf(int32 Index)
{
	const TPair<UInstancedStaticMeshComponent*, int32>& Copy = LeafCopy[Index];
	Copy.Key->UpdateInstanceTransform(Copy.Value, PlaceOf(city::Pose(Leaves[Index])), true, true, true);
}

void AZ1CityModule::HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message)
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game || !bReady || !Message.IsValid()) return;
	const z1::World& Rules = Game->Rules();
	const FVector Viewer = Game->ViewerGamePos();
	if (Type == TEXT("sound"))
	{
		// something is throwing itself at a door: the leaf jumps in its frame
		FString What;
		double X = 0, Y = 0, Z = 0;
		if (!Message->TryGetStringField(TEXT("k"), What) || What != TEXT("door_bash")) return;
		if (!Message->TryGetNumberField(TEXT("x"), X) || !Message->TryGetNumberField(TEXT("y"), Y) || !Message->TryGetNumberField(TEXT("z"), Z)) return;
		for (int32 I = 0; I < static_cast<int32>(Leaves.size()); ++I)
		{
			city::Leaf& L = Leaves[I];
			if (L.bOpen || FMath::Abs(L.X - X) > 1.1 || FMath::Abs(L.Z - Z) > 1.1 || FMath::Abs(L.Y - Y) > 2.4) continue;
			L.Shake = 1.0;
			Swinging.Add(I);
		}
		return;
	}
	if (Type != TEXT("edge")) return;
	FString Why;
	double Number = 0, Side = 0;
	if (!Message->TryGetStringField(TEXT("why"), Why) || !Message->TryGetNumberField(TEXT("node"), Number) || !Message->TryGetNumberField(TEXT("dir"), Side)) return;
	const int32 Node = static_cast<int32>(Number), Dir = static_cast<int32>(Side);
	if (Node < 0 || Node >= Rules.NodeCount || Dir < 0 || Dir > 3) return;
	if (Why == TEXT("door"))
	{
		const int32 Door = LeafAt(Node, Dir);
		if (Door < 0 || Leaves[Door].bBroken) return;
		Leaves[Door].bOpen = Leaves[Door].bBroken = true;
		Swinging.Add(Door);
		if (Flying.size() < 300 && FVector::Dist(Viewer, FVector(Leaves[Door].X, Leaves[Door].Y, Leaves[Door].Z)) < 60.0) city::Splinter(Flying, Leaves[Door], static_cast<uint32>(FMath::Rand()));
	}
	else if (Why == TEXT("glass"))
	{
		// from the indoor side, whichever side the server named
		const int32 Across = Rules.Neighbor(Node, Dir);
		const bool bHere = Rules.BOf[Node] >= 0;
		const int32 In = bHere ? Node : Across, Way = bHere ? Dir : (Dir + 2) % 4;
		if (In < 0 || Rules.BOf[In] < 0 || HouseOf[Rules.BOf[In]] < 0) return;
		const double Floor = Rules.NodeY(In, Rules.WorldX(In), Rules.WorldZ(In));
		const double Ox = z1::DIR_X[Way], Oz = z1::DIR_Z[Way], X = Rules.WorldX(In) + Ox * 0.5, Z = Rules.WorldZ(In) + Oz * 0.5;
		if (Flying.size() > 300 || FVector::Dist(Viewer, FVector(X, Floor, Z)) > 60.0) return;
		// away from the nearest pair of eyes, which is right for one's own shots and close enough for theirs
		const double Away = (X - Viewer.X) * Ox + (Z - Viewer.Z) * Oz > 0.0 ? 1.0 : -1.0;
		city::Burst(Flying, {X, Floor, Z}, Ox, Oz, Floor, Rules.HeightAt(X + Ox, Z + Oz), Away, static_cast<uint32>(FMath::Rand()));
	}
}

void AZ1CityModule::MoveBroken(double Dt)
{
	for (auto It = Swinging.CreateIterator(); It; ++It)
	{
		const bool bBusy = city::Swing(Leaves[*It], Dt);
		ShowLeaf(*It);
		if (!bBusy) It.RemoveCurrent();
	}
	if (!GlassBits || !WoodBits || (Flying.empty() && GlassBits->GetInstanceCount() == 0 && WoodBits->GetInstanceCount() == 0)) return;
	TArray<FTransform> Glass, Wood;
	size_t Kept = 0;
	for (city::Shard& S : Flying)
	{
		if (!city::Fly(S, Dt)) continue;
		const double Size = S.Size * FMath::Clamp(S.Left * 2.0, 0.0, 1.0);  // shrinks away, onto what is drawn there for good
		(S.bWood ? Wood : Glass).Emplace(FRotator(S.Pitch, S.Yaw, S.Roll), Z1Coords::ToUE(S.P.X, S.P.Y, S.P.Z), FVector(Size));
		Flying[Kept++] = S;
	}
	Flying.resize(Kept);
	for (const TPair<UInstancedStaticMeshComponent*, TArray<FTransform>*>& Pair : {TPair<UInstancedStaticMeshComponent*, TArray<FTransform>*>(GlassBits, &Glass), TPair<UInstancedStaticMeshComponent*, TArray<FTransform>*>(WoodBits, &Wood)})
	{
		Pair.Key->ClearInstances();
		if (Pair.Value->Num() > 0) Pair.Key->AddInstances(*Pair.Value, false, true, false);
	}
}
