// State, messages, keys and E. The screens are in Z1BookScreens.cpp and Z1Talk.cpp.
#include "Book/Z1BookModule.h"
#include "Core/Z1GameSubsystem.h"
#include "Core/Z1PlayerPawnBase.h"
#include "Net/Z1NetSubsystem.h"
#include "Online/Z1Panel.h"
#include "UI/Z1HUD.h"
#include "UI/Z1Menus.h"
#include "Components/InputComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Widgets/Layout/SBox.h"

using namespace Z1Panel;

namespace
{
	TSharedPtr<FJsonObject> Object(const TSharedPtr<FJsonObject>& From, const TCHAR* Key)
	{
		const TSharedPtr<FJsonObject>* Found = nullptr;
		return From.IsValid() && From->TryGetObjectField(Key, Found) ? *Found : MakeShared<FJsonObject>();
	}
	double Number(const FJsonObject& From, const TCHAR* Key, double Fallback = 0)
	{
		double V = Fallback;
		From.TryGetNumberField(Key, V);
		return V;
	}
	FString Text(const FJsonObject& From, const TCHAR* Key)
	{
		FString V;
		From.TryGetStringField(Key, V);
		return V;
	}
	// flags arrive as true or 1
	bool Truthy(const FJsonObject& From, const TCHAR* Key)
	{
		const TSharedPtr<FJsonValue> V = From.TryGetField(Key);
		if (!V.IsValid()) return false;
		if (V->Type == EJson::Boolean) return V->AsBool();
		if (V->Type == EJson::Number) return V->AsNumber() != 0;
		return false;
	}

	// [id, n, meta] or null
	z1::book::Slot ReadSlot(const TSharedPtr<FJsonValue>& Value, int32 MetaAt = 2)
	{
		z1::book::Slot S;
		if (!Value.IsValid() || Value->Type != EJson::Array) return S;
		const TArray<TSharedPtr<FJsonValue>>& Parts = Value->AsArray();
		if (Parts.Num() < 2) return S;
		S.Id = Utf8(Parts[0]->AsString());
		S.N = static_cast<int>(Parts[1]->AsNumber());
		if (Parts.Num() > MetaAt && Parts[MetaAt].IsValid() && Parts[MetaAt]->Type == EJson::Object)
		{
			const FJsonObject& Meta = *Parts[MetaAt]->AsObject();
			S.Cond = Number(Meta, TEXT("cond"), 100);
			S.Mag = static_cast<int>(Number(Meta, TEXT("mag"), -1));
			S.Sup = Truthy(Meta, TEXT("sup"));
			S.Ext = Truthy(Meta, TEXT("ext"));
			S.Teaches = Utf8(Text(Meta, TEXT("r")));
		}
		return S;
	}
	z1::book::Inventory ReadInventory(const TArray<TSharedPtr<FJsonValue>>& List)
	{
		z1::book::Inventory Out;
		for (const TSharedPtr<FJsonValue>& Value : List) Out.push_back(ReadSlot(Value));
		return Out;
	}
}

void AZ1BookModule::InitModule(UZ1GameSubsystem& Game)
{
	LoadCatalog(Game);
	Game.OnMessage.AddUObject(this, &AZ1BookModule::HandleMessage);
	Game.Net()->OnStatus.AddUObject(this, &AZ1BookModule::HandleStatus);
	Game.Net()->OnActors.AddUObject(this, &AZ1BookModule::HandleActors);

	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		EnableInput(PC);
		if (InputComponent)
		{
			InputComponent->BindAction(TEXT("Pack"), IE_Pressed, this, &AZ1BookModule::PressPack);
			InputComponent->BindAction(TEXT("Journal"), IE_Pressed, this, &AZ1BookModule::PressJournal);
			InputComponent->BindAction(TEXT("Map"), IE_Pressed, this, &AZ1BookModule::PressMap);
			// only to know that E was pressed (a box that arrives just after was asked for); the pawn still gets it
			InputComponent->BindAction(TEXT("Interact"), IE_Pressed, this, &AZ1BookModule::NoteInteract).bConsumeInput = false;
		}
	}
}

void AZ1BookModule::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Panel.IsValid() && GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Panel.ToSharedRef());
	Panel.Reset();
	Super::EndPlay(Reason);
}

