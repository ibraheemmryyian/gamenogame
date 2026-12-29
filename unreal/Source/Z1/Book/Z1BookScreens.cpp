// The field book: pack and crafting (or whatever was opened), journal, map and road. Words as in
// client/src/ui/book.js.
#include "Book/Z1BookModule.h"
#include "Book/Z1PackCell.h"
#include "Core/Z1GameSubsystem.h"
#include "Core/Z1PlayerPawnBase.h"
#include "Events/Z1EventsModule.h"
#include "Online/Z1Panel.h"
#include "Dom/JsonObject.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TextureResource.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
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

FZ1CellLook AZ1BookModule::LookOf(const z1::book::Slot& S) const
{
	FZ1CellLook Look;
	Look.bEmpty = S.Empty();
	if (Look.bEmpty) return Look;
	const z1::book::ItemDef* D = Catalog.Item(S.Id);
	Look.Name = Str(D ? D->Name : S.Id);
	Look.Icon = z1::hud::Icon(S.Id, D ? D->Kind : std::string());
	if (S.Mag >= 0 && D && D->Mag > 0) Look.Corner = FString::Printf(TEXT("%d/%d"), S.Mag, D->Mag);
	else if (S.N > 1) Look.Corner = FString::Printf(TEXT("x%d"), S.N);
	// only weapons and tools wear
	if (D && (D->Dmg > 0 || D->Wear > 0)) Look.Condition = static_cast<float>(S.Cond / 100.0);
	return Look;
}

TSharedRef<SWidget> AZ1BookModule::PackCell(const FZ1CellLook& Look, bool bBox, int32 Index)
{
	TWeakObjectPtr<AZ1BookModule> Self(this);
	TSharedRef<SZ1Cell> Square = SNew(SZ1Cell).Look(Look);
	Square->bBox = bBox;
	Square->Index = Index;
	Square->IsPicked = [Self, bBox, Index]() { return Self.IsValid() && Self->bPicked && Self->bSelBox == bBox && Self->Sel == Index; };
	Square->OnPick = [Self, bBox, Index]() { if (Self.IsValid()) Self->ClickSlot(bBox, Index); };
	Square->OnMain = [Self, bBox, Index]() { if (Self.IsValid()) Self->MainAction(bBox, Index); };
	Square->OnAcross = [Self, bBox, Index]() { if (Self.IsValid()) Self->Across(bBox, Index); };
	Square->OnHover = [Self, bBox, Index](bool bOn)
	{
		if (!Self.IsValid()) return;
		if (bOn) { Self->Hover = Index; Self->bHoverBox = bBox; }
		else if (Self->Hover == Index && Self->bHoverBox == bBox) Self->Hover = -1;
		Self->ShowAbout();
	};
	Square->OnDropped = [Self, bBox, Index](const FZ1CellDrag& Drag) { if (Self.IsValid()) Self->DropOn(Drag.bBox, Drag.Index, bBox, Index); };
	return Square;
}

TSharedRef<SWidget> AZ1BookModule::BuildSlots(const z1::book::Inventory& Inv, int32 From, int32 To, bool bBox)
{
	const int32 Held = HeldSlot();
	const int32 Across6 = bBox ? 4 : 6;
	TSharedRef<SVerticalBox> Grid = SNew(SVerticalBox);
	TSharedPtr<SHorizontalBox> Line;
	for (int32 I = From; I < To && I < static_cast<int32>(Inv.size()); ++I)
	{
		if ((I - From) % Across6 == 0) Grid->AddSlot().AutoHeight().Padding(0, 2)[ SAssignNew(Line, SHorizontalBox) ];
		FZ1CellLook Look = LookOf(Inv[I]);
		Look.bHeld = !bBox && I == Held;
		if (!bBox && I < 6) Look.Key = I + 1;
		Line->AddSlot().AutoWidth().Padding(0, 0, 4, 0)[ PackCell(Look, bBox, I) ];
	}
	return Grid;
}

void AZ1BookModule::ShowAbout()
{
	if (!AboutBox.IsValid()) return;
	AboutBox->SetContent(BuildAbout());
	// a button in there may have had the keyboard when it was replaced
	if (Panel.IsValid()) FSlateApplication::Get().SetKeyboardFocus(Panel);
}

