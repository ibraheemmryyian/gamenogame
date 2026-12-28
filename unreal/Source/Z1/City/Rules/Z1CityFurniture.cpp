// What stands in the rooms. Every piece fits the metre the server blocks for it: the wall is at O 0 behind it, the
// front faces +X, and nothing reaches more than a hand's breadth into the next metre. Origin on the floor at the wall.
#include "Z1CityKit.h"
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <iterator>

namespace z1::city
{
namespace
{
	constexpr double Pi = 3.14159265358979323846;
	const Rgb Iron{0.045f, 0.045f, 0.045f}, Steel{0.20f, 0.205f, 0.205f}, Enamel{0.50f, 0.49f, 0.45f}, Black{0.012f, 0.012f, 0.013f}, Linen{0.40f, 0.385f, 0.34f};
	const Rgb Oak{0.165f, 0.095f, 0.045f}, Walnut{0.070f, 0.036f, 0.019f}, Pine{0.28f, 0.18f, 0.095f}, Mahogany{0.095f, 0.030f, 0.017f}, Board{0.235f, 0.155f, 0.085f};
	const Rgb Woods[] = {Oak, Walnut, Pine, Mahogany};
	const Rgb Fabrics[] = {{0.115f, 0.050f, 0.030f}, {0.045f, 0.075f, 0.070f}, {0.16f, 0.13f, 0.085f}, {0.060f, 0.062f, 0.072f}, {0.10f, 0.022f, 0.022f}};

	Rgb Tone(Rgb C, double By) { const float T = static_cast<float>(By); return {C.R * T, C.G * T, C.B * T}; }

	void Legs(Brush& B, double S0, double S1, double O0, double O1, double Y, double Thick)
	{
		for (const double S : {S0, S1 - Thick}) for (const double O : {O0, O1 - Thick}) B.Box(S, 0, O, S + Thick, Y, O + Thick, Front | Back | Left | Right);
	}

	/** drawers or doors on the front of a cupboard, each with a handle; one may hang open */
	void Fronts(Brush& B, double S0, double Y0, double S1, double Y1, double O, int32_t Across, int32_t Down, Rgb C, int32_t Lod, int32_t Open = -1, Skin K = Skin::RawWood, bool bKnobs = false)
	{
		if (Lod > 1) return;
		const double W = (S1 - S0) / Across, H = (Y1 - Y0) / Down;
		for (int32_t I = 0; I < Across; ++I) for (int32_t J = 0; J < Down; ++J)
		{
			const double A = S0 + I * W + 0.008, Low = Y0 + J * H + 0.008, Out = I * Down + J == Open ? 0.24 : 0.018;
			B.Use(K, C, 0.4, 0.3, K == Skin::Metal ? 0.35 : 0.1);
			B.Box(A, Low, O, A + W - 0.016, Low + H - 0.016, O + Out, NoBack);
			if (Lod > 0) continue;
			B.Use(Skin::Metal, Iron, 0.3, 0.3, 0.4);
			if (bKnobs) B.Box(A + (I & 1 ? 0.03 : W - 0.07), Low + H * 0.5 - 0.03, O + Out, A + (I & 1 ? 0.05 : W - 0.05), Low + H * 0.5 + 0.03, O + Out + 0.025, NoBack);
			else B.Box(A + W * 0.5 - 0.06, Low + H * 0.62, O + Out, A + W * 0.5 + 0.045, Low + H * 0.62 + 0.018, O + Out + 0.022, NoBack);
		}
	}

	/** a row of tins, boxes and bottles standing on a shelf */
	void Goods(Brush& B, Dice& D, double S0, double S1, double Y, double O0, double O1, int32_t Kind, double Full, int32_t Lod)
	{
		static const Rgb Labels[] = {{0.20f, 0.034f, 0.024f}, {0.25f, 0.18f, 0.050f}, {0.040f, 0.075f, 0.13f}, {0.055f, 0.105f, 0.055f}, {0.31f, 0.285f, 0.225f}, {0.11f, 0.070f, 0.050f}, {0.21f, 0.095f, 0.034f}};
		if (Lod > 0)
		{
			if (Full < 0.25) return;
			B.Use(Skin::Paint, Kind == 1 ? Board : Tone(Labels[D.Int(0, 6)], 0.7), 0.5);
			const double Tall = Kind == 1 ? 0.24 : 0.16;
			B.Box(S0 + 0.03, Y, O0 + 0.04, S0 + (S1 - S0) * std::min(0.96, Full + 0.15), Y + Tall, O1 - 0.05, Front | Top | Left | Right);
			return;
		}
		for (double S = S0 + 0.03; S < S1 - 0.08;)
		{
			const double Step = Kind == 1 ? D.Range(0.18, 0.34) : D.Range(0.085, 0.20);
			if (S + Step > S1 - 0.02) break;
			const bool bGone = !D.Chance(Full);
			const int32_t Look = D.Int(0, 6), Sort = D.Int(0, 9);
			const double Deep = D.Range(0.0, 0.10), Tall = D.Range(0.10, 0.24);
			if (!bGone)
			{
				if (Kind == 1)  // cartons and tins of paint
				{
					if (Sort < 6) { B.Use(Skin::Cloth, Tone(Board, 0.75 + Look * 0.07), 0.5); B.Box(S, Y, O0 + 0.05 + Deep, S + Step - 0.02, Y + Tall, O1 - 0.03 - Deep, NoBack); }
					else { B.Use(Skin::Paint, Labels[Look], 0.45, 0.3, 0.35); B.Drum(S + 0.085, O1 - 0.13 - Deep, Y, Y + 0.17, 0.08, 0.08, 9); }
				}
				else if (Sort < 5)  // packets
				{
					B.Use(Skin::Paint, Labels[Look], 0.4, 0.3, 0.15);
					B.Box(S, Y, O1 - 0.20 - Deep, S + Step - 0.012, Y + Tall, O1 - 0.03 - Deep, NoBack);
				}
				else if (Sort < 8)  // tins, two high now and then
				{
					B.Use(Skin::Paint, Labels[Look], 0.4, 0.3, 0.35);
					B.Drum(S + 0.045, O1 - 0.08 - Deep, Y, Y + 0.11, 0.04, 0.04, 7);
					if (Sort == 7) B.Drum(S + 0.045, O1 - 0.08 - Deep, Y + 0.112, Y + 0.222, 0.04, 0.04, 7);
				}
				else  // bottles
				{
					B.Use(Skin::Spandrel, Look & 1 ? Rgb{0.035f, 0.055f, 0.022f} : Rgb{0.075f, 0.035f, 0.012f}, 0.3, 0.3, 1.0);
					B.Drum(S + 0.045, O1 - 0.09 - Deep, Y, Y + 0.16, 0.037, 0.035, 7, false);
					B.Drum(S + 0.045, O1 - 0.09 - Deep, Y + 0.16, Y + 0.25, 0.035, 0.013, 7);
				}
			}
			S += Step;
		}
	}

	// ------------------------------------------------------------------------------------------------ shops and stores

	/** 0 and 1 food, 2 and 3 tools and tins, 4 cartons, 5 stripped bare */
	void Rack(Brush& B, int32_t Lod, int32_t V)
	{
		Dice D(2000u + static_cast<uint32_t>(V));
		const double Tall = 1.86, W = 0.5, O0 = 0.05, O1 = 0.52;
		B.Use(Skin::Metal, V < 2 ? Rgb{0.33f, 0.32f, 0.28f} : Rgb{0.085f, 0.105f, 0.115f}, 0.55, 0.4, 0.2);
		for (const double S : {-W, W - 0.035}) for (const double O : {O0, O1 - 0.035}) B.Box(S, 0, O, S + 0.035, Tall, O + 0.035, Front | Back | Left | Right);
		if (V < 2) { B.Use(Skin::Paint, {0.27f, 0.255f, 0.22f}, 0.5); B.Box(-W + 0.03, 0.1, O0, W - 0.03, Tall - 0.05, O0 + 0.012, Front | Back); }
		const double Full = V == 5 ? 0.06 : V == 1 ? 0.35 : V == 3 ? 0.5 : 0.72;
		for (int32_t I = 0; I < 5; ++I)
		{
			const double Y = 0.12 + I * 0.42;
			// one shelf has dropped at one end
			const double Fall = V == 1 && I == 2 && Lod == 0 ? 0.17 : 0.0;
			B.Use(Skin::Metal, V < 2 ? Rgb{0.33f, 0.32f, 0.28f} : Rgb{0.085f, 0.105f, 0.115f}, 0.55, 0.4, 0.2);
			if (Fall > 0.0) { B.Bar({-W + 0.02, Y, (O0 + O1) * 0.5}, {W - 0.02, Y - Fall, (O0 + O1) * 0.5}, O1 - O0, 0.025); continue; }
			B.Box(-W, Y - 0.03, O0, W, Y, O1, Front | Top | Bottom);
			if (I < 4) Goods(B, D, -W + 0.03, W - 0.03, Y, O0, O1, V == 0 || V == 1 || V == 5 ? 0 : 1, Full, Lod);
		}
	}