void AZ1BookModule::LoadCatalog(UZ1GameSubsystem& Game)
{
	using z1::book::ItemDef;
	using z1::book::Recipe;
	using z1::book::Stage;
	const TSharedPtr<FJsonObject> Items = Object(Game.Tables, TEXT("items"));
	const TSharedPtr<FJsonObject> AllItems = Object(Items, TEXT("ITEMS"));
	for (const auto& Pair : AllItems->Values)
	{
		const TSharedPtr<FJsonObject> From = Pair.Value->AsObject();
		if (!From.IsValid()) continue;
		const FJsonObject& F = *From;
		ItemDef D;
		D.Id = Utf8(Text(F, TEXT("id"))); D.Name = Utf8(Text(F, TEXT("name"))); D.Kind = Utf8(Text(F, TEXT("kind"))); D.Ammo = Utf8(Text(F, TEXT("ammo")));
		D.Weight = Number(F, TEXT("weight")); D.Dmg = Number(F, TEXT("dmg")); D.Range = Number(F, TEXT("range")); D.Rate = Number(F, TEXT("rate"));
		D.Stamina = Number(F, TEXT("stamina")); D.Food = Number(F, TEXT("food")); D.Water = Number(F, TEXT("water")); D.Heal = Number(F, TEXT("heal"));
		D.Repair = Number(F, TEXT("repair")); D.MagX = Number(F, TEXT("magX"), 1); D.Fuel = Number(F, TEXT("fuel")); D.Wear = Number(F, TEXT("wear"));
		D.Stack = static_cast<int>(Number(F, TEXT("stack"), 1)); D.Mag = static_cast<int>(Number(F, TEXT("mag"))); D.Pellets = static_cast<int>(Number(F, TEXT("pellets")));
		D.StopsBleed = Truthy(F, TEXT("stopsBleed")); D.Cures = Truthy(F, TEXT("cures")); D.StealthKill = Truthy(F, TEXT("stealthKill"));
		D.Chop = Truthy(F, TEXT("chop")); D.Build = Truthy(F, TEXT("build")); D.Suppressible = Truthy(F, TEXT("suppressible"));
		const TArray<TSharedPtr<FJsonValue>>* Fits = nullptr;
		if (F.TryGetArrayField(TEXT("fits"), Fits)) for (const TSharedPtr<FJsonValue>& V : *Fits) D.Fits.push_back(Utf8(V->AsString()));
		Catalog.Items[D.Id] = D;
	}
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (Items->TryGetArrayField(TEXT("RECIPES"), List))
	{
		for (const TSharedPtr<FJsonValue>& Value : *List)
		{
			const FJsonObject& F = *Value->AsObject();
			Recipe R;
			R.Id = Utf8(Text(F, TEXT("id"))); R.Noise = Utf8(Text(F, TEXT("noise"))); R.Time = Number(F, TEXT("time"));
			R.Bench = Truthy(F, TEXT("bench")); R.Learn = Truthy(F, TEXT("learn"));
			const TArray<TSharedPtr<FJsonValue>>* Out = nullptr;
			if (F.TryGetArrayField(TEXT("out"), Out) && Out->Num() == 2) { R.Out = Utf8((*Out)[0]->AsString()); R.OutN = static_cast<int>((*Out)[1]->AsNumber()); }
			const TSharedPtr<FJsonObject> Wants = Object(Value->AsObject(), TEXT("in"));
			for (const auto& In : Wants->Values) R.In.push_back({Utf8(FString(*In.Key)), static_cast<int>(In.Value->AsNumber())});
			Catalog.Recipes.push_back(R);
		}
	}
	if (Items->HasField(TEXT("MAX_WEIGHT"))) Catalog.MaxWeight = Number(*Items, TEXT("MAX_WEIGHT"), 42);

	const TSharedPtr<FJsonObject> Loot = Object(Game.Tables, TEXT("loot"));
	const TSharedPtr<FJsonObject> Tiers = Object(Loot, TEXT("TIER"));
	for (const auto& Pair : Tiers->Values) Catalog.Tier[Utf8(FString(*Pair.Key))] = static_cast<int>(Pair.Value->AsNumber());
	if (Loot->TryGetArrayField(TEXT("RARITY"), List)) for (const TSharedPtr<FJsonValue>& V : *List) Catalog.Rarity.push_back(Utf8(V->AsString()));

	const TSharedPtr<FJsonObject> Progress = Object(Game.Tables, TEXT("progress"));
	if (Progress->TryGetArrayField(TEXT("STAGES"), List))
	{
		for (const TSharedPtr<FJsonValue>& Value : *List)
		{
			const FJsonObject& F = *Value->AsObject();
			Stage S;
			S.Rank = Utf8(Text(F, TEXT("rank"))); S.About = Utf8(Text(F, TEXT("about")));
			const TArray<TSharedPtr<FJsonValue>>* Sub = nullptr;
			if (F.TryGetArrayField(TEXT("kit"), Sub))
				for (const TSharedPtr<FJsonValue>& V : *Sub)
				{
					const TArray<TSharedPtr<FJsonValue>>& K = V->AsArray();
					if (K.Num() == 2) S.Kit.push_back({Utf8(K[0]->AsString()), static_cast<int>(K[1]->AsNumber())});
				}
			if (F.TryGetArrayField(TEXT("milestones"), Sub))
				for (const TSharedPtr<FJsonValue>& V : *Sub)
				{
					const FJsonObject& M = *V->AsObject();
					S.Milestones.push_back({Utf8(Text(M, TEXT("id"))), Utf8(Text(M, TEXT("text"))), static_cast<int>(Number(M, TEXT("goal"), 1))});
				}
			Catalog.Stages.push_back(S);
		}
	}
	const TSharedPtr<FJsonObject> Fields = Object(Progress, TEXT("COUNTS"));
	for (const auto& Pair : Fields->Values) Catalog.Counts[Utf8(FString(*Pair.Key))] = Utf8(Pair.Value->AsString());
	const TSharedPtr<FJsonObject> Trades = Object(Progress, TEXT("SKILLS"));
	for (const auto& Pair : Trades->Values)
	{
		const FJsonObject& F = *Pair.Value->AsObject();
		Catalog.Skills.push_back({Utf8(FString(*Pair.Key)), Utf8(Text(F, TEXT("name"))), Utf8(Text(F, TEXT("does")))});
	}
	if (Progress->TryGetArrayField(TEXT("LEVELS"), List)) for (const TSharedPtr<FJsonValue>& V : *List) Catalog.Levels.push_back(V->AsNumber());
	Catalog.MaxLevel = static_cast<int>(Number(*Progress, TEXT("MAX_LEVEL"), 5));
	Catalog.KeepOnDeath = Number(*Progress, TEXT("KEEP_ON_DEATH"), 0.5);

	const TSharedPtr<FJsonObject> Carry = Object(Object(Game.Tables, TEXT("noise")), TEXT("NOISE"));
	const TPair<const TCHAR*, const TCHAR*> Loud[] = {{TEXT("walk"), TEXT("Jogging")}, {TEXT("run"), TEXT("Running")}, {TEXT("glass"), TEXT("Breaking glass")},
		{TEXT("chop"), TEXT("Felling a tree")}, {TEXT("pistol_suppressed"), TEXT("Suppressed pistol")}, {TEXT("generator"), TEXT("Generator")},
		{TEXT("pistol"), TEXT("Pistol")}, {TEXT("rifle"), TEXT("Rifle")}, {TEXT("explosion"), TEXT("Explosion")}};
	for (const auto& L : Loud) Noises.Emplace(L.Value, Number(*Carry, L.Key));
}

