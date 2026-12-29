// What a storey looks like from inside: plaster, paper and tiles on the walls, floors, ceilings, door casings, real
// stairs, and the furniture where the server has it. Looks only; the shapes that collide are the server's. Plain C++.
#pragma once
#include "Z1CityKit.h"
#include "Z1CityRooms.h"

namespace z1::city
{
/** the finishes of one storey as one mesh round the building's own min corner, BaseY at height 0 */
Mesh Inside(const World& Map, const Building& B, const Layout& L, int32_t Floor);
/** the furniture and what hangs and lies about on that storey */
void FurnishStorey(const World& Map, const Building& B, const Layout& L, int32_t Floor, std::vector<Placed>& Out);
/** what its last people left in the rooms of one storey (Z1CityLives.cpp). FurnishStorey calls it */
void LiveIn(const World& Map, const Building& B, const Layout& L, int32_t Floor, std::vector<Placed>& Out);
}
