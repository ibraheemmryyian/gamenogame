#include "Loot/Z1LootActor.h"
#include "Loot/Z1PackWidget.h"
#include "Loot/Rules/Z1LootRules.h"
#include "Building/Z1BuildingActor.h"
#include "Core/Z1Art.h"
#include "Core/Z1Coords.h"
#include "Core/Z1GameSubsystem.h"
#include "Components/InputComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"

using namespace Z1Build;

namespace
{
	AZ1BuildingActor* Builder(UWorld* World)
	{
		if (!World) return nullptr;
		for (TActorIterator<AZ1BuildingActor> It(World); It; ++It) return *It;
		return nullptr;
	}

	z1::loot::Inventory ReadInventory(const TArray<TSharedPtr<FJsonValue>>& List)
	{
		z1::loot::Inventory Inv(List.Num());
		for (int32 I = 0; I < List.Num(); I++)
		{
			const TArray<TSharedPtr<FJsonValue>>* Stack = nullptr;
			if (!List[I].IsValid() || List[I]->Type != EJson::Array || !List[I]->TryGetArray(Stack) || Stack->Num() < 2) continue;
			z1::loot::Stack& S = Inv[I];
			S.id = Std((*Stack)[0]->AsString());
			S.n = static_cast<int>((*Stack)[1]->AsNumber());
			if (Stack->Num() < 3 || (*Stack)[2]->Type != EJson::Object) continue;
			const TSharedPtr<FJsonObject> M = (*Stack)[2]->AsObject();
			S.hasMeta = true;
			double V = 0;
			if (M->TryGetNumberField(TEXT("mag"), V)) S.meta.mag = static_cast<int>(V);
			if (M->TryGetNumberField(TEXT("cond"), V)) S.meta.cond = V;
			S.meta.sup = JFlag(M, TEXT("sup"));
			S.meta.ext = JFlag(M, TEXT("ext"));
			S.meta.r = Std(JText(M, TEXT("r")));
		}
		return Inv;
	}

	std::vector<std::string> ReadWords(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		std::vector<std::string> Out;
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (O.IsValid() && O->TryGetArrayField(Key, List))
		{
			for (const TSharedPtr<FJsonValue>& V : *List) Out.push_back(Std(V->AsString()));
		}
		return Out;
	}
}

void AZ1LootActor::InitModule(UZ1GameSubsystem& Game)
{
	const FLinearColor Tiers[4] = {FLinearColor(0.35f, 0.33f, 0.28f), FLinearColor(0.15f, 0.4f, 0.2f), FLinearColor(0.1f, 0.25f, 0.6f), FLinearColor(0.75f, 0.5f, 0.05f)};
	for (const FLinearColor& C : Tiers) Finds.Add(Z1Art::Instances(this, Z1Art::Cube(), C, false, false));
	Corpses = Z1Art::Instances(this, Z1Art::Cube(), FLinearColor(0.09f, 0.05f, 0.045f));
	Game.OnMessage.AddUObject(this, &AZ1LootActor::HandleMessage);
}

void AZ1LootActor::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Widget.IsValid() && GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
	Widget.Reset();
	Super::EndPlay(Reason);
}

void AZ1LootActor::SetLoot(const TSharedPtr<FJsonObject>& M)
{
	FItem I;
	I.Item = JText(M, TEXT("item"));
	I.N = static_cast<int32>(JNum(M, TEXT("n"), 1));
	I.At = FVector(JNum(M, TEXT("x")), JNum(M, TEXT("y")), JNum(M, TEXT("z")));
	I.bOwned = !JText(M, TEXT("own")).IsEmpty();
	Items.Add(static_cast<int32>(JNum(M, TEXT("id"))), I);
	bDirtyWorld = true;
}

void AZ1LootActor::SetCorpse(const TSharedPtr<FJsonObject>& M)
{
	FBody B;
	B.At = FVector(JNum(M, TEXT("x")), JNum(M, TEXT("y")), JNum(M, TEXT("z")));
	B.Name = JText(M, TEXT("name"));
	B.Yaw = JNum(M, TEXT("yaw"));
	const int32 Id = static_cast<int32>(JNum(M, TEXT("id")));
	Bodies.Add(Id, B);
	bDirtyWorld = true;
	const TArray<TSharedPtr<FJsonValue>>* Store = nullptr;
	if (M->TryGetArrayField(TEXT("store"), Store)) OpenBox(Id, B.Name.IsEmpty() ? FString(TEXT("On the body")) : TEXT("What ") + B.Name + TEXT(" carried"), *Store);
}