void AZ1BookModule::ReadProg(const FJsonObject& Prog)
{
	bGoalDirty = true;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (Prog.TryGetArrayField(TEXT("known"), List))
	{
		Known.clear();
		for (const TSharedPtr<FJsonValue>& V : *List) Known.push_back(Utf8(V->AsString()));
	}
	const TSharedPtr<FJsonObject>* Sub = nullptr;
	if (Prog.TryGetObjectField(TEXT("skills"), Sub))
	{
		for (const auto& Pair : (*Sub)->Values) Skills[Utf8(FString(*Pair.Key))] = Pair.Value->AsNumber();
	}
	if (Prog.TryGetObjectField(TEXT("record"), Sub))
	{
		Record = z1::book::Record();
		for (const auto& Pair : (*Sub)->Values)
		{
			if (Pair.Value->Type == EJson::Number) Record.Counts[Utf8(FString(*Pair.Key))] = Pair.Value->AsNumber();
		}
		if ((*Sub)->TryGetArrayField(TEXT("done"), List)) for (const TSharedPtr<FJsonValue>& V : *List) Record.Done.push_back(Utf8(V->AsString()));
	}
}

void AZ1BookModule::Log(const FString& Kind, const FString& Line, const FString& Note)
{
	const UZ1GameSubsystem* Game = GameState();
	Journal.Add({Kind, Line, Note, Game ? Game->Day : 1, Game ? Game->Hour : 0.0});
	if (Journal.Num() > 120) Journal.RemoveAt(0);
	if (View == EView::Journal) bDirty = true;
}

// only workbenches matter here: crafting by one opens more recipes
void AZ1BookModule::HandleStruct(const FJsonObject& S)
{
	const int32 Id = static_cast<int32>(Number(S, TEXT("id")));
	if (Text(S, TEXT("def")) == TEXT("workbench") && Number(S, TEXT("done")) >= Number(S, TEXT("need"), 1))
	{
		// its middle: 2 x 1 cells from the corner, turned a quarter for odd rot
		const bool bTurned = (static_cast<int32>(Number(S, TEXT("rot"))) & 1) != 0;
		Benches.Add(Id, {Number(S, TEXT("x")) + (bTurned ? 0.5 : 1.0) - z1::MAP_HALF, Number(S, TEXT("z")) + (bTurned ? 1.0 : 0.5) - z1::MAP_HALF});
	}
}

bool AZ1BookModule::NearBench() const
{
	const UZ1GameSubsystem* Game = GameState();
	if (!Game) return false;
	const FVector Me = Game->ViewerGamePos();
	for (const auto& Pair : Benches)
	{
		if (FMath::Square(Pair.Value.X - Me.X) + FMath::Square(Pair.Value.Z - Me.Z) < 4.4 * 4.4) return true;
	}
	return false;
}