	void Counter(Brush& B, int32_t Lod, int32_t V)
	{
		// the shop's till on its stand
		const Rgb C = V ? Rgb{0.050f, 0.075f, 0.070f} : Oak;
		B.Use(Skin::RawWood, C, 0.55, 0.35);
		B.Box(-0.56, 0.08, 0.14, 0.56, 0.9, 0.76, All & ~Bottom);
		B.Use(Skin::Paint, Black, 0.6);
		B.Box(-0.53, 0, 0.18, 0.53, 0.08, 0.72, Front | Back | Left | Right);
		B.Use(Skin::Paint, {0.27f, 0.25f, 0.21f}, 0.4, 0.4, 0.4);
		if (Lod == 0) B.Bevel(-0.6, 0.9, 0.1, 0.6, 0.94, 0.8, 0.01, All); else B.Box(-0.6, 0.9, 0.1, 0.6, 0.94, 0.8);
		if (Lod < 2 && !V) Fronts(B, -0.52, 0.12, 0.52, 0.86, 0.76, 3, 1, Tone(C, 1.15), 1);
		B.Use(Skin::Paint, {0.20f, 0.19f, 0.165f}, 0.45, 0.4, 0.25);
		B.Box(-0.24, 0.94, 0.2, 0.2, 1.06, 0.62, All & ~Bottom);
		if (Lod > 0) return;
		B.Box(-0.21, 0.95, 0.62, 0.17, 1.04, 0.80, NoBack);  // the drawer, pulled out and empty
		B.Use(Skin::Paint, Black, 0.5);
		B.Quad({-0.19, 1.043, 0.63}, {0.15, 1.043, 0.63}, {0.15, 1.043, 0.78}, {-0.19, 1.043, 0.78}, {0, 1, 0});
		for (int32_t I = 0; I < 12; ++I) B.Box(-0.2 + (I % 4) * 0.055, 1.06, 0.36 + (I / 4) * 0.07, -0.16 + (I % 4) * 0.055, 1.075, 0.41 + (I / 4) * 0.07, NoBack);
		B.Use(Skin::Paint, {0.20f, 0.19f, 0.165f}, 0.45, 0.4, 0.25);
		B.Box(-0.02, 1.06, 0.2, 0.18, 1.3, 0.28);
		B.Use(Skin::Spandrel, {0.012f, 0.022f, 0.016f}, 0.4, 0.4, 1.0);
		B.Panel(0.0, 1.18, 0.16, 1.27, 0.283);
		B.Use(Skin::Cloth, Linen, 0.4);
		B.Quad({0.28, 0.945, 0.35}, {0.5, 0.945, 0.3}, {0.54, 0.95, 0.58}, {0.32, 0.945, 0.62}, {0, 1, 0});
	}

	void Crate(Brush& B, double S, double O, double Y, double W, double Dp, double H, double Turn, Rgb C, int32_t Lod, bool bLid)
	{
		const Frame Was = B.F;
		const double Cs = std::cos(Turn), Sn = std::sin(Turn);
		const V3 At = Was.At(S, Y, O);
		B.F = Frame{At.X, At.Y, At.Z, Was.Sx * Cs + Was.Ox * Sn, Was.Sz * Cs + Was.Oz * Sn, Was.Ox * Cs - Was.Sx * Sn, Was.Oz * Cs - Was.Sz * Sn};
		B.Use(Skin::RawWood, C, 0.5, 0.35);
		if (Lod > 0) { B.Box(-W, 0, -Dp, W, H, Dp, All & ~Bottom); B.F = Was; return; }
		B.Use(Skin::RawWood, Tone(C, 0.6), 0.6);
		B.Box(-W + 0.02, 0.01, -Dp + 0.02, W - 0.02, H - (bLid ? 0.02 : 0.1), Dp - 0.02, All & ~Bottom);
		B.Use(Skin::RawWood, C, 0.5, 0.35);
		const int32_t N = 4;
		for (int32_t I = 0; I < N; ++I)
		{
			const double Y0 = H * I / N + 0.008, Y1 = H * (I + 1) / N - 0.008;
			B.Box(-W, Y0, Dp - 0.02, W, Y1, Dp, All & ~Back);
			B.Box(-W, Y0, -Dp, W, Y1, -Dp + 0.02, All & ~Front);
			B.Box(-W, Y0, -Dp + 0.02, -W + 0.02, Y1, Dp - 0.02, Left | Top | Bottom);
			B.Box(W - 0.02, Y0, -Dp + 0.02, W, Y1, Dp - 0.02, Right | Top | Bottom);
		}
		for (const double Q : {-W + 0.05, W - 0.05}) for (const double Z : {-Dp - 0.012, Dp}) B.Box(Q - 0.035, 0, Z, Q + 0.035, H, Z + 0.012, Front | Back | Left | Right);
		if (bLid) for (int32_t I = 0; I < 4; ++I) B.Box(-W, H, -Dp + 2 * Dp * I / 4 + 0.006, W, H + 0.018, -Dp + 2 * Dp * (I + 1) / 4 - 0.006, All & ~Bottom);
		B.F = Was;
	}

	void Carton(Brush& B, double S, double O, double Y, double W, double Dp, double H, double Turn, int32_t Lod, bool bOpen, double Shade)
	{
		const Frame Was = B.F;
		const double Cs = std::cos(Turn), Sn = std::sin(Turn);
		const V3 At = Was.At(S, Y, O);
		B.F = Frame{At.X, At.Y, At.Z, Was.Sx * Cs + Was.Ox * Sn, Was.Sz * Cs + Was.Oz * Sn, Was.Ox * Cs - Was.Sx * Sn, Was.Oz * Cs - Was.Sz * Sn};
		B.Use(Skin::Cloth, Tone(Board, Shade), 0.45, 0.25);
		B.Box(-W, 0, -Dp, W, H, Dp, bOpen ? Front | Back | Left | Right : All & ~Bottom);
		if (Lod == 0 && bOpen)
		{
			B.Use(Skin::Paint, Black, 0.6);
			B.Quad({-W, H - 0.12, -Dp}, {W, H - 0.12, -Dp}, {W, H - 0.12, Dp}, {-W, H - 0.12, Dp}, {0, 1, 0});
			B.Use(Skin::Cloth, Tone(Board, Shade * 1.1), 0.4);
			for (const double Q : {1.0, -1.0})
			{
				B.Quad({-W, H, Q * Dp}, {W, H, Q * Dp}, {W, H - 0.05, Q * (Dp + 0.13)}, {-W, H - 0.05, Q * (Dp + 0.13)}, {0, 1, 0});
				B.Quad({Q * W, H, -Dp}, {Q * W, H, Dp}, {Q * (W + 0.1), H + 0.06, Dp}, {Q * (W + 0.1), H + 0.06, -Dp}, {0, 1, 0});
			}
		}
		else if (Lod == 0)
		{
			B.Use(Skin::Paint, {0.30f, 0.23f, 0.12f}, 0.4, 0.4, 0.4);  // tape
			B.Quad({-W, H + 0.002, -0.025}, {W, H + 0.002, -0.025}, {W, H + 0.002, 0.025}, {-W, H + 0.002, 0.025}, {0, 1, 0});
			B.Panel(-0.025, H - 0.09, 0.025, H, Dp + 0.002);
		}
		B.F = Was;
	}

	void CrateWood(Brush& B, int32_t Lod, int32_t V)
	{
		Crate(B, 0, 0.42, 0, 0.42, 0.33, 0.52, V * 0.07, {0.20f, 0.135f, 0.075f}, Lod, V != 1);
		if (V == 0) Crate(B, 0.05, 0.42, 0.54, 0.33, 0.27, 0.42, -0.13, {0.17f, 0.115f, 0.065f}, Lod, true);
		if (V == 2) Carton(B, -0.1, 0.4, 0.54, 0.24, 0.19, 0.26, 0.3, Lod, true, 0.95);
	}
	void BoxCardboard(Brush& B, int32_t Lod, int32_t V)
	{
		// not solid to the server, so low enough to push through
		if (V < 2) Carton(B, 0.05, 0.32, 0, 0.23, 0.18, 0.28, 0.22 - V * 0.5, Lod, V == 0, 0.9);
		else { Carton(B, -0.12, 0.3, 0, 0.2, 0.17, 0.2, 0.1, Lod, false, 1.0); Carton(B, 0.24, 0.42, 0, 0.15, 0.12, 0.15, 0.7, Lod, true, 0.8); }
	}
	void Barrel(Brush& B, int32_t Lod, int32_t V)
	{
		static const Rgb Paints[] = {{0.030f, 0.075f, 0.12f}, {0.19f, 0.040f, 0.020f}, {0.14f, 0.13f, 0.10f}};
		const int32_t N = Lod > 0 ? 9 : 18;
		B.Use(Skin::Metal, Paints[V % 3], 0.75, 0.5, 0.2);
		B.Drum(0, 0.4, 0, 0.88, 0.29, 0.29, N, false);
		if (Lod == 0) for (const double Y : {0.0, 0.29, 0.58, 0.85}) B.Drum(0, 0.4, Y, Y + 0.03, 0.303, 0.303, N, false);
		B.Drum(0, 0.4, 0.85, 0.86, 0.29, 0.28, N);
		if (Lod == 0) { B.Use(Skin::Metal, Iron, 0.5); B.Drum(0.14, 0.45, 0.86, 0.885, 0.035, 0.035, 7); }
	}
	void CratePlastic(Brush& B, int32_t Lod, int32_t V)
	{
		static const Rgb Paints[] = {{0.18f, 0.025f, 0.018f}, {0.020f, 0.060f, 0.16f}, {0.030f, 0.10f, 0.045f}};
		B.Use(Skin::Paint, Paints[V % 3], 0.5, 0.35, 0.2);
		const double W = 0.24, Dp = 0.17, O = 0.3, H = 0.27;
		if (Lod > 0) { B.Box(-W, 0, O - Dp, W, H, O + Dp, All & ~Bottom); return; }
		for (int32_t I = 0; I < 3; ++I)
		{
			const double Y0 = I * 0.1, Y1 = Y0 + 0.07;
			B.Box(-W, Y0, O + Dp - 0.015, W, Y1, O + Dp);
			B.Box(-W, Y0, O - Dp, W, Y1, O - Dp + 0.015);
			B.Box(-W, Y0, O - Dp, -W + 0.015, Y1, O + Dp);
			B.Box(W - 0.015, Y0, O - Dp, W, Y1, O + Dp);
		}
		for (const double S : {-W, W - 0.03}) for (const double Q : {O - Dp, O + Dp - 0.03}) B.Box(S, 0, Q, S + 0.03, H, Q + 0.03);
		B.Box(-W, 0.0, O - Dp, W, 0.012, O + Dp, Top | Bottom);
	}
	void CrateMilitary(Brush& B, int32_t Lod, int32_t V)
	{
		const Rgb Drab{0.062f, 0.072f, 0.036f};
		for (int32_t I = 0; I <= V; ++I)
		{
			const double Y = I * 0.37, S = I * 0.04;
			B.Use(Skin::RawWood, Tone(Drab, 1.0 + I * 0.15), 0.5, 0.35);
			B.Box(S - 0.5, Y, 0.16, S + 0.5, Y + 0.3, 0.66, All & ~Bottom);
			B.Box(S - 0.52, Y + 0.3, 0.14, S + 0.52, Y + 0.355, 0.68);
			if (Lod > 0) continue;
			for (const double Q : {-0.34, 0.28}) B.Box(S + Q, Y, 0.66, S + Q + 0.06, Y + 0.3, 0.68, NoBack);
			B.Use(Skin::Metal, Iron, 0.4);
			for (const double Q : {-0.18, 0.12}) B.Box(S + Q, Y + 0.24, 0.66, S + Q + 0.05, Y + 0.34, 0.695, NoBack);
			B.Use(Skin::Paint, {0.27f, 0.25f, 0.16f}, 0.4);
			B.Text("LOT 27", S - 0.13, Y + 0.09, 0.664, 0.664, 0.075, 0.013, false);
		}
	}