void AZ1LootActor::OpenBox(int32 Id, const FString& Name, const TArray<TSharedPtr<FJsonValue>>& Store)
{
	if (Pack.BoxId != Id && Wanted != Id) return;
	const bool bNew = Pack.BoxId != Id;
	Wanted = 0;
	Pack.BoxId = Id;
	Pack.BoxName = Name;
	Pack.Box = ReadInventory(Store);
	bDirtyScreen = true;
	if (bNew) Open(EZ1Book::Pack);
}

void AZ1LootActor::ReadYou()
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game || !Game->You.IsValid()) return;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (Game->You->TryGetArrayField(TEXT("inv"), List)) Pack.Inv = ReadInventory(*List);
	Pack.Slot = static_cast<int32>(JNum(Game->You, TEXT("slot"), -1));
	bDirtyScreen = true;
}

void AZ1LootActor::ReadProg(const TSharedPtr<FJsonObject>& Prog)
{
	if (!Prog.IsValid()) return;
	Pack.Known = ReadWords(Prog, TEXT("known"));
	const TSharedPtr<FJsonObject>* O = nullptr;
	if (Prog->TryGetObjectField(TEXT("skills"), O)) Pack.Skills = {JNum(*O, TEXT("scav")), JNum(*O, TEXT("craft")), JNum(*O, TEXT("med"))};
	if (Prog->TryGetObjectField(TEXT("record"), O))
	{
		z1::loot::Record& R = Pack.Record;
		auto I = [O](const TCHAR* Key) { return static_cast<int>(JNum(*O, Key)); };
		R.deaths = I(TEXT("deaths")); R.searched = I(TEXT("searched")); R.made = I(TEXT("made")); R.mended = I(TEXT("mended"));
		R.learned = I(TEXT("learned")); R.rare = I(TEXT("rare")); R.downtown = I(TEXT("downtown")); R.military = I(TEXT("military")); R.floor = I(TEXT("floor"));
		R.bestDays = JNum(*O, TEXT("bestDays"));
		R.totalDays = JNum(*O, TEXT("totalDays"));
		R.built = ReadWords(*O, TEXT("built"));
		R.done = ReadWords(*O, TEXT("done"));
	}
	bDirtyScreen = true;
}

void AZ1LootActor::HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& M)
{
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	const TSharedPtr<FJsonObject>* O = nullptr;
	if (Type == TEXT("welcome"))
	{
		Items.Reset();
		Bodies.Reset();
		Close();
		if (M->TryGetArrayField(TEXT("loot"), List))
		{
			for (const TSharedPtr<FJsonValue>& V : *List) SetLoot(V->AsObject());
		}
		if (M->TryGetArrayField(TEXT("corpses"), List))
		{
			for (const TSharedPtr<FJsonValue>& V : *List) SetCorpse(V->AsObject());
		}
		if (M->TryGetObjectField(TEXT("you"), O) && (*O)->TryGetObjectField(TEXT("prog"), O)) ReadProg(*O);
		ReadYou();
		bDirtyWorld = true;
	}
	else if (Type == TEXT("you") || Type == TEXT("spawned")) ReadYou();
	else if (Type == TEXT("prog")) ReadProg(M);
	else if (Type == TEXT("loot")) SetLoot(M);
	else if (Type == TEXT("lootGone")) { Items.Remove(static_cast<int32>(JNum(M, TEXT("id")))); bDirtyWorld = true; }
	else if (Type == TEXT("corpse")) SetCorpse(M);
	else if (Type == TEXT("corpseGone"))
	{
		const int32 Id = static_cast<int32>(JNum(M, TEXT("id")));
		Bodies.Remove(Id);
		if (Pack.BoxId == Id) Close();
		bDirtyWorld = true;
	}
	else if (Type == TEXT("struct") && M->TryGetArrayField(TEXT("store"), List))
	{
		const z1::build::Buildable* Def = z1::build::Find(Std(JText(M, TEXT("def"))));
		OpenBox(static_cast<int32>(JNum(M, TEXT("id"))), Def ? Str(Def->name) : FString(TEXT("Crate")), *List);
	}
	else if (Type == TEXT("structGone") && Pack.BoxId == static_cast<int32>(JNum(M, TEXT("id")))) Close();
	else if (Type == TEXT("dead"))
	{
		if (M->TryGetObjectField(TEXT("prog"), O)) ReadProg(*O);
		BusyText.Empty();
		Close();
	}
}