void AZ1BookModule::HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message)
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game || !Message.IsValid()) return;
	const FJsonObject& M = *Message;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	const TSharedPtr<FJsonObject>* Sub = nullptr;

	auto ReadFactions = [this](const TSharedPtr<FJsonObject>& From)
	{
		Factions.Reset();
		for (const auto& Pair : From->Values)
		{
			const TSharedPtr<FJsonObject> F = Pair.Value->AsObject();
			if (F.IsValid()) Factions.Add(FString(*Pair.Key), {Text(*F, TEXT("name")), Text(*F, TEXT("standing")), Number(*F, TEXT("rep"))});
		}
	};
	// a box the server has just opened for us, or news of the one already open
	auto Store = [this, &M, &List](bool bCorpse, const FString& Name)
	{
		if (!M.TryGetArrayField(TEXT("store"), List)) return;
		const int32 Id = static_cast<int32>(Number(M, TEXT("id")));
		const bool bOpenAlready = bHasBox && Box.Id == Id && View == EView::Pack;
		if (!bOpenAlready && (GetWorld()->GetTimeSeconds() - LastInteract > 4.0 || MenusOpen(GetWorld()))) return;
		Box = {Id, Name, bCorpse, ReadInventory(*List)};
		bHasBox = true;
		if (bOpenAlready) { bDirty = true; return; }
		LastInteract = -100;
		Sound(TEXT("loot"));
		Open(EView::Pack);
	};

	if (Type == TEXT("welcome"))
	{
		Benches.Reset();
		Agitation.Reset();
		EventTexts.Reset();
		Story = FStory();   // this server's story follows the welcome
		CallLeft = 0;
		bGoalDirty = true;
		// another server is another life: its journal starts empty. A reconnect keeps it.
		const UZ1GameSubsystem* Session = GameState();
		if (Session && Session->Net()->Url != JournalServer)
		{
			JournalServer = Session->Net()->Url;
			Journal.Reset();
		}
		if (M.TryGetArrayField(TEXT("structs"), List)) for (const TSharedPtr<FJsonValue>& V : *List) HandleStruct(*V->AsObject());
		if (M.TryGetObjectField(TEXT("factions"), Sub)) ReadFactions(*Sub);
		if (M.TryGetObjectField(TEXT("you"), Sub) && (*Sub)->HasField(TEXT("prog"))) ReadProg(*Object(*Sub, TEXT("prog")));
		NoteSeed = static_cast<uint32>(Number(M, TEXT("seed")));
		LoadNotes();
		bHasBox = false;
		if (View == EView::Talk || View == EView::Trade) Close(false);
		bDirty = View != EView::None;
	}
	else if (Type == TEXT("you"))
	{
		if (M.TryGetObjectField(TEXT("prog"), Sub)) ReadProg(**Sub);
		if ((M.HasField(TEXT("inv")) || M.HasField(TEXT("prog"))) && (View == EView::Pack || View == EView::Trade || View == EView::Road)) bDirty = true;
	}
	else if (Type == TEXT("spawned"))
	{
		if (M.TryGetObjectField(TEXT("you"), Sub) && (*Sub)->HasField(TEXT("prog"))) ReadProg(*Object(*Sub, TEXT("prog")));
	}
	else if (Type == TEXT("prog"))
	{
		ReadProg(M);
		if (View == EView::Pack || View == EView::Road) bDirty = true;
	}
	else if (Type == TEXT("dead"))
	{
		if (M.TryGetObjectField(TEXT("prog"), Sub)) ReadProg(**Sub);
		const FString By = Text(M, TEXT("by"));
		Log(TEXT("death"), By.IsEmpty() ? FString(TEXT("Died")) : TEXT("Killed by ") + By);
		CallLeft = 0;
		Close(false);
	}
	else if (Type == TEXT("story"))
	{
		// the mark moves about as you do: the page is only redrawn when its words change
		auto Words = [this]()
		{
			FString All = Story.Title + Story.Next;
			for (const FStoryGoal& G : Story.Goals) All += FString::Printf(TEXT("%s%d"), *G.Text, G.Have);
			for (const FString& L : Story.Extra) All += L;
			for (const FString& L : Story.Book) All += L;
			return All;
		};
		const FString Before = Words();
		ReadStory(M);
		if (View == EView::Road && Words() != Before) bDirty = true;
	}
	else if (Type == TEXT("storyBeat"))
	{
		const FString Title = Text(M, TEXT("title")), Line = Text(M, TEXT("text"));
		Log(TEXT("story"), Title + TEXT(". ") + Line);
		// quiet ones are only written down
		if (!Truthy(M, TEXT("quiet")))
		{
			if (AZ1HUD* H = Hud(GetWorld())) H->ShowCard(Title, Line, Text(M, TEXT("hint")));
			Sound(TEXT("toll"));
		}
	}
	else if (Type == TEXT("storyCall"))
	{
		CallTotal = CallLeft = FMath::Max(0.1, Number(M, TEXT("s"), 10));
		CallText = Text(M, TEXT("text"));
		CallFrom = Game->ViewerGamePos();
	}
	else if (Type == TEXT("hurt"))
	{
		CallLeft = 0;   // the server drops it too
	}
	else if (Type == TEXT("rank"))
	{
		const FString Name = Text(M, TEXT("name"));
		const int32 Rank = static_cast<int32>(Number(M, TEXT("rank")));
		AZ1HUD* H = Hud(GetWorld());
		if (H && Rank > 0 && Rank < static_cast<int32>(Catalog.Stages.size()))
		{
			const z1::book::Stage& S = Catalog.Stages[Rank];
			H->ShowCard(FString::Printf(TEXT("You are now a %s"), *Name), Str(S.About), KitLine(S));
		}
		else Game->OnToast.Broadcast(FString::Printf(TEXT("You are now a %s. Fresh starts get more kit"), *Name), TEXT("good"));
		Log(TEXT("rank"), TEXT("You became a ") + Name);
		Sound(TEXT("toll"));
	}
	else if (Type == TEXT("rep"))
	{
		const FString Id = Text(M, TEXT("faction"));
		FFaction& F = Factions.FindOrAdd(Id);
		if (F.Name.IsEmpty()) F.Name = Id;
		const double Value = Number(M, TEXT("value"));
		const bool bUp = Value > F.Rep;
		F.Rep = Value;
		F.Standing = Text(M, TEXT("standing"));
		const FString Why = Text(M, TEXT("why"));
		if (!Why.IsEmpty())
		{
			Game->OnToast.Broadcast(Why, bUp ? TEXT("good") : TEXT("bad"));
			Log(TEXT("rep"), Why, FString::Printf(TEXT("%s now rates you %d"), *F.Name, FMath::RoundToInt(Value)));
		}
	}
	else if (Type == TEXT("factions"))
	{
		if (M.TryGetObjectField(TEXT("factions"), Sub)) ReadFactions(*Sub);
		if (View == EView::Journal) bDirty = true;
	}
	else if (Type == TEXT("crime"))
	{
		int32 Seen = static_cast<int32>(Number(M, TEXT("witnesses")));
		if (M.TryGetArrayField(TEXT("witnesses"), List)) Seen = List->Num();
		const FString Line = Text(M, TEXT("text"));
		Game->OnToast.Broadcast(Line, TEXT("bad"));
		Log(TEXT("crime"), Line, Seen == 0 ? FString() : FString::Printf(TEXT("%s. It is not on record until one of them talks"),
			Seen == 1 ? TEXT("One witness") : *FString::Printf(TEXT("%d witnesses"), Seen)));
		Sound(TEXT("toll"));
	}
	else if (Type == TEXT("event"))
	{
		const int32 Id = static_cast<int32>(Number(M, TEXT("id")));
		const FString Line = Text(M, TEXT("text"));
		if (EventTexts.FindRef(Id) != Line)
		{
			EventTexts.Add(Id, Line);
			Log(TEXT("event"), Text(M, TEXT("name")) + TEXT(". ") + Line);
		}
	}
	else if (Type == TEXT("agit"))
	{
		Agitation.Add(static_cast<int32>(Number(M, TEXT("b"))), Number(M, TEXT("level")));
	}
	else if (Type == TEXT("struct"))
	{
		HandleStruct(M);
		FString Name = Text(M, TEXT("def")).Replace(TEXT("_"), TEXT(" "));
		if (!Name.IsEmpty()) Name = Name.Left(1).ToUpper() + Name.Mid(1);
		Store(false, Name);
	}
	else if (Type == TEXT("corpse"))
	{
		const FString Whose = Text(M, TEXT("name"));
		Store(true, Whose.IsEmpty() ? FString(TEXT("On the body")) : FString::Printf(TEXT("What %s carried"), *Whose));
	}
	else if (Type == TEXT("structGone") || Type == TEXT("corpseGone"))
	{
		const int32 Id = static_cast<int32>(Number(M, TEXT("id")));
		if (Type == TEXT("structGone")) Benches.Remove(Id);
		if (bHasBox && Box.Id == Id)
		{
			bHasBox = false;
			if (View == EView::Pack) Close();
		}
	}
	else if (Type == TEXT("actorGone"))
	{
		if ((View == EView::Talk || View == EView::Trade) && static_cast<int32>(Number(M, TEXT("id"))) == Npc) Close(false);
	}
	else if (Type == TEXT("dialog"))
	{
		// an arrest is put to us unasked; anything else answers something we did
		if (MenusOpen(GetWorld())) return;
		Npc = static_cast<int32>(Number(M, TEXT("npc")));
		NpcName = Text(M, TEXT("name"));
		NpcText = Text(M, TEXT("text"));
		NpcRole = Text(M, TEXT("role"));
		Choices.Reset();
		if (M.TryGetArrayField(TEXT("choices"), List))
		{
			for (const TSharedPtr<FJsonValue>& V : *List)
			{
				const FJsonObject& C = *V->AsObject();
				FChoice Choice{Text(C, TEXT("id")), Text(C, TEXT("text")), Text(C, TEXT("locked")), false};
				Choice.bLocked = !Choice.Locked.IsEmpty() || Truthy(C, TEXT("locked"));
				if (Choices.Num() < 9) Choices.Add(Choice);
			}
		}
		if (M.TryGetObjectField(TEXT("trade"), Sub))
		{
			const bool bAgain = View == EView::Trade;
			const FJsonObject& T = **Sub;
			Stock.clear();
			Prices.clear();
			Buy.clear();
			// stock entries are [item, n, price, meta]; not-for-sale slots are null but keep their place
			if (T.TryGetArrayField(TEXT("stock"), List))
			{
				for (const TSharedPtr<FJsonValue>& V : *List)
				{
					Stock.push_back(ReadSlot(V, 3));
					Prices.push_back(Stock.back().Empty() ? 0.0 : V->AsArray()[2]->AsNumber());
				}
			}
			const TSharedPtr<FJsonObject> Wanted = Object(*Sub, TEXT("buy"));
			for (const auto& Pair : Wanted->Values) Buy[Utf8(FString(*Pair.Key))] = Pair.Value->AsNumber();
			Credit = Number(T, TEXT("credit"));
			if (!bAgain) { Give.clear(); Take.clear(); }
			Open(EView::Trade);
		}
		else Open(EView::Talk);
	}
}

