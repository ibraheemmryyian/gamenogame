#include "Building/Z1TimberActor.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Core/Z1PlayerPawnBase.h"
#include "Graphics/Z1Graphics.h"
#include "Net/Z1NetSubsystem.h"
#include "Z1Protocol.h"
#include "Z1Constants.h"
#include "Components/InputComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "UObject/UObjectGlobals.h"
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

	double FullHp(const z1::Wood K)
	{
		return K == z1::Wood::Log ? z1::timber::HpLog : K == z1::Wood::Plank ? z1::timber::HpPlank : z1::timber::HpDoor;
	}

	/** a sawn end: a thin disc just proud of the log */
	void AddEnd(UInstancedStaticMeshComponent* Into, const z1::Vec3& At, const z1::Vec3& Out)
	{
		const double D = z1::timber::R * 1.98;
		Into->AddInstance(Span(z1::Add(At, Out, -0.01), z1::Add(At, Out, 0.006), D, D));
	}

	/** graphics' own surface shader in a wood's colour; null before its materials are made */
	UMaterialInterface* WoodSurface(UObject* Outer, const FLinearColor& Tint, const float Pattern, const float Bump)
	{
		UMaterialInterface* Master = Z1Graphics::Generated(TEXT("M_Z1_Surface"));
		if (!Master) return nullptr;
		UMaterialInstanceDynamic* Made = UMaterialInstanceDynamic::Create(Master, Outer);
		Made->SetVectorParameterValue(TEXT("Tint"), Tint);
		Made->SetScalarParameterValue(TEXT("Roughness"), 0.9f);
		Made->SetScalarParameterValue(TEXT("Pattern"), Pattern);
		Made->SetScalarParameterValue(TEXT("Variation"), 0.45f);
		Made->SetScalarParameterValue(TEXT("Bump"), Bump);
		Made->SetScalarParameterValue(TEXT("Metal"), 0.f);
		return Made;
	}

	/** what the wood will be once the axe is done with it */
	FString CutWords(const z1::Cut& C, const z1::Wood K, const int32 Quarters)
	{
		if (C.m == 's') return Quarters == 4 ? TEXT("Split it into four planks") : TEXT("Split it into four short planks");
		if (C.m == 'k') return TEXT("Sharpen it into a stake");
		const FString First = Str(z1::SizeWord(K, C.at)), Rest = Str(z1::SizeWord(K, Quarters - C.at));
		if (C.at * 2 == Quarters) return FString::Printf(TEXT("Cut it into two %ss"), *First);
		return FString::Printf(TEXT("Cut it into a %s and a %s"), *First, *Rest);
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
	GhostGood = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.15f, 0.5f, 0.15f), false, false);
	GhostBad = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.6f, 0.05f, 0.03f), false, false);

	WornLogs = Z1Art::Instances(this, Z1Art::Cylinder(), FLinearColor(0.045f, 0.03f, 0.02f));
	WornPlanks = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.14f, 0.09f, 0.05f));
	MovingLogs = Z1Art::Instances(this, Z1Art::Cylinder(), Bark);
	MovingPlanks = Z1Art::Instances(this, Z1Art::Cube(), Cut_);
	TheirLoads = Z1Art::Instances(this, Z1Art::Cylinder(), Bark, false, false);
	ChipBits = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.62f, 0.42f, 0.22f), false, false);
	DustBits = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.3f, 0.24f, 0.17f), false, false);
	CutLines = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.9f, 0.04f, 0.02f), false, false);
	MarkLines = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.20f, 0.52f, 0.95f), false, false);

	const FLinearColor Pale(0.50f, 0.32f, 0.15f);
	EndGrain = Z1Art::Instances(this, Z1Art::Cylinder(), Pale, false, false);
	MovingEnds = Z1Art::Instances(this, Z1Art::Cylinder(), Pale, false, false);
	CarriedEnds = Z1Art::Instances(this, Z1Art::Cylinder(), Pale, false, false);
	TheirEnds = Z1Art::Instances(this, Z1Art::Cylinder(), Pale, false, false);
	Dress();

	Game.OnMessage.AddUObject(this, &AZ1TimberActor::HandleMessage);
	Game.Net()->OnActors.AddUObject(this, &AZ1TimberActor::HandleActors);
	Game.OnWorldReset.AddUObject(this, &AZ1TimberActor::HandleReset);
	Game.Net()->OnZombies.AddUObject(this, &AZ1TimberActor::HandleZombies);
}

void AZ1TimberActor::Dress()
{
	auto Wear = [](UMaterialInterface* Look, std::initializer_list<UInstancedStaticMeshComponent*> On)
	{
		if (!Look) return;
		for (UInstancedStaticMeshComponent* Component : On) Component->SetMaterial(0, Look);
	};
	// the trees' photographed bark and the floors' photographed boards, once Tools/import_art.py has brought them in
	UMaterialInterface* Bark = nullptr;
	if (FPackageName::DoesPackageExist(TEXT("/Game/Z1/Art/_Trees/M_z1_bark")))
	{
		Bark = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Z1/Art/_Trees/M_z1_bark.M_z1_bark"));
	}
	if (!Bark) Bark = WoodSurface(this, FLinearColor(0.085f, 0.050f, 0.028f), 4.f, 2.f);
	UMaterialInterface* Boards = Z1Graphics::SlotMaterial(TEXT("Buildings"), TEXT("M_floor"));
	if (!Boards) Boards = WoodSurface(this, FLinearColor(0.33f, 0.20f, 0.09f), 1.f, 1.f);
	Wear(Bark, {Logs, MovingLogs, Carried, TheirLoads});
	Wear(Boards, {Planks, MovingPlanks, Doors, Spikes});
	Wear(WoodSurface(this, FLinearColor(0.045f, 0.028f, 0.018f), 4.f, 2.5f), {WornLogs});
	Wear(WoodSurface(this, FLinearColor(0.13f, 0.08f, 0.04f), 1.f, 1.5f), {WornPlanks});
	Wear(WoodSurface(this, FLinearColor(0.50f, 0.32f, 0.15f), 0.f, 0.6f), {EndGrain, MovingEnds, CarriedEnds, TheirEnds});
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
	Others.clear();
	Helpers.clear();
	Marks.clear();
	Moving.clear();
	Shaking.clear();
	CutDashes.clear();
	LaterChops.Reset();
	Plan.reset();
	bDirty = true;
}

