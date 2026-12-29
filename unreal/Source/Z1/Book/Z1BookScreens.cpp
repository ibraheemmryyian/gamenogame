// The field book: pack and crafting (or whatever was opened), journal, map and road. Words as in
// client/src/ui/book.js.
#include "Book/Z1BookModule.h"
#include "Core/Z1GameSubsystem.h"
#include "Core/Z1PlayerPawnBase.h"
#include "Events/Z1EventsModule.h"
#include "Online/Z1Panel.h"
#include "Dom/JsonObject.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TextureResource.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

using namespace Z1Panel;
using z1::book::Slot;

namespace
{
	FSlateColor Plate(bool bOn) { return FSlateColor(bOn ? Chalk() : Dim() * 0.55f); }
}

TSharedRef<SWidget> AZ1BookModule::BuildBook()
{
	TWeakObjectPtr<AZ1BookModule> Self(this);
	const UZ1GameSubsystem* Game = GameState();
	TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
	const TPair<const TCHAR*, EView> Pages[] = {{TEXT("Pack"), EView::Pack}, {TEXT("Journal"), EView::Journal}, {TEXT("Map"), EView::Map}, {TEXT("Road"), EView::Road}};
	for (const auto& Page : Pages)
	{
		const EView To = Page.Value;
		Tabs->AddSlot().AutoWidth().Padding(0, 0, 6, 0)
		[ Button(Page.Key, [Self, To]() { if (Self.IsValid()) Self->Open(To); }, 14, FSlateColor(To == View ? Tape() : Dim())) ];
	}
	Tabs->AddSlot().FillWidth(1.f).HAlign(HAlign_Right)
	[ Label(FString::Printf(TEXT("Day %d, %s"), Game ? Game->Day : 1, *Str(z1::book::Clock(Game ? Game->Hour : 0.0))), 13, Dim()) ];
	Tabs->AddSlot().AutoWidth().Padding(12, 0, 0, 0)[ Button(TEXT("Close"), [Self]() { if (Self.IsValid()) Self->Close(); }, 12, FSlateColor(Dim())) ];

	TSharedRef<SWidget> Page = View == EView::Journal ? BuildJournal() : View == EView::Map ? BuildMap() : View == EView::Road ? BuildRoad() : BuildPack();
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[ Tabs ]
		+ SVerticalBox::Slot().FillHeight(1.f)[ Page ];
}

// ---- the pack

TSharedRef<SWidget> AZ1BookModule::BuildSlots(const z1::book::Inventory& Inv, int32 From, int32 To, bool bBox)
{
	TWeakObjectPtr<AZ1BookModule> Self(this);
	const int32 Held = HeldSlot();
	TSharedRef<SVerticalBox> Grid = SNew(SVerticalBox);
	TSharedPtr<SHorizontalBox> Line;
	for (int32 I = From; I < To && I < static_cast<int32>(Inv.size()); ++I)
	{
		if ((I - From) % 6 == 0) Grid->AddSlot().AutoHeight().Padding(0, 2)[ SAssignNew(Line, SHorizontalBox) ];
		const Slot& S = Inv[I];
		FString Words = TEXT(" ");
		if (!S.Empty())
		{
			const z1::book::ItemDef* D = Catalog.Item(S.Id);
			Words = Str(D ? D->Name : S.Id);
			if (S.N > 1) Words += FString::Printf(TEXT(" x%d"), S.N);
			if (S.Mag > 0) Words += FString::Printf(TEXT(" [%d]"), S.Mag);
			if (S.Cond < 25) Words += S.Cond <= 0 ? TEXT(" (broken)") : TEXT(" (worn)");
		}
		const bool bSelected = bSelBox == bBox && Sel == I;
		const FLinearColor Back = bSelected ? Tape() : (!bBox && I == Held ? Chalk() : (S.Empty() ? Dim() * 0.25f : Dim() * 0.8f));
		Line->AddSlot().AutoWidth().Padding(0, 0, 4, 0)
		[
			SNew(SBox).WidthOverride(86).HeightOverride(48)
			[
				SNew(SButton).ButtonColorAndOpacity(FSlateColor(Back)).ContentPadding(FMargin(3, 2))
				.OnClicked_Lambda([Self, bBox, I]() { if (Self.IsValid()) Self->ClickSlot(bBox, I); return FReply::Handled(); })
				[ Label(Words, 8, Night(1.f), true) ]
			]
		];
	}
	return Grid;
}