void AZ1BookModule::HandleStatus(const FString& State, const FString& Detail)
{
	if (State == TEXT("lost") || State == TEXT("refused")) Close(false);
}

void AZ1BookModule::HandleActors(const z1::ActorSnapshot& Snapshot)
{
	const UZ1GameSubsystem* Game = GameState();
	if (!Game) return;
	People.clear();
	for (const z1::ActorRec& A : Snapshot.List)
	{
		z1::book::Person P;
		P.Id = A.Id; P.X = A.X; P.Y = A.Y; P.Z = A.Z; P.Anim = A.Anim; P.Flags = A.Flags;
		if (const TSharedPtr<FJsonObject>* Card = Game->Cards.Find(A.Id))
		{
			P.Npc = Truthy(**Card, TEXT("npc"));
			P.Name = Utf8(Text(**Card, TEXT("name")));
			P.Role = Utf8(Text(**Card, TEXT("role")));
		}
		People.push_back(P);
	}
}

z1::book::Reach AZ1BookModule::Looking() const
{
	UZ1GameSubsystem* Game = GameState();
	if (!Game || !Game->IsWorldLoaded() || !Game->LocalPlayer.IsValid()) return {};
	FVector Start, Dir;
	if (!Game->LocalPlayer->GetViewRay(Start, Dir)) return {};
	const FVector P = Game->LocalPlayer->GetGamePos();
	const z1::book::Player Me{P.X, P.Y, P.Z, Game->Rules().NodeAt(P.X, P.Z, P.Y)};
	const z1::book::Eye E{P.X, P.Y + 1.6, P.Z, Start.X, Start.Y, Start.Z, Dir.X, Dir.Y, Dir.Z};
	return z1::book::Find(Game->Rules(), Me, E, People);
}