	// ------------------------------------------------------------------------------------------------ offices

	void Desk(Brush& B, int32_t Lod, int32_t V)
	{
		// 0 office, 1 with its screen thrown over, 2 a reception desk, 3 an army table with a radio
		const Rgb Top1 = V == 3 ? Rgb{0.070f, 0.080f, 0.045f} : V == 1 ? Walnut : Oak;
		if (V == 2)
		{
			B.Use(Skin::RawWood, Mahogany, 0.45, 0.3, 0.2);
			B.Box(-0.6, 0, 0.64, 0.6, 1.06, 0.76, All & ~Bottom);
			B.Box(-0.6, 0, 0.12, -0.5, 1.06, 0.64, Left | Right | Back | Top);
			B.Use(Skin::Stone, {0.27f, 0.26f, 0.235f}, 0.35, 0.35, 0.5);
			B.Box(-0.66, 1.06, 0.58, 0.66, 1.1, 0.84);
			B.Use(Skin::RawWood, Mahogany, 0.45);
			B.Box(-0.5, 0.7, 0.14, 0.6, 0.74, 0.64);
			if (Lod == 0) { B.Use(Skin::Metal, {0.21f, 0.15f, 0.06f}, 0.3, 0.3, 0.7); B.Drum(0.3, 0.7, 1.1, 1.13, 0.05, 0.04, 9); B.Drum(0.3, 0.7, 1.13, 1.16, 0.04, 0.005, 9); }
			return;
		}
		B.Use(Skin::RawWood, Top1, 0.45, 0.35, 0.12);
		if (Lod == 0) B.Bevel(-0.62, 0.71, 0.08, 0.62, 0.75, 0.74, 0.008, All); else B.Box(-0.62, 0.71, 0.08, 0.62, 0.75, 0.74);
		if (V == 3) { B.Use(Skin::Metal, Iron, 0.4); Legs(B, -0.58, 0.58, 0.12, 0.70, 0.71, 0.035); }
		else
		{
			B.Box(-0.6, 0, 0.12, -0.56, 0.71, 0.70, Left | Right | Front | Back);
			B.Box(0.2, 0.05, 0.12, 0.6, 0.71, 0.68, All & ~static_cast<uint32_t>(Top));
			B.Box(-0.56, 0.25, 0.14, 0.2, 0.71, 0.16, Front | Back);
			Fronts(B, 0.21, 0.07, 0.59, 0.70, 0.68, 1, 3, Tone(Top1, 1.2), Lod, V == 1 ? 1 : -1);
		}
		if (Lod > 1) return;
		if (V == 3)
		{
			B.Use(Skin::Metal, {0.055f, 0.065f, 0.040f}, 0.4, 0.3, 0.2);
			B.Box(-0.35, 0.75, 0.2, 0.15, 1.02, 0.5);
			if (Lod > 0) return;
			B.Use(Skin::Metal, Steel, 0.3, 0.3, 0.4);
			for (int32_t I = 0; I < 4; ++I) B.Rod({-0.28 + I * 0.1, 0.83, 0.5}, {-0.28 + I * 0.1, 0.83, 0.52}, 0.025, 7, true);
			B.Rod({0.1, 1.02, 0.25}, {0.16, 1.75, 0.22}, 0.006, 4);
			B.Use(Skin::Cloth, {0.28f, 0.26f, 0.19f}, 0.4);
			B.Quad({0.2, 0.756, 0.2}, {0.56, 0.756, 0.24}, {0.52, 0.756, 0.62}, {0.16, 0.756, 0.58}, {0, 1, 0});
			return;
		}
		// a screen, keyboard and paper
		B.Use(Skin::Paint, {0.050f, 0.050f, 0.052f}, 0.4, 0.3, 0.3);
		if (V == 0)
		{
			B.Box(-0.30, 0.86, 0.24, 0.20, 1.17, 0.27);
			B.Box(-0.08, 0.75, 0.22, -0.02, 0.9, 0.25);
			B.Box(-0.17, 0.75, 0.16, 0.07, 0.765, 0.34);
			B.Use(Skin::Spandrel, {0.010f, 0.012f, 0.014f}, 0.5, 0.5, 1.0);
			B.Panel(-0.285, 0.875, 0.185, 1.155, 0.272);
		}
		else B.Bar({-0.35, 0.775, 0.34}, {0.12, 0.80, 0.42}, 0.31, 0.03);
		if (Lod > 0) return;
		B.Use(Skin::Paint, {0.060f, 0.060f, 0.062f}, 0.4);
		B.Box(-0.29, 0.75, 0.46, 0.14, 0.772, 0.60, NoBack);
		B.Use(Skin::Cloth, Linen, 0.35);
		for (int32_t I = 0; I < 4; ++I)
		{
			const double S = 0.36 + (I & 1) * 0.06, O = 0.22 + I * 0.1, Y = 0.754 + I * 0.002;
			B.Quad({S - 0.1, Y, O - 0.08}, {S + 0.11, Y, O - 0.06}, {S + 0.09, Y, O + 0.09}, {S - 0.12, Y, O + 0.07}, {0, 1, 0});
		}
		B.Use(Skin::Paint, {0.23f, 0.21f, 0.17f}, 0.4, 0.3, 0.4);
		B.Drum(-0.48, 0.5, 0.75, 0.84, 0.035, 0.04, 9, false);
	}

	void Chair(Brush& B, int32_t Lod, int32_t V)
	{
		// not solid to the server. 0 kitchen chair, 1 office chair, 2 knocked over
		const double O = 0.36;
		if (V == 1)
		{
			B.Use(Skin::Metal, Iron, 0.4);
			B.Rod({0, 0.08, O}, {0, 0.44, O}, 0.03, Lod > 0 ? 5 : 8);
			for (int32_t I = 0; I < 5 && Lod < 2; ++I) { const double T = 2 * Pi * I / 5; B.Bar({0, 0.1, O}, {std::cos(T) * 0.26, 0.05, O + std::sin(T) * 0.26}, 0.035, 0.03); }
			B.Use(Skin::Cloth, {0.040f, 0.045f, 0.055f}, 0.45);
			if (Lod == 0) { B.Bevel(-0.23, 0.44, O - 0.22, 0.23, 0.52, O + 0.23, 0.025, All); B.Bar({0, 0.66, O - 0.22}, {0, 1.02, O - 0.28}, 0.07, 0.42); }
			else { B.Box(-0.23, 0.44, O - 0.22, 0.23, 0.52, O + 0.23); B.Box(-0.21, 0.64, O - 0.27, 0.21, 1.02, O - 0.21); }
			return;
		}
		const Frame Was = B.F;
		if (V == 2)  // on its back: turned a quarter about S
		{
			B.Use(Skin::RawWood, Pine, 0.45, 0.35);
			B.Box(-0.2, 0.0, 0.1, -0.165, 0.035, 0.96); B.Box(0.165, 0.0, 0.1, 0.2, 0.035, 0.96);
			for (const double S : {-0.2, 0.165}) B.Box(S, 0.38, 0.52, S + 0.035, 0.415, 0.96);
			B.Box(-0.21, 0.0, 0.50, 0.21, 0.43, 0.53);
			if (Lod == 0) for (const double Q : {0.14, 0.28}) B.Box(-0.165, 0.005, Q, 0.165, 0.025, Q + 0.07);
			return;
		}
		B.Use(Skin::RawWood, Pine, 0.45, 0.35);
		Legs(B, -0.2, 0.2, O - 0.2, O + 0.2, 0.43, 0.035);
		B.Box(-0.21, 0.43, O - 0.21, 0.21, 0.46, O + 0.21);
		for (const double S : {-0.2, 0.165}) B.Box(S, 0.46, O - 0.2, S + 0.035, 0.92, O - 0.17);
		B.Box(-0.165, 0.80, O - 0.195, 0.165, 0.90, O - 0.175);
		if (Lod == 0) { B.Box(-0.165, 0.62, O - 0.195, 0.165, 0.68, O - 0.175); for (const double Q : {-0.19, 0.17}) B.Box(-0.17, 0.2, O + Q, 0.17, 0.225, O + Q + 0.02); }
		B.F = Was;
	}

	void Drawers(Brush& B, int32_t Lod, int32_t V)
	{
		// filing cabinets
		static const Rgb Paints[] = {{0.12f, 0.135f, 0.12f}, {0.20f, 0.185f, 0.145f}, {0.075f, 0.080f, 0.085f}};
		const int32_t N = V == 1 ? 2 : 1;
		for (int32_t I = 0; I < N; ++I)
		{
			const double S0 = N == 2 ? -0.48 + I * 0.49 : -0.24, Tall = I ? 1.02 : 1.32;
			B.Use(Skin::Metal, Paints[(V + I) % 3], 0.5, 0.35, 0.25);
			B.Box(S0, 0, 0.05, S0 + 0.46, Tall, 0.64, All & ~Bottom);
			Fronts(B, S0 + 0.01, 0.05, S0 + 0.45, Tall - 0.01, 0.64, 1, I ? 3 : 4, Tone(Paints[(V + I) % 3], 1.15), Lod, V == 2 ? 2 : -1, Skin::Metal);
		}
		if (V == 2 && Lod == 0) { B.Use(Skin::Cloth, Linen, 0.4); for (int32_t I = 0; I < 6; ++I) B.Box(-0.2, 0.75, 0.66 + I * 0.035, 0.19, 0.94, 0.672 + I * 0.035); }
	}

