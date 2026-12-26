// Talking and trading. Choices are numbered for the keyboard; locked ones say why. Words as in
// client/src/ui/talk.js.
#include "Book/Z1BookModule.h"
#include "Core/Z1GameSubsystem.h"
#include "Online/Z1Panel.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

using namespace Z1Panel;

void AZ1BookModule::Pick(int32 Index)
{
	if (!Choices.IsValidIndex(Index) || Choices[Index].bLocked) return;
	const FString Id = Choices[Index].Id;
	const TSharedRef<FJsonObject> Ask = MakeShared<FJsonObject>();
	Ask->SetNumberField(TEXT("npc"), Npc);
	Ask->SetStringField(TEXT("choice"), Id);
	Sound(TEXT("pencil"));
	Send(TEXT("dialog"), Ask);
	if (Id == TEXT("bye")) Close(false);
}

TSharedRef<SWidget> AZ1BookModule::BuildTalk()
{
	TWeakObjectPtr<AZ1BookModule> Self(this);
	const UZ1GameSubsystem* Game = GameState();
	FString Who = NpcRole, Faction;
	if (const TSharedPtr<FJsonObject>* Card = Game ? Game->Cards.Find(Npc) : nullptr)
	{
		FString Trade;
		(*Card)->TryGetStringField(TEXT("role"), Trade);
		(*Card)->TryGetStringField(TEXT("faction"), Faction);
		if (!Trade.IsEmpty()) Who = Trade.Left(1).ToUpper() + Trade.Mid(1);
	}
	if (const FFaction* F = Factions.Find(Faction))
	{
		Who += (Who.IsEmpty() ? TEXT("") : TEXT(", ")) + F->Name + TEXT(". They see you as ")
			+ (F->Standing.IsEmpty() || F->Standing == TEXT("stranger") ? FString(TEXT("a stranger")) : F->Standing);
	}

	TSharedRef<SVerticalBox> Box2 = SNew(SVerticalBox);
	Row(*Box2, Label(NpcName.IsEmpty() ? FString(TEXT("Stranger")) : NpcName, 30, Chalk(), true));
	Row(*Box2, Label(Who, 12, Dim()));
	Row(*Box2, Label(NpcText, 16, Chalk()), 14);
	bool bCanLeave = false;
	for (int32 I = 0; I < Choices.Num(); ++I)
	{
		const FChoice& C = Choices[I];
		bCanLeave = bCanLeave || (!C.bLocked && C.Id == TEXT("bye"));
		FString Words = FString::Printf(TEXT("%d   %s"), I + 1, *C.Text);
		if (C.bLocked) Words += TEXT("   (") + (C.Locked.IsEmpty() ? FString(TEXT("Not possible right now")) : C.Locked) + TEXT(")");
		Row(*Box2, SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()
			[ Button(Words, [Self, I]() { if (Self.IsValid()) Self->Pick(I); }, 14, FSlateColor(C.bLocked ? Dim() * 0.45f : Chalk()), !C.bLocked) ]);
	}
	if (!bCanLeave)
	{
		Row(*Box2, SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()
			[ Button(TEXT("E   Leave"), [Self]() { if (Self.IsValid()) Self->Close(); }, 14, FSlateColor(Dim())) ]);
	}
	return Box2;
}

