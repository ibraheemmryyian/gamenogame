#include "Loot/Z1PackWidget.h"
#include "Loot/Z1LootActor.h"
#include "Building/Z1BuildCommon.h"
#include "Building/Rules/Z1Buildables.h"
#include "Loot/Rules/Z1Inventory.h"
#include "InputCoreTypes.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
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
}

void SZ1Pack::Construct(const FArguments&, AZ1LootActor* InOwner)
{
	Owner = InOwner;
	Rebuild();
}

FReply SZ1Pack::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Owner.IsValid() && (Key == EKeys::Tab || Key == EKeys::Escape || Key == EKeys::B))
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
	BuildPlans(*Left);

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
				SNew(SScrollBox) + SScrollBox::Slot()[Left]
			]
		]
	];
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

