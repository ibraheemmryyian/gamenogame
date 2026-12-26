#include "Loot/Z1PackWidget.h"
#include "Loot/Z1LootActor.h"
#include "Building/Z1BuildCommon.h"
#include "Building/Rules/Z1Buildables.h"
#include "Loot/Rules/Z1LootRules.h"
#include "Loot/Rules/Z1PackView.h"
#include "InputCoreTypes.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

using namespace Z1Build;

namespace
{
	FString ItemName(const std::string& Id)
	{
		const z1::loot::ItemDef* D = z1::loot::FindItem(Id);
		return D ? Str(D->name) : Str(Id);
	}
	FString SlotText(const z1::loot::Stack& S)
	{
		if (S.Empty()) return TEXT("-");
		return S.n > 1 ? FString::Printf(TEXT("%s x%d"), *ItemName(S.id), S.n) : ItemName(S.id);
	}
}

void SZ1Pack::Construct(const FArguments&, AZ1LootActor* InOwner)
{
	Owner = InOwner;
	Rebuild();
}

FReply SZ1Pack::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Owner.IsValid() && (Key == EKeys::Tab || Key == EKeys::Escape || Key == EKeys::B || Key == EKeys::J))
	{
		Owner->Close();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

TSharedRef<SWidget> SZ1Pack::Button(const FString& Text, TFunction<void()> Click, bool bEnabled, bool bMarked)
{
	return SNew(SButton)
		.IsEnabled(bEnabled)
		.IsFocusable(false)
		.ButtonColorAndOpacity(bMarked ? FLinearColor(0.55f, 0.42f, 0.12f) : FLinearColor(0.12f, 0.12f, 0.11f))
		.OnClicked_Lambda([Click]() { Click(); return FReply::Handled(); })
		[
			SNew(STextBlock).Text(FText::FromString(Text)).Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
		];
}

TSharedRef<SWidget> SZ1Pack::Line(const FString& Text, int32 Size, bool bDim)
{
	return SNew(STextBlock)
		.Text(FText::FromString(Text))
		.AutoWrapText(true)
		.ColorAndOpacity(bDim ? FLinearColor(0.45f, 0.44f, 0.40f) : FLinearColor(0.85f, 0.83f, 0.76f))
		.Font(FCoreStyle::GetDefaultFontStyle("Regular", Size));
}

void SZ1Pack::Rebuild()
{
	AZ1LootActor* A = Owner.Get();
	if (!A) return;
	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	TSharedRef<SVerticalBox> Right = SNew(SVerticalBox);
	if (A->Page() == EZ1Book::Pack) BuildPack(*Left, *Right);
	else if (A->Page() == EZ1Book::Plans) BuildPlans(*Left);
	else BuildRoad(*Left);

	TWeakObjectPtr<AZ1LootActor> Weak = A;
	auto Tab = [this, Weak, A](const TCHAR* Name, EZ1Book Page)
	{
		return Button(Name, [Weak, Page]() { if (Weak.IsValid()) Weak->ShowPage(Page); }, true, A->Page() == Page);
	};

	ChildSlot
	.HAlign(HAlign_Center)
	.VAlign(VAlign_Center)
	[
		SNew(SBox).WidthOverride(980).HeightOverride(640)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
			.BorderBackgroundColor(FLinearColor(0.012f, 0.012f, 0.010f, 0.95f))
			.Padding(16)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(2)[Tab(TEXT("Pack (Tab)"), EZ1Book::Pack)]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2)[Tab(TEXT("Building (B)"), EZ1Book::Plans)]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2)[Tab(TEXT("Road (J)"), EZ1Book::Road)]
				]
				+ SVerticalBox::Slot().FillHeight(1).Padding(0, 10, 0, 0)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.2f).Padding(0, 0, 12, 0)[SNew(SScrollBox) + SScrollBox::Slot()[Left]]
					+ SHorizontalBox::Slot().FillWidth(1.0f)[SNew(SScrollBox) + SScrollBox::Slot()[Right]]
				]
			]
		]
	];
}