TSharedRef<SWidget> AZ1BookModule::BuildAbout()
{
	TSharedRef<SVerticalBox> Box2 = SNew(SVerticalBox);
	const z1::book::Inventory Inv = Inventory();
	const z1::book::Inventory& From = bSelBox ? Box.Store : Inv;
	if (MoveFrom >= 0)
	{
		Row(*Box2, Label(TEXT("Click the slot to move it to."), 12, Tape()));
		return Box2;
	}
	if (Sel < 0 || Sel >= static_cast<int32>(From.size()) || From[Sel].Empty())
	{
		Row(*Box2, Label(TEXT("Click something to see what it is and what you can do with it."), 12, Dim()));
		return Box2;
	}
	TWeakObjectPtr<AZ1BookModule> Self(this);
	const Slot& S = From[Sel];
	const z1::book::ItemDef* D = Catalog.Item(S.Id);
	Row(*Box2, Label(Str(D ? D->Name : S.Id) + (S.N > 1 ? FString::Printf(TEXT(" x%d"), S.N) : FString()), 16, Chalk(), true));
	FString Facts;
	for (const z1::book::Fact& F : z1::book::Facts(Catalog, S, Known)) Facts += FString::Printf(TEXT("%s%s %s"), Facts.IsEmpty() ? TEXT("") : TEXT("   "), *Str(F.Name), *Str(F.Value));
	Row(*Box2, Label(Facts, 11, Dim()));

	std::vector<std::string> Acts;
	if (bSelBox) Acts = {"take"};
	else
	{
		if (bHasBox) Acts.push_back("store");
		for (const std::string& A : z1::book::Actions(Catalog, Inv, Sel, HeldSlot())) Acts.push_back(A);
		Acts.push_back("move");
		if (Sel == HeldSlot() && S.Sup) Acts.push_back("unsup");
		if (Sel == HeldSlot() && S.Ext) Acts.push_back("unext");
	}
	TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
	for (const std::string& A : Acts)
	{
		FString Words = A == "take" ? TEXT("Take") : A == "store" ? TEXT("Put away") : A == "use" ? TEXT("Use") : A == "attach" ? TEXT("Fit to gun")
			: A == "hold" ? TEXT("Take in hand") : A == "belt" ? TEXT("Put on belt") : A == "split" ? TEXT("Split in half") : A == "drop" ? TEXT("Drop")
			: A == "move" ? TEXT("Move") : A == "unsup" ? TEXT("Take off suppressor") : TEXT("Take off long magazine");
		if (A == "use" && D && D->Kind == "note") Words = TEXT("Read it");
		if (A == "use" && D && D->Kind == "repair") Words = TEXT("Mend the weapon");
		Buttons->AddSlot().AutoWidth().Padding(0, 0, 4, 0)[ Button(Words, [Self, A]() { if (Self.IsValid()) Self->Act(A); }, 11) ];
	}
	Row(*Box2, Buttons);
	return Box2;
}

