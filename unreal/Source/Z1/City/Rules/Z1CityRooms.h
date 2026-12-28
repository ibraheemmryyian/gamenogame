// The rooms inside a building and what stands in them: shared/building.js layoutBuilding, ported draw for draw, so a
// desk is drawn exactly where the server blocks the way. Needs only the building's own data, wherever the map puts it.
// Plain C++. unreal/Tests/city_test.cpp compares it with the JavaScript.
#pragma once
#include <cstdint>
#include <vector>
#include "Z1World.h"

namespace z1::city
{
enum class RoomKind : uint8_t
{
	Corridor, Stairs, Lobby, Ward, Icu, Pharmacy, Office, Meeting, Storage, Bedroom, Living, Kitchen, Bath, Retail, Armory, Count
};
const char* RoomName(RoomKind K);

/** the server's furniture models, in the order of FurnName */
enum class Furn : uint8_t
{
	BedHospital, Wheelchair, CabinetMetal, Chair, Cart, ShelfMetal, MedicalBox, DeskOffice, CabinetDrawer, ShelfWood,
	TableRound, CrateWood, BoxCardboard, Barrel, BedFrame, Nightstand, CabinetWood, Sofa, TableCoffee, Armchair,
	Television, Stove, TableWood, Register, CratePlastic, CrateMilitary, PlantPot, Count
};
/** as in shared/building.js FURN */
const char* FurnName(Furn What);

struct Room
{
	int32_t F = 0, X = 0, Z = 0, W = 0, D = 0;  // storey, min corner in the building's own cells, size
	RoomKind Kind = RoomKind::Storage;
	bool bBare = false;                          // cleared out: high in a tower, no furniture
};

struct Furnishing
{
	Furn What;
	int32_t F, X, Z, Rot;  // Rot: the server's direction the front points
	int32_t Room;          // index in Layout::Rooms
	bool bBlocks;
};

struct Layout
{
	std::vector<Room> Rooms;
	std::vector<Furnishing> Furniture;
	int32_t W = 0, D = 0;
	std::vector<int16_t> RoomAt;  // per storey and cell, index in Rooms or -1
	int32_t At(int32_t F, int32_t X, int32_t Z) const { return X < 0 || Z < 0 || X >= W || Z >= D ? -1 : RoomAt[(F * D + Z) * W + X]; }
};

/** empty when the type is not one of the server's */
Layout LayoutRooms(const Building& B);
}
