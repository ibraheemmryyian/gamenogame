// What people left behind, each a small set piece built once: a camp, a last stand, graves, spilled luggage, a hunter's
// frame, an aid point. Also blood on the ground, and the small things that float in the air. Our own work (CC0).
#include "Z1WildModels.h"
#include "Z1WildShape.h"

#include <algorithm>
#include <cmath>

namespace z1::wild
{
using namespace shape;
namespace
{
	constexpr double PI_ = 3.14159265358979323846;
	const Paint Canvas{0.175, 0.165, 0.105, 0.95}, CanvasDark{0.085, 0.085, 0.060, 0.95}, Wood{0.150, 0.098, 0.058, 0.85}, OldWood{0.170, 0.150, 0.125, 0.9}, Bark{0.070, 0.052, 0.038, 0.95},
		Ash{0.180, 0.175, 0.170, 1}, Char{0.012, 0.011, 0.010, 0.95}, Stone{0.200, 0.195, 0.185, 0.9}, Earth{0.075, 0.052, 0.034, 1}, Burlap{0.260, 0.205, 0.130, 0.95},
		Steel{0.180, 0.180, 0.180, 0.45}, Brass{0.420, 0.290, 0.085, 0.3}, Rope{0.260, 0.210, 0.130, 0.95}, Cloth{0.500, 0.480, 0.440, 0.95}, Red{0.330, 0.028, 0.022, 0.85}, Green{0.020, 0.150, 0.065, 0.85}, Bag{0.022, 0.024, 0.026, 0.5};

	double Rnd(double A, double B) { return Noise({A * 7.31 + 3.7, B * 5.17 + 9.1, A * 2.9 + B * 1.3}); }
	/** a bag or a bedroll: a flattened lump. Yaw in degrees */
	void Lump(Mesh& M, const V3& At, double Long, double Wide, double High, double Yaw, const Paint& C, double Mottle = 0.3)
	{
		Mesh Q;
		std::vector<Ring> R;
		for (int32_t I = 0; I <= 8; ++I)
		{
			const double T = I / 8.0 * 2 - 1, S = std::pow(std::max(0.0, 1 - std::pow(std::fabs(T), 3.2)), 0.5);
			R.push_back({{T * Long / 2, 0, High / 2 * (0.6 + 0.4 * S)}, std::max(0.4, High / 2 * S), std::max(0.4, Wide / 2 * S)});
		}
		Tube(Q, R, 10, Plain(C, Mottle, 0.4));
		Append(M, Q, At, Yaw);
	}
	void Rod(Mesh& M, const V3& A, const V3& B, double R0, double R1, const Paint& C, int32_t Sides = 7)
	{
		Tube(M, {{A, R0, R0}, {Mul(Add(A, B), 0.5), (R0 + R1) / 2, (R0 + R1) / 2}, {B, R1, R1}}, Sides, Plain(C, 0.3, 0.5));
	}
	/** a two-sided cloth from a function of (along, across), each 0..1 */
	void Drape(Mesh& M, int32_t N, int32_t K, const std::function<V3(double, double)>& At, const Painter& Look)
	{
		std::vector<std::vector<V3>> G;
		for (int32_t J = 0; J <= K; ++J)
		{
			std::vector<V3> Row;
			for (int32_t I = 0; I <= N; ++I) Row.push_back(At(static_cast<double>(I) / N, static_cast<double>(J) / K));
			G.push_back(Row);
		}
		Sheet(M, G, Look);
	}
	Painter Stained(const Paint& C, double Height)
	{
		return [C, Height](const V3& P, const V3&)
		{
			const double G = 0.78 + 0.4 * Noise(Mul(P, 0.045)) + 0.12 * (Noise(Mul(P, 0.5)) - 0.5);
			const Paint Out = Mix(C, Earth, 0.65 * Smooth(Height, 0, P.Z + 18 * Noise({P.X * 0.06, P.Y * 0.06, 3})));
			return Paint{Out.R * G, Out.G * G, Out.B * G, C.Rough};
		};
	}

