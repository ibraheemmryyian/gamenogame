#include "Building/Z1BuildingActor.h"
#include "Art/Z1ModelArt.h"
#include "Building/Z1TimberActor.h"
#include "Vehicles/Z1VehiclesActor.h"
#include "Loot/Z1LootActor.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Core/Z1PlayerPawnBase.h"
#include "Z1Constants.h"
#include "Components/InputComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

using namespace Z1Build;

namespace
{
	template <class T> T* Folder(UWorld* World)
	{
		if (!World) return nullptr;
		for (TActorIterator<T> It(World); It; ++It) return *It;
		return nullptr;
	}

	/** game centre of a ground cell or storey node */
	FVector CellCentre(const z1::World& W, int32 Node, double Y)
	{
		return FVector(W.CellX(Node) + 0.5 - z1::MAP_HALF, Y, W.CellZ(Node) + 0.5 - z1::MAP_HALF);
	}

	/** the box along one cell edge */
	FTransform EdgeBox(const z1::World& W, int32 Node, int32 Dir, double Base, double Height, double Thick)
	{
		const FVector C(W.CellX(Node) + 0.5 - z1::MAP_HALF + z1::DIR_X[Dir] * 0.5, Base + Height / 2, W.CellZ(Node) + 0.5 - z1::MAP_HALF + z1::DIR_Z[Dir] * 0.5);
		const bool bAlongZ = (Dir & 1) != 0;
		return Z1Art::Box(C, FVector(bAlongZ ? Thick : 1.0, Height, bAlongZ ? 1.0 : Thick));
	}
}

void AZ1BuildingActor::InitModule(UZ1GameSubsystem& Game)
{
	if (!Game.IsWorldLoaded()) return;
	Layer = std::make_unique<z1::build::StructLayer>(Game.Rules());
	Timberwork = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.16f, 0.09f, 0.04f));
	Metal = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.16f, 0.17f, 0.18f));
	Cloth = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.20f, 0.17f, 0.11f));
	Fire = Z1Art::Instances(this, Z1Art::Cone(), FLinearColor(1.0f, 0.35f, 0.02f), false, false);
	Spikes = Z1Art::Instances(this, Z1Art::Cone(), FLinearColor(0.30f, 0.18f, 0.08f));
	if (UStaticMesh* Stake = Z1Models3D::Find(TEXT("Props"), TEXT("spike")))  // Tools/art/build_wood.py, same size as the cone
	{
		Spikes->SetStaticMesh(Stake);
		Spikes->EmptyOverrideMaterials();
	}
	Gashes = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.012f, 0.009f, 0.006f), false, false);
	Unbuilt = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.55f, 0.45f, 0.20f), false, false);
	GhostGood = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.15f, 0.5f, 0.15f), false, false);
	GhostBad = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.6f, 0.05f, 0.03f), false, false);
	Game.OnMessage.AddUObject(this, &AZ1BuildingActor::HandleMessage);
}

z1::build::Struct AZ1BuildingActor::ReadStruct(const TSharedPtr<FJsonObject>& M) const
{
	z1::build::Struct S;
	S.id = static_cast<int>(JNum(M, TEXT("id")));
	S.def = Std(JText(M, TEXT("def")));
	S.x = static_cast<int>(JNum(M, TEXT("x")));
	S.z = static_cast<int>(JNum(M, TEXT("z")));
	S.node = static_cast<int>(JNum(M, TEXT("node"), -1));
	S.rot = static_cast<int>(JNum(M, TEXT("rot")));
	S.y = JNum(M, TEXT("y"));
	S.hp = JNum(M, TEXT("hp"));
	S.fuel = JNum(M, TEXT("fuel"));
	S.done = static_cast<int>(JNum(M, TEXT("done")));
	S.need = static_cast<int>(JNum(M, TEXT("need")));
	S.stock = static_cast<int>(JNum(M, TEXT("stock")));
	S.queue = static_cast<int>(JNum(M, TEXT("queue")));
	S.logs = static_cast<int>(JNum(M, TEXT("logs")));
	S.on = JFlag(M, TEXT("on"));
	S.open = JFlag(M, TEXT("open"));
	S.owner = static_cast<int>(JNum(M, TEXT("owner")));
	return S;
}

