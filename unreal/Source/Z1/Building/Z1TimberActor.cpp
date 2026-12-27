#include "Building/Z1TimberActor.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Core/Z1PlayerPawnBase.h"
#include "Net/Z1NetSubsystem.h"
#include "Z1Protocol.h"
#include "Z1Constants.h"
#include "Components/InputComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

using namespace Z1Build;

namespace
{
	/** a shape 100 cm on a side, stretched from A to B (game metres); Side = the flat face's up, when it has one */
	FTransform Span(const z1::Vec3& A, const z1::Vec3& B, double Wide, double Thick, const z1::Vec3* Side = nullptr)
	{
		const FVector U0 = Z1Coords::ToUE(A.x, A.y, A.z), U1 = Z1Coords::ToUE(B.x, B.y, B.z);
		const FVector Along = U1 - U0;
		const FQuat Rot = Side
			? FRotationMatrix::MakeFromZY(Along.GetSafeNormal(), Z1Coords::DirToUE(ToGameVec(*Side)).GetSafeNormal()).ToQuat()
			: FRotationMatrix::MakeFromZ(Along.GetSafeNormal()).ToQuat();
		return FTransform(Rot, (U0 + U1) * 0.5, FVector(Wide, Thick, Along.Size() / 100.0));
	}

	z1::Piece ReadPiece(const TSharedPtr<FJsonObject>& O)
	{
		z1::Piece P;
		P.id = static_cast<int>(JNum(O, TEXT("id")));
		P.k = z1::WoodFromName(Std(JText(O, TEXT("k"))));
		P.q = static_cast<int>(JNum(O, TEXT("q"), 4));
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (O->TryGetArrayField(TEXT("a"), A)) P.a = Vec(*A);
		if (O->TryGetArrayField(TEXT("b"), A)) P.b = Vec(*A);
		if (O->TryGetArrayField(TEXT("u"), A)) { P.u = Vec(*A); P.hasU = true; }
		P.hp = JNum(O, TEXT("hp"));
		P.sp = JFlag(O, TEXT("sp"));
		P.h = JNum(O, TEXT("h"));
		P.open = JFlag(O, TEXT("open"));
		P.own = static_cast<int>(JNum(O, TEXT("own")));
		P.cr = static_cast<int>(JNum(O, TEXT("cr")));
		return P;
	}

	z1::Loose ReadLoose(const TSharedPtr<FJsonObject>& O)
	{
		z1::Loose L;
		L.id = static_cast<int>(JNum(O, TEXT("id")));
		L.k = z1::WoodFromName(Std(JText(O, TEXT("k"))));
		L.q = static_cast<int>(JNum(O, TEXT("q"), 4));
		L.x = JNum(O, TEXT("x")); L.y = JNum(O, TEXT("y")); L.z = JNum(O, TEXT("z"));
		L.yaw = JNum(O, TEXT("yaw")); L.pit = JNum(O, TEXT("pit"));
		L.sp = JFlag(O, TEXT("sp"));
		return L;
	}

	const TCHAR* CutWords(const z1::Cut& C, const int32 Quarters)
	{
		if (C.m == 's') return TEXT("Split it into planks");
		if (C.m == 'k') return TEXT("Sharpen it");
		return Quarters == 4 && C.at == 2 ? TEXT("Cut it in half") : TEXT("Cut a length off");
	}
}

void AZ1TimberActor::InitModule(UZ1GameSubsystem& Game)
{
	if (!Game.IsWorldLoaded()) return;
	Timber = std::make_unique<z1::Timber>(Game.Rules());
	for (const FZ1Site& Site : Game.Data().Sites)
	{
		if (Site.Id == TEXT("haven")) Timber->SetKeepClear({Site.Pos.X + z1::MAP_HALF, Site.Pos.Z + z1::MAP_HALF, Site.Radius});
	}

	const FLinearColor Bark(0.10f, 0.055f, 0.025f), Cut_(0.36f, 0.22f, 0.10f);
	Logs = Z1Art::Instances(this, Z1Art::Cylinder(), Bark);
	Planks = Z1Art::Instances(this, Z1Art::Cube(), Cut_);
	Doors = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.22f, 0.13f, 0.06f));
	Spikes = Z1Art::Instances(this, Z1Art::Cone(), Cut_);
	Carried = Z1Art::Instances(this, Z1Art::Cylinder(), Bark, false, false);
	MovingLogs = Z1Art::Instances(this, Z1Art::Cylinder(), Bark);
	MovingPlanks = Z1Art::Instances(this, Z1Art::Cube(), Cut_);
	GhostGood = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.15f, 0.5f, 0.15f), false, false);
	GhostBad = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.6f, 0.05f, 0.03f), false, false);

	Game.OnMessage.AddUObject(this, &AZ1TimberActor::HandleMessage);
	Game.OnWorldReset.AddUObject(this, &AZ1TimberActor::HandleReset);
	Game.Net()->OnZombies.AddUObject(this, &AZ1TimberActor::HandleZombies);
}