TSharedRef<SWidget> AZ1BookModule::BuildStorage()
{
	TWeakObjectPtr<AZ1BookModule> Self(this);
	TSharedRef<SVerticalBox> Col = SNew(SVerticalBox);
	Row(*Col, Label(Box.Name, 18, Chalk(), true));
	TSharedRef<SScrollBox> Scroll = SNew(SScrollBox);
	// the box has its own width: four across
	TSharedRef<SVerticalBox> Grid = SNew(SVerticalBox);
	TSharedPtr<SHorizontalBox> Line;
	bool bAny = false;
	for (int32 I = 0; I < static_cast<int32>(Box.Store.size()); ++I)
	{
		if (I % 4 == 0) Grid->AddSlot().AutoHeight().Padding(0, 2)[ SAssignNew(Line, SHorizontalBox) ];
		const Slot& S = Box.Store[I];
		const z1::book::ItemDef* D = Catalog.Item(S.Id);
		bAny = bAny || !S.Empty();
		const FString Words = S.Empty() ? FString(TEXT(" ")) : Str(D ? D->Name : S.Id) + (S.N > 1 ? FString::Printf(TEXT(" x%d"), S.N) : FString());
		Line->AddSlot().AutoWidth().Padding(0, 0, 4, 0)
		[
			SNew(SBox).WidthOverride(86).HeightOverride(48)
			[
				SNew(SButton).ButtonColorAndOpacity(FSlateColor(bSelBox && Sel == I ? Tape() : Dim() * (S.Empty() ? 0.25f : 0.8f))).ContentPadding(FMargin(3, 2))
				.OnClicked_Lambda([Self, I]() { if (Self.IsValid()) Self->ClickSlot(true, I); return FReply::Handled(); })
				[ Label(Words, 8, Night(1.f), true) ]
			]
		];
	}
	Scroll->AddSlot()[ Grid ];
	Col->AddSlot().FillHeight(1.f)[ Scroll ];
	if (!bAny) Row(*Col, Label(Box.bCorpse ? TEXT("Nothing left on the body.") : TEXT("Empty. Put things here to store them."), 12, Dim()));
	Row(*Col, SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()
		[ Button(TEXT("Take everything"), [Self]()
		{
			if (!Self.IsValid()) return;
			for (int32 I = 0; I < static_cast<int32>(Self->Box.Store.size()); ++I)
			{
				if (!Self->Box.Store[I].Empty()) Self->Transfer(true, I, Self->Box.Store[I].N);
			}
		}, 12, Plate(bAny), bAny) ]);
	return Col;
}

TSharedRef<SWidget> AZ1BookModule::BuildCraft()
{
	TWeakObjectPtr<AZ1BookModule> Self(this);
	const z1::book::Inventory Inv = Inventory();
	const bool bBench = NearBench();
	const auto Skill = Skills.find("craft");
	const int32 Level = z1::book::LevelOf(Catalog, Skill == Skills.end() ? 0.0 : Skill->second);
	TSharedRef<SVerticalBox> Col = SNew(SVerticalBox);
	Row(*Col, Label(TEXT("Make"), 18, Chalk(), true));
	Row(*Col, Label(FString(bBench ? TEXT("At a workbench") : TEXT("By hand")) + (Level ? FString::Printf(TEXT(", crafting %d"), Level) : FString()), 11, Dim()));
	TSharedRef<SScrollBox> Scroll = SNew(SScrollBox);
	for (const int I : z1::book::SortedRecipes(Catalog, Inv, bBench, Known))
	{
		const z1::book::Recipe& R = Catalog.Recipes[I];
		const z1::book::RecipeState State = z1::book::State(R, Inv, bBench, Known);
		auto NameOf = [this](const std::string& Id) { const z1::book::ItemDef* D = Catalog.Item(Id); return Str(D ? D->Name : Id); };
		FString Needs;
		for (const z1::book::Have& H : State.Needs)
		{
			Needs += FString::Printf(TEXT("%s%d %s"), Needs.IsEmpty() ? TEXT("") : TEXT(", "), H.N, *NameOf(H.Id));
			if (!H.Ok) Needs += FString::Printf(TEXT(" (have %d)"), H.Count);
		}
		Needs += FString::Printf(TEXT(".  %s s"), *Str(z1::book::Number(R.Time)));
		if (State.Locked) Needs += TEXT(".  Needs its schematic");
		else if (State.NeedsBench) Needs += TEXT(".  Needs a workbench");
		const std::string Id = R.Id;
		Scroll->AddSlot().Padding(0, 3)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ Label(NameOf(R.Out) + (R.OutN > 1 ? FString::Printf(TEXT(" x%d"), R.OutN) : FString()), 12, State.Ok ? Chalk() : Dim(), true) ]
				+ SVerticalBox::Slot().AutoHeight()[ Label(Needs, 10, State.Ok ? Dim() : Red()) ]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 12, 0)
			[ Button(TEXT("Make"), [Self, Id]()
			{
				if (!Self.IsValid()) return;
				const TSharedRef<FJsonObject> Ask = MakeShared<FJsonObject>();
				Ask->SetStringField(TEXT("id"), Str(Id));
				Self->Send(TEXT("craft"), Ask);
				Self->Sound(TEXT("bandage"));
				Self->Close();    // walking off stops it, so give the feet back
			}, 11, Plate(State.Ok), State.Ok) ]
		];
	}
	Col->AddSlot().FillHeight(1.f)[ Scroll ];
	return Col;
}