	/** a ridge tent along x; Fallen lets the back pole go */
	void Tent(Mesh& M, const V3& At, double Yaw, const Paint& C, bool Fallen)
	{
		Mesh Q;
		const double L = 210, W = 78, H = 118;
		const auto Ridge = [&](double T) { return H * (Fallen ? 0.62 - 0.44 * Smooth(0.1, 0.9, T) : 1) - 7 * std::sin(T * PI_); };
		for (const double S : {-1.0, 1.0})
		{
			Drape(Q, 14, 9, [&](double T, double K)
			{
				const double Z = Ridge(T) * (1 - K), Sag = std::sin(K * PI_) * (7 + 5 * std::sin(T * 9 + S)) * (Fallen ? 1.8 : 1.0);
				return V3{T * L - L / 2, S * (W * K - Sag * 0.8) + (Fallen ? 14 * T * std::sin(T * 5) : 0), std::max(0.6, Z - Sag * 0.5 + 1.5 * std::sin(T * 23) * K)};
			}, Stained(C, 45));
		}
		// the back closed, the door flaps tied open
		Drape(Q, 6, 6, [&](double T, double K) { const double Y = (T * 2 - 1) * W * K; return V3{L / 2 - 2 + 5 * std::sin(K * 3), Y, std::max(0.6, Ridge(1) * (1 - K))}; }, Stained(C, 45));
		for (const double S : {-1.0, 1.0}) Drape(Q, 4, 6, [&](double T, double K) { return V3{-L / 2 + 2 - 26 * T * K, S * W * K * (1 - 0.35 * T) + 3 * std::sin(K * 9 + T * 4), std::max(0.6, Ridge(0) * (1 - K))}; }, Stained(Mix(C, CanvasDark, 0.4), 45));
		Rod(Q, {-L / 2, Fallen ? 22.0 : 0.0, 0}, {-L / 2, 0, Ridge(0) + 6}, 1.7, 1.5, Wood);
		if (Fallen) Rod(Q, {L / 2 + 20, -40, 1.6}, {L / 2 - 60, 30, 5}, 1.7, 1.5, Wood);
		else Rod(Q, {L / 2 + 2, 0, 0}, {L / 2 + 2, 0, H + 6}, 1.7, 1.5, Wood);
		for (const double S : {-1.0, 1.0})
		{
			Rod(Q, {-L / 2, 0, Ridge(0)}, {-L / 2 - 80, S * 40, 1}, 0.35, 0.35, Rope, 4);
			Rod(Q, {-L / 2 - 80, S * 40, 0}, {-L / 2 - 84, S * 42, 9}, 0.9, 0.8, Steel, 5);
		}
		Append(M, Q, At, Yaw);
	}
	void FirePit(Mesh& M, const V3& At, bool Cold)
	{
		Mesh Q;
		Tube(Q, {{{0, 0, 0.4}, 44, 44}, {{0, 0, 2.2}, 34, 34}, {{0, 0, 3.2}, 8, 8}}, 14, Plain(Cold ? Ash : Char, 0.5, 0.05));
		for (int32_t I = 0; I < 11; ++I)
		{
			const double A = I / 11.0 * 2 * PI_ + Rnd(I, 1) * 0.3, R = 47 + 5 * Rnd(I, 2), S = 11 + 8 * Rnd(I, 3);
			Lump(Q, {std::cos(A) * R, std::sin(A) * R, -1.5}, S * 1.5, S * 1.15, S, A * 57.3 + 70, Mix(Stone, Char, 0.35 * Rnd(I, 4)), 0.35);
		}
		for (int32_t I = 0; I < 5; ++I)
		{
			const double A = I / 5.0 * 2 * PI_ + 0.4;
			Rod(Q, {std::cos(A) * 36, std::sin(A) * 36, 3}, {std::cos(A + 0.5) * 5, std::sin(A + 0.5) * 5, 13 + 3 * Rnd(I, 7)}, 3.6, 2.4, Mix(Char, Bark, 0.3));
		}
		// the kettle on its stand
		for (int32_t I = 0; I < 3; ++I) { const double A = I / 3.0 * 2 * PI_; Rod(Q, {std::cos(A) * 60, std::sin(A) * 60, 0}, {std::cos(A) * 3, std::sin(A) * 3, 118}, 1.8, 1.4, Bark); }
		Rod(Q, {0, 0, 112}, {0, 0, 48}, 0.35, 0.35, Steel, 4);
		Tube(Q, {{{0, 0, 26}, 9, 9}, {{0, 0, 29}, 12.5, 12.5}, {{0, 0, 40}, 12, 12}, {{0, 0, 45}, 6, 6}, {{0, 0, 48}, 1.5, 1.5}}, 12, Plain(Mix(Steel, Char, 0.6), 0.4, 0.2));
		Rod(Q, {10, 0, 33}, {21, 0, 42}, 1.9, 1.2, Mix(Steel, Char, 0.6), 6);
		Append(M, Q, At);
	}
	void SeatLog(Mesh& M, const V3& At, double Yaw, double Long)
	{
		Mesh Q;
		Tube(Q, {{{-Long / 2, 0, 15}, 15, 16}, {{-Long / 6, 0, 15}, 16, 16}, {{Long / 6, 0, 14.5}, 15, 15}, {{Long / 2, 0, 14}, 14, 14}}, 12, [](const V3& P, const V3& N)
		{
			const Paint C = std::fabs(N.X) > 0.8 ? Paint{0.30, 0.21, 0.12, 0.9} : Bark;
			const double G = 0.65 + 0.7 * Noise({P.X * 0.06, P.Y * 0.5, P.Z * 0.5});
			return Paint{C.R * G, C.G * G, C.B * G, C.Rough};
		});
		Append(M, Q, At, Yaw);
	}
	void Suitcase(Mesh& M, const V3& At, double Yaw, const Paint& C, bool Open, bool Standing)
	{
		Mesh Q;
		if (Standing)
		{
			Box(Q, {0, 0, 26}, {64, 20, 50}, Plain(C, 0.2, 0.2), 0, 0, 0, 3);
			Rod(Q, {-9, 0, 51}, {-7, 0, 56}, 1.2, 1.2, Bag); Rod(Q, {9, 0, 51}, {7, 0, 56}, 1.2, 1.2, Bag); Rod(Q, {-8, 0, 56}, {8, 0, 56}, 1.4, 1.4, Bag);
		}
		else
		{
			Box(Q, {0, 0, 2}, {66, 46, 3}, Plain(C, 0.2, 0.2), 0, 0, 0, 0.8);
			for (const double S : {-1.0, 1.0}) { Box(Q, {0, S * 22, 9}, {66, 2.4, 15}, Plain(C, 0.2, 0.2), 0, 0, 0, 0.5); Box(Q, {S * 32, 0, 9}, {2.4, 46, 15}, Plain(C, 0.2, 0.2), 0, 0, 0, 0.5); }
			if (Open)
			{
				Box(Q, {0, 35, 24}, {66, 4, 46}, Plain(Mix(C, Cloth, 0.25), 0.2, 0.2), 0, 0, -18, 1);
				for (int32_t I = 0; I < 6; ++I) Lump(Q, {-20.0 + 20 * (I % 3), I < 3 ? -9.0 : 10.0, 4}, 25, 20, 11 + 5 * Rnd(I, 1), 30 * Rnd(I, 2), Mix(Mix(Cloth, Paint{0.10, 0.17, 0.30, 0.9}, Rnd(I, 5)), Red, 0.45 * Rnd(I, 9)), 0.3);
			}
			else Box(Q, {0, 0, 18}, {66, 46, 4}, Plain(C, 0.2, 0.2), 0, 0, 0, 1);
		}
		Append(M, Q, At, Yaw);
	}
	void Garment(Mesh& M, const V3& At, double Yaw, double Size, const Paint& C)
	{
		Mesh Q;
		Drape(Q, 10, 7, [&](double T, double K)
		{
			const double X = (T - 0.5) * Size, Y = (K - 0.5) * Size * 0.75 * (0.75 + 0.35 * std::sin(T * 5 + Yaw));
			return V3{X, Y, 1.2 + 5.5 * std::pow(Noise({X * 0.09 + Yaw, Y * 0.09, 1}), 2.0)};
		}, Plain(C, 0.25, 0.3));
		Append(M, Q, At, Yaw);
	}
	void Casings(Mesh& M, const V3& At, double Spread, int32_t Count, int32_t Salt)
	{
		for (int32_t I = 0; I < Count; ++I)
		{
			const double A = Rnd(I + Salt, 11) * 12.6, R = Spread * std::sqrt(Rnd(I + Salt, 12)), Y = Rnd(I + Salt, 13) * 12.6;
			const V3 P = Add(At, {std::cos(A) * R, std::sin(A) * R * 0.7, 0.7});
			Rod(M, Add(P, {-std::cos(Y) * 1.6, -std::sin(Y) * 1.6, 0}), Add(P, {std::cos(Y) * 1.6, std::sin(Y) * 1.6, 0}), 0.6, 0.5, Brass, 5);
		}
	}
	void Crate(Mesh& M, const V3& At, double Yaw, const V3& Size, const Paint& C)
	{
		Mesh Q;
		Box(Q, {0, 0, Size.Z / 2}, Size, Plain(C, 0.3, 0.12), 0, 0, 0, 1);
		for (const double S : {-1.0, 1.0})
		{
			Box(Q, {S * Size.X * 0.36, 0, Size.Z / 2}, {6, Size.Y + 3, Size.Z + 2}, Plain(Mix(C, Char, 0.3), 0.3, 0.12), 0, 0, 0, 0.6);
		}
		Append(M, Q, At, Yaw);
	}