	void Bookcase(Brush& B, int32_t Lod, int32_t V)
	{
		static const Rgb Spines[] = {{0.13f, 0.022f, 0.018f}, {0.025f, 0.050f, 0.10f}, {0.030f, 0.075f, 0.040f}, {0.21f, 0.17f, 0.10f}, {0.060f, 0.040f, 0.028f}, {0.30f, 0.27f, 0.21f}};
		Dice D(2300u + static_cast<uint32_t>(V));
		const Rgb C = Woods[(V + 1) % 4];
		const double Tall = V == 2 ? 1.25 : 1.95;
		B.Use(Skin::RawWood, C, 0.45, 0.3);
		B.Box(-0.48, 0, 0.03, -0.45, Tall, 0.36, All & ~Bottom);
		B.Box(0.45, 0, 0.03, 0.48, Tall, 0.36, All & ~Bottom);
		B.Box(-0.45, 0.04, 0.03, 0.45, Tall, 0.045, Front | Back);
		const int32_t Shelves = V == 2 ? 3 : 5;
		for (int32_t I = 0; I <= Shelves; ++I)
		{
			const double Y = 0.07 + (Tall - 0.09) * I / Shelves;
			B.Use(Skin::RawWood, C, 0.45, 0.3);
			B.Box(-0.45, Y - 0.02, 0.045, 0.45, Y, 0.35, Front | Top | Bottom);
			if (I == Shelves) continue;
			const double Room = (Tall - 0.09) / Shelves - 0.05;
			if (Lod > 0)
			{
				if ((I + V) % 3 == 2) continue;
				B.Use(Skin::Cloth, Spines[(I + V) % 6], 0.5);
				B.Box(-0.43, Y, 0.06, 0.2, Y + Room * 0.75, 0.24, Front | Top | Right);
				continue;
			}
			for (double S = -0.43; S < 0.42;)
			{
				const double W = D.Range(0.022, 0.055), H = Room * D.Range(0.62, 0.95);
				if (D.Chance(0.2)) { S += D.Range(0.05, 0.3); continue; }
				if (S + W > 0.44) break;
				B.Use(Skin::Cloth, Spines[D.Int(0, 5)], 0.45, 0.35, 0.1);
				if (D.Chance(0.12)) { B.Bar({S + 0.02, Y, 0.16}, {S + 0.1, Y + H * 0.96, 0.16}, W, 0.2); S += 0.13; }  // leaning
				else B.Box(S, Y, 0.07, S + W, Y + H, D.Range(0.22, 0.27), Front | Top | Left | Right);
				S += W + 0.003;
			}
		}
	}

	void RoundTable(Brush& B, int32_t Lod, int32_t V)
	{
		const int32_t N = Lod > 0 ? 10 : 24;
		B.Use(Skin::RawWood, V ? Walnut : Oak, 0.4, 0.35, 0.25);
		B.Drum(0, 0.42, 0.715, 0.75, 0.56, 0.57, N);
		B.Rod({0, 0.72, 0.42}, {0, 0.71, 0.42}, 0.56, N, true, 0.56);
		B.Use(Skin::Metal, Iron, 0.4);
		B.Drum(0, 0.42, 0.03, 0.72, 0.05, 0.05, Lod > 0 ? 5 : 10, false);
		B.Drum(0, 0.42, 0.0, 0.035, 0.31, 0.27, N);
		if (Lod > 0) return;
		B.Use(Skin::Cloth, Linen, 0.35);
		for (int32_t I = 0; I < 5; ++I)
		{
			const double T = I * 1.3, S = std::cos(T) * 0.3, O = 0.42 + std::sin(T) * 0.3;
			B.Quad({S - 0.1, 0.754, O - 0.07}, {S + 0.1, 0.754, O - 0.08}, {S + 0.11, 0.754, O + 0.07}, {S - 0.09, 0.754, O + 0.08}, {0, 1, 0});
		}
	}

	// ------------------------------------------------------------------------------------------------ homes