void AZ1BuildingActor::Welcome(const TSharedPtr<FJsonObject>& M)
{
	UZ1GameSubsystem* State = GameState();
	if (!State) return;
	// the map already has every door and finished structure written over it. Lay it again from the generated map,
	// so that each structure remembers what is really underneath it
	z1::World& W = State->Rules();
	W.Reset();
	Layer = std::make_unique<z1::build::StructLayer>(W);
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (M->TryGetArrayField(TEXT("structs"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List) Layer->Set(ReadStruct(V->AsObject()));
	}
	if (M->TryGetArrayField(TEXT("doors"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TArray<TSharedPtr<FJsonValue>>& D = V->AsArray();
			if (D.Num() != 3) continue;
			const int32 N = static_cast<int32>(D[0]->AsNumber()), Dir = static_cast<int32>(D[1]->AsNumber()), Kind = static_cast<int32>(D[2]->AsNumber());
			if (Kind != z1::Edge::STRUCT && !Layer->Covered(N, Dir)) W.SetEdge(N, Dir, static_cast<uint8>(Kind));
		}
	}
	if (M->TryGetArrayField(TEXT("felled"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List) W.FellTree(static_cast<int32>(V->AsNumber()));
	}
	bDirty = true;
}

void AZ1BuildingActor::HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message)
{
	if (!Layer) return;
	if (Type == TEXT("welcome")) Welcome(Message);
	else if (Type == TEXT("struct")) { Layer->Set(ReadStruct(Message)); bDirty = true; }
	else if (Type == TEXT("structGone")) { Layer->Remove(static_cast<int>(JNum(Message, TEXT("id")))); bDirty = true; }
	else if (Type == TEXT("edge"))
	{
		const int Node = static_cast<int>(JNum(Message, TEXT("node"))), Dir = static_cast<int>(JNum(Message, TEXT("dir"))), Kind = static_cast<int>(JNum(Message, TEXT("kind")));
		Layer->UnderEdge(Node, Dir, Kind);
		// a door under a structure changed: the subsystem wrote it over the structure's edge
		if (JText(Message, TEXT("why")) != TEXT("struct")) Layer->Recover(Node, Dir);
	}
}

bool AZ1BuildingActor::Aim(FZ1Aim& Out) const
{
	UZ1GameSubsystem* State = GameState();
	if (!State || !State->LocalPlayer.IsValid()) return false;
	const AZ1PlayerPawnBase* Pawn = State->LocalPlayer.Get();
	if (!Pawn->GetViewRay(Out.Camera, Out.Dir)) return false;
	Out.Feet = Pawn->GetGamePos();
	Out.Eye = Out.Feet + FVector(0, 1.6, 0);
	Out.Yaw = Pawn->GetGameYaw();
	Out.Node = State->Rules().NodeAt(Out.Feet.X, Out.Feet.Z, Out.Feet.Y);
	return true;
}

/** doors, structures and trees */
void AZ1BuildingActor::GatherOwn(const FZ1Aim& A, TArray<FZ1Target>& Out)
{
	UZ1GameSubsystem* State = GameState();
	z1::World& W = State->Rules();
	TWeakObjectPtr<UZ1GameSubsystem> Weak = State;

	TArray<int32, TInlineAllocator<5>> Nodes;
	Nodes.Add(A.Node);
	for (int32 D = 0; D < 4; D++)
	{
		const int32 M = W.Neighbor(A.Node, D);
		if (M >= 0) Nodes.Add(M);
	}
	for (const int32 N : Nodes)
	{
		for (int32 D = 0; D < 4; D++)
		{
			const uint8 K = W.EdgeKind(N, D);
			if ((K != z1::Edge::DOOR && K != z1::Edge::DOOR_OPEN) || Layer->Covered(N, D)) continue;
			const double X = W.CellX(N) + 0.5 - z1::MAP_HALF, Z = W.CellZ(N) + 0.5 - z1::MAP_HALF;
			FZ1Target T;
			if (!T.Judge(A, FVector(X + z1::DIR_X[D] * 0.5, W.NodeY(N, X, Z) + 1.15, Z + z1::DIR_Z[D] * 0.5), 2.3, 0.85)) continue;
			T.Key = FString::Printf(TEXT("door:%d:%d"), N, D);
			T.Text = K == z1::Edge::DOOR ? TEXT("Open the door") : TEXT("Close the door");
			T.bSight = false;
			T.Act = [Weak, N, D]()
			{
				if (!Weak.IsValid()) return;
				TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
				Body->SetStringField(TEXT("kind"), TEXT("door"));
				TArray<TSharedPtr<FJsonValue>> Id;
				Id.Add(MakeShared<FJsonValueNumber>(N));
				Id.Add(MakeShared<FJsonValueNumber>(D));
				Body->SetArrayField(TEXT("id"), Id);
				Weak->Send(TEXT("interact"), Body);
			};
			Out.Add(MoveTemp(T));
		}
	}

	for (const z1::build::Struct& S : Layer->All())
	{
		const z1::build::Buildable* Def = z1::build::Find(S.def);
		if (!Def) continue;
		const z1::build::Centre C = z1::build::CentreOf(S, W);
		if (FMath::Sqrt(FMath::Square(C.x - A.Feet.X) + FMath::Square(C.z - A.Feet.Z)) > 5) continue;
		double Px = C.x, Pz = C.z;
		if (Def->place == z1::build::Place::Cell)
		{
			double Best = TNumericLimits<double>::Max();
			for (const auto& Cell : z1::build::Footprint(*Def, S.x, S.z, S.rot))
			{
				const double X = Cell[0] + 0.5 - z1::MAP_HALF, Z = Cell[1] + 0.5 - z1::MAP_HALF;
				const double Dist = FMath::Square(X - A.Feet.X) + FMath::Square(Z - A.Feet.Z);
				if (Dist < Best) { Best = Dist; Px = X; Pz = Z; }
			}
		}
		const double H = Def->place == z1::build::Place::Cell ? (Def->blocks ? 0.7 : 0.3) : 1.2;
		bool bOnDeck = false;
		for (const z1::RaisedDeck& Deck : W.Decks)
		{
			const double Cx = A.Feet.X + z1::MAP_HALF, Cz = A.Feet.Z + z1::MAP_HALF;
			if (Deck.Id == S.id && Cx >= Deck.Cx && Cz >= Deck.Cz && Cx < Deck.Cx + Deck.W && Cz < Deck.Cz + Deck.D && A.Feet.Y > Deck.FloorY - 1) bOnDeck = true;
		}
		const double Lift = bOnDeck ? A.Feet.Y - S.y : 0;
		FZ1Target T;
		if (!T.Judge(A, FVector(Px, S.y + H + Lift, Pz), 3.6, bOnDeck ? 9 : 1.25)) continue;
		const z1::build::Action Action = z1::build::StructAction(S, *Def, bOnDeck);
		T.Key = FString::Printf(TEXT("struct:%d"), S.id);
		T.Text = Str(Action.name);
		if (!Action.verb.empty()) T.Text = Str(Action.verb) + TEXT(": ") + T.Text;
		if (!Action.detail.empty()) T.Text += TEXT(". ") + Str(Action.detail);
		T.bSight = false;
		T.bCanAct = !Action.verb.empty();
		T.Repeat = static_cast<float>(Action.repeat);
		const int32 Id = S.id;
		if (Action.act == "bench") { T.Text += TEXT(". Tab to craft"); T.bCanAct = false; }
		else if (Action.act == "hammer") T.Act = [Weak, Id]() { if (Weak.IsValid()) Weak->Send(TEXT("hammer"), WithId(Id)); };
		else T.Act = [Weak, Id]()
		{
			if (!Weak.IsValid()) return;
			TSharedPtr<FJsonObject> Body = WithId(Id);
			Body->SetStringField(TEXT("kind"), TEXT("struct"));
			Weak->Send(TEXT("interact"), Body);
		};
		Out.Add(MoveTemp(T));
	}

	if (W.TreeAt.empty() || A.Node >= z1::MAP_N * z1::MAP_N) return;
	const int32 Pc = W.GroundCell(A.Feet.X, A.Feet.Z);
	for (int32 J = -2; J <= 2; J++)
	{
		for (int32 I = -2; I <= 2; I++)
		{
			const auto Found = W.TreeAt.find(Pc + J * z1::MAP_N + I);
			if (Found == W.TreeAt.end() || Found->second < 0 || Found->second >= static_cast<int32>(W.Trees.size())) continue;
			const z1::Tree& Tree = W.Trees[Found->second];
			FZ1Target T;
			if (!T.Judge(A, FVector(Tree.X, FMath::Clamp(A.Eye.Y, Tree.Y + 0.5, Tree.Y + 2.2), Tree.Z), 2.6, 0.8)) continue;
			T.Key = FString::Printf(TEXT("tree:%d"), Found->second);
			T.Text = TEXT("A tree. An axe would bring this down");
			T.bCanAct = false;
			Out.Add(MoveTemp(T));
		}
	}
}

void AZ1BuildingActor::Pick()
{
	Target.reset();
	StructTarget = 0;
	TreeTarget = -1;
	FZ1Aim A;
	if (!Aim(A)) return;
	UZ1GameSubsystem* State = GameState();
	AZ1TimberActor* Timber = Folder<AZ1TimberActor>(GetWorld());

	TArray<FZ1Target> All;
	GatherOwn(A, All);
	if (const AZ1VehiclesActor* Cars = Folder<AZ1VehiclesActor>(GetWorld())) Cars->Gather(A, All);
	if (AZ1LootActor* Loot = Folder<AZ1LootActor>(GetWorld())) Loot->Gather(A, All);
	All.Sort([](const FZ1Target& L, const FZ1Target& R) { return L.Score < R.Score; });
	for (FZ1Target& T : All)
	{
		if (T.bSight && State->Rules().Raycast(A.Eye.X, A.Eye.Y, A.Eye.Z, T.Point.X, T.Point.Y, T.Point.Z) < 0.9) continue;
		Target = T;
		break;
	}
	// timber wins over scenery, and always when the axe is lined up on it
	FZ1Target Wood;
	bool bCutting = false;
	if (Timber && Timber->GetTarget(A, Wood, bCutting))
	{
		const bool bScenery = !Target || Target->Key.StartsWith(TEXT("tree:")) || Target->Key.StartsWith(TEXT("car:"));
		if (bScenery || bCutting) Target = Wood;
	}
	if (!Target) return;
	TArray<FString> Parts;
	Target->Key.ParseIntoArray(Parts, TEXT(":"));
	if (Parts.Num() >= 2 && Parts[0] == TEXT("struct")) StructTarget = FCString::Atoi(*Parts[1]);
	if (Parts.Num() >= 2 && Parts[0] == TEXT("tree")) TreeTarget = FCString::Atoi(*Parts[1]);
}

void AZ1BuildingActor::Act()
{
	if (Target && Target->bCanAct && Target->Act) Target->Act();
}

bool AZ1BuildingActor::HandleInteract(bool bPressed)
{
	bDown = bPressed;
	Held = 0;
	bDone = false;
	RepeatIn = 0;
	if (!bPressed || IsPlanning() || !Target || !Target->bCanAct) return false;
	if (Target->Repeat <= 0 && Target->Hold <= 0)
	{
		bDone = true;
		Act();
	}
	return true;
}

bool AZ1BuildingActor::HandleMelee(const FString& ItemId)
{
	UZ1GameSubsystem* State = GameState();
	if (!State) return false;
	const TSharedPtr<FJsonObject> Item = State->Item(ItemId);
	if (!Item.IsValid()) return false;
	if (JFlag(Item, TEXT("build")) && StructTarget) return State->Send(TEXT("hammer"), WithId(StructTarget));
	if (JFlag(Item, TEXT("chop")) && TreeTarget >= 0)
	{
		TSharedPtr<FJsonObject> Body = WithId(TreeTarget);
		Body->SetStringField(TEXT("kind"), TEXT("tree"));
		return State->Send(TEXT("interact"), Body);
	}
	return false;
}

bool AZ1BuildingActor::GetPrompt(FZ1Prompt& Out) const
{
	if (PlanDef)
	{
		Out.Text = Str(PlanDef->name);
		if (Ghost && Ghost->why) Out.Text += TEXT(": ") + Str(Ghost->why);
		else Out.Text += TEXT(" (click to mark it out, R turns it, right mouse cancels)");
		return true;
	}
	if (Target)
	{
		Out.Text = Target->bCanAct ? TEXT("E: ") + Target->Text : Target->Text;
		if (bDown && !bDone && Target->Hold > 0) Out.Progress = FMath::Min(1.0f, Held / Target->Hold);
		return true;
	}
	const AZ1TimberActor* Timber = Folder<AZ1TimberActor>(GetWorld());
	const FString Ghosted = Timber ? Timber->GhostText() : FString();
	if (Ghosted.IsEmpty()) return false;
	Out.Text = Ghosted;
	return true;
}

void AZ1BuildingActor::StartPlan(const FString& Def)
{
	PlanDef = z1::build::Find(Std(Def));
	PlanTurn = 0;
	Ghost.reset();
	PlanStarted = GetWorld() ? GetWorld()->GetTimeSeconds() : 0;
	if (AZ1TimberActor* Timber = Folder<AZ1TimberActor>(GetWorld())) Timber->SetSuspended(PlanDef != nullptr);
}

void AZ1BuildingActor::StopPlan()
{
	PlanDef = nullptr;
	Ghost.reset();
	if (GhostGood) GhostGood->ClearInstances();
	if (GhostBad) GhostBad->ClearInstances();
	if (AZ1TimberActor* Timber = Folder<AZ1TimberActor>(GetWorld())) Timber->SetSuspended(false);
}

void AZ1BuildingActor::UpdatePlan()
{
	GhostGood->ClearInstances();
	GhostBad->ClearInstances();
	Ghost.reset();
	FZ1Aim A;
	if (!PlanDef || !Aim(A)) return;
	UZ1GameSubsystem* State = GameState();
	z1::World& W = State->Rules();
	// the point under the crosshair
	const double Far = 40;
	const FVector End = A.Camera + A.Dir * Far;
	const double F = W.Raycast(A.Camera.X, A.Camera.Y, A.Camera.Z, End.X, End.Y, End.Z);
	const FVector At = A.Camera + A.Dir * (Far * F);
	const z1::build::Builder Me{A.Feet.X, A.Feet.Z, A.Yaw, A.Node};
	Ghost = z1::build::Aim(*PlanDef, W, Layer->All(), At.X, At.Z, PlanTurn, Me);
	if (!Ghost) return;
	UInstancedStaticMeshComponent* Into = Ghost->why ? GhostBad : GhostGood;
	z1::build::Footing G;
	if (!z1::build::Placed(*PlanDef, W, Ghost->at.x, Ghost->at.z, Ghost->at.node, Ghost->at.rot, G)) return;
	for (const auto& [N, D] : G.edges)
	{
		const double Y = W.NodeY(N, W.CellX(N) + 0.5 - z1::MAP_HALF, W.CellZ(N) + 0.5 - z1::MAP_HALF);
		Into->AddInstance(EdgeBox(W, N, D, Y, PlanDef->h > 0 ? PlanDef->h : 1.2, 0.08));
	}
	for (const int N : G.cells)
	{
		const double Y = W.NodeY(N, W.CellX(N) + 0.5 - z1::MAP_HALF, W.CellZ(N) + 0.5 - z1::MAP_HALF);
		Into->AddInstance(Z1Art::Box(CellCentre(W, N, Y + 0.06), FVector(0.9, 0.08, 0.9)));
	}
}

void AZ1BuildingActor::Lamp(const bool bFlood, const FVector& GamePos, const FVector& GameDir)
{
	int32& Lit = bFlood ? FloodsLit : FiresLit;
	UPointLightComponent* Light = nullptr;
	if (bFlood && Lit < Floods.Num()) Light = Floods[Lit];
	else if (!bFlood && Lit < Fires.Num()) Light = Fires[Lit];
	else
	{
		// a spot light is a point light with a cone
		if (bFlood)
		{
			USpotLightComponent* Spot = NewObject<USpotLightComponent>(this);
			Spot->SetInnerConeAngle(20.f);
			Spot->SetOuterConeAngle(35.f);
			Floods.Add(Spot);
			Light = Spot;
		}
		else
		{
			Light = NewObject<UPointLightComponent>(this);
			Fires.Add(Light);
		}
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetupAttachment(GetRootComponent());
		Light->RegisterComponent();
		Light->SetCastShadows(false);
		Light->SetLightColor(bFlood ? FLinearColor(0.9f, 0.93f, 1.f) : FLinearColor(1.f, 0.21f, 0.033f));
		Light->SetAttenuationRadius(bFlood ? 3000.f : 900.f);
		Light->SetIntensity(bFlood ? 40000.f : 5000.f);
	}
	Light->SetWorldLocationAndRotation(Z1Coords::ToUE(GamePos.X, GamePos.Y, GamePos.Z), Z1Coords::DirToUE(GameDir).Rotation());
	Light->SetVisibility(true);
	Lit++;
}

void AZ1BuildingActor::Redraw()
{
	UZ1GameSubsystem* State = GameState();
	z1::World& W = State->Rules();
	for (UInstancedStaticMeshComponent* C : {Timberwork.Get(), Metal.Get(), Cloth.Get(), Fire.Get(), Spikes.Get(), Unbuilt.Get(), Gashes.Get()}) C->ClearInstances();
	FiresLit = 0;
	FloodsLit = 0;
	for (const z1::build::Struct& S : Layer->All())
	{
		const z1::build::Buildable* Def = z1::build::Find(S.def);
		z1::build::Footing G;
		if (!Def || !z1::build::Placed(*Def, W, S.x, S.z, S.node, S.rot, G)) continue;
		const double Done = S.need > 0 ? FMath::Min(1.0, static_cast<double>(S.done) / S.need) : 1;
		const bool bBuilt = S.Built();
		const std::string Id = Def->id;
		// two stages of damage: cracked once it has taken blows, broken up when it is close to giving way
		const double Left = Def->hp > 0 ? S.hp / Def->hp : 1.0;
		const int32 Wounds = !bBuilt || Left >= 0.72 ? 0 : Left < 0.4 ? 3 : 1;
		if (Def->place != z1::build::Place::Cell)
		{
			UInstancedStaticMeshComponent* Body = Id == "wall_metal" || Id == "wall_scrap" || Id == "fence_electric" ? Metal.Get() : Timberwork.Get();
			const double Height = Def->h > 0 ? Def->h : 1.6;
			for (const auto& [N, D] : G.edges)
			{
				const double Y = Def->place == z1::build::Place::Open ? S.y : W.NodeY(N, W.CellX(N) + 0.5 - z1::MAP_HALF, W.CellZ(N) + 0.5 - z1::MAP_HALF);
				if (!bBuilt)
				{
					Unbuilt->AddInstance(EdgeBox(W, N, D, Y, 0.06, 0.2));
					if (Done > 0) Body->AddInstance(EdgeBox(W, N, D, Y, Height * Done, 0.16));
				}
				else if (Def->place == z1::build::Place::Open)
				{
					for (const double Lift : {0.7, 1.3, 1.9}) Body->AddInstance(EdgeBox(W, N, D, Y + Lift, 0.2, 0.24));
				}
				else if (!(Def->gate && S.open)) Body->AddInstance(EdgeBox(W, N, D, Y, Height, 0.2));
				else Body->AddInstance(EdgeBox(W, N, D, Y + Height - 0.2, 0.2, 0.2));  // an open gate: only its top rail
				if (Def->place == z1::build::Place::Edge && !(Def->gate && S.open))
				{
					// thin splits through the wall, proud of both its faces
					for (int32 I = 0; I < Wounds; I++) Gashes->AddInstance(EdgeBox(W, N, D, Y + Height * (0.3 + 0.22 * I + 0.05 * ((N + I) % 3)), I == 2 ? 0.16 : 0.05, 0.215));
				}
			}
			continue;
		}
		const int Wide = S.rot & 1 ? Def->d : Def->w, Deep = S.rot & 1 ? Def->w : Def->d;
		const z1::build::Centre C = z1::build::CentreOf(S, W);
		const FVector Mid(C.x, S.y, C.z);
		auto Box = [&](UInstancedStaticMeshComponent* Into, double Dx, double Dy, double Dz, double Sx, double Sy, double Sz)
		{
			Into->AddInstance(Z1Art::Box(Mid + FVector(Dx, Dy + Sy / 2, Dz), FVector(Sx, Sy, Sz)));
		};
		auto Posts = [&](double Height)
		{
			for (const double Px : {-1.0, 1.0})
				for (const double Pz : {-1.0, 1.0}) Box(Timberwork, Px * (Wide / 2.0 - 0.15), 0, Pz * (Deep / 2.0 - 0.15), 0.2, Height, 0.2);
		};
		for (int32 I = 0; I < Wounds * 2; I++)
		{
			// scars round its edge, the same ones every time it is drawn
			const double Turns = (S.id * 37 + I * 101) % 360 * 0.017453292519943295;
			Box(Gashes, std::cos(Turns) * Wide * 0.42, 0.15 + 0.12 * (I % 4), std::sin(Turns) * Deep * 0.42, 0.22, 0.07, 0.22);
		}
		if (!bBuilt)
		{
			Box(Unbuilt, 0, 0, 0, Wide * 0.9, 0.05, Deep * 0.9);
			if (Done > 0) Box(Timberwork, 0, 0.05, 0, Wide * 0.5, Done, Deep * 0.5);
		}
		else if (Id == "deadfall")
		{
			// two forked stakes and the log between them: up on its trigger, or down where it fell
			for (const double End : {-0.9, 0.9}) Box(Timberwork, End, 0, -0.55, 0.14, 1.5, 0.14);
			for (const double End : {-0.9, 0.9}) Box(Timberwork, End, 0, 0.55, 0.14, 0.5, 0.14);
			if (S.on)
			{
				Box(Timberwork, 0, 1.35, -0.55, 2.1, 0.1, 0.1);
				Box(Timberwork, 0, 1.45, -0.1, 2.0, 0.36, 0.36);
			}
			else Box(Timberwork, 0, 0.02, 0, 2.0, 0.36, 0.36);
		}
		else if (Id == "lograck")
		{
			// stakes at both ends, and the stack between them: four across, three high
			const bool bAlongX = Wide >= Deep;
			auto Place = [&](double Along, double Across, double Up, double Long, double Thick, double Tall)
			{
				Box(Timberwork, bAlongX ? Along : Across, Up, bAlongX ? Across : Along, bAlongX ? Long : Thick, Tall, bAlongX ? Thick : Long);
			};
			for (const double End : {-1.1, 1.1})
				for (const double Side : {-0.82, 0.82}) Place(End, Side, 0, 0.16, 0.16, 1.2);
			for (int I = 0; I < S.logs && I < 12; I++) Place(0, (I % 4 - 1.5) * 0.36, 0.08 + (I / 4) * 0.34, 3.2, 0.33, 0.33);
		}
		else if (Id == "dryrack")
		{
			// two frames and a rail; raw strips hang low and dark red things dry out higher and shorter
			for (const double End : {-0.85, 0.85})
				for (const double Side : {-0.3, 0.3}) Box(Timberwork, End, 0, Side, 0.1, 1.55, 0.1);
			Box(Timberwork, 0, 1.55, 0, 1.9, 0.08, 0.08);
			for (int I = 0; I < S.queue && I < 6; I++) Box(Cloth, -0.65 + I * 0.26, 1.05, 0, 0.1, 0.48, 0.04);
			for (int I = 0; I < S.stock && I < 12; I++) Box(Timberwork, -0.66 + (I % 6) * 0.26, 1.3, I < 6 ? -0.1 : 0.1, 0.05, 0.24, 0.02);
		}
		else if (Id == "spikes")
		{
			for (int I = 0; I < Wide * 3; I++) Spikes->AddInstance(Z1Art::Box(Mid + FVector(-Wide / 2.0 + 0.2 + I * 0.33, 0.35, I % 2 ? 0.15 : -0.15), FVector(0.15, 0.7, 0.15)));
		}
		else if (Id == "campfire")
		{
			Box(Timberwork, 0, 0, 0, 0.7, 0.15, 0.7);
			if (S.on)
			{
				Fire->AddInstance(Z1Art::Box(Mid + FVector(0, 0.45, 0), FVector(0.4, 0.6, 0.4)));
				Lamp(false, Mid + FVector(0, 0.7, 0), FVector(0, 0, 1));
			}
		}
		else if (Id == "lantern")
		{
			Box(Timberwork, 0, 0, 0, 0.14, 1.9, 0.14);
			Box(Timberwork, 0.18, 1.84, 0, 0.42, 0.07, 0.07);
			Box(S.on ? Fire.Get() : Metal.Get(), 0.34, 1.52, 0, 0.16, 0.26, 0.16);
			if (S.on) Lamp(false, Mid + FVector(0.34, 1.6, 0), FVector(0, 0, 1));
		}
		else if (Id == "shelter") { Posts(2.2); Box(Timberwork, 0, 2.2, 0, Wide, 0.2, Deep); }
		else if (Id == "bed") Box(Cloth, 0, 0, 0, Wide * 0.8, 0.18, Deep * 0.9);
		else if (Id == "tower") { Posts(Def->deckY); Box(Timberwork, 0, Def->deckY - 0.15, 0, Wide, 0.15, Deep); }
		else if (Id == "garden") { Box(Timberwork, 0, 0, 0, Wide * 0.95, 0.12, Deep * 0.95); if (S.stock) Box(Cloth, 0, 0.12, 0, Wide * 0.5, 0.25, Deep * 0.5); }
		else if (Id == "tin_alarm") { Box(Metal, 0, 0.35, 0, Wide, 0.03, 0.03); Posts(0.45); }
		else if (Id == "floodlight")
		{
			Box(Metal, 0, 0, 0, 0.12, 3.0, 0.12);
			Box(S.on ? Fire.Get() : Metal.Get(), 0, 3.0, 0, 0.5, 0.3, 0.3);
			if (S.on)
			{
				// it faces the way it was turned when laid out (0 = -z, as DX / DZ in shared/constants.js)
				const FVector Face((S.rot & 3) == 1 ? 1 : (S.rot & 3) == 3 ? -1 : 0, -0.2, (S.rot & 3) == 2 ? 1 : (S.rot & 3) == 0 ? -1 : 0);
				Lamp(true, Mid + FVector(Face.X * 0.3, 2.9, Face.Z * 0.3), Face);
			}
		}
		else if (Id == "radio") { Box(Metal, 0, 0, 0, 0.14, 6.0, 0.14); Box(Metal, 0, 5.2, 0, 0.9, 0.06, 0.06); }
		else if (Id == "generator" || Id == "sawmill") Box(Metal, 0, 0, 0, Wide * 0.85, Id == "sawmill" ? 1.0 : 0.8, Deep * 0.85);
		else Box(Timberwork, 0, 0, 0, Wide * 0.85, Id == "workbench" ? 0.9 : 0.75, Deep * 0.85);
	}
	for (int32 I = FiresLit; I < Fires.Num(); I++) Fires[I]->SetVisibility(false);
	for (int32 I = FloodsLit; I < Floods.Num(); I++) Floods[I]->SetVisibility(false);
}

void AZ1BuildingActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Layer) return;
	if (!bKeysBound) BindKeys();
	if (bKeysBound)
	{
		for (const int32 I : ConsumeWhilePlanning) InputComponent->GetActionBinding(I).bConsumeInput = IsPlanning();
	}
	if (bDirty) { bDirty = false; Redraw(); }
	// firelight is never still
	const float Now = static_cast<float>(GetWorld()->GetTimeSeconds());
	for (int32 I = 0; I < FiresLit; I++) Fires[I]->SetIntensity(5000.f * (0.8f + 0.2f * FMath::PerlinNoise1D(Now * 9.f + I * 7.f)));
	if ((PickIn -= DeltaSeconds) <= 0)
	{
		PickIn = 0.08f;
		const FString Before = Target ? Target->Key : FString();
		if (IsPlanning()) { Target.reset(); UpdatePlan(); }
		else Pick();
		if (!Target || Target->Key != Before) { Held = 0; bDone = false; RepeatIn = 0; }
	}
	if (!bDown || !Target || !Target->bCanAct) return;
	if (Target->Repeat > 0)
	{
		if ((RepeatIn -= DeltaSeconds) <= 0) { RepeatIn = Target->Repeat; Act(); }
	}
	else if (!bDone && (Held += DeltaSeconds) >= Target->Hold)
	{
		bDone = true;
		Held = 0;
		Act();
	}
}