TSharedRef<SWidget> AZ1BookModule::BuildTrade()
{
	TWeakObjectPtr<AZ1BookModule> Self(this);
	const z1::book::Inventory Mine = Inventory();
	// what was offered may have gone since
	auto Trim = [](z1::book::Pile& P, const z1::book::Inventory& From)
	{
		for (auto It = P.begin(); It != P.end();)
		{
			if (It->first >= static_cast<int>(From.size()) || From[It->first].Empty()) It = P.erase(It);
			else { It->second = FMath::Min(It->second, From[It->first].N); ++It; }
		}
	};
	Trim(Give, Mine);
	Trim(Take, Stock);

	auto Column = [this, Self](const z1::book::Inventory& From, bool bTheirs)
	{
		TSharedRef<SScrollBox> Scroll = SNew(SScrollBox);
		const z1::book::Pile& Chosen = bTheirs ? Take : Give;
		for (int32 I = 0; I < static_cast<int32>(From.size()); ++I)
		{
			const z1::book::Slot& S = From[I];
			if (S.Empty()) continue;
			const z1::book::ItemDef* D = Catalog.Item(S.Id);
			const auto Price = Buy.find(S.Id);
			const double Worth = bTheirs ? Prices[I] : (Price == Buy.end() ? 0.0 : Price->second);
			const auto Offered = Chosen.find(I);
			FString Words = FString::Printf(TEXT("%s x%d   %s each"), *Str(D ? D->Name : S.Id), S.N, *Str(z1::book::Number(FMath::RoundToDouble(Worth * 10) / 10)));
			if (Offered != Chosen.end()) Words += FString::Printf(TEXT("   [%d of %d]"), Offered->second, S.N);
			const int32 Count = S.N;
			Scroll->AddSlot().Padding(0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[ Button(Words, [Self, I, bTheirs, Count]()
				{
					if (!Self.IsValid()) return;
					z1::book::Offer(bTheirs ? Self->Take : Self->Give, I, Count);
					Self->bDirty = true;
				}, 11, FSlateColor(Offered != Chosen.end() ? Tape() : Dim())) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0, 10, 0)
				[ Button(TEXT("x"), [Self, I, bTheirs]()
				{
					if (!Self.IsValid()) return;
					(bTheirs ? Self->Take : Self->Give).erase(I);
					Self->bDirty = true;
				}, 11, FSlateColor(Dim())) ]
			];
		}
		return Scroll;
	};

	const z1::book::Deal Deal = z1::book::Weigh(Mine, Give, Buy, Prices, Take, Credit);
	bool bStock = false;
	for (const z1::book::Slot& S : Stock) bStock = bStock || !S.Empty();

	TSharedRef<SVerticalBox> Theirs = SNew(SVerticalBox);
	Row(*Theirs, Label((NpcName.IsEmpty() ? FString(TEXT("Trader")) : NpcName) + TEXT(" has"), 18, Chalk(), true));
	Row(*Theirs, Label(TEXT("Your credit: ") + Str(z1::book::Number(Credit)), 12, Tape()));
	if (bStock) Theirs->AddSlot().FillHeight(1.f)[ Column(Stock, true) ];
	else Row(*Theirs, Label(TEXT("Nothing left to trade today."), 12, Dim()));
	TSharedRef<SVerticalBox> Ours = SNew(SVerticalBox);
	Row(*Ours, Label(TEXT("Your pack"), 18, Chalk(), true));
	Row(*Ours, Label(TEXT(" "), 12, Dim()));
	Ours->AddSlot().FillHeight(1.f)[ Column(Mine, false) ];

	const bool bCanDeal = Deal.Any && !Deal.Short;
	TSharedRef<SHorizontalBox> Acts = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)
		[ Button(TEXT("Offer the trade"), [Self]()
		{
			if (!Self.IsValid()) return;
			auto Pairs = [](const z1::book::Pile& P)
			{
				TArray<TSharedPtr<FJsonValue>> Out;
				for (const auto& Q : P) Out.Add(MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{MakeShared<FJsonValueNumber>(Q.first), MakeShared<FJsonValueNumber>(Q.second)}));
				return Out;
			};
			const TSharedRef<FJsonObject> Ask = MakeShared<FJsonObject>();
			Ask->SetNumberField(TEXT("npc"), Self->Npc);
			Ask->SetArrayField(TEXT("give"), Pairs(Self->Give));
			Ask->SetArrayField(TEXT("take"), Pairs(Self->Take));
			Self->Send(TEXT("trade"), Ask);
			Self->Give.clear();
			Self->Take.clear();
			Self->bDirty = true;
		}, 13, FSlateColor(bCanDeal ? Chalk() : Dim() * 0.45f), bCanDeal) ]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)
		[ Button(TEXT("Back to talking"), [Self]()
		{
			if (!Self.IsValid()) return;
			const TSharedRef<FJsonObject> Ask = MakeShared<FJsonObject>();
			Ask->SetNumberField(TEXT("npc"), Self->Npc);
			Ask->SetStringField(TEXT("choice"), TEXT("hello"));
			Self->Send(TEXT("dialog"), Ask);
		}, 13, FSlateColor(Dim())) ]
		+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("Leave"), [Self]() { if (Self.IsValid()) Self->Close(); }, 13, FSlateColor(Dim())) ];

	TSharedRef<SVerticalBox> All = SNew(SVerticalBox);
	All->AddSlot().FillHeight(1.f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f)[ Ours ]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(16, 0, 0, 0)[ Theirs ]
	];
	Row(*All, Label(Deal.Any ? Str(Deal.Verdict) : FString(TEXT("Click what you want, and what you will give for it. Each click adds more.")), 13, Deal.Short ? Red() : Chalk()), 6);
	Row(*All, Acts);
	return All;
}