void AZ1LootActor::Gather(const FZ1Aim& A, TArray<FZ1Target>& Out)
{
	TWeakObjectPtr<UZ1GameSubsystem> Game = GameState();
	TWeakObjectPtr<AZ1LootActor> Self = this;
	auto Ask = [Game](const TCHAR* Kind, int32 Id)
	{
		if (!Game.IsValid()) return;
		TSharedPtr<FJsonObject> Body = WithId(Id);
		Body->SetStringField(TEXT("kind"), Kind);
		Game->Send(TEXT("interact"), Body);
	};
	for (const auto& Pair : Items)
	{
		const FItem& I = Pair.Value;
		if (FMath::Abs(I.At.X - A.Feet.X) >= 3 || FMath::Abs(I.At.Z - A.Feet.Z) >= 3) continue;
		FZ1Target T;
		if (!T.Judge(A, I.At + FVector(0, 0.1, 0), 2.4, 0.55)) continue;
		const int32 Id = Pair.Key;
		const z1::loot::ItemDef* Def = z1::loot::FindItem(Std(I.Item));
		const FString Name = (Def ? Str(Def->name) : I.Item) + (I.N > 1 ? FString::Printf(TEXT(" x%d"), I.N) : FString());
		T.Key = FString::Printf(TEXT("loot:%d"), Id);
		T.Text = I.bOwned ? FString::Printf(TEXT("Steal %s. This belongs to Haven"), *Name) : FString::Printf(TEXT("Take %s"), *Name);
		T.Hold = I.bOwned ? 0.6f : 0.25f;
		T.Act = [Ask, Id]() { Ask(TEXT("loot"), Id); };
		Out.Add(MoveTemp(T));
	}
	for (const auto& Pair : Bodies)
	{
		const FBody& B = Pair.Value;
		if (FMath::Abs(B.At.X - A.Feet.X) >= 3 || FMath::Abs(B.At.Z - A.Feet.Z) >= 3) continue;
		FZ1Target T;
		if (!T.Judge(A, B.At + FVector(0, 0.25, 0), 2.4, 0.8)) continue;
		const int32 Id = Pair.Key;
		T.Key = FString::Printf(TEXT("corpse:%d"), Id);
		T.Text = B.Name.IsEmpty() ? FString(TEXT("Search the body")) : TEXT("Search the body of ") + B.Name;
		T.Hold = 0.6f;
		T.Act = [Ask, Self, Id]()
		{
			if (Self.IsValid()) Self->WantBox(Id);
			Ask(TEXT("corpse"), Id);
		};
		Out.Add(MoveTemp(T));
	}
}

bool AZ1LootActor::GetPrompt(FZ1Prompt& Out) const
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0;
	if (BusyText.IsEmpty() || Now >= BusyFrom + BusyFor) return false;
	Out.Text = BusyText;
	Out.Progress = static_cast<float>((Now - BusyFrom) / BusyFor);
	return true;
}

void AZ1LootActor::Redraw()
{
	for (UInstancedStaticMeshComponent* C : Finds) C->ClearInstances();
	Corpses->ClearInstances();
	for (const auto& Pair : Items)
	{
		const int32 Tier = FMath::Clamp(z1::loot::TierOf(Std(Pair.Value.Item)), 0, Finds.Num() - 1);
		Finds[Tier]->AddInstance(Z1Art::Box(Pair.Value.At + FVector(0, 0.08, 0), FVector(0.28, 0.14, 0.2), static_cast<double>(Pair.Key * 47 % 360)));
	}
	for (const auto& Pair : Bodies)
	{
		Corpses->AddInstance(Z1Art::Box(Pair.Value.At + FVector(0, 0.14, 0), FVector(1.7, 0.28, 0.55), Z1Coords::YawToUE(Pair.Value.Yaw)));
	}
}