void AZ1TimberActor::EndPlay(const EEndPlayReason::Type Reason)
{
	// the yard unhooks itself from the map, which may not outlive this actor's garbage collection
	Timber.reset();
	Super::EndPlay(Reason);
}

void AZ1TimberActor::HandleReset()
{
	// a new welcome: the whole yard follows in a "timber" message
	if (Timber) Timber->Clear();
	Loose.clear();
	Mine.clear();
	Plan.reset();
	MovingPieces.Reset();
	MovingLoose.Reset();
	bDirty = true;
}

void AZ1TimberActor::HandleZombies(const z1::ZombieSnapshot& Snapshot)
{
	if (Snapshot.Full) Dead.Reset();
	for (const z1::ZombieRec& R : Snapshot.List) Dead.Add(R.Id, {FVector(R.X, R.Y, R.Z), R.State});
}

void AZ1TimberActor::HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message)
{
	if (!Timber) return;
	UZ1GameSubsystem* Game_ = GameState();
	if (Type == TEXT("timber")) Apply(Message);
	else if (Type == TEXT("tcutfx") && Game_ && static_cast<int32>(JNum(Message, TEXT("by"), -1)) != Game_->MyId)
	{ // our own blow is heard when the axe gets there, from the server's "sound" message
		Game_->OnLocalSound.Broadcast(TEXT("chop"), FVector(JNum(Message, TEXT("x")), JNum(Message, TEXT("y")), JNum(Message, TEXT("z"))));
	}
}