void AZ1TimberActor::HandleActors(const z1::ActorSnapshot& Snapshot)
{
	TMap<int32, FPerson> Next;
	for (const z1::ActorRec& R : Snapshot.List)
	{
		FPerson P;
		P.To = FVector(R.X, R.Y, R.Z);
		P.ToYaw = R.Yaw;
		const FPerson* Old = People.Find(R.Id);
		P.At = Old ? Old->At : P.To;
		P.Yaw = Old ? Old->Yaw : P.ToYaw;
		Next.Add(R.Id, P);
	}
	People = MoveTemp(Next);
}

void AZ1TimberActor::HandleZombies(const z1::ZombieSnapshot& Snapshot)
{
	if (Snapshot.Full) Dead.Reset();
	for (const z1::ZombieRec& R : Snapshot.List) Dead.Add(R.Id, {FVector(R.X, R.Y, R.Z), R.State});
}

void AZ1TimberActor::HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message)
{
	if (!Timber) return;
	if (Type == TEXT("timber")) Apply(Message);
	else if (Type == TEXT("tcutfx")) Chop(Message);
}

void AZ1TimberActor::Sound(const TCHAR* Name, const z1::Vec3& At)
{
	if (UZ1GameSubsystem* State = GameState()) State->OnLocalSound.Broadcast(Name, ToGameVec(At));
}

void AZ1TimberActor::OwnSound(const TCHAR* Name)
{
	if (UZ1GameSubsystem* State = GameState()) State->OnLocalSound.Broadcast(Name, State->ViewerGamePos());
}

void AZ1TimberActor::Jolt(const z1::Vec3& At, const double Range, const double Amount)
{
	UZ1GameSubsystem* State = GameState();
	if (!State || !State->LocalPlayer.IsValid()) return;
	const FVector Me = State->LocalPlayer->GetGamePos();
	const double D = FMath::Sqrt(FMath::Square(At.x - Me.X) + FMath::Square(At.z - Me.Z));
	if (D < Range) State->LocalPlayer->AddShake(Amount * (1 - D / (Range + 1)));
}

void AZ1TimberActor::Landed(const int32 Id)
{
	const z1::Piece* P = Timber->Find(Id);
	if (!P) return;
	const bool bLog = P->k == z1::Wood::Log;
	const z1::Vec3 Mid = z1::Mix(P->a, P->b, 0.5);
	const double Low = FMath::Min(P->a.y, P->b.y);
	Sound(TEXT("place"), Mid);
	if (!bLog || (!P->up && !P->flat)) Sound(TEXT("hammer"), Mid);
	else Sound(TEXT("body_fall"), Mid);
	Jolt(Mid, 5, bLog ? 0.32 : 0.12);
	if (P->earth.type != z1::Earth::None) Bits.Dust(P->up ? z1::Add(P->a, {0, 0.42, 0}) : z1::Vec3{Mid.x, Low - 0.1, Mid.z}, bLog ? 1 : 0.4);
	else Bits.Chips({Mid.x, Low, Mid.z}, 4);
}

void AZ1TimberActor::Thud(const int32 Id, const double Weight)
{
	const auto It = Loose.find(Id);
	if (It == Loose.end()) return;
	const z1::Vec3 At{It->second.x, It->second.y, It->second.z};
	Sound(TEXT("body_fall"), At);
	Sound(TEXT("place"), At);
	Bits.Dust({At.x, At.y - 0.1, At.z}, Weight);
	Jolt(At, 7, (It->second.k == z1::Wood::Log ? 0.4 : 0.1) * Weight);
}

void AZ1TimberActor::Chop(const TSharedPtr<FJsonObject>& M)
{
	const FString Mode = JText(M, TEXT("m"));
	const z1::Vec3 At{JNum(M, TEXT("x")), JNum(M, TEXT("y")), JNum(M, TEXT("z"))};
	UZ1GameSubsystem* State = GameState();
	const bool bMine = State && static_cast<int32>(JNum(M, TEXT("by"))) == State->MyId;
	if (bMine && GetWorld()->GetTimeSeconds() < State->LocalImpactAt)
	{
		LaterChops.Add({State->LocalImpactAt, M});
		return;
	}
	Bits.Chips(z1::Add(At, {0, Mode == TEXT("cross") ? z1::timber::R * 0.7 : 0.0, 0}), 10 + static_cast<int32>(JNum(M, TEXT("n"))) * 5);
	// our own is heard from the server's "sound" message and felt through the swing's gesture
	if (!bMine) Sound(TEXT("chop"), At);
}

std::optional<z1::Vec3> AZ1TimberActor::HandOf(const int32 Id) const
{
	UZ1GameSubsystem* State = GameState();
	if (State && Id == State->MyId && State->LocalPlayer.IsValid())
	{
		return Shoulder(State->LocalPlayer->GetGamePos(), State->LocalPlayer->GetGameYaw(), 0, z1::Wood::Log);
	}
	if (const FPerson* P = People.Find(Id)) return Shoulder(P->At, P->Yaw, 0, z1::Wood::Log);
	return std::nullopt;
}

z1::Vec3 AZ1TimberActor::Shoulder(const FVector& Feet, const double Yaw, const int32 Index, const z1::Wood Kind)
{
	const double S = FMath::Sin(Yaw), C = FMath::Cos(Yaw);
	return {Feet.X - C * 0.3, Feet.Y + 1.55 + Index * (Kind == z1::Wood::Log ? 0.33 : 0.07), Feet.Z + S * 0.3};
}