bool AZ1BookModule::HandleInteract(bool bPressed)
{
	if (!bPressed) return false;
	const z1::book::Reach R = Looking();
	const TSharedRef<FJsonObject> Ask = MakeShared<FJsonObject>();
	if (R.Kind == z1::book::Reach::EKind::Door)
	{
		Ask->SetStringField(TEXT("kind"), TEXT("door"));
		Ask->SetArrayField(TEXT("id"), {MakeShared<FJsonValueNumber>(R.Node), MakeShared<FJsonValueNumber>(R.Dir)});
	}
	else if (R.Kind == z1::book::Reach::EKind::Npc)
	{
		Ask->SetStringField(TEXT("kind"), TEXT("npc"));
		Ask->SetNumberField(TEXT("id"), R.Id);
	}
	else if (const FStoryPoint* Point = PointInReach())
	{
		Ask->SetStringField(TEXT("kind"), TEXT("story"));
		Ask->SetNumberField(TEXT("id"), Point->Id);
	}
	else if (CanCall())
	{
		Ask->SetStringField(TEXT("kind"), TEXT("story"));
		Ask->SetNumberField(TEXT("id"), 0);
	}
	else return false;
	Send(TEXT("interact"), Ask);
	return true;
}

bool AZ1BookModule::CanCall() const
{
	const UZ1GameSubsystem* Game = GameState();
	if (!Game || !Game->LocalPlayer.IsValid() || !Story.bCall || Story.bDone || !Story.bWhere) return false;
	const FVector P = Game->LocalPlayer->GetGamePos();
	return z1::book::AtPlace(Story.Place, P.X, P.Y, P.Z);
}

const AZ1BookModule::FStoryPoint* AZ1BookModule::PointInReach() const
{
	const UZ1GameSubsystem* Game = GameState();
	if (!Game || !Game->LocalPlayer.IsValid()) return nullptr;
	const FVector P = Game->LocalPlayer->GetGamePos();
	for (const FStoryPoint& Point : Story.Points)
	{
		if (z1::book::InReach(Point.At, P.X, P.Y, P.Z)) return &Point;
	}
	return nullptr;
}

