#include "Z1CityKit.h"
#include <algorithm>
#include <initializer_list>
#include <cmath>

namespace z1::city
{
namespace
{
	constexpr double Pi = 3.14159265358979323846;
	const Rgb Iron{0.045f, 0.045f, 0.045f}, Steel{0.16f, 0.165f, 0.165f}, Pale{0.36f, 0.35f, 0.31f}, Black{0.012f, 0.012f, 0.013f};
	const Rgb Rusty{0.115f, 0.060f, 0.036f}, Cement{0.235f, 0.230f, 0.215f}, Tar{0.03f, 0.03f, 0.031f};

	void Lamp(Brush& B, int32_t Lod, bool bSignal, int32_t Variant)
	{
		const int32_t N = Lod > 1 ? 4 : Lod > 0 ? 6 : 10;
		B.Use(Skin::Metal, Iron, 0.7, 0.35);
		if (Lod < 2) { B.Drum(0, 0, 0, 0.12, 0.2, 0.19, N); B.Drum(0, 0, 0.12, 0.5, 0.13, 0.1, N, false); }
		B.Rod({0, 0.1, 0}, {0, 5.9, 0}, 0.085, N, false, 0.055);
		B.Rod({0, 5.7, 0}, {0, 6.05, 0.75}, 0.045, N, false);
		B.Rod({0, 6.05, 0.75}, {0, 6.08, 1.55}, 0.045, N, false);
		B.Box(-0.12, 5.98, 1.25, 0.12, 6.14, 2.0);
		if (Lod < 2) { B.Use(Skin::Spandrel, {0.20f, 0.19f, 0.15f}, 0.5, 0.5, 1.0); B.Box(-0.09, 5.93, 1.34, 0.09, 5.98, 1.93, NoBack); }
		if (Lod == 0) { B.Use(Skin::Paint, Pale, 0.7); B.Box(-0.07, 0.65, 0.06, 0.07, 0.95, 0.11); }
		if (!bSignal) return;
		B.Use(Skin::Metal, Iron, 0.6, 0.35);
		B.Rod({0, 4.85, 0}, {0, 5.25, 4.6}, 0.07, N, true, 0.04);
		const double At[2] = {2.7, 4.35};
		for (const double O : At)
		{
			for (const double Face : {-1.0, 1.0})
			{
				const double Y = 4.3;
				B.Use(Skin::Paint, {0.23f, 0.15f, 0.018f}, 0.6, 0.4);
				const double S0 = Face > 0 ? 0.04 : -0.24, S1 = Face > 0 ? 0.24 : -0.04;
				B.Box(S0, Y, O - 0.15, S1, Y + 0.88, O + 0.15);
				if (Lod > 1) continue;
				const Rgb Lens[3] = {{0.012f, 0.05f, 0.028f}, {0.10f, 0.055f, 0.008f}, {0.12f, 0.010f, 0.008f}};
				for (int32_t I = 0; I < 3; ++I)
				{
					const double Cy = Y + 0.16 + I * 0.28, Out = Face > 0 ? S1 : S0;
					B.Use(Skin::Spandrel, Lens[I], 0.5, 0.5, 1.0);
					B.Rod({Out, Cy, O}, {Out + Face * 0.015, Cy, O}, 0.1, N, true);
					B.Use(Skin::Paint, Black, 0.5);
					if (Lod == 0) for (int32_t K = 0; K < 5; ++K)  // hood
					{
						const double A0 = Pi * K / 5, A1 = Pi * (K + 1) / 5, R = 0.115;
						B.Quad({Out, Cy + std::sin(A0) * R, O + std::cos(A0) * R}, {Out, Cy + std::sin(A1) * R, O + std::cos(A1) * R},
							{Out + Face * 0.17, Cy + std::sin(A1) * R, O + std::cos(A1) * R}, {Out + Face * 0.17, Cy + std::sin(A0) * R, O + std::cos(A0) * R}, {0, std::sin((A0 + A1) * 0.5), std::cos((A0 + A1) * 0.5)});
					}
				}
			}
		}
		if (Lod > 0) return;
		static const char* const Names[] = {"MAIN ST", "ELM ST", "HARBOR ST", "MILL ST"};
		B.Use(Skin::Paint, {0.012f, 0.075f, 0.04f}, 0.5, 0.4);
		B.Box(-0.02, 3.35, 0.09, 0.02, 3.6, 1.05);
		B.Use(Skin::Paint, {0.42f, 0.42f, 0.40f}, 0.4);
		for (const double Side : {1.0, -1.0})  // turned to read from both sides
		{
			const Frame Was = B.F;
			B.F = Side > 0 ? Frame{0, 0, 0, 1, 0, 0, 1} : Frame{0, 0, 0, -1, 0, 0, -1};
			const char* Word = Names[Variant % 4];
			const double Wide = Brush::TextWidth(Word, 0.13), Mid = Side > 0 ? 0.57 : -0.57;
			B.Text(Word, Mid - Wide * 0.5, 3.41, 0.024, 0.024, 0.13, 0.024, false);
			B.F = Was;
		}
	}

	void Hydrant(Brush& B, int32_t Lod)
	{
		const int32_t N = Lod > 0 ? 6 : 12;
		B.Use(Skin::Paint, {0.24f, 0.028f, 0.014f}, 0.75, 0.5, 0.2);
		B.Drum(0, 0, 0, 0.07, 0.17, 0.17, N);
		B.Drum(0, 0, 0.07, 0.52, 0.115, 0.105, N, false);
		B.Drum(0, 0, 0.5, 0.56, 0.15, 0.15, N);
		B.Drum(0, 0, 0.56, 0.7, 0.12, 0.04, N);
		B.Drum(0, 0, 0.69, 0.75, 0.03, 0.03, 5);
		B.Use(Skin::Metal, Steel, 0.7);
		B.Rod({0, 0.36, 0}, {0, 0.36, 0.2}, 0.07, N, true);
		B.Rod({-0.18, 0.4, 0}, {0.18, 0.4, 0}, 0.05, N, true);
	}

	void TrashCan(Brush& B, int32_t Lod)
	{
		const int32_t N = Lod > 0 ? 8 : 18;
		B.Use(Skin::Metal, {0.030f, 0.055f, 0.042f}, 0.85, 0.5);
		if (Lod == 0)
		{
			for (int32_t I = 0; I < N; ++I)
			{
				const double T = 2 * Pi * I / N;
				B.Bar({std::cos(T) * 0.27, 0.06, std::sin(T) * 0.27}, {std::cos(T) * 0.31, 0.92, std::sin(T) * 0.31}, 0.035, 0.012);
			}
			B.Use(Skin::Rubber, Black, 0.8);
		}
		B.Drum(0, 0, 0.05, 0.9, 0.25, 0.28, N, false);
		B.Use(Skin::Metal, {0.030f, 0.055f, 0.042f}, 0.7, 0.5);
		B.Drum(0, 0, 0.88, 0.94, 0.33, 0.33, N, false);
		B.Drum(0, 0, 0.94, 1.0, 0.33, 0.24, N, false);
		B.Drum(0, 0, 0, 0.06, 0.27, 0.27, N);
		B.Use(Skin::Rubber, Black, 0.6);
		B.Lump(0, 0, 0.82, 0.27, 0.27, 0.27, 5, Lod > 0 ? 6 : 9);
	}

	void Bag(Brush& B, double S, double O, double Y, double Size, uint32_t Seed, int32_t Lod)
	{
		static const Rgb Tones[] = {{0.012f, 0.012f, 0.014f}, {0.012f, 0.012f, 0.014f}, {0.03f, 0.035f, 0.03f}, {0.22f, 0.21f, 0.18f}};
		Dice D(Seed);
		B.Use(Skin::Rubber, Tones[Seed % 4], 0.35, 0.2, 0.55);
		B.Lump(S, O, Y, 0.34 * Size, 0.31 * Size, 0.44 * Size, Seed, Lod > 0 ? 6 : 11);
		if (Lod == 0) B.Drum(S + D.Range(-0.05, 0.05), O + D.Range(-0.05, 0.05), Y + 0.38 * Size, Y + 0.54 * Size, 0.05, 0.09, 6, false);
	}

	void Barrier(Brush& B, int32_t Lod)
	{
		// a concrete road barrier 2.4 m long across the way it faces
		B.Use(Skin::Concrete, Cement, 0.85, 0.5);
		B.Moulding(-1.2, 1.2, {{0.28, 0}, {0.28, 0.08}, {0.15, 0.33}, {0.09, 0.95}, {0.07, 1.0}, {-0.07, 1.0}, {-0.09, 0.95}, {-0.15, 0.33}, {-0.28, 0.08}, {-0.28, 0}});
		if (Lod > 1) return;
		for (const double Q : {1.0, -1.0})
		{
			for (int32_t I = 0; I < 6; ++I)  // hazard stripes, half worn off
			{
				if ((I * 7 + (Q > 0)) % 5 == 0) continue;
				const double S = -1.1 + I * 0.38;
				B.Use(Skin::Paint, I & 1 ? Rgb{0.40f, 0.39f, 0.36f} : Rgb{0.30f, 0.045f, 0.014f}, 0.75);
				auto At = [Q](double Y) { return Q * (0.15 + (0.09 - 0.15) * (Y - 0.33) / 0.62 + 0.004); };
				B.Quad({S, 0.55, At(0.55)}, {S + 0.22, 0.55, At(0.55)}, {S + 0.36, 0.86, At(0.86)}, {S + 0.14, 0.86, At(0.86)}, {0, 0, Q});
			}
		}
	}

	void Searchlight(Brush& B, int32_t Lod)
	{
		const int32_t N = Lod > 0 ? 8 : 16;
		B.Use(Skin::Metal, {0.055f, 0.065f, 0.045f}, 0.7);
		for (int32_t I = 0; I < 3; ++I)
		{
			const double T = 2 * Pi * I / 3;
			B.Rod({0, 1.15, 0}, {std::cos(T) * 0.55, 0, std::sin(T) * 0.55}, 0.028, 5);
		}
		B.Drum(0, 0, 1.1, 1.25, 0.09, 0.09, N);
		for (const double S : {-0.38, 0.34}) B.Box(S, 1.2, -0.05, S + 0.04, 1.75, 0.05);
		B.Rod({0, 1.62, -0.3}, {0, 1.78, 0.28}, 0.3, N, true, 0.34);
		B.Use(Skin::Spandrel, {0.25f, 0.25f, 0.22f}, 0.4, 0.4, 1.0);
		B.Rod({0, 1.78, 0.28}, {0, 1.785, 0.30}, 0.31, N, true);
	}

	// one storey: a landing 5.2 m wide at y 0 and the stair up from it to the next, 3.2 m higher
	void FireEscape(Brush& B, int32_t Lod)
	{
		const double A = -2.6, C = 2.6, O0 = 0.04, O1 = 1.1;
		B.Use(Skin::Metal, Rusty, 0.75, 0.6);
		if (Lod > 0) B.Box(A, -0.05, O0, C, 0.0, O1);
		else
		{
			for (double O = O0; O < O1; O += 0.13) B.Box(A, -0.03, O, C, 0.0, O + 0.045, All & ~(Left | Right));
			for (const double S : {A, -0.03, C - 0.05}) B.Box(S, -0.1, O0, S + 0.05, -0.03, O1);
			B.Box(A, -0.1, O1 - 0.02, C, 0.01, O1 + 0.02);
		}
		for (const double S : {A + 0.1, C - 0.1}) B.Bar({S, -0.85, 0}, {S, -0.06, O1 - 0.1}, 0.04, 0.04);
		const int32_t Posts = Lod > 0 ? 5 : 27;
		for (int32_t I = 0; I <= Posts; ++I)
		{
			const double S = A + (C - A) * I / Posts, R = Lod > 0 ? 0.03 : 0.018;
			if (Lod < 2) B.Bar({S, 0, O1}, {S, 1.02, O1}, R, R);
		}
		for (const double S : {A, C}) for (int32_t I = 0; I < (Lod > 0 ? 1 : 6); ++I) B.Bar({S, 0, O0 + 0.1 + I * 0.18}, {S, 1.02, O0 + 0.1 + I * 0.18}, 0.018, 0.018);
		for (const double Y : {0.12, 1.02})
		{
			B.Bar({A, Y, O1}, {C, Y, O1}, 0.035, 0.035);
			B.Bar({A, Y, O0}, {A, Y, O1}, 0.035, 0.035);
			B.Bar({C, Y, O0}, {C, Y, O1}, 0.035, 0.035);
		}
		// stair: 13 treads between two strings
		for (const double O : {0.42, 0.98}) B.Bar({-1.9, 0, O}, {1.75, 3.17, O}, 0.03, 0.15);
		for (int32_t I = 1; I < 13 && Lod < 2; ++I)
		{
			const double T = I / 13.0, S = -1.9 + 3.65 * T, Y = 3.17 * T;
			B.Box(S - 0.1, Y, 0.43, S + 0.12, Y + 0.025, 0.97, Lod > 0 ? static_cast<uint32_t>(Top) : static_cast<uint32_t>(All));
		}
		B.Bar({-1.9, 0.9, 0.98}, {1.75, 4.05, 0.98}, 0.03, 0.03);
	}

