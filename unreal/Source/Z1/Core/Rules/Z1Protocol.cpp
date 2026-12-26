// Mirror of shared/protocol.js. Little-endian on both ends (PC and server).
#include "Z1Protocol.h"
#include "Z1Constants.h"
#include <cstring>

namespace z1
{
namespace
{
	constexpr size_t HEADER = 12, ZREC = 12, AREC = 20, SREC = 6;
	constexpr double PROTO_TAU = 6.283185307179586;
	template <typename T> T ReadAt(const uint8_t* P) { T V; std::memcpy(&V, P, sizeof(T)); return V; }
	float DecYaw(uint8_t B) { return static_cast<float>(B / 256.0 * PROTO_TAU); }
	float Pos(const uint8_t* P) { return static_cast<float>(ReadAt<int16_t>(P) / POS_Q); }
}

bool DecodeZombies(const uint8_t* Data, size_t Len, ZombieSnapshot& Out)
{
	if (Len < HEADER || Data[0] != BIN_ZOMBIES) return false;
	const size_t Count = ReadAt<uint16_t>(Data + 2);
	if (Len < HEADER + Count * ZREC) return false;
	Out.Full = Data[1] == 1;
	Out.Time = ReadAt<double>(Data + 4);
	Out.List.resize(Count);
	for (size_t I = 0; I < Count; ++I)
	{
		const uint8_t* P = Data + HEADER + I * ZREC;
		ZombieRec& R = Out.List[I];
		R.Id = ReadAt<uint16_t>(P);
		R.X = Pos(P + 2); R.Z = Pos(P + 4); R.Y = Pos(P + 6);
		R.Yaw = DecYaw(P[8]);
		R.State = P[9] & 15; R.Type = P[9] >> 4;
		R.Speed = P[10] / 20.0f;
		R.Flags = P[11];
	}
	return true;
}

bool DecodeActors(const uint8_t* Data, size_t Len, ActorSnapshot& Out)
{
	if (Len < HEADER || Data[0] != BIN_ACTORS) return false;
	const size_t Count = ReadAt<uint16_t>(Data + 2);
	if (Len < HEADER + Count * AREC) return false;
	Out.Time = ReadAt<double>(Data + 4);
	Out.List.resize(Count);
	for (size_t I = 0; I < Count; ++I)
	{
		const uint8_t* P = Data + HEADER + I * AREC;
		ActorRec& R = Out.List[I];
		R.Id = ReadAt<uint16_t>(P);
		R.X = Pos(P + 2); R.Z = Pos(P + 4); R.Y = Pos(P + 6);
		R.Yaw = DecYaw(P[8]);
		R.Pitch = static_cast<int8_t>(P[9]) / 80.0f;
		R.Anim = P[10]; R.Flags = P[11]; R.Held = P[12]; R.Hp = P[13];
		R.Speed = ReadAt<float>(P + 16);
	}
	return true;
}

bool DecodeSwarm(const uint8_t* Data, size_t Len, SwarmFrame& Out)
{
	if (Len < HEADER || Data[0] != BIN_SWARM) return false;
	const size_t Count = ReadAt<uint16_t>(Data + 2);
	if (Len < HEADER + Count * SREC) return false;
	Out.CellSize = Data[1];
	Out.Time = ReadAt<double>(Data + 4);
	Out.Cells.resize(Count);
	for (size_t I = 0; I < Count; ++I)
	{
		const uint8_t* P = Data + HEADER + I * SREC;
		SwarmCell& C = Out.Cells[I];
		C.X = static_cast<float>((P[0] + 0.5) * Out.CellSize - MAP_HALF);
		C.Z = static_cast<float>((P[1] + 0.5) * Out.CellSize - MAP_HALF);
		C.Bodies = P[2]; C.Awake = P[3];
		C.Vx = static_cast<int8_t>(P[4]) / 16.0f;
		C.Vz = static_cast<int8_t>(P[5]) / 16.0f;
	}
	return true;
}
}
