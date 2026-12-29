// Who lived in a room, and what they left in it. Every flat has one household, and a house is all one: a family, someone
// old, a hoarder, someone who dug in and counted the days. What stands on the floor here is low or flat against a wall;
// the furniture itself is the server's (Z1CityRooms.cpp). Plain C++.
#include "Z1CityInside.h"
#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace z1::city
{
namespace
{
	constexpr double LivesPi = 3.14159265358979;
	const Rgb Sheets[] = {{0.34f, 0.33f, 0.29f}, {0.30f, 0.285f, 0.22f}, {0.33f, 0.30f, 0.27f}};
	const Rgb Crayons[] = {{0.30f, 0.03f, 0.02f}, {0.04f, 0.09f, 0.26f}, {0.05f, 0.17f, 0.04f}, {0.35f, 0.25f, 0.02f}, {0.17f, 0.04f, 0.18f}};
	const Rgb Spines[] = {{0.12f, 0.025f, 0.02f}, {0.03f, 0.055f, 0.09f}, {0.045f, 0.07f, 0.04f}, {0.16f, 0.12f, 0.06f}, {0.05f, 0.045f, 0.04f}, {0.20f, 0.185f, 0.15f}};

	void Sheet(Brush& B, double S, double Y, double W, double H, double O, Rgb Tint, double Lean = 0)
	{
		B.Use(Skin::Paint, Tint, 0.4, 0.3);
		B.Quad({S, Y, O}, {S + W, Y + Lean, O}, {S + W - Lean, Y + H + Lean, O}, {S - Lean, Y + H, O}, {0, 0, 1});
	}

	/** flat on a wall, from the floor's height up */
	void OnTheWall(Brush& B, int32_t Lod, int32_t Variant)
	{
		Dice D(4100u + static_cast<uint32_t>(Variant));
		switch (Variant)
		{
		case 0:  // a child's drawings: a house, a sun, people holding hands
			for (int32_t I = 0; I < 5; ++I)
			{
				const double S = -0.62 + I * 0.27 + D.Range(-0.03, 0.03), Y = 0.85 + D.Range(0.0, 0.4), O = 0.004 + 0.002 * (I % 3);
				Sheet(B, S, Y, 0.21, 0.29, O, Sheets[I % 3], D.Range(-0.02, 0.02));
				if (Lod > 0) continue;
				B.Use(Skin::Paint, Crayons[I % 5], 0.2, 0.2);
				B.Quad({S + 0.05, Y + 0.05, O + 0.002}, {S + 0.14, Y + 0.05, O + 0.002}, {S + 0.14, Y + 0.12, O + 0.002}, {S + 0.05, Y + 0.12, O + 0.002}, {0, 0, 1});
				B.Use(Skin::Paint, Crayons[(I + 1) % 5], 0.2, 0.2);
				B.Tri({S + 0.035, Y + 0.12, O + 0.002}, {S + 0.155, Y + 0.12, O + 0.002}, {S + 0.095, Y + 0.18, O + 0.002}, {0, 0, 1});
				B.Use(Skin::Paint, Crayons[3], 0.2, 0.2);
				for (int32_t K = 0; K < 6; ++K) { const double A = LivesPi * K / 3; B.Tri({S + 0.165, Y + 0.235, O + 0.002}, {S + 0.165 + 0.028 * std::cos(A), Y + 0.235 + 0.028 * std::sin(A), O + 0.002}, {S + 0.165 + 0.028 * std::cos(A + LivesPi / 3), Y + 0.235 + 0.028 * std::sin(A + LivesPi / 3), O + 0.002}, {0, 0, 1}); }
				B.Use(Skin::Paint, Crayons[2], 0.2, 0.2);
				B.Panel(S + 0.012, Y + 0.035, S + 0.195, Y + 0.047, O + 0.002);
			}
			break;
		case 1:  // band posters, one torn
			for (int32_t I = 0; I < 3; ++I)
			{
				static const Rgb Fields[] = {{0.018f, 0.018f, 0.022f}, {0.20f, 0.035f, 0.02f}, {0.05f, 0.09f, 0.12f}};
				const double S = -0.85 + I * 0.60, Y = 1.05 + 0.08 * (I & 1), O = 0.004;
				Sheet(B, S, Y, 0.50, I == 2 ? 0.45 : 0.72, O, Fields[I], 0.012 * (I - 1));
				if (Lod > 0) continue;
				B.Use(Skin::Paint, {0.33f, 0.31f, 0.26f}, 0.3, 0.3);
				const char* const Bands[] = {"NULL", "ASH", "9 LIVES"};
				const double Tall = std::min(0.13, 0.13 * 0.42 / Brush::TextWidth(Bands[I], 0.13));
				if (I < 2) B.Text(Bands[I], S + 0.25 - Brush::TextWidth(Bands[I], Tall) * 0.5, Y + 0.54, O + 0.003, O + 0.003, Tall, Tall * 0.2, false);
				B.Use(Skin::Paint, Fields[(I + 1) % 3], 0.3, 0.3);
				B.Quad({S + 0.08, Y + 0.12, O + 0.002}, {S + 0.42, Y + 0.10, O + 0.002}, {S + 0.36, Y + 0.40, O + 0.002}, {S + 0.13, Y + 0.42, O + 0.002}, {0, 0, 1});
			}
			break;
		case 2:  // a calendar, crossed off up to the day they stopped
			Sheet(B, -0.2, 1.62, 0.4, 0.26, 0.006, {0.09f, 0.13f, 0.11f});
			Sheet(B, -0.2, 1.22, 0.4, 0.4, 0.006, {0.33f, 0.32f, 0.28f});
			if (Lod > 0) break;
			for (int32_t I = 0; I < 35; ++I)
			{
				const double S = -0.18 + 0.052 * (I % 7), Y = 1.53 - 0.066 * (I / 7);
				B.Use(Skin::Paint, {0.13f, 0.125f, 0.115f}, 0.3, 0.3);
				B.Panel(S, Y - 0.002, S + 0.046, Y, 0.008);
				if (I > 19) continue;
				B.Use(Skin::Paint, {0.25f, 0.02f, 0.015f}, 0.3, 0.3);
				for (const double Q : {1.0, -1.0}) B.Quad({S + 0.006, Y + 0.024 - Q * 0.02, 0.009}, {S + 0.012, Y + 0.024 - Q * 0.022, 0.009}, {S + 0.042, Y + 0.024 + Q * 0.02, 0.009}, {S + 0.036, Y + 0.024 + Q * 0.022, 0.009}, {0, 0, 1});
			}
			break;
		case 3:  // days scratched into the plaster, in fives
			B.Use(Skin::Paint, {0.05f, 0.045f, 0.04f}, 0.3, 0.3);
			for (int32_t I = 0; I < (Lod == 0 ? 47 : 20); ++I)
			{
				const int32_t Five = I / 5, In = I % 5;
				const double S = -0.75 + 0.30 * (Five % 5) + 0.045 * In, Y = 1.65 - 0.30 * (Five / 5), H = 0.17 + D.Range(-0.02, 0.02), Lean = D.Range(-0.012, 0.012);
				if (In == 4) B.Quad({S - 0.21, Y + 0.03, 0.003}, {S - 0.205, Y + 0.018, 0.003}, {S - 0.005, Y + 0.135, 0.003}, {S - 0.01, Y + 0.147, 0.003}, {0, 0, 1});
				else B.Quad({S, Y, 0.003}, {S + 0.011, Y, 0.003}, {S + 0.011 + Lean, Y + H, 0.003}, {S + Lean, Y + H, 0.003}, {0, 0, 1});
			}
			break;
		case 4:  // a map of the district, pins and thread
			Sheet(B, -0.6, 1.0, 1.2, 0.85, 0.005, {0.31f, 0.29f, 0.22f});
			if (Lod > 0) break;
			for (int32_t I = 0; I < 7; ++I)  // its roads
			{
				B.Use(Skin::Paint, I % 3 ? Rgb{0.18f, 0.165f, 0.13f} : Rgb{0.23f, 0.115f, 0.05f}, 0.3, 0.3);
				const double Y = 1.06 + I * 0.115, Q = D.Range(-0.05, 0.05);
				if (I < 4) B.Quad({-0.58, Y, 0.007}, {0.58, Y + Q, 0.007}, {0.58, Y + Q + 0.012, 0.007}, {-0.58, Y + 0.012, 0.007}, {0, 0, 1});
				else { const double S = -0.4 + (I - 4) * 0.38; B.Quad({S, 1.02, 0.007}, {S + 0.012, 1.02, 0.007}, {S + 0.012 + Q, 1.83, 0.007}, {S + Q, 1.83, 0.007}, {0, 0, 1}); }
			}
			B.Use(Skin::Paint, {0.055f, 0.12f, 0.16f}, 0.3, 0.3);
			B.Quad({0.30, 1.05, 0.006}, {0.52, 1.10, 0.006}, {0.47, 1.28, 0.006}, {0.33, 1.24, 0.006}, {0, 0, 1});
			{
				const V3 Pins[] = {{-0.42, 1.18, 0.02}, {-0.10, 1.55, 0.02}, {0.22, 1.42, 0.02}, {0.45, 1.70, 0.02}, {0.05, 1.12, 0.02}};
				B.Use(Skin::Cloth, {0.27f, 0.02f, 0.015f}, 0.2);
				for (int32_t I = 0; I < 4; ++I) B.Rod(Pins[I], Pins[I + 1], 0.0022, 3);
				B.Use(Skin::Paint, {0.30f, 0.03f, 0.02f}, 0.2, 0.2, 0.6);
				for (const V3& P : Pins) B.Bevel(P.X - 0.009, P.Y - 0.009, 0.006, P.X + 0.009, P.Y + 0.009, 0.026, 0.004);
			}
			break;
		case 5:  // a family in frames, going up like the stairs
			for (int32_t I = 0; I < 6; ++I)
			{
				const double S = -0.72 + I * 0.25, Y = 1.25 + 0.17 * (I % 3) + 0.04 * (I / 3), W = I % 2 ? 0.15 : 0.20, H = I % 2 ? 0.20 : 0.15;
				if (I == 4) { B.Use(Skin::Paint, {0.30f, 0.285f, 0.24f}, 0.1, 0.1); B.Panel(S, Y, S + W, Y + H, 0.003); continue; }  // one was taken along
				B.Use(Skin::RawWood, I % 3 ? Rgb{0.055f, 0.032f, 0.018f} : Rgb{0.19f, 0.145f, 0.05f}, 0.3, 0.3, 0.3);
				B.Bevel(S, Y, 0, S + W, Y + H, 0.018, 0.006);
				Sheet(B, S + 0.018, Y + 0.018, W - 0.036, H - 0.036, 0.0195, {0.21f, 0.18f, 0.14f});
				if (Lod > 0) continue;
				B.Use(Skin::Paint, {0.06f, 0.05f, 0.045f}, 0.3, 0.3);
				for (int32_t K = 0; K < 1 + I % 3; ++K) { const double Q = S + W * 0.5 + (K - 0.5 * (I % 3)) * 0.04; B.Quad({Q - 0.018, Y + 0.02, 0.021}, {Q + 0.018, Y + 0.02, 0.021}, {Q + 0.011, Y + H * 0.58, 0.021}, {Q - 0.011, Y + H * 0.58, 0.021}, {0, 0, 1}); }
			}
			break;
		case 6:  // a big canvas nobody will buy now
			B.Use(Skin::Cloth, {0.30f, 0.285f, 0.24f}, 0.3);
			B.Bevel(-0.7, 0.95, 0, 0.7, 1.95, 0.035, 0.008);
			for (int32_t I = 0; I < (Lod == 0 ? 22 : 8); ++I)
			{
				const double S = D.Range(-0.6, 0.45), Y = D.Range(1.02, 1.75), W = D.Range(0.05, 0.4), H = D.Range(0.02, 0.17), Q = D.Range(-0.08, 0.08);
				B.Use(Skin::Paint, I % 3 == 0 ? Rgb{0.02f, 0.022f, 0.03f} : Crayons[I % 5], 0.2, 0.2);
				const double S1 = std::min(0.68, S + W), Y1 = std::min(1.93, Y + H);
				B.Quad({S, Y, 0.036 + I * 0.0003}, {S1, std::clamp(Y + Q, 0.97, 1.93), 0.036 + I * 0.0003}, {S1, std::clamp(Y1 + Q, 0.97, 1.93), 0.036 + I * 0.0003}, {S, Y1, 0.036 + I * 0.0003}, {0, 0, 1});
			}
			break;
		case 7:  // a clock that stopped
			B.Use(Skin::Paint, {0.045f, 0.04f, 0.035f}, 0.3, 0.3, 0.3);
			{
				const int32_t N = Lod == 0 ? 20 : 10;
				auto Rim = [&](double R, int32_t I, double O) { const double A = 2 * LivesPi * I / N; return V3{std::cos(A) * R, 1.92 + std::sin(A) * R, O}; };
				for (int32_t I = 0; I < N; ++I)
				{
					const V3 A = Rim(0.17, I, 0.0), C = Rim(0.17, I + 1, 0.0), E = Rim(0.165, I, 0.04), G = Rim(0.165, I + 1, 0.04);
					B.Quad(A, C, G, E, {A.X, A.Y - 1.92, 0.01});
				}
				for (int32_t I = 0; I < N; ++I) B.Tri({0, 1.92, 0.038}, Rim(0.165, I, 0.04), Rim(0.165, I + 1, 0.04), {0, 0, 1});
				B.Use(Skin::Paint, {0.36f, 0.35f, 0.31f}, 0.3, 0.3);
				for (int32_t I = 0; I < N; ++I) B.Tri({0, 1.92, 0.042}, Rim(0.148, I, 0.042), Rim(0.148, I + 1, 0.042), {0, 0, 1});
				B.Use(Skin::Paint, {0.02f, 0.02f, 0.02f}, 0.2, 0.2);
				for (int32_t I = 0; I < 12 && Lod == 0; ++I) { const double A = LivesPi * I / 6; B.Quad({std::cos(A) * 0.118 - 0.004, 1.916 + std::sin(A) * 0.118, 0.044}, {std::cos(A) * 0.118 + 0.004, 1.916 + std::sin(A) * 0.118, 0.044}, {std::cos(A) * 0.135 + 0.004, 1.924 + std::sin(A) * 0.135, 0.044}, {std::cos(A) * 0.135 - 0.004, 1.924 + std::sin(A) * 0.135, 0.044}, {0, 0, 1}); }
				B.Bar({0, 1.92, 0.046}, {-0.055, 1.965, 0.046}, 0.011, 0.003);
				B.Bar({0, 1.92, 0.048}, {0.03, 2.025, 0.048}, 0.007, 0.003);
			}
			break;
		case 8:  // written large by whoever left last
		case 9:
		case 10:
		{
			static const char* const Lines[][2] = {{"GONE TO", "AUNT ROSA"}, {"DONT", "WAKE HIM"}, {"SORRY", "ELI"}};
			B.Use(Skin::Paint, Variant == 9 ? Rgb{0.032f, 0.006f, 0.0045f} : Rgb{0.03f, 0.03f, 0.032f}, 0.3, 0.3);
			for (int32_t I = 0; I < 2; ++I) { const char* W = Lines[Variant - 8][I]; const double Tall = 0.195; B.Text(W, -Brush::TextWidth(W, Tall) * 0.5, 1.55 - I * 0.34, 0.003, 0.003, Tall, 0.03, false); }
			break;
		}
		default:  // whiteboard: the plan, half rubbed out
			B.Use(Skin::Metal, {0.17f, 0.17f, 0.165f}, 0.3, 0.3, 0.5);
			B.Bevel(-0.75, 0.95, 0, 0.75, 1.85, 0.02, 0.006);
			Sheet(B, -0.72, 0.98, 1.44, 0.84, 0.0215, {0.37f, 0.37f, 0.355f});
			if (Lod > 0) break;
			B.Use(Skin::Paint, {0.03f, 0.05f, 0.14f}, 0.2, 0.2);
			B.Text("DAY 3", -0.64, 1.64, 0.0235, 0.0235, 0.11, 0.016, false);
			B.Text("ROOF OR STAIRS", -0.64, 1.46, 0.0235, 0.0235, 0.075, 0.011, false);
			B.Use(Skin::Paint, {0.26f, 0.02f, 0.015f}, 0.2, 0.2);
			B.Text("14 LEFT", -0.64, 1.26, 0.0235, 0.0235, 0.10, 0.015, false);
			B.Text("11", -0.02, 1.26, 0.0235, 0.0235, 0.10, 0.015, false);
			for (int32_t I = 0; I < 5; ++I) B.Panel(0.2, 1.05 + I * 0.06, 0.2 + D.Range(0.15, 0.42), 1.056 + I * 0.06, 0.0235);
			break;
		}
	}

	/** low on the floor, in a patch about a metre and a half across */
	void OnTheFloor(Brush& B, int32_t Lod, int32_t Variant)
	{
		Dice D(4300u + static_cast<uint32_t>(Variant));
		const int32_t Few = Lod == 0 ? 1 : 2;
		auto Book = [&](double S, double O, double Y, double Turn, int32_t K)
		{
			const double L = 0.11, Cs = std::cos(Turn) * L, Cn = std::sin(Turn) * L;
			B.Use(Skin::Cloth, Spines[K % 6], 0.4, 0.4, 0.1);
			B.Bar({S - Cs, Y + 0.016, O - Cn}, {S + Cs, Y + 0.016, O + Cn}, 0.16, 0.03);
		};
		switch (Variant)
		{
		case 0:  // toys: a train on its ring, and bricks
			B.Use(Skin::RawWood, {0.18f, 0.12f, 0.06f}, 0.3);
			for (int32_t I = 0; I < 12; I += Few) { const double A = 2 * LivesPi * I / 12, C = 2 * LivesPi * (I + 0.92 * Few) / 12; for (const double R : {0.42, 0.49}) B.Bar({std::cos(A) * R, 0.01, std::sin(A) * R}, {std::cos(C) * R, 0.01, std::sin(C) * R}, 0.016, 0.014); }
			for (int32_t I = 0; I < 3; ++I) { const double A = 0.5 + I * 0.36, S = std::cos(A) * 0.455, O = std::sin(A) * 0.455, Ts = -std::sin(A) * 0.065, To = std::cos(A) * 0.065; B.Use(Skin::Paint, Crayons[I], 0.3, 0.3, 0.4); B.Bar({S - Ts, 0.055, O - To}, {S + Ts, 0.055, O + To}, 0.07, 0.065); if (I == 0) B.Drum(S - Ts * 0.5, O - To * 0.5, 0.085, 0.135, 0.017, 0.022, 7); }
			for (int32_t I = 0; I < 14; I += Few) { const double S = D.Range(-0.75, 0.75), O = D.Range(-0.7, 0.7); B.Use(Skin::Paint, Crayons[I % 5], 0.3, 0.3, 0.3); B.Box(S, 0, O, S + 0.05, 0.045, O + 0.05); }
			break;
		case 1:  // books in piles, and some thrown down
			for (int32_t P = 0; P < 4; ++P) { const double S = -0.6 + P * 0.38 + D.Range(-0.05, 0.05), O = D.Range(-0.25, 0.3); const int32_t N = D.Int(2, 9); for (int32_t I = 0; I < N; ++I) Book(S + D.Range(-0.02, 0.02), O + D.Range(-0.02, 0.02), 0.031 * I, 0.15 + D.Range(-0.35, 0.35), P * 3 + I); }
			for (int32_t I = 0; I < 6; I += Few) Book(D.Range(-0.8, 0.8), D.Range(-0.7, 0.7), 0.0, D.Range(0, 3), I);
			break;
		case 2:  // counted stores: tins in rows and water in cans
			for (int32_t I = 0; I < 24; I += Few) { B.Use(Skin::Paint, Spines[(I / 6) % 6], 0.4, 0.4, 0.4); B.Drum(-0.62 + 0.085 * (I % 6), -0.2 + 0.09 * (I / 6), 0, 0.11, 0.037, 0.037, Lod == 0 ? 9 : 6); }
			for (int32_t I = 0; I < 4; ++I) { B.Use(Skin::Paint, {0.055f, 0.10f, 0.15f}, 0.5, 0.4, 0.25); B.Bevel(0.08 + 0.2 * I, 0, -0.2, 0.25 + 0.2 * I, 0.28, 0.08, 0.025, All); B.Use(Skin::Paint, {0.30f, 0.30f, 0.28f}, 0.4); B.Drum(0.16 + 0.2 * I, -0.13, 0.28, 0.315, 0.02, 0.02, 7); }
			break;
		case 3:  // newspapers nobody threw out
			for (int32_t I = 0; I < 7; ++I) { const double S = -0.72 + 0.36 * (I % 4) + D.Range(-0.04, 0.04), O = -0.3 + 0.42 * (I / 4), H = D.Range(0.08, 0.32), T = D.Range(-0.12, 0.12); const float Old = static_cast<float>(D.Range(0.7, 1.0)); B.Use(Skin::Paint, {0.245f * Old, 0.225f * Old, 0.17f * Old}, 0.6, 0.35); B.Bar({S - 0.14, H * 0.5, O - 0.14 * T}, {S + 0.14, H * 0.5, O + 0.14 * T}, 0.38, H); }
			break;
		case 4:  // a painter's floor
			for (int32_t I = 0; I < 7; ++I) { const double S = D.Range(-0.7, 0.7), O = D.Range(-0.6, 0.6); B.Use(Skin::Metal, {0.15f, 0.15f, 0.145f}, 0.4, 0.4, 0.5); B.Drum(S, O, 0, 0.1, 0.045, 0.045, Lod == 0 ? 9 : 6, false); B.Use(Skin::Paint, Crayons[I % 5], 0.2, 0.2, 0.5); B.Drum(S, O, 0.02, 0.09, 0.043, 0.043, Lod == 0 ? 9 : 6); }
			for (int32_t I = 0; I < 26; I += Few * 2) { const double S = D.Range(-0.9, 0.9), O = D.Range(-0.8, 0.8), R = D.Range(0.01, 0.05); B.Use(Skin::Paint, Crayons[D.Int(0, 4)], 0.2, 0.2, 0.3); B.Quad({S - R, 0.004, O}, {S, 0.004, O - R * 0.8}, {S + R * 1.2, 0.004, O + 0.01}, {S, 0.004, O + R}, {0, 1, 0}); }
			break;
		case 5:  // bandages, bottles, a bowl gone dark
			for (int32_t I = 0; I < 9; I += Few) { const double S = D.Range(-0.6, 0.6), O = D.Range(-0.5, 0.5); B.Use(Skin::Paint, {0.24f, 0.10f, 0.015f}, 0.3, 0.3, 0.6); B.Drum(S, O, 0, 0.06, 0.02, 0.02, 7); B.Use(Skin::Paint, {0.37f, 0.37f, 0.35f}, 0.3); B.Drum(S, O, 0.06, 0.078, 0.022, 0.022, 7); }
			B.Use(Skin::Cloth, {0.33f, 0.31f, 0.27f}, 0.5);
			for (int32_t I = 0; I < 4; ++I) { double S = D.Range(-0.6, 0.3), O = D.Range(-0.5, 0.4); for (int32_t K = 0; K < 5; ++K) { const double S1 = S + D.Range(0.05, 0.12), O1 = O + D.Range(-0.07, 0.07); B.Quad({S, 0.006, O}, {S1, 0.012, O1}, {S1, 0.012, O1 + 0.055}, {S, 0.006, O + 0.055}, {0, 1, 0}); S = S1; O = O1; } }
			B.Use(Skin::Paint, {0.31f, 0.30f, 0.27f}, 0.4, 0.4, 0.4);
			B.Drum(0.25, 0.1, 0, 0.09, 0.07, 0.14, Lod == 0 ? 14 : 8, false);
			B.Use(Skin::Paint, {0.022f, 0.006f, 0.0045f}, 0.3, 0.3, 0.5);
			B.Drum(0.25, 0.1, 0.0, 0.065, 0.07, 0.12, Lod == 0 ? 14 : 8);
			break;
		default:  // candles burnt down round a game of cards
			for (int32_t I = 0; I < 9; ++I) { const double A = LivesPi * I / 4.5, S = std::cos(A) * 0.55, O = std::sin(A) * 0.5, H = D.Range(0.02, 0.10); B.Use(Skin::Paint, {0.38f, 0.35f, 0.27f}, 0.3, 0.3, 0.2); B.Drum(S, O, 0, 0.012, 0.055, 0.045, 8); B.Drum(S, O, 0.012, 0.012 + H, 0.024, 0.022, 7); }
			for (int32_t I = 0; I < 18; I += Few) { const double S = D.Range(-0.32, 0.32), O = D.Range(-0.3, 0.3), T = D.Range(0, 3.1), Cs = std::cos(T) * 0.044, Cn = std::sin(T) * 0.044; B.Use(Skin::Paint, I % 3 == 0 ? Rgb{0.17f, 0.02f, 0.02f} : Rgb{0.36f, 0.35f, 0.32f}, 0.3, 0.3); const double Y = 0.004 + 0.0012 * I, Ws = -Cn * 0.7, Wo = Cs * 0.7; B.Quad({S - Cs - Ws, Y, O - Cn - Wo}, {S + Cs - Ws, Y, O + Cn - Wo}, {S + Cs + Ws, Y, O + Cn + Wo}, {S - Cs + Ws, Y, O - Cn + Wo}, {0, 1, 0}); }
			break;
		}
	}

	/** tall, but no deeper than a hand's reach from the wall */
	void AgainstWall(Brush& B, int32_t Lod, int32_t Variant)
	{
		Dice D(4500u + static_cast<uint32_t>(Variant));
		if (Variant == 0)  // boxes and papers to the ceiling
		{
			for (int32_t C = 0; C < 3; ++C)
			{
				double Y = 0;
				for (int32_t I = 0; I < 7 && Y < 1.75; ++I)
				{
					const double S = -0.72 + C * 0.49 + D.Range(-0.02, 0.02), H = D.Range(0.16, 0.36), W = D.Range(0.40, 0.46), Dp = D.Range(0.28, 0.38);
					const float Old = static_cast<float>(D.Range(0.65, 1.0));
					if (D.Chance(0.7)) B.Use(Skin::Boards, {0.17f * Old, 0.112f * Old, 0.058f * Old}, 0.55, 0.4); else B.Use(Skin::Paint, {0.21f * Old, 0.195f * Old, 0.15f * Old}, 0.6, 0.4);
					B.Box(S, Y, 0.01, S + W, Y + H, 0.01 + Dp, NoBack);
					Y += H;
				}
			}
			B.Use(Skin::Cloth, {0.07f, 0.045f, 0.055f}, 0.6);
			if (Lod == 0) B.Lump(-0.45, 0.2, 1.6, 0.25, 0.16, 0.2, 4511u, 9);
		}
		else if (Variant == 1)  // planks and a mattress over what was the weak side
		{
			B.Use(Skin::Cloth, {0.23f, 0.215f, 0.175f}, 0.75, 0.6);
			B.Bevel(-0.62, 0.0, 0.03, 0.42, 1.9, 0.21, 0.05, All);
			B.Use(Skin::Paint, {0.12f, 0.10f, 0.075f}, 0.6);
			if (Lod == 0) for (int32_t I = 0; I < 3; ++I) B.Panel(-0.5 + I * 0.3, 0.4 + 0.37 * I, -0.3 + I * 0.3, 0.7 + 0.35 * I, 0.212);
			B.Use(Skin::RawWood, {0.18f, 0.125f, 0.075f}, 0.5);
			for (int32_t I = 0; I < 3; ++I) B.Bar({-0.8, 0.45 + 0.6 * I, 0.225}, {0.72, 0.55 + 0.52 * I, 0.225}, 0.14, 0.025);
		}
		else  // canvases turned to the wall, and a guitar
		{
			for (int32_t I = 0; I < 4; ++I)
			{
				const double W = 0.5 + 0.1 * (I % 3), H = 0.7 + 0.13 * ((I * 2) % 3), O = 0.05 + 0.05 * I;
				B.Use(Skin::Cloth, {0.29f, 0.275f, 0.23f}, 0.4);
				B.Bar({-0.45 + I * 0.05, 0.0, O + 0.14}, {-0.45 + I * 0.05, H, O}, W, 0.02);
			}
			B.Use(Skin::RawWood, {0.17f, 0.075f, 0.022f}, 0.3, 0.3, 0.6);
			const size_t N = Lod == 0 ? 14 : 8;
			auto Ring = [&](double Y, double R) { std::vector<V3> Q; for (size_t I = 0; I < N; ++I) { const double A = 2 * LivesPi * static_cast<double>(I) / static_cast<double>(N); Q.push_back({0.42 + std::cos(A) * R, Y + std::sin(A) * R * 0.85, 0.0}); } return Q; };
			for (const auto& [Y, R] : {std::pair<double, double>{0.22, 0.20}, {0.46, 0.15}})
			{
				const std::vector<V3> Q = Ring(Y, R);
				auto Tip = [](V3 P, double O) { return V3{P.X, P.Y, O + 0.17 * (1.0 - P.Y)}; };
				for (size_t I = 0; I < N; ++I)
				{
					const V3 A = Q[I], C = Q[(I + 1) % N];
					B.Tri(Tip({0.42, Y, 0}, 0.13), Tip(A, 0.13), Tip(C, 0.13), {0, 0.2, 1});
					B.Quad(Tip(A, 0.05), Tip(C, 0.05), Tip(C, 0.13), Tip(A, 0.13), {(A.X + C.X) * 0.5 - 0.42, (A.Y + C.Y) * 0.5 - Y, 0});
				}
			}
			B.Use(Skin::RawWood, {0.045f, 0.026f, 0.016f}, 0.3);
			B.Bar({0.42, 0.5, 0.215}, {0.42, 1.08, 0.115}, 0.055, 0.03);
			B.Bar({0.42, 1.08, 0.115}, {0.42, 1.22, 0.085}, 0.08, 0.022);
		}
	}

	enum class Who : uint8_t { Family, Old, Young, DugIn, Nurse, Hoarder, Left, Squatters, Painter, Bitten, Count };
}

bool LifePiece(Brush& B, Part What, int32_t Variant, int32_t Lod)
{
	switch (What)
	{
	case Part::OnWall: OnTheWall(B, Lod, Variant); return true;
	case Part::OnFloor: OnTheFloor(B, Lod, Variant); return true;
	case Part::ByWall: AgainstWall(B, Lod, Variant); return true;
	default: return false;
	}
}

void LiveIn(const World& Map, const Building& B, const Layout& L, int32_t Floor, std::vector<Placed>& Out)
{
	const double X0 = B.Cx - MAP_HALF, Z0 = B.Cz - MAP_HALF, Y0 = B.BaseY + Floor * FLOOR_H + 0.008;
	auto KindAt = [&](int32_t X, int32_t Z, int32_t Dir) { return Map.EdgeKind(Map.BNode(B, Floor, X, Z), Dir); };
	std::vector<uint8_t> Used(static_cast<size_t>(B.W) * B.D, 0);  // 1: something low is there, 2: something the server blocks
	for (const Furnishing& F : L.Furniture) if (F.F == Floor) Used[F.Z * B.W + F.X] = F.bBlocks ? 2 : 1;
	const bool bHome = B.Type == "apartment" || B.Type == "highrise" || B.Type == "house" || B.Type == "cabin";
	const bool bTall = B.Floors > 8;

	for (size_t I = 0; I < L.Rooms.size(); ++I)
	{
		const Room& R = L.Rooms[I];
		if (R.F != Floor || R.Kind == RoomKind::Stairs || R.Kind == RoomKind::Corridor) continue;
		Dice D(Hash(B.Seed, static_cast<uint32_t>(I), 4701));
		// one flat takes a quarter of its storey; a house is one home from floor to roof
		const uint32_t Flat = B.Type == "house" || B.Type == "cabin" ? 0u : 1u + static_cast<uint32_t>(Floor * 4 + (R.X * 2 + R.W > B.W ? 1 : 0) + (R.Z * 2 + R.D > B.D ? 2 : 0));
		const Who Lived = static_cast<Who>(Hash(B.Seed, Flat, 4703) % static_cast<uint32_t>(Who::Count));

		/** a patch of floor with nothing standing on it, Half metres out from its middle */
		auto Lay = [&](Part What, int32_t Variant, double Half, double Size = 1.0)
		{
			if (R.W < 2 * Half + 0.3 || R.D < 2 * Half + 0.3) return false;
			for (int32_t Try = 0; Try < 12; ++Try)
			{
				const double X = R.X + D.Range(Half + 0.15, R.W - Half - 0.15), Z = R.Z + D.Range(Half + 0.15, R.D - Half - 0.15);
				bool bFree = true;
				for (int32_t Cz = static_cast<int32_t>(Z - Half); Cz <= static_cast<int32_t>(Z + Half) && bFree; ++Cz) for (int32_t Cx = static_cast<int32_t>(X - Half); Cx <= static_cast<int32_t>(X + Half); ++Cx) bFree &= !Used[Cz * B.W + Cx] && !(Map.Flags[Map.BNode(B, Floor, Cx, Cz)] & (Nf::BLOCKED | Nf::HOLE)) && !Map.Ramp[Map.BNode(B, Floor, Cx, Cz)];
				if (!bFree) continue;
				for (int32_t Cz = static_cast<int32_t>(Z - Half); Cz <= static_cast<int32_t>(Z + Half); ++Cz) for (int32_t Cx = static_cast<int32_t>(X - Half); Cx <= static_cast<int32_t>(X + Half); ++Cx) Used[Cz * B.W + Cx] = 1;
				// some are built outwards from their back edge: turn those about their middle
				const double Rear = (What == Part::Goods ? 1.15 : What == Part::Stain && Variant == 1 ? 1.1 : What == Part::Stain ? 1.6 : 0.0) * Size, Yaw = D.Range(0, 360), Cs = std::cos(Yaw * LivesPi / 180), Cn = std::sin(Yaw * LivesPi / 180);
				Out.push_back({What, static_cast<uint8_t>(Variant % Info(What).Variants), X0 + X - Cs * Rear, Y0, Z0 + Z - Cn * Rear, Yaw, Size, Size, Size, B.Id});
				return true;
			}
			return false;
		};
		/** Cells metres of plain wall with nothing blocked in front of it; bFoot when the floor below has to be free too */
		auto Hang = [&](Part What, int32_t Variant, int32_t Cells, bool bFoot)
		{
			for (int32_t Try = 0; Try < 14; ++Try)
			{
				const int32_t Dir = D.Int(0, 3);
				const bool bAlongX = Dir == 0 || Dir == 2;
				const int32_t Long = bAlongX ? R.W : R.D;
				if (Long < Cells || (bAlongX ? R.D : R.W) < (bFoot ? 3 : 2)) continue;
				const int32_t From = D.Int(0, Long - Cells);
				bool bFree = true;
				for (int32_t K = From; K < From + Cells; ++K)
				{
					const int32_t X = bAlongX ? R.X + K : Dir == 1 ? R.X + R.W - 1 : R.X, Z = bAlongX ? (Dir == 2 ? R.Z + R.D - 1 : R.Z) : R.Z + K;
					bFree &= KindAt(X, Z, Dir) == Edge::WALL && !(Used[Z * B.W + X] & (bFoot ? 3 : 2)) && !(Map.Flags[Map.BNode(B, Floor, X, Z)] & Nf::HOLE);
				}
				if (!bFree) continue;
				const double Mid = From + Cells * 0.5, In = 0.109;
				const double X = bAlongX ? R.X + Mid : Dir == 1 ? R.X + R.W - In : R.X + In, Z = bAlongX ? (Dir == 2 ? R.Z + R.D - In : R.Z + In) : R.Z + Mid;
				// not over a door folded back or a radiator; a picture there gives way
				auto Hits = [&](const Placed& Q) { return std::hypot(Q.X - X0 - X, Q.Z - Z0 - Z) < Cells * 0.5 + 0.75; };
				if (std::any_of(Out.begin(), Out.end(), [&](const Placed& Q) { return (Q.What == Part::InnerDoor || Q.What == Part::Radiator || Q.What == Part::OnWall || Q.What == Part::ByWall || Q.What == Part::Bedding) && Hits(Q); })) continue;
				Out.erase(std::remove_if(Out.begin(), Out.end(), [&](const Placed& Q) { return Q.What == Part::Picture && Hits(Q); }), Out.end());
				for (int32_t K = From; K < From + Cells && bFoot; ++K) Used[(bAlongX ? (Dir == 2 ? R.Z + R.D - 1 : R.Z) : R.Z + K) * B.W + (bAlongX ? R.X + K : Dir == 1 ? R.X + R.W - 1 : R.X)] = 2;
				Out.push_back({What, static_cast<uint8_t>(Variant % Info(What).Variants), X0 + X, Y0, Z0 + Z, std::atan2(-static_cast<double>(DIR_Z[Dir]), -static_cast<double>(DIR_X[Dir])) * 180.0 / LivesPi, 1, 1, 1, B.Id});
				return true;
			}
			return false;
		};

		const bool bBed = R.Kind == RoomKind::Bedroom, bLiving = R.Kind == RoomKind::Living, bKitchen = R.Kind == RoomKind::Kitchen;
		if (bHome && (bBed || bLiving || bKitchen))
		{
			if (R.bBare && !D.Chance(0.3)) continue;  // cleared out, high in a tower
			switch (Lived)
			{
			case Who::Family:
				if (bBed) { Hang(Part::OnWall, 0, 2, false); Lay(Part::OnFloor, 0, 0.8); Lay(Part::Luggage, 3, 1.45, 0.85); }
				if (bLiving) { Hang(Part::OnWall, 5, 2, false); if (D.Chance(0.5)) Lay(Part::OnFloor, 0, 0.8); }
				if (bKitchen) { Hang(Part::OnWall, 0, 2, false); Hang(Part::OnWall, 2, 1, false); }
				break;
			case Who::Old:
				Hang(Part::OnWall, 7, 1, false);
				if (!bKitchen) { Hang(Part::OnWall, 5, 2, false); Hang(Part::OnWall, 5, 2, false); }
				if (bLiving) Lay(Part::OnFloor, 1, 0.9);
				break;
			case Who::Young:
				if (!bKitchen) { Hang(Part::OnWall, 1, 2, false); Hang(Part::ByWall, 2, 2, true); Lay(Part::Goods, 3, 1.4, 0.8); }
				if (bLiving) Lay(Part::OnFloor, 6, 0.7);
				break;
			case Who::DugIn:
				Hang(Part::OnWall, bBed ? 3 : 4, 2, false);
				Lay(Part::OnFloor, 2, 0.8);
				if (bLiving) { Hang(Part::ByWall, 1, 2, true); Lay(Part::Hearth, 1, 0.5); Lay(Part::Casings, 0, 0.7); }
				break;
			case Who::Nurse:
				Lay(Part::OnFloor, 5, 0.7);
				if (bBed) { Lay(Part::Covered, 2, 1.0); Lay(Part::Stain, 2, 1.0, 0.5); }
				if (bLiving) Hang(Part::OnWall, 2, 1, false);
				break;
			case Who::Hoarder:
				for (int32_t K = 0; K < 1 + R.W * R.D / 25; ++K) { Hang(Part::ByWall, 0, 2, true); Lay(Part::OnFloor, D.Chance(0.7) ? 3 : 1, 0.85); }
				break;
			case Who::Left:
				if (bBed) { Lay(Part::Luggage, D.Int(0, 1), 1.45, 0.85); Lay(Part::Goods, 3, 1.4, 0.8); }
				if (bLiving) { Hang(Part::OnWall, 8, 2, false); Lay(Part::Luggage, 2, 1.45, 0.85); }
				break;
			case Who::Squatters:
				Hang(Part::Bedding, D.Int(0, 2), 3, true);
				if (bLiving) { Hang(Part::Bedding, D.Int(0, 2), 3, true); Lay(Part::Hearth, 0, 0.75); Hang(Part::OnWall, 3, 2, false); }
				Lay(Part::Goods, 0, 1.4, 0.8);
				break;
			case Who::Painter:
				if (!bKitchen) { Hang(Part::OnWall, 6, 2, false); Lay(Part::OnFloor, 4, 0.9); Hang(Part::ByWall, 2, 2, true); }
				break;
			default:
				if (bBed) { Hang(Part::OnWall, 9, 2, false); Lay(Part::Stain, 1, 1.0, 0.45); Lay(Part::Covered, 2, 1.0); Hang(Part::ByWall, 1, 2, true); }
				if (bLiving) { Lay(Part::Stain, 1, 1.0, 0.45); Hang(Part::OnWall, 10, 2, false); }
				break;
			}
			continue;
		}
		switch (R.Kind)
		{
		case RoomKind::Office:
		case RoomKind::Meeting:
			if (bTall && !D.Chance(0.35)) break;
			if (R.Kind == RoomKind::Meeting || D.Chance(0.3)) Hang(Part::OnWall, D.Chance(0.6) ? 11 : 4, 2, false);
			if (D.Chance(0.4)) Hang(Part::OnWall, D.Chance(0.5) ? 7 : 2, 1, false);
			if (Lived == Who::Squatters || Lived == Who::DugIn) { Hang(Part::Bedding, D.Int(0, 2), 3, true); Lay(Part::OnFloor, 2, 0.8); Hang(Part::ByWall, 1, 2, true); }
			else if (Lived == Who::Bitten) { Lay(Part::Stain, 1, 1.0, 0.45); Lay(Part::Casings, 0, 0.7); }
			else if (Lived == Who::Left) Lay(Part::Goods, 2, 1.4, 0.7);
			break;
		case RoomKind::Retail:
			Lay(Part::Goods, B.Type == "hardware" ? 1 : 0, 1.75);
			Lay(Part::Goods, D.Int(2, 3), 1.6, 0.9);
			if (D.Chance(0.3)) Lay(Part::Stain, 1, 1.2, 0.6);
			break;
		case RoomKind::Ward:
		case RoomKind::Icu:
			Lay(Part::Covered, 2, 1.0);
			Lay(Part::OnFloor, 5, 0.7);
			if (D.Chance(0.6)) Lay(Part::Stain, 2, 1.0, 0.5);
			if (D.Chance(0.5)) Hang(Part::OnWall, 11, 2, false);
			break;
		case RoomKind::Pharmacy:
			Lay(Part::OnFloor, 5, 0.7);
			Lay(Part::Goods, 2, 1.4, 0.8);
			break;
		case RoomKind::Armory:
			Lay(Part::Casings, 0, 0.8);
			Hang(Part::OnWall, 4, 2, false);
			break;
		case RoomKind::Storage:
			if (Hash(B.Seed, static_cast<uint32_t>(I), 4709) % 6 == 0) { Hang(Part::Bedding, 1, 3, true); Lay(Part::Hearth, 1, 0.5); Hang(Part::OnWall, 3, 2, false); }
			break;
		case RoomKind::Lobby:
			if (D.Chance(0.5)) Lay(Part::Luggage, D.Int(0, 2), 1.45, 0.85);
			if (D.Chance(0.4)) Hang(Part::OnWall, 8, 2, false);
			break;
		default: break;
		}
	}
}
}
