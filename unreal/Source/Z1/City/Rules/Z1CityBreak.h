// Doors that swing, shake and come off their hinges, and glass that bursts and lies where it fell. The server decides
// when; this only says how it looks. Plain C++, checked by unreal/Tests/city_test.cpp.
#pragma once
#include <vector>
#include "Z1CityKit.h"

namespace z1::city
{
/** one leaf of an outside door, and what it is doing */
struct Leaf
{
	Part What = Part::DoorShop;
	uint8_t Variant = 0;
	int32_t Building = -1, Node = 0, Dir = 0;  // the edge it closes, seen from indoors
	double X = 0, Y = 0, Z = 0;                // the hinge's foot, game metres
	double Yaw = 0;                            // Unreal degrees when shut
	double Way = 1;                            // which way it turns to open inwards
	double Wide = 100;                         // degrees when open
	bool bFlat = false;                        // broken, it falls flat indoors; otherwise it hangs from one hinge

	bool bOpen = false, bBroken = false;
	double Turned = 0;                         // degrees now
	double Fallen = 0, FallSpeed = 0;          // 0 standing .. 1 down
	double Shake = 0, Beat = 0;                // after a blow
};

/** every outside door as it stands on the map now */
std::vector<Leaf> HangDoors(const World& Map, const std::vector<Plan>& Plans);
/** reads the edge again. True when the leaf has to move */
bool Notice(Leaf& L, const World& Map);
/** jumps to where it is going */
void Settle(Leaf& L);
/** one step of its movement. False once it is still */
bool Swing(Leaf& L, double Dt);
Placed Pose(const Leaf& L);

/** a bit of glass (or wood) in the air */
struct Shard
{
	V3 P{0, 0, 0}, V{0, 0, 0};   // game metres
	double Yaw = 0, Pitch = 0, Roll = 0, Spin = 0;
	double Size = 1, Floor = 0, Left = 1;
	bool bWood = false;
};
/** a pane gives: At is the middle of its foot on the wall line, (Ox, Oz) points outdoors, Away +1 when the blow came from indoors */
void Burst(std::vector<Shard>& Out, V3 At, double Ox, double Oz, double FloorIn, double FloorOut, double Away, uint32_t Seed);
/** a door gives */
void Splinter(std::vector<Shard>& Out, const Leaf& L, uint32_t Seed);
/** false once it is gone */
bool Fly(Shard& S, double Dt);
Mesh ShardMesh(bool bWood);

/** the glass that lies under a broken window: indoors, and on the ground outside */
void Spilled(const Plan& P, const World& Map, int32_t Side, int32_t Floor, int32_t S, std::vector<Placed>& Out);
}
