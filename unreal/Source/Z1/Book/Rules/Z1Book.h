// The field book's rules as plain C++: the pack, crafting, wording, the road, trading, the paper map and what E
// reaches among doors and people. Port of client/src/ui/logic.js, ui/talk.js, ui/map.js and findTarget in
// client/src/player.js.
#pragma once

#include "Z1World.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace z1::book
{
// --- shared tables (Content/Data/shared.json)
struct ItemDef
{
	std::string Id, Name, Kind, Ammo;
	double Weight = 0, Dmg = 0, Range = 0, Rate = 0, Stamina = 0, Food = 0, Water = 0, Heal = 0, Repair = 0, MagX = 1, Fuel = 0, Wear = 0;
	int Stack = 1, Mag = 0, Pellets = 0;
	bool StopsBleed = false, Cures = false, StealthKill = false, Chop = false, Build = false, Suppressible = false;
	std::vector<std::string> Fits;
};
struct Need { std::string Id; int N = 0; };
struct Recipe
{
	std::string Id, Out, Noise;
	int OutN = 1;
	double Time = 0;
	bool Bench = false, Learn = false;
	std::vector<Need> In;
};
struct Milestone { std::string Id, Text; int Goal = 1; };
struct Stage { std::string Rank, About; std::vector<Need> Kit; std::vector<Milestone> Milestones; };
struct Skill { std::string Id, Name, Does; };
struct Catalog
{
	std::map<std::string, ItemDef> Items;
	std::vector<Recipe> Recipes;
	std::map<std::string, int> Tier;
	std::vector<std::string> Rarity;
	std::vector<Stage> Stages;
	std::map<std::string, std::string> Counts;   // milestone id -> record field
	std::vector<Skill> Skills;
	std::vector<double> Levels;
	int MaxLevel = 5;
	double MaxWeight = 42, KeepOnDeath = 0.5;
	const ItemDef* Item(const std::string& Id) const;
};

// --- the pack: inv = [[id, n, meta] | null, ...]
struct Slot
{
	std::string Id;                              // empty: nothing there
	int N = 0;
	double Cond = 100;
	int Mag = -1;                                // rounds in the gun; -1 not said
	bool Sup = false, Ext = false;
	std::string Teaches;                         // a schematic's recipe
	bool Empty() const { return Id.empty(); }
};
using Inventory = std::vector<Slot>;

double WeightOf(const Catalog& C, const Inventory& Inv);
// the server's rules for `move`: merge equal stacks, else swap whole ones. False when it would refuse.
bool Move(const Catalog& C, const Inventory& Inv, int From, int To, int N, Inventory& Out);
int Split(int N);
// use, attach, hold, belt, split, drop: in order, the first is the main one
std::vector<std::string> Actions(const Catalog& C, const Inventory& Inv, int I, int Held);

struct Have { std::string Id; int N = 0, Count = 0; bool Ok = false; };
struct RecipeState { std::vector<Have> Needs; bool NeedsBench = false, Locked = false, Ok = false; };
RecipeState State(const Recipe& R, const Inventory& Inv, bool NearBench, const std::vector<std::string>& Known);
// makeable first, locked last: indices into Catalog::Recipes
std::vector<int> SortedRecipes(const Catalog& C, const Inventory& Inv, bool NearBench, const std::vector<std::string>& Known);

struct Fact { std::string Name, Value; };
std::vector<Fact> Facts(const Catalog& C, const Slot& S, const std::vector<std::string>& Known);
std::string CondWord(double Cond);
std::string Number(double V);                    // as JavaScript prints it, for the values here
std::string StandingWord(double Rep);
std::string Clock(double Hour);

// --- the road
struct Record { std::vector<std::string> Done; std::map<std::string, double> Counts; };
int RankOf(const Catalog& C, const std::vector<std::string>& Done);
int LevelOf(const Catalog& C, double Xp);
double ToNext(const Catalog& C, double Xp);
struct MilestoneView { std::string Text; bool Done = false; int Have = 0, Goal = 1; };
std::vector<MilestoneView> Progress(const Catalog& C, int Stage, const Record& R);
// what to do next, for the HUD: the next rank's unfinished milestones. Rank is empty at the end of the road.
struct Goal { std::string Rank; int Done = 0, Total = 0; std::vector<MilestoneView> Open; };
Goal NextGoal(const Catalog& C, const Record& R, int Max = 3);

// --- the story: the server says where the next step is; the client only needs to know when you stand in it
struct Place { double X = 0, Y = 0, Z = 0, W = 0, D = 0; };   // middle, floor height, footprint in metres
bool AtPlace(const Place& P, double X, double Y, double Z);
std::string Countdown(double Seconds);                         // "4:05"
// a thing of the story to press: close enough to reach, on the same floor
bool InReach(const Place& P, double X, double Y, double Z);

// --- trade: what is offered, as index -> count
using Pile = std::map<int, int>;
void Offer(Pile& P, int Index, int Count);       // a click adds a tenth of the stack, a full one clears
struct Deal { double Give = 0, Take = 0; bool Any = false, Short = false; std::string Verdict; };
Deal Weigh(const Inventory& Mine, const Pile& Give, const std::map<std::string, double>& Buy, const std::vector<double>& Price, const Pile& Take, double Credit);

// --- the map: notes, and the paper itself
struct Note { double X = 0, Z = 0; std::string Text; };
std::string WriteNotes(const std::vector<Note>& Notes);
std::vector<Note> ReadNotes(const std::string& Text);
// Size x Size, 4 bytes a pixel (B, G, R, A), north (-z) at the top. Surface as in FZ1WorldData.
std::vector<uint8_t> DrawMap(const World& W, const std::vector<uint8_t>& Surface, int Size);

// --- E on a door or a person
struct Person { int Id = 0; double X = 0, Y = 0, Z = 0; int Anim = 0, Flags = 0; bool Npc = false; std::string Name, Role; };
struct Eye { double X = 0, Y = 0, Z = 0, CamX = 0, CamY = 0, CamZ = 0, DirX = 0, DirY = 0, DirZ = 1; };
struct Player { double X = 0, Y = 0, Z = 0; int Node = 0; };
struct Reach
{
	enum class EKind { None, Door, Npc };
	EKind Kind = EKind::None;
	int Node = 0, Dir = 0;                       // a door
	bool Open = false;
	int Id = 0;                                  // a person
	std::string Name, Role;
};
Reach Find(const World& W, const Player& P, const Eye& E, const std::vector<Person>& People);
}