	void EscapeLadder(Brush& B, int32_t Lod)
	{
		// hangs from the lowest landing, out of reach
		B.Use(Skin::Metal, Rusty, 0.75);
		for (const double S : {-0.21, 0.21}) B.Bar({S, -0.9, 0}, {S, 1.0, 0}, 0.03, 0.03);
		for (double Y = -0.8; Y < 1.0 && Lod < 2; Y += 0.3) B.Bar({-0.21, Y, 0}, {0.21, Y, 0}, 0.022, 0.022);
	}

	void Grille(Brush& B, double S0, double Y0, double S1, double Y1, double O, int32_t Count)
	{
		B.Use(Skin::Paint, Black, 0.6);
		B.Panel(S0, Y0, S1, Y1, O + 0.002);
		B.Use(Skin::Metal, Steel, 0.6);
		for (int32_t I = 0; I < Count; ++I)
		{
			const double Y = Y0 + (Y1 - Y0) * (I + 0.2) / Count;
			B.Quad({S0, Y, O + 0.004}, {S1, Y, O + 0.004}, {S1, Y + (Y1 - Y0) * 0.6 / Count, O + 0.03}, {S0, Y + (Y1 - Y0) * 0.6 / Count, O + 0.03}, {0, -0.4, 1});
		}
	}

	void WindowAc(Brush& B, int32_t Lod)
	{
		B.Use(Skin::Metal, {0.30f, 0.29f, 0.25f}, 0.75, 0.5);
		B.Box(-0.32, 0, -0.25, 0.32, 0.42, 0.42);
		if (Lod == 0)
		{
			Grille(B, -0.27, 0.05, 0.27, 0.37, 0.42, 9);
			B.Use(Skin::Metal, Rusty, 0.8);
			for (const double S : {-0.27, 0.27}) B.Bar({S, -0.36, 0}, {S, 0.0, 0.36}, 0.03, 0.03);
		}
	}

	void Balcony(Brush& B, int32_t Lod, int32_t Variant)
	{
		// 3 m wide, slab level with the floor
		B.Use(Skin::Concrete, Cement, 0.8, 0.5);
		if (Lod == 0) B.Bevel(-1.5, -0.2, -0.05, 1.5, 0.0, 1.25, 0.02, NoBack);
		else B.Box(-1.5, -0.2, 0, 1.5, 0.0, 1.25, NoBack);
		if (Variant == 0)
		{
			B.Use(Skin::Metal, Iron, 0.6);
			for (const double Y : {0.08, 1.02})
			{
				B.Bar({-1.47, Y, 1.2}, {1.47, Y, 1.2}, 0.04, 0.04);
				for (const double S : {-1.47, 1.47}) B.Bar({S, Y, 0}, {S, Y, 1.2}, 0.04, 0.04);
			}
			if (Lod < 2) for (int32_t I = 0; I <= (Lod ? 8 : 24); ++I) { const double S = -1.47 + 2.94 * I / (Lod ? 8 : 24); B.Bar({S, 0, 1.2}, {S, 1.02, 1.2}, 0.018, 0.018); }
			if (Lod == 0) for (int32_t I = 1; I < 9; ++I) for (const double S : {-1.47, 1.47}) B.Bar({S, 0, I * 0.13}, {S, 1.02, I * 0.13}, 0.018, 0.018);
		}
		else
		{
			// solid front with things left behind over the rail
			B.Use(Variant == 1 ? Skin::Concrete : Skin::Metal, Variant == 1 ? Rgb{0.27f, 0.255f, 0.225f} : Rgb{0.10f, 0.135f, 0.125f}, 0.75, 0.45);
			B.Box(-1.5, 0, 1.14, 1.5, 0.98, 1.22);
			B.Box(-1.5, 0, 0, -1.43, 0.98, 1.14, Left | Right | Top);
			B.Box(1.43, 0, 0, 1.5, 0.98, 1.14, Left | Right | Top);
			if (Lod == 0)
			{
				static const Rgb Cloths[] = {{0.22f, 0.20f, 0.17f}, {0.17f, 0.03f, 0.025f}, {0.05f, 0.08f, 0.13f}};
				const double S = Variant == 1 ? -0.9 : 0.2;
				B.Use(Skin::Cloth, Cloths[Variant % 3], 0.6);
				for (const double Q : {1.0, -1.0}) B.Quad({S, 0.35, 1.235 + 0.004 * Q}, {S + 0.85, 0.28, 1.235 + 0.004 * Q}, {S + 0.85, 1.0, 1.235 + 0.004 * Q}, {S, 1.0, 1.235 + 0.004 * Q}, {0, 0, Q});
				B.Quad({S, 1.0, 1.1}, {S + 0.85, 1.0, 1.1}, {S + 0.85, 1.0, 1.24}, {S, 1.0, 1.24}, {0, 1, 0});
			}
		}
	}

	void BladeSign(Brush& B, int32_t Lod, int32_t Variant)
	{
		// stands out from the wall, read from up and down the street; origin at its foot on the wall
		static const char* const Words[] = {"HOTEL", "BAR", "LOANS", "MOTEL", "DINER"};
		static const Rgb Backs[] = {{0.17f, 0.018f, 0.014f}, {0.02f, 0.05f, 0.11f}, {0.02f, 0.075f, 0.05f}, {0.17f, 0.11f, 0.02f}, {0.09f, 0.03f, 0.075f}};
		const char* Word = Words[Variant % 5];
		int32_t Count = 0;
		for (const char* C = Word; *C; ++C) ++Count;
		const double Step = 0.78, Tall = Count * Step + 0.25, O0 = 0.28, O1 = 1.08;
		B.Use(Skin::Paint, Backs[Variant % 5], 0.65, 0.45, 0.2);
		B.Box(-0.12, 0, O0, 0.12, Tall, O1);
		B.Use(Skin::Metal, Iron, 0.6);
		for (const double Y : {0.25, Tall - 0.25}) B.Bar({0, Y, 0}, {0, Y, O0}, 0.05, 0.05);
		if (Lod < 2) for (const double Y : {-0.04, Tall}) B.Box(-0.15, Y, O0 - 0.03, 0.15, Y + 0.04, O1 + 0.03);
		if (Lod > 1) return;
		B.Use(Skin::Paint, {0.45f, 0.41f, 0.31f}, 0.5, 0.3);
		const Frame Was = B.F;
		for (const double Side : {1.0, -1.0})
		{
			B.F = Side > 0 ? Frame{0, 0, 0, 1, 0, 0, 1} : Frame{0, 0, 0, -1, 0, 0, -1};
			for (int32_t I = 0; I < Count; ++I)
			{
				const char One[2] = {Word[I], 0};
				const double Wide = Brush::TextWidth(One, 0.56), Mid = Side > 0 ? (O0 + O1) * 0.5 : -(O0 + O1) * 0.5;
				B.Text(One, Mid - Wide * 0.5 + (Word[I] == 'I' ? 0.02 : 0.0), Tall - 0.18 - 0.56 - I * Step, 0.12, 0.155, 0.56, 0.1, Lod == 0);
			}
		}
		B.F = Was;
	}

	void MeterBox(Brush& B, int32_t Lod, int32_t Variant)
	{
		B.Use(Skin::Metal, Variant ? Rgb{0.11f, 0.13f, 0.12f} : Steel, 0.8);
		B.Box(-0.2, 1.0, 0, 0.2, 1.62, 0.15);
		if (Lod > 0) return;
		B.Bevel(-0.17, 1.04, 0.14, 0.17, 1.58, 0.17, 0.01, NoBack);
		for (const double S : {-0.1, 0.06}) B.Rod({S, 0.02, 0.06}, {S, 1.0, 0.06}, 0.022, 6);
		B.Rod({0.0, 1.62, 0.06}, {0.0, 2.75, 0.06}, 0.022, 6);
	}

	void WallBit(Brush& B, int32_t Lod, int32_t Variant)
	{
		if (Variant == 0)  // an air brick or vent with a stain under it
		{
			B.Use(Skin::Metal, Steel, 0.8);
			B.Box(-0.2, -0.15, 0, 0.2, 0.15, 0.03, NoBack);
			if (Lod == 0) Grille(B, -0.17, -0.12, 0.17, 0.12, 0.03, 6);
		}
		else if (Variant == 1)  // a bulkhead lamp in its cage
		{
			B.Use(Skin::Metal, Iron, 0.6);
			B.Box(-0.09, -0.05, 0, 0.09, 0.22, 0.06, NoBack);
			B.Use(Skin::Spandrel, {0.20f, 0.19f, 0.15f}, 0.7, 0.7, 1.0);
			B.Rod({0, 0.08, 0.06}, {0, 0.08, 0.17}, 0.075, Lod > 0 ? 6 : 12, true, 0.055);
			B.Use(Skin::Metal, Iron, 0.6);
			if (Lod == 0) for (const double Q : {-0.05, 0.0, 0.05}) B.Bar({Q, -0.02, 0.18}, {Q, 0.18, 0.18}, 0.01, 0.01);
			B.Rod({0, 0.22, 0.03}, {0, 0.7, 0.03}, 0.014, Lod > 0 ? 3 : 5);
		}
		else  // an alarm bell box
		{
			B.Use(Skin::Paint, {0.20f, 0.03f, 0.02f}, 0.65, 0.5, 0.3);
			B.Bevel(-0.16, 0.0, 0, 0.16, 0.3, 0.11, 0.02, NoBack);
			B.Use(Skin::Paint, {0.40f, 0.39f, 0.35f}, 0.5);
			B.Panel(-0.1, 0.1, 0.1, 0.17, 0.112);
		}
	}

	/** creeper on a wall: Sideways and Up are about 3 x 4 m, thinning towards the top */
	void Ivy(Brush& B, int32_t Lod, int32_t Variant)
	{
		Dice D(900u + static_cast<uint32_t>(Variant));
		const int32_t Vines = 9, Leaves = Lod > 1 ? 10 : Lod > 0 ? 34 : 80;
		for (int32_t V = 0; V < Vines; ++V)
		{
			double S = D.Range(-1.0, 1.0), Y = 0.0, Lean = D.Range(-0.35, 0.35);
			const double Reach = D.Range(1.6, 4.2), StepUp = Reach / Leaves;
			if (Lod == 0) { B.Use(Skin::RawWood, {0.06f, 0.045f, 0.03f}, 0.6); B.Bar({S, 0, 0.02}, {S + Lean * Reach * 0.6, Reach * 0.8, 0.02}, 0.016, 0.016); }
			for (int32_t I = 0; I < Leaves; ++I)
			{
				Y += StepUp;
				S += Lean * StepUp * 0.7;
				Lean += D.Range(-0.12, 0.12);
				const double Spread = 0.34 * (1.0 - 0.6 * Y / 4.2), Size = (Lod > 1 ? 0.34 : Lod > 0 ? 0.17 : 0.105) * D.Range(0.7, 1.3);
				const double Cs = S + D.Range(-Spread, Spread), Cy = Y + D.Range(-0.1, 0.1), O = D.Range(0.03, 0.16);
				const float Tone = static_cast<float>(D.Range(0.55, 1.35));
				const bool bDry = D.Chance(0.14);
				B.Use(Skin::Leaf, bDry ? Rgb{0.12f * Tone, 0.07f * Tone, 0.022f * Tone} : Rgb{0.034f * Tone, 0.075f * Tone, 0.020f * Tone}, 0.2);
				const double Tilt = D.Range(0.2, 0.9), Turn = D.Range(-0.6, 0.6);
				const V3 Out{Turn, Tilt, 1.0};
				B.Quad({Cs, Cy + Size * 0.5, O}, {Cs + Size * 0.55, Cy, O + Size * (0.15 + 0.3 * Turn)}, {Cs, Cy - Size * 0.75, O + Size * Tilt * 0.6}, {Cs - Size * 0.55, Cy, O + Size * (0.15 - 0.3 * Turn)}, Out);
			}
		}
	}

	void RoofAc(Brush& B, int32_t Lod, int32_t Variant)
	{
		const double W = Variant ? 1.5 : 0.9, D = Variant ? 1.0 : 0.7, H = Variant ? 1.5 : 1.0;
		B.Use(Skin::Concrete, Cement, 0.8);
		if (Lod < 2) for (const double S : {-W * 0.7, W * 0.7}) B.Box(S - 0.1, 0, -D, S + 0.1, 0.14, D);
		B.Use(Skin::Metal, {0.26f, 0.26f, 0.24f}, 0.8, 0.5);
		B.Box(-W, 0.14, -D, W, H, D);
		if (Lod > 0) return;
		Grille(B, -W + 0.1, 0.3, W - 0.1, H - 0.15, D, 10);
		for (int32_t Fan = 0; Fan <= Variant; ++Fan)
		{
			const double S = Variant ? -0.75 + 1.5 * Fan : 0.0;
			B.Use(Skin::Metal, Steel, 0.6);
			B.Drum(S, 0, H, H + 0.12, 0.5, 0.5, 16, false);
			B.Use(Skin::Paint, Black, 0.6);
			B.Drum(S, 0, H, H + 0.02, 0.48, 0.48, 16);
			B.Use(Skin::Metal, Steel, 0.6);
			for (int32_t I = 0; I < 4; ++I) B.Bar({S - 0.48 * std::cos(I * 0.785), H + 0.1, -0.48 * std::sin(I * 0.785)}, {S + 0.48 * std::cos(I * 0.785), H + 0.1, 0.48 * std::sin(I * 0.785)}, 0.03, 0.02);
		}
		B.Rod({W, 0.3, 0}, {W + 0.5, 0.3, 0}, 0.06, 6);
		B.Rod({W + 0.5, 0.3, 0}, {W + 0.5, 0.0, 0}, 0.06, 6);
	}