	Mesh Camp()
	{
		Mesh M;
		FirePit(M, {0, 0, 0}, true);
		Tent(M, {190, 140, 0}, 205, Canvas, false);
		Tent(M, {150, -230, 0}, 128, Mix(Canvas, Paint{0.10, 0.12, 0.17, 0.95}, 0.7), true);
		SeatLog(M, {-105, 30, 0}, 78, 165);
		SeatLog(M, {-20, -118, 0}, 8, 130);
		Lump(M, {60, 88, 0}, 175, 62, 11, 20, Paint{0.055, 0.080, 0.105, 0.95});
		Lump(M, {-60, 122, 0}, 180, 60, 10, 160, Paint{0.12, 0.055, 0.045, 0.95});
		Lump(M, {-128, 118, 0}, 58, 21, 21, 100, Paint{0.095, 0.105, 0.065, 0.95});     // the third one, rolled up
		for (int32_t I = 0; I < 2; ++I) Tube(M, {{{-52.0 + 14 * I, 48.0 + 9 * I, 0.2}, 4, 4}, {{-52.0 + 14 * I, 48.0 + 9 * I, 4.5}, 7.5, 7.5}, {{-52.0 + 14 * I, 48.0 + 9 * I, 3.6}, 6.6, 6.6}, {{-52.0 + 14 * I, 48.0 + 9 * I, 1.4}, 2, 2}}, 12, Plain(Steel, 0.2));
		Crate(M, {-160, -70, 0}, 25, {70, 44, 36}, Wood);
		Lump(M, {-150, -20, 0}, 46, 34, 40, 80, Paint{0.10, 0.085, 0.05, 0.95});         // a pack
		for (int32_t I = 0; I < 9; ++I) Rod(M, {-95.0 + 9 * (I % 5), -150.0 - 7 * (I / 5), 4.0 + 6 * (I / 5)}, {-60.0 + 9 * (I % 5), -190.0 - 7 * (I / 5), 4.0 + 6 * (I / 5)}, 3.6, 3.0, Bark);
		// washing on a line
		Rod(M, {250, -60, 0}, {250, -60, 170}, 2.4, 1.8, Bark); Rod(M, {250, 60, 0}, {250, 60, 170}, 2.4, 1.8, Bark); Rod(M, {250, -60, 165}, {250, 60, 165}, 0.4, 0.4, Rope, 4);
		Drape(M, 8, 8, [](double T, double K) { return V3{250 + 5 * std::sin(T * 6) * K, -38 + 34 * T, 165 - 62 * K + 1.5 * std::sin(T * 12)}; }, Stained(Cloth, 0));
		Drape(M, 8, 8, [](double T, double K) { return V3{250 + 6 * std::sin(T * 5 + 2) * K, 8 + 40 * T, 165 - 48 * K}; }, Stained(Paint{0.09, 0.13, 0.19, 0.95}, 0));
		return M;
	}
	Mesh LastStand()
	{
		Mesh M;
		for (int32_t R = 0; R < 4; ++R)   // a curved wall of sandbags, broken through at one end
		{
			for (int32_t I = 0; I < 9; ++I)
			{
				if ((R == 3 && (I < 2 || I > 5)) || (R == 2 && I > 7) || (R > 0 && I == 8)) continue;
				const double A = (-52 + (I + (R % 2) * 0.5) * 13.2) / 57.29578, Q = 215;
				Lump(M, {std::cos(A) * Q - 60 + 4 * Rnd(I, R), std::sin(A) * Q, R * 15.5}, 53, 30, 18.5, A * 57.29578 + 90 + 8 * (Rnd(R, I) - 0.5), Mix(Burlap, Earth, 0.35 * Rnd(I + 9, R)), 0.3);
			}
		}
		for (int32_t I = 0; I < 5; ++I) Lump(M, {95.0 + 40 * Rnd(I, 5), 175.0 + 26 * I, 0}, 52, 30, 17, 180 * Rnd(I, 6), Mix(Burlap, Earth, 0.4));
		// planks nailed across, a table on its side
		Box(M, {120, -160, 45}, {8, 110, 70}, Plain(OldWood, 0.35, 0.1), -28, 12, 0, 1);
		for (const double S : {-1.0, 1.0}) Rod(M, {112, -160 + S * 44, 20}, {60, -150 + S * 44, 26}, 2.6, 2.2, OldWood);
		Crate(M, {30, -80, 0}, 12, {62, 34, 28}, Paint{0.060, 0.070, 0.045, 0.7});
		Crate(M, {26, -74, 29}, 30, {40, 22, 18}, Paint{0.060, 0.070, 0.045, 0.7});
		Casings(M, {60, 0, 0}, 85, 70, 0);
		Casings(M, {20, 120, 0}, 40, 22, 100);
		// a radio, smashed
		Box(M, {-8, 66, 9}, {34, 16, 20}, Plain(Paint{0.055, 0.062, 0.045, 0.6}, 0.3), 35, 0, -20, 1.2);
		Rod(M, {-14, 62, 18}, {-40, 50, 52}, 0.5, 0.3, Steel, 4);
		for (int32_t I = 0; I < 5; ++I) Box(M, {10.0 + 22 * Rnd(I, 21), 78.0 + 20 * Rnd(I, 22), 1.2}, {7, 5, 1}, Plain(Paint{0.055, 0.062, 0.045, 0.6}), 90 * Rnd(I, 23), 0, 0, 0.2);
		Lump(M, {-60, -30, 0}, 60, 26, 24, 40, Paint{0.055, 0.060, 0.042, 0.95});
		Garment(M, {-20, -10, 0}, 15, 70, CanvasDark);
		Rod(M, {-90, 90, 0}, {-90, 90, 150}, 2.8, 2.4, Bark);                             // a lamp post they made, with a rag on it
		Drape(M, 5, 6, [](double T, double K) { return V3{-90 + 30 * T, 90 + 4 * std::sin(T * 4), 146 - 34 * K - 6 * T}; }, Stained(Red, 0));
		return M;
	}
	Mesh Graves()
	{
		Mesh M;
		const double Long[4] = {190, 180, 170, 105};
		for (int32_t I = 0; I < 4; ++I)
		{
			const double Y = -190.0 + I * 118, L = Long[I], Yaw = 4 * (Rnd(I, 1) - 0.5) * 2;
			Mesh Q;
			Lump(Q, {0, 0, -5}, L, 66, 34, 0, Earth, 0.5);
			for (int32_t K = 0; K < 9; ++K) { const double A = K / 9.0 * 2 * PI_; Lump(Q, {std::cos(A) * L * 0.47, std::sin(A) * 34, -2}, 18 + 7 * Rnd(I, K), 15, 11, 90 * Rnd(K, I), Stone, 0.35); }
			const double H = I == 3 ? 62 : 92, Lean = 6 * (Rnd(I, 5) - 0.5) * 2;
			Mesh X;
			Box(X, {0, 0, H / 2}, {5, 9, H}, Plain(OldWood, 0.35, 0.12), 0, 0, 0, 0.9);
			Box(X, {1, 0, H * 0.72}, {4.5, H * 0.55, 8.5}, Plain(OldWood, 0.35, 0.12), 0, 0, 3, 0.9);
			Tube(X, {{{-0.5, -4.5, H * 0.72 - 4}, 1, 1}, {{4.4, 0, H * 0.72}, 1, 1}, {{-0.5, 4.5, H * 0.72 + 4}, 1, 1}}, 5, Plain(Rope));
			if (I == 0)   // the collar
				for (int32_t K = 0; K < 9; ++K) { const double A = K / 9.0 * 2 * PI_, B = (K + 1) / 9.0 * 2 * PI_; Rod(X, {4, 14 + 6 * std::cos(A), H * 0.68 + 6 * std::sin(A)}, {4, 14 + 6 * std::cos(B), H * 0.68 + 6 * std::sin(B)}, 0.9, 0.9, Red, 4); }
			for (Vert& V : X.Verts) V.Y += static_cast<float>(V.Z * Lean / 57.3);
			Append(Q, X, {-L * 0.56, 0, 0}, 0);
			if (I != 1) for (int32_t K = 0; K < 6; ++K)   // flowers
			{
				const V3 F{-L * 0.34 + 12 * Rnd(K, I + 3), 16 * (Rnd(I, K + 5) - 0.5) * 2, 26};
				Rod(Q, Add(F, {0, 0, -10}), F, 0.3, 0.3, Paint{0.05, 0.10, 0.03, 0.9}, 4);
				Tube(Q, {{F, 0.6, 0.6}, {Add(F, {0, 0, 1.6}), 2.8, 2.8}, {Add(F, {0, 0, 2.4}), 0.8, 0.8}}, 6, Plain(K % 2 ? Paint{0.60, 0.50, 0.12, 0.8} : Paint{0.55, 0.53, 0.60, 0.8}, 0.1));
			}
			Append(M, Q, {0, Y, 0}, Yaw);
		}
		// the open one: a dark hole's rim, the heap beside it and the shovel
		Drape(M, 8, 5, [](double T, double K) { return V3{(T - 0.5) * 188, 262 + (K - 0.5) * 70, 0.9}; }, Plain(Paint{0.010, 0.007, 0.005, 1}, 0.2));
		for (int32_t K = 0; K < 18; ++K) { const double T = K / 18.0 * 2 * PI_; Lump(M, {std::cos(T) * 98, 262 + std::sin(T) * 42, -3}, 34, 20, 12 + 5 * Rnd(K, 3), T * 57.3 + 90, Earth, 0.5); }
		Lump(M, {10, 350, -10}, 180, 84, 62, 5, Earth, 0.5);
		Rod(M, {60, 330, 20}, {38, 322, 140}, 1.9, 1.7, Wood);
		Box(M, {62.5, 331, 10}, {3, 21, 28}, Plain(Steel, 0.4), 0, 10, 0, 1);
		return M;
	}
	Mesh Luggage()
	{
		Mesh M;
		Suitcase(M, {0, 0, 0}, 20, Paint{0.055, 0.075, 0.110, 0.6}, true, false);
		Suitcase(M, {92, 58, 0}, 118, Paint{0.180, 0.050, 0.035, 0.55}, true, false);
		Suitcase(M, {-88, 46, 0}, -35, Paint{0.115, 0.085, 0.050, 0.65}, false, true);
		Suitcase(M, {40, -92, 0}, 75, Paint{0.030, 0.032, 0.034, 0.5}, false, false);
		const Paint Tints[] = {Cloth, {0.09, 0.14, 0.24, 0.95}, {0.24, 0.06, 0.06, 0.95}, {0.06, 0.12, 0.08, 0.95}, {0.30, 0.24, 0.10, 0.95}, {0.12, 0.11, 0.12, 0.95}};
		for (int32_t I = 0; I < 9; ++I) Garment(M, {-150 + 310 * Rnd(I, 31), -140 + 290 * Rnd(I, 32), 0}, 360 * Rnd(I, 34), 40 + 32 * Rnd(I, 33), Tints[I % 6]);
		for (int32_t I = 0; I < 4; ++I) { const V3 At{-60 + 150 * Rnd(I, 41), -60 + 170 * Rnd(I, 42), 0}; Lump(M, At, 27, 9.5, 8, 360 * Rnd(I, 43), I < 2 ? Bag : Paint{0.40, 0.38, 0.36, 0.8}); }       // shoes
		// the album, open
		for (const double S : {-1.0, 1.0}) Drape(M, 6, 3, [S](double T, double K) { return V3{-28 + (K - 0.5) * 30, -66 + S * T * 23, 1.2 + 3.2 * std::sin(T * 2.6)}; }, Plain(Paint{0.46, 0.42, 0.34, 0.9}, 0.15));
		for (int32_t I = 0; I < 10; ++I) Drape(M, 2, 2, [I](double T, double K) { return V3{-140 + 280 * Rnd(I, 51) + T * 13, -120 + 250 * Rnd(I, 52) + K * 9, 1.0 + 1.2 * T * K}; }, Plain(Paint{0.50, 0.48, 0.43, 0.8}, 0.2));
		// a child seat
		Box(M, {130, -40, 12}, {42, 40, 14}, Plain(Paint{0.09, 0.095, 0.11, 0.9}, 0.2), 150, 0, 0, 5); Box(M, {147, -50, 40}, {12, 40, 56}, Plain(Paint{0.09, 0.095, 0.11, 0.9}, 0.2), 150, 0, 0, 5);
		return M;
	}
	Mesh HunterStand()
	{
		Mesh M;
		// an A of poles with a hide stretched on it
		for (const double S : {-1.0, 1.0}) { Rod(M, {-6, S * 78, 0}, {4, S * 8, 196}, 3.6, 2.6, Bark); Rod(M, {70, S * 62, 0}, {0, S * 12, 186}, 3.0, 2.2, Bark); }
		Rod(M, {0, -74, 62}, {0, 74, 60}, 2.4, 2.2, Bark); Rod(M, {2, -30, 150}, {2, 30, 152}, 2.4, 2.2, Bark);
		Drape(M, 12, 12, [](double T, double K)
		{
			const double Side = T * 2 - 1, W = 25 + 24 * std::sin(K * 2.6) + 9 * std::fabs(std::sin(K * 9.4 + 1));
			return V3{-5 + 4 * std::sin(T * PI_), Side * W, 144 - 78 * K + 4 * std::cos(Side * 3)};
		}, [](const V3& P, const V3& N) { const Paint C = N.X < 0 ? Paint{0.33, 0.25, 0.18, 0.9} : Paint{0.150, 0.088, 0.048, 1}; const double G = 0.75 + 0.5 * Noise(Mul(P, 0.09)); return Paint{C.R * G, C.G * G, C.B * G, C.Rough}; });
		for (int32_t I = 0; I < 6; ++I) { const double S = I < 3 ? -1 : 1, Z = 74 + 32.0 * (I % 3); Rod(M, {-2, S * 38, Z}, {0, S * (70 - Z * 0.24), Z + 4}, 0.4, 0.4, Rope, 4); }
		// a chopping block, arrows in it, a bench with a skull
		Tube(M, {{{-98, -46, 0}, 23, 23}, {{-98, -46, 30}, 21, 21}, {{-98, -46, 41}, 21, 21}}, 14, [](const V3& P, const V3& N) { const Paint C = N.Z > 0.7 ? Paint{0.24, 0.17, 0.10, 0.9} : Bark; const double G = 0.7 + 0.6 * Noise({P.X * 0.3, P.Y * 0.3, P.Z * 0.05}); return Paint{C.R * G, C.G * G, C.B * G, C.Rough}; });
		for (int32_t I = 0; I < 5; ++I)
		{
			const V3 A{-106.0 + 4.5 * I, -52.0 + 3 * Rnd(I, 3), 41}, B = Add(A, {-6 + 10 * Rnd(I, 4), 8 * (Rnd(I, 5) - 0.5), 66});
			Rod(M, A, B, 0.45, 0.45, Wood, 5);
			for (int32_t K = 0; K < 3; ++K) { const double Q = K / 3.0 * 2 * PI_; Drape(M, 1, 1, [&](double T, double U) { return Add(Add(A, Mul(Sub(B, A), 0.84 + 0.13 * T)), {std::cos(Q) * 2.4 * U, std::sin(Q) * 2.4 * U, 0}); }, Plain(K ? Paint{0.35, 0.33, 0.30, 0.9} : Red, 0.1)); }
		}
		SeatLog(M, {-96, 70, 0}, 64, 120);
		const Paint Bone{0.47, 0.41, 0.31, 0.8};
		Melt(M, {{{-110, 58, 36}, {-103, 61, 36}, 7.5, 6}, {{-103, 61, 35}, {-86, 68, 31}, 5, 2.4}}, 1.1, 1.8, 3, Plain(Bone, 0.2));
		for (const double S : {-1.0, 1.0}) Tube(M, {{{-112, 58 + S * 4, 41}, 1.5, 1.5}, {{-122, 56 + S * 16, 58}, 1.2, 1.2}, {{-114, 58 + S * 23, 76}, 0.9, 0.9}, {{-104, 60 + S * 20, 88}, 0.3, 0.3}}, 6, Plain(Bone, 0.25));
		FirePit(M, {110, 120, 0}, true);
		Lump(M, {80, -120, 0}, 178, 64, 11, 60, Paint{0.10, 0.095, 0.055, 0.95});
		return M;
	}
	Mesh AidPoint()
	{
		Mesh M;
		// an awning on four poles, sagging, with a green cross
		const double Px = 175, Py = 135;
		for (const double X : {-1.0, 1.0}) for (const double Y : {-1.0, 1.0}) Rod(M, {X * Px, Y * Py, 0}, {X * Px * 0.98, Y * Py * 0.98, X > 0 ? 214.0 : 232.0}, 2.4, 2.2, Steel, 8);
		Drape(M, 20, 16, [&](double T, double K)
		{
			const double X = (T * 2 - 1) * Px, Y = (K * 2 - 1) * Py, Sag = 26 * std::sin(T * PI_) * std::sin(K * PI_);
			return V3{X, Y, 223 - 9 * (T * 2 - 1) - Sag + 2 * std::sin(T * 17) * std::sin(K * 13)};
		}, [](const V3& P, const V3&)
		{
			const bool bCross = (std::fabs(P.X) < 17 && std::fabs(P.Y) < 52) || (std::fabs(P.Y) < 17 && std::fabs(P.X) < 52);
			const Paint C = bCross ? Green : Cloth; const double G = 0.62 + 0.42 * Noise(Mul(P, 0.03));
			return Paint{C.R * G, C.G * G, C.B * G * 0.96, 0.95};
		});
		Drape(M, 14, 8, [&](double T, double K) { return V3{(T * 2 - 1) * Px, Py + 5 * std::sin(T * 11) * K, 222 - 9 * (T * 2 - 1) - 175 * K * (0.8 + 0.2 * std::sin(T * 7))}; }, Stained(Cloth, 60));
		for (int32_t I = 0; I < 3; ++I)   // cots
		{
			const double X = -110.0 + I * 105;
			for (const double S : {-1.0, 1.0}) { Rod(M, {X + S * 32, -10, 42}, {X + S * 32, 118, 42}, 1.6, 1.6, Steel); for (const double Y : {0.0, 108.0}) Rod(M, {X + S * 32, Y, 42}, {X - S * 26, Y, 0}, 1.3, 1.3, Steel, 6); }
			Drape(M, 5, 8, [&](double T, double K) { return V3{X + (T * 2 - 1) * 33, -10 + 128 * K, 42 - 6 * std::sin(T * PI_)}; }, Stained(Paint{0.095, 0.110, 0.080, 0.95}, 0));
			if (I != 1) Drape(M, 6, 8, [&](double T, double K) { return V3{X + (T * 2 - 1) * 37, 20 + 100 * K, 45 - 14 * std::pow(std::fabs(T * 2 - 1), 4.0) + 2 * std::sin(K * 11 + T * 5)}; }, Stained(I ? Cloth : Paint{0.17, 0.19, 0.22, 0.95}, 0));
		}
		for (int32_t I = 0; I < 4; ++I)   // body bags, one of them open
		{
			const V3 At{250, -120.0 + 74 * I, 0};
			if (I != 2) { Lump(M, At, 190, 58, 30, 90 - 90 + 3 * I, Bag, 0.2); Rod(M, Add(At, {-88, 0, 27}), Add(At, {88, 0, 27}), 0.6, 0.6, Steel, 4); }
			else Drape(M, 14, 8, [&](double T, double K) { const double S = K * 2 - 1; return Add(At, {(T * 2 - 1) * 94, S * 36, 1.5 + 9 * std::pow(std::fabs(S), 1.5) * (0.6 + 0.4 * std::sin(T * 13 + S))}); }, Plain(Bag, 0.3));
		}
		Crate(M, {-60, -100, 0}, 8, {78, 46, 40}, Paint{0.36, 0.36, 0.34, 0.6});
		Crate(M, {30, -108, 0}, -14, {52, 38, 30}, Paint{0.36, 0.36, 0.34, 0.6});
		Box(M, {-60, -124.5, 21}, {20, 1.2, 6}, Plain(Green), 8, 0, 0, 0.1); Box(M, {-60, -124.8, 21}, {6, 1.2, 20}, Plain(Green), 8, 0, 0, 0.1);
		Rod(M, {-160, -60, 0}, {-160, -60, 172}, 1.1, 1.0, Steel); Rod(M, {-160, -74, 172}, {-160, -46, 172}, 0.8, 0.8, Steel);
		Lump(M, {-160, -72, 146}, 12, 6, 24, 0, Paint{0.45, 0.43, 0.38, 0.25});
		for (int32_t I = 0; I < 12; ++I) Drape(M, 2, 2, [I](double T, double K) { return V3{-190 + 380 * Rnd(I, 61) + T * 20, -190 + 190 * Rnd(I, 62) + K * 15, 0.9 + 2 * T * K}; }, Plain(I % 3 ? Cloth : Mix(Cloth, Red, 0.7), 0.25));   // dressings
		for (int32_t L = 0; L < 3; ++L) Box(M, {-60.0 + 70 * L, -230, 0.5}, {4, 120, 0.8}, Plain(Paint{0.55, 0.54, 0.50, 0.8}, 0.4, 0.2), 0, 0, 0, 0.1);                                             // tape on the ground
		return M;
	}
}

Mesh SceneShape(Scene Kind)
{
	switch (Kind)
	{
	case Scene::Camp: return Camp();
	case Scene::Stand: return LastStand();
	case Scene::Graves: return Graves();
	case Scene::Roadblock: return Luggage();
	case Scene::Hunter: return HunterStand();
	default: return AidPoint();
	}
}

Mesh PrintShape(Print Kind)
{
	Mesh M;
	// one pressed shape: an oval, narrower towards the front by Point, with the dark deepest in the middle
	const auto Press = [&M](double Cx, double Cy, double Lx, double Ly, double Point, double Turn)
	{
		const int32_t First = static_cast<int32_t>(M.Verts.size()), Sides = 10;
		const auto Dot = [&](double X, double Y, double Edge)
		{
			const Paint C = Mix(Paint{0.020, 0.014, 0.009, 0.45}, Paint{0.036, 0.027, 0.018, 0.9}, Edge);
			const double Qx = Cx + X * std::cos(Turn) - Y * std::sin(Turn), Qy = Cy + X * std::sin(Turn) + Y * std::cos(Turn);
			M.Verts.push_back({static_cast<float>(Qx), static_cast<float>(Qy), 0.2f, 0.0f, 0.0f, 1.0f, static_cast<float>(Qx / 100), static_cast<float>(Qy / 100),
				static_cast<float>(C.R), static_cast<float>(C.G), static_cast<float>(C.B), static_cast<float>(C.Rough)});
		};
		Dot(0, 0, 0);
		for (int32_t I = 0; I < Sides; ++I)
		{
			const double A = I * 2 * PI_ / Sides;
			Dot(std::cos(A) * Lx, std::sin(A) * Ly * (1 - Point * std::cos(A)), 1);
		}
		for (int32_t I = 0; I < Sides; ++I) for (const int32_t T : {First, First + 1 + (I + 1) % Sides, First + 1 + I}) M.Tris.push_back(T);
	};
	const int32_t Steps = Kind == Print::Boot ? 2 : 4;
	const double Stride = Kind == Print::Boot ? 72 : 36, Wide = Kind == Print::Boot ? 10 : Kind == Print::Hoof ? 8 : 6;
	for (int32_t I = 0; I < Steps; ++I)
	{
		const double X = (I - (Steps - 1) * 0.5) * Stride + 5 * Rnd(I, 71), S = I % 2 ? -1 : 1, Y = S * Wide + 2 * Rnd(I, 72), Turn = -S * 0.10 + 0.1 * Rnd(I, 73);
		if (Kind == Print::Hoof) for (const double T : {-1.0, 1.0}) Press(X, Y + T * 1.7, 4.2, 1.5, 0.45, Turn - T * 0.12);   // two toes
		else if (Kind == Print::Paw)
		{
			Press(X - 1.5, Y, 2.0, 2.3, 0.2, Turn);
			for (int32_t K = 0; K < 4; ++K) Press(X + 2.2 + (K == 1 || K == 2 ? 1.2 : 0), Y + (K - 1.5) * 1.7, 1.2, 0.8, 0.2, Turn + (K - 1.5) * 0.12);
		}
		else { Press(X + 5, Y, 9.5, 4.6, 0.12, Turn); Press(X - 11, Y, 4.4, 3.6, 0, Turn); }                                 // sole and heel
	}
	return M;
}

Mesh BloodShape(int32_t Variant)
{
	// a pool with a ragged edge and a few drops thrown clear. Slightly domed, so the light catches it
	Mesh M;
	const auto Pool = [&M](double Cx, double Cy, double R, int32_t Sides, double Salt)
	{
		const int32_t First = static_cast<int32_t>(M.Verts.size());
		const auto Point = [&](double X, double Y, double Edge)
		{
			const double D = 0.8 + 0.5 * Noise({X * 0.12, Y * 0.12, Salt});
			const Paint C = Mix(Paint{0.060, 0.0035, 0.003, 0.22}, Paint{0.050, 0.010, 0.007, 0.75}, Edge);
			const V3 N = Unit({(X - Cx) / R * 0.12, (Y - Cy) / R * 0.12, 1});
			M.Verts.push_back({static_cast<float>(X), static_cast<float>(Y), static_cast<float>(1.6 - 0.9 * Edge), static_cast<float>(N.X), static_cast<float>(N.Y), static_cast<float>(N.Z),
				static_cast<float>(X / 100), static_cast<float>(Y / 100), static_cast<float>(C.R * D), static_cast<float>(C.G * D), static_cast<float>(C.B * D), static_cast<float>(C.Rough)});
		};
		Point(Cx, Cy, 0);
		for (int32_t K = 1; K <= 2; ++K) for (int32_t I = 0; I < Sides; ++I)
		{
			const double A = I * 2 * PI_ / Sides, Q = R * (0.58 + 0.75 * Noise({std::cos(A) * 1.9 + Salt, std::sin(A) * 1.9, Salt * 3.1})) * (K == 1 ? 0.62 : 1);
			Point(Cx + std::cos(A) * Q, Cy + std::sin(A) * Q, K - 1);
		}
		for (int32_t I = 0; I < Sides; ++I)
		{
			const int32_t J = (I + 1) % Sides, A = First + 1 + I, B = First + 1 + J, C = A + Sides, D = B + Sides;
			for (const int32_t T : {First, B, A, A, B, D, A, D, C}) M.Tris.push_back(T);
		}
	};
	Pool(0, 0, 38, 26, 1.7 + Variant * 4.3);
	for (int32_t I = 0; I < 9; ++I)
	{
		const double A = Rnd(I + Variant * 20, 1) * 14, Q = 40 + 22 * Rnd(I + Variant * 20, 2);
		Pool(std::cos(A) * Q, std::sin(A) * Q, 1.5 + 4.5 * Rnd(I + Variant * 20, 3), 7, I + 0.3);
	}
	return M;
}

Mesh MoteShape(Mote Kind)
{
	Mesh M;
	if (Kind == Mote::Firefly) { Tube(M, {{{-0.8, 0, 0}, 0.15, 0.15}, {{0, 0, 0}, 0.8, 0.8}, {{0.8, 0, 0}, 0.15, 0.15}}, 5, [](const V3&, const V3&) { return Paint{0.62, 1.0, 0.18, 9}; }); return M; }
	if (Kind == Mote::Fly) { Tube(M, {{{-0.45, 0, 0}, 0.1, 0.1}, {{0, 0, 0}, 0.28, 0.34}, {{0.45, 0, 0}, 0.1, 0.1}}, 4, Plain(Paint{0.006, 0.006, 0.008, 0.4}, 0)); return M; }
	// one wing of a butterfly, hinged on x: the caller draws it twice, mirrored
	Drape(M, 6, 5, [](double T, double K)
	{
		const double A = -0.95 + T * 2.6, R = (2.1 + 1.1 * std::fabs(std::sin(A * 1.7 + 0.6))) * K;
		return V3{std::sin(A) * R * 0.9, std::cos(A * 0.8) * R, 0};
	}, [](const V3& P, const V3&) { const double D = std::hypot(P.X, P.Y); return Mix(Paint{0.72, 0.36, 0.06, 0.8}, Paint{0.02, 0.014, 0.012, 0.8}, Smooth(2.2, 2.6, D) + 0.8 * Smooth(0.5, 0.2, D)); });
	return M;
}
}
