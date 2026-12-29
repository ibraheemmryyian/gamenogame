#include "Wildlife/Z1WildModule.h"
#include "Wildlife/Z1WildMeshes.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Core/Z1PlayerPawnBase.h"
#include "Core/Rules/Z1Protocol.h"
#include "Graphics/Rules/Z1Sky.h"
#include "Net/Z1NetSubsystem.h"
#include "UI/Z1HUD.h"
#include "World/Rules/Z1Roads.h"
#include "Async/Async.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"

namespace
{
	using namespace z1::wild;

	TAutoConsoleVariable<int32> CVarZ1Wild(TEXT("z1.Wild"), 1, TEXT("Draw animals, birds and what people left behind."));
	TAutoConsoleVariable<int32> CVarZ1WildDemo(TEXT("z1.WildDemo"), 0, TEXT("Show one of each animal walking round in front of you, and a flock. Only you see them."));

	const char* const BeastNames[] = {"deer", "boar", "rabbit", "fox", "dog", "rat"};
	const TCHAR* const BeastWords[] = {TEXT("deer"), TEXT("boar"), TEXT("rabbit"), TEXT("fox"), TEXT("dog"), TEXT("rat")};
	const char* const BirdNames[] = {"starling", "crow", "pigeon", "duck"};
	const TCHAR* const SceneIds[] = {TEXT("camp"), TEXT("stand"), TEXT("graves"), TEXT("roadblock"), TEXT("hunter"), TEXT("triage")};
	const TCHAR* const SceneWords[] = {TEXT("the abandoned camp"), TEXT("the last stand"), TEXT("the graves"), TEXT("the spilled luggage"), TEXT("the hunter's stand"), TEXT("the aid point")};

	double Num(const FJsonObject& M, const TCHAR* Key, double Otherwise = 0)
	{
		double V = Otherwise;
		M.TryGetNumberField(Key, V);
		return V;
	}
	/** a flag that may come as true or as 1 */
	bool Flag(const FJsonObject& M, const TCHAR* Key)
	{
		bool bValue = false;
		return M.TryGetBoolField(Key, bValue) ? bValue : Num(M, Key) > 0;
	}

	// which shape an instanced component shows, as one number: family, kind, variant, part, level of detail
	enum EFamily : int32 { FamilyBeast, FamilyBird, FamilyBlood, FamilyMote, FamilyScene };
	constexpr int32 MostAnimals = 22;
	constexpr double RoadLift = 0.085;   // metres: above every strip in World/Rules/Z1Roads.cpp
	int32 KeyOf(int32 Family, int32 Kind, int32 Variant, int32 Which, int32 Lod) { return (((Family * 8 + Kind) * 2 + Variant) * 8 + Which) * 4 + Lod; }

	/** only deer and dogs come in two coats */
	int32 CoatOf(Beast Kind, int32 Variant) { return Kind == Beast::Deer || Kind == Beast::Dog ? Variant : 0; }

	FTransform Transform(const Axes& A)
	{
		// the three axes are at right angles; their lengths are the scale
		const FVector X(A.X.X, A.X.Y, A.X.Z), Y(A.Y.X, A.Y.Y, A.Y.Z), Z(A.Z.X, A.Z.Y, A.Z.Z);
		const FVector Scale(X.Size(), Y.Size(), Z.Size());
		const FMatrix Turn(X / FMath::Max(Scale.X, 1e-6), Y / FMath::Max(Scale.Y, 1e-6), Z / FMath::Max(Scale.Z, 1e-6), FVector::ZeroVector);
		return FTransform(FQuat(Turn), FVector(A.O.X, A.O.Y, A.O.Z), Scale);
	}
}

double AZ1WildModule::Now() const { return GetWorld()->GetTimeSeconds(); }

double AZ1WildModule::Ground(double X, double Z) const
{
	UZ1GameSubsystem* Game = GameState();
	return Game && Game->IsWorldLoaded() ? Game->Rules().HeightAt(X, Z) : 0.0;
}

double AZ1WildModule::Drawn(double X, double Z) const
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game || !Game->IsWorldLoaded()) return 0.0;
	const FVector Me = Game->ViewerGamePos();
	// World/Z1WorldActor.cpp draws 1 m triangles within 160 to 200 m and 4 m ones beyond
	const bool bFar = FMath::Square(X - Me.X) + FMath::Square(Z - Me.Z) > 200.0 * 200.0;
	return z1::roads::GroundY(Game->Rules(), X, Z, bFar ? 4 : 1);
}

void AZ1WildModule::InitModule(UZ1GameSubsystem& Game)
{
	Baking = Async(EAsyncExecution::ThreadPool, []() { return Bake(); });
	Look = Z1WildMeshes::Material();
	Z1WildMeshes::LoadReal(Real, RealAt);
	UE_LOG(LogTemp, Log, TEXT("z1 wildlife: material %s, %d finished animals found"), Look ? TEXT("found") : TEXT("missing, flat colours used"), Real.Num());
	Game.OnMessage.AddUObject(this, &AZ1WildModule::HandleMessage);
	Game.OnLocalSound.AddUObject(this, &AZ1WildModule::HandleLocalSound);
	if (UZ1NetSubsystem* Net = Game.Net())
	{
		Net->OnZombies.AddUObject(this, &AZ1WildModule::HandleZombies);
		Net->OnActors.AddUObject(this, &AZ1WildModule::HandleActors);
	}
}

// ---------------------------------------------------------------------------------------------- what the server says

void AZ1WildModule::Forget()
{
	Herd.Clear();
	Flocks.Clear();
	Air.Clear();
	Dead.Reset();
	People.Reset();
	Hunting.Reset();
	TArray<int32> Old;
	Traces.GetKeys(Old);
	for (const int32 Id : Old) DropTrace(Id);
	WorkId = 0;
}