	void RoofVent(Brush& B, int32_t Lod)
	{
		const int32_t N = Lod > 0 ? 6 : 12;
		B.Use(Skin::Metal, Steel, 0.75);
		B.Drum(0, 0, 0, 0.7, 0.13, 0.13, N, false);
		B.Drum(0, 0, 0.66, 0.86, 0.24, 0.06, N);
	}

	void WaterTank(Brush& B, int32_t Lod)
	{
		const int32_t N = Lod > 1 ? 8 : Lod > 0 ? 12 : 22;
		B.Use(Skin::Metal, Iron, 0.7);
		for (const double S : {-0.95, 0.95}) for (const double O : {-0.95, 0.95}) B.Bar({S, 0, O}, {S * 0.92, 2.6, O * 0.92}, 0.12, 0.12);
		if (Lod < 2)
		{
			for (const double Q : {-0.95, 0.95})
			{
				B.Bar({-0.95, 0.3, Q}, {0.92, 2.4, Q}, 0.04, 0.04);
				B.Bar({0.95, 0.3, Q}, {-0.92, 2.4, Q}, 0.04, 0.04);
				B.Bar({Q, 0.3, -0.95}, {Q, 2.4, 0.92}, 0.04, 0.04);
				B.Bar({Q, 0.3, 0.95}, {Q, 2.4, -0.92}, 0.04, 0.04);
			}
		}
		B.Box(-1.25, 2.55, -1.25, 1.25, 2.72, 1.25);
		B.Use(Skin::RawWood, {0.12f, 0.082f, 0.052f}, 0.85, 0.5);
		B.Drum(0, 0, 2.72, 5.3, 1.32, 1.22, N, false);
		if (Lod == 0) for (int32_t I = 0; I < N; ++I)
		{
			const double T = 2 * Pi * I / N;
			B.Use(Skin::RawWood, {0.075f, 0.052f, 0.034f}, 0.9);
			B.Bar({std::cos(T) * 1.325, 2.74, std::sin(T) * 1.325}, {std::cos(T) * 1.225, 5.28, std::sin(T) * 1.225}, 0.02, 0.02);
		}
		B.Use(Skin::Metal, Rusty, 0.8);
		if (Lod < 2) for (const double Y : {2.95, 3.4, 3.9, 4.45, 5.0}) { const double R = 1.335 - 0.1 * (Y - 2.72) / 2.58; B.Drum(0, 0, Y, Y + 0.05, R, R, N, false); }
		B.Use(Skin::Metal, {0.10f, 0.095f, 0.085f}, 0.8);
		B.Drum(0, 0, 5.28, 6.15, 1.42, 0.05, N, false);
	}

	void RoofHut(Brush& B, int32_t Lod)
	{
		B.Use(Skin::Brick, {0.17f, 0.065f, 0.042f}, 0.7, 0.5);
		B.Box(-1.7, 0, -1.5, 1.7, 2.5, 1.5, All & ~static_cast<uint32_t>(Bottom));
		B.Use(Skin::Stone, Cement, 0.7);
		B.Box(-1.85, 2.5, -1.65, 1.85, 2.64, 1.65);
		if (Lod > 1) return;
		B.Use(Skin::Metal, {0.09f, 0.11f, 0.10f}, 0.7);
		B.Box(-0.48, 0.05, 1.49, 0.48, 2.1, 1.53, NoBack);
	}

	void PlantRoom(Brush& B, int32_t Lod)
	{
		// a unit box: 10 m wide, 8 deep, 4 high, scaled per tower
		B.Use(Skin::Concrete, {0.20f, 0.195f, 0.18f}, 0.7, 0.45);
		B.Box(-5, 0, -4, 5, 4, 4, All & ~static_cast<uint32_t>(Bottom));
		B.Use(Skin::Metal, Iron, 0.5);
		if (Lod < 2) B.Box(-5.15, 4, -4.15, 5.15, 4.2, 4.15);
		for (int32_t I = 0; I < 3; ++I)
		{
			const double S = -4.4 + I * 3.0;
			B.Use(Skin::Paint, Black, 0.6);
			for (const double Q : {1.0, -1.0}) B.Quad({S, 0.9, 4.01 * Q}, {S + 2.7, 0.9, 4.01 * Q}, {S + 2.7, 3.4, 4.01 * Q}, {S, 3.4, 4.01 * Q}, {0, 0, Q});
			B.Use(Skin::Metal, Steel, 0.6);
			if (Lod < 1) for (const double Q : {1.0, -1.0}) for (int32_t K = 0; K < 10; ++K) B.Quad({S, 0.95 + K * 0.245, 4.02 * Q}, {S + 2.7, 0.95 + K * 0.245, 4.02 * Q}, {S + 2.7, 1.1 + K * 0.245, 4.12 * Q}, {S, 1.1 + K * 0.245, 4.12 * Q}, {0, -0.3, Q});
		}
	}

	void Mast(Brush& B, int32_t Lod)
	{
		B.Use(Skin::Metal, {0.30f, 0.05f, 0.03f}, 0.4);
		const int32_t N = Lod > 0 ? 4 : 6;
		for (int32_t I = 0; I < 4; ++I)
		{
			B.Use(Skin::Metal, I & 1 ? Rgb{0.36f, 0.35f, 0.33f} : Rgb{0.26f, 0.03f, 0.02f}, 0.5);
			B.Rod({0, I * 3.5, 0}, {0, (I + 1) * 3.5, 0}, 0.2 - I * 0.045, N, true, 0.2 - (I + 1) * 0.042);
		}
		if (Lod > 1) return;
		B.Use(Skin::Metal, Steel, 0.5);
		for (const double Y : {5.0, 8.0, 10.5}) { B.Bar({-0.9, Y, 0}, {0.9, Y, 0}, 0.04, 0.04); B.Bar({0, Y + 0.6, -0.9}, {0, Y + 0.6, 0.9}, 0.04, 0.04); }
	}

	void Dish(Brush& B, int32_t Lod)
	{
		const int32_t N = Lod > 0 ? 8 : 16;
		B.Use(Skin::Metal, Steel, 0.7);
		B.Rod({0, 0, 0}, {0, 1.0, 0}, 0.04, 6);
		B.Use(Skin::Paint, Pale, 0.75);
		B.Rod({0, 1.0, 0.02}, {0, 1.12, 0.16}, 0.06, N, true, 0.45);
		B.Use(Skin::Metal, Steel, 0.7);
		B.Bar({0, 0.75, 0.1}, {0, 1.25, 0.62}, 0.02, 0.02);
	}

	// doors hang on their left edge (S 0) and are 0.86 wide; they look the same from both sides
	void Door(Brush& B, int32_t Lod, int32_t Kind, int32_t Variant)
	{
		static const Rgb Paints[] = {{0.055f, 0.075f, 0.065f}, {0.14f, 0.022f, 0.018f}, {0.03f, 0.05f, 0.09f}, {0.12f, 0.078f, 0.045f}};
		const double W = 0.86, H = DOOR_H - 0.06, T = 0.022;
		const Rgb Tone = Paints[Variant % 4];
		if (Kind == 0)
		{
			B.Use(Skin::Metal, Variant & 1 ? Steel : Iron, 0.55, 0.45);
			B.Box(0, 0.01, -T, 0.09, H, T);
			B.Box(W - 0.09, 0.01, -T, W, H, T);
			B.Box(0.09, 0.01, -T, W - 0.09, 0.28, T);
			B.Box(0.09, H - 0.09, -T, W - 0.09, H, T);
			B.Box(0.09, 1.0, -T, W - 0.09, 1.06, T);
			B.Use(Skin::Spandrel, {0.022f, 0.028f, 0.030f}, 0.5, 0.3, 1.0);
			B.Box(0.09, 0.28, -0.006, W - 0.09, 1.0, 0.006, Front | Back);
			B.Box(0.09, 1.06, -0.006, W - 0.09, H - 0.09, 0.006, Front | Back);
		}
		else
		{
			B.Use(Kind == 1 ? Skin::Paint : Skin::Metal, Tone, 0.7, 0.4, Kind == 1 ? 0.25 : 0.0);
			B.Box(0, 0.01, -T, W, H, T);
			if (Lod == 0) for (const double Q : {1.0, -1.0})
			{
				const Frame Was = B.F;
				if (Q < 0) B.F = Frame{0, 0, -W, 0, 1, -1, 0};
				if (Kind == 1) for (const auto& R : {std::pair<double, double>{0.16, 0.86}, {1.02, H - 0.14}}) for (const double S : {0.1, 0.48}) B.Bevel(S, R.first, T - 0.002, S + 0.28, R.second, T + 0.014, 0.012, NoBack);
				else { B.Bevel(0.12, 1.35, T - 0.002, W - 0.12, H - 0.2, T + 0.01, 0.006, NoBack); B.Box(0.02, 0.02, T, W - 0.02, 0.24, T + 0.004, NoBack); }
				B.F = Was;
			}
		}
		if (Lod > 0) return;
		B.Use(Skin::Metal, Steel, 0.4);
		for (const double Q : {1.0, -1.0})
		{
			if (Kind == 0) { B.Bar({W - 0.14, 0.85, Q * 0.06}, {W - 0.14, 1.25, Q * 0.06}, 0.025, 0.025); for (const double Y : {0.88, 1.22}) B.Bar({W - 0.14, Y, 0}, {W - 0.14, Y, Q * 0.06}, 0.02, 0.02); }
			else B.Drum(W - 0.08, Q * 0.05, 0.97, 1.03, 0.03, 0.03, 8);
		}
	}

	// a 4 m length along S: the stones stand on the pavement side (O < 0), the gutter runs in the road
	void Kerb(Brush& B, int32_t Lod, int32_t Variant)
	{
		Dice D(300u + static_cast<uint32_t>(Variant));
		B.Use(Skin::Stone, {0.20f, 0.195f, 0.185f}, 0.8, 0.45);
		if (Lod > 0) B.Box(-2, -0.1, -0.24, 2, 0.105, 0.0, Front | Top | Left | Right | Back);
		else for (int32_t I = 0; I < 4; ++I)
		{
			const double S = -2 + I, Up = D.Range(-0.012, 0.012), Out = D.Range(-0.015, 0.01);
			if (Variant == 3 && I == 2) { B.Bevel(S + 0.02, -0.1, -0.3, S + 0.6, 0.05, -0.04, 0.03, NoBack | Back); continue; }  // broken away
			B.Bevel(S + 0.006, -0.1, -0.24 + Out, S + 0.994, 0.105 + Up, 0.0 + Out, 0.022, NoBack | Back);
		}
		B.Use(Skin::Paving, {0.115f, 0.112f, 0.105f}, 0.95, 0.9);
		B.Quad({-2, 0.012, 0}, {2, 0.012, 0}, {2, 0.022, 0.42}, {-2, 0.022, 0.42}, {0, 1, 0});
		if (Lod == 0) B.Quad({-2, 0.022, 0.42}, {2, 0.022, 0.42}, {2, -0.02, 0.44}, {-2, -0.02, 0.44}, {0, 0.3, 1});
	}

	void Drain(Brush& B, int32_t Lod)
	{
		B.Use(Skin::Paint, Black, 0.9);
		B.Quad({-0.42, 0.024, 0.02}, {0.42, 0.024, 0.02}, {0.42, 0.024, 0.4}, {-0.42, 0.024, 0.4}, {0, 1, 0});
		B.Use(Skin::Metal, Rusty, 0.7);
		if (Lod == 0) for (int32_t I = 0; I < 11; ++I) B.Box(-0.42 + I * 0.08, 0.02, 0.02, -0.38 + I * 0.08, 0.036, 0.4, Top | Left | Right);
		B.Box(-0.45, 0.02, 0.0, 0.45, 0.038, 0.03, Top | Front | Back);
		B.Box(-0.45, 0.02, 0.38, 0.45, 0.038, 0.42, Top | Front | Back);
	}