void AZ1LootActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Corpses) return;
	if (!bKeysBound) BindKeys();
	if (bDirtyWorld) { bDirtyWorld = false; Redraw(); }
	UZ1GameSubsystem* Game = GameState();
	if (!Widget.IsValid() || !Game) return;
	// walked away from the crate or the body
	if (Pack.BoxId)
	{
		const AZ1BuildingActor* Build = Builder(GetWorld());
		FVector At = Game->ViewerGamePos();
		if (const FBody* B = Bodies.Find(Pack.BoxId)) At = B->At;
		else if (Build && Build->GetStructs())
		{
			for (const z1::build::Struct& S : *Build->GetStructs())
			{
				if (S.id != Pack.BoxId) continue;
				const z1::build::Centre C = z1::build::CentreOf(S, Game->Rules());
				At = FVector(C.x, C.y, C.z);
			}
		}
		const FVector Me = Game->ViewerGamePos();
		if (FMath::Sqrt(FMath::Square(At.X - Me.X) + FMath::Square(At.Z - Me.Z)) > 4.5) { Close(); return; }
	}
	if (bDirtyScreen)
	{
		bDirtyScreen = false;
		const AZ1BuildingActor* Build = Builder(GetWorld());
		Pack.bNearBench = Build && Build->NearBench();
		Widget->Rebuild();
	}
}

void AZ1LootActor::BindKeys()
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC) return;
	EnableInput(PC);
	if (!InputComponent) return;
	bKeysBound = true;
	InputComponent->BindAction(TEXT("Pack"), IE_Pressed, this, &AZ1LootActor::OnPackKey).bConsumeInput = false;
	InputComponent->BindAction(TEXT("Build"), IE_Pressed, this, &AZ1LootActor::OnBuildKey).bConsumeInput = false;
	InputComponent->BindAction(TEXT("Journal"), IE_Pressed, this, &AZ1LootActor::OnRoadKey).bConsumeInput = false;
}

void AZ1LootActor::OnPackKey() { Open(EZ1Book::Pack); }
void AZ1LootActor::OnBuildKey() { Open(EZ1Book::Plans); }
void AZ1LootActor::OnRoadKey() { Open(EZ1Book::Road); }

void AZ1LootActor::Open(EZ1Book NewPage)
{
	Book = NewPage;
	bDirtyScreen = true;
	if (Widget.IsValid() || !GEngine || !GEngine->GameViewport) return;
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC) return;
	Sel = -1;
	ReadYou();
	const AZ1BuildingActor* Build = Builder(GetWorld());
	Pack.bNearBench = Build && Build->NearBench();
	Widget = SNew(SZ1Pack, this);
	GEngine->GameViewport->AddViewportWidgetContent(Widget.ToSharedRef(), 20);
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Widget);
	PC->SetInputMode(Mode);
	PC->bShowMouseCursor = true;
}

void AZ1LootActor::Close()
{
	Pack.BoxId = 0;
	Pack.Box.clear();
	if (!Widget.IsValid()) return;
	if (GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
	Widget.Reset();
	if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor = false;
	}
}

void AZ1LootActor::ShowPage(EZ1Book NewPage)
{
	Book = NewPage;
	bDirtyScreen = true;
}

void AZ1LootActor::Select(int32 Index, bool bInBox)
{
	Sel = Index;
	bSelBox = bInBox;
	bDirtyScreen = true;
}

void AZ1LootActor::SendStore(bool bOut, int32 Index, int32 Count)
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game || !Pack.BoxId) return;
	TSharedPtr<FJsonObject> Body = WithId(Pack.BoxId);
	Body->SetStringField(TEXT("dir"), bOut ? TEXT("out") : TEXT("in"));
	Body->SetNumberField(TEXT("i"), Index);
	Body->SetNumberField(TEXT("n"), Count);
	Game->Send(TEXT("store"), Body);
}