void AZ1WildModule::HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message)
{
	if (!Message.IsValid()) return;
	const FJsonObject& M = *Message;
	if (Type == TEXT("fauna"))
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!M.TryGetArrayField(TEXT("a"), List)) return;
		std::vector<int32_t> Numbers;
		Numbers.reserve(List->Num());
		for (const TSharedPtr<FJsonValue>& V : *List) Numbers.push_back(static_cast<int32_t>(FMath::RoundToInt32(V.IsValid() ? V->AsNumber() : 0.0)));
		Herd.Hear(Numbers, Now());
	}
	else if (Type == TEXT("flock"))
	{
		FString Kind;
		M.TryGetStringField(TEXT("kind"), Kind);
		Birds B;
		int32 K = 0;
		while (K < 4 && Kind != ANSI_TO_TCHAR(BirdNames[K])) ++K;
		if (K == 4) return;
		B.Kind = static_cast<Bird>(K);
		B.Id = static_cast<int32>(Num(M, TEXT("id")));
		B.Count = FMath::Clamp(static_cast<int32>(Num(M, TEXT("n"))), 0, 40);
		B.State = static_cast<Flock>(FMath::Clamp(static_cast<int32>(Num(M, TEXT("s"))), 0, 4));
		B.To = static_cast<Flock>(FMath::Clamp(static_cast<int32>(Num(M, TEXT("to"))), 0, 4));
		B.X = Num(M, TEXT("x")); B.Y = Num(M, TEXT("y")); B.Z = Num(M, TEXT("z")); B.R = Num(M, TEXT("r"), 3);
		B.X0 = Num(M, TEXT("x0")); B.Y0 = Num(M, TEXT("y0")); B.Z0 = Num(M, TEXT("z0"));
		B.Seconds = FMath::Max(0.5, Num(M, TEXT("dur"), 1));
		B.Start = Now() - Num(M, TEXT("at"));
		B.Line = Flag(M, TEXT("line"));
		B.Up = Flag(M, TEXT("up"));
		Flocks.Set(B);
	}
	else if (Type == TEXT("flockGone")) Flocks.Gone(static_cast<int32>(Num(M, TEXT("id"))));
	else if (Type == TEXT("trace")) AddTrace(M);
	else if (Type == TEXT("traceGone")) DropTrace(static_cast<int32>(Num(M, TEXT("id"))));
	else if (Type == TEXT("wildwork"))
	{
		WorkId = static_cast<int32>(Num(M, TEXT("id")));
		WorkSeconds = FMath::Max(0.1, Num(M, TEXT("s"), 1));
		WorkStart = Now();
		if (UZ1GameSubsystem* Game = GameState())
		{
			WorkFrom = Game->ViewerGamePos();
			const FZ1WildTrace* T = Traces.Find(WorkId);
			Game->OnLocalSound.Broadcast(T && T->Kind == TEXT("carcass") ? TEXT("butcher") : TEXT("rummage"), WorkFrom);
		}
	}
	else if (Type == TEXT("scene"))
	{
		FString Title, Text;
		M.TryGetStringField(TEXT("title"), Title);
		M.TryGetStringField(TEXT("text"), Text);
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (AZ1HUD* Hud = PC ? Cast<AZ1HUD>(PC->GetHUD()) : nullptr) Hud->ShowCard(Title, Text);
	}
	else if (Type == TEXT("shot")) Air.Hush(Now(), 25);
	else if (Type == TEXT("hurt") || Type == TEXT("dead")) WorkId = 0;
	else if (Type == TEXT("welcome")) Forget();
}

void AZ1WildModule::HandleLocalSound(const FString& Name, const FVector& GamePos)
{
	if (Name == TEXT("pistol") || Name == TEXT("rifle") || Name == TEXT("shotgun")) Air.Hush(Now(), 25);
}

void AZ1WildModule::HandleZombies(const z1::ZombieSnapshot& Snapshot)
{
	if (Snapshot.Full) { Dead.Reset(); Hunting.Reset(); }
	for (const z1::ZombieRec& R : Snapshot.List)
	{
		if (R.State == z1::Zs::DEAD || R.State == z1::Zs::DORMANT) { Dead.Remove(R.Id); Hunting.Remove(R.Id); continue; }
		Dead.Add(R.Id, FVector2D(R.X, R.Z));
		if (R.State == z1::Zs::CHASE || R.State == z1::Zs::ATTACK) Hunting.Add(R.Id);
		else Hunting.Remove(R.Id);
	}
}

void AZ1WildModule::HandleActors(const z1::ActorSnapshot& Snapshot)
{
	People.Reset();
	for (const z1::ActorRec& R : Snapshot.List) People.Add(R.Id, FVector2D(R.X, R.Z));
}

// ---------------------------------------------------------------------------------------------- traces on the ground