void AZ1BuildingActor::BindKeys()
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const AZ1TimberActor* Timber = Folder<AZ1TimberActor>(GetWorld());
	// after the timber actor's keys, so that a blueprint in hand takes them first
	if (!PC || (Timber && !Timber->InputComponent)) return;
	EnableInput(PC);
	if (!InputComponent) return;
	bKeysBound = true;
	auto Bind = [this](const TCHAR* Name, void (AZ1BuildingActor::*Handler)()) -> int32
	{
		FInputActionBinding& B = InputComponent->BindAction(Name, IE_Pressed, this, Handler);
		B.bConsumeInput = false;
		return InputComponent->GetNumActionBindings() - 1;
	};
	ConsumeWhilePlanning.Add(Bind(TEXT("Fire"), &AZ1BuildingActor::OnFire));
	ConsumeWhilePlanning.Add(Bind(TEXT("Aim"), &AZ1BuildingActor::OnCancel));
	ConsumeWhilePlanning.Add(Bind(TEXT("Reload"), &AZ1BuildingActor::OnRotate));
	for (const TCHAR* Key : {TEXT("Slot1"), TEXT("Slot2"), TEXT("Slot3"), TEXT("Slot4"), TEXT("Slot5"), TEXT("Slot6")}) Bind(Key, &AZ1BuildingActor::OnSlotKey);
	Bind(TEXT("Demolish"), &AZ1BuildingActor::OnDemolish);
}