void SZ1Pack::BuildPack(SVerticalBox& Left, SVerticalBox& Right)
{
	AZ1LootActor* A = Owner.Get();
	const FZ1PackState& S = A->State();
	TWeakObjectPtr<AZ1LootActor> Weak = A;
	auto Add = [](SVerticalBox& Box, TSharedRef<SWidget> W) { Box.AddSlot().AutoHeight().Padding(0, 2)[W]; };
	auto Grid = [this, Weak, A, &S](const z1::loot::Inventory& Inv, int32 From, int32 To, bool bBox)
	{
		TSharedRef<SWrapBox> Wrap = SNew(SWrapBox).UseAllottedSize(true);
		for (int32 I = From; I < To && I < static_cast<int32>(Inv.size()); I++)
		{
			const bool bMarked = A->Selected() == I && A->SelectedInBox() == bBox;
			FString Text = SlotText(Inv[I]);
			if (!bBox && I == S.Slot) Text = TEXT("> ") + Text;
			Wrap->AddSlot().Padding(2)
			[
				SNew(SBox).WidthOverride(170)
				[
					Button(Text, [Weak, I, bBox]() { if (Weak.IsValid()) Weak->Select(I, bBox); }, true, bMarked)
				]
			];
		}
		return Wrap;
	};

	Add(Left, Line(FString::Printf(TEXT("Pack: %.1f of %d kg"), z1::loot::Weight(S.Inv), static_cast<int32>(z1::loot::MaxWeight())), 14));
	Add(Left, Grid(S.Inv, z1::loot::BeltSlots, static_cast<int32>(S.Inv.size()), false));
	Add(Left, Line(TEXT("On your belt, keys 1 to 6"), 11, true));
	Add(Left, Grid(S.Inv, 0, z1::loot::BeltSlots, false));

	const z1::loot::Inventory& From = A->SelectedInBox() ? S.Box : S.Inv;
	const int32 Sel = A->Selected();
	if (Sel >= 0 && Sel < static_cast<int32>(From.size()) && !From[Sel].Empty())
	{
		const z1::loot::Stack& Item = From[Sel];
		const z1::loot::Meta* Meta = Item.hasMeta ? &Item.meta : nullptr;
		Add(Left, Line(SlotText(Item), 13));
		FString Facts;
		for (const auto& [Label, Value] : z1::loot::ItemFacts(Item.id, Meta, S.Known)) Facts += Str(Label) + TEXT(" ") + Str(Value) + TEXT("   ");
		Add(Left, Line(Facts, 10, true));
		std::vector<std::string> Verbs;
		if (A->SelectedInBox()) Verbs.push_back("take");
		else
		{
			if (S.BoxId) Verbs.push_back("store");
			for (const std::string& V : z1::loot::ItemActions(S.Inv, Sel, S.Slot)) Verbs.push_back(V);
			if (Sel == S.Slot && Meta && Meta->sup) Verbs.push_back("unsup");
			if (Sel == S.Slot && Meta && Meta->ext) Verbs.push_back("unext");
		}
		TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true);
		for (const std::string& Verb : Verbs)
		{
			const FString V = Str(Verb);
			const TCHAR* Words = Verb == "take" ? TEXT("Take") : Verb == "store" ? TEXT("Put away") : Verb == "use" ? TEXT("Use") : Verb == "attach" ? TEXT("Fit to the gun in your hand")
				: Verb == "hold" ? TEXT("Take in hand") : Verb == "belt" ? TEXT("Put on belt") : Verb == "split" ? TEXT("Split in half") : Verb == "unsup" ? TEXT("Take off suppressor")
				: Verb == "unext" ? TEXT("Take off long magazine") : TEXT("Drop");
			Row->AddSlot().Padding(2)[Button(Words, [Weak, V]() { if (Weak.IsValid()) Weak->Act(V); })];
		}
		Add(Left, Row);
	}

	if (S.BoxId)
	{
		Add(Right, Line(S.BoxName, 14));
		Add(Right, Grid(S.Box, 0, static_cast<int32>(S.Box.size()), true));
		Add(Right, Button(TEXT("Take everything"), [Weak]() { if (Weak.IsValid()) Weak->TakeAll(); }));
		return;
	}
	Add(Right, Line(S.bNearBench ? TEXT("Make (at a workbench)") : TEXT("Make (by hand)"), 14));
	for (const auto& [Recipe, St] : z1::loot::SortedRecipes(S.Inv, S.bNearBench, S.Known))
	{
		FString Text = ItemName(Recipe->out.item);
		if (Recipe->out.n > 1) Text += FString::Printf(TEXT(" x%d"), Recipe->out.n);
		Text += TEXT(":");
		for (const z1::loot::Need& N : St.need)
		{
			Text += FString::Printf(TEXT(" %d %s"), N.n, *ItemName(N.id));
			if (!N.ok) Text += FString::Printf(TEXT(" (have %d)"), N.have);
			Text += TEXT(",");
		}
		Text.RemoveFromEnd(TEXT(","));
		if (St.locked) Text += TEXT(". Needs its schematic");
		else if (St.bench) Text += TEXT(". Needs a workbench");
		const std::string Id = Recipe->id;
		Add(Right, Button(Text, [Weak, Id]() { if (Weak.IsValid()) Weak->Craft(Id); }, St.ok));
	}
}