void AZ1WildModule::AddTrace(const FJsonObject& M)
{
	FZ1WildTrace T;
	T.Id = static_cast<int32>(Num(M, TEXT("id")));
	M.TryGetStringField(TEXT("kind"), T.Kind);
	T.Pos = FVector(Num(M, TEXT("x")), Num(M, TEXT("y")), Num(M, TEXT("z")));
	T.Yaw = Num(M, TEXT("yaw"));
	T.Size = Num(M, TEXT("size"), 1);
	T.Left = static_cast<int32>(Num(M, TEXT("left")));
	FString K;
	M.TryGetStringField(TEXT("k"), K);
	if (T.Kind == TEXT("carcass"))
	{
		T.Which = INDEX_NONE;
		for (int32 I = 0; I < 6; ++I) if (K == BeastWords[I]) { T.Which = I; T.Name = BeastWords[I]; }
		if (T.Which == INDEX_NONE) return;
	}
	else if (T.Kind == TEXT("track")) T.Which = static_cast<int32>(K == TEXT("boot") ? Print::Boot : (K == BeastWords[0] || K == BeastWords[1] ? Print::Hoof : Print::Paw));
	else if (T.Kind == TEXT("scene"))
	{
		T.Which = INDEX_NONE;
		for (int32 I = 0; I < 6; ++I) if (K == SceneIds[I]) { T.Which = I; T.Name = SceneWords[I]; }
		if (T.Which == INDEX_NONE) return;
		if (!Scenes.Contains(T.Id))
		{
			// normally made while the map loaded; if somebody starts right beside one, now
			TObjectPtr<UStaticMesh>& Mesh = Made.FindOrAdd(KeyOf(FamilyScene, T.Which, 0, 0, 0));
			if (!Mesh)
			{
				TArray<z1::wild::Mesh> Levels;
				Levels.Add(SceneShape(static_cast<Scene>(T.Which)));
				Mesh = Z1WildMeshes::Make(Levels);
			}
			UStaticMeshComponent* Comp = Z1Art::Part(this, Mesh, FLinearColor(0.16f, 0.13f, 0.09f));
			if (Look) Comp->SetMaterial(0, Look);
			// lies along the ground: tilted by how the land falls about it
			const double S = 1.8, Fx = FMath::Sin(T.Yaw) * S, Fz = FMath::Cos(T.Yaw) * S;
			const double Along = Ground(T.Pos.X + Fx, T.Pos.Z + Fz) - Ground(T.Pos.X - Fx, T.Pos.Z - Fz);
			const double Across = Ground(T.Pos.X + Fz, T.Pos.Z - Fx) - Ground(T.Pos.X - Fz, T.Pos.Z + Fx);
			const Axes At = Turned(FMath::DegreesToRadians(Z1Coords::YawToUE(T.Yaw)), FMath::Atan2(Along, 2 * S), -FMath::Atan2(Across, 2 * S),
				{T.Pos.X * Z1Coords::CM, T.Pos.Z * Z1Coords::CM, T.Pos.Y * Z1Coords::CM});
			Comp->SetWorldTransform(Transform(At));
			Scenes.Add(T.Id, Comp);
		}
	}
	else if (T.Kind == TEXT("blood") || T.Kind == TEXT("track")) bBloodDirty = true;
	else return;
	Traces.Add(T.Id, T);
}

void AZ1WildModule::DropTrace(int32 Id)
{
	if (const FZ1WildTrace* Old = Traces.Find(Id)) bBloodDirty |= Old->Kind == TEXT("blood") || Old->Kind == TEXT("track");
	Traces.Remove(Id);
	TObjectPtr<UStaticMeshComponent> Comp;
	if (Scenes.RemoveAndCopyValue(Id, Comp) && Comp) Comp->DestroyComponent();
	if (WorkId == Id) WorkId = 0;
}

const FZ1WildTrace* AZ1WildModule::Looking() const
{
	const UZ1GameSubsystem* Game = GameState();
	if (!Game || !Game->LocalPlayer.IsValid()) return nullptr;
	FVector Start, Dir;
	if (!Game->LocalPlayer->GetViewRay(Start, Dir)) return nullptr;
	const FVector P = Game->LocalPlayer->GetGamePos();
	const FVector2D Ahead = FVector2D(Dir.X, Dir.Z).GetSafeNormal();
	const FZ1WildTrace* Best = nullptr;
	double Nearest = 2.5;   // WILD_REACH in shared/wildlife.js, a little less
	for (const auto& Pair : Traces)
	{
		const FZ1WildTrace& T = Pair.Value;
		if (T.Kind == TEXT("blood") || T.Kind == TEXT("track") || (T.Kind == TEXT("carcass") && T.Left <= 0)) continue;
		const FVector2D To(T.Pos.X - P.X, T.Pos.Z - P.Z);
		const double Far = To.Size();
		if (Far >= Nearest || FMath::Abs(T.Pos.Y - P.Y) > 1.9) continue;
		if (Far > 0.9 && FVector2D::DotProduct(To / Far, Ahead) < 0.55) continue;
		Best = &T;
		Nearest = Far;
	}
	return Best;
}

bool AZ1WildModule::HandleInteract(bool bPressed)
{
	if (!bPressed) return false;
	if (WorkId != 0) return true;
	const FZ1WildTrace* T = Looking();
	UZ1GameSubsystem* Game = GameState();
	if (!T || !Game) return false;
	const TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("kind"), TEXT("wild"));
	Body->SetNumberField(TEXT("id"), T->Id);
	return Game->Send(TEXT("interact"), Body);
}

bool AZ1WildModule::GetPrompt(FZ1Prompt& Out) const
{
	if (WorkId != 0)
	{
		const FZ1WildTrace* T = Traces.Find(WorkId);
		Out.Text = T && T->Kind == TEXT("carcass") ? TEXT("Cutting it up") : TEXT("Searching");
		Out.Progress = static_cast<float>(FMath::Clamp((Now() - WorkStart) / WorkSeconds, 0.0, 1.0));
		return true;
	}
	const FZ1WildTrace* T = Looking();
	if (!T) return false;
	Out.Text = T->Kind == TEXT("carcass") ? FString::Printf(TEXT("Cut up the %s (takes a blade)"), *T->Name)
		: FString::Printf(TEXT("%s %s"), T->Left > 0 ? TEXT("Search") : TEXT("Look over"), *T->Name);
	return true;
}

// ---------------------------------------------------------------------------------------------- drawing