void AZ1BuildingActor::OnFire()
{
	UZ1GameSubsystem* State = GameState();
	// the click that chose the blueprint in the menu must not place it
	if (!PlanDef || !State || GetWorld()->GetTimeSeconds() - PlanStarted < 0.25) return;
	if (!Ghost || Ghost->why)
	{
		State->OnToast.Broadcast(Ghost ? Str(Ghost->why) : FString(TEXT("It does not fit here")), TEXT("warn"));
		return;
	}
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("id"), Str(PlanDef->id));
	Body->SetNumberField(TEXT("x"), Ghost->at.x);
	Body->SetNumberField(TEXT("z"), Ghost->at.z);
	Body->SetNumberField(TEXT("node"), Ghost->at.node);
	Body->SetNumberField(TEXT("rot"), Ghost->at.rot);
	State->Send(TEXT("build"), Body);
	if (!bTaughtBuild)
	{
		bTaughtBuild = true;
		State->OnToast.Broadcast(TEXT("Marked out. Walk up to it and hold E to build it, piece by piece"), FString());
	}
}

void AZ1BuildingActor::OnCancel() { if (PlanDef) StopPlan(); }
void AZ1BuildingActor::OnRotate() { if (PlanDef) PlanTurn = (PlanTurn + 1) % 4; }
void AZ1BuildingActor::OnSlotKey() { if (PlanDef) StopPlan(); }
void AZ1BuildingActor::OnDemolish()
{
	UZ1GameSubsystem* State = GameState();
	if (State && StructTarget && !PlanDef) State->Send(TEXT("demolish"), WithId(StructTarget));
}