	void Lie(Brush& B, double S0, double S1, double O0, double O1, double Y, double Tall, Rgb C, int32_t Lod)
	{
		B.Use(Skin::Cloth, C, 0.5, 0.4);
		if (Lod == 0) B.Bevel(S0, Y, O0, S1, Y + Tall, O1, 0.03, All); else B.Box(S0, Y, O0, S1, Y + Tall, O1, All & ~Bottom);
	}
	void Bed(Brush& B, int32_t Lod, int32_t V)
	{
		// along the wall, head to the left
		const double S0 = -0.74, S1 = 0.74, O0 = 0.03, O1 = 0.84;
		const Rgb C = Woods[V % 4];
		if (V == 1)
		{
			B.Use(Skin::Metal, Iron, 0.5);
			for (const double S : {S0, S1})
			{
				const double Tall = S < 0 ? 0.98 : 0.72;
				for (const double O : {O0 + 0.02, O1 - 0.02}) B.Rod({S, 0, O}, {S, Tall, O}, 0.02, Lod > 0 ? 4 : 7);
				B.Rod({S, Tall, O0}, {S, Tall, O1}, 0.02, Lod > 0 ? 4 : 7);
				if (Lod == 0) for (int32_t I = 1; I < 6; ++I) B.Rod({S, 0.3, O0 + (O1 - O0) * I / 6}, {S, Tall, O0 + (O1 - O0) * I / 6}, 0.008, 4);
			}
			B.Box(S0, 0.26, O0, S1, 0.31, O1);
		}
		else
		{
			B.Use(Skin::RawWood, C, 0.45, 0.35);
			B.Box(S0 - 0.04, 0, O0, S0, 0.95, O1);
			B.Box(S1, 0, O0, S1 + 0.04, 0.5, O1);
			B.Box(S0, 0.18, O0, S1, 0.33, O1);
		}
		Lie(B, S0 + 0.01, S1 - 0.01, O0 + 0.01, O1 - 0.01, 0.32, 0.17, {0.33f, 0.31f, 0.26f}, Lod);
		if (V == 2) return;  // stripped
		Lie(B, S0 + 0.05, S0 + 0.36, O0 + 0.12, O1 - 0.12, 0.48, 0.1, Linen, Lod);
		B.Use(Skin::Cloth, Fabrics[(V * 2 + 1) % 5], 0.5, 0.4);
		const double A = -0.22, O2 = O1 + 0.015;
		// the blanket hangs over the edge
		B.Quad({A, 0.505, O0}, {S1 - 0.02, 0.505, O0}, {S1 - 0.02, 0.505, O2}, {A - 0.12, 0.515, O2}, {0, 1, 0});
		B.Quad({A - 0.12, 0.515, O2}, {S1 - 0.02, 0.505, O2}, {S1 - 0.05, 0.2, O2 + 0.02}, {A - 0.05, 0.27, O2 + 0.02}, {0, 0, 1});
		if (Lod == 0) { B.Lump(-0.1, 0.4, 0.5, 0.2, 0.28, 0.11, 2400u + static_cast<uint32_t>(V), 9); B.Lump(0.35, 0.6, 0.5, 0.26, 0.16, 0.07, 2410u, 8); }
	}
	void HospitalBed(Brush& B, int32_t Lod, int32_t V)
	{
		const double S0 = -0.78, S1 = 0.78, O0 = 0.05, O1 = 0.82;
		B.Use(Skin::Metal, {0.36f, 0.36f, 0.34f}, 0.4, 0.3, 0.4);
		for (const double S : {S0 + 0.12, S1 - 0.12}) for (const double O : {O0 + 0.06, O1 - 0.06})
		{
			B.Rod({S, 0.1, O}, {S, 0.5, O}, 0.018, Lod > 0 ? 4 : 6);
			if (Lod == 0) { B.Use(Skin::Rubber, Black, 0.4); B.Rod({S, 0.05, O - 0.015}, {S, 0.05, O + 0.015}, 0.05, 9, true); B.Use(Skin::Metal, {0.36f, 0.36f, 0.34f}, 0.4, 0.3, 0.4); }
		}
		B.Box(S0, 0.48, O0, S1, 0.55, O1);
		B.Use(Skin::Paint, {0.29f, 0.27f, 0.21f}, 0.4, 0.3, 0.25);
		B.Box(S0 - 0.03, 0.4, O0 + 0.04, S0, 1.02, O1 - 0.04);
		B.Box(S1, 0.4, O0 + 0.04, S1 + 0.03, 0.88, O1 - 0.04);
		// the back is raised on one of them
		const Rgb Sheet = V == 1 ? Rgb{0.15f, 0.20f, 0.18f} : Linen;
		if (V == 1)
		{
			Lie(B, -0.28, S1 - 0.01, O0 + 0.01, O1 - 0.01, 0.55, 0.13, Sheet, Lod);
			B.Use(Skin::Cloth, Sheet, 0.45);
			B.Bar({-0.28, 0.62, (O0 + O1) * 0.5}, {S0 + 0.08, 0.93, (O0 + O1) * 0.5}, O1 - O0 - 0.03, 0.12);
		}
		else
		{
			Lie(B, S0 + 0.01, S1 - 0.01, O0 + 0.01, O1 - 0.01, 0.55, 0.13, Sheet, Lod);
			Lie(B, S0 + 0.06, S0 + 0.36, O0 + 0.14, O1 - 0.14, 0.68, 0.09, {0.44f, 0.43f, 0.39f}, Lod);
		}
		if (V == 2 && Lod < 2) { B.Use(Skin::Cloth, {0.16f, 0.018f, 0.014f}, 0.6); B.Quad({-0.3, 0.684, 0.25}, {0.15, 0.684, 0.2}, {0.2, 0.684, 0.6}, {-0.22, 0.684, 0.66}, {0, 1, 0}); }
		if (Lod > 0) return;
		B.Use(Skin::Metal, {0.36f, 0.36f, 0.34f}, 0.4, 0.3, 0.5);
		for (const double Y : {0.78, 0.92}) B.Rod({-0.35, Y, O1 + 0.01}, {0.35, Y, O1 + 0.01}, 0.011, 5);
		for (const double S : {-0.35, 0.0, 0.35}) B.Rod({S, 0.55, O1 + 0.01}, {S, 0.92, O1 + 0.01}, 0.011, 5);
		B.Rod({S0 + 0.02, 0.5, O0 + 0.02}, {S0 + 0.02, 1.95, O0 + 0.02}, 0.011, 5);  // drip stand
		B.Rod({S0 - 0.08, 1.95, O0 + 0.02}, {S0 + 0.12, 1.95, O0 + 0.02}, 0.009, 4);
		B.Use(Skin::Spandrel, {0.17f, 0.18f, 0.16f}, 0.3, 0.3, 1.0);
		B.Box(S0 + 0.06, 1.68, O0, S0 + 0.16, 1.9, O0 + 0.03);
	}
	void Nightstand(Brush& B, int32_t Lod, int32_t V)
	{
		B.Use(Skin::RawWood, Woods[V], 0.45, 0.3);
		B.Box(-0.25, 0.08, 0.03, 0.25, 0.56, 0.44, All & ~Bottom);
		Legs(B, -0.24, 0.24, 0.04, 0.43, 0.08, 0.04);
		Fronts(B, -0.24, 0.1, 0.24, 0.54, 0.44, 1, 2, Tone(Woods[V], 1.2), Lod, V == 1 ? 1 : -1, Skin::RawWood, false);
		if (Lod > 0) return;
		B.Use(Skin::Paint, {0.21f, 0.17f, 0.09f}, 0.4, 0.3, 0.3);
		B.Drum(0.08, 0.22, 0.56, 0.59, 0.07, 0.06, 10); B.Drum(0.08, 0.22, 0.59, 0.76, 0.02, 0.025, 7, false);
		B.Use(Skin::Cloth, {0.36f, 0.30f, 0.20f}, 0.4);
		B.Drum(0.08, 0.22, 0.74, 0.94, 0.14, 0.09, 12, false);
	}
	void Wardrobe(Brush& B, int32_t Lod, int32_t V)
	{
		const Rgb C = Woods[(V + 1) % 4];
		B.Use(Skin::RawWood, C, 0.45, 0.3);
		B.Box(-0.52, 0.08, 0.03, 0.52, 1.95, 0.58, All & ~Bottom);
		B.Box(-0.5, 0, 0.06, 0.5, 0.08, 0.55, Front | Back | Left | Right);
		if (Lod < 2) B.Moulding(-0.56, 0.56, {{0.58, 1.93}, {0.62, 1.96}, {0.62, 2.0}, {0.02, 2.0}});
		Fronts(B, -0.5, 0.42, 0.5, 1.92, 0.58, 2, 1, Tone(C, 1.2), Lod, -1, Skin::RawWood, true);
		Fronts(B, -0.5, 0.1, 0.5, 0.4, 0.58, 1, 1, Tone(C, 1.2), Lod, V == 1 ? 0 : -1);
		if (V == 1 && Lod == 0) { B.Use(Skin::Cloth, Fabrics[1], 0.5); B.Lump(-0.1, 0.74, 0.34, 0.25, 0.1, 0.1, 2501u, 8); }
	}
	void Sofa(Brush& B, int32_t Lod, int32_t V, bool bSingle)
	{
		const double W = bSingle ? 0.47 : 0.76;
		const Rgb C = Fabrics[(V + (bSingle ? 2 : 0)) % 5];
		auto Pad = [&](double S0, double Y0, double O0, double S1, double Y1, double O1, double Shade)
		{
			B.Use(Skin::Cloth, Tone(C, Shade), 0.5, 0.35);
			if (Lod == 0) B.Bevel(S0, Y0, O0, S1, Y1, O1, 0.035, All); else B.Box(S0, Y0, O0, S1, Y1, O1, All & ~Bottom);
		};
		Pad(-W, 0.08, 0.03, W, 0.32, 0.82, 0.85);
		Pad(-W, 0.3, 0.03, W, 0.84, 0.25, 0.9);
		Pad(-W, 0.3, 0.05, -W + 0.15, 0.61, 0.84, 1.0);
		Pad(W - 0.15, 0.3, 0.05, W, 0.61, 0.84, 1.0);
		const int32_t N = bSingle ? 1 : 2;
		const double Each = (2 * W - 0.3) / N;
		for (int32_t I = 0; I < N; ++I)
		{
			const double S = -W + 0.15 + I * Each;
			if (V == 1 && I == N - 1 && !bSingle) { B.Use(Skin::RawWood, Pine, 0.6); B.Quad({S, 0.325, 0.25}, {S + Each, 0.325, 0.25}, {S + Each, 0.325, 0.8}, {S, 0.325, 0.8}, {0, 1, 0}); continue; }
			Pad(S + 0.004, 0.31, 0.24, S + Each - 0.004, 0.46, 0.83, 1.12);
			Pad(S + 0.01, 0.46, 0.22, S + Each - 0.01, 0.80, 0.36, 1.05);
		}
		B.Use(Skin::RawWood, Walnut, 0.5);
		if (Lod < 2) Legs(B, -W + 0.05, W - 0.05, 0.08, 0.78, 0.08, 0.05);
		if (V == 0 && Lod == 0) { B.Use(Skin::Cloth, Fabrics[4], 0.4); B.Lump(W - 0.36, 0.5, 0.46, 0.19, 0.17, 0.13, 2510u, 9); }
	}
	void CoffeeTable(Brush& B, int32_t Lod, int32_t V)
	{
		const Rgb C = Woods[V];
		B.Use(Skin::RawWood, C, 0.4, 0.35, 0.25);
		if (Lod == 0) B.Bevel(-0.5, 0.38, 0.17, 0.5, 0.42, 0.68, 0.01, All); else B.Box(-0.5, 0.38, 0.17, 0.5, 0.42, 0.68);
		Legs(B, -0.47, 0.47, 0.2, 0.65, 0.38, 0.045);
		B.Box(-0.46, 0.13, 0.22, 0.46, 0.15, 0.63, Top | Bottom | Front | Back);
		if (Lod > 0) return;
		B.Use(Skin::Cloth, Linen, 0.35);
		B.Quad({-0.3, 0.424, 0.28}, {-0.06, 0.424, 0.25}, {-0.03, 0.424, 0.5}, {-0.27, 0.424, 0.54}, {0, 1, 0});
		B.Use(Skin::Spandrel, {0.035f, 0.055f, 0.022f}, 0.3, 0.3, 1.0);
		B.Drum(0.22, 0.4, 0.42, 0.6, 0.037, 0.035, 8, false); B.Drum(0.22, 0.4, 0.6, 0.7, 0.035, 0.013, 8);
	}
	void Television(Brush& B, int32_t Lod, int32_t V)
	{
		// on a low cabinet; an old tube or a flat one with a hole in it
		B.Use(Skin::RawWood, V ? Walnut : Oak, 0.45, 0.3);
		B.Box(-0.52, 0.04, 0.05, 0.52, 0.5, 0.48, All & ~Bottom);
		Fronts(B, -0.5, 0.07, 0.5, 0.48, 0.48, 2, 1, Tone(V ? Walnut : Oak, 1.2), Lod, -1, Skin::RawWood, true);
		B.Use(Skin::Paint, {0.030f, 0.030f, 0.032f}, 0.4, 0.3, 0.3);
		if (V == 0)
		{
			B.Box(-0.34, 0.5, 0.2, 0.34, 1.02, 0.5, All & ~Bottom);
			B.Box(-0.24, 0.55, 0.07, 0.24, 0.95, 0.2, Left | Right | Top | Back);
			B.Use(Skin::Spandrel, {0.022f, 0.026f, 0.024f}, 0.5, 0.5, 1.0);
			if (Lod == 0) B.Bevel(-0.29, 0.59, 0.49, 0.2, 0.97, 0.52, 0.02); else B.Panel(-0.29, 0.59, 0.2, 0.97, 0.504);
		}
		else
		{
			B.Box(-0.52, 0.62, 0.22, 0.52, 1.2, 0.26);
			B.Box(-0.2, 0.5, 0.15, 0.2, 0.52, 0.35); B.Box(-0.04, 0.5, 0.21, 0.04, 0.64, 0.24);
			B.Use(Skin::Spandrel, {0.010f, 0.012f, 0.014f}, 0.5, 0.5, 1.0);
			B.Panel(-0.5, 0.64, 0.5, 1.18, 0.262);
			if (Lod == 0) { B.Use(Skin::Spandrel, {0.23f, 0.25f, 0.24f}, 0.2, 0.2, 0.6); for (int32_t I = 0; I < 7; ++I) { const double T = I * 0.9; B.Bar({0.1, 0.9, 0.264}, {0.1 + std::cos(T) * 0.24, 0.9 + std::sin(T) * 0.2, 0.264}, 0.004, 0.002); } }
		}
	}

	// ------------------------------------------------------------------------------------------------ kitchens and baths