// every shape there is, off the game thread: about half a second of work that would otherwise be felt the first time
// each animal comes near
AZ1WildModule::FBakery AZ1WildModule::Bake()
{
	FBakery Out = MakeShared<TArray<FBaked>, ESPMode::ThreadSafe>();
	const auto Add = [&Out](int32 Key, std::initializer_list<z1::wild::Mesh> Levels)
	{
		FBaked One;
		One.Key = Key;
		for (const z1::wild::Mesh& M : Levels) One.Levels.Add(M);
		Out->Add(MoveTemp(One));
	};
	for (int32 V = 0; V < 2; ++V) Add(KeyOf(FamilyBlood, 0, V, 0, 0), {BloodShape(V)});
	for (int32 K = 0; K < static_cast<int32>(Print::Count); ++K) Add(KeyOf(FamilyBlood, 1 + K, 0, 0, 0), {PrintShape(static_cast<Print>(K))});
	for (int32 K = 0; K < static_cast<int32>(Mote::Count); ++K) Add(KeyOf(FamilyMote, K, 0, 0, 0), {MoteShape(static_cast<Mote>(K))});
	for (int32 K = 0; K < static_cast<int32>(Scene::Count); ++K) Add(KeyOf(FamilyScene, K, 0, 0, 0), {SceneShape(static_cast<Scene>(K))});
	for (int32 K = 0; K < static_cast<int32>(Bird::Count); ++K)
		for (int32 P = 0; P < static_cast<int32>(BirdPart::Count); ++P)
			for (int32 L = 2; L >= 0; --L) Add(KeyOf(FamilyBird, K, 0, P, L), {BirdShape(static_cast<Bird>(K), static_cast<BirdPart>(P), L)});
	for (int32 K = 0; K < static_cast<int32>(Beast::Count); ++K)
		for (int32 V = 0; V <= CoatOf(static_cast<Beast>(K), 1); ++V)
			for (int32 P = 0; P < PART_COUNT; ++P)
			{
				const auto AtLevel = [K, V, P](int32 L) { return BeastPart(static_cast<Beast>(K), static_cast<z1::wild::Part>(P), V, L); };
				Add(KeyOf(FamilyBeast, K, V, P, 0), {AtLevel(0), AtLevel(1), AtLevel(2)});
			}
	return Out;
}

void AZ1WildModule::Unpack()
{
	if (!Baked.IsValid())
	{
		if (!Baking.IsValid() || !Baking.IsReady()) return;
		Baked = Baking.Get();
	}
	if (!Baked.IsValid() || Unpacked >= Baked->Num()) return;
	FBaked& Next = (*Baked)[Unpacked++];
	TObjectPtr<UStaticMesh>& Mesh = Made.FindOrAdd(Next.Key);
	const int32 Family = Next.Key / 512, Kind = Next.Key / 64 % 8;
	const double Scale = Family == FamilyBeast ? FMath::Max(0.3, FrameOf(static_cast<Beast>(Kind)).Stand / 80) : 1.0;
	if (!Mesh) Mesh = Z1WildMeshes::Make(Next.Levels, 1800 * Scale, 5500 * Scale);
	Next.Levels.Empty();
	if (Unpacked == Baked->Num()) UE_LOG(LogTemp, Log, TEXT("z1 wildlife: %d shapes ready"), Unpacked);
}

UInstancedStaticMeshComponent* AZ1WildModule::Shape(int32 Key)
{
	if (const TObjectPtr<UInstancedStaticMeshComponent>* Found = Shapes.Find(Key)) return *Found;
	const TObjectPtr<UStaticMesh>* Mesh = Made.Find(Key);
	if (!Mesh || !*Mesh) return nullptr;   // not ready yet
	const int32 Lod = Key % 4, Family = Key / 512;
	const FLinearColor Flat = Family == FamilyBird ? FLinearColor(0.03f, 0.03f, 0.035f) : (Family == FamilyBlood ? FLinearColor(0.06f, 0.004f, 0.003f) : FLinearColor(0.5f, 0.4f, 0.1f));   // only before the materials have been made
	UInstancedStaticMeshComponent* Comp = Z1Art::Instances(this, *Mesh, Flat, false, Family == FamilyBird && Lod == 0);
	if (Look) Comp->SetMaterial(0, Look);
	Shapes.Add(Key, Comp);
	return Comp;
}

void AZ1WildModule::Put(int32 Key, const Axes& At) { Batches.FindOrAdd(Key).At.Add(Transform(At)); }

void AZ1WildModule::Flush(int32 Family)
{
	for (auto& Pair : Batches)
	{
		if (Pair.Key / 512 != Family) continue;
		TArray<FTransform>& At = Pair.Value.At;
		const int32 Used = At.Num();
		UInstancedStaticMeshComponent* Comp = Used > 0 || Shapes.Contains(Pair.Key) ? Shape(Pair.Key) : nullptr;
		if (!Comp || Used == 0)
		{
			if (Comp && Comp->IsVisible()) Comp->SetVisibility(false);
			At.Reset();
			continue;
		}
		if (!Comp->IsVisible()) Comp->SetVisibility(true);
		// spare ones are shrunk to nothing where a real one stands, so they don't stretch the bounds
		const FTransform Hidden(FQuat::Identity, At[0].GetLocation(), FVector::ZeroVector);
		if (Used > Comp->GetInstanceCount())
		{
			TArray<FTransform> More;
			More.Init(Hidden, FMath::Max(Used - Comp->GetInstanceCount(), 8));
			Comp->AddInstances(More, false, true);
		}
		while (At.Num() < Comp->GetInstanceCount()) At.Add(Hidden);
		Comp->BatchUpdateInstancesTransforms(0, At, true, true, true);
		At.Reset();
	}
}

// the eleven parts of one animal, taken from those that have gone if there are any; null until its shapes are ready
FZ1WildFigure* AZ1WildModule::Figure(int32 Id, Beast Kind, int32 Variant, bool bShadow)
{
	static const Part Order[PIECES] = {Part::Body, Part::Head, Part::Tail, Part::ForeUpper, Part::ForeLower, Part::ForeUpper, Part::ForeLower, Part::HindUpper, Part::HindLower, Part::HindUpper, Part::HindLower};
	const int32 Coat = CoatOf(Kind, Variant), Wears = static_cast<int32>(Kind) * 2 + Coat;
	FZ1WildFigure* F = Figures.Find(Id);
	if (!F || F->Wears != Wears)
	{
		UStaticMesh* Meshes[PIECES];
		for (int32 I = 0; I < PIECES; ++I)
		{
			const TObjectPtr<UStaticMesh>* Mesh = Made.Find(KeyOf(FamilyBeast, static_cast<int32>(Kind), Coat, static_cast<int32>(Order[I]), 0));
			if (!Mesh || !*Mesh) return nullptr;
			Meshes[I] = *Mesh;
		}
		if (!F)
		{
			FZ1WildFigure New;
			if (Spare.Num() > 0) New = Spare.Pop();
			F = &Figures.Add(Id, New);
		}
		for (int32 I = 0; I < PIECES; ++I)
		{
			if (F->Parts.Num() <= I)
			{
				UStaticMeshComponent* Comp = Z1Art::Part(this, Meshes[I], FLinearColor(0.12f, 0.085f, 0.055f));
				Comp->SetGenerateOverlapEvents(false);
				if (Look) Comp->SetMaterial(0, Look);
				F->Parts.Add(Comp);
			}
			else F->Parts[I]->SetStaticMesh(Meshes[I]);
			F->Parts[I]->SetVisibility(true);
		}
		F->Wears = Wears;
		F->Settled = INDEX_NONE;
	}
	if (F->bShadow != bShadow)
	{
		F->bShadow = bShadow;
		for (const TObjectPtr<UStaticMeshComponent>& Comp : F->Parts) Comp->SetCastShadow(bShadow);
	}
	Worn.Add(Id);
	return F;
}