TSharedRef<SWidget> AZ1BookModule::BuildAbout()
{
	TSharedRef<SVerticalBox> Box2 = SNew(SVerticalBox);
	const z1::book::Inventory Inv = Inventory();
	// what you clicked stays; with nothing clicked, whatever the mouse is over
	const bool bShowBox = bPicked ? bSelBox : bHoverBox;
	const int32 Show = bPicked ? Sel : Hover;
	const z1::book::Inventory& From = bShowBox ? Box.Store : Inv;
	if (MoveFrom >= 0)
	{
		Row(*Box2, Label(TEXT("Click the square to move it to."), 12, Tape()));
		return Box2;
	}
	if (Show < 0 || Show >= static_cast<int32>(From.size()) || From[Show].Empty())
	{
		Row(*Box2, Label(TEXT("Right click: use it, or move it to the open box. Shift click: belt and pack, or box."), 11, Dim()));
		Row(*Box2, Label(TEXT("Drag to move. Over a square: 1 to 6 puts it on the belt, R uses it, X drops it."), 11, Dim()));
		return Box2;
	}
	TWeakObjectPtr<AZ1BookModule> Self(this);
	const Slot& S = From[Show];
	const z1::book::ItemDef* D = Catalog.Item(S.Id);
	Row(*Box2, Label(Str(D ? D->Name : S.Id) + (S.N > 1 ? FString::Printf(TEXT(" x%d"), S.N) : FString()), 16, Chalk(), true));
	FString Facts;
	for (const z1::book::Fact& F : z1::book::Facts(Catalog, S, Known)) Facts += FString::Printf(TEXT("%s%s %s"), Facts.IsEmpty() ? TEXT("") : TEXT("   "), *Str(F.Name), *Str(F.Value));
	Row(*Box2, Label(Facts, 11, Dim()));
	if (!bPicked) return Box2;   // buttons only for a clicked one: they must not change under the mouse

	std::vector<std::string> Acts;
	if (bShowBox) Acts = {"take"};
	else
	{
		if (bHasBox) Acts.push_back("store");
		for (const std::string& A : z1::book::Actions(Catalog, Inv, Show, HeldSlot())) Acts.push_back(A);
		Acts.push_back("move");
		if (Show == HeldSlot() && S.Sup) Acts.push_back("unsup");
		if (Show == HeldSlot() && S.Ext) Acts.push_back("unext");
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
	bool bAny = false;
	for (const Slot& S : Box.Store) bAny = bAny || !S.Empty();
	TSharedRef<SScrollBox> Scroll = SNew(SScrollBox);
	Scroll->AddSlot()[ BuildSlots(Box.Store, 0, static_cast<int32>(Box.Store.size()), true) ];
	Col->AddSlot().FillHeight(1.f)[ Scroll ];
	if (!bAny) Row(*Col, Label(Box.bCorpse ? TEXT("Nothing left on the body.") : TEXT("Empty. Put things here to store them."), 12, Dim()));
	Row(*Col, SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()
		[ Button(TEXT("Take everything (T)"), [Self]() { if (Self.IsValid()) Self->TakeAll(); }, 12, Plate(bAny), bAny) ]);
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
	Row(*Col, SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[ Label(FString(bBench ? TEXT("At a workbench") : TEXT("By hand")) + (Level ? FString::Printf(TEXT(", crafting %d"), Level) : FString()), 11, Dim()) ]
		+ SHorizontalBox::Slot().AutoWidth()
		[ Button(bOnlyMakeable ? TEXT("Show all") : TEXT("Only what I can make"), [Self]() { if (Self.IsValid()) { Self->bOnlyMakeable = !Self->bOnlyMakeable; Self->bDirty = true; } }, 10, Plate(bOnlyMakeable)) ]);
	TSharedRef<SScrollBox> Scroll = SNew(SScrollBox);
	int32 Shown = 0;
	for (const int I : z1::book::SortedRecipes(Catalog, Inv, bBench, Known))
	{
		const z1::book::Recipe& R = Catalog.Recipes[I];
		const z1::book::RecipeState State = z1::book::State(R, Inv, bBench, Known);
		if (bOnlyMakeable && !State.Ok) continue;
		++Shown;
		auto NameOf = [this](const std::string& Id) { const z1::book::ItemDef* D = Catalog.Item(Id); return Str(D ? D->Name : Id); };
		// each thing it takes, red for what you are short of
		TSharedRef<SWrapBox> Needs = SNew(SWrapBox).UseAllottedSize(true);
		for (const z1::book::Have& H : State.Needs)
		{
			const FString Words = H.Ok ? FString::Printf(TEXT("%d %s"), H.N, *NameOf(H.Id)) : FString::Printf(TEXT("%s %d/%d"), *NameOf(H.Id), H.Count, H.N);
			const TSharedRef<STextBlock> Ingredient = Label(Words, 10, H.Ok ? Dim() : Red());
			Ingredient->SetAutoWrapText(false);
			Needs->AddSlot().Padding(0, 0, 8, 0)[ Ingredient ];
		}
		FString Note = FString::Printf(TEXT("%s s"), *Str(z1::book::Number(R.Time)));
		if (State.Locked) Note += TEXT(", needs its schematic");
		else if (State.NeedsBench) Note += TEXT(", needs a workbench");

		const std::string Id = R.Id;
		auto Make = [Self, Id]()
		{
			if (!Self.IsValid()) return;
			const TSharedRef<FJsonObject> Ask = MakeShared<FJsonObject>();
			Ask->SetStringField(TEXT("id"), Str(Id));
			Self->Send(TEXT("craft"), Ask);
			Self->Sound(TEXT("bandage"));
			Self->Close();    // walking off stops it, so give the feet back
		};
		const z1::book::ItemDef* Out = Catalog.Item(R.Out);
		FZ1CellLook Look;
		Look.Icon = z1::hud::Icon(R.Out, Out ? Out->Kind : std::string());
		Look.bDim = !State.Ok;
		if (R.OutN > 1) Look.Corner = FString::Printf(TEXT("x%d"), R.OutN);
		TSharedRef<SZ1Cell> Picture = SNew(SZ1Cell).Look(Look).Size(FVector2D(46, 42));
		if (State.Ok) Picture->OnMain = Make;
		Scroll->AddSlot().Padding(0, 2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[ Picture ]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ Label(NameOf(R.Out), 12, State.Ok ? Chalk() : Dim(), true) ]
				+ SVerticalBox::Slot().AutoHeight()[ Needs ]
				+ SVerticalBox::Slot().AutoHeight()[ Label(Note, 9, Dim()) ]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 12, 0)
			[ Button(TEXT("Make"), Make, 11, Plate(State.Ok), State.Ok) ]
		];
	}
	if (!Shown) Scroll->AddSlot()[ Label(TEXT("Nothing you carry makes anything yet."), 12, Dim()) ];
	Col->AddSlot().FillHeight(1.f)[ Scroll ];
	return Col;
}