void AZ1TimberActor::Apply(const TSharedPtr<FJsonObject>& M)
{
	UZ1GameSubsystem* State = GameState();
	if (!State) return;
	if (JFlag(M, TEXT("full"))) HandleReset();
	else Animate(M); // before anything changes: it needs where the wood was
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (M->TryGetArrayField(TEXT("gone"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List) Timber->Remove(static_cast<int>(V->AsNumber()));
	}
	if (M->TryGetArrayField(TEXT("lgone"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List) Loose.erase(static_cast<int>(V->AsNumber()));
	}
	const bool bPlaced = JText(M, TEXT("why")) == TEXT("place");
	if (M->TryGetArrayField(TEXT("pieces"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const z1::Piece P = ReadPiece(V->AsObject());
			Timber->Insert(P);
			if (bPlaced) State->OnLocalSound.Broadcast(TEXT("place"), ToGameVec(P.a));
		}
	}
	if (M->TryGetArrayField(TEXT("loose"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const z1::Loose L = ReadLoose(V->AsObject());
			Loose[L.id] = L;
		}
	}
	const TSharedPtr<FJsonObject>* Carry = nullptr;
	if (M->TryGetObjectField(TEXT("carry"), Carry))
	{
		const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
		if ((*Carry)->TryGetArrayField(FString::FromInt(State->MyId), Items))
		{
			Mine.clear();
			for (const TSharedPtr<FJsonValue>& V : *Items)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				Mine.push_back({z1::WoodFromName(Std(JText(O, TEXT("k")))), static_cast<int>(JNum(O, TEXT("q"), 4)), JFlag(O, TEXT("sp"))});
			}
			if (Mine.empty()) Plan.reset();
			else if (Mine.back().k == z1::Wood::Plank) bStand = false;
		}
	}
	if (M->TryGetArrayField(TEXT("hp"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TArray<TSharedPtr<FJsonValue>>& Pair = V->AsArray();
			if (Pair.Num() == 2)
			{
				if (z1::Piece* P = Timber->Find(static_cast<int>(Pair[0]->AsNumber()))) P->hp = Pair[1]->AsNumber();
			}
		}
	}
	bDirty = true;
	Tick_ = 0;
}

bool AZ1TimberActor::Aim(FZ1Aim& Out) const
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

/** along the crosshair, starting level with the eyes */
static z1::Vec3 RayStart(const FZ1Aim& A)
{
	return Z1Build::ToRules(A.Camera + A.Dir * FVector::Dist(A.Camera, A.Eye));
}

bool AZ1TimberActor::EnemyNear(const FZ1Aim& A) const
{
	const double S = FMath::Sin(A.Yaw), C = FMath::Cos(A.Yaw);
	for (const auto& Pair : Dead)
	{
		if (Pair.Value.State == z1::Zs::DEAD || FMath::Abs(Pair.Value.At.Y - A.Feet.Y) > 1.6) continue;
		const double X = Pair.Value.At.X - A.Feet.X, Z = Pair.Value.At.Z - A.Feet.Z, D = FMath::Sqrt(X * X + Z * Z);
		if (D < 2.4 && (D < 0.6 || (X * S + Z * C) / D > 0.55)) return true;
	}
	return false;
}

int32 AZ1TimberActor::HeldSlot() const
{
	UZ1GameSubsystem* State = GameState();
	return State ? static_cast<int32>(JNum(State->You, TEXT("slot"), -1)) : -1;
}

bool AZ1TimberActor::HoldingChop() const
{
	UZ1GameSubsystem* State = GameState();
	if (!State || !State->LocalPlayer.IsValid()) return false;
	const TSharedPtr<FJsonObject> Item = State->Item(State->LocalPlayer->GetHeldItem());
	return Item.IsValid() && JFlag(Item, TEXT("chop"));
}

bool AZ1TimberActor::GetTarget(const FZ1Aim& A, FZ1Target& Out, bool& bCutting)
{
	bCutting = false;
	Cut.reset();
	CutId = 0;
	TargetPiece = 0;
	bCutHasChoices = false;
	UZ1GameSubsystem* State = GameState();
	if (!Timber || !State) return false;
	constexpr double Arm = 3.0;
	const bool bBusy = IsCarrying();
	const z1::Vec3 O = RayStart(A), Dir = Z1Build::ToRules(A.Dir);
	const z1::Vec3 Low{A.Feet.X, A.Feet.Y + 0.7, A.Feet.Z}, High{A.Feet.X, A.Feet.Y + 1.6, A.Feet.Z};

	std::vector<z1::Loose> Near;
	for (const auto& Pair : Loose)
	{
		if (FMath::Abs(Pair.second.x - A.Feet.X) < 5 && FMath::Abs(Pair.second.z - A.Feet.Z) < 5) Near.push_back(Pair.second);
	}
	const auto Hit = Timber->Hit(O, z1::Add(O, Dir, 5));
	const auto Lo = z1::HitLoose(Near, O, Dir, 5);
	z1::Piece* P = nullptr;
	const z1::Loose* L = nullptr;
	double S = 0;
	if (Hit && (!Lo || Hit->f < Lo->f))
	{
		if (z1::SegSeg(Hit->p->a, Hit->p->b, Low, High).d < Arm) { P = Hit->p; S = Hit->s; }
	}
	else if (Lo)
	{
		const auto Ends = z1::LooseEnds(*Lo->l);
		if (z1::SegSeg(Ends[0], Ends[1], Low, High).d < Arm) { L = Lo->l; S = Lo->s; }
	}
	// arms full: only a door, or one more of the same
	auto Fits = [this](z1::Wood K) { return Mine.empty() || (Mine.front().k == K && static_cast<int>(Mine.size()) < (K == z1::Wood::Plank ? 8 : 2)); };
	if (bBusy && P && P->k != z1::Wood::Door) P = nullptr;
	if (bBusy && L && !Fits(L->k)) L = nullptr;
	const bool bAxe = HoldingChop();
	if (!P && !L)
	{
		// the crosshair slides past a log at your feet: take the nearest one in front
		double Best = 0.55;
		for (const z1::Loose& Q : Near)
		{
			const auto Ends = z1::LooseEnds(Q);
			const z1::SegHit C = z1::SegSeg(Ends[0], Ends[1], O, z1::Add(O, Dir, 4));
			if (C.d < Best && FMath::Sqrt(FMath::Square(C.x.x - A.Feet.X) + FMath::Square(C.x.z - A.Feet.Z)) < 2.3) { Best = C.d; L = &Q; S = C.s * Q.q * z1::timber::QL; }
		}
		if (L && (bAxe || (bBusy && !Fits(L->k)))) L = nullptr;
		if (!L) return false;
	}

	const int32 Id = P ? P->id : L->id;
	const z1::Wood Kind = P ? P->k : L->k;
	const int32 Quarters = P ? P->q : L->q;
	const FString Name = Kind == z1::Wood::Door ? FString(TEXT("door")) : Str(z1::SizeWord(Kind, Quarters));
	Out.Key = FString::Printf(TEXT("timber:%d"), Id);
	Out.Point = P ? (ToGameVec(P->a) + ToGameVec(P->b)) * 0.5 : FVector(L->x, L->y, L->z);
	Out.Score = 0.6;
	Out.bSight = false;
	TWeakObjectPtr<UZ1GameSubsystem> Weak = State;
	auto Say = [Weak, Id](const TCHAR* Type) { if (Weak.IsValid()) Weak->Send(Type, WithId(Id)); };

	if (bAxe && !bBusy && !EnemyNear(A))
	{
		std::optional<z1::Cut> C;
		bool bWall = false;
		if (P)
		{
			const auto Door = z1::OpeningAt(*Timber, *P, S, true);
			bWall = Door && Door->tall >= 3;
			const int32 Mode = bWall ? CutMode % 3 : 0;
			if (Mode != 0 && z1::OpeningAt(*Timber, *P, S, Mode == 1)) C = z1::Cut{static_cast<char>(Mode == 1 ? 'd' : 'w'), 0, z1::timber::BlowsOpen};
		}
		const bool bSharpen = L && Kind == z1::Wood::Log && !L->sp;
		if (!C && bSharpen && CutMode % 2) C = z1::Cut{'k', 0, z1::timber::BlowsSpike};
		if (!C)
		{
			z1::Piece Probe;
			if (P) Probe = *P;
			else { Probe.k = L->k; Probe.q = L->q; Probe.sp = L->sp; Probe.up = false; }
			const z1::Cut Made = z1::CutAt(Probe, S);
			if (Made.m) C = Made;
		}
		if (C)
		{
			Cut = C;
			CutId = Id;
			bCutHasChoices = bWall || bSharpen;
			bCutting = true;
			const TCHAR* Words = C->m == 'd' ? TEXT("Cut a doorway") : C->m == 'w' ? TEXT("Cut a window") : CutWords(*C, Quarters);
			Out.Text = FString::Printf(TEXT("%s (swing the axe)%s"), Words, bCutHasChoices ? TEXT(". Right mouse for another cut") : TEXT(""));
			Out.bCanAct = false;
			return true;
		}
	}
	if (L)
	{
		Out.Text = FString::Printf(TEXT("Shoulder the %s"), *Name);
		Out.Act = [Say]() { Say(TEXT("tpick")); };
		return true;
	}
	TargetPiece = Id;
	if (Kind == z1::Wood::Door)
	{
		Out.Text = P->open ? TEXT("Close the door") : TEXT("Open the door");
		Out.Act = [Say]() { Say(TEXT("tdoor")); };
		return true;
	}
	const double Full = Kind == z1::Wood::Log ? z1::timber::HpLog : z1::timber::HpPlank;
	const bool bHurt = P->hp < Full * 0.97;
	const FString Hurt = bHurt ? FString::Printf(TEXT(" (%d%% intact)"), FMath::Max(1, FMath::RoundToInt32(P->hp / Full * 100))) : FString();
	const TSharedPtr<FJsonObject> Item = State->LocalPlayer.IsValid() ? State->Item(State->LocalPlayer->GetHeldItem()) : nullptr;
	if (bHurt && Item.IsValid() && JFlag(Item, TEXT("build")))
	{
		Out.Text = FString::Printf(TEXT("Peg the %s tight again (swing the hammer)%s"), *Name, *Hurt);
		Out.bCanAct = false;
		return true;
	}
	Out.Text = FString::Printf(TEXT("Take back the %s%s"), *Name, *Hurt);
	Out.Hold = 0.7f;
	Out.Act = [Say]() { Say(TEXT("ttake")); };
	return true;
}

bool AZ1TimberActor::HandleMelee(const FString& Item)
{
	UZ1GameSubsystem* State = GameState();
	if (!Timber || !State) return false;
	const TSharedPtr<FJsonObject> Def = State->Item(Item);
	if (!Def.IsValid()) return false;
	FZ1Aim A;
	if (!Aim(A)) return false;
	if (JFlag(Def, TEXT("chop")))
	{
		if (!Cut || EnemyNear(A)) return false;
		TSharedPtr<FJsonObject> Body = WithId(CutId);
		const char* Mode = Cut->m == 'd' ? "door" : Cut->m == 'w' ? "window" : z1::CutName(Cut->m);
		Body->SetStringField(TEXT("m"), Str(Mode));
		Body->SetNumberField(TEXT("at"), Cut->at);
		return State->Send(TEXT("tcut"), Body);
	}
	if (JFlag(Def, TEXT("build")) && TargetPiece)
	{
		const z1::Piece* P = Timber->Find(TargetPiece);
		if (!P) return false;
		const double Full = P->k == z1::Wood::Log ? z1::timber::HpLog : P->k == z1::Wood::Plank ? z1::timber::HpPlank : z1::timber::HpDoor;
		return P->hp < Full && State->Send(TEXT("tfix"), WithId(TargetPiece));
	}
	return false;
}

FString AZ1TimberActor::GhostText() const
{
	if (Mine.empty()) return FString();
	if (!Plan) return TEXT("On your shoulder. Look where it should go. G puts it down");
	return Plan->why ? FString::Printf(TEXT("%s: %s"), *Str(Plan->label), *Str(Plan->why))
		: FString::Printf(TEXT("%s (click). R %s, wheel turns it, G puts it down"), *Str(Plan->label),
			Mine.back().k == z1::Wood::Plank ? TEXT("turns") : bStand ? TEXT("lays it down") : TEXT("stands it up"));
}

void AZ1TimberActor::UpdateGhost()
{
	FZ1Aim A;
	if (Mine.empty() || bSuspended || !Aim(A)) { Plan.reset(); return; }
	const z1::Carried& Top = Mine.back();
	int32 N = 0;
	for (const z1::Carried& C : Mine)
	{
		if (C.k == Top.k && C.q == Top.q) N++;
	}
	z1::Look Look;
	Look.held = {Top.k, Top.q, N, Top.sp};
	Look.mode = Top.k == z1::Wood::Plank || !bStand ? z1::LayMode::Lay : z1::LayMode::Stand;
	Look.o = RayStart(A);
	Look.d = Z1Build::ToRules(A.Dir);
	Look.yaw = A.Yaw;
	Look.turn = Turn;
	Look.feet = z1::Body{A.Feet.X, A.Feet.Y, A.Feet.Z};
	Plan = Timber->Propose(Look);
	if (!Plan) return;
	const z1::Vec3 Low{A.Feet.X, A.Feet.Y + 0.8, A.Feet.Z}, High{A.Feet.X, A.Feet.Y + 1.6, A.Feet.Z};
	if (!Plan->why && z1::SegSeg(Plan->piece.a, Plan->piece.b, Low, High).d > z1::timber::Reach - 0.15) Plan->why = "Too far away";
	Plan->piece.sp = Top.sp;
}

void AZ1TimberActor::DrawGhost()
{
	GhostGood->ClearInstances();
	GhostBad->ClearInstances();
	if (!Plan) return;
	const z1::Piece& P = Plan->piece;
	UInstancedStaticMeshComponent* Into = Plan->why ? GhostBad : GhostGood;
	const double Thick = P.k == z1::Wood::Log ? 0.12 : 0.04;
	if (P.k == z1::Wood::Door)
	{
		const z1::Vec3 Up{0, P.h, 0};
		Into->AddInstance(Span(z1::Add(P.a, Up, 0.5), z1::Add(P.b, Up, 0.5), P.h, 0.04));
	}
	else Into->AddInstance(Span(P.a, P.b, Thick, Thick));
}

// the load on your right shoulder, riding with the player's stride
void AZ1TimberActor::DrawCarried()
{
	Carried->ClearInstances();
	UZ1GameSubsystem* State = GameState();
	FTransform Shoulder;
	if (Mine.empty() || !State || !State->LocalPlayer.IsValid() || !State->LocalPlayer->GetCarryFrame(Shoulder)) return;
	for (int32 I = 0; I < static_cast<int32>(Mine.size()); I++)
	{
		const z1::Carried& Q = Mine[I];
		const double Half = Q.q * z1::timber::QL / 2 * 100.0, Up = I * (Q.k == z1::Wood::Log ? 33.0 : 7.0);
		const FVector A = Shoulder.TransformPosition(FVector(-Half, 0, Up)), B = Shoulder.TransformPosition(FVector(Half, 0, Up));
		const double D = Q.k == z1::Wood::Log ? 0.3 : 0.08;
		Carried->AddInstance(FTransform(FRotationMatrix::MakeFromZ(B - A).ToQuat(), (A + B) * 0.5, FVector(D, D, Half / 50.0)), true);
	}
}

// what a timber message is about to change, seen as movement: laid pieces swing in from the shoulder, split logs
// fall open, thrown ones fly the server's arc, and a felled tree's logs wait for it to land
void AZ1TimberActor::Animate(const TSharedPtr<FJsonObject>& M)
{
	UZ1GameSubsystem* State = GameState();
	UWorld* World = GetWorld();
	if (!State || !World) return;
	const double Now = World->GetTimeSeconds();
	const FString Why = JText(M, TEXT("why"));
	const bool bMine = static_cast<int32>(JNum(M, TEXT("by"), -1)) == State->MyId;

	// where the wood being taken apart lies now
	bool bHaveOld = false;
	FVector OldA = FVector::ZeroVector, OldB = FVector::ZeroVector;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (M->TryGetArrayField(TEXT("lgone"), List) && List->Num() > 0)
	{
		const auto Found = Loose.find(static_cast<int>((*List)[0]->AsNumber()));
		if (Found != Loose.end())
		{
			const auto Ends = z1::LooseEnds(Found->second);
			OldA = ToGameVec(Ends[0]); OldB = ToGameVec(Ends[1]); bHaveOld = true;
		}
	}
	if (!bHaveOld && M->TryGetArrayField(TEXT("gone"), List) && List->Num() > 0)
	{
		if (const z1::Piece* P = Timber->Find(static_cast<int>((*List)[0]->AsNumber()))) { OldA = ToGameVec(P->a); OldB = ToGameVec(P->b); bHaveOld = true; }
	}

	if (Why == TEXT("place") && M->TryGetArrayField(TEXT("pieces"), List))
	{
		FTransform Shoulder;
		const bool bFromShoulder = bMine && State->LocalPlayer.IsValid() && State->LocalPlayer->GetCarryFrame(Shoulder);
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const z1::Piece P = ReadPiece(V->AsObject());
			if (P.k == z1::Wood::Door) continue;
			const FVector A = ToGameVec(P.a), B = ToGameVec(P.b);
			FMoving Move;
			Move.Start = Now;
			Move.FromA = A + FVector(0, 0.45, 0);
			Move.FromB = B + FVector(0, 0.45, 0);
			Move.Seconds = 0.22;
			if (bFromShoulder)
			{
				const double Half = P.q * z1::timber::QL / 2 * 100.0;
				Move.FromA = Z1Coords::ToGame(Shoulder.TransformPosition(FVector(-Half, 0, 0)));
				Move.FromB = Z1Coords::ToGame(Shoulder.TransformPosition(FVector(Half, 0, 0)));
				// whichever end is nearer goes to whichever end
				if (FVector::Dist(Move.FromA, A) + FVector::Dist(Move.FromB, B) > FVector::Dist(Move.FromB, A) + FVector::Dist(Move.FromA, B)) Swap(Move.FromA, Move.FromB);
				Move.Seconds = 0.36; // in step with the laying gesture: it lands as the hands come down
				Move.Arc = 0.22;
			}
			MovingPieces.Add(P.id, Move);
		}
		return;
	}

	const TSharedPtr<FJsonObject>* Fly = nullptr;
	const bool bFly = M->TryGetObjectField(TEXT("fly"), Fly);
	if (M->TryGetArrayField(TEXT("loose"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const z1::Loose L = ReadLoose(V->AsObject());
			const auto Ends = z1::LooseEnds(L);
			const FVector A = ToGameVec(Ends[0]), B = ToGameVec(Ends[1]);
			FMoving Move;
			Move.Start = Now;
			const TSharedPtr<FJsonObject>* One = nullptr;
			if (bFly && (*Fly)->TryGetObjectField(FString::FromInt(L.id), One))
			{
				const TArray<TSharedPtr<FJsonValue>>* O = nullptr;
				if (!(*One)->TryGetArrayField(TEXT("o"), O)) continue;
				const FVector Half = (B - A) * 0.5;
				Move.Origin = ToGameVec(Vec(*O));
				Move.FromA = Move.Origin - Half;
				Move.FromB = Move.Origin + Half;
				const TArray<TSharedPtr<FJsonValue>>* Speed = nullptr;
				if ((*One)->TryGetArrayField(TEXT("v"), Speed)) { Move.Velocity = ToGameVec(Vec(*Speed)); Move.bThrown = true; }
				Move.Seconds = FMath::Clamp(JNum(*One, TEXT("s"), 0.32), 0.1, 3.0);
			}
			else if (Why == TEXT("felled"))
			{
				Move.bHidden = true;
				Move.FromA = A; Move.FromB = B;
				Move.Seconds = z1::TREE_FALL_SECONDS;
			}
			else if (Why == TEXT("split") && bHaveOld)
			{
				Move.FromA = OldA; Move.FromB = OldB;
				Move.Seconds = 0.4;
				Move.Arc = 0.12;
			}
			else if (Why == TEXT("cross") || Why == TEXT("open"))
			{
				Move.FromA = A + FVector(0, 0.2, 0); Move.FromB = B + FVector(0, 0.2, 0);
				Move.Seconds = 0.28;
			}
			else continue;
			MovingLoose.Add(L.id, Move);
		}
	}
}

void AZ1TimberActor::DrawMoving()
{
	MovingLogs->ClearInstances();
	MovingPlanks->ClearInstances();
	if (MovingPieces.Num() == 0 && MovingLoose.Num() == 0) return;
	const double Now = GetWorld()->GetTimeSeconds();
	auto Step = [this, Now](FMoving& Move, z1::Wood Kind, const FVector& ToA, const FVector& ToB, const z1::Vec3* Side) -> bool
	{
		const double Time = Now - Move.Start, U = FMath::Clamp(Time / Move.Seconds, 0.0, 1.0);
		if (U >= 1.0) return false;
		if (Move.bHidden) return true;
		FVector A, B;
		if (Move.bThrown)
		{
			const FVector Flying = Move.Origin + Move.Velocity * Time + FVector(0, -4.905 * Time * Time, 0);
			const FVector Centre = FMath::Lerp(Flying, (ToA + ToB) * 0.5, U * U * U); // and it lands where the server says
			const FVector Half = (ToB - ToA) * 0.5;
			A = Centre - Half; B = Centre + Half;
		}
		else
		{
			const double S = Move.Arc > 0 ? U * U * (3.0 - 2.0 * U) : U * U; // swung into place, or falling
			const FVector Lift(0, Move.Arc * FMath::Sin(PI * U), 0);
			A = FMath::Lerp(Move.FromA, ToA, S) + Lift;
			B = FMath::Lerp(Move.FromB, ToB, S) + Lift;
		}
		const bool bLog = Kind == z1::Wood::Log;
		(bLog ? MovingLogs : MovingPlanks)->AddInstance(Span(ToRules(A), ToRules(B), bLog ? z1::timber::R * 2 : z1::timber::PlankW,
			bLog ? z1::timber::R * 2 : z1::timber::PlankT, bLog ? nullptr : Side));
		return true;
	};

	for (auto It = MovingPieces.CreateIterator(); It; ++It)
	{
		const z1::Piece* P = Timber->Find(It.Key());
		if (P && Step(It.Value(), P->k, ToGameVec(P->a), ToGameVec(P->b), P->hasU ? &P->u : nullptr)) continue;
		It.RemoveCurrent();
		bDirty = true;
	}
	for (auto It = MovingLoose.CreateIterator(); It; ++It)
	{
		const auto Found = Loose.find(It.Key());
		if (Found != Loose.end())
		{
			const auto Ends = z1::LooseEnds(Found->second);
			if (Step(It.Value(), Found->second.k, ToGameVec(Ends[0]), ToGameVec(Ends[1]), nullptr)) continue;
		}
		It.RemoveCurrent();
		bDirty = true;
	}
}

void AZ1TimberActor::Redraw()
{
	Logs->ClearInstances();
	Planks->ClearInstances();
	Doors->ClearInstances();
	Spikes->ClearInstances();
	auto Draw = [this](z1::Wood K, const z1::Vec3& A, const z1::Vec3& B, const z1::Vec3* Side, bool bSharp)
	{
		const double D = z1::timber::R * 2;
		if (K == z1::Wood::Log)
		{
			Logs->AddInstance(Span(A, B, D, D));
			if (bSharp)
			{
				const z1::Vec3 Out = z1::Norm(z1::Sub(B, A));
				Spikes->AddInstance(Span(B, z1::Add(B, Out, 0.45), D, D));
			}
		}
		else Planks->AddInstance(Span(A, B, z1::timber::PlankW, z1::timber::PlankT, Side));
	};
	for (const int Id : Timber->Order())
	{
		const z1::Piece* P = Timber->Find(Id);
		if (!P || MovingPieces.Contains(Id)) continue;
		if (P->k == z1::Wood::Door)
		{
			z1::Vec3 A = P->a, B = P->b;
			if (P->open)
			{
				const double Dx = B.x - A.x, Dz = B.z - A.z;
				B = {A.x - Dz, B.y, A.z + Dx};
			}
			const z1::Vec3 Up{0, P->h, 0};
			Doors->AddInstance(Span(z1::Add(A, Up, 0.5), z1::Add(B, Up, 0.5), P->h, 0.06));
		}
		else Draw(P->k, P->a, P->b, P->hasU ? &P->u : nullptr, P->sp);
	}
	for (const auto& Pair : Loose)
	{
		if (MovingLoose.Contains(Pair.first)) continue;
		const auto Ends = z1::LooseEnds(Pair.second);
		Draw(Pair.second.k, Ends[0], Ends[1], nullptr, Pair.second.sp);
	}
}

void AZ1TimberActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Timber) return;
	if (!bKeysBound) BindKeys();
	UZ1GameSubsystem* State = GameState();
	if (State && State->LocalPlayer.IsValid())
	{
		AddTickPrerequisiteActor(State->LocalPlayer.Get()); // the load is drawn where the shoulder is this frame
		State->LocalPlayer->SetCarried(z1::Load(Mine).slow, IsCarrying());
	}
	UpdateKeyConsume();
	DrawCarried();
	DrawMoving();
	if (bDirty) { bDirty = false; Redraw(); }
	if ((Tick_ -= DeltaSeconds) <= 0)
	{
		Tick_ = 0.045f;
		UpdateGhost();
		DrawGhost();
	}
}

void AZ1TimberActor::BindKeys()
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC) return;
	EnableInput(PC);
	if (!InputComponent) return;
	bKeysBound = true;
	auto Bind = [this](const TCHAR* Name, EInputEvent Event, void (AZ1TimberActor::*Handler)()) -> int32
	{
		FInputActionBinding& B = InputComponent->BindAction(Name, Event, this, Handler);
		B.bConsumeInput = false;
		return InputComponent->GetNumActionBindings() - 1;
	};
	ConsumeWhileCarrying.Add(Bind(TEXT("Fire"), IE_Pressed, &AZ1TimberActor::OnFire));
	ConsumeForAim.Add(Bind(TEXT("Aim"), IE_Pressed, &AZ1TimberActor::OnAim));
	ConsumeWhileCarrying.Add(Bind(TEXT("Reload"), IE_Pressed, &AZ1TimberActor::OnFlip));
	ConsumeWhileCarrying.Add(Bind(TEXT("SlotPrev"), IE_Pressed, &AZ1TimberActor::OnWheelUp));
	ConsumeWhileCarrying.Add(Bind(TEXT("SlotNext"), IE_Pressed, &AZ1TimberActor::OnWheelDown));
	ConsumeWhileCarrying.Add(Bind(TEXT("Drop"), IE_Pressed, &AZ1TimberActor::OnDropDown));
	ConsumeWhileCarrying.Add(Bind(TEXT("Drop"), IE_Released, &AZ1TimberActor::OnDropUp));
	ConsumeWhileCarrying.Add(Bind(TEXT("Hands"), IE_Pressed, &AZ1TimberActor::OnHands));
	// drawing a weapon: the logs go down first, and the player still gets the key
	for (const TCHAR* Slot : {TEXT("Slot1"), TEXT("Slot2"), TEXT("Slot3"), TEXT("Slot4"), TEXT("Slot5"), TEXT("Slot6")}) Bind(Slot, IE_Pressed, &AZ1TimberActor::OnSlotKey);
	Bind(TEXT("Demolish"), IE_Pressed, &AZ1TimberActor::OnDemolish);
}

