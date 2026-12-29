// What the fighting leaves behind, as plain C++: marks on a door or barricade as it gives, and pieces that
// come off the dead. Game space: metres, y up.
#pragma once

#include <cstdint>
#include <vector>

namespace z1
{
// A box to draw. Sizes are along the game axes before turning. Tilt turns it in the plane of the door it is on.
struct Splint { float X = 0, Y = 0, Z = 0, Sx = 0, Sy = 0, Sz = 0, Yaw = 0, Tilt = 0; bool AlongX = true, Pale = false; };

// Marks for edge Dir (0 -z, 1 +x, 2 +z, 3 -x) of the cell centred on CellX, CellZ with its floor at FloorY.
// Stage 1: cracks. 2: splintered, with chips underfoot. 3: broken through, planks on the floor.
void WearPieces(int32_t Node, int Dir, int Stage, float CellX, float FloorY, float CellZ, std::vector<Splint>& Out);

// An arm or a leg flying off and lying where it falls.
struct Gib { float X = 0, Y = 0, Z = 0, Vx = 0, Vy = 0, Vz = 0, Floor = 0, Turn = 0, Spin = 9; double Born = 0; bool Leg = false; };
Gib NewGib(int32_t Id, float X, float FeetY, float Z, float Yaw, bool Leg, bool Right, double Now);
bool StepGib(Gib& Piece, float Dt, double Now);   // false once it is gone
}