	void Manhole(Brush& B, int32_t Lod)
	{
		const int32_t N = Lod > 0 ? 10 : 24;
		B.Use(Skin::Metal, {0.06f, 0.055f, 0.05f}, 0.8);
		B.Drum(0, 0, 0.0, 0.018, 0.42, 0.40, N);
		if (Lod > 0) return;
		B.Use(Skin::Metal, {0.10f, 0.092f, 0.082f}, 0.6);
		for (int32_t I = -3; I <= 3; ++I)
		{
			const double R = std::sqrt(0.36 * 0.36 - I * I * 0.0095);
			B.Box(-R, 0.018, I * 0.0975 - 0.015, R, 0.025, I * 0.0975 + 0.015, Top | Front | Back);
		}
	}

	void Cabinet(Brush& B, int32_t Lod)
	{
		// stands in the lamp's own blocked metre, behind the post
		B.Use(Skin::Concrete, Cement, 0.9);
		B.Box(-0.33, 0, -0.38, 0.33, 0.1, -0.09, NoBack | Back);
		B.Use(Skin::Metal, {0.10f, 0.125f, 0.115f}, 0.8, 0.5);
		B.Box(-0.3, 0.1, -0.36, 0.3, 1.12, -0.12);
		if (Lod == 0) { B.Bevel(-0.27, 0.16, -0.13, -0.01, 1.05, -0.1, 0.01, NoBack); B.Bevel(0.01, 0.16, -0.13, 0.27, 1.05, -0.1, 0.01, NoBack); }
	}

	void NewsBox(Brush& B, int32_t Lod, int32_t Variant)
	{
		static const Rgb Tones[] = {{0.022f, 0.05f, 0.14f}, {0.19f, 0.022f, 0.015f}, {0.21f, 0.14f, 0.018f}};
		B.Use(Skin::Paint, Tones[Variant % 3], 0.75, 0.5, 0.3);
		for (const double S : {-0.17, 0.13}) B.Box(S, 0, -0.4, S + 0.04, 0.32, -0.12, NoBack | Back);
		B.Box(-0.2, 0.32, -0.42, 0.2, 1.05, -0.1);
		B.Box(-0.2, 1.05, -0.42, 0.2, 1.14, -0.2);
		if (Lod > 0) return;
		B.Use(Skin::Spandrel, {0.03f, 0.035f, 0.036f}, 0.6, 0.6, 1.0);
		B.Panel(-0.15, 0.62, 0.15, 1.0, -0.095);
	}

	void Sandbags(Brush& B, int32_t Lod)
	{
		Dice D(77);
		for (int32_t Row = 0; Row < 4; ++Row) for (int32_t I = 0; I < 2; ++I)
		{
			const double S = -0.14 + I * 0.28 + (Row & 1 ? 0.06 : -0.04), Tone = D.Range(0.8, 1.15);
			B.Use(Skin::Cloth, {static_cast<float>(0.20 * Tone), static_cast<float>(0.165 * Tone), static_cast<float>(0.105 * Tone)}, 0.7);
			B.Lump(S, D.Range(-0.12, -0.08), Row * 0.13, 0.2, 0.17, 0.18, D.Int(1, 9999), Lod > 0 ? 6 : 10);
		}
	}

	void Bags(Brush& B, int32_t Lod, int32_t Variant)
	{
		// a heap pushed against a wall, nothing further out than 0.42 m
		Dice D(410u + static_cast<uint32_t>(Variant));
		const int32_t Count = 3 + Variant;
		for (int32_t I = 0; I < Count; ++I)
		{
			const bool bUpper = I >= 3;
			Bag(B, (I % 3 - 1) * 0.5 + D.Range(-0.08, 0.08) + (bUpper ? 0.22 : 0.0), D.Range(0.14, 0.2), bUpper ? 0.3 : 0.0, D.Range(0.6, 0.8), 500u + static_cast<uint32_t>(I + Variant * 7), Lod);
		}
	}

	void Pallet(Brush& B, int32_t Lod)
	{
		// leaning on a wall
		B.Use(Skin::RawWood, {0.17f, 0.125f, 0.08f}, 0.75);
		auto Lean = [](double Y, double Off) { return V3{0, Y, 0.31 - Y * 0.19 + Off}; };
		for (int32_t I = 0; I < 7; ++I)
		{
			const V3 A = Lean(0.05 + I * 0.17, 0.09);
			B.Bar({-0.6, A.Y, A.Z}, {0.6, A.Y, A.Z}, 0.022, 0.1);
			if (Lod == 0 && I % 3 == 0) B.Bar({-0.6, A.Y, A.Z - 0.12}, {0.6, A.Y, A.Z - 0.12}, 0.022, 0.1);
		}
		for (const double S : {-0.55, 0.0, 0.55}) { const V3 A = Lean(0, 0.03), C = Lean(1.17, 0.03); B.Bar({S, A.Y, A.Z}, {S, C.Y, C.Z}, 0.045, 0.09); }
	}

	void Rubble(Brush& B, int32_t Lod, int32_t Variant)
	{
		// low enough to step over: nothing above 0.28 m
		Dice D(610u + static_cast<uint32_t>(Variant));
		B.Use(Skin::Gravel, {0.17f, 0.15f, 0.125f}, 0.7);
		B.Lump(0, 0.05, -0.03, 0.85, 0.55, 0.13, 21u + static_cast<uint32_t>(Variant), Lod > 0 ? 7 : 12);
		const int32_t Count = Lod > 1 ? 4 : Lod > 0 ? 12 : 34;
		for (int32_t I = 0; I < Count; ++I)
		{
			const double T = D.Range(0, 2 * Pi), R = std::sqrt(D.Next()), S = std::cos(T) * R * 1.15, O = 0.05 + std::sin(T) * R * 0.75;
			const double Y = std::max(0.02, 0.11 * (1.0 - R * R)), Turn = D.Range(0, Pi);
			const bool bBrick = D.Chance(0.7);
			const float Tone = static_cast<float>(D.Range(0.7, 1.2));
			B.Use(bBrick ? Skin::Stucco : Skin::Concrete, bBrick ? Rgb{0.19f * Tone, 0.075f * Tone, 0.045f * Tone} : Rgb{0.22f * Tone, 0.21f * Tone, 0.19f * Tone}, 0.6);
			const double Long = bBrick ? 0.11 : D.Range(0.06, 0.16);
			B.Bar({S - std::cos(Turn) * Long, Y, O - std::sin(Turn) * Long}, {S + std::cos(Turn) * Long, Y + D.Range(-0.02, 0.05), O + std::sin(Turn) * Long}, 0.1, 0.065);
		}
	}

	void Weeds(Brush& B, int32_t Lod, int32_t Variant)
	{
		Dice D(710u + static_cast<uint32_t>(Variant));
		const int32_t Count = Lod > 1 ? 7 : Lod > 0 ? 18 : 64;
		const double Tall = Variant == 2 ? 0.85 : 0.42;
		for (int32_t I = 0; I < Count; ++I)
		{
			const double T = D.Range(0, 2 * Pi), R = D.Range(0.0, 0.22), H = Tall * D.Range(0.4, 1.0), Fall = H * D.Range(0.25, 0.9), W = Lod > 1 ? 0.03 : Lod > 0 ? 0.012 : 0.0035 + H * 0.0065;
			const double S = std::cos(T) * R, O = std::sin(T) * R, Cs = std::cos(T), Co = std::sin(T);
			const float Tone = static_cast<float>(D.Range(0.6, 1.3));
			B.Use(Skin::Leaf, D.Chance(0.35) ? Rgb{0.17f * Tone, 0.125f * Tone, 0.045f * Tone} : Rgb{0.055f * Tone, 0.095f * Tone, 0.022f * Tone}, 0.3, 0.05);
			const V3 A0{S - Co * W, 0, O + Cs * W}, A1{S + Co * W, 0, O - Cs * W};
			const V3 M0{S + Cs * Fall * 0.35 - Co * W * 0.8, H * 0.7, O + Co * Fall * 0.35 + Cs * W * 0.8}, M1{S + Cs * Fall * 0.35 + Co * W * 0.8, H * 0.7, O + Co * Fall * 0.35 - Cs * W * 0.8};
			const V3 Tip{S + Cs * Fall, H * D.Range(0.8, 1.0), O + Co * Fall};
			for (const double Up : {1.0, -1.0})
			{
				B.Quad(A0, A1, M1, M0, {-Cs * Up, 0.4 * Up, -Co * Up});
				B.Tri(M0, M1, Tip, {-Cs * Up, 0.8 * Up, -Co * Up});
			}
		}
	}

	void Papers(Brush& B, int32_t Lod, int32_t Variant)
	{
		Dice D(810u + static_cast<uint32_t>(Variant));
		const int32_t Count = Lod > 0 ? 6 : 16;
		for (int32_t I = 0; I < Count; ++I)
		{
			const double S = D.Range(-1.3, 1.3), O = D.Range(-1.3, 1.3), T = D.Range(0, Pi), W = D.Range(0.05, 0.13), L = W * D.Range(1.1, 1.5), Curl = D.Range(0.0, 0.05);
			static const Rgb Tones[] = {{0.27f, 0.255f, 0.215f}, {0.22f, 0.195f, 0.145f}, {0.13f, 0.092f, 0.055f}, {0.15f, 0.05f, 0.035f}, {0.24f, 0.235f, 0.215f}};
			B.Use(Skin::Cloth, Tones[D.Int(0, 9) % 5], 0.6);
			const V3 A{std::cos(T), 0, std::sin(T)}, C{-std::sin(T), 0, std::cos(T)};
			auto At = [&](double P, double Q, double Y) { return V3{S + A.X * P + C.X * Q, 0.026 + Y, O + A.Z * P + C.Z * Q}; };
			B.Quad(At(-L, -W, Curl), At(0, -W, 0), At(0, W, 0), At(-L, W, Curl * 0.4), {0, 1, 0});
			B.Quad(At(0, -W, 0), At(L, -W, Curl * 0.7), At(L, W, 0), At(0, W, 0), {0, 1, 0});
		}
	}

	void DeadLeaves(Brush& B, int32_t Lod, int32_t Variant)
	{
		// drifted along a kerb or wall
		Dice D(860u + static_cast<uint32_t>(Variant));
		const int32_t Count = Lod > 0 ? 40 : 150;
		for (int32_t I = 0; I < Count; ++I)
		{
			const double S = D.Range(-1.6, 1.6), O = D.Next() * D.Next() * 0.75, T = D.Range(0, 2 * Pi), R = (Lod > 0 ? 0.07 : 0.038) * D.Range(0.7, 1.4), Y = 0.028 + D.Range(0, 0.03);
			const float Tone = static_cast<float>(D.Range(0.5, 1.4));
			B.Use(Skin::Leaf, {0.115f * Tone, 0.062f * Tone, 0.022f * Tone}, 0.4);
			const double C = std::cos(T) * R, Q = std::sin(T) * R;
			B.Quad({S - C, Y, O - Q}, {S - Q * 0.6, Y + D.Range(0, 0.02), O + C * 0.6}, {S + C, Y + D.Range(0, 0.02), O + Q}, {S + Q * 0.6, Y, O - C * 0.6}, {0, 1, 0});
		}
	}