void AZ1TimberActor::UpdateKeyConsume()
{
	if (!bKeysBound) return;
	const bool bCarry = IsCarrying() && !bSuspended;
	for (const int32 I : ConsumeWhileCarrying) InputComponent->GetActionBinding(I).bConsumeInput = bCarry;
	for (const int32 I : ConsumeForAim) InputComponent->GetActionBinding(I).bConsumeInput = bCarry || (bCutHasChoices && !bSuspended);
}

void AZ1TimberActor::OnFire() { if (IsCarrying() && !bSuspended) Put(); }
void AZ1TimberActor::OnAim()
{
	if (bSuspended) return;
	if (IsCarrying()) OnFlip();
	else if (bCutHasChoices) CutMode = (CutMode + 1) % 6;
}
void AZ1TimberActor::OnFlip()
{
	if (!IsCarrying() || bSuspended) return;
	if (Mine.back().k == z1::Wood::Plank) Turn += PI / 2;
	else bStand = !bStand;
	Tick_ = 0;
}
void AZ1TimberActor::OnWheelUp() { if (IsCarrying() && !bSuspended) { Turn -= PI / 12; Tick_ = 0; } }
void AZ1TimberActor::OnWheelDown() { if (IsCarrying() && !bSuspended) { Turn += PI / 12; Tick_ = 0; } }
void AZ1TimberActor::OnDropDown() { if (IsCarrying() && !bSuspended) DropHeldSince = GetWorld()->GetTimeSeconds(); }
void AZ1TimberActor::OnDropUp()
{
	if (DropHeldSince < 0) return;
	const bool bFar = GetWorld()->GetTimeSeconds() - DropHeldSince > 0.28;
	DropHeldSince = -1;
	FZ1Aim A;
	if (bFar && Aim(A))
	{
		const FVector Throw = A.Dir + FVector(0, 0.1, 0);
		Drop(false, &Throw);
	}
	else Drop(false);
}
void AZ1TimberActor::OnHands() { if (!bSuspended) Drop(false); }
void AZ1TimberActor::OnSlotKey() { if (IsCarrying()) Drop(true); }
void AZ1TimberActor::OnDemolish()
{
	UZ1GameSubsystem* State = GameState();
	if (State && TargetPiece && !IsCarrying() && !bSuspended) State->Send(TEXT("ttake"), WithId(TargetPiece));
}