void AZ1BookModule::ReadStory(const FJsonObject& M)
{
	Story = FStory();
	Story.N = static_cast<int32>(Number(M, TEXT("n")));
	Story.Of = static_cast<int32>(Number(M, TEXT("of")));
	Story.Title = Text(M, TEXT("title"));
	Story.Brief = Text(M, TEXT("brief"));
	Story.Next = Text(M, TEXT("next"));
	Story.bDone = Truthy(M, TEXT("done"));
	Story.bCall = Truthy(M, TEXT("call"));
	const double Hold = Number(M, TEXT("hold"));
	const UWorld* World = GetWorld();
	Story.HoldEnd = Hold > 0 && World ? World->GetTimeSeconds() + Hold : 0.0;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (M.TryGetArrayField(TEXT("goals"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const FJsonObject& G = *V->AsObject();
			Story.Goals.Add({Text(G, TEXT("text")), static_cast<int32>(Number(G, TEXT("have"))), static_cast<int32>(Number(G, TEXT("goal"), 1))});
		}
	}
	if (M.TryGetArrayField(TEXT("points"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const FJsonObject& P = *V->AsObject();
			Story.Points.Add({static_cast<int32>(Number(P, TEXT("id"))), Text(P, TEXT("label")), Text(P, TEXT("verb")),
				{Number(P, TEXT("x")), Number(P, TEXT("y")), Number(P, TEXT("z")), 0, 0}});
		}
	}
	if (M.TryGetArrayField(TEXT("extra"), List)) for (const TSharedPtr<FJsonValue>& V : *List) Story.Extra.Add(V->AsString());
	if (M.TryGetArrayField(TEXT("book"), List)) for (const TSharedPtr<FJsonValue>& V : *List) Story.Book.Add(V->AsString());
	const TSharedPtr<FJsonObject>* Where = nullptr;
	if (M.TryGetObjectField(TEXT("where"), Where))
	{
		const FJsonObject& W = **Where;
		Story.bWhere = true;
		Story.Where = Text(W, TEXT("label"));
		Story.Place = {Number(W, TEXT("x")), Number(W, TEXT("y")), Number(W, TEXT("z")), Number(W, TEXT("w")), Number(W, TEXT("d"))};
	}
	bGoalDirty = true;
}

bool AZ1BookModule::GetPrompt(FZ1Prompt& Out) const
{
	const z1::book::Reach R = Looking();
	if (CallLeft > 0)
	{
		Out.Text = CallText;
		Out.Progress = static_cast<float>(1.0 - CallLeft / CallTotal);
		return true;
	}
	const FStoryPoint* Point = R.Kind == z1::book::Reach::EKind::None ? PointInReach() : nullptr;
	if (Point) Out.Text = Point->Verb;
	else if (R.Kind == z1::book::Reach::EKind::None && CanCall()) Out.Text = TEXT("Call Kestrel");
	else if (R.Kind == z1::book::Reach::EKind::Door) Out.Text = R.Open ? TEXT("Close the door") : TEXT("Open the door");
	else if (R.Kind == z1::book::Reach::EKind::Npc) Out.Text = TEXT("Talk to ") + Str(R.Name);
	else return false;
	Out.Progress = -1.f;
	return true;
}

void AZ1BookModule::Send(const TCHAR* Type, const TSharedRef<FJsonObject>& Message) const
{
	if (UZ1GameSubsystem* Game = GameState()) Game->Send(Type, Message);
}

void AZ1BookModule::Sound(const TCHAR* Name) const
{
	if (UZ1GameSubsystem* Game = GameState()) Game->OnLocalSound.Broadcast(Name, Game->ViewerGamePos());
}

z1::book::Inventory AZ1BookModule::Inventory() const
{
	const UZ1GameSubsystem* Game = GameState();
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (Game && Game->You->TryGetArrayField(TEXT("inv"), List)) return ReadInventory(*List);
	return {};
}

int32 AZ1BookModule::HeldSlot() const
{
	const UZ1GameSubsystem* Game = GameState();
	return Game ? static_cast<int32>(Number(*Game->You, TEXT("slot"), -1)) : -1;
}

void AZ1BookModule::NoteInteract() { LastInteract = GetWorld()->GetTimeSeconds(); }

void AZ1BookModule::PressPack() { if (!MenusOpen(GetWorld())) { bHasBox = false; Open(EView::Pack); } }
void AZ1BookModule::PressJournal() { if (!MenusOpen(GetWorld())) Open(EView::Journal); }
void AZ1BookModule::PressMap() { if (!MenusOpen(GetWorld())) Open(EView::Map); }

void AZ1BookModule::Open(EView Next)
{
	const bool bTalking = View == EView::Talk || View == EView::Trade;
	if (bTalking && Next != EView::Talk && Next != EView::Trade)
	{
		// turning to the book ends the conversation, so they can get back to work
		const TSharedRef<FJsonObject> Bye = MakeShared<FJsonObject>();
		Bye->SetNumberField(TEXT("npc"), Npc);
		Bye->SetStringField(TEXT("choice"), TEXT("bye"));
		Send(TEXT("dialog"), Bye);
	}
	if (Next != View) { Sel = -1; MoveFrom = -1; bSelBox = false; bPinned = false; bPicked = false; Hover = -1; }
	View = Next;
	bDirty = true;
	if (Panel.IsValid()) return;
	TWeakObjectPtr<AZ1BookModule> Self(this);
	SAssignNew(Panel, SZ1Panel)[ SAssignNew(Body, SBox) ];
	Panel->OnClose = [Self]() { if (Self.IsValid()) Self->Close(); };
	Panel->OnKey = [Self](const FKey& Key) { return Self.IsValid() && Self->HandleKey(Key); };
	Z1Panel::Open(GetWorld(), Panel.ToSharedRef(), 28);
}

void AZ1BookModule::Close(bool bSayBye)
{
	if (!Panel.IsValid()) return;
	if (bSayBye && (View == EView::Talk || View == EView::Trade))
	{
		const TSharedRef<FJsonObject> Bye = MakeShared<FJsonObject>();
		Bye->SetNumberField(TEXT("npc"), Npc);
		Bye->SetStringField(TEXT("choice"), TEXT("bye"));
		Send(TEXT("dialog"), Bye);
	}
	const TSharedPtr<SZ1Panel> Old = Panel;
	Panel.Reset();
	Body.Reset();
	AboutBox.Reset();
	View = EView::None;
	// nothing is under the mouse or clicked the next time it opens
	Sel = -1;
	Hover = -1;
	bPicked = false;
	MoveFrom = -1;
	bHasBox = false;
	bDirty = false;
	Z1Panel::Close(GetWorld(), Old);
}

bool AZ1BookModule::IsBound(const FName Action, const FKey& Key)
{
	TArray<FInputActionKeyMapping> Mappings;
	UInputSettings::GetInputSettings()->GetActionMappingByName(Action, Mappings);
	for (const FInputActionKeyMapping& M : Mappings) if (M.Key == Key) return true;
	return false;
}

bool AZ1BookModule::HandleKey(const FKey& Key)
{
	if (View == EView::Talk)
	{
		const FKey Digits[9] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine};
		for (int32 I = 0; I < 9; ++I) if (Key == Digits[I]) { Pick(I); return true; }
	}
	const bool bTalking = View == EView::Talk || View == EView::Trade;
	if (IsBound(TEXT("Interact"), Key) && (bTalking || bHasBox)) { Close(); return true; }
	if (bTalking) return false;
	if (View == EView::Pack && PackKey(Key)) return true;
	const TPair<const TCHAR*, EView> Pages[] = {{TEXT("Pack"), EView::Pack}, {TEXT("Journal"), EView::Journal}, {TEXT("Map"), EView::Map}};
	for (const auto& Page : Pages)
	{
		if (!IsBound(Page.Key, Key)) continue;
		if (View == Page.Value) Close();
		else Open(Page.Value);
		return true;
	}
	return false;
}

void AZ1BookModule::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bWired)
	{
		AZ1HUD* H = Hud(GetWorld());
		if (H && H->Menus.IsValid())
		{
			bWired = true;
			// the pause screen's Journal button
			TWeakObjectPtr<AZ1BookModule> Self(this);
			H->Menus->OnJournal = [Self]()
			{
				AZ1HUD* Shown = Self.IsValid() ? Hud(Self->GetWorld()) : nullptr;
				if (!Shown || !Shown->Menus.IsValid()) return;
				Shown->Menus->Show(EZ1Screen::None);
				Self->Open(EView::Journal);
			};
		}
	}
	if (bGoalDirty) ShowGoal();
	if (CallLeft > 0)
	{
		CallLeft -= DeltaSeconds;
		const UZ1GameSubsystem* Game = GameState();
		// moving off drops the call, as on the server
		if (Game && FVector::Dist(Game->ViewerGamePos(), CallFrom) > 0.4) CallLeft = 0;
	}
	// redrawn here, never from inside the click that asked for it
	if (bDirty && Body.IsValid())
	{
		bDirty = false;
		if (View == EView::Talk) Body->SetContent(BuildTalk());
		else if (View == EView::Trade) Body->SetContent(BuildTrade());
		else Body->SetContent(BuildBook());
		FSlateApplication::Get().SetKeyboardFocus(Panel);
	}
}

