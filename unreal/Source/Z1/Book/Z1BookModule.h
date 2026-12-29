// The field book (pack and crafting or a storage box, journal, map, road), talking and trading, and E on doors
// and people. Rules/Z1Book.h has the rules; the server decides what actually happens.
#pragma once

#include "CoreMinimal.h"
#include "Core/Z1ModuleActor.h"
#include "Net/Z1NetSubsystem.h"
#include "Rules/Z1Book.h"
#include "Styling/SlateBrush.h"
#include "Book/Z1Map.h"
#include "Book/Z1PackCell.h"
#include <map>
#include <set>
#include <string>
#include <vector>
#include "Z1BookModule.generated.h"

class FJsonObject;
class SBox;
class SWidget;
class SZ1Panel;
class UTexture2D;

UCLASS()
class AZ1BookModule : public AZ1ModuleActor
{
	GENERATED_BODY()
public:
	// after loot: something lying on the floor is picked up before the door behind it opens
	virtual int32 GetModuleOrder() const override { return 45; }
	virtual void InitModule(UZ1GameSubsystem& Game) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual bool HandleInteract(bool bPressed) override;
	virtual bool GetPrompt(FZ1Prompt& Out) const override;

private:
	enum class EView : uint8 { None, Pack, Journal, Map, Road, Talk, Trade };
	struct FEntry { FString Kind, Text, Note; int32 Day = 1; double Hour = 0; };
	struct FStorage { int32 Id = 0; FString Name; bool bCorpse = false; z1::book::Inventory Store; };
	struct FChoice { FString Id, Text, Locked; bool bLocked = false; };
	struct FFaction { FString Name, Standing; double Rep = 0; };
	struct FBench { double X = 0, Z = 0; };
	struct FStoryGoal { FString Text; int32 Have = 0, Goal = 1; };
	struct FStoryPoint { int32 Id = 0; FString Label, Verb; z1::book::Place At; };
	struct FStory
	{
		int32 N = 0, Of = 0;                     // chapter, from 1; 0 until the server says
		FString Title, Brief, Where, Next;          // Next: what this player should do now
		bool bDone = false, bCall = false, bWhere = false;
		double HoldEnd = 0.0;                    // world seconds, 0 for none
		z1::book::Place Place;
		TArray<FStoryGoal> Goals;
		TArray<FStoryPoint> Points;              // things within reach of the story
		TArray<FString> Extra, Book;             // more lines for the screen, and for the field book
	};

	void LoadCatalog(UZ1GameSubsystem& Game);
	void HandleMessage(const FString& Type, const TSharedPtr<FJsonObject>& Message);
	void HandleStatus(const FString& State, const FString& Detail);
	void HandleActors(const z1::ActorSnapshot& Snapshot);
	void HandleStruct(const FJsonObject& Struct);
	void ReadProg(const FJsonObject& Prog);
	void ShowGoal();
	void ReadStory(const FJsonObject& Message);
	bool CanCall() const;
	const FStoryPoint* PointInReach() const;
	FString KitLine(const z1::book::Stage& S) const;
	void Log(const FString& Kind, const FString& Text, const FString& Note = FString());

	void PressPack();
	void PressJournal();
	void PressMap();
	void NoteInteract();
	void Open(EView Next);
	void Close(bool bSayBye = true);
	bool HandleKey(const FKey& Key);
	static bool IsBound(const FName Action, const FKey& Key);
	void Send(const TCHAR* Type, const TSharedRef<FJsonObject>& Body) const;
	void Sound(const TCHAR* Name) const;
	z1::book::Inventory Inventory() const;
	int32 HeldSlot() const;
	bool NearBench() const;
	z1::book::Reach Looking() const;

	TSharedRef<SWidget> BuildBook();
	TSharedRef<SWidget> BuildPack();
	TSharedRef<SWidget> BuildSlots(const z1::book::Inventory& Inv, int32 From, int32 To, bool bBox);
	TSharedRef<SWidget> BuildAbout();
	TSharedRef<SWidget> BuildStorage();
	TSharedRef<SWidget> BuildCraft();
	FZ1CellLook LookOf(const z1::book::Slot& S) const;
	TSharedRef<SWidget> PackCell(const FZ1CellLook& Look, bool bBox, int32 Index);
	void ShowAbout();
	void MainAction(bool bBox, int32 Index);
	void Across(bool bBox, int32 Index);
	void DropOn(bool bFromBox, int32 From, bool bToBox, int32 To);
	void TakeAll();
	bool PackKey(const FKey& Key);
	TSharedRef<SWidget> BuildJournal();
	TSharedRef<SWidget> BuildRoad();
	TSharedRef<SWidget> BuildMap();
	TSharedRef<SWidget> BuildTalk();
	TSharedRef<SWidget> BuildTrade();
	void Act(const std::string& Action);
	void ClickSlot(bool bBox, int32 Index);
	void MoveStack(int32 From, int32 To, int32 N);
	void Transfer(bool bFromBox, int32 Index, int32 N);
	void Pick(int32 Choice);
	void LoadNotes();
	void SaveNotes() const;
	void MakeSheet();

	z1::book::Catalog Catalog;
	TArray<TPair<FString, double>> Noises;           // "What carries"
	std::vector<std::string> Known;                  // recipes learned
	z1::book::Record Record;
	FStory Story;
	double CallLeft = 0.0, CallTotal = 1.0;        // a slow thing of the story, while it runs
	FString CallText;
	FVector CallFrom = FVector::ZeroVector;
	std::map<std::string, double> Skills;
	TArray<FEntry> Journal;
	FString JournalServer;                          // whose journal that is
	TMap<int32, FString> EventTexts;
	TMap<FString, FFaction> Factions;
	TMap<int32, FBench> Benches;
	TMap<int32, double> Agitation;                   // building -> level
	std::vector<z1::book::Note> Notes;
	uint32 NoteSeed = 0;
	std::vector<z1::book::Person> People;

	// the screen that is up
	TSharedPtr<SZ1Panel> Panel;
	TSharedPtr<SBox> Body;
	EView View = EView::None;
	bool bDirty = false, bWired = false;
	bool bGoalDirty = false;                        // progress arrived and the HUD has not been told
	double LastInteract = -100;

	// pack
	bool bHasBox = false;
	FStorage Box;
	bool bSelBox = false;
	int32 Sel = -1, MoveFrom = -1;
	bool bPicked = false;                          // Sel was clicked, so it stays put
	int32 Hover = -1;                              // the square under the mouse
	bool bHoverBox = false, bOnlyMakeable = false;
	TSharedPtr<SBox> AboutBox;

	// talk and trade
	int32 Npc = 0;
	FString NpcName, NpcText, NpcRole;
	TArray<FChoice> Choices;
	z1::book::Inventory Stock;
	std::vector<double> Prices;
	std::map<std::string, double> Buy;
	double Credit = 0;
	z1::book::Pile Give, Take;

	// map
	UPROPERTY() TObjectPtr<UTexture2D> Sheet;
	FSlateBrush SheetBrush;
	FZ1MapView MapView;
	FString NoteDraft;
	bool bPinned = false;
	double PinX = 0, PinZ = 0;
};