TSharedRef<SWidget> AZ1BookModule::BuildPack()
{
	const z1::book::Inventory Inv = Inventory();
	const double Weight = z1::book::WeightOf(Catalog, Inv);
	const float Full = static_cast<float>(Weight / FMath::Max(1.0, Catalog.MaxWeight));
	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	Row(*Left, SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ Label(TEXT("Pack"), 18, Chalk(), true) ]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(14, 0, 10, 0)
		[
			// the weight as a bar
			SNew(SBox).HeightOverride(6)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(FMath::Clamp(Full, 0.001f, 1.f))
				[ SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Full > 1.f ? Red() : Tape()) ]
				+ SHorizontalBox::Slot().FillWidth(FMath::Clamp(1.f - Full, 0.001f, 1.f))
				[ SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Dim() * 0.25f) ]
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[ Label(FString::Printf(TEXT("%.1f of %s kg"), Weight, *Str(z1::book::Number(Catalog.MaxWeight))), 12, Full > 1.f ? Red() : Dim()) ]);
	Row(*Left, BuildSlots(Inv, 6, static_cast<int32>(Inv.size()), false));
	Row(*Left, Label(TEXT("Belt"), 12, Tape(), true), 4);
	Row(*Left, BuildSlots(Inv, 0, 6, false));
	Row(*Left, SAssignNew(AboutBox, SBox)[ BuildAbout() ], 8);
	TSharedRef<SScrollBox> Scroll = SNew(SScrollBox);
	Scroll->AddSlot()[ Left ];
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(568)[ Scroll ] ]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(12, 0, 0, 0)[ bHasBox ? BuildStorage() : BuildCraft() ];
}

