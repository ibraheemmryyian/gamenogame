#include "Z1Scatter.h"
#include <algorithm>
#include <cmath>

namespace z1::scatter
{
namespace
{
	constexpr double TAU_ = 6.28318530717958647692;

	/** a small repeatable random stream */
	struct Dice
	{
		uint32_t State;
		explicit Dice(uint32_t Seed) : State(Seed ? Seed : 1u) {}
		double Next()
		{
			State ^= State << 13;
			State ^= State >> 17;
			State ^= State << 5;
			return (State & 0xFFFFFFu) / static_cast<double>(0x1000000);
		}
		double Range(double A, double B) { return A + (B - A) * Next(); }
	};

	uint32_t Mix(int32_t A, int32_t B, uint32_t C)
	{
		uint32_t H = static_cast<uint32_t>(A) * 0x8DA6B343u ^ static_cast<uint32_t>(B) * 0xD8163841u ^ C * 0xCB1AB31Fu;
		H ^= H >> 15;
		H *= 0x2C1B3C6Du;
		H ^= H >> 12;
		return H;
	}

	/** smooth 0..1 noise, so plants come in patches */
	double Patch(double X, double Z, double Size, uint32_t Seed)
	{
		const double Gx = X / Size, Gz = Z / Size;
		const double Fx = std::floor(Gx), Fz = std::floor(Gz);
		const int32_t I = static_cast<int32_t>(Fx), J = static_cast<int32_t>(Fz);
		double U = Gx - Fx, V = Gz - Fz;
		U = U * U * (3 - 2 * U);
		V = V * V * (3 - 2 * V);
		auto At = [Seed](int32_t A, int32_t B) { return (Mix(A, B, Seed) & 0xFFFFu) / 65535.0; };
		const double Top = At(I, J) + (At(I + 1, J) - At(I, J)) * U;
		const double Bottom = At(I, J + 1) + (At(I + 1, J + 1) - At(I, J + 1)) * U;
		return Top + (Bottom - Top) * V;
	}
}

bool Growable(const World& W, const uint8_t* Surface, double X, double Z)
{
	if (X < -MAP_HALF + 1 || X > MAP_HALF - 2 || Z < -MAP_HALF + 1 || Z > MAP_HALF - 2) return false;
	const int32_t Cell = W.GroundCell(X, Z);
	if (!W.BOf.empty() && W.BOf[Cell] >= 0) return false;
	if (Surface && Surface[Cell] != 0) return false;
	const double H = W.HeightAt(X, Z);
	if (H < WATER_Y + 0.6) return false;
	const double Rise = std::max(std::fabs(W.HeightAt(X + 1, Z) - H), std::fabs(W.HeightAt(X, Z + 1) - H));
	return Rise < 0.75;
}

std::vector<Item> Grow(const World& W, const uint8_t* Surface, int32_t TileX, int32_t TileZ, double Density)
{
	std::vector<Item> Out;
	struct Rule { Kind What; double Step, Chance, PatchSize, PatchAbove, MinScale, MaxScale; };
	// spacing, chance per spot, and the size of the patches each kind gathers in
	static const Rule Rules[] = {
		{Kind::Grass, 0.55, 0.85, 7.0, 0.28, 0.7, 1.35},
		{Kind::Fern, 1.6, 0.45, 11.0, 0.62, 0.7, 1.2},
		{Kind::Bush, 3.0, 0.35, 17.0, 0.55, 0.7, 1.4},
		{Kind::Pebble, 2.4, 0.25, 9.0, 0.45, 0.6, 1.5},
		{Kind::Deadfall, 6.0, 0.20, 23.0, 0.50, 0.8, 1.2},
	};
	const double X0 = TileX * TILE, Z0 = TileZ * TILE;
	for (const Rule& R : Rules)
	{
		const uint32_t Seed = W.Seed * 31u + static_cast<uint32_t>(R.What) * 101u;
		Dice D(Mix(TileX, TileZ, Seed));
		const int32_t N = static_cast<int32_t>(TILE / R.Step);
		const double Step = TILE / N;
		for (int32_t J = 0; J < N; ++J)
		{
			for (int32_t I = 0; I < N; ++I)
			{
				// draw every number for every spot, so thinning never moves what stays
				const double X = X0 + (I + D.Next()) * Step, Z = Z0 + (J + D.Next()) * Step;
				const double Keep = D.Next(), Yaw = D.Range(0.0, TAU_), Scale = D.Range(R.MinScale, R.MaxScale);
				const uint32_t Variant = D.State >> 4;
				if (Keep > R.Chance * Density) continue;
				const double P = Patch(X, Z, R.PatchSize, Seed);
				if (P < R.PatchAbove) continue;
				if (!Growable(W, Surface, X, Z)) continue;
				Out.push_back({R.What, X, W.HeightAt(X, Z), Z, Yaw, Scale * (0.8 + 0.4 * P), Variant});
			}
		}
	}
	return Out;
}

void Blades(const Item& Clump, Mesh& Out)
{
	Dice D(Clump.Variant | 1u);
	const int32_t Count = 6;
	for (int32_t B = 0; B < Count; ++B)
	{
		const double Around = Clump.Yaw + B * TAU_ / Count + D.Range(-0.4, 0.4);
		const double Out0 = D.Range(0.02, 0.16) * Clump.Scale;
		const double Height = D.Range(0.18, 0.42) * Clump.Scale;
		const double Width = D.Range(0.012, 0.022) * Clump.Scale;
		const double Lean = D.Range(0.05, 0.20) * Clump.Scale;
		const double Dx = std::cos(Around), Dz = std::sin(Around);
		const double Rx = Clump.X + Dx * Out0, Rz = Clump.Z + Dz * Out0, Ry = Clump.Y - 0.03;
		const float Shade = static_cast<float>(D.Range(0.55, 1.0));
		const int32_t First = Out.Vertices();
		auto Add = [&Out, Shade](double X, double Y, double Z, float U, float V)
		{
			Out.Pos.insert(Out.Pos.end(), {X, Y, Z});
			Out.UV.insert(Out.UV.end(), {U, V});
			Out.Tint.push_back(Shade);
		};
		// a bent blade: two quads' worth narrowing to a point, five corners
		Add(Rx - Dz * Width, Ry, Rz + Dx * Width, 0.0f, 0.0f);
		Add(Rx + Dz * Width, Ry, Rz - Dx * Width, 1.0f, 0.0f);
		const double Mx = Rx + Dx * Lean * 0.35, Mz = Rz + Dz * Lean * 0.35, My = Ry + Height * 0.6;
		Add(Mx - Dz * Width * 0.7, My, Mz + Dx * Width * 0.7, 0.0f, 0.6f);
		Add(Mx + Dz * Width * 0.7, My, Mz - Dx * Width * 0.7, 1.0f, 0.6f);
		Add(Rx + Dx * Lean, Ry + Height, Rz + Dz * Lean, 0.5f, 1.0f);
		for (const int32_t I : {0, 1, 2, 2, 1, 3, 2, 3, 4}) Out.Index.push_back(First + I);
	}
}
}