	void Stove(Brush& B, int32_t Lod, int32_t V)
	{
		const Rgb C = V ? Rgb{0.22f, 0.21f, 0.18f} : Enamel;
		B.Use(Skin::Paint, C, 0.6, 0.45, 0.4);
		B.Box(-0.38, 0.04, 0.03, 0.38, 0.88, 0.62, All & ~Bottom);
		B.Box(-0.38, 0.88, 0.03, 0.38, 1.12, 0.09);
		B.Use(Skin::Paint, Black, 0.5, 0.4, 0.3);
		B.Box(-0.36, 0.88, 0.1, 0.36, 0.895, 0.6, Top | Front);
		B.Use(Skin::Spandrel, {0.012f, 0.012f, 0.012f}, 0.5, 0.5, 0.8);
		B.Panel(-0.26, 0.34, 0.26, 0.62, 0.626);
		if (Lod > 0) return;
		for (const double S : {-0.18, 0.18}) for (const double O : {0.23, 0.46}) { B.Use(Skin::Metal, Iron, 0.5); B.Drum(S, O, 0.895, 0.912, 0.09, 0.09, 12, false); B.Drum(S, O, 0.895, 0.905, 0.045, 0.04, 8); }
		B.Use(Skin::Metal, Steel, 0.4, 0.3, 0.5);
		B.Box(-0.3, 0.68, 0.64, 0.3, 0.70, 0.665);
		for (int32_t I = 0; I < 5; ++I) B.Rod({-0.28 + I * 0.14, 0.79, 0.62}, {-0.28 + I * 0.14, 0.79, 0.65}, 0.025, 8, true);
		B.Box(-0.36, 0.08, 0.62, 0.36, 0.24, 0.63, NoBack);
		if (V == 0) { B.Use(Skin::Metal, {0.10f, 0.10f, 0.10f}, 0.5, 0.4, 0.3); B.Drum(0.18, 0.46, 0.91, 1.03, 0.11, 0.12, 14, false); B.Drum(0.18, 0.46, 0.91, 0.93, 0.11, 0.11, 14); B.Bar({0.18, 1.0, 0.58}, {0.2, 1.02, 0.78}, 0.03, 0.02); }
	}
	void KitchenUnit(Brush& B, int32_t Lod, int32_t V)
	{
		static const Rgb Paints[] = {{0.30f, 0.29f, 0.24f}, {0.12f, 0.17f, 0.155f}, {0.165f, 0.095f, 0.045f}};
		const Rgb C = Paints[V];
		B.Use(Skin::Paint, Tone(C, 0.8), 0.5, 0.35);
		B.Box(-0.53, 0.09, 0.03, 0.53, 0.86, 0.58, All & ~Bottom);
		Fronts(B, -0.52, 0.1, 0.52, 0.85, 0.58, 2, 1, C, Lod, V == 0 ? 0 : -1, Skin::Paint, true);
		B.Use(Skin::Stone, {0.11f, 0.105f, 0.10f}, 0.4, 0.4, 0.5);
		B.Box(-0.56, 0.86, 0.02, 0.56, 0.9, 0.62);
		B.Use(Skin::Paint, Tone(C, 0.8), 0.45, 0.35);
		B.Box(-0.53, 1.42, 0.02, 0.53, 2.05, 0.34);
		Fronts(B, -0.52, 1.43, 0.52, 2.04, 0.34, 2, 1, C, Lod, -1, Skin::Paint, true);
		if (Lod > 0) return;
		if (V == 1)  // the sink
		{
			B.Use(Skin::Metal, Steel, 0.4, 0.4, 0.7);
			B.Box(-0.28, 0.9, 0.12, 0.28, 0.91, 0.54);
			B.Use(Skin::Paint, Black, 0.5);
			B.Quad({-0.24, 0.912, 0.18}, {0.24, 0.912, 0.18}, {0.24, 0.912, 0.5}, {-0.24, 0.912, 0.5}, {0, 1, 0});
			B.Use(Skin::Metal, Steel, 0.3, 0.3, 0.8);
			B.Rod({0, 0.91, 0.14}, {0, 1.16, 0.14}, 0.014, 6); B.Rod({0, 1.16, 0.14}, {0, 1.12, 0.32}, 0.012, 6);
		}
		else
		{
			B.Use(Skin::Paint, Linen, 0.4, 0.4, 0.4);
			for (int32_t I = 0; I < 4; ++I) B.Drum(-0.3, 0.3, 0.9 + I * 0.014, 0.915 + I * 0.014, 0.07, 0.11, 12);
			B.Use(Skin::Paint, Fabrics[4], 0.4, 0.3, 0.4);
			B.Drum(0.2, 0.25, 0.9, 1.0, 0.04, 0.045, 9, false); B.Drum(0.32, 0.36, 0.9, 1.0, 0.04, 0.045, 9, false);
		}
	}
	void Fridge(Brush& B, int32_t Lod, int32_t V)
	{
		const Rgb C = V ? Rgb{0.20f, 0.27f, 0.24f} : Enamel;
		B.Use(Skin::Paint, C, 0.5, 0.3, 0.45);
		if (Lod == 0) B.Bevel(-0.36, 0.04, 0.04, 0.36, 1.72, 0.66, 0.03, All); else B.Box(-0.36, 0.04, 0.04, 0.36, 1.72, 0.66, All & ~Bottom);
		B.Use(Skin::Paint, Black, 0.5);
		B.Box(-0.355, 1.2, 0.655, 0.355, 1.21, 0.663, Front);
		if (Lod > 0) return;
		B.Use(Skin::Metal, Steel, 0.3, 0.3, 0.7);
		for (const double Y : {0.85, 1.26}) B.Box(0.27, Y, 0.66, 0.295, Y + 0.28, 0.695);
		B.Use(Skin::Cloth, Linen, 0.3);
		B.Panel(-0.2, 1.3, -0.06, 1.48, 0.664); B.Use(Skin::Cloth, {0.33f, 0.28f, 0.07f}, 0.3); B.Panel(0.0, 0.98, 0.09, 1.07, 0.664);
	}
	void KitchenTable(Brush& B, int32_t Lod, int32_t V)
	{
		B.Use(Skin::RawWood, V ? Walnut : Pine, 0.45, 0.35, 0.1);
		if (Lod == 0) B.Bevel(-0.56, 0.71, 0.08, 0.56, 0.75, 0.80, 0.01, All); else B.Box(-0.56, 0.71, 0.08, 0.56, 0.75, 0.80);
		Legs(B, -0.52, 0.52, 0.12, 0.76, 0.71, 0.06);
		if (Lod > 0) return;
		B.Box(-0.46, 0.62, 0.13, 0.46, 0.71, 0.15); B.Box(-0.46, 0.62, 0.73, 0.46, 0.71, 0.75);
		B.Use(Skin::Paint, Linen, 0.4, 0.4, 0.4);
		B.Drum(-0.22, 0.5, 0.75, 0.765, 0.07, 0.115, 14); B.Drum(0.2, 0.34, 0.75, 0.765, 0.07, 0.115, 14);
		B.Use(Skin::Metal, Steel, 0.3, 0.3, 0.6);
		B.Bar({0.36, 0.756, 0.3}, {0.37, 0.756, 0.48}, 0.016, 0.004);
		B.Use(Skin::Paint, {0.27f, 0.030f, 0.020f}, 0.4, 0.3, 0.35); B.Drum(0.02, 0.24, 0.75, 0.86, 0.037, 0.037, 9);
	}
	void Tub(Brush& B, int32_t Lod)
	{
		B.Use(Skin::Paint, Enamel, 0.6, 0.35, 0.6);
		const double S0 = -0.72, S1 = 0.72, O0 = 0.03, O1 = 0.74, Y = 0.56, R = 0.06;
		B.Box(S0, 0, O0, S1, Y, O1, Front | Left | Right | Back);
		B.Box(S0, Y - 0.001, O0, S1, Y, O0 + R, Top); B.Box(S0, Y - 0.001, O1 - R, S1, Y, O1, Top);
		B.Box(S0, Y - 0.001, O0 + R, S0 + R, Y, O1 - R, Top); B.Box(S1 - R, Y - 0.001, O0 + R, S1, Y, O1 - R, Top);
		const V3 A{S0 + R, Y, O0 + R}, C{S1 - R, Y, O0 + R}, E{S1 - R, Y, O1 - R}, G{S0 + R, Y, O1 - R};
		const V3 A2{S0 + 0.22, 0.14, O0 + 0.14}, C2{S1 - 0.12, 0.14, O0 + 0.14}, E2{S1 - 0.12, 0.14, O1 - 0.14}, G2{S0 + 0.22, 0.14, O1 - 0.14};
		B.Quad(A, C, C2, A2, {0, 0.4, 1}); B.Quad(C, E, E2, C2, {-1, 0.4, 0}); B.Quad(E, G, G2, E2, {0, 0.4, -1}); B.Quad(G, A, A2, G2, {1, 0.4, 0});
		B.Use(Skin::Paint, {0.13f, 0.095f, 0.050f}, 0.9, 0.9, 0.5);  // what is left in it
		B.Quad(A2, C2, E2, G2, {0, 1, 0});
		if (Lod > 0) return;
		B.Use(Skin::Metal, Steel, 0.4, 0.3, 0.8);
		B.Rod({S1 - 0.1, 0.72, O0 - 0.02}, {S1 - 0.14, 0.72, O0 + 0.14}, 0.02, 7, true);
		for (const double Q : {-0.07, 0.07}) B.Drum(S1 - 0.1 + Q, O0 + 0.03, 0.72, 0.76, 0.022, 0.03, 7);
	}
	void Toilet(Brush& B, int32_t Lod)
	{
		const int32_t N = Lod > 0 ? 8 : 16;
		B.Use(Skin::Paint, Enamel, 0.6, 0.35, 0.6);
		B.Box(-0.21, 0.4, 0.02, 0.21, 0.78, 0.2); B.Box(-0.23, 0.78, 0.01, 0.23, 0.81, 0.22);
		B.Drum(0, 0.4, 0.0, 0.2, 0.13, 0.11, N, false); B.Drum(0, 0.42, 0.2, 0.4, 0.11, 0.2, N, false);
		B.Use(Skin::Paint, {0.33f, 0.32f, 0.29f}, 0.5, 0.4, 0.4);
		B.Drum(0, 0.42, 0.4, 0.425, 0.21, 0.21, N);
		B.Use(Skin::Paint, {0.05f, 0.045f, 0.035f}, 0.8, 0.8, 0.3);
		B.Drum(0, 0.43, 0.425, 0.428, 0.12, 0.12, N);
	}
	void Basin(Brush& B, int32_t Lod)
	{
		const int32_t N = Lod > 0 ? 8 : 16;
		B.Use(Skin::Paint, Enamel, 0.5, 0.35, 0.6);
		B.Drum(0, 0.26, 0.0, 0.7, 0.09, 0.07, N, false);
		B.Drum(0, 0.28, 0.68, 0.84, 0.12, 0.25, N); B.Box(-0.25, 0.72, 0.01, 0.25, 0.85, 0.2);
		B.Use(Skin::Paint, {0.11f, 0.10f, 0.085f}, 0.7, 0.7, 0.4); B.Drum(0, 0.3, 0.841, 0.843, 0.18, 0.18, N);
		B.Use(Skin::Spandrel, {0.085f, 0.095f, 0.095f}, 0.6, 0.4, 1.0); B.Panel(-0.25, 1.2, 0.25, 1.8, 0.02);
		if (Lod > 0) return;
		B.Use(Skin::Metal, Steel, 0.4, 0.3, 0.8); B.Rod({0, 0.85, 0.06}, {0, 0.96, 0.08}, 0.014, 6); B.Rod({0, 0.96, 0.08}, {0, 0.94, 0.2}, 0.013, 6);
	}