void AZ1WildModule::Retire(bool bAll)
{
	for (auto It = Figures.CreateIterator(); It; ++It)
	{
		if (!bAll && Worn.Contains(It.Key())) continue;
		FZ1WildFigure Old = It.Value();
		for (const TObjectPtr<UStaticMeshComponent>& Comp : Old.Parts) Comp->SetVisibility(false);
		Old.Wears = INDEX_NONE;
		Spare.Add(Old);
		It.RemoveCurrent();
	}
	for (auto It = Bodies.CreateIterator(); It; ++It)
	{
		if (!bAll && Worn.Contains(It.Key())) continue;
		if (It.Value().Component) It.Value().Component->DestroyComponent();
		It.RemoveCurrent();
	}
}

// a finished animal from the art folders, if there is one: false when there is none and the shape made in code is used
bool AZ1WildModule::Wear(int32 Id, Beast Kind, int32 Variant, const char* Clip, float Fraction, const FTransform& At)
{
	const int32 Index = RealAt[static_cast<int32>(Kind)][Variant];
	if (Index == INDEX_NONE) return false;
	FZ1CharacterBody& Body = Bodies.FindOrAdd(Id);
	Z1Characters::Wear(this, Body, Real, Index);
	if (!Body.Component) return false;
	if (!Body.Component->IsVisible()) Body.Component->SetVisibility(true);
	Body.Component->SetWorldTransform(FTransform(FRotator(0.0, Z1WildMeshes::MeshYaw(), 0.0)) * At);
	Z1Characters::Pose(Body, Real, Clip, Fraction);
	Worn.Add(Id);
	return true;
}

void AZ1WildModule::DrawBeasts(const FVector& Eye)
{
	Worn.Reset();
	const double Time = Now();
	// the nearest few, each as far as it can be made out: a deer at 170 m is a few dots, a rat is gone at 40 m
	struct FSeen { double Far; const Animal* Who; };
	TArray<FSeen> Seen;
	const auto SizeOf = [](Beast Kind) { return FMath::Max(0.25, FrameOf(Kind).Stand / 80); };
	for (const z1::wild::Herd* Which : {&Herd, &DemoHerd})
		for (const auto& Pair : Which->All())
		{
			const Animal& A = Pair.second;
			const double Far = FVector::Dist(Eye, FVector(A.X, A.Y, A.Z));
			if (Far < 170 * SizeOf(A.Kind)) Seen.Add({Far, &A});
		}
	Seen.Sort([](const FSeen& A, const FSeen& B) { return A.Far < B.Far; });
	Piece P[PIECES];
	for (int32 I = 0; I < Seen.Num() && I < MostAnimals; ++I)
	{
		const Animal& A = *Seen[I].Who;
		const double Size = SizeOf(A.Kind), Far = Seen[I].Far;
		if (RealAt[static_cast<int32>(A.Kind)][A.Variant] != INDEX_NONE)
		{
			const char* Clip = A.Speed > 2.6 * Size ? "run" : (A.Speed > 0.25 ? "walk" : (A.State == Doing::Graze ? "graze" : (A.State == Doing::Bite ? "attack" : (A.State == Doing::Rest ? "rest" : "idle"))));
			const float Fraction = static_cast<float>(A.Speed > 0.25 ? A.Phase : FMath::Frac(Time / 4.0 + Hash01(static_cast<uint32_t>(A.Id), 8)));
			const FTransform At(FRotator(FMath::RadiansToDegrees(A.Slope), Z1Coords::YawToUE(A.Yaw), 0.0), Z1Coords::ToUE(A.X, A.Y, A.Z), FVector(A.Size));
			if (Wear(A.Id, A.Kind, A.Variant, Clip, Fraction, At)) continue;
		}
		const bool bNew = !Figures.Contains(A.Id);
		FZ1WildFigure* F = Figure(A.Id, A.Kind, A.Variant, Far < 24 * Size);
		if (!F) continue;
		// far off, every other frame is plenty
		if (!bNew && Far > 55 * Size && (Frames + static_cast<uint32>(A.Id)) % 2 != 0) continue;
		Pose(A, Time, P);
		for (int32 K = 0; K < PIECES; ++K) F->Parts[K]->SetWorldTransform(Transform(P[K].At));
	}
	for (const auto& Pair : Traces)
	{
		const FZ1WildTrace& T = Pair.Value;
		if (T.Kind != TEXT("carcass")) continue;
		const Beast Kind = static_cast<Beast>(T.Which);
		const double Far = FVector::Dist(Eye, T.Pos);
		if (Far > 120 * SizeOf(Kind)) continue;
		const FTransform At(FRotator(0.0, Z1Coords::YawToUE(T.Yaw), 0.0), Z1Coords::ToUE(T.Pos));
		if (Wear(-T.Id - 1, Kind, 1, "dead", 1.f, At)) continue;
		FZ1WildFigure* F = Figure(-T.Id - 1, Kind, 1, Far < 24 * SizeOf(Kind));
		const int32 State = T.Left <= 0 ? 1 : 0;
		if (!F || F->Settled == State) continue;
		F->Settled = State;
		PoseDead(Kind, T.Pos.X, Drawn(T.Pos.X, T.Pos.Z), T.Pos.Z, T.Yaw, 1, State == 1, P);
		for (int32 K = 0; K < PIECES; ++K) F->Parts[K]->SetWorldTransform(Transform(P[K].At));
	}
	Retire(false);
}