	void Junk(Brush& B, int32_t Lod, int32_t Variant)
	{
		// things dropped on the way out, all low enough to step over
		Dice D(930u + static_cast<uint32_t>(Variant));
		const int32_t N = Lod > 0 ? 8 : 18;
		if (Variant == 0)  // a tyre on its side
		{
			B.Use(Skin::Rubber, {0.018f, 0.018f, 0.019f}, 0.6);
			B.Drum(0, 0, 0.0, 0.04, 0.27, 0.32, N, false);
			B.Drum(0, 0, 0.04, 0.17, 0.32, 0.32, N, false);
			B.Drum(0, 0, 0.17, 0.21, 0.32, 0.27, N, false);
			B.Drum(0, 0, 0.1, 0.196, 0.265, 0.265, N);
			B.Use(Skin::Paint, Black, 0.7);
			B.Drum(0, 0, 0.19, 0.2, 0.18, 0.18, N);
		}
		else if (Variant == 1)  // an open suitcase and what was in it
		{
			B.Use(Skin::Cloth, {0.10f, 0.042f, 0.022f}, 0.6);
			B.Box(-0.38, 0.0, -0.27, 0.38, 0.15, 0.27);
			B.Bar({-0.38, 0.05, 0.56}, {0.38, 0.05, 0.56}, 0.54, 0.07);
			static const Rgb Cloths[] = {{0.28f, 0.26f, 0.22f}, {0.05f, 0.07f, 0.13f}, {0.17f, 0.03f, 0.03f}, {0.10f, 0.12f, 0.08f}};
			for (int32_t I = 0; I < 6; ++I)
			{
				B.Use(Skin::Cloth, Cloths[I % 4], 0.45);
				B.Lump(D.Range(-0.7, 0.7), D.Range(-0.3, 1.1), 0.0, D.Range(0.14, 0.27), D.Range(0.1, 0.2), D.Range(0.04, 0.09), 940u + static_cast<uint32_t>(I), Lod > 0 ? 5 : 9);
			}
		}
		else if (Variant == 2)  // flattened boxes
		{
			for (int32_t I = 0; I < 4; ++I)
			{
				const double S = D.Range(-0.5, 0.5), O = D.Range(-0.5, 0.5), T = D.Range(0, Pi), W = D.Range(0.25, 0.5), Y = 0.03 + I * 0.018;
				const float Tone = static_cast<float>(D.Range(0.7, 1.1));
				B.Use(Skin::Cloth, {0.23f * Tone, 0.15f * Tone, 0.08f * Tone}, 0.6);
				const double C = std::cos(T) * W, Q = std::sin(T) * W;
				B.Quad({S - C, Y, O - Q}, {S - Q * 0.7, Y + 0.03, O + C * 0.7}, {S + C, Y, O + Q}, {S + Q * 0.7, Y + 0.012, O - C * 0.7}, {0, 1, 0});
			}
		}
		else if (Variant == 3)  // a traffic cone knocked over
		{
			B.Use(Skin::Rubber, {0.33f, 0.07f, 0.012f}, 0.55);
			B.Rod({-0.02, 0.15, 0}, {0.62, 0.05, 0.1}, 0.14, N, true, 0.03);
			B.Use(Skin::Rubber, {0.03f, 0.03f, 0.03f}, 0.6);
			B.Bar({-0.03, 0.005, -0.03}, {-0.05, 0.27, 0.0}, 0.3, 0.03);
			B.Use(Skin::Paint, {0.40f, 0.39f, 0.36f}, 0.6);
			B.Rod({0.2, 0.118, 0.034}, {0.36, 0.093, 0.06}, 0.108, N, false, 0.08);
		}
		else if (Variant == 5)  // a shopping basket on its side and tins
		{
			B.Use(Skin::Metal, {0.17f, 0.17f, 0.165f}, 0.6);
			for (int32_t I = 0; I < (Lod > 0 ? 4 : 8); ++I)
			{
				const double S = -0.22 + 0.44 * I / (Lod > 0 ? 3 : 7);
				B.Rod({S, 0.02, -0.15}, {S, 0.02, 0.14}, 0.004, 3);
				B.Rod({S, 0.02, -0.15}, {S, 0.27, -0.13}, 0.004, 3);
				B.Rod({S, 0.27, -0.13}, {S, 0.25, 0.12}, 0.004, 3);
			}
			for (const double Y : {0.02, 0.14, 0.26}) B.Rod({-0.23, Y, -0.15 + Y * 0.08}, {0.23, Y, -0.15 + Y * 0.08}, 0.006, 4);
			for (int32_t I = 0; I < 7; ++I)
			{
				static const Rgb Labels[] = {{0.26f, 0.03f, 0.02f}, {0.05f, 0.11f, 0.05f}, {0.30f, 0.22f, 0.06f}, {0.22f, 0.22f, 0.21f}};
				B.Use(Skin::Paint, Labels[I % 4], 0.5, 0.5, 0.3);
				const double S = D.Range(-0.7, 0.7), O = D.Range(0.15, 0.8), T = D.Range(0, Pi);
				B.Rod({S, 0.037, O}, {S + std::cos(T) * 0.11, 0.037, O + std::sin(T) * 0.11}, 0.037, Lod > 0 ? 5 : 10, true);
			}
		}
		else if (Variant == 6)  // bottles, one of them broken
		{
			for (int32_t I = 0; I < 6; ++I)
			{
				B.Use(Skin::Spandrel, I & 1 ? Rgb{0.02f, 0.06f, 0.02f} : Rgb{0.075f, 0.035f, 0.01f}, 0.4, 0.4, 1.0);
				const double S = D.Range(-0.5, 0.5), O = D.Range(-0.4, 0.4), T = D.Range(0, 2 * Pi), C = std::cos(T), Q = std::sin(T);
				B.Rod({S, 0.035, O}, {S + C * 0.17, 0.035, O + Q * 0.17}, 0.035, Lod > 0 ? 5 : 9, true);
				B.Rod({S + C * 0.17, 0.035, O + Q * 0.17}, {S + C * 0.27, 0.035, O + Q * 0.27}, 0.026, Lod > 0 ? 4 : 7, true, 0.013);
			}
			for (int32_t I = 0; I < (Lod > 0 ? 0 : 16); ++I)
			{
				const double S = D.Range(0.1, 0.6), O = D.Range(-0.6, -0.2), R = D.Range(0.012, 0.04);
				B.Tri({S - R, 0.012, O}, {S + R, 0.02, O + R * 0.4}, {S, 0.012, O + R}, {0, 1, 0});
			}
		}
		else if (Variant == 7)  // a television dropped from a window
		{
			B.Use(Skin::Paint, {0.03f, 0.03f, 0.032f}, 0.6, 0.6, 0.2);
			B.Bar({-0.3, 0.13, 0}, {0.3, 0.17, 0.05}, 0.42, 0.24);
			for (int32_t I = 0; I < 9; ++I)
			{
				const double S = D.Range(-0.8, 0.8), O = D.Range(-0.7, 0.7), R = D.Range(0.03, 0.09);
				B.Use(I & 1 ? Skin::Paint : Skin::Spandrel, I & 1 ? Rgb{0.035f, 0.035f, 0.037f} : Rgb{0.02f, 0.03f, 0.03f}, 0.4);
				B.Quad({S - R, 0.02, O}, {S, 0.035, O - R}, {S + R, 0.02, O + R * 0.2}, {S + R * 0.1, 0.03, O + R}, {0, 1, 0});
			}
		}
		else if (Variant == 8)  // clothes trodden into the ground
		{
			static const Rgb Cloths[] = {{0.05f, 0.06f, 0.10f}, {0.23f, 0.21f, 0.18f}, {0.12f, 0.03f, 0.028f}, {0.08f, 0.09f, 0.055f}, {0.16f, 0.12f, 0.08f}};
			for (int32_t I = 0; I < 6; ++I)
			{
				B.Use(Skin::Cloth, Cloths[I % 5], 0.7);
				B.Lump(D.Range(-0.6, 0.6), D.Range(-0.5, 0.5), 0.0, D.Range(0.16, 0.36), D.Range(0.1, 0.24), D.Range(0.03, 0.08), 980u + static_cast<uint32_t>(I), Lod > 0 ? 5 : 10);
			}
		}
		else  // splintered planks and a sheet of ply
		{
			for (int32_t I = 0; I < 6; ++I)
			{
				const double S = D.Range(-0.5, 0.5), O = D.Range(-0.5, 0.5), T = D.Range(0, Pi), L = D.Range(0.35, 0.95);
				const float Tone = static_cast<float>(D.Range(0.7, 1.2));
				B.Use(Skin::RawWood, {0.16f * Tone, 0.11f * Tone, 0.07f * Tone}, 0.6);
				B.Bar({S - std::cos(T) * L, 0.03 + I * 0.012, O - std::sin(T) * L}, {S + std::cos(T) * L, 0.03 + I * 0.02, O + std::sin(T) * L}, 0.14, 0.025);
			}
		}
	}

	/** what people stood against a wall and left: nothing further out than 0.45 m */
	void Leaning(Brush& B, int32_t Lod, int32_t Variant)
	{
		auto Lean = [](double Y, double Tall, double Foot) { return Foot * (1.0 - Y / Tall) + 0.04; };
		if (Variant == 0)  // a stained mattress
		{
			const float Tone[] = {0.33f, 0.30f, 0.23f};
			B.Use(Skin::Cloth, {Tone[0], Tone[1], Tone[2]}, 0.8, 0.4);
			const double Tall = 1.82, O0 = Lean(0, Tall, 0.24), O1 = Lean(Tall, Tall, 0.24);
			B.Bar({0, 0.0, O0 + 0.07}, {0, Tall, O1 + 0.07}, 0.92, 0.17);
			if (Lod > 0) return;
			B.Use(Skin::Cloth, {0.20f, 0.12f, 0.06f}, 0.7);
			B.Bar({0.12, 0.55, Lean(0.55, Tall, 0.24) + 0.159}, {0.16, 1.0, Lean(1.0, Tall, 0.24) + 0.159}, 0.36, 0.004);
			B.Use(Skin::Paint, {0.12f, 0.13f, 0.18f}, 0.5);
			for (const double S : {-0.3, 0.0, 0.3}) B.Bar({S, 0.03, O0 + 0.157}, {S, Tall - 0.03, O1 + 0.157}, 0.012, 0.004);
			return;
		}
		if (Variant == 1)  // a bicycle nobody unchained
		{
			const int32_t N = Lod > 1 ? 6 : Lod > 0 ? 9 : 16;
			const double R = 0.33, O = 0.2;
			auto Ring = [&](double S, double Radius, double Thick)
			{
				for (int32_t I = 0; I < N; ++I)
				{
					const double A = 2 * Pi * I / N, C = 2 * Pi * (I + 1) / N;
					B.Rod({S + std::cos(A) * Radius, R + std::sin(A) * Radius, O}, {S + std::cos(C) * Radius, R + std::sin(C) * Radius, O}, Thick, Lod > 0 ? 3 : 5);
				}
			};
			B.Use(Skin::Rubber, {0.018f, 0.018f, 0.018f}, 0.6);
			Ring(-0.52, R - 0.02, 0.022);
			Ring(0.52, R - 0.02, 0.022);
			B.Use(Skin::Metal, {0.20f, 0.20f, 0.19f}, 0.7, 0.7, 0.4);
			if (Lod == 0) for (const double S : {-0.52, 0.52}) for (int32_t I = 0; I < 8; ++I) B.Rod({S, R, O}, {S + std::cos(Pi * I / 4) * (R - 0.03), R + std::sin(Pi * I / 4) * (R - 0.03), O}, 0.0025, 3);
			B.Use(Skin::Paint, {0.03f, 0.09f, 0.10f}, 0.6, 0.6, 0.3);
			const V3 Crank{-0.08, 0.29, O}, Seat{-0.2, 0.78, O}, Head{0.36, 0.80, O}, Rear{-0.52, R, O}, Fore{0.52, R, O};
			const std::pair<V3, V3> Tubes[] = {{Crank, Seat}, {Seat, Head}, {Crank, Head}, {Crank, Rear}, {Rear, Seat}, {Head, Fore}};
			for (const std::pair<V3, V3>& Tube : Tubes) B.Rod(Tube.first, Tube.second, 0.017, Lod > 0 ? 3 : 6);
			B.Rod(Head, {0.33, 0.96, O}, 0.013, 4);
			B.Use(Skin::Rubber, {0.02f, 0.02f, 0.02f}, 0.5);
			B.Rod({0.33, 0.96, O - 0.1}, {0.33, 0.97, O + 0.22}, 0.014, 5, true);
			B.Box(-0.34, 0.86, O - 0.06, -0.1, 0.91, O + 0.06);
			B.Rod(Seat, {-0.23, 0.87, O}, 0.013, 4);
			return;
		}
		if (Variant == 2)  // a door taken off its hinges, and a sheet of ply in front of it
		{
			B.Use(Skin::Boards, {0.12f, 0.17f, 0.16f}, 0.7, 0.4);
			B.Bar({-0.1, 0, 0.27}, {-0.1, 2.0, 0.05}, 0.84, 0.045);
			if (Lod < 2) for (const double Y : {0.25, 1.15}) for (const double S : {-0.31, 0.11}) B.Bar({S, Y, 0.27 - Y * 0.11 + 0.026}, {S, Y + 0.6, 0.27 - (Y + 0.6) * 0.11 + 0.026}, 0.27, 0.012);
			B.Use(Skin::RawWood, {0.25f, 0.165f, 0.085f}, 0.65);
			B.Bar({0.34, 0, 0.4}, {0.40, 1.2, 0.17}, 0.8, 0.018);
			return;
		}
		// planks, a ladder and a length of pipe
		Dice D(77);
		for (int32_t I = 0; I < 5; ++I)
		{
			const float Tone = static_cast<float>(D.Range(0.7, 1.2));
			const double S = -0.5 + I * 0.17, Tall = D.Range(1.5, 2.3);
			B.Use(Skin::RawWood, {0.17f * Tone, 0.12f * Tone, 0.075f * Tone}, 0.6);
			B.Bar({S, 0, D.Range(0.22, 0.34)}, {S + D.Range(-0.12, 0.12), Tall, 0.05}, 0.15, 0.03);
		}
		B.Use(Skin::Metal, {0.17f, 0.17f, 0.165f}, 0.65);
		for (const double S : {0.36, 0.72}) B.Bar({S, 0, 0.4}, {S, 2.3, 0.06}, 0.03, 0.06);
		if (Lod < 2) for (int32_t I = 1; I < 8; ++I) B.Rod({0.36, I * 0.28, 0.4 - I * 0.28 * 0.148}, {0.72, I * 0.28, 0.4 - I * 0.28 * 0.148}, 0.014, 4);
	}