TSharedRef<SWidget> AZ1BookModule::BuildPack()
{
	const z1::book::Inventory Inv = Inventory();
	const double Weight = z1::book::WeightOf(Catalog, Inv);
	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	Row(*Left, Label(TEXT("Pack"), 18, Chalk(), true));
	Row(*Left, Label(FString::Printf(TEXT("%.1f of %s kg"), Weight, *Str(z1::book::Number(Catalog.MaxWeight))), 12, Weight > Catalog.MaxWeight ? Red() : Dim()));
	Row(*Left, BuildSlots(Inv, 6, static_cast<int32>(Inv.size()), false));
	Row(*Left, Label(TEXT("On your belt, keys 1 to 6"), 12, Tape(), true), 6);
	Row(*Left, BuildSlots(Inv, 0, 6, false));
	Row(*Left, BuildAbout(), 8);
	TSharedRef<SScrollBox> Scroll = SNew(SScrollBox);
	Scroll->AddSlot()[ Left ];
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(560)[ Scroll ] ]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(16, 0, 0, 0)[ bHasBox ? BuildStorage() : BuildCraft() ];
}

void AZ1BookModule::ClickSlot(bool bBox, int32 Index)
{
	if (MoveFrom >= 0 && !bBox)
	{
		const z1::book::Inventory Inv = Inventory();
		if (MoveFrom < static_cast<int32>(Inv.size())) MoveStack(MoveFrom, Index, Inv[MoveFrom].N);
		MoveFrom = -1;
		Sel = Index;
		bSelBox = false;
	}
	else
	{
		MoveFrom = -1;
		Sel = Index;
		bSelBox = bBox;
	}
	bDirty = true;
}

void AZ1BookModule::MoveStack(int32 From, int32 To, int32 N)
{
	z1::book::Inventory Next;
	// asked only what the server will do
	if (!z1::book::Move(Catalog, Inventory(), From, To, N, Next)) return;
	const TSharedRef<FJsonObject> Ask = MakeShared<FJsonObject>();
	Ask->SetNumberField(TEXT("from"), From);
	Ask->SetNumberField(TEXT("to"), To);
	Ask->SetNumberField(TEXT("n"), N);
	Send(TEXT("move"), Ask);
	Sound(TEXT("loot"));
}

void AZ1BookModule::Transfer(bool bFromBox, int32 Index, int32 N)
{
	const TSharedRef<FJsonObject> Ask = MakeShared<FJsonObject>();
	Ask->SetNumberField(TEXT("id"), Box.Id);
	Ask->SetStringField(TEXT("dir"), bFromBox ? TEXT("out") : TEXT("in"));
	Ask->SetNumberField(TEXT("i"), Index);
	Ask->SetNumberField(TEXT("n"), N);
	Send(TEXT("store"), Ask);
	Sound(TEXT("loot"));
}

