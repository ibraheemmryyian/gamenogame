// Mirror of shared/rng.js. Plain C++.
#pragma once
#include <cstdint>
#include <cmath>

namespace z1
{
inline uint32_t Hash32(uint32_t A, uint32_t B = 0, uint32_t C = 0)
{
	uint32_t H = (A ^ 0x9e3779b9u) * 0x85ebca6bu;
	H = (H ^ (H >> 13) ^ B) * 0xc2b2ae35u;
	H = (H ^ (H >> 16) ^ C) * 0x27d4eb2fu;
	H ^= H >> 15;
	return H;
}

class Rng
{
public:
	explicit Rng(uint32_t Seed) : S(Seed ? Seed : 1u) {}
	double Next()
	{
		S += 0x6d2b79f5u;
		uint32_t T = S;
		T = (T ^ (T >> 15)) * (T | 1u);
		T ^= T + (T ^ (T >> 7)) * (T | 61u);
		return static_cast<double>(T ^ (T >> 14)) / 4294967296.0;
	}
	double Range(double A, double B) { return A + (B - A) * Next(); }
	int32_t Int(int32_t A, int32_t B) { return A + static_cast<int32_t>(std::floor(Next() * (B - A + 1))); }
	bool Chance(double P) { return Next() < P; }
private:
	uint32_t S;
};
}