	/** a hoarding on a steel frame, for low roofs; 6 m wide, faces +X. Every picture and word on it is ours */
	void Billboard(Brush& B, int32_t Lod, int32_t Variant)
	{
		const double W = 3.0, Y0 = 1.1, Y1 = 3.9;
		B.Use(Skin::Metal, {0.05f, 0.05f, 0.048f}, 0.7);
		for (const double S : {-2.4, -0.8, 0.8, 2.4})
		{
			B.Bar({S, 0, -0.12}, {S, Y1, -0.12}, 0.1, 0.1);
			if (Lod < 2) B.Bar({S, 0, -1.5}, {S, Y0 + 1.6, -0.14}, 0.07, 0.07);
		}
		if (Lod < 2) for (const double Y : {Y0 - 0.12, Y1 + 0.02}) B.Box(-W - 0.08, Y, -0.1, W + 0.08, Y + 0.1, 0.06);
		struct Ad { const char *Top, *Low; Rgb Sky, Ground, Ink; };
		static const Ad Ads[] = {
			{"FLY AWAY", "HARBOR AIR", {0.10f, 0.22f, 0.34f}, {0.30f, 0.33f, 0.33f}, {0.44f, 0.43f, 0.39f}},
			{"DRINK COLD", "RIVER COLA", {0.24f, 0.022f, 0.018f}, {0.17f, 0.015f, 0.014f}, {0.43f, 0.40f, 0.34f}},
			{"HOMES FROM", "LAKESIDE", {0.36f, 0.27f, 0.12f}, {0.06f, 0.14f, 0.06f}, {0.05f, 0.045f, 0.04f}},
			{"STAY INSIDE", "WAIT FOR HELP", {0.38f, 0.36f, 0.30f}, {0.38f, 0.36f, 0.30f}, {0.22f, 0.02f, 0.016f}},
			{"NEED A LAWYER?", "CALL MARCH & SON", {0.02f, 0.035f, 0.07f}, {0.03f, 0.05f, 0.10f}, {0.38f, 0.28f, 0.07f}},
			{"NIGHT RADIO", "ALL NIGHT", {0.035f, 0.02f, 0.06f}, {0.11f, 0.03f, 0.08f}, {0.12f, 0.33f, 0.36f}}};
		const Ad& A = Ads[Variant % 6];
		// pasted in sheets: some hang off, and the boards show
		Dice D(1200u + static_cast<uint32_t>(Variant));
		const double Low = Y0 + (Y1 - Y0) * 0.36;
		for (int32_t I = 0; I < 6; ++I) for (int32_t J = 0; J < 2; ++J)
		{
			const double S0 = -W + I, S1 = S0 + 1.0, Q0 = J ? Low : Y0, Q1 = J ? Y1 : Low;
			const bool bGone = Lod < 2 && D.Chance(0.12);
			if (bGone) B.Use(Skin::RawWood, {0.12f, 0.09f, 0.06f}, 0.7);
			else B.Use(Skin::Paint, J ? A.Sky : A.Ground, 0.45);
			B.Panel(S0, Q0, S1, Q1, 0.0);
			if (!bGone || Lod > 0) continue;
			B.Use(Skin::Cloth, J ? A.Sky : A.Ground, 0.6);  // the sheet, peeled over
			B.Quad({S0, Q0 + 0.5, 0.01}, {S1, Q0 + 0.35, 0.01}, {S1 - 0.1, Q0 - 0.1, 0.2}, {S0 + 0.05, Q0 + 0.05, 0.26}, {0, 0, 1});
		}
		B.Use(Skin::Boards, {0.10f, 0.08f, 0.06f}, 0.6);
		B.PanelIn(-W, Y0, W, Y1, -0.02);
		if (Lod > 1) return;
		B.Use(Skin::Paint, A.Ink, 0.4, 0.4, 0.1);
		const char* const Words[2] = {A.Low, A.Top};
		for (int32_t J = 0; J < 2; ++J)
		{
			double Tall = J ? 0.78 : 0.42;
			const double Wide = Brush::TextWidth(Words[J], Tall), Room = 5.4;
			if (Wide > Room) Tall *= Room / Wide;
			B.Text(Words[J], -Brush::TextWidth(Words[J], Tall) * 0.5, J ? Low + (Y1 - Low - Tall) * 0.5 : Y0 + (Low - Y0 - Tall) * 0.5, 0.008, 0.008, Tall, Tall * 0.18, false);
		}
		B.Use(Skin::Metal, {0.05f, 0.05f, 0.048f}, 0.6);
		if (Lod == 0) for (const double S : {-1.8, 0.0, 1.8}) { B.Rod({S, Y0 - 0.05, 0}, {S, Y0 - 0.2, 0.8}, 0.02, 5); B.Box(S - 0.18, Y0 - 0.28, 0.74, S + 0.18, Y0 - 0.16, 0.94); }
	}

	/** the glass room on a control tower, with its walkway, aerials and radar */
	void TowerCab(Brush& B, int32_t Lod)
	{
		constexpr int32_t Sides = 8;
		auto Ring = [](double R, double Y, int32_t I) { const double A = Pi * (2 * I + 1) / Sides; return V3{std::cos(A) * R, Y, std::sin(A) * R}; };
		auto Band = [&](double R0, double Y0, double R1, double Y1, double Up)
		{
			for (int32_t I = 0; I < Sides; ++I)
			{
				const double A = 2 * Pi * (I + 1) / Sides;
				B.Quad(Ring(R0, Y0, I), Ring(R0, Y0, I + 1), Ring(R1, Y1, I + 1), Ring(R1, Y1, I), {std::cos(A), Up, std::sin(A)});
			}
		};
		B.Use(Skin::Stucco, {0.37f, 0.355f, 0.31f}, 0.7, 0.5);
		Band(3.3, 0, 3.3, 1.3, 0);
		B.Use(Skin::Concrete, Cement, 0.6);
		Band(3.3, 1.3, 4.5, 1.3, -20);
		Band(4.5, 1.3, 4.5, 1.5, 0);
		Band(4.5, 1.5, 3.3, 1.5, 20);
		B.Use(Skin::Stucco, {0.37f, 0.355f, 0.31f}, 0.6, 0.4);
		Band(3.3, 1.5, 3.3, 2.3, 0);
		B.Use(Skin::Spandrel, {0.018f, 0.034f, 0.036f}, 0.55, 0.55, 1.0);
		Band(3.3, 2.3, 3.75, 4.2, -0.2);  // leans out, to keep the sun off the glass
		B.Use(Skin::Paint, {0.26f, 0.05f, 0.015f}, 0.5);
		Band(4.1, 4.2, 4.1, 4.6, 0);
		Band(3.7, 4.2, 4.1, 4.2, -20);
		B.Use(Skin::Gravel, {0.12f, 0.115f, 0.105f}, 0.6);
		for (int32_t I = 0; I < Sides; ++I) B.Tri(Ring(4.1, 4.6, I), Ring(4.1, 4.6, I + 1), {0, 4.75, 0}, {0, 1, 0});
		B.Use(Skin::Metal, Iron, 0.6, 0.5);
		for (int32_t I = 0; I < Sides; ++I)
		{
			B.Bar(Ring(3.31, 2.3, I), Ring(3.77, 4.2, I), 0.09, 0.09);
			if (Lod > 1) continue;
			B.Bar(Ring(4.42, 1.5, I), Ring(4.42, 2.5, I), 0.05, 0.05);
			for (const double Y : {2.0, 2.5}) B.Bar(Ring(4.42, Y, I), Ring(4.42, Y, I + 1), 0.04, 0.04);
			const V3 A = Ring(3.31, 2.3, I), C = Ring(3.31, 2.3, I + 1), D = Ring(3.77, 4.2, I), E = Ring(3.77, 4.2, I + 1);
			if (Lod == 0) B.Bar({(A.X + C.X) * 0.5, 2.3, (A.Z + C.Z) * 0.5}, {(D.X + E.X) * 0.5, 4.2, (D.Z + E.Z) * 0.5}, 0.05, 0.05);
		}
		B.Rod({1.6, 4.6, 0.8}, {1.6, 9.2, 0.8}, 0.045, 5);
		B.Rod({-1.9, 4.6, -1.2}, {-1.9, 7.6, -1.2}, 0.03, 4);
		B.Rod({0, 4.7, 0}, {0, 6.1, 0}, 0.12, 6);
		B.Use(Skin::Metal, {0.28f, 0.27f, 0.24f}, 0.6, 0.5);
		B.Bar({-1.5, 6.3, 0.1}, {1.5, 6.3, 0.1}, 0.28, 0.62);  // the radar's bar, stopped for good
		B.Use(Skin::Spandrel, {0.20f, 0.012f, 0.010f}, 0.3, 0.3, 1.0);
		if (Lod < 2) B.Drum(1.6, 0.8, 9.2, 9.42, 0.1, 0.07, 6);
	}

	/** a brick mill chimney, banded in iron. Its foot is meant to stand inside the roof */
	void Stack(Brush& B, int32_t Lod)
	{
		const int32_t N = Lod == 0 ? 20 : Lod == 1 ? 12 : 7;
		const double Tall = 17.0;
		B.Use(Skin::Stone, {0.21f, 0.20f, 0.175f}, 0.6);
		B.Box(-1.35, -1.0, -1.35, 1.35, 2.6, 1.35, All & ~static_cast<uint32_t>(Bottom));
		B.Use(Skin::Brick, {0.165f, 0.068f, 0.045f}, 0.35, 0.95);
		B.Drum(0, 0, 2.6, Tall, 1.15, 0.78, N, false);
		B.Use(Skin::Brick, {0.115f, 0.052f, 0.040f}, 0.95);
		B.Drum(0, 0, Tall, Tall + 0.35, 0.78, 0.98, N, false);
		B.Drum(0, 0, Tall + 0.35, Tall + 1.0, 0.98, 0.94, N, false);
		B.Use(Skin::Paint, Black, 0.9);
		B.Drum(0, 0, Tall + 0.6, Tall + 0.98, 0.93, 0.93, N);
		if (Lod > 1) return;
		B.Use(Skin::Metal, Rusty, 0.8);
		for (double Y = 4.5; Y < Tall - 1.0; Y += 2.7)
		{
			const double R = 1.15 - 0.37 * (Y - 2.6) / (Tall - 2.6) + 0.02;
			B.Drum(0, 0, Y, Y + 0.12, R, R, N, false);
		}
		if (Lod == 0) for (double Y = 3.0; Y < Tall; Y += 0.42) B.Box(-0.2, Y, 0.72, 0.2, Y + 0.035, 1.28 - 0.37 * (Y - 2.6) / (Tall - 2.6));  // rungs
	}

	void Windsock(Brush& B, int32_t Lod)
	{
		B.Use(Skin::Metal, {0.30f, 0.29f, 0.26f}, 0.6);
		B.Rod({0, -0.6, 0}, {0, 4.6, 0}, 0.05, Lod > 0 ? 4 : 7, true);
		const int32_t N = Lod > 0 ? 5 : 10;
		// hangs half down: what wind there is never fills it
		const V3 Rings[] = {{0.12, 4.45, 0}, {0.72, 4.36, 0.04}, {1.25, 4.12, 0.09}, {1.70, 3.72, 0.13}, {2.0, 3.25, 0.15}};
		const double Wide[] = {0.26, 0.23, 0.20, 0.17, 0.13};
		for (int32_t I = 0; I < 4; ++I)
		{
			B.Use(Skin::Cloth, I & 1 ? Rgb{0.38f, 0.36f, 0.31f} : Rgb{0.36f, 0.085f, 0.015f}, 0.55);
			B.Rod(Rings[I], Rings[I + 1], Wide[I], N, false, Wide[I + 1]);
		}
	}

	/** where the stone went in: a steel bin on legs, and the belt that fed it. Its feet stand in the roof */
	void Hopper(Brush& B, int32_t Lod)
	{
		B.Use(Skin::Metal, Rusty, 0.8, 0.6);
		for (const double S : {-1.5, 1.5}) for (const double O : {-1.5, 1.5}) B.Bar({S, -1.0, O}, {S, 3.2, O}, 0.18, 0.18);
		if (Lod < 2) for (const double O : {-1.5, 1.5}) { B.Bar({-1.5, 0.4, O}, {1.5, 3.0, O}, 0.09, 0.09); B.Bar({1.5, 0.4, O}, {-1.5, 3.0, O}, 0.09, 0.09); }
		B.Use(Skin::Ribbed, {0.155f, 0.110f, 0.070f}, 0.85, 0.5);
		B.Box(-1.75, 3.2, -1.75, 1.75, 5.2, 1.75, Front | Back | Left | Right);
		const double Q = 1.75, R = 0.5;
		B.Quad({-Q, 3.2, Q}, {Q, 3.2, Q}, {R, 1.7, R}, {-R, 1.7, R}, {0, -0.6, 1});
		B.Quad({-Q, 3.2, -Q}, {Q, 3.2, -Q}, {R, 1.7, -R}, {-R, 1.7, -R}, {0, -0.6, -1});
		B.Quad({Q, 3.2, -Q}, {Q, 3.2, Q}, {R, 1.7, R}, {R, 1.7, -R}, {1, -0.6, 0});
		B.Quad({-Q, 3.2, -Q}, {-Q, 3.2, Q}, {-R, 1.7, R}, {-R, 1.7, -R}, {-1, -0.6, 0});
		B.Use(Skin::Gravel, {0.20f, 0.19f, 0.17f}, 0.5);
		B.Lump(0, 0, 4.8, 1.7, 1.7, 0.8, 77u, Lod > 0 ? 6 : 12);
		// the belt climbs along S from the far end of the roof
		B.Use(Skin::Metal, {0.10f, 0.095f, 0.085f}, 0.75);
		const V3 Foot{-9.0, -0.4, 0}, Head{-0.6, 6.2, 0};
		for (const double O : {-0.5, 0.5}) B.Bar({Foot.X, Foot.Y, O}, {Head.X, Head.Y, O}, 0.08, 0.3);
		B.Use(Skin::Rubber, {0.022f, 0.022f, 0.022f}, 0.7);
		B.Bar({Foot.X, Foot.Y + 0.12, 0}, {Head.X, Head.Y + 0.12, 0}, 0.9, 0.05);
		B.Use(Skin::Metal, Rusty, 0.8);
		for (const double T : {0.3, 0.62}) for (const double O : {-0.5, 0.5}) B.Bar({Foot.X + (Head.X - Foot.X) * T, -1.0, O}, {Foot.X + (Head.X - Foot.X) * T, Foot.Y + (Head.Y - Foot.Y) * T, O}, 0.1, 0.1);
	}