void AZ1TimberActor::Drop(bool bAll, const FVector* Throw)
{
	UZ1GameSubsystem* State = GameState();
	if (!State || Mine.empty()) return;
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	if (bAll) Body->SetNumberField(TEXT("n"), static_cast<double>(Mine.size()));
	if (Throw) Body->SetArrayField(TEXT("v"), JsonVec(Z1Build::ToRules(*Throw)));
	State->Send(TEXT("tdrop"), Body);
}

void AZ1TimberActor::Put()
{
	UZ1GameSubsystem* State = GameState();
	const double Now = GetWorld()->GetTimeSeconds();
	if (!State || Now - LastPut < 0.28) return;
	if (!Plan || Plan->why)
	{
		State->OnToast.Broadcast(Plan ? Str(Plan->why) : FString(TEXT("Look where it should go")), TEXT("warn"));
		return;
	}
	const z1::Piece& P = Plan->piece;
	TSharedPtr<FJsonObject> Piece = MakeShared<FJsonObject>();
	Piece->SetStringField(TEXT("k"), Str(z1::WoodName(P.k)));
	Piece->SetNumberField(TEXT("q"), P.q);
	Piece->SetArrayField(TEXT("a"), JsonVec(P.a));
	Piece->SetArrayField(TEXT("b"), JsonVec(P.b));
	if (P.hasU) Piece->SetArrayField(TEXT("u"), JsonVec(P.u));
	if (P.sp) Piece->SetBoolField(TEXT("sp"), true);
	if (P.k == z1::Wood::Door) Piece->SetNumberField(TEXT("h"), P.h);
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetObjectField(TEXT("p"), Piece);
	if (!State->Send(TEXT("tplace"), Body)) return;
	LastPut = Now;
	Turn = 0;
	Plan.reset();
}