void AZ1BookModule::ClickSlot(bool bBox, int32 Index)
{
	const z1::book::Inventory Inv = Inventory();
	const z1::book::Inventory& From = bBox ? Box.Store : Inv;
	if (MoveFrom >= 0 && !bBox)
	{
		if (MoveFrom < static_cast<int32>(Inv.size())) MoveStack(MoveFrom, Index, Inv[MoveFrom].N);
		MoveFrom = -1;
		bPicked = false;
	}
	else
	{
		MoveFrom = -1;
		Sel = Index;
		bSelBox = bBox;
		bPicked = Index >= 0 && Index < static_cast<int32>(From.size()) && !From[Index].Empty();
	}
	ShowAbout();
}

// right click or double click: take it or put it away with a box open, else the first thing it can do
void AZ1BookModule::MainAction(bool bBox, int32 Index)
{
	const z1::book::Inventory Inv = Inventory();
	const z1::book::Inventory& From = bBox ? Box.Store : Inv;
	if (Index < 0 || Index >= static_cast<int32>(From.size()) || From[Index].Empty()) return;
	Sel = Index;
	bSelBox = bBox;
	MoveFrom = -1;
	if (bBox) { Act("take"); return; }
	if (bHasBox) { Act("store"); return; }
	const std::vector<std::string> Acts = z1::book::Actions(Catalog, Inv, Index, HeldSlot());
	if (!Acts.empty()) Act(Acts.front());
}

// shift click: across to the other side
void AZ1BookModule::Across(bool bBox, int32 Index)
{
	const z1::book::Inventory Inv = Inventory();
	if (bBox || bHasBox) { MainAction(bBox, Index); return; }
	if (Index < 0 || Index >= static_cast<int32>(Inv.size()) || Inv[Index].Empty()) return;
	const bool bOnBelt = Index < 6;
	const int32 First = bOnBelt ? 6 : 0, Last = bOnBelt ? static_cast<int32>(Inv.size()) : 6;
	for (int32 K = First; K < Last; ++K) if (Inv[K].Empty()) { MoveStack(Index, K, Inv[Index].N); return; }
}

void AZ1BookModule::DropOn(bool bFromBox, int32 From, bool bToBox, int32 To)
{
	const z1::book::Inventory Inv = Inventory();
	const z1::book::Inventory& Source = bFromBox ? Box.Store : Inv;
	if (From < 0 || From >= static_cast<int32>(Source.size()) || Source[From].Empty()) return;
	// the server picks the square when something crosses between pack and box
	if (bFromBox != bToBox) Transfer(bFromBox, From, Source[From].N);
	else if (!bFromBox && From != To) MoveStack(From, To, Source[From].N);
	bPicked = false;
}

void AZ1BookModule::TakeAll()
{
	for (int32 I = 0; I < static_cast<int32>(Box.Store.size()); ++I)
	{
		if (!Box.Store[I].Empty()) Transfer(true, I, Box.Store[I].N);
	}
}

// keys on the pack page act on the square under the mouse, else the one clicked
bool AZ1BookModule::PackKey(const FKey& Key)
{
	if (bHasBox && Key == EKeys::T) { TakeAll(); return true; }
	const bool bBox = Hover >= 0 ? bHoverBox : bSelBox;
	const int32 At = Hover >= 0 ? Hover : (bPicked ? Sel : -1);
	const z1::book::Inventory Inv = Inventory();
	const z1::book::Inventory& From = bBox ? Box.Store : Inv;
	if (At < 0 || At >= static_cast<int32>(From.size()) || From[At].Empty()) return false;
	if (Key == EKeys::R) { MainAction(bBox, At); return true; }
	if (bBox) return false;
	if (Key == EKeys::X || Key == EKeys::Delete)
	{
		Sel = At;
		bSelBox = false;
		Act("drop");
		bPicked = false;
		return true;
	}
	const FKey Digits[6] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six};
	for (int32 I = 0; I < 6; ++I)
	{
		if (Key != Digits[I]) continue;
		if (I != At) MoveStack(At, I, From[At].N);
		bPicked = false;
		return true;
	}
	return false;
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