void SZ1Pack::BuildPlans(SVerticalBox& Left)
{
	AZ1LootActor* A = Owner.Get();
	const FZ1PackState& S = A->State();
	TWeakObjectPtr<AZ1LootActor> Weak = A;
	Left.AddSlot().AutoHeight().Padding(0, 2)[Line(TEXT("Choose what to mark out. Then walk up and hold E, or swing the hammer"), 12)];
	for (const z1::build::Buildable& B : z1::build::Buildables())
	{
		FString Text = Str(B.name) + TEXT(":");
		for (const z1::build::Cost& C : B.cost)
		{
			const int32 Have = z1::loot::Count(S.Inv, C.item);
			Text += FString::Printf(TEXT(" %d %s (have %d),"), C.n, *ItemName(C.item), Have);
		}
		Text.RemoveFromEnd(TEXT(","));
		const FString Id = Str(B.id);
		Left.AddSlot().AutoHeight().Padding(0, 1)[Button(Text, [Weak, Id]() { if (Weak.IsValid()) Weak->Plan(Id); })];
	}
}

void SZ1Pack::BuildRoad(SVerticalBox& Left)
{
	AZ1LootActor* A = Owner.Get();
	const FZ1PackState& S = A->State();
	const auto& Skills = z1::loot::Skills();
	for (const z1::loot::Skill& K : Skills)
	{
		const std::string Id = K.id;
		const double Xp = Id == "scav" ? S.Skills.scav : Id == "craft" ? S.Skills.craft : S.Skills.med;
		Left.AddSlot().AutoHeight()[Line(FString::Printf(TEXT("%s: level %d. %s"), *Str(K.name), z1::loot::LevelOf(Xp), *Str(K.does)), 12)];
	}
	const z1::loot::RoadView Road = z1::loot::Road(S.Record);
	for (const z1::loot::StageView& Stage : Road.stages)
	{
		Left.AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Line(Str(Stage.stage->rank) + (Stage.reached ? TEXT(" (reached)") : Stage.next ? TEXT(" (next)") : TEXT("")), 14, !Stage.reached && !Stage.next)];
		for (const z1::loot::MilestoneView& M : Stage.milestones)
		{
			Left.AddSlot().AutoHeight()[Line(FString::Printf(TEXT("%s %s (%d of %d)"), M.done ? TEXT("[x]") : TEXT("[ ]"), *Str(M.m->text), M.have, M.m->goal), 10, M.done)];
		}
	}
}