FString AZ1BookModule::KitLine(const z1::book::Stage& S) const
{
	FString Kit;
	for (const z1::book::Need& K : S.Kit)
	{
		const z1::book::ItemDef* D = Catalog.Item(K.Id);
		Kit += (Kit.IsEmpty() ? TEXT("") : TEXT(" and "));
		if (K.N > 1) Kit += FString::Printf(TEXT("%d "), K.N);
		Kit += Str(D ? D->Name : K.Id).ToLower();
	}
	return Kit.IsEmpty() ? Kit : TEXT("Fresh starts also get ") + Kit;
}

// the next rank's open milestones, kept at the side of the screen so the road is never out of sight
void AZ1BookModule::ShowGoal()
{
	AZ1HUD* H = Hud(GetWorld());
	if (!H) return;
	bGoalDirty = false;
	const z1::book::Goal Next = z1::book::NextGoal(Catalog, Record);
	H->GoalLines.Reset();
	H->GoalTitle = Next.Rank.empty() ? FString() : FString::Printf(TEXT("Next: %s  %d/%d"), *Str(Next.Rank), Next.Done, Next.Total);
	for (const z1::book::MilestoneView& M : Next.Open)
	{
		FString Line = Str(M.Text);
		if (M.Goal > 1) Line += FString::Printf(TEXT("  %d/%d"), M.Have, M.Goal);
		H->GoalLines.Add(Line);
	}

	H->StoryLines.Reset();
	H->StoryTitle = Story.N == 0 ? FString() : Story.bDone ? FString(TEXT("Haven got through")) : FString::Printf(TEXT("%d of %d: %s"), Story.N, Story.Of, *Story.Title);
	if (!Story.Next.IsEmpty()) H->StoryLines.Add(Story.Next);
	for (const FStoryGoal& G : Story.Goals)
	{
		// a single goal is already what the line above says
		if (!Story.Next.IsEmpty() && G.Goal <= 1) continue;
		H->StoryLines.Add(G.Goal > 1 ? FString::Printf(TEXT("%s  %d/%d"), *G.Text, G.Have, G.Goal) : G.Text);
	}
	H->StoryLines.Append(Story.Extra);
	H->StorySpots.Reset();
	for (const FStoryPoint& Point : Story.Points)
	{
		H->StorySpots.Add({FVector(Point.At.X, Point.At.Y, Point.At.Z), Point.Label});
	}
	H->StoryHoldEnd = Story.HoldEnd;
	H->StoryMark = Story.bWhere && !Story.bDone ? Story.Where : FString();
	H->StoryMarkX = static_cast<float>(Story.Place.X);
	H->StoryMarkZ = static_cast<float>(Story.Place.Z);
}

void AZ1BookModule::LoadNotes()
{
	FString All;
	Notes.clear();
	if (FFileHelper::LoadFileToString(All, *(FPaths::ProjectSavedDir() / FString::Printf(TEXT("z1_notes_%u.txt"), NoteSeed))))
	{
		Notes = z1::book::ReadNotes(Utf8(All));
	}
}

void AZ1BookModule::SaveNotes() const
{
	FFileHelper::SaveStringToFile(Str(z1::book::WriteNotes(Notes)), *(FPaths::ProjectSavedDir() / FString::Printf(TEXT("z1_notes_%u.txt"), NoteSeed)),
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