	// ------------------------------------------------------------------------------------------------ hospital

	void MetalCabinet(Brush& B, int32_t Lod, int32_t V)
	{
		if (V == 0)  // glass fronted, for medicine
		{
			B.Use(Skin::Metal, {0.37f, 0.37f, 0.34f}, 0.4, 0.3, 0.35);
			B.Box(-0.42, 0.06, 0.03, 0.42, 1.8, 0.40, Left | Right | Back | Top);
			Fronts(B, -0.42, 0.08, 0.42, 0.75, 0.38, 2, 1, {0.37f, 0.37f, 0.34f}, Lod, -1, Skin::Metal, true);
			Dice D(2600);
			for (int32_t I = 0; I < 3; ++I)
			{
				const double Y = 0.78 + I * 0.34;
				B.Use(Skin::Metal, {0.37f, 0.37f, 0.34f}, 0.4, 0.3, 0.35); B.Box(-0.41, Y - 0.015, 0.05, 0.41, Y, 0.37);
				Goods(B, D, -0.38, 0.38, Y, 0.06, 0.34, 0, 0.45, Lod);
			}
			B.Use(Skin::Metal, {0.37f, 0.37f, 0.34f}, 0.4, 0.3, 0.35);
			for (const double S : {-0.42, -0.02, 0.38}) B.Box(S, 0.77, 0.37, S + 0.04, 1.8, 0.40);
			return;
		}
		static const Rgb Paints[] = {{0.095f, 0.115f, 0.11f}, {0.085f, 0.10f, 0.13f}};
		for (int32_t I = 0; I < 3; ++I)  // lockers
		{
			const double S = -0.5 + I * 0.335;
			B.Use(Skin::Metal, Paints[V & 1], 0.5, 0.35, 0.25);
			B.Box(S, 0.05, 0.03, S + 0.33, 1.82, 0.48, All & ~Bottom);
			Fronts(B, S + 0.005, 0.07, S + 0.325, 1.8, 0.48, 1, 1, Tone(Paints[V & 1], 1.2), Lod, V == 1 && I == 1 ? 0 : -1, Skin::Metal, true);
			if (Lod == 0) { B.Use(Skin::Paint, Black, 0.4); for (int32_t K = 0; K < 3; ++K) B.Panel(S + 0.09, 1.58 + K * 0.05, S + 0.24, 1.6 + K * 0.05, 0.5 + (V == 1 && I == 1 ? 0.225 : 0.0)); }
		}
	}
	void Cart(Brush& B, int32_t Lod, int32_t)
	{
		B.Use(Skin::Metal, Steel, 0.4, 0.3, 0.5);
		for (const double S : {-0.38, 0.36}) for (const double O : {0.2, 0.62}) B.Rod({S, 0.08, O}, {S, 0.95, O}, 0.013, Lod > 0 ? 4 : 6);
		for (const double Y : {0.25, 0.85}) B.Box(-0.4, Y, 0.18, 0.4, Y + 0.02, 0.64);
		if (Lod > 0) return;
		B.Use(Skin::Rubber, Black, 0.4); for (const double S : {-0.38, 0.36}) for (const double O : {0.2, 0.62}) B.Rod({S, 0.045, O - 0.012}, {S, 0.045, O + 0.012}, 0.045, 8, true);
		B.Use(Skin::Paint, Enamel, 0.35, 0.3, 0.5); B.Box(-0.3, 0.87, 0.26, 0.0, 0.92, 0.5, All & ~Bottom);
		Dice D(2700); Goods(B, D, 0.02, 0.36, 0.87, 0.2, 0.6, 0, 0.8, 0); Goods(B, D, -0.36, 0.36, 0.27, 0.2, 0.6, 0, 0.5, 0);
	}
	void Wheelchair(Brush& B, int32_t Lod, int32_t)
	{
		const int32_t N = Lod > 0 ? 10 : 20;
		for (const double S : {-0.3, 0.3})
		{
			B.Use(Skin::Rubber, Black, 0.5);
			for (int32_t I = 0; I < N; ++I) { const double A = 2 * Pi * I / N, C = 2 * Pi * (I + 1) / N; B.Bar({S, 0.3 + std::sin(A) * 0.29, 0.34 + std::cos(A) * 0.29}, {S, 0.3 + std::sin(C) * 0.29, 0.34 + std::cos(C) * 0.29}, 0.028, 0.028); }
			B.Use(Skin::Metal, Steel, 0.4, 0.3, 0.6);
			if (Lod == 0) for (int32_t I = 0; I < 8; ++I) { const double A = Pi * I / 8; B.Bar({S, 0.3 - std::sin(A) * 0.28, 0.34 - std::cos(A) * 0.28}, {S, 0.3 + std::sin(A) * 0.28, 0.34 + std::cos(A) * 0.28}, 0.004, 0.004); }
			const double Q = S * 0.8;
			B.Rod({Q, 0.1, 0.62}, {Q, 0.66, 0.6}, 0.013, 5); B.Rod({Q, 0.3, 0.2}, {Q, 0.95, 0.12}, 0.013, 5); B.Rod({Q, 0.66, 0.6}, {Q, 0.68, 0.16}, 0.013, 5);
			B.Rod({Q, 0.95, 0.12}, {Q, 0.95, 0.02}, 0.017, 5); B.Rod({Q, 0.46, 0.6}, {Q, 0.12, 0.86}, 0.012, 5);
		}
		B.Use(Skin::Cloth, {0.030f, 0.035f, 0.045f}, 0.5);
		B.Box(-0.23, 0.45, 0.18, 0.23, 0.48, 0.6); B.Bar({0, 0.5, 0.17}, {0, 0.92, 0.12}, 0.02, 0.44);
	}
	void MedicalBox(Brush& B, int32_t Lod, int32_t V)
	{
		const double Y = 0;
		B.Use(Skin::Paint, V ? Rgb{0.070f, 0.080f, 0.050f} : Enamel, 0.45, 0.3, 0.3);
		if (Lod == 0) B.Bevel(-0.2, Y, 0.16, 0.2, Y + 0.24, 0.42, 0.02, All); else B.Box(-0.2, Y, 0.16, 0.2, Y + 0.24, 0.42, All & ~Bottom);
		B.Use(Skin::Paint, {0.27f, 0.018f, 0.014f}, 0.35, 0.3, 0.3);
		B.Panel(-0.02, 0.06, 0.02, 0.18, 0.422); B.Panel(-0.06, 0.1, 0.06, 0.14, 0.423);
	}
	void PlantPot(Brush& B, int32_t Lod, int32_t V)
	{
		const int32_t N = Lod > 0 ? 8 : 16;
		B.Use(Skin::Stucco, {0.17f, 0.065f, 0.035f}, 0.5, 0.35);
		B.Drum(0, 0.4, 0, 0.42, 0.17, 0.24, N, false); B.Drum(0, 0.4, 0.42, 0.47, 0.26, 0.26, N, false);
		B.Use(Skin::Gravel, {0.030f, 0.020f, 0.013f}, 0.5); B.Drum(0, 0.4, 0.4, 0.41, 0.24, 0.23, N);
		Dice D(2800u + static_cast<uint32_t>(V));
		const bool bDead = V == 0;
		for (int32_t I = 0; I < (Lod > 0 ? 7 : 16); ++I)  // fronds
		{
			const double T = D.Range(0, 2 * Pi), R = D.Range(0.25, 0.5), H = D.Range(0.5, 1.15), W = 0.035;
			B.Use(Skin::Leaf, bDead ? Rgb{0.13f, 0.080f, 0.030f} : Rgb{0.030f, 0.070f, 0.020f}, 0.3);
			const double Cs = std::cos(T), Sn = std::sin(T), Mid = 0.41 + H, End = bDead ? 0.35 + H * 0.35 : 0.41 + H * 0.8;
			for (const double Q : {1.0, -1.0})
			{
				B.Quad({-Sn * W * 0.3, 0.41, 0.4 + Cs * W * 0.3}, {Sn * W * 0.3, 0.41, 0.4 - Cs * W * 0.3}, {Cs * R * 0.5 + Sn * W, Mid, 0.4 + Sn * R * 0.5 - Cs * W}, {Cs * R * 0.5 - Sn * W, Mid, 0.4 + Sn * R * 0.5 + Cs * W}, {-Cs * Q, 0.4 * Q, -Sn * Q});
				B.Tri({Cs * R * 0.5 + Sn * W, Mid, 0.4 + Sn * R * 0.5 - Cs * W}, {Cs * R * 0.5 - Sn * W, Mid, 0.4 + Sn * R * 0.5 + Cs * W}, {Cs * R, End, 0.4 + Sn * R}, {Cs * 0.3 * Q, Q, Sn * 0.3 * Q});
			}
		}
	}

	// ------------------------------------------------------------------------------------------------ hung and laid

