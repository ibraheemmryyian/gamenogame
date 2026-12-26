// Mirror of shared/protocol.js: the binary snapshot frames. Plain C++.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace z1
{
constexpr uint8_t BIN_ZOMBIES = 1, BIN_ACTORS = 2, BIN_SWARM = 3;
constexpr double POS_Q = 16.0;

struct ZombieRec
{
	int32_t Id;
	float X, Y, Z;      // game metres
	float Yaw, Speed;   // radians, m/s
	uint8_t State, Type, Flags;  // Zs, Zt; flags: 1 attacking a structure, 2 burning, 4 recently hit, 8 lunge
};
struct ZombieSnapshot
{
	double Time = 0;
	bool Full = false;  // true: forget every id that is not in List. false: only near ones were updated.
	std::vector<ZombieRec> List;
};
struct ActorRec
{
	int32_t Id;
	float X, Y, Z, Yaw, Pitch, Speed;
	uint8_t Anim, Flags, Held, Hp;  // Held = 1 + index into the item order (Content/Data/shared.json), 0 = nothing
};
struct ActorSnapshot
{
	double Time = 0;
	std::vector<ActorRec> List;  // always complete, never includes yourself
};
struct SwarmCell
{
	float X, Z;           // cell centre, game metres
	uint8_t Bodies, Awake;
	float Vx, Vz;
};
struct SwarmFrame
{
	double Time = 0;
	int32_t CellSize = 8;
	std::vector<SwarmCell> Cells;  // complete: an absent cell is empty
};

/** Each returns false when the frame is too short or of another kind. */
bool DecodeZombies(const uint8_t* Data, size_t Len, ZombieSnapshot& Out);
bool DecodeActors(const uint8_t* Data, size_t Len, ActorSnapshot& Out);
bool DecodeSwarm(const uint8_t* Data, size_t Len, SwarmFrame& Out);
}
