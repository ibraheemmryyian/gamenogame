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
	enum EFamily : int32 { FamilyBeast, FamilyBird, FamilyBlood, FamilyMote };
	int32 KeyOf(int32 Family, int32 Kind, int32 Variant, int32 Which, int32 Lod) { return (((Family * 8 + Kind) * 2 + Variant) * 8 + Which) * 4 + Lod; }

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

void AZ1WildModule::InitModule(UZ1GameSubsystem& Game)
{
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
	else if (T.Kind == TEXT("scene"))
	{
		T.Which = INDEX_NONE;
		for (int32 I = 0; I < 6; ++I) if (K == SceneIds[I]) { T.Which = I; T.Name = SceneWords[I]; }
		if (T.Which == INDEX_NONE) return;
		if (!Scenes.Contains(T.Id))
		{
			TObjectPtr<UStaticMesh>& Mesh = SceneMeshes.FindOrAdd(T.Which);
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
	else if (T.Kind != TEXT("blood")) return;
	Traces.Add(T.Id, T);
}

void AZ1WildModule::DropTrace(int32 Id)
{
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
		if (T.Kind == TEXT("blood") || (T.Kind == TEXT("carcass") && T.Left <= 0)) continue;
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

UInstancedStaticMeshComponent* AZ1WildModule::Shape(int32 Key)
{
	if (const TObjectPtr<UInstancedStaticMeshComponent>* Found = Shapes.Find(Key)) return *Found;
	const int32 Lod = Key % 4, Which = Key / 4 % 8, Variant = Key / 32 % 2, Kind = Key / 64 % 8, Family = Key / 512;
	z1::wild::Mesh Made;
	FLinearColor Flat(0.1f, 0.08f, 0.06f);   // only seen before the materials have been made
	bool bShadow = Lod < 2;
	switch (Family)
	{
	case FamilyBeast: Made = BeastPart(static_cast<Beast>(Kind), static_cast<Part>(Which), Variant, Lod); break;
	case FamilyBird: Made = BirdShape(static_cast<Bird>(Kind), static_cast<BirdPart>(Which), Lod); Flat = FLinearColor(0.03f, 0.03f, 0.035f); bShadow = Lod == 0; break;
	case FamilyBlood: Made = BloodShape(Variant); Flat = FLinearColor(0.06f, 0.004f, 0.003f); bShadow = false; break;
	default: Made = MoteShape(static_cast<Mote>(Kind)); Flat = FLinearColor(0.5f, 0.4f, 0.1f); bShadow = false; break;
	}
	TArray<z1::wild::Mesh> Levels;
	Levels.Add(MoveTemp(Made));
	UInstancedStaticMeshComponent* Comp = Z1Art::Instances(this, Z1WildMeshes::Make(Levels), Flat, false, bShadow);
	if (Look) Comp->SetMaterial(0, Look);
	Shapes.Add(Key, Comp);
	return Comp;
}

void AZ1WildModule::Put(int32 Key, const Axes& At) { Batches.FindOrAdd(Key).At.Add(Transform(At)); }

void AZ1WildModule::Flush()
{
	for (auto& Pair : Batches)
	{
		TArray<FTransform>& At = Pair.Value.At;
		const int32 Used = At.Num();
		const TObjectPtr<UInstancedStaticMeshComponent>* Found = Shapes.Find(Pair.Key);
		if (Used == 0 && !Found) continue;
		UInstancedStaticMeshComponent* Comp = Found ? Found->Get() : Shape(Pair.Key);
		if (Used == 0)
		{
			if (Comp->IsVisible()) Comp->SetVisibility(false);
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
	const auto Level = [&Eye](Beast Kind, double X, double Y, double Z)
	{
		const double Far = FVector::Dist(Eye, FVector(X, Y, Z)) / FMath::Max(0.3, FrameOf(Kind).Stand / 80);
		return Far < 20 ? 0 : (Far < 65 ? 1 : 2);
	};
	Piece P[PIECES];
	for (const z1::wild::Herd* Which : {&Herd, &DemoHerd})
	{
		for (const auto& Pair : Which->All())
		{
			const Animal& A = Pair.second;
			const double Stand = FrameOf(A.Kind).Stand / 80;
			const char* Clip = A.Speed > 2.6 * Stand ? "run" : (A.Speed > 0.25 ? "walk" : (A.State == Doing::Graze ? "graze" : (A.State == Doing::Bite ? "attack" : (A.State == Doing::Rest ? "rest" : "idle"))));
			const float Fraction = static_cast<float>(A.Speed > 0.25 ? A.Phase : FMath::Frac(Time / 4.0 + Hash01(static_cast<uint32_t>(A.Id), 8)));
			const FTransform At(FRotator(FMath::RadiansToDegrees(A.Slope), Z1Coords::YawToUE(A.Yaw), 0.0), Z1Coords::ToUE(A.X, A.Y, A.Z), FVector(A.Size));
			if (Wear(A.Id, A.Kind, A.Variant, Clip, Fraction, At)) continue;
			const int32 Lod = Level(A.Kind, A.X, A.Y, A.Z);
			Pose(A, Time, P);
			for (const Piece& Q : P) Put(KeyOf(FamilyBeast, static_cast<int32>(A.Kind), A.Variant, static_cast<int32>(Q.What), Lod), Q.At);
		}
	}
	for (const auto& Pair : Traces)
	{
		const FZ1WildTrace& T = Pair.Value;
		if (T.Kind == TEXT("blood"))
		{
			const double S = 0.5, Fx = FMath::Sin(T.Yaw) * S, Fz = FMath::Cos(T.Yaw) * S;
			const double Along = Ground(T.Pos.X + Fx, T.Pos.Z + Fz) - Ground(T.Pos.X - Fx, T.Pos.Z - Fz), Across = Ground(T.Pos.X + Fz, T.Pos.Z - Fx) - Ground(T.Pos.X - Fz, T.Pos.Z + Fx);
			Put(KeyOf(FamilyBlood, 0, T.Id % 2, 0, 0), Turned(FMath::DegreesToRadians(Z1Coords::YawToUE(T.Yaw)), FMath::Atan2(Along, 2 * S), -FMath::Atan2(Across, 2 * S),
				{T.Pos.X * Z1Coords::CM, T.Pos.Z * Z1Coords::CM, T.Pos.Y * Z1Coords::CM + 1.0}, FMath::Clamp(T.Size, 0.2, 2.5)));
		}
		else if (T.Kind == TEXT("carcass"))
		{
			const Beast Kind = static_cast<Beast>(T.Which);
			const FTransform At(FRotator(0.0, Z1Coords::YawToUE(T.Yaw), 0.0), Z1Coords::ToUE(T.Pos));
			if (Wear(-T.Id - 1, Kind, 1, "dead", 1.f, At)) continue;
			PoseDead(Kind, T.Pos.X, T.Pos.Y, T.Pos.Z, T.Yaw, 1, T.Left <= 0, P);
			const int32 Lod = Level(Kind, T.Pos.X, T.Pos.Y, T.Pos.Z);
			for (const Piece& Q : P) Put(KeyOf(FamilyBeast, T.Which, 1, static_cast<int32>(Q.What), Lod), Q.At);
		}
	}
	for (auto It = Bodies.CreateIterator(); It; ++It)
	{
		if (Worn.Contains(It.Key())) continue;
		if (It.Value().Component) It.Value().Component->DestroyComponent();
		It.RemoveCurrent();
	}
}

void AZ1WildModule::DrawBirds(const FVector& Eye)
{
	const double Time = Now();
	const Height Land = [this](double X, double Z) { return Ground(X, Z); };
	for (const auto& Pair : Flocks.All)
	{
		const Birds& B = Pair.second;
		const V3 M = Middle(B, Time);
		const double Far = FVector::Dist(Eye, FVector(M.X, M.Y, M.Z)), Big = B.Kind == Bird::Starling ? 0.5 : 1.0;
		const bool bAloft = B.State == Flock::Fly || B.State == Flock::Circle;
		if (Far > (bAloft ? 480 : 170 * FMath::Max(0.6, Big))) continue;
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

	const Height Land = [this](double X, double Z) { return Ground(X, Z); };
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
		DrawBirds(Me);
		DrawMotes(Me);
	}
	Flush();
}