void AZ1WildModule::DrawBlood()
{
	const UZ1GameSubsystem* Game = GameState();
	for (const auto& Pair : Traces)
	{
		const FZ1WildTrace& T = Pair.Value;
		const bool bPrint = T.Kind == TEXT("track");
		if (!bPrint && T.Kind != TEXT("blood")) continue;
		// on the drawn ground, tilted with it, and on top of a road's own ribbon where there is one
		const int32 Cell = GameState()->Rules().GroundCell(T.Pos.X, T.Pos.Z);
		const double Lift = Game->Data().Surface.IsValidIndex(Cell) && Game->Data().Surface[Cell] != 0 ? RoadLift : 0.015;
		const double S = 0.5, Fx = FMath::Sin(T.Yaw) * S, Fz = FMath::Cos(T.Yaw) * S;
		const double Along = Drawn(T.Pos.X + Fx, T.Pos.Z + Fz) - Drawn(T.Pos.X - Fx, T.Pos.Z - Fz), Across = Drawn(T.Pos.X + Fz, T.Pos.Z - Fx) - Drawn(T.Pos.X - Fz, T.Pos.Z + Fx);
		Put(bPrint ? KeyOf(FamilyBlood, 1 + T.Which, 0, 0, 0) : KeyOf(FamilyBlood, 0, T.Id % 2, 0, 0), Turned(FMath::DegreesToRadians(Z1Coords::YawToUE(T.Yaw)), FMath::Atan2(Along, 2 * S), -FMath::Atan2(Across, 2 * S),
			{T.Pos.X * Z1Coords::CM, T.Pos.Z * Z1Coords::CM, (Drawn(T.Pos.X, T.Pos.Z) + Lift) * Z1Coords::CM}, FMath::Clamp(T.Size, 0.2, 2.5)));
	}
}

void AZ1WildModule::DrawBirds(const FVector& Eye)
{
	const double Time = Now();
	const Height Land = [this](double X, double Z) { return Drawn(X, Z); };
	for (const auto& Pair : Flocks.All)
	{
		const Birds& B = Pair.second;
		const V3 M = Middle(B, Time);
		const double Far = FVector::Dist(Eye, FVector(M.X, M.Y, M.Z)), Big = B.Kind == Bird::Starling ? 0.5 : 1.0;
		const bool bAloft = B.State == Flock::Fly || B.State == Flock::Circle;
		if (Far > (bAloft ? 380 * FMath::Max(0.6, Big) : 130 * FMath::Max(0.6, Big))) continue;
		const int32 Lod = Far < 22 * Big ? 0 : (Far < 70 * Big ? 1 : 2), Kind = static_cast<int32>(B.Kind);
		const V3 J = WingJoint(B.Kind);
		for (int32 I = 0; I < B.Count; ++I)
		{
			const Wing W = PoseBird(B, I, Time, Land);
			if (W.Folded) { Put(KeyOf(FamilyBird, Kind, 0, static_cast<int32>(BirdPart::Folded), Lod), W.At); continue; }
			Put(KeyOf(FamilyBird, Kind, 0, static_cast<int32>(BirdPart::Body), Lod), W.At);
			Put(KeyOf(FamilyBird, Kind, 0, static_cast<int32>(BirdPart::LeftWing), Lod), W.At * Turned(0, 0, -W.Beat, J));
			Put(KeyOf(FamilyBird, Kind, 0, static_cast<int32>(BirdPart::RightWing), Lod), W.At * Turned(0, 0, W.Beat, {J.X, -J.Y, J.Z}));
		}
	}
}

void AZ1WildModule::DrawMotes(const FVector& Me)
{
	const double Time = Now();
	const auto Show = [&](Mote Kind, int32 Count, double Reach)
	{
		for (int32 I = 0; I < Count; ++I)
		{
			const Drift D = Wander(Kind, I, Me.X, Me.Z, Reach, Time);
			const double Y = Ground(D.X, D.Z) + D.Up, Yaw = FMath::DegreesToRadians(Z1Coords::YawToUE(D.Yaw));
			const V3 At{D.X * Z1Coords::CM, D.Z * Z1Coords::CM, Y * Z1Coords::CM};
			if (Kind == Mote::Firefly) { if (D.Beat > 0.02) Put(KeyOf(FamilyMote, static_cast<int32>(Kind), 0, 0, 0), Turned(Yaw, 0, 0, At, 0.4 + 0.9 * D.Beat)); continue; }
			// two wings; turning one right over about its hinge makes the other, since the wing is a flat sheet
			for (const double Side : {1.0, -1.0}) Put(KeyOf(FamilyMote, static_cast<int32>(Kind), 0, 0, 0), Turned(Yaw, 0, 0, At) * Turned(0, 0, Side > 0 ? -D.Beat : UE_DOUBLE_PI + D.Beat));
		}
	};
	Show(Mote::Firefly, static_cast<int32>(46 * Fireflies(Place)), 17);
	Show(Mote::Butterfly, static_cast<int32>(9 * Butterflies(Place)), 14);
	int32 Clouds = 0;
	for (const auto& Pair : Traces)   // flies on what has been lying there
	{
		const FZ1WildTrace& T = Pair.Value;
		if (T.Kind != TEXT("carcass") || T.Which == 5 || FVector::DistSquared(Me, T.Pos) > 144 || Place.Rain > 0.2 || ++Clouds > 3) continue;
		for (int32 I = 0; I < 14; ++I)
		{
			const Drift D = Wander(Mote::Fly, I + T.Id * 20, T.Pos.X, T.Pos.Z, 0.6, Time);
			Put(KeyOf(FamilyMote, static_cast<int32>(Mote::Fly), 0, 0, 0), Turned(FMath::DegreesToRadians(Z1Coords::YawToUE(D.Yaw)), 0, 0, {D.X * Z1Coords::CM, D.Z * Z1Coords::CM, (T.Pos.Y + D.Up) * Z1Coords::CM}));
		}
	}
}