void AZ1BookModule::Act(const std::string& Action)
{
	const z1::book::Inventory Inv = Inventory();
	const z1::book::Inventory& From = bSelBox ? Box.Store : Inv;
	if (Sel < 0 || Sel >= static_cast<int32>(From.size()) || From[Sel].Empty()) return;
	const Slot S = From[Sel];
	const int32 I = Sel;
	const TSharedRef<FJsonObject> Ask = MakeShared<FJsonObject>();
	auto Empty = [&Inv](int32 Start, int32 End)
	{
		for (int32 K = Start; K < End && K < static_cast<int32>(Inv.size()); ++K) if (Inv[K].Empty()) return K;
		return -1;
	};
	if (Action == "take" || Action == "store") Transfer(bSelBox, I, S.N);
	else if (Action == "move") MoveFrom = I;
	else if (Action == "use")
	{
		Ask->SetNumberField(TEXT("i"), I);
		Send(TEXT("use"), Ask);
		const z1::book::ItemDef* D = Catalog.Item(S.Id);
		Sound(D && D->Kind == "drink" ? TEXT("drink") : D && D->Kind == "food" ? TEXT("eat") : TEXT("bandage"));
		Close();
		return;
	}
	else if (Action == "attach" || Action == "unsup" || Action == "unext")
	{
		Ask->SetNumberField(TEXT("i"), Action == "attach" ? I : (Action == "unsup" ? -1 : -2));
		Send(TEXT("attach"), Ask);
	}
	else if (Action == "hold")
	{
		Ask->SetNumberField(TEXT("slot"), I);
		Send(TEXT("equip"), Ask);
	}
	else if (Action == "drop")
	{
		Ask->SetNumberField(TEXT("i"), I);
		Ask->SetNumberField(TEXT("n"), S.N);
		Send(TEXT("drop"), Ask);
	}
	else if (Action == "belt")
	{
		int32 To = Empty(0, 6);
		if (To < 0) To = HeldSlot() >= 0 ? HeldSlot() : 5;
		MoveStack(I, To, S.N);
		Sel = To;
	}
	else if (Action == "split")
	{
		int32 To = Empty(6, static_cast<int32>(Inv.size()));
		if (To < 0) To = Empty(0, static_cast<int32>(Inv.size()));
		if (To >= 0) MoveStack(I, To, z1::book::Split(S.N));
	}
	bDirty = true;
}

// ---- journal

TSharedRef<SWidget> AZ1BookModule::BuildJournal()
{
	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	Row(*Left, Label(TEXT("Where you stand"), 18, Chalk(), true));
	if (Factions.Num() == 0) Row(*Left, Label(TEXT("You have not met anyone yet."), 12, Dim()));
	for (const auto& Pair : Factions)
	{
		const FFaction& F = Pair.Value;
		const FString Word = F.Standing == TEXT("kill") ? FString(TEXT("Shoot on sight")) : F.Standing == TEXT("banished") ? FString(TEXT("Banished"))
			: F.Standing == TEXT("wanted") ? FString(TEXT("Wanted, owes a fine")) : F.Standing == TEXT("known") ? FString(TEXT("Known"))
			: F.Standing == TEXT("trusted") ? FString(TEXT("Trusted")) : Str(z1::book::StandingWord(F.Rep));
		Row(*Left, Label(FString::Printf(TEXT("%s:  %s (%d)"), F.Name.IsEmpty() ? *Pair.Key : *F.Name, *Word, FMath::RoundToInt(F.Rep)), 12, F.Rep <= -20 ? Red() : Chalk()));
	}
	Row(*Left, Label(TEXT("What carries"), 18, Chalk(), true), 10);
	for (const auto& N : Noises) Row(*Left, Label(FString::Printf(TEXT("%s:  %d m"), *N.Key, FMath::RoundToInt(N.Value)), 12, N.Value >= 100 ? Red() : Dim()), 1);

	TSharedRef<SScrollBox> Entries = SNew(SScrollBox);
	Entries->AddSlot()[ Label(TEXT("What people know"), 18, Chalk(), true) ];
	if (Journal.Num() == 0) Entries->AddSlot()[ Label(TEXT("Nothing on record. A theft or a killing only counts once a living witness has told someone."), 12, Dim()) ];
	for (int32 I = Journal.Num() - 1; I >= 0; --I)
	{
		const FEntry& E = Journal[I];
		FString When = FString::Printf(TEXT("Day %d, %s"), E.Day, *Str(z1::book::Clock(E.Hour)));
		if (!E.Note.IsEmpty()) When += TEXT(". ") + E.Note;
		Entries->AddSlot().Padding(0, 5)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Label(E.Text, 12, E.Kind == TEXT("crime") ? Red() : Chalk()) ]
			+ SVerticalBox::Slot().AutoHeight()[ Label(When, 10, Dim()) ]
		];
	}
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(360)[ Left ] ]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(16, 0, 0, 0)[ Entries ];
}