void AZ1LootActor::TakeAll()
{
	for (int32 I = 0; I < static_cast<int32>(Pack.Box.size()); I++)
	{
		if (!Pack.Box[I].Empty()) SendStore(true, I, Pack.Box[I].n);
	}
}

void AZ1LootActor::Act(const FString& Verb)
{
	UZ1GameSubsystem* Game = GameState();
	const z1::loot::Inventory& From = bSelBox ? Pack.Box : Pack.Inv;
	if (!Game || Sel < 0 || Sel >= static_cast<int32>(From.size()) || From[Sel].Empty()) return;
	const z1::loot::Stack S = From[Sel];
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	auto Move = [this, Game](int32 To, int32 N)
	{
		TSharedPtr<FJsonObject> M = MakeShared<FJsonObject>();
		M->SetNumberField(TEXT("from"), Sel);
		M->SetNumberField(TEXT("to"), To);
		if (N > 0) M->SetNumberField(TEXT("n"), N);
		Game->Send(TEXT("move"), M);
	};
	if (Verb == TEXT("take")) SendStore(true, Sel, S.n);
	else if (Verb == TEXT("store")) SendStore(false, Sel, S.n);
	else if (Verb == TEXT("use"))
	{
		Body->SetNumberField(TEXT("i"), Sel);
		Game->Send(TEXT("use"), Body);
		const z1::loot::ItemDef* D = z1::loot::FindItem(S.id);
		if (D)
		{
			BusyText = TEXT("Using ") + Str(D->name);
			BusyFrom = GetWorld()->GetTimeSeconds();
			BusyFor = D->use > 0 ? D->use : 1.2;
		}
		Close();
	}
	else if (Verb == TEXT("attach") || Verb == TEXT("unsup") || Verb == TEXT("unext"))
	{
		Body->SetNumberField(TEXT("i"), Verb == TEXT("attach") ? Sel : Verb == TEXT("unsup") ? -1 : -2);
		Game->Send(TEXT("attach"), Body);
	}
	else if (Verb == TEXT("hold"))
	{
		Body->SetNumberField(TEXT("slot"), Sel);
		Game->Send(TEXT("equip"), Body);
		Close();
	}
	else if (Verb == TEXT("drop"))
	{
		Body->SetNumberField(TEXT("i"), Sel);
		Body->SetNumberField(TEXT("n"), S.n);
		Game->Send(TEXT("drop"), Body);
	}
	else if (Verb == TEXT("belt"))
	{
		int32 To = -1;
		for (int32 I = 0; I < z1::loot::BeltSlots && To < 0; I++)
		{
			if (Pack.Inv[I].Empty()) To = I;
		}
		Move(To >= 0 ? To : Pack.Slot >= 0 ? Pack.Slot : z1::loot::BeltSlots - 1, 0);
	}
	else if (Verb == TEXT("split"))
	{
		int32 To = -1;
		for (int32 I = z1::loot::BeltSlots; I < static_cast<int32>(Pack.Inv.size()) && To < 0; I++)
		{
			if (Pack.Inv[I].Empty()) To = I;
		}
		for (int32 I = 0; I < z1::loot::BeltSlots && To < 0; I++)
		{
			if (Pack.Inv[I].Empty()) To = I;
		}
		if (To >= 0) Move(To, FMath::Max(1, S.n / 2));
	}
}

void AZ1LootActor::Craft(const std::string& Recipe)
{
	UZ1GameSubsystem* Game = GameState();
	const z1::loot::Recipe* R = z1::loot::FindRecipe(Recipe);
	if (!Game || !R) return;
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("id"), Str(Recipe));
	Game->Send(TEXT("craft"), Body);
	const z1::loot::ItemDef* D = z1::loot::FindItem(R->out.item);
	BusyText = TEXT("Making ") + (D ? Str(D->name) : Str(R->out.item));
	BusyFrom = GetWorld()->GetTimeSeconds();
	BusyFor = R->time;
	Close();
}

void AZ1LootActor::Plan(const FString& Def)
{
	Close();
	if (AZ1BuildingActor* Build = Builder(GetWorld())) Build->StartPlan(Def);
}
