// The shared pieces that dress downtown, and where they go. Each has a slot name, so a better mesh can replace ours
// without touching the code (docs/unreal/ASSETS.md). Plain C++.
#pragma once
#include <vector>
#include "Z1CityPlan.h"

namespace z1::city
{
enum class Part : uint8_t
{
	// the map's own street furniture: the server knows where it stands and blocks it
	Lamp, Signal, Hydrant, TrashCan, Trashbag, Barrier, Searchlight,
	// on walls
	FireEscape, EscapeLadder, WindowAc, Balcony, BladeSign, MeterBox, WallBit, Ivy,
	// on roofs
	RoofAc, RoofVent, WaterTank, RoofHut, PlantRoom, Mast, Dish,
	// doors
	DoorShop, DoorPanel, DoorSteel,
	// on the ground
	Kerb, Drain, Manhole, Cabinet, NewsBox, Sandbags, Bags, Pallet, Rubble, Weeds, Papers, Leaves, Junk, Leaning, Billboard,
	// what people left when it went wrong (Z1CityStoryKit.cpp)
	Skid, Stain, GlassSpill, Luggage, Bedding, Hearth, Canopy, Heap, Graffiti, Posters, Memorial, Covered, Tape, Casings, Bin, Phone, Vending, Goods,
	// what marks a place outside town from far off, all on roofs
	TowerCab, Stack, Windsock, Hopper,
	// one metre of fence, on the line between two cells
	FenceLog, FenceConcrete, FenceScrap,
	// over the street
	Cable, Banner,
	// indoors, first the server's furniture in the order of Furn (Z1CityRooms.h)
	BedHospital, Wheelchair, CabinetMetal, Chair, Cart, ShelfMetal, MedicalBox, DeskOffice, CabinetDrawer, ShelfWood,
	TableRound, CrateWood, BoxCardboard, Barrel, BedFrame, Nightstand, CabinetWood, Sofa, TableCoffee, Armchair,
	Television, Stove, TableWood, Register, CratePlastic, CrateMilitary, PlantPot,
	KitchenUnit, Fridge, Tub, Toilet, Basin, Rug, Picture, CeilingLamp, Radiator, Curtain, InnerDoor,
	// what the last people in a room left there (Z1CityLives.cpp)
	OnWall, OnFloor, ByWall,
	Count
};

struct PartInfo
{
	const char* Category;
	const char* Slot;      // SM_... name to look for under Z1/Art/<Category>/
	int32_t Variants;
	double Seen;           // metres at which it stops being drawn
	bool Shadow;
};
const PartInfo& Info(Part What);
/** our own version of a piece: faces +X, origin at the foot (or at the wall it hangs on) */
Mesh Piece(Part What, int32_t Variant, int32_t Lod);
/** what people left behind, in Z1CityStoryKit.cpp: false when What is not one of those */
bool StoryPiece(Brush& B, Part What, int32_t Variant, int32_t Lod);
/** signs of life indoors, in Z1CityLives.cpp: false when What is not one of those */
bool LifePiece(Brush& B, Part What, int32_t Variant, int32_t Lod);
/** metres of wall a sprayed message needs */
double GraffitiWidth(int32_t Variant);
/** the indoor half of Piece, in Z1CityFurniture.cpp */
Mesh Furniture(Part What, int32_t Variant, int32_t Lod);

struct Placed
{
	Part What;
	uint8_t Variant;
	double X, Y, Z;         // game metres
	double Yaw;             // Unreal degrees
	double Sx = 1, Sy = 1, Sz = 1;  // Unreal local axes: out, sideways, up
	int32_t Building = -1;
	double Pitch = 0, Roll = 0;  // Unreal degrees, for what has fallen over
};

/** one of the map's street props */
struct Prop { Part What; double X, Y, Z, Rot; };

/** the part of the map this folder dresses, in cells, Hi left out */
struct Area
{
	int32_t Lo[2] = {0, 0}, Hi[2] = {0, 0};
	bool Holds(double Cx, double Cz) const { return Cx >= Lo[0] && Cz >= Lo[1] && Cx < Hi[0] && Cz < Hi[1]; }
};
/** the block that has to look right first (buildings 4 to 7), with the streets round it */
Area FirstBlock();
Area WholeCity();

/** one of the map's abandoned cars */
struct Car { int32_t Id; double X, Y, Z, Rot; };
/** a stretch of a building's wall that is taken, in metres along that side */
struct Claim { int32_t Building, Side; double A, C; };
/** the scenes people left behind them, on walls, round cars and in the street. Call it first: Claims tells DressBuilding which walls to keep free */
void TellStories(const World& Map, const Area& Within, const uint8_t* Surface, const std::vector<Plan>& Plans, const std::vector<Car>& Cars, const std::vector<Prop>& Props, std::vector<Placed>& Out, std::vector<Claim>& Claims);

/** what hangs on and stands on one building */
void DressBuilding(const Plan& P, const std::vector<Claim>& Claims, std::vector<Placed>& Out);
/** kerbs, street furniture and litter inside Within. Plans are all the city's, for what hangs between two. Surface is one byte per ground cell, as in FZ1WorldData */
void DressStreets(const World& Map, const Area& Within, const uint8_t* Surface, const std::vector<Plan>& Plans, const std::vector<Prop>& Props, std::vector<Placed>& Out);

/** every metre of fence on the map, by whose it is */
void DressFences(const World& Map, std::vector<Placed>& Out);

/** the leaves of a building's outside doors as they stand now (Z1CityBreak.cpp) */
void DoorLeaves(const Plan& P, const World& Map, std::vector<Placed>& Out);

/** one pane, 1 m wide, the server's sill to head, facing +X; its middle is over the origin and its foot on the floor */
Mesh Pane();
/** the teeth of glass left round a broken one */
Mesh Shards(int32_t Variant);

// counted from the middle of the map, so it holds however big the map grows
constexpr int32_t CityX0 = MAP_HALF - 162, CityZ0 = MAP_HALF - 242, CityBlock = 64, CityStreet = 12, CityBlocks = 5;  // shared/worldgen.js CITY
}