// ---- the road: rank, milestones, skills and what you know. All of it outlasts death except half of each skill.

TSharedRef<SWidget> AZ1BookModule::BuildRoad()
{
	const int32 Rank = z1::book::RankOf(Catalog, Record.Done);
	const int32 Count = static_cast<int32>(Catalog.Stages.size());
	TSharedRef<SScrollBox> Left = SNew(SScrollBox);
	if (Story.N > 0)
	{
		Left->AddSlot()[ Label(Story.bDone ? FString(TEXT("Last Signal: told")) : FString::Printf(TEXT("Last Signal, chapter %d of %d"), Story.N, Story.Of), 12, Tape()) ];
		Left->AddSlot()[ Label(Story.Title, 18, Chalk(), true) ];
		Left->AddSlot()[ Label(Story.Brief, 11, Dim()) ];
		if (!Story.Next.IsEmpty()) Left->AddSlot()[ Label(TEXT("Now: ") + Story.Next, 11, Chalk()) ];
		for (const FStoryGoal& G : Story.Goals)
		{
			Left->AddSlot()[ Label(G.Goal > 1 ? FString::Printf(TEXT("%s  %d of %d"), *G.Text, G.Have, G.Goal) : G.Text, 11, Chalk()) ];
		}
		for (const FString& L : Story.Book) Left->AddSlot()[ Label(L, 11, Dim()) ];
		Left->AddSlot().Padding(0, 14, 0, 0)[ Label(TEXT("Your road"), 12, Tape()) ];
	}
	if (Count > 0)
	{
		Left->AddSlot()[ Label(Str(Catalog.Stages[Rank].Rank), 18, Chalk(), true) ];
		Left->AddSlot()[ Label(Rank + 1 < Count ? TEXT("Next: ") + Str(Catalog.Stages[Rank + 1].Rank) : FString(TEXT("The end of the road")), 12, Tape()) ];
	}
	for (int32 I = 1; I < Count; ++I)
	{
		const z1::book::Stage& S = Catalog.Stages[I];
		Left->AddSlot().Padding(0, 10, 0, 0)[ Label(Str(S.Rank) + (I <= Rank ? TEXT("  (reached)") : TEXT("")), 14, I <= Rank ? Dim() : (I == Rank + 1 ? Tape() : Chalk()), true) ];
		Left->AddSlot()[ Label(Str(S.About), 11, Dim()) ];
		for (const z1::book::MilestoneView& M : z1::book::Progress(Catalog, I, Record))
		{
			FString Line = (M.Done ? TEXT("[x]  ") : TEXT("[ ]  ")) + Str(M.Text);
			if (M.Goal > 1 && !M.Done) Line += FString::Printf(TEXT("  %d of %d"), M.Have, M.Goal);
			Left->AddSlot()[ Label(Line, 11, M.Done ? Dim() : Chalk()) ];
		}
		const FString Kit = KitLine(S);
		if (!Kit.IsEmpty()) Left->AddSlot()[ Label(Kit, 10, Dim()) ];
	}

	TSharedRef<SVerticalBox> Right = SNew(SVerticalBox);
	Row(*Right, Label(TEXT("What you are good at"), 18, Chalk(), true));
	for (const z1::book::Skill& K : Catalog.Skills)
	{
		const auto Found = Skills.find(K.Id);
		const double Xp = Found == Skills.end() ? 0.0 : Found->second;
		Row(*Right, Label(FString::Printf(TEXT("%s %d  (%d%% to the next)"), *Str(K.Name), z1::book::LevelOf(Catalog, Xp), FMath::FloorToInt(z1::book::ToNext(Catalog, Xp) * 100)), 13, Chalk(), true));
		Row(*Right, Label(Str(K.Does), 11, Dim()), 0);
	}
	Row(*Right, Label(FString::Printf(TEXT("Dying costs %d%% of every skill. Your rank and what you have learned stay."), FMath::RoundToInt((1 - Catalog.KeepOnDeath) * 100)), 11, Dim()), 8);
	Row(*Right, Label(TEXT("What you know how to make"), 15, Chalk(), true), 8);
	FString Learned;
	for (const std::string& Id : Known)
	{
		const z1::book::ItemDef* D = Catalog.Item(Id);
		Learned += (Learned.IsEmpty() ? TEXT("") : TEXT(", ")) + Str(D ? D->Name : Id);
	}
	Row(*Right, Label(Learned.IsEmpty() ? FString(TEXT("Nothing beyond the basics. Schematics turn up downtown, high in the towers and at the Checkpoint.")) : Learned, 12, Dim()));
	auto Stat = [this](const char* Key) { const auto It = Record.Counts.find(Key); return It == Record.Counts.end() ? 0 : FMath::RoundToInt(It->second); };
	Row(*Right, Label(TEXT("Your record"), 15, Chalk(), true), 8);
	Row(*Right, Label(FString::Printf(TEXT("Deaths %d. Longest life %d days, %d days alive in all. Highest storey %d."),
		Stat("deaths"), Stat("bestDays"), Stat("totalDays"), Stat("floor")), 12, Dim()));
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(500)[ Left ] ]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(16, 0, 0, 0)[ Right ];
}