	/** a metre of palisade: split trunks set side by side, sharpened, lashed to two rails */
	void FenceLog(Brush& B, int32_t Lod, int32_t Variant)
	{
		Dice D(1300u + static_cast<uint32_t>(Variant));
		constexpr int32_t Count = 5;
		const int32_t N = Lod == 0 ? 8 : Lod == 1 ? 5 : 3;
		for (int32_t I = 0; I < Count; ++I)
		{
			const double S = -0.4 + I * 0.2, Tall = 2.42 + D.Range(-0.12, 0.2), R = 0.1 + D.Range(-0.006, 0.012), Lean = D.Range(-0.02, 0.02);
			const float Tone = static_cast<float>(D.Range(0.7, 1.15));
			B.Use(Skin::RawWood, {0.135f * Tone, 0.092f * Tone, 0.058f * Tone}, 0.8, 0.35);
			B.Rod({S, -0.4, 0}, {S + Lean, Tall, 0}, R, N, false);
			B.Use(Skin::RawWood, {0.25f * Tone, 0.185f * Tone, 0.115f * Tone}, 0.35);
			B.Drum(S + Lean, 0, Tall, Tall + 0.24, R, 0.012, N, false);
		}
		if (Lod > 1) return;
		B.Use(Skin::RawWood, {0.12f, 0.085f, 0.055f}, 0.6);
		for (const double Y : {0.7, 1.9}) B.Rod({-0.5, Y, -0.14}, {0.5, Y, -0.14}, 0.05, Lod == 0 ? 6 : 4);
		B.Use(Skin::Cloth, {0.22f, 0.18f, 0.12f}, 0.6);
		if (Lod == 0) for (const double Y : {0.7, 1.9}) for (const double S : {-0.2, 0.2}) B.Box(S - 0.03, Y - 0.07, -0.21, S + 0.03, Y + 0.07, 0.115, All & ~Bottom);
	}

	/** a metre of cast slab with wire over it */
	void FenceConcrete(Brush& B, int32_t Lod, int32_t Variant)
	{
		B.Use(Skin::Concrete, {0.245f, 0.240f, 0.220f}, 0.95, 0.5);
		B.Box(-0.5, -0.4, -0.08, 0.5, 2.2, 0.08, Front | Back | Top);
		if (Variant == 0)  // the post between two slabs
		{
			B.Use(Skin::Concrete, {0.215f, 0.210f, 0.195f}, 0.9, 0.5);
			B.Box(-0.11, -0.4, -0.13, 0.11, 2.32, 0.13, Front | Back | Left | Right | Top);
			B.Use(Skin::Metal, Rusty, 0.7);
			if (Lod < 2) B.Bar({0, 2.3, 0}, {0, 2.72, 0.26}, 0.04, 0.04);
		}
		if (Lod > 1) return;
		if (Variant == 2 && Lod == 0)  // cracked, with the rods showing
		{
			B.Use(Skin::Paint, {0.03f, 0.028f, 0.025f}, 0.9);
			B.Quad({-0.3, 1.5, 0.083}, {-0.12, 1.42, 0.083}, {0.24, 0.62, 0.083}, {0.21, 0.6, 0.083}, {0, 0, 1});
			B.Use(Skin::Metal, Rusty, 0.8);
			for (const double S : {-0.22, -0.13}) B.Rod({S, 1.25, 0.09}, {S, 1.62, 0.09}, 0.008, 4);
		}
		B.Use(Skin::Metal, {0.12f, 0.115f, 0.105f}, 0.6);
		for (int32_t K = 0; K < 3; ++K)
		{
			const double Y = 2.42 + K * 0.14, O = 0.085 * K + 0.06;
			B.Rod({-0.5, Y, O}, {0.5, Y - 0.01, O}, 0.006, 3);
			if (Lod == 0) for (double S = -0.42; S < 0.5; S += 0.21) B.Bar({S - 0.02, Y - 0.025, O - 0.02}, {S + 0.02, Y + 0.025, O + 0.02}, 0.005, 0.005);
		}
	}

	/** a metre of whatever they could find: sheets, doors, a car's bonnet, pallets, wired to posts */
	void FenceScrap(Brush& B, int32_t Lod, int32_t Variant)
	{
		Dice D(1400u + static_cast<uint32_t>(Variant));
		B.Use(Skin::Metal, Rusty, 0.8);
		B.Rod({-0.5, -0.4, -0.08}, {-0.5, 2.55, -0.08}, 0.04, Lod == 0 ? 7 : 4, true);
		const double Top0 = D.Range(2.0, 2.55), Lean = D.Range(-0.03, 0.03);
		static const Rgb Tones[] = {{0.095f, 0.050f, 0.032f}, {0.120f, 0.120f, 0.112f}, {0.045f, 0.060f, 0.070f}, {0.100f, 0.085f, 0.050f}, {0.080f, 0.032f, 0.026f}, {0.065f, 0.070f, 0.050f}};
		if (Variant == 2)  // a house's door, on its hinges' side
		{
			B.Use(Skin::Boards, {0.16f, 0.19f, 0.17f}, 0.75, 0.4);
			B.Box(-0.47, 0.05, -0.03, 0.42, 2.1, 0.03);
			if (Lod == 0) for (const double Y : {0.25, 1.2}) for (const double S : {-0.36, 0.02}) B.Box(S, Y, 0.03, S + 0.3, Y + 0.65, 0.045, NoBack);
		}
		else if (Variant == 4)  // pallets, one on the other
		{
			B.Use(Skin::RawWood, {0.17f, 0.125f, 0.08f}, 0.7);
			for (int32_t I = 0; I < 14; ++I) if (Lod < 2 || I % 2 == 0) B.Box(-0.5, 0.05 + I * 0.17, 0.02, 0.5, 0.05 + I * 0.17 + (Lod > 1 ? 0.2 : 0.1), 0.045);
			for (const double S : {-0.42, 0.0, 0.42}) B.Box(S - 0.03, 0.0, -0.06, S + 0.03, 2.42, 0.02, NoBack | Back);
		}
		else  // roofing sheets, two lapped
		{
			B.Use(Skin::Ribbed, Tones[Variant % 6], 0.9, 0.5);
			B.Bar({-0.24 + Lean, -0.2, 0.0}, {-0.24 - Lean, Top0, 0.0}, 0.56, 0.02);
			B.Use(Skin::Ribbed, Tones[(Variant + 2) % 6], 0.85, 0.5);
			B.Bar({0.25 - Lean, -0.2, 0.03}, {0.25 + Lean, Top0 - D.Range(0.05, 0.4), 0.03}, 0.54, 0.02);
		}
		if (Lod > 1) return;
		if (Variant == 1 || Variant == 3)  // a bonnet bolted over the gap
		{
			B.Use(Skin::Paint, Variant == 1 ? Rgb{0.21f, 0.045f, 0.030f} : Rgb{0.05f, 0.10f, 0.14f}, 0.7, 0.5, 0.4);
			B.Bar({0.0, 0.75, 0.075}, {0.03, 1.75, 0.075}, 0.92, 0.04);
		}
		B.Use(Skin::RawWood, {0.15f, 0.105f, 0.065f}, 0.6);
		B.Bar({-0.5, 1.9, -0.07}, {0.5, 1.86, -0.07}, 0.04, 0.11);
		B.Use(Skin::Metal, {0.12f, 0.115f, 0.105f}, 0.6);
		if (Lod == 0) for (const double Y : {2.62, 2.74}) B.Rod({-0.5, Y, -0.05}, {0.5, Y + 0.02, -0.02}, 0.006, 3);
	}

	// from one front to the one across the street, 17.7 m; origin on the first wall at the height it is tied
	constexpr double Across = 17.68;
	double Sag(double T, double Deep) { return -4.0 * Deep * T * (1.0 - T); }
	void Cable(Brush& B, int32_t Lod, int32_t Variant)
	{
		const int32_t N = Lod > 0 ? 8 : 22;
		B.Use(Skin::Rubber, Black, 0.3);
		for (int32_t L = 0; L < (Variant == 0 ? 3 : 1); ++L)
		{
			const double Deep = 0.7 + L * 0.28, S = L * 0.35;
			for (int32_t I = 0; I < N; ++I)
			{
				const double T0 = static_cast<double>(I) / N, T1 = static_cast<double>(I + 1) / N;
				B.Rod({S, Sag(T0, Deep), T0 * Across}, {S, Sag(T1, Deep), T1 * Across}, 0.012, 4);
			}
		}
		if (Variant == 0 || Lod > 1) return;
		static const Rgb Cloths[] = {{0.30f, 0.28f, 0.24f}, {0.15f, 0.03f, 0.025f}, {0.05f, 0.07f, 0.12f}, {0.20f, 0.17f, 0.11f}, {0.08f, 0.10f, 0.07f}};
		Dice D(45);
		for (double O = 2.0; O < Across - 2.0; O += D.Range(0.7, 1.7))  // washing nobody took in
		{
			const double W = D.Range(0.4, 0.8), Tall = D.Range(0.5, 1.0), Y = Sag(O / Across, 0.7), Y2 = Sag((O + W) / Across, 0.7), Blow = D.Range(-0.12, 0.12);
			B.Use(Skin::Cloth, Cloths[D.Int(0, 4)], 0.6);
			for (const double Q : {1.0, -1.0}) B.Quad({0.002 * Q, Y, O}, {0.002 * Q, Y2, O + W}, {Blow, Y2 - Tall, O + W}, {Blow, Y - Tall, O}, {Q, 0, 0});
		}
	}

	void Banner(Brush& B, int32_t Lod, int32_t Variant)
	{
		static const char* const Words[] = {"EVACUATION POINT AHEAD", "QUARANTINE ZONE", "STAY IN YOUR HOMES"};
		B.Use(Skin::Rubber, Black, 0.3);
		const double A = 3.6, C = Across - 3.6, Y1 = -0.35, Y0 = -1.45;
		for (const double Y : {Y1, Y0}) { B.Rod({0, 0, 0}, {0, Y, A}, 0.01, 4); B.Rod({0, 0, Across}, {0, Y, C}, 0.01, 4); }
		B.Use(Skin::Cloth, Variant == 1 ? Rgb{0.27f, 0.17f, 0.02f} : Rgb{0.36f, 0.35f, 0.31f}, 0.55);
		const int32_t N = Lod > 0 ? 4 : 14;
		auto Wave = [](double T) { return 0.09 * std::sin(T * 19.0) + 0.05 * std::sin(T * 41.0); };
		for (int32_t I = 0; I < N; ++I)
		{
			const double T0 = static_cast<double>(I) / N, T1 = static_cast<double>(I + 1) / N, O0 = A + (C - A) * T0, O1 = A + (C - A) * T1;
			if (Lod == 0 && Variant != 2 && I == 11) continue;  // torn
			for (const double Q : {1.0, -1.0}) B.Quad({Wave(T0) * 0.4 + 0.002 * Q, Y0, O0}, {Wave(T1) * 0.4 + 0.002 * Q, Y0, O1}, {Wave(T1) * 0.25 + 0.002 * Q, Y1, O1}, {Wave(T0) * 0.25 + 0.002 * Q, Y1, O0}, {Q, 0, 0});
		}
		if (Lod > 1) return;
		B.Use(Skin::Paint, Variant == 1 ? Black : Rgb{0.22f, 0.02f, 0.014f}, 0.5);
		const Frame Was = B.F;
		for (const double Side : {1.0, -1.0})
		{
			B.F = Side > 0 ? Frame{0, 0, 0, 1, 0, 0, 1} : Frame{0, 0, 0, -1, 0, 0, -1};
			double Tall = 0.62;
			double Wide = Brush::TextWidth(Words[Variant % 3], Tall);
			if (Wide > C - A - 0.6) { Tall *= (C - A - 0.6) / Wide; Wide = C - A - 0.6; }
			const double Mid = Side > 0 ? Across * 0.5 : -Across * 0.5;
			B.Text(Words[Variant % 3], Mid - Wide * 0.5, (Y0 + Y1 - Tall) * 0.5, 0.065, 0.065, Tall, Tall * 0.15, false);
		}
		B.F = Was;
	}