void AZ1TimberActor::AddLoad(UInstancedStaticMeshComponent* Into, UInstancedStaticMeshComponent* Ends, const FVector& Feet, const double Yaw, const std::vector<z1::Carried>& Load)
{
	const double S = FMath::Sin(Yaw), C = FMath::Cos(Yaw);
	for (int32 I = 0; I < static_cast<int32>(Load.size()); I++)
	{
		const z1::Carried& Q = Load[I];
		const double Half = Q.q * z1::timber::QL / 2, D = Q.k == z1::Wood::Log ? 0.3 : 0.08;
		const z1::Vec3 Mid = Shoulder(Feet, Yaw, I, Q.k);
		const z1::Vec3 Back{Mid.x - S * Half, Mid.y, Mid.z - C * Half}, Front{Mid.x + S * Half, Mid.y, Mid.z + C * Half};
		Into->AddInstance(Span(Back, Front, D, D));
		if (Q.k == z1::Wood::Log)
		{
			AddEnd(Ends, Back, {-S, 0, -C});
			if (!Q.sp) AddEnd(Ends, Front, {S, 0, C});
		}
	}
}

void AZ1TimberActor::Apply(const TSharedPtr<FJsonObject>& M)
{
	UZ1GameSubsystem* State = GameState();
	if (!State) return;
	if (JFlag(M, TEXT("full"))) HandleReset();
	const FString Why = JText(M, TEXT("why"));
	const int32 By = static_cast<int32>(JNum(M, TEXT("by")));
	const bool bMine = By != 0 && By == State->MyId;
	const bool bCutApart = Why == TEXT("cross") || Why == TEXT("split") || Why == TEXT("open");
	const double Now = GetWorld()->GetTimeSeconds();
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;

	// what goes, remembered: what comes out of it starts from there
	std::vector<z1::Piece> Was;
	std::vector<z1::Loose> Lost;
	if (M->TryGetArrayField(TEXT("gone"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const int32 Id = static_cast<int32>(V->AsNumber());
			if (const z1::Piece* P = Timber->Find(Id)) Was.push_back(*P);
			Timber->Remove(Id);
			Moving.erase(Id);
			Shaking.erase(Id);
		}
	}
	if (M->TryGetArrayField(TEXT("lgone"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const int32 Id = static_cast<int32>(V->AsNumber());
			const auto It = Loose.find(Id);
			if (It == Loose.end()) continue;
			Lost.push_back(It->second);
			Loose.erase(It);
			Moving.erase(Id);
		}
	}
	if (M->TryGetArrayField(TEXT("pieces"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const z1::Piece P = ReadPiece(V->AsObject());
			const bool bNew = !Timber->Find(P.id);
			Timber->Insert(P);
			if (Why != TEXT("place") || (!bNew && P.k == z1::Wood::Door)) continue;
			FMove Move;
			Move.Motion.kind = z1::timberfx::Move::Lay;
			Move.Motion.s = P.a.x == P.b.x && P.a.z == P.b.z ? 0.52 : 0.4;
			const std::optional<z1::Vec3> Hand = HandOf(By);
			Move.Motion.from = Hand ? z1::Sub(*Hand, z1::Mix(P.a, P.b, 0.5)) : z1::Vec3{0, 0.6, 0};
			Move.Then = 1;
			Moving[P.id] = Move;
		}
	}
	const TSharedPtr<FJsonObject>* Fly = nullptr;
	M->TryGetObjectField(TEXT("fly"), Fly);
	const TSharedPtr<FJsonObject>* Fall = nullptr;
	M->TryGetObjectField(TEXT("fall"), Fall);
	std::vector<int32> Came;
	if (M->TryGetArrayField(TEXT("loose"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const z1::Loose L = ReadLoose(V->AsObject());
			const auto Old = Loose.find(L.id);
			const bool bWas = Old != Loose.end();
			const double OldX = bWas ? Old->second.x : L.x, OldY = bWas ? Old->second.y : L.y, OldZ = bWas ? Old->second.z : L.z;
			Loose[L.id] = L;
			Came.push_back(L.id);
			FMove Move;
			Move.Then = 2;
			const TSharedPtr<FJsonObject>* Thrown = nullptr;
			if (Fly && (*Fly)->TryGetObjectField(FString::FromInt(L.id), Thrown))
			{
				Move.Motion.kind = z1::timberfx::Move::Fly;
				Move.Motion.s = JNum(*Thrown, TEXT("s"), 0.32);
				const std::optional<z1::Vec3> Hand = HandOf(By);
				const TArray<TSharedPtr<FJsonValue>>* Vector = nullptr;
				z1::Vec3 From = Hand ? *Hand : z1::Vec3{L.x, L.y + 1.2, L.z};
				if ((*Thrown)->TryGetArrayField(TEXT("v"), Vector))
				{
					Move.Motion.vel = Vec(*Vector);
					Move.Motion.thrown = true;
					if ((*Thrown)->TryGetArrayField(TEXT("o"), Vector)) From = Vec(*Vector);
				}
				Move.Motion.from = z1::Sub(From, {L.x, L.y, L.z});
			}
			else if (bWas && Why == TEXT("slump"))
			{
				Move.Motion.from = {OldX - L.x, OldY - L.y, OldZ - L.z};
				Move.Motion.s = z1::timberfx::FallSeconds(OldY - L.y);
			}
			else if (Why == TEXT("felled"))
			{
				Move.Motion.from = {0, 0.22, 0};
				Move.Motion.s = 0.2;
				Move.Motion.delay = z1::TREE_FALL_SECONDS; // the tree has to come down first
				Move.bHidden = true;
			}
			else continue;
			Moving[L.id] = Move;
		}
	}
	// a wall or roof giving way: each piece's wood falls from where it was
	for (const z1::Piece& P : Was)
	{
		const TArray<TSharedPtr<FJsonValue>>* Into = nullptr;
		if (!Fall || !(*Fall)->TryGetArrayField(FString::FromInt(P.id), Into)) continue;
		const z1::Vec3 Mid = z1::Mix(P.a, P.b, 0.5);
		for (int32 I = 0; I < Into->Num(); I++)
		{
			const int32 Id = static_cast<int32>((*Into)[I]->AsNumber());
			const auto It = Loose.find(Id);
			if (It == Loose.end()) continue;
			FMove Move;
			Move.Then = 2;
			Move.Weight = 1.4f;
			Move.Motion.from = {Mid.x - It->second.x, Mid.y - It->second.y, Mid.z - It->second.z};
			Move.Motion.s = z1::timberfx::FallSeconds(Mid.y - It->second.y);
			Move.Motion.delay = I * 0.04;
			Moving[Id] = Move;
		}
	}
	if (!Fall && bCutApart && (!Was.empty() || !Lost.empty()))
	{
		const z1::Vec3 Source = !Was.empty() ? z1::Mix(Was.front().a, Was.front().b, 0.5) : z1::Vec3{Lost.front().x, Lost.front().y, Lost.front().z};
		for (const int32 Id : Came)
		{
			const z1::Loose& L = Loose[Id];
			const double Share = L.k == z1::Wood::Plank ? 0.85 : 0.1;
			FMove Move;
			Move.Then = 2;
			Move.Weight = 0.7f;
			Move.Motion.from = {(Source.x - L.x) * Share, !Was.empty() ? Source.y - L.y : L.k == z1::Wood::Plank ? 0.1 : 0.03, (Source.z - L.z) * Share};
			Move.Motion.s = !Was.empty() ? 0.4 : 0.22;
			Moving[Id] = Move;
		}
		Sound(TEXT("splinter"), Source);
		Bits.Chips(Source, 26);
	}
	if (M->TryGetArrayField(TEXT("pgone"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const int32 Id = static_cast<int32>(V->AsNumber());
			std::erase_if(Marks, [Id](const z1::Piece& Mark) { return Mark.id == Id; });
		}
	}
	if (M->TryGetArrayField(TEXT("plans"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List) Marks.push_back(ReadPiece(V->AsObject()));
	}
	const TSharedPtr<FJsonObject>* Carry = nullptr;
	if (M->TryGetObjectField(TEXT("carry"), Carry))
	{
		for (const auto& Pair : (*Carry)->Values)
		{
			const int32 Who = FCString::Atoi(*FString(*Pair.Key));
			std::vector<z1::Carried> Load;
			for (const TSharedPtr<FJsonValue>& V : Pair.Value->AsArray())
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				Load.push_back({z1::WoodFromName(Std(JText(O, TEXT("k")))), static_cast<int>(JNum(O, TEXT("q"), 4)), JFlag(O, TEXT("sp"))});
			}
			if (Who == State->MyId)
			{
				Mine = Load;
				if (Mine.empty()) Plan.reset();
				else if (Mine.back().k == z1::Wood::Plank) bStand = false;
			}
			else if (Load.empty()) Others.erase(Who);
			else Others[Who] = Load;
		}
	}
	const TSharedPtr<FJsonObject>* Help = nullptr;
	if (M->TryGetObjectField(TEXT("help"), Help))
	{
		for (const auto& Pair : (*Help)->Values)
		{
			const int32 Carrier = FCString::Atoi(*FString(*Pair.Key)), Helper = static_cast<int32>(Pair.Value->AsNumber());
			if (Helper) Helpers[Carrier] = Helper;
			else Helpers.erase(Carrier);
			if (Helper && (Helper == State->MyId || Carrier == State->MyId)) OwnSound(TEXT("place"));
		}
	}
	if (M->TryGetArrayField(TEXT("hp"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TArray<TSharedPtr<FJsonValue>>& Pair = V->AsArray();
			if (Pair.Num() != 2) continue;
			z1::Piece* P = Timber->Find(static_cast<int>(Pair[0]->AsNumber()));
			if (!P) continue;
			const double Hp = Pair[1]->AsNumber(), Full = FullHp(P->k);
			if (Hp < P->hp)
			{
				const z1::Vec3 Mid = z1::Mix(P->a, P->b, 0.5);
				if (FMath::RandBool()) Bits.Chips(Mid, 5);
				if (Hp / Full < 0.45 && P->hp / Full >= 0.45) Sound(TEXT("door"), Mid);
			}
			P->hp = Hp;
		}
	}
	if (M->TryGetArrayField(TEXT("creak"), List))
	{
		int32 Heard = 0;
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const int32 Id = static_cast<int32>(V->AsNumber());
			Shaking.emplace(Id, Now);
			const z1::Piece* P = Timber->Find(Id);
			if (P && Heard++ < 5) Sound(TEXT("door"), P->a);
		}
	}
	if (M->TryGetArrayField(TEXT("steady"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List) Shaking.erase(static_cast<int>(V->AsNumber()));
	}
	if (Why == TEXT("break"))
	{
		for (const z1::Piece& P : Was)
		{
			const z1::Vec3 Mid = z1::Mix(P.a, P.b, 0.5);
			Bits.Chips(Mid, 40);
			Bits.Dust(Mid, 1.4);
			Sound(TEXT("splinter"), Mid);
		}
	}
	if (bMine && (Why == TEXT("pick") || Why == TEXT("take")))
	{
		OwnSound(TEXT("vault"));
		OwnSound(TEXT("place"));
		if (!bTaughtCarry)
		{
			bTaughtCarry = true;
			State->OnToast.Broadcast(TEXT("On your shoulder. Look where it should go and click. R stands it up or lays it down, G puts it down"), FString());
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
	CutDashes.clear();
	Cut.reset();
	CutId = 0;
	TargetPiece = 0;
	bCutHasChoices = false;
	UZ1GameSubsystem* State = GameState();
	if (!Timber || !State) return false;
	constexpr double Arm = 3.0;
	const bool bBusy = IsCarrying();
	// a hand with somebody's log comes before anything on the ground
	{
		const int32 Helping = HelpingWith(State->MyId);
		int32 Offer = Helping;
		if (!Offer && !bBusy)
		{
			double Closest = 2.6;
			for (const auto& Pair : Others)
			{
				const FPerson* P = People.Find(Pair.first);
				if (!P || Pair.second.empty() || Pair.second.back().k != z1::Wood::Log || Helpers.count(Pair.first)) continue;
				const double Dx = P->At.X - A.Feet.X, Dz = P->At.Z - A.Feet.Z, Far = FMath::Sqrt(Dx * Dx + Dz * Dz);
				if (Far < Closest && FMath::Abs(P->At.Y - A.Feet.Y) < 1.2 && (Far < 0.8 || (Dx * A.Dir.X + Dz * A.Dir.Z) / Far > 0.6)) { Closest = Far; Offer = Pair.first; }
			}
		}
		if (Offer)
		{
			const FPerson* P = People.Find(Offer);
			Out.Key = FString::Printf(TEXT("lift:%d"), Offer);
			Out.Point = P ? P->At + FVector(0, 1.5, 0) : FVector(A.Feet.X, A.Feet.Y + 1.5, A.Feet.Z);
			Out.Score = 0.4;
			Out.bSight = false;
			Out.Text = Helping ? TEXT("Let go of your end") : TEXT("Take the other end of the log");
			TWeakObjectPtr<UZ1GameSubsystem> Hands = State;
			Out.Act = [Hands, Offer]() { if (Hands.IsValid()) Hands->Send(TEXT("tlift"), WithId(Offer)); };
			return true;
		}
	}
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
		if (!L)
		{
			const z1::Piece* Mark = bBusy ? nullptr : MarkUnder(A);
			if (!Mark) return false;
			Out.Key = FString::Printf(TEXT("mark:%d"), Mark->id);
			Out.Point = (ToGameVec(Mark->a) + ToGameVec(Mark->b)) * 0.5;
			Out.Score = 0.9;
			Out.bSight = false;
			Out.bCanAct = false;
			Out.Text = FString::Printf(TEXT("Marked out: shoulder a %s to fill it. Z rubs it out"), *Str(z1::SizeWord(Mark->k, Mark->q)));
			return true;
		}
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
			if (C->m == 'd' || C->m == 'w')
			{
				if (const auto Way = z1::OpeningAt(*Timber, *P, S, C->m == 'd')) CutDashes = z1::timberfx::OpeningMark(*Way);
			}
			else
			{
				const auto Ends = P ? std::array<z1::Vec3, 2>{P->a, P->b} : z1::LooseEnds(*L);
				CutDashes = z1::timberfx::CutMark(Ends[0], Ends[1], Kind, Quarters, C->m, C->at, S > Quarters * z1::timber::QL / 2);
			}
			bCutHasChoices = bWall || bSharpen;
			bCutting = true;
			const FString Words = C->m == 'd' ? FString(TEXT("Cut a doorway")) : C->m == 'w' ? FString(TEXT("Cut a window")) : CutWords(*C, Kind, Quarters);
			Out.Text = FString::Printf(TEXT("%s (swing the axe)%s"), *Words, bCutHasChoices ? TEXT(". Right mouse for another cut") : TEXT(""));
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
		const double Full = FullHp(P->k);
		return P->hp < Full && State->Send(TEXT("tfix"), WithId(TargetPiece));
	}
	return false;
}

FString AZ1TimberActor::GhostText() const
{
	if (Mine.empty()) return FString();
	if (!Plan) return TEXT("On your shoulder. Look where it should go. G puts it down");
	// a plan already there is filled, not marked again
	const TCHAR* Later = Plan->mark ? TEXT(". Z marks it out for later") : TEXT("");
	if (Plan->why) return FString::Printf(TEXT("%s: %s%s"), *Str(Plan->label), *Str(Plan->why), Later);
	return FString::Printf(TEXT("%s (click). R %s, wheel turns it, G puts it down%s"), *Str(Plan->label),
		Mine.back().k == z1::Wood::Plank ? TEXT("turns") : bStand ? TEXT("lays it down") : TEXT("stands it up"), Later);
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
	Look.plans = &Marks;
	Plan = Timber->Propose(Look);
	if (!Plan) return;
	const z1::Vec3 Low{A.Feet.X, A.Feet.Y + 0.8, A.Feet.Z}, High{A.Feet.X, A.Feet.Y + 1.6, A.Feet.Z};
	if (z1::SegSeg(Plan->piece.a, Plan->piece.b, Low, High).d > z1::timber::Reach - 0.15)
	{
		Plan->mark = false;
		if (!Plan->why) Plan->why = "Too far away";
	}
	Plan->piece.sp = Top.sp;
}

void AZ1TimberActor::DrawGhost()
{
	GhostGood->ClearInstances();
	GhostBad->ClearInstances();
	FZ1Aim A;
	if (!Aim(A)) return;
	if (Plan)
	{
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
}

// the load on your right shoulder, riding with your stride and coming up with the lift
void AZ1TimberActor::DrawCarried()
{
	Carried->ClearInstances();
	CarriedEnds->ClearInstances();
	UZ1GameSubsystem* State = GameState();
	FTransform Frame;
	if (Mine.empty() || !State || !State->LocalPlayer.IsValid() || !State->LocalPlayer->GetCarryFrame(Frame)) return;
	auto OnLoad = [&Frame](double Reach, double Above)
	{
		const FVector At = Z1Coords::ToGame(Frame.TransformPosition(FVector(Reach, 0, Above)));
		return z1::Vec3{At.X, At.Y, At.Z};
	};
	const int32 OnMine = static_cast<int32>(Mine.size()) - (Helpers.count(State->MyId) ? 1 : 0); // the shared one is drawn with its far end
	for (int32 I = 0; I < OnMine; I++)
	{
		const z1::Carried& Q = Mine[I];
		const double Half = Q.q * z1::timber::QL / 2 * 100.0, Up = I * (Q.k == z1::Wood::Log ? 33.0 : 7.0);
		const double D = Q.k == z1::Wood::Log ? 0.3 : 0.08;
		const z1::Vec3 Back = OnLoad(-Half, Up), Front = OnLoad(Half, Up);
		Carried->AddInstance(Span(Back, Front, D, D));
		if (Q.k == z1::Wood::Log)
		{
			const z1::Vec3 Along = z1::Norm(z1::Sub(Front, Back));
			AddEnd(CarriedEnds, Back, z1::Scale(Along, -1));
			if (!Q.sp) AddEnd(CarriedEnds, Front, Along);
		}
	}
}

int32 AZ1TimberActor::HelpingWith(const int32 Id) const
{
	for (const auto& Pair : Helpers)
		if (Pair.second == Id) return Pair.first;
	return 0;
}

void AZ1TimberActor::DrawShared(const int32 Carrier, const int32 Helper)
{
	UZ1GameSubsystem* State = GameState();
	if (!State) return;
	const auto Theirs = Others.find(Carrier);
	const std::vector<z1::Carried>* Stack = Carrier == State->MyId ? &Mine : Theirs != Others.end() ? &Theirs->second : nullptr;
	std::optional<z1::Vec3> Front = HandOf(Carrier), Back = HandOf(Helper);
	if (!Stack || Stack->empty() || !Front || !Back) return;
	const z1::Carried Q = Stack->back();
	Front->y += (Stack->size() - 1) * 0.33; // on top of whatever else is on that shoulder
	double Dx = Back->x - Front->x, Dy = Back->y - Front->y, Dz = Back->z - Front->z;
	if (Dx * Dx + Dz * Dz < 1.0)
	{
		// shoulder to shoulder: it lies the way the carrier faces
		const FPerson* P = People.Find(Carrier);
		const double Yaw = Carrier == State->MyId && State->LocalPlayer.IsValid() ? State->LocalPlayer->GetGameYaw() : P ? P->Yaw : 0.0;
		Dx = -FMath::Sin(Yaw);
		Dz = -FMath::Cos(Yaw);
		Dy = 0;
	}
	const double Long = FMath::Sqrt(Dx * Dx + Dy * Dy + Dz * Dz), Half = Q.q * z1::timber::QL / 2;
	const z1::Vec3 Mid{(Front->x + Back->x) / 2, (Front->y + Back->y) / 2, (Front->z + Back->z) / 2};
	const z1::Vec3 Way{Dx / Long, Dy / Long, Dz / Long};
	const z1::Vec3 A{Mid.x - Way.x * Half, Mid.y - Way.y * Half, Mid.z - Way.z * Half}, B{Mid.x + Way.x * Half, Mid.y + Way.y * Half, Mid.z + Way.z * Half};
	TheirLoads->AddInstance(Span(A, B, 0.3, 0.3));
	AddEnd(TheirEnds, A, z1::Scale(Way, -1));
	if (!Q.sp) AddEnd(TheirEnds, B, Way);
}

void AZ1TimberActor::DrawWood(const int32 Id, const z1::Vec3& Offset, const bool bLoose)
{
	const bool bMoves = Moving.count(Id) || Shaking.count(Id);
	UInstancedStaticMeshComponent* LogsInto = bMoves ? MovingLogs.Get() : Logs.Get();
	UInstancedStaticMeshComponent* PlanksInto = bMoves ? MovingPlanks.Get() : Planks.Get();
	UInstancedStaticMeshComponent* EndsInto = bMoves ? MovingEnds.Get() : EndGrain.Get();
	auto Ends_ = [EndsInto](const z1::Vec3& A, const z1::Vec3& B, bool bSharp)
	{
		const z1::Vec3 Along = z1::Norm(z1::Sub(B, A));
		AddEnd(EndsInto, A, z1::Scale(Along, -1));
		if (!bSharp) AddEnd(EndsInto, B, Along);
	};
	auto Draw = [&](z1::Wood K, const z1::Vec3& A, const z1::Vec3& B, const z1::Vec3* Side, bool bSharp)
	{
		const double D = z1::timber::R * 2;
		if (K == z1::Wood::Log)
		{
			LogsInto->AddInstance(Span(A, B, D, D));
			Ends_(A, B, bSharp);
			if (bSharp)
			{
				const z1::Vec3 Out = z1::Norm(z1::Sub(B, A));
				(bMoves ? MovingLogs.Get() : Spikes.Get())->AddInstance(Span(B, z1::Add(B, Out, 0.45), D, D));
			}
		}
		else PlanksInto->AddInstance(Span(A, B, z1::timber::PlankW, z1::timber::PlankT, Side));
	};
	if (bLoose)
	{
		const auto It = Loose.find(Id);
		if (It == Loose.end()) return;
		const auto Ends = z1::LooseEnds(It->second);
		Draw(It->second.k, z1::Add(Ends[0], Offset), z1::Add(Ends[1], Offset), nullptr, It->second.sp);
		return;
	}
	const z1::Piece* P = Timber->Find(Id);
	if (!P) return;
	const z1::Vec3 From = z1::Add(P->a, Offset), To = z1::Add(P->b, Offset);
	if (P->k == z1::Wood::Door)
	{
		z1::Vec3 B = To;
		if (P->open)
		{
			const double Dx = To.x - From.x, Dz = To.z - From.z;
			B = {From.x - Dz, To.y, From.z + Dx};
		}
		const z1::Vec3 Up{0, P->h, 0};
		Doors->AddInstance(Span(z1::Add(From, Up, 0.5), z1::Add(B, Up, 0.5), P->h, 0.06));
	}
	else if (!bMoves && P->hp < FullHp(P->k) * 0.45)
	{
		// split and battered: darker wood
		if (P->k == z1::Wood::Log)
		{
			WornLogs->AddInstance(Span(From, To, z1::timber::R * 2, z1::timber::R * 2));
			Ends_(From, To, P->sp);
		}
		else WornPlanks->AddInstance(Span(From, To, z1::timber::PlankW, z1::timber::PlankT, P->hasU ? &P->u : nullptr));
	}
	else Draw(P->k, From, To, P->hasU ? &P->u : nullptr, P->sp);
}

void AZ1TimberActor::Redraw()
{
	for (UInstancedStaticMeshComponent* C : {Logs.Get(), Planks.Get(), Doors.Get(), Spikes.Get(), WornLogs.Get(), WornPlanks.Get(), EndGrain.Get()}) C->ClearInstances();
	for (const int Id : Timber->Order())
	{
		if (!Moving.count(Id) && !Shaking.count(Id)) DrawWood(Id, {}, false);
	}
	for (const auto& Pair : Loose)
	{
		if (!Moving.count(Pair.first)) DrawWood(Pair.first, {}, true);
	}
	// what is marked out: its outline, in pencil blue
	MarkLines->ClearInstances();
	for (const z1::Piece& Mark : Marks)
	{
		const z1::Vec3 Along = z1::Norm(z1::Sub(Mark.b, Mark.a));
		const z1::Vec3 Side = z1::Norm(z1::Cross(std::fabs(Along.y) > 0.9 ? z1::Vec3{1, 0, 0} : z1::Vec3{0, 1, 0}, Along)), Up = z1::Cross(Along, Side);
		const bool bLog = Mark.k == z1::Wood::Log;
		const double Wide = bLog ? z1::timber::R : z1::timber::PlankW / 2, Tall = bLog ? z1::timber::R : z1::timber::PlankT / 2;
		const z1::Vec3 Across = Mark.hasU ? z1::Norm(z1::Cross(Mark.u, Along)) : Side, Over = Mark.hasU ? Mark.u : Up;
		z1::Vec3 Corner[4][2];
		for (int32 I = 0; I < 4; I++)
		{
			const double X = I == 0 || I == 3 ? -Wide : Wide, Y = I < 2 ? -Tall : Tall;
			Corner[I][0] = z1::Add(z1::Add(Mark.a, Across, X), Over, Y);
			Corner[I][1] = z1::Add(z1::Add(Mark.b, Across, X), Over, Y);
			MarkLines->AddInstance(Span(Corner[I][0], Corner[I][1], 0.012, 0.012));
		}
		for (int32 I = 0; I < 4; I++)
		{
			for (int32 End = 0; End < 2; End++) MarkLines->AddInstance(Span(Corner[I][End], Corner[(I + 1) % 4][End], 0.012, 0.012));
		}
	}
}

void AZ1TimberActor::DrawMoving()
{
	MovingLogs->ClearInstances();
	MovingPlanks->ClearInstances();
	MovingEnds->ClearInstances();
	const double Now = GetWorld()->GetTimeSeconds();
	for (const auto& Pair : Moving)
	{
		if (Pair.second.bHidden && Pair.second.Motion.delay > 0) continue;
		DrawWood(Pair.first, z1::timberfx::Offset(Pair.second.Motion), Loose.count(Pair.first) > 0);
	}
	for (const auto& Pair : Shaking)
	{
		if (!Moving.count(Pair.first)) DrawWood(Pair.first, z1::timberfx::Creak(Now, Pair.first, Now - Pair.second), false);
	}
}

void AZ1TimberActor::StepEffects(const float DeltaSeconds)
{
	const double Time = GetWorld()->GetTimeSeconds();
	for (int32 I = LaterChops.Num() - 1; I >= 0; --I)
	{
		if (Time < LaterChops[I].Key) continue;
		const TSharedPtr<FJsonObject> Message = LaterChops[I].Value;
		LaterChops.RemoveAt(I);
		Chop(Message);
	}
	// wood on the move: when it arrives it makes its noise and joins the still ones
	std::vector<std::pair<int, FMove>> Done;
	for (auto& Pair : Moving)
	{
		if (z1::timberfx::Step(Pair.second.Motion, DeltaSeconds)) Done.push_back(Pair);
	}
	for (const auto& Pair : Done)
	{
		Moving.erase(Pair.first);
		bDirty = true;
		if (Pair.second.Then == 1) Landed(Pair.first);
		else if (Pair.second.Then == 2) Thud(Pair.first, Pair.second.Weight);
	}
	Bits.Step(DeltaSeconds);
	ChipBits->ClearInstances();
	DustBits->ClearInstances();
	for (const z1::timberfx::Bit& B : Bits.All())
	{
		(B.dust ? DustBits.Get() : ChipBits.Get())->AddInstance(Z1Art::Box(ToGameVec(B.at), FVector(B.size, B.size * (B.dust ? 0.5 : 0.4), B.size)));
	}
	CutLines->ClearInstances();
	for (const z1::timberfx::Dash& D : CutDashes) CutLines->AddInstance(Span(D.first, D.second, 0.018, 0.018));
	// other people's loads, following them smoothly
	TheirLoads->ClearInstances();
	TheirEnds->ClearInstances();
	const double Ease = 1 - FMath::Exp(-DeltaSeconds * 12);
	for (auto& Pair : People)
	{
		FPerson& P = Pair.Value;
		P.At = FMath::Lerp(P.At, P.To, Ease);
		P.Yaw += FMath::FindDeltaAngleRadians(P.Yaw, P.ToYaw) * Ease;
		const auto It = Others.find(Pair.Key);
		if (It == Others.end()) continue;
		std::vector<z1::Carried> Alone = It->second;
		if (Helpers.count(Pair.Key) && !Alone.empty()) Alone.pop_back(); // that one is between two shoulders
		AddLoad(TheirLoads, TheirEnds, P.At, P.Yaw, Alone);
	}
	for (const auto& Pair : Helpers) DrawShared(Pair.first, Pair.second);
}

void AZ1TimberActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Timber) return;
	if (!bKeysBound) BindKeys();
	UZ1GameSubsystem* State = GameState();
	// the camera stands back from a log on the shoulder
	const double Weight = State && HelpingWith(State->MyId) ? 0.6 : Mine.empty() ? 0.0 : Mine.front().k == z1::Wood::Log ? 0.95 : 0.5;
	ShoulderLoad += (Weight - ShoulderLoad) * (1 - FMath::Exp(-DeltaSeconds * 5));
	if (State && State->LocalPlayer.IsValid())
	{
		AddTickPrerequisiteActor(State->LocalPlayer.Get()); // the load is drawn where the shoulder is this frame
		double Slow = z1::Load(Mine).slow;
		bool bArmsFull = IsCarrying();
		if (bArmsFull && Helpers.count(State->MyId)) Slow = z1::Load(Mine, z1::Mass(Mine.back().k, Mine.back().q) / 2.0).slow;
		const auto Theirs = Others.find(HelpingWith(State->MyId));
		if (Theirs != Others.end() && !Theirs->second.empty())
		{
			const z1::Carried Top = Theirs->second.back();
			Slow = z1::Load({Top}, z1::Mass(Top.k, Top.q) / 2.0).slow;
			bArmsFull = true;
		}
		State->LocalPlayer->SetCarried(Slow, bArmsFull, ShoulderLoad);
	}
	DrawCarried();
	UpdateKeyConsume();
	StepEffects(DeltaSeconds);
	if (bDirty) { bDirty = false; Redraw(); }
	DrawMoving();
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
	Bind(TEXT("Mark"), IE_Pressed, &AZ1TimberActor::OnMark);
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
	else if (bCutHasChoices) { CutMode = (CutMode + 1) % 6; OwnSound(TEXT("pencil")); }
}
void AZ1TimberActor::OnFlip()
{
	if (!IsCarrying() || bSuspended) return;
	if (Mine.back().k == z1::Wood::Plank) Turn += PI / 2;
	else bStand = !bStand;
	Tick_ = 0;
	OwnSound(TEXT("pencil"));
}
void AZ1TimberActor::OnWheelUp() { if (IsCarrying() && !bSuspended) { Turn -= PI / 12; Tick_ = 0; OwnSound(TEXT("pencil")); } }
void AZ1TimberActor::OnWheelDown() { if (IsCarrying() && !bSuspended) { Turn += PI / 12; Tick_ = 0; OwnSound(TEXT("pencil")); } }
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

const z1::Piece* AZ1TimberActor::MarkUnder(const FZ1Aim& A) const
{
	const z1::Vec3 O = RayStart(A), End = z1::Add(O, Z1Build::ToRules(A.Dir), 5);
	const z1::Vec3 Low{A.Feet.X, A.Feet.Y + 0.7, A.Feet.Z}, High{A.Feet.X, A.Feet.Y + 1.6, A.Feet.Z};
	const z1::Piece* Best = nullptr;
	double Nearest = 2;
	for (const z1::Piece& Mark : Marks)
	{
		const z1::SegHit Hit = z1::SegSeg(Mark.a, Mark.b, O, End);
		if (Hit.d < 0.35 && Hit.t < Nearest && z1::SegSeg(Mark.a, Mark.b, Low, High).d < z1::timber::Reach - 0.15) { Best = &Mark; Nearest = Hit.t; }
	}
	return Best;
}

void AZ1TimberActor::OnMark()
{
	UZ1GameSubsystem* State = GameState();
	FZ1Aim A;
	if (!State || bSuspended || !Aim(A)) return;
	if (!IsCarrying())
	{
		if (const z1::Piece* Mark = MarkUnder(A)) State->Send(TEXT("tunplan"), WithId(Mark->id));
		return;
	}
	if (!Plan || !Plan->mark || (Plan->piece.k != z1::Wood::Log && Plan->piece.k != z1::Wood::Plank))
	{
		State->OnToast.Broadcast(Plan && Plan->why ? Str(Plan->why) : FString(TEXT("It cannot be marked out there")), TEXT("warn"));
		return;
	}
	const z1::Piece& P = Plan->piece;
	TSharedPtr<FJsonObject> Piece = MakeShared<FJsonObject>();
	Piece->SetStringField(TEXT("k"), Str(z1::WoodName(P.k)));
	Piece->SetNumberField(TEXT("q"), P.q);
	Piece->SetArrayField(TEXT("a"), JsonVec(P.a));
	Piece->SetArrayField(TEXT("b"), JsonVec(P.b));
	if (P.hasU) Piece->SetArrayField(TEXT("u"), JsonVec(P.u));
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetObjectField(TEXT("p"), Piece);
	if (State->Send(TEXT("tplan"), Body)) OwnSound(TEXT("pencil"));
	Tick_ = 0;
}

void AZ1TimberActor::Drop(bool bAll, const FVector* Throw)
{
	UZ1GameSubsystem* State = GameState();
	if (!State || Mine.empty()) return;
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	if (bAll) Body->SetNumberField(TEXT("n"), static_cast<double>(Mine.size()));
	if (Throw) Body->SetArrayField(TEXT("v"), JsonVec(Z1Build::ToRules(*Throw)));
	State->Send(TEXT("tdrop"), Body);
	OwnSound(TEXT("vault"));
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
	OwnSound(TEXT("vault"));
	LastPut = Now;
	Turn = 0;
	Plan.reset();
}