// ---- the map

void AZ1BookModule::MakeSheet()
{
	UZ1GameSubsystem* Game = GameState();
	if (Sheet || !Game || !Game->IsWorldLoaded()) return;
	constexpr int32 Size = z1::MAP_N / 2;  // 2 m a pixel
	const TArray<uint8>& Ground = Game->Data().Surface;
	const std::vector<uint8_t> Surface(Ground.GetData(), Ground.GetData() + Ground.Num());
	const std::vector<uint8_t> Pixels = z1::book::DrawMap(Game->Rules(), Surface, Size);
	UTexture2D* Texture = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
	if (!Texture || !Texture->GetPlatformData() || Texture->GetPlatformData()->Mips.Num() == 0) return;
	FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
	void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, Pixels.data(), Pixels.size());
	Mip.BulkData.Unlock();
	Texture->UpdateResource();
	Sheet = Texture;
	SheetBrush.SetResourceObject(Sheet);
	SheetBrush.ImageSize = FVector2D(Size, Size);
}

TSharedRef<SWidget> AZ1BookModule::BuildMap()
{
	UZ1GameSubsystem* Game = GameState();
	MakeSheet();
	const FVector Me = Game ? Game->ViewerGamePos() : FVector::ZeroVector;
	if (!MapView.bCentred) { MapView = {Me.X, Me.Z, 2.4, true}; }
	TWeakObjectPtr<AZ1BookModule> Self(this);

	TSharedRef<SZ1Map> Paper = SNew(SZ1Map, &SheetBrush, &MapView);
	Paper->Me = [Self](double& X, double& Z, double& Yaw)
	{
		const UZ1GameSubsystem* G = Self.IsValid() ? Self->GameState() : nullptr;
		if (!G) return false;
		const FVector P = G->ViewerGamePos();
		X = P.X; Z = P.Z;
		Yaw = G->LocalPlayer.IsValid() ? G->LocalPlayer->GetGameYaw() : 0.0;
		return true;
	};
	Paper->Marks = [Self](TArray<FZ1MapMark>& Out)
	{
		UZ1GameSubsystem* G = Self.IsValid() ? Self->GameState() : nullptr;
		if (!G) return;
		const FLinearColor Ink = FLinearColor::FromSRGBColor(FColor(0x2b, 0x30, 0x26)), Warn = FLinearColor::FromSRGBColor(FColor(0x9c, 0x2a, 0x20)),
			Pencil = FLinearColor::FromSRGBColor(FColor(0x3d, 0x5a, 0x5c));
		for (const FZ1Site& S : G->Data().Sites) Out.Add({S.Pos.X, S.Pos.Z, 0, S.Name, Ink});
		for (const auto& Shake : Self->Agitation)
		{
			if (Shake.Value <= 0.15 || Shake.Key < 0 || Shake.Key >= static_cast<int32>(G->Rules().Buildings.size())) continue;
			const z1::Building& B = G->Rules().Buildings[Shake.Key];
			Out.Add({B.Cx + B.W / 2.0 - z1::MAP_HALF, B.Cz + B.D / 2.0 - z1::MAP_HALF, FMath::Max(B.W, B.D) * 0.8, FString(), Warn});
		}
		for (TActorIterator<AZ1EventsModule> It(Self->GetWorld()); It; ++It)
		{
			for (const z1::events::Mark& M : It->GetStore().Marks(Self->GetWorld()->GetTimeSeconds()))
			{
				if (!M.Moving) Out.Add({M.X, M.Z, M.R, Str(M.Label), M.Strong ? Warn : Pencil});
			}
		}
		for (const z1::book::Note& N : Self->Notes) Out.Add({N.X, N.Z, 0, Str(N.Text), Pencil});
		if (Self->bPinned) Out.Add({Self->PinX, Self->PinZ, 0, FString(TEXT("here")), Pencil});
	};
	Paper->OnPick = [Self](double X, double Z)
	{
		if (!Self.IsValid()) return;
		Self->bPinned = true;
		Self->PinX = X;
		Self->PinZ = Z;
	};

	auto Write = [Self]()
	{
		UZ1GameSubsystem* G = Self.IsValid() ? Self->GameState() : nullptr;
		if (!G) return;
		const FString Line = Self->NoteDraft.TrimStartAndEnd().Left(60);
		if (Line.IsEmpty()) return;
		const FVector P = G->ViewerGamePos();
		Self->Notes.push_back({Self->bPinned ? Self->PinX : P.X, Self->bPinned ? Self->PinZ : P.Z, Utf8(Line)});
		Self->NoteDraft.Reset();
		Self->bPinned = false;
		Self->SaveNotes();
		Self->Sound(TEXT("pencil"));
		Self->bDirty = true;
	};

	TSharedRef<SScrollBox> Written = SNew(SScrollBox);
	if (Notes.empty()) Written->AddSlot()[ Label(TEXT("Click anywhere on the map, then write what you found."), 12, Dim()) ];
	for (int32 I = 0; I < static_cast<int32>(Notes.size()); ++I)
	{
		Written->AddSlot().Padding(0, 3)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[ Button(Str(Notes[I].Text), [Self, I]()
			{
				if (!Self.IsValid() || I >= static_cast<int32>(Self->Notes.size())) return;
				Self->MapView = {Self->Notes[I].X, Self->Notes[I].Z, FMath::Max(4.0, Self->MapView.Zoom), true};
			}, 11, FSlateColor(Dim())) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 0, 0)
			[ Button(TEXT("Rub out"), [Self, I]()
			{
				if (!Self.IsValid() || I >= static_cast<int32>(Self->Notes.size())) return;
				Self->Notes.erase(Self->Notes.begin() + I);
				Self->SaveNotes();
				Self->bDirty = true;
			}, 10, FSlateColor(Dim())) ]
		];
	}

	TSharedRef<SVerticalBox> Side = SNew(SVerticalBox);
	Row(*Side, Label(TEXT("Your notes"), 18, Chalk(), true));
	Side->AddSlot().FillHeight(1.f)[ Written ];
	Row(*Side, SNew(SEditableTextBox).HintText(FText::FromString(TEXT("What is here?"))).Text(FText::FromString(NoteDraft))
		.OnTextChanged_Lambda([Self](const FText& V) { if (Self.IsValid()) Self->NoteDraft = V.ToString(); })
		.OnTextCommitted_Lambda([Write](const FText&, ETextCommit::Type How) { if (How == ETextCommit::OnEnter) Write(); }));
	Row(*Side, SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("Write it down"), Write, 11) ]
		+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 0, 0)
		[ Button(TEXT("Where am I"), [Self]()
		{
			const UZ1GameSubsystem* G = Self.IsValid() ? Self->GameState() : nullptr;
			if (!G) return;
			const FVector P = G->ViewerGamePos();
			Self->MapView = {P.X, P.Z, FMath::Max(3.0, Self->MapView.Zoom), true};
		}, 11, FSlateColor(Dim())) ]);
	Row(*Side, Label(TEXT("Drag to move, wheel to zoom."), 11, Dim()));

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(SZ1Map::Side).HeightOverride(SZ1Map::Side)[ Paper ] ]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(16, 0, 0, 0)[ Side ];
}