// ---------------------------------------------------------------------------------------------- the place about you

void AZ1WildModule::LookAround(const FVector& Me)
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game || !Game->IsWorldLoaded()) return;
	const z1::World& Map = Game->Rules();
	Place.X = Me.X; Place.Y = Me.Y; Place.Z = Me.Z;
	Place.Hour = Game->Hour;
	const z1::sky::Conditions Sky = z1::sky::At(Map.Seed, Game->Day, Game->Hour);
	Place.Rain = Sky.Rain; Place.Wind = Sky.Wind; Place.Fog = Sky.Fog; Place.Wet = Sky.Wet;
	const int32 Node = Map.NodeAt(Me.X, Me.Z, Me.Y);
	Place.Indoors = Node >= 0 && Node < static_cast<int32>(Map.BOf.size()) && Map.BOf[Node] >= 0;
	Place.Site.clear();
	for (const FZ1Site& Around : Game->Data().Sites)
		if (FMath::Square(Around.Pos.X - Me.X) + FMath::Square(Around.Pos.Z - Me.Z) < FMath::Square(Around.Radius + 10)) Place.Site = TCHAR_TO_UTF8(*Around.Kind);
	int32 Water = 0, Paved = 0, Built = 0, All = 0;
	for (int32 I = 0; I < 40; ++I)   // a spiral of points out to 40 m
	{
		const double R = 40 * FMath::Sqrt((I + 0.5) / 40), A = I * 2.399963;
		const int32 Cell = Map.GroundCell(Me.X + FMath::Cos(A) * R, Me.Z + FMath::Sin(A) * R);
		if (Cell < 0 || Cell >= static_cast<int32>(Map.Flags.size())) continue;
		++All;
		if (Map.Flags[Cell] & z1::Nf::WATER) ++Water;
		if (Map.BOf[Cell] >= 0) ++Built;
		const uint8 Under = Game->Data().Surface.IsValidIndex(Cell) ? Game->Data().Surface[Cell] : 0;
		if (Under == 1 || Under == 2 || Under == 4) ++Paved;
	}
	const double Share = 1.0 / FMath::Max(1, All);
	Place.Water = Water * Share; Place.Paved = Paved * Share; Place.Built = Built * Share;
	int32 Trees = 0;
	for (const z1::Tree& T : Map.Trees) if (!T.Felled && FMath::Abs(T.X - Me.X) < 30 && FMath::Abs(T.Z - Me.Z) < 30) ++Trees;
	Place.Trees = FMath::Min(1.0, Trees / 36.0);
	double Danger = 0;
	for (const int32 Id : Hunting)
		if (const FVector2D* At = Dead.Find(Id)) Danger += FMath::Max(0.0, 1 - FVector2D::Distance(*At, FVector2D(Me.X, Me.Z)) / 45) * 0.35;
	Place.Danger = FMath::Min(1.0, Danger);
}

void AZ1WildModule::Listen(const FVector& Me)
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game) return;
	std::vector<std::pair<double, double>> Crowd;
	const auto Add = [&](double X, double Z) { if (FMath::Abs(X - Me.X) < 60 && FMath::Abs(Z - Me.Z) < 60) Crowd.push_back({X, Z}); };
	for (const auto& Pair : Dead) Add(Pair.Value.X, Pair.Value.Y);
	for (const auto& Pair : People) Add(Pair.Value.X, Pair.Value.Y);
	for (const auto& Pair : Herd.All()) if (FrameOf(Pair.second.Kind).Stand > 25) Add(Pair.second.X, Pair.second.Z);
	std::vector<Voice> Voices;
	Air.Listen(Place, Crowd, Now(), Voices);
	for (const Voice& V : Voices) Game->OnLocalSound.Broadcast(UTF8_TO_TCHAR(V.Name.c_str()), FVector(V.X, V.Y, V.Z));

	if ((BuzzTimer -= 0.25) <= 0 && Place.Rain < 0.2)
	{
		for (const auto& Pair : Traces)
		{
			const FZ1WildTrace& T = Pair.Value;
			if (T.Kind != TEXT("carcass") || FVector::DistSquared(Me, T.Pos) > 36) continue;
			BuzzTimer = 2.2;
			Game->OnLocalSound.Broadcast(TEXT("fly_buzz"), T.Pos + FVector(0, 0.3, 0));
			break;
		}
	}
}

// ---------------------------------------------------------------------------------------------- every frame

