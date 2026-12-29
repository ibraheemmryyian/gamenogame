#include "Z1Gore.h"

#include <cmath>

namespace z1
{
namespace goredetail
{
	// 0..1, the same for the same door every time
	inline float Roll(uint32_t& State)
	{
		State = State * 1664525U + 1013904223U;
		return static_cast<float>(State >> 8) / 16777215.f;
	}
}

void WearPieces(int32_t Node, int Dir, int Stage, float CellX, float FloorY, float CellZ, std::vector<Splint>& Out)
{
	using goredetail::Roll;
	if (Stage <= 0) return;
	const bool AlongX = (Dir & 1) == 0;   // the door runs along x when it faces z
	const float Mx = CellX + (Dir == 1 ? 0.5f : Dir == 3 ? -0.5f : 0.f);
	const float Mz = CellZ + (Dir == 2 ? 0.5f : Dir == 0 ? -0.5f : 0.f);
	uint32_t State = static_cast<uint32_t>(Node) * 2654435761U + static_cast<uint32_t>(Dir);
	// a place U along the door and V out from its face
	auto At = [&](float U, float V, float Y)
	{
		Splint S;
		S.X = Mx + (AlongX ? U : V);
		S.Z = Mz + (AlongX ? V : U);
		S.Y = FloorY + Y;
		S.AlongX = AlongX;
		return S;
	};
	auto Size = [](Splint& S, float Along, float High, float Thick)
	{
		S.Sx = S.AlongX ? Along : Thick;
		S.Sz = S.AlongX ? Thick : Along;
		S.Sy = High;
	};

	if (Stage >= 3)
	{
		// what is left of it, on both sides of the sill
		for (int K = 0; K < 5; ++K)
		{
			const float Side = (K & 1) ? 1.f : -1.f, U = Roll(State) - 0.5f, V = Side * (0.2f + 0.6f * Roll(State));
			Splint S = At(U * 0.9f, V, 0.03f + 0.012f * K);
			Size(S, 0.55f + 0.45f * Roll(State), 0.04f, 0.13f);
			S.Yaw = 180.f * Roll(State);
			S.Pale = K == 4;
			Out.push_back(S);
		}
		return;
	}
	const int Cracks = Stage == 1 ? 3 : 7;
	for (int Face = -1; Face <= 1; Face += 2)
	{
		uint32_t Same = static_cast<uint32_t>(Node) * 40503U + static_cast<uint32_t>(Dir) + 7U;
		for (int K = 0; K < Cracks; ++K)
		{
			const float U = (Roll(Same) - 0.5f) * 0.62f, Y = 0.55f + Roll(Same) * 1.05f, Tilt = (Roll(Same) - 0.5f) * 110.f;
			Splint S = At(U, Face * 0.07f, Y);
			Size(S, 0.025f, 0.2f + 0.34f * Roll(Same), 0.012f);
			S.Tilt = Tilt;
			S.Pale = Stage == 2 && (K % 3) == 0;    // fresh wood showing
			if (S.Pale) Size(S, 0.07f, 0.3f, 0.014f);
			Out.push_back(S);
		}
	}
	if (Stage == 2)
	{
		for (int K = 0; K < 8; ++K)
		{
			const float Side = (K & 1) ? 1.f : -1.f;
			Splint S = At((Roll(State) - 0.5f) * 0.9f, Side * (0.12f + 0.5f * Roll(State)), 0.015f);
			Size(S, 0.05f + 0.12f * Roll(State), 0.015f, 0.025f);
			S.Yaw = 180.f * Roll(State);
			S.Pale = true;
			Out.push_back(S);
		}
	}
}

Gib NewGib(int32_t Id, float X, float FeetY, float Z, float Yaw, bool Leg, bool Right, double Now)
{
	uint32_t State = static_cast<uint32_t>(Id) * 2654435761U + (Leg ? 3U : 1U) + (Right ? 1U : 0U);
	const float Rx = -std::cos(Yaw), Rz = std::sin(Yaw), Fx = std::sin(Yaw), Fz = std::cos(Yaw);
	const float Side = Right ? 1.f : -1.f, Out = 1.2f + goredetail::Roll(State), Back = goredetail::Roll(State) - 0.7f;
	Gib G;
	G.X = X + Rx * 0.2f * Side;
	G.Z = Z + Rz * 0.2f * Side;
	G.Y = FeetY + (Leg ? 0.5f : 1.3f);
	G.Vx = Rx * Out * Side + Fx * Back;
	G.Vz = Rz * Out * Side + Fz * Back;
	G.Vy = 1.6f + goredetail::Roll(State);
	G.Floor = FeetY + 0.06f;
	G.Spin = 6.f + 8.f * goredetail::Roll(State);
	G.Born = Now;
	G.Leg = Leg;
	return G;
}

bool StepGib(Gib& Piece, float Dt, double Now)
{
	if (Now - Piece.Born > 9.0) return false;
	if (Piece.Y > Piece.Floor || Piece.Vy > 0)
	{
		Piece.Vy -= 9.8f * Dt;
		Piece.X += Piece.Vx * Dt; Piece.Y += Piece.Vy * Dt; Piece.Z += Piece.Vz * Dt;
		Piece.Turn += Piece.Spin * Dt;
		if (Piece.Y <= Piece.Floor)
		{
			Piece.Y = Piece.Floor;
			Piece.Vx = Piece.Vy = Piece.Vz = 0;
		}
	}
	return true;
}
}