	const PartInfo Table[] = {
		{"Props", "SM_street_lamp", 1, 700, true}, {"Props", "SM_traffic_signal", 4, 700, true}, {"Props", "SM_hydrant", 1, 180, true},
		{"Props", "SM_trash_can", 1, 180, true}, {"Props", "SM_trashbag", 3, 140, true}, {"Props", "SM_road_barrier", 1, 400, true},
		{"Props", "SM_searchlight", 1, 300, true},
		{"Buildings", "SM_fire_escape", 1, 450, true}, {"Buildings", "SM_fire_escape_ladder", 1, 250, true}, {"Buildings", "SM_window_ac", 1, 260, true},
		{"Buildings", "SM_balcony", 3, 700, true}, {"Buildings", "SM_blade_sign", 5, 500, true}, {"Buildings", "SM_meter_box", 2, 120, false}, {"Buildings", "SM_wall_bit", 3, 90, false},
		{"Foliage", "SM_ivy", 3, 350, true},
		{"Buildings", "SM_roof_ac", 2, 450, true}, {"Buildings", "SM_roof_vent", 1, 220, false}, {"Buildings", "SM_water_tank", 1, 1200, true},
		{"Buildings", "SM_roof_hut", 1, 900, true}, {"Buildings", "SM_plant_room", 1, 2500, true}, {"Buildings", "SM_roof_mast", 1, 2500, true},
		{"Buildings", "SM_roof_dish", 1, 220, false},
		{"Buildings", "SM_door_shop", 2, 300, true}, {"Buildings", "SM_door_panel", 4, 300, true}, {"Buildings", "SM_door_steel", 4, 300, true},
		{"Props", "SM_kerb", 4, 260, false}, {"Props", "SM_drain", 1, 70, false}, {"Props", "SM_manhole", 1, 90, false},
		{"Props", "SM_street_cabinet", 1, 200, true}, {"Props", "SM_news_box", 3, 180, true}, {"Props", "SM_sandbags", 1, 200, true},
		{"Props", "SM_bag_heap", 3, 180, true}, {"Props", "SM_pallet", 1, 150, true}, {"Props", "SM_rubble", 3, 160, true},
		{"Foliage", "SM_weeds", 3, 110, false}, {"Props", "SM_papers", 3, 80, false}, {"Foliage", "SM_dead_leaves", 2, 70, false}, {"Props", "SM_street_junk", 9, 130, true},
		{"Props", "SM_leaning_junk", 4, 150, true}, {"Buildings", "SM_billboard", 6, 700, true},
		{"Props", "SM_skid_marks", 3, 90, false}, {"Props", "SM_ground_stain", 4, 80, false}, {"Props", "SM_glass_spill", 2, 35, false}, {"Props", "SM_luggage", 4, 90, true},
		{"Props", "SM_bedding", 3, 80, true}, {"Props", "SM_campfire", 2, 70, true}, {"Props", "SM_canopy", 3, 160, true}, {"Props", "SM_barricade_heap", 3, 160, true},
		{"Props", "SM_graffiti", 16, 90, false}, {"Props", "SM_missing_posters", 4, 60, false}, {"Props", "SM_memorial", 2, 60, true}, {"Props", "SM_covered_bodies", 3, 110, true},
		{"Props", "SM_police_tape", 3, 60, false}, {"Props", "SM_shell_casings", 1, 25, false}, {"Props", "SM_wheelie_bin", 3, 140, true}, {"Props", "SM_payphone", 1, 120, true},
		{"Props", "SM_shop_vending", 2, 150, true}, {"Props", "SM_dropped_goods", 4, 70, false},
		{"Buildings", "SM_control_tower_cab", 1, 1500, true}, {"Buildings", "SM_mill_chimney", 1, 2500, true}, {"Buildings", "SM_roof_windsock", 1, 500, true}, {"Buildings", "SM_quarry_hopper", 1, 1200, true},
		{"Buildings", "SM_fence_log", 3, 600, true}, {"Buildings", "SM_fence_concrete", 3, 600, true}, {"Buildings", "SM_fence_scrap", 6, 600, true},
		{"Props", "SM_street_cable", 2, 300, true}, {"Props", "SM_street_banner", 3, 400, true},
		{"Furniture", "SM_bed_hospital", 3, 45, true}, {"Furniture", "SM_wheelchair", 1, 45, true}, {"Furniture", "SM_cabinet_metal", 3, 45, true},
		{"Furniture", "SM_chair", 3, 45, true}, {"Furniture", "SM_cart", 1, 45, true}, {"Furniture", "SM_shelf_metal", 6, 45, true},
		{"Furniture", "SM_medical_box", 2, 45, false}, {"Furniture", "SM_desk_office", 4, 45, true}, {"Furniture", "SM_cabinet_drawer", 3, 45, true},
		{"Furniture", "SM_shelf_wood", 3, 45, true}, {"Furniture", "SM_table_round", 2, 45, true}, {"Furniture", "SM_crate_wood", 3, 45, true},
		{"Furniture", "SM_box_cardboard", 3, 45, true}, {"Furniture", "SM_barrel", 3, 45, true}, {"Furniture", "SM_bed_frame", 4, 45, true},
		{"Furniture", "SM_nightstand", 2, 45, true}, {"Furniture", "SM_cabinet_wood", 2, 45, true}, {"Furniture", "SM_sofa", 3, 45, true},
		{"Furniture", "SM_table_coffee", 2, 45, true}, {"Furniture", "SM_armchair", 3, 45, true}, {"Furniture", "SM_television", 2, 45, true},
		{"Furniture", "SM_stove", 2, 45, true}, {"Furniture", "SM_table_wood", 2, 45, true}, {"Furniture", "SM_register", 2, 45, true},
		{"Furniture", "SM_crate_plastic", 3, 45, true}, {"Furniture", "SM_crate_military", 2, 45, true}, {"Furniture", "SM_plant_pot", 2, 45, true},
		{"Furniture", "SM_kitchen_unit", 3, 45, true}, {"Furniture", "SM_fridge", 2, 45, true}, {"Furniture", "SM_bathtub", 1, 45, true},
		{"Furniture", "SM_toilet", 1, 45, true}, {"Furniture", "SM_basin", 1, 45, true}, {"Furniture", "SM_rug", 3, 45, false},
		{"Furniture", "SM_picture", 4, 45, false}, {"Furniture", "SM_ceiling_lamp", 3, 45, false}, {"Furniture", "SM_radiator", 1, 45, false},
		{"Furniture", "SM_curtain", 2, 45, true}, {"Furniture", "SM_door_inner", 3, 45, true},
		{"Furniture", "SM_wall_life", 12, 45, false}, {"Furniture", "SM_floor_life", 7, 45, false}, {"Furniture", "SM_wall_heap", 3, 45, true},
	};
	static_assert(sizeof(Table) / sizeof(Table[0]) == static_cast<size_t>(Part::Count));
}

const PartInfo& Info(Part What) { return Table[static_cast<size_t>(What)]; }

Mesh Piece(Part What, int32_t Variant, int32_t Lod)
{
	Brush B;
	switch (What)
	{
	case Part::Lamp: Lamp(B, Lod, false, 0); break;
	case Part::Signal: Lamp(B, Lod, true, Variant); break;
	case Part::Hydrant: Hydrant(B, Lod); break;
	case Part::TrashCan: TrashCan(B, Lod); break;
	case Part::Trashbag: Bag(B, 0, 0, 0, 1.0, 40u + static_cast<uint32_t>(Variant), Lod); break;
	case Part::Barrier: Barrier(B, Lod); break;
	case Part::Searchlight: Searchlight(B, Lod); break;
	case Part::FireEscape: FireEscape(B, Lod); break;
	case Part::EscapeLadder: EscapeLadder(B, Lod); break;
	case Part::WindowAc: WindowAc(B, Lod); break;
	case Part::Balcony: Balcony(B, Lod, Variant); break;
	case Part::BladeSign: BladeSign(B, Lod, Variant); break;
	case Part::MeterBox: MeterBox(B, Lod, Variant); break;
	case Part::WallBit: WallBit(B, Lod, Variant); break;
	case Part::Ivy: Ivy(B, Lod, Variant); break;
	case Part::RoofAc: RoofAc(B, Lod, Variant); break;
	case Part::RoofVent: RoofVent(B, Lod); break;
	case Part::WaterTank: WaterTank(B, Lod); break;
	case Part::RoofHut: RoofHut(B, Lod); break;
	case Part::PlantRoom: PlantRoom(B, Lod); break;
	case Part::Mast: Mast(B, Lod); break;
	case Part::Dish: Dish(B, Lod); break;
	case Part::DoorShop: Door(B, Lod, 0, Variant); break;
	case Part::DoorPanel: Door(B, Lod, 1, Variant); break;
	case Part::DoorSteel: Door(B, Lod, 2, Variant); break;
	case Part::Kerb: Kerb(B, Lod, Variant); break;
	case Part::Drain: Drain(B, Lod); break;
	case Part::Manhole: Manhole(B, Lod); break;
	case Part::Cabinet: Cabinet(B, Lod); break;
	case Part::NewsBox: NewsBox(B, Lod, Variant); break;
	case Part::Sandbags: Sandbags(B, Lod); break;
	case Part::Bags: Bags(B, Lod, Variant); break;
	case Part::Pallet: Pallet(B, Lod); break;
	case Part::Rubble: Rubble(B, Lod, Variant); break;
	case Part::Weeds: Weeds(B, Lod, Variant); break;
	case Part::Papers: Papers(B, Lod, Variant); break;
	case Part::Leaves: DeadLeaves(B, Lod, Variant); break;
	case Part::Junk: Junk(B, Lod, Variant); break;
	case Part::Leaning: Leaning(B, Lod, Variant); break;
	case Part::Billboard: Billboard(B, Lod, Variant); break;
	case Part::TowerCab: TowerCab(B, Lod); break;
	case Part::Stack: Stack(B, Lod); break;
	case Part::Windsock: Windsock(B, Lod); break;
	case Part::Hopper: Hopper(B, Lod); break;
	case Part::FenceLog: FenceLog(B, Lod, Variant); break;
	case Part::FenceConcrete: FenceConcrete(B, Lod, Variant); break;
	case Part::FenceScrap: FenceScrap(B, Lod, Variant); break;
	case Part::Cable: Cable(B, Lod, Variant); break;
	case Part::Banner: Banner(B, Lod, Variant); break;
	default:
		if (StoryPiece(B, What, Variant, Lod) || LifePiece(B, What, Variant, Lod)) break;
		return Furniture(What, Variant, Lod);
	}
	return std::move(B.M);
}

Mesh Pane()
{
	Brush B;
	B.Use(Skin::Paint, {0.02f, 0.03f, 0.035f});
	const double A = -0.5, C = 0.5;
	B.Quad({A, SILL_H, 0}, {C, SILL_H, 0}, {C, WIN_TOP, 0}, {A, WIN_TOP, 0}, {0, 0, 1});
	// U across 0..1 seen from outside, V the height over the floor in metres: the shader finds its room from them
	for (Vert& V : B.M.Verts) { V.U = 0.5f - V.Y / 100.0f; V.V = V.Z / 100.0f; }
	return std::move(B.M);
}

Mesh Shards(int32_t Variant)
{
	Brush B;
	Dice D(1200u + static_cast<uint32_t>(Variant));
	B.Use(Skin::Spandrel, {0.10f, 0.13f, 0.125f}, 0.4, 0.4, 1.0);
	const double A = -0.46, C = 0.46, Y0 = SILL_H + 0.05, Y1 = WIN_TOP - 0.05;
	auto Side = [&](bool bUpright, double From, double To, double At, double Way, double Big)
	{
		for (double T = From; T < To;)
		{
			// mostly a thin jagged edge, and now and then a long tooth
			const double Luck = D.Next(), H = Luck < 0.62 ? D.Range(0.012, 0.045) : Luck < 0.88 ? D.Range(0.05, Big * 0.45) : D.Range(Big * 0.6, Big);
			const double E = std::min(To, T + 0.04 + H * D.Range(0.25, 0.8)), M = T + (E - T) * D.Range(-0.2, 1.2);
			for (const double Q : {1.0, -1.0})
			{
				if (bUpright) B.Tri({At, T, 0}, {At, E, 0}, {At + Way * H, M, 0}, {0, 0, Q});
				else B.Tri({T, At, 0}, {E, At, 0}, {M, At + Way * H, 0}, {0, 0, Q});
			}
			T = E;
		}
	};
	Side(false, A, C, Y0, 1, 0.38);
	Side(false, A, C, Y1, -1, 0.24);
	Side(true, Y0, Y1, A, 1, 0.24);
	Side(true, Y0, Y1, C, -1, 0.24);
	return std::move(B.M);
}
}