	void Rug(Brush& B, int32_t Lod, int32_t V)
	{
		const double W = 1.15, Dp = 0.8;
		auto Lay = [&](double Q, double Y, Rgb C) { B.Use(Skin::Cloth, C, 0.55); B.Quad({-W + Q, Y, -Dp + Q}, {W - Q, Y, -Dp + Q}, {W - Q, Y, Dp - Q}, {-W + Q, Y, Dp - Q}, {0, 1, 0}); };
		Lay(0, 0.018, Tone(Fabrics[(V + 4) % 5], 0.8));
		if (Lod > 0) return;
		Lay(0.1, 0.020, {0.21f, 0.17f, 0.11f}); Lay(0.15, 0.022, Fabrics[(V + 4) % 5]); Lay(0.5, 0.024, Fabrics[(V + 1) % 5]);
	}
	void Picture(Brush& B, int32_t Lod, int32_t V)
	{
		// at eye height, on the wall
		static const Rgb Fields[] = {{0.075f, 0.095f, 0.080f}, {0.17f, 0.12f, 0.070f}, {0.050f, 0.065f, 0.095f}, {0.27f, 0.25f, 0.20f}};
		const double W = V == 1 ? 0.2 : 0.32, H = V == 1 ? 0.28 : 0.23, Y = 1.55, Tilt = V == 2 ? 0.09 : 0.0;
		B.Use(Skin::RawWood, V & 1 ? Walnut : Rgb{0.20f, 0.14f, 0.055f}, 0.4, 0.3, 0.2);
		B.Quad({-W, Y - H - Tilt, 0.02}, {W, Y - H + Tilt, 0.02}, {W, Y + H + Tilt, 0.02}, {-W, Y + H - Tilt, 0.02}, {0, 0, 1});
		if (Lod == 0) { B.Bar({-W, Y - H - Tilt, 0.012}, {W, Y - H + Tilt, 0.012}, 0.024, 0.024); B.Bar({-W, Y + H - Tilt, 0.012}, {W, Y + H + Tilt, 0.012}, 0.024, 0.024); }
		B.Use(Skin::Cloth, Fields[V], 0.4);
		const double E = 0.035;
		B.Quad({-W + E, Y - H + E - Tilt * 0.9, 0.023}, {W - E, Y - H + E + Tilt * 0.9, 0.023}, {W - E, Y + H - E + Tilt * 0.9, 0.023}, {-W + E, Y + H - E - Tilt * 0.9, 0.023}, {0, 0, 1});
		if (Lod > 0) return;
		B.Use(Skin::Cloth, Tone(Fields[(V + 1) % 4], 1.2), 0.4);
		B.Quad({-W + E, Y - H + E - Tilt * 0.9, 0.025}, {W - E, Y - H + E + Tilt * 0.9, 0.025}, {W - E, Y - 0.02 + Tilt * 0.9, 0.025}, {-W + E, Y - 0.07 - Tilt * 0.9, 0.025}, {0, 0, 1});
	}
	void CeilingLamp(Brush& B, int32_t Lod, int32_t V)
	{
		// origin at the ceiling, overhead
		const int32_t N = Lod > 0 ? 7 : 14;
		if (V == 0)
		{
			B.Use(Skin::Rubber, Black, 0.4); B.Rod({0, 0, 0}, {0, -0.42, 0}, 0.007, 4);
			B.Use(Skin::Metal, {0.10f, 0.12f, 0.10f}, 0.4, 0.3, 0.3); B.Drum(0, 0, -0.6, -0.42, 0.2, 0.03, N, false);
			B.Use(Skin::Paint, Enamel, 0.4); B.Rod({0, -0.425, 0}, {0, -0.598, 0}, 0.025, N, false, 0.195);
			if (Lod == 0) { B.Use(Skin::Spandrel, {0.30f, 0.29f, 0.24f}, 0.3, 0.3, 1.0); B.Drum(0, 0, -0.6, -0.5, 0.012, 0.035, 8); }
			return;
		}
		// a strip light 1.2 m long; one hangs by one end
		const double A = V == 2 ? -0.42 : 0.0;
		B.Use(Skin::Paint, Enamel, 0.4, 0.35, 0.3);
		B.Bar({-0.6, -0.04, 0}, {0.6, -0.04 + A, 0}, 0.16, 0.06);
		if (Lod > 1) return;
		B.Use(Skin::Spandrel, {0.36f, 0.37f, 0.35f}, 0.4, 0.4, 0.8);
		for (const double O : {-0.04, 0.04}) B.Rod({-0.57, -0.085, O}, {0.57, -0.085 + A, O}, 0.013, Lod > 0 ? 3 : 6);
	}
	void Radiator(Brush& B, int32_t Lod, int32_t)
	{
		B.Use(Skin::Metal, {0.33f, 0.32f, 0.28f}, 0.5, 0.35, 0.2);
		if (Lod > 0) { B.Box(-0.42, 0.12, 0.03, 0.42, 0.7, 0.13); return; }
		for (int32_t I = 0; I < 11; ++I) { const double S = -0.42 + I * 0.077; B.Bevel(S, 0.12, 0.03, S + 0.062, 0.7, 0.13, 0.012, All); }
		B.Rod({-0.48, 0.16, 0.08}, {0.48, 0.16, 0.08}, 0.014, 6); B.Rod({0.48, 0.0, 0.08}, {0.48, 0.18, 0.08}, 0.014, 6);
	}
	void Curtain(Brush& B, int32_t Lod, int32_t V)
	{
		// beside a window 1 m wide, on a rail
		B.Use(Skin::Metal, Iron, 0.4); B.Rod({-0.62, 2.45, 0.07}, {0.62, 2.45, 0.07}, 0.012, Lod > 0 ? 3 : 6);
		const Rgb C = V ? Rgb{0.22f, 0.17f, 0.10f} : Rgb{0.12f, 0.030f, 0.025f};
		const int32_t N = Lod > 0 ? 3 : 9;
		for (const double Way : {-1.0, 1.0})
		{
			if (V == 1 && Way > 0) continue;  // one has been pulled down
			B.Use(Skin::Cloth, C, 0.55, 0.35);
			for (int32_t I = 0; I < N; ++I)
			{
				const double A = Way * (0.62 - 0.26 * I / N), E = Way * (0.62 - 0.26 * (I + 1) / N), Oa = 0.06 + 0.035 * (I & 1), Oe = 0.06 + 0.035 * (~I & 1);
				for (const double Q : {1.0, -1.0}) B.Quad({A, 0.35, Oa + 0.001 * Q}, {E, 0.35, Oe + 0.001 * Q}, {E, 2.44, Oe + 0.001 * Q}, {A, 2.44, Oa + 0.001 * Q}, {0, 0, Q});
			}
		}
	}
	void InnerDoor(Brush& B, int32_t Lod, int32_t V)
	{
		// hinged at the origin, the leaf running along +S
		static const Rgb Paints[] = {{0.30f, 0.285f, 0.24f}, {0.165f, 0.095f, 0.045f}, {0.12f, 0.15f, 0.14f}};
		B.Use(Skin::Paint, Paints[V], 0.5, 0.35, 0.15);
		B.Box(0.0, 0.01, 0.0, 0.86, 2.09, 0.04);
		if (Lod > 0) return;
		for (const double O : {0.04, 0.0}) for (int32_t I = 0; I < 2; ++I) for (int32_t J = 0; J < 2; ++J)
		{
			const double S = 0.1 + I * 0.36, Y = J ? 1.05 : 0.18, H = J ? 0.88 : 0.68;
			const double Q = O > 0 ? 1.0 : -1.0;
			B.Use(Skin::Paint, Tone(Paints[V], 0.72), 0.55, 0.45, 0.1);
			B.Quad({S, Y, O + 0.002 * Q}, {S + 0.3, Y, O + 0.002 * Q}, {S + 0.3, Y + H, O + 0.002 * Q}, {S, Y + H, O + 0.002 * Q}, {0, 0, Q});
		}
		B.Use(Skin::Metal, {0.21f, 0.15f, 0.06f}, 0.3, 0.3, 0.7);
		B.Rod({0.79, 1.0, -0.05}, {0.79, 1.0, 0.09}, 0.022, 8, true);
	}
}

Mesh Furniture(Part What, int32_t V, int32_t Lod)
{
	Brush B;
	switch (What)
	{
	case Part::BedHospital: HospitalBed(B, Lod, V); break;
	case Part::Wheelchair: Wheelchair(B, Lod, V); break;
	case Part::CabinetMetal: MetalCabinet(B, Lod, V); break;
	case Part::Chair: Chair(B, Lod, V); break;
	case Part::Cart: Cart(B, Lod, V); break;
	case Part::ShelfMetal: Rack(B, Lod, V); break;
	case Part::MedicalBox: MedicalBox(B, Lod, V); break;
	case Part::DeskOffice: Desk(B, Lod, V); break;
	case Part::CabinetDrawer: Drawers(B, Lod, V); break;
	case Part::ShelfWood: Bookcase(B, Lod, V); break;
	case Part::TableRound: RoundTable(B, Lod, V); break;
	case Part::CrateWood: CrateWood(B, Lod, V); break;
	case Part::BoxCardboard: BoxCardboard(B, Lod, V); break;
	case Part::Barrel: Barrel(B, Lod, V); break;
	case Part::BedFrame: Bed(B, Lod, V); break;
	case Part::Nightstand: Nightstand(B, Lod, V); break;
	case Part::CabinetWood: Wardrobe(B, Lod, V); break;
	case Part::Sofa: Sofa(B, Lod, V, false); break;
	case Part::TableCoffee: CoffeeTable(B, Lod, V); break;
	case Part::Armchair: Sofa(B, Lod, V, true); break;
	case Part::Television: Television(B, Lod, V); break;
	case Part::Stove: Stove(B, Lod, V); break;
	case Part::TableWood: KitchenTable(B, Lod, V); break;
	case Part::Register: Counter(B, Lod, V); break;
	case Part::CratePlastic: CratePlastic(B, Lod, V); break;
	case Part::CrateMilitary: CrateMilitary(B, Lod, V); break;
	case Part::PlantPot: PlantPot(B, Lod, V); break;
	case Part::KitchenUnit: KitchenUnit(B, Lod, V); break;
	case Part::Fridge: Fridge(B, Lod, V); break;
	case Part::Tub: Tub(B, Lod); break;
	case Part::Toilet: Toilet(B, Lod); break;
	case Part::Basin: Basin(B, Lod); break;
	case Part::Rug: Rug(B, Lod, V); break;
	case Part::Picture: Picture(B, Lod, V); break;
	case Part::CeilingLamp: CeilingLamp(B, Lod, V); break;
	case Part::Radiator: Radiator(B, Lod, V); break;
	case Part::Curtain: Curtain(B, Lod, V); break;
	case Part::InnerDoor: InnerDoor(B, Lod, V); break;
	default: break;
	}
	return std::move(B.M);
}
}