void AZ1WildModule::Demo()
{
	const bool bOn = CVarZ1WildDemo.GetValueOnGameThread() != 0;
	if (!bOn)
	{
		if (DemoStart > 0) { DemoHerd.Clear(); Flocks.Gone(-1); DemoStart = 0; }
		return;
	}
	UZ1GameSubsystem* Game = GameState();
	const double Time = Now();
	if (DemoStart <= 0) { DemoStart = Time; DemoTimer = 0; }
	if (!Game || Time < DemoTimer) return;
	DemoTimer = Time + 0.2;
	static FVector Centre;
	if (Time - DemoStart < 0.05)
	{
		const FVector Me = Game->ViewerGamePos();
		FVector Dir(0, 0, 1), Start;
		if (Game->LocalPlayer.IsValid()) Game->LocalPlayer->GetViewRay(Start, Dir);
		const FVector2D Ahead = FVector2D(Dir.X, Dir.Z).GetSafeNormal();
		Centre = Me + FVector(Ahead.X, 0, Ahead.Y) * 14;
	}
	std::vector<int32_t> List;
	for (int32 K = 0; K < 6; ++K)
	{
		// ten seconds walking round, ten running, then standing in each other way
		const double T = Time - DemoStart, R = 2.5 + K * 1.5, Beat = FMath::Fmod(T + K * 3.0, 50.0);
		const double Size = FrameOf(static_cast<Beast>(K)).Stand / 80, Speed = Beat < 10 ? 1.3 * FMath::Max(0.6, Size) : (Beat < 20 ? 7.0 * FMath::Max(0.6, Size) : 0.0);
		const double Turned2 = (FMath::Min(Beat, 10.0) * 1.3 + FMath::Clamp(Beat - 10, 0.0, 10.0) * 7.0) * FMath::Max(0.6, Size) / R + K * 1.05;
		const int32 State = Beat < 10 ? 1 : (Beat < 20 ? 3 : (Beat < 28 ? 0 : (Beat < 35 ? 2 : (Beat < 42 ? 4 : 5))));
		for (const double V : {static_cast<double>(1000000 + K), static_cast<double>(K), (Centre.X + FMath::Cos(Turned2) * R) * 10, (Centre.Z + FMath::Sin(Turned2) * R) * 10,
			FMath::Atan2(-FMath::Sin(Turned2), FMath::Cos(Turned2)) * 100, static_cast<double>(State), Speed * 10}) List.push_back(static_cast<int32_t>(FMath::RoundToInt32(V)));
	}
	DemoHerd.Hear(List, Time);
	// a flock that feeds, then goes up and round to the other side
	const double Beat = FMath::Fmod(Time - DemoStart, 24.0);
	const auto Known = Flocks.All.find(-1);
	const bool bFlying = Beat > 12 && Beat < 19;
	if (Known == Flocks.All.end() || (Known->second.State == Flock::Fly) != bFlying)
	{
		const bool bThere = FMath::Fmod(Time - DemoStart, 48.0) > 19 && FMath::Fmod(Time - DemoStart, 48.0) < 43;
		const double Side = 22;
		Birds B;
		B.Id = -1; B.Kind = Bird::Crow; B.Count = 9; B.State = bFlying ? Flock::Fly : Flock::Feed; B.To = Flock::Feed; B.R = 3; B.Start = Time; B.Seconds = 7; B.Up = true;
		const bool bGoing = bFlying ? !bThere : bThere;
		B.X = Centre.X + (bGoing ? Side : -Side); B.Z = Centre.Z + 6; B.Y = Ground(B.X, B.Z);
		B.X0 = Centre.X - (bGoing ? Side : -Side); B.Z0 = B.Z; B.Y0 = Ground(B.X0, B.Z0);
		Flocks.Set(B);
	}
}

void AZ1WildModule::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UZ1GameSubsystem* Game = GameState();
	if (!Game || !Game->IsWorldLoaded()) return;
	const FVector Me = Game->ViewerGamePos();
	const double Time = Now();
	if (WorkId != 0 && (Time - WorkStart > WorkSeconds || FVector::DistSquared(Me, WorkFrom) > 2.25)) WorkId = 0;

	if ((LookTimer -= DeltaSeconds) <= 0) { LookTimer = 1.0; LookAround(Me); }
	if ((ListenTimer -= DeltaSeconds) <= 0) { ListenTimer = 0.25; Listen(Me); }

	++Frames;
	Unpack();
	const Height Land = [this](double X, double Z) { return Drawn(X, Z); };
	Demo();
	Herd.Update(Time, DeltaSeconds, Land);
	DemoHerd.Update(Time, DeltaSeconds, Land);
	for (z1::wild::Herd* Which : {&Herd, &DemoHerd})
	{
		int32 Heard = 0;
		for (const Footfall& F : Which->Footfalls)
		{
			// a pack or a herd at full tilt: enough of them to hear it, not every foot
			if (F.Speed < 2.5 || FVector::DistSquared(Me, FVector(F.X, F.Y, F.Z)) > 900 || ++Heard > 3) continue;
			Game->OnLocalSound.Broadcast(F.Kind == Beast::Deer || F.Kind == Beast::Boar ? TEXT("hoof") : TEXT("paw"), FVector(F.X, F.Y, F.Z));
		}
		Which->Footfalls.clear();
	}

	const bool bDraw = CVarZ1Wild.GetValueOnGameThread() != 0;
	for (const auto& Pair : Scenes) if (Pair.Value && Pair.Value->IsVisible() != bDraw) Pair.Value->SetVisibility(bDraw);
	if (bDraw)
	{
		DrawBeasts(Me);
		if (bBloodDirty && Shape(KeyOf(FamilyBlood, 0, 0, 0, 0)) && Shape(KeyOf(FamilyBlood, 0, 1, 0, 0)) && Shape(KeyOf(FamilyBlood, static_cast<int32>(Print::Count), 0, 0, 0)))
		{
			bBloodDirty = false;
			DrawBlood();
			Flush(FamilyBlood);
		}
		// sitting birds shift about now and then; only flying ones, or ones beside you, need every frame
		double Wait = 0.15;
		for (const auto& Pair : Flocks.All)
		{
			const Birds& B = Pair.second;
			const V3 M = Middle(B, Time);
			const double Far = FVector::Dist(Me, FVector(M.X, M.Y, M.Z));
			if (Far < 25 || ((B.State == Flock::Fly || B.State == Flock::Circle) && Far < 380)) Wait = Far < 120 ? 0.0 : FMath::Min(Wait, 0.034);
			if (Wait <= 0) break;
		}
		if ((BirdTimer += DeltaSeconds) >= Wait)
		{
			BirdTimer = 0;
			DrawBirds(Me);
			Flush(FamilyBird);
		}
		DrawMotes(Me);
		Flush(FamilyMote);
	}
	else if (bDrawn)
	{
		Retire(true);
		for (const int32 Family : {FamilyBird, FamilyMote, FamilyBlood}) Flush(Family);
		bBloodDirty = true;
	}
	bDrawn = bDraw;
}
