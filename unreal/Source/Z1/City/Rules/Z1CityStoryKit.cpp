// What people left lying, hung up and painted when it all went wrong. Everything on the open ground is low enough to
// step over, everything taller is flat enough to stand against a wall. Placed by Z1CityStory.cpp. Plain C++.
#include "Z1CityKit.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>

namespace z1::city
{
namespace
{
	constexpr double StoryPi = 3.14159265358979;
	constexpr Rgb OldBlood{0.030f, 0.0045f, 0.0032f}, DriedBlood{0.024f, 0.0062f, 0.0044f}, Soot{0.010f, 0.0095f, 0.009f};

	/** an uneven patch lying flat: middle one colour, rim another */
	void Patch(Brush& B, double S, double O, double Y, double Rs, double Ro, uint32_t Seed, int32_t Sides)
	{
		Dice D(Seed);
		std::vector<V3> Rim;
		for (int32_t I = 0; I < Sides; ++I)
		{
			const double T = 2 * StoryPi * I / Sides, R = D.Range(0.72, 1.12);
			Rim.push_back({S + std::cos(T) * Rs * R, Y, O + std::sin(T) * Ro * R});
		}
		for (int32_t I = 0; I < Sides; ++I) B.Tri({S, Y, O}, Rim[I], Rim[(I + 1) % Sides], {0, 1, 0});
	}

	/** rounds off everything shaped since the vertex First: corners that meet share one normal, as cloth and flesh do */
	void Soften(Brush& B, size_t First)
	{
		std::vector<Vert>& Each = B.M.Verts;
		std::map<std::array<int32_t, 3>, V3> Sum;
		auto Key = [](const Vert& Q) { return std::array<int32_t, 3>{static_cast<int32_t>(std::lround(Q.X * 20)), static_cast<int32_t>(std::lround(Q.Y * 20)), static_cast<int32_t>(std::lround(Q.Z * 20))}; };
		for (size_t I = First; I < Each.size(); ++I) { V3& N = Sum[Key(Each[I])]; N.X += Each[I].Nx; N.Y += Each[I].Ny; N.Z += Each[I].Nz; }
		std::vector<V3> Mine(Each.size(), V3{0, 0, 0});
		for (size_t I = First; I < Each.size(); ++I)
		{
			const V3& N = Sum[Key(Each[I])];
			const double L = std::sqrt(N.X * N.X + N.Y * N.Y + N.Z * N.Z);
			if (L > 0.3) Mine[I] = {N.X / L, N.Y / L, N.Z / L};
		}
		// where a triangle would end up looking away from its own corners, they keep what they had
		std::vector<uint8_t> Keep(Each.size(), 0);
		for (size_t T = 0; T + 2 < B.M.Tris.size(); T += 3)
		{
			const size_t C[3] = {static_cast<size_t>(B.M.Tris[T]), static_cast<size_t>(B.M.Tris[T + 1]), static_cast<size_t>(B.M.Tris[T + 2])};
			if (C[0] < First) continue;
			const Vert &P = Each[C[0]], &Q = Each[C[1]], &R = Each[C[2]];
			const V3 E1{Q.X - P.X, Q.Y - P.Y, Q.Z - P.Z}, E2{R.X - P.X, R.Y - P.Y, R.Z - P.Z};
			const V3 N{E1.Z * E2.Y - E1.Y * E2.Z, E1.X * E2.Z - E1.Z * E2.X, E1.Y * E2.X - E1.X * E2.Y};  // wound for Unreal
			const double L = std::max(1e-9, std::sqrt(N.X * N.X + N.Y * N.Y + N.Z * N.Z));
			bool bAway = false;
			for (const size_t I : C) bAway |= Mine[I].X * N.X + Mine[I].Y * N.Y + Mine[I].Z * N.Z < 0.05 * L;
			if (bAway) for (const size_t I : C) Keep[I] = 1;
		}
		for (size_t I = First; I < Each.size(); ++I)
		{
			if (Keep[I]) continue;
			Each[I].Nx = static_cast<float>(Mine[I].X);
			Each[I].Ny = static_cast<float>(Mine[I].Y);
			Each[I].Nz = static_cast<float>(Mine[I].Z);
		}
	}

	/** a flat ribbon through points (S, O) */
	void Ribbon(Brush& B, const std::vector<std::pair<double, double>>& Way, double Wide, double Y)
	{
		for (size_t I = 0; I + 1 < Way.size(); ++I)
		{
			const auto [Sa, Oa] = Way[I];
			const auto [Sb, Ob] = Way[I + 1];
			const double L = std::max(1e-6, std::hypot(Sb - Sa, Ob - Oa)), Ps = -(Ob - Oa) / L * Wide * 0.5, Po = (Sb - Sa) / L * Wide * 0.5;
			B.Quad({Sa + Ps, Y, Oa + Po}, {Sb + Ps, Y, Ob + Po}, {Sb - Ps, Y, Ob - Po}, {Sa - Ps, Y, Oa - Po}, {0, 1, 0});
		}
	}

	/** tyre marks: they run off along +O from under the car's tail */
	void Skid(Brush& B, int32_t Lod, int32_t Variant)
	{
		const int32_t N = Lod == 0 ? 14 : 6;
		const double Long = Variant == 1 ? 7.0 : 10.0, Bend = Variant == 0 ? 1.5 : Variant == 1 ? -3.2 : 0.3;
		B.Use(Skin::Rubber, {0.020f, 0.0195f, 0.019f}, 0.35);
		for (const double Side : {-0.72, 0.72})
		{
			std::vector<std::pair<double, double>> Way;
			for (int32_t I = 0; I <= N; ++I)
			{
				const double T = static_cast<double>(I) / N;
				Way.push_back({Side + Bend * T * T + 0.12 * std::sin(T * 9.0), T * (Side > 0 && Variant == 0 ? Long * 0.86 : Long)});
			}
			Ribbon(B, Way, 0.17, 0.006);
		}
	}

	void Stain(Brush& B, int32_t Lod, int32_t Variant)
	{
		const int32_t N = Lod == 0 ? 18 : 9;
		Dice D(2100u + static_cast<uint32_t>(Variant));
		if (Variant == 0)  // oil
		{
			B.Use(Skin::Rubber, {0.012f, 0.0115f, 0.010f}, 0.2, 0.2, 0.75);
			Patch(B, 0, 0, 0.006, 0.75, 0.55, 2101u, N);
			Patch(B, 0.7, 0.45, 0.007, 0.28, 0.2, 2102u, N / 2);
			if (Lod == 0) for (int32_t I = 0; I < 5; ++I) Patch(B, D.Range(-1.1, 1.2), D.Range(-0.8, 0.9), 0.006, 0.07, 0.06, 2110u + static_cast<uint32_t>(I), 6);
		}
		else if (Variant == 1)  // somebody bled here and was dragged off
		{
			B.Use(Skin::Paint, OldBlood, 0.45, 0.45, 0.25);
			Patch(B, 0, 0, 0.008, 0.33, 0.27, 2121u, N);
			B.Use(Skin::Paint, DriedBlood, 0.65, 0.65, 0.1);
			Patch(B, 0.05, 0.04, 0.007, 0.43, 0.36, 2122u, N);
			for (int32_t K = 0; K < (Lod == 0 ? 15 : 5); ++K)  // smeared by cloth, so in many thin broken streaks
			{
				const double S = D.Range(-0.2, 0.2), From = D.Range(0.05, 1.7), Long = D.Range(0.2, 0.8) * (1.0 - From * 0.3);
				std::vector<std::pair<double, double>> Way;
				for (int32_t I = 0; I <= 3; ++I) { const double O = From + Long * I / 3.0; Way.push_back({S + 0.13 * std::sin(O * 1.6), O}); }
				Ribbon(B, Way, D.Range(0.012, 0.05), 0.006);
			}
		}
		else if (Variant == 2)  // drops leading away, and a hand put down
		{
			B.Use(Skin::Paint, DriedBlood, 0.5, 0.5, 0.15);
			Patch(B, 0, 0, 0.006, 0.26, 0.2, 2131u, N / 2);
			for (int32_t I = 0; I < (Lod == 0 ? 16 : 5); ++I) { const double R = D.Range(0.02, 0.055); Patch(B, 0.25 * std::sin(I * 1.3) + D.Range(-0.1, 0.1), 0.3 + I * 0.23, 0.006, R, R * 1.3, 2140u + static_cast<uint32_t>(I), 5); }
		}
		else  // where something burnt: soot, ash and what did not burn
		{
			B.Use(Skin::Rubber, Soot, 0.15);
			Patch(B, 0, 0, 0.006, 2.9, 1.9, 2151u, N);
			B.Use(Skin::Cloth, {0.075f, 0.072f, 0.068f}, 0.2);
			for (int32_t I = 0; I < (Lod == 0 ? 9 : 3); ++I) Patch(B, D.Range(-2.2, 2.2), D.Range(-1.3, 1.3), 0.009, D.Range(0.15, 0.4), D.Range(0.12, 0.3), 2160u + static_cast<uint32_t>(I), 7);
			B.Use(Skin::Metal, {0.030f, 0.020f, 0.014f}, 0.9);
			if (Lod == 0) for (int32_t I = 0; I < 9; ++I) { const double S = D.Range(-2.6, 2.6), O = D.Range(-1.7, 1.7), A = D.Range(0, 3); B.Bar({S, 0.03, O}, {S + std::cos(A) * 0.4, 0.05, O + std::sin(A) * 0.4}, 0.05, 0.02); }
		}
	}

	/** crumbs of safety glass, thick in the middle */
	void GlassSpill(Brush& B, int32_t Lod, int32_t Variant)
	{
		Dice D(2200u + static_cast<uint32_t>(Variant));
		const int32_t N = Lod == 0 ? 90 : Lod == 1 ? 26 : 8;
		for (int32_t I = 0; I < N; ++I)
		{
			const double A = D.Range(0, 2 * StoryPi), R = 0.75 * D.Next() * D.Range(0.5, 1.0) * (Variant ? 1.25 : 1.0), Big = (Lod == 0 ? 1.0 : 1.7) * D.Range(0.012, 0.045), Spin = D.Range(0, 6.3);
			const double S = std::cos(A) * R, O = std::sin(A) * R * 0.8;
			const float Pale = static_cast<float>(D.Range(0.5, 1.5));
			B.Use(Skin::Spandrel, {0.17f * Pale, 0.21f * Pale, 0.20f * Pale}, 0.2, 0.2, 1.0);
			const double Tip = D.Range(0.004, 0.02);
			B.Tri({S + std::cos(Spin) * Big, 0.006, O + std::sin(Spin) * Big}, {S + std::cos(Spin + 2.2) * Big, 0.006 + Tip, O + std::sin(Spin + 2.2) * Big},
				{S + std::cos(Spin + 4.1) * Big, 0.007, O + std::sin(Spin + 4.1) * Big}, {0, 1, 0});
		}
	}

	/** a shirt or a coat where it fell: a flat heap of folds with its sleeves flung out */
	void Garment(Brush& B, double S, double O, Rgb Tint, uint32_t Seed, int32_t Lod, double Size = 1.0)
	{
		const size_t First = B.M.Verts.size();
		Dice D(Seed);
		B.Use(Skin::Cloth, {Tint.R * 0.62f, Tint.G * 0.62f, Tint.B * 0.62f}, 0.75, 0.55);
		const int32_t N = Lod == 0 ? 18 : 8, Rings = Lod == 0 ? 4 : 2;
		const double Turn = D.Range(0, 6.28), Arm = D.Range(0.7, 1.5), P0 = D.Range(0, 6), P1 = D.Range(0, 6);
		auto At = [&](int32_t R, int32_t I)
		{
			const double A = 2 * StoryPi * I / N, T = static_cast<double>(R) / Rings;
			auto Lobe = [&](double Mid, double Long) { const double Q = std::cos(A - Mid); return Q > 0.86 ? Long * (Q - 0.86) / 0.14 : 0.0; };
			const double Reach = (0.17 + 0.05 * std::sin(2 * A + P0) + 0.035 * std::sin(5 * A + P1) + Lobe(Arm, 0.24) + Lobe(Arm + 2.3, 0.19)) * Size;
			const double X = std::cos(A + Turn) * Reach * T, Z = std::sin(A + Turn) * Reach * T;
			// ridges of folds running across it, dying out towards the hem
			const double Fold = std::fabs(std::sin(X * 24.0 / Size + 1.5 * std::sin(Z * 13.0 / Size + P0) + P1));
			return V3{S + X, R == Rings ? 0.004 : 0.012 + 0.046 * Size * Fold * (1.0 - 0.55 * T), O + Z};
		};
		for (int32_t I = 0; I < N; ++I)
		{
			B.Tri(At(0, 0), At(1, I), At(1, (I + 1) % N), {0, 1, 0});
			for (int32_t R = 1; R < Rings; ++R) B.Quad(At(R, I), At(R, (I + 1) % N), At(R + 1, (I + 1) % N), At(R + 1, I), {0, 1, 0});
		}
		Soften(B, First);
	}

	void Bottle(Brush& B, double S, double O, double Turn, Rgb Tint)
	{
		const double Cs = std::cos(Turn), Cn = std::sin(Turn);
		B.Use(Skin::Spandrel, Tint, 0.4, 0.4, 0.9);
		B.Rod({S, 0.036, O}, {S + Cs * 0.17, 0.036, O + Cn * 0.17}, 0.035, 7, true);
		B.Rod({S + Cs * 0.17, 0.036, O + Cn * 0.17}, {S + Cs * 0.26, 0.034, O + Cn * 0.26}, 0.03, 6, true, 0.012);
	}
	void Tin(Brush& B, double S, double O, bool bUp, Rgb Tint, double Turn = 0)
	{
		B.Use(Skin::Paint, Tint, 0.4, 0.5, 0.35);
		if (bUp) B.Drum(S, O, 0, 0.11, 0.037, 0.037, 8);
		else B.Rod({S, 0.038, O}, {S + std::cos(Turn) * 0.11, 0.038, O + std::sin(Turn) * 0.11}, 0.037, 8, true);
	}
	const Rgb Labels[] = {{0.21f, 0.035f, 0.022f}, {0.23f, 0.17f, 0.045f}, {0.045f, 0.095f, 0.055f}, {0.19f, 0.185f, 0.165f}, {0.04f, 0.07f, 0.13f}};

	void Luggage(Brush& B, int32_t Lod, int32_t Variant)
	{
		static const Rgb Cases[] = {{0.045f, 0.022f, 0.016f}, {0.018f, 0.025f, 0.037f}, {0.062f, 0.045f, 0.027f}, {0.045f, 0.05f, 0.036f}};
		static const Rgb Cloths[] = {{0.17f, 0.16f, 0.14f}, {0.13f, 0.030f, 0.028f}, {0.045f, 0.065f, 0.11f}, {0.17f, 0.12f, 0.055f}, {0.07f, 0.085f, 0.055f}};
		const Rgb Case = Cases[Variant % 4];
		if (Variant < 2)  // a case thrown open
		{
			B.Use(Skin::Cloth, Case, 0.5);
			B.Bevel(-0.36, 0.0, -0.25, 0.36, 0.16, 0.25, 0.03, All);
			B.Bar({0, 0.035, 0.26}, {0, 0.075, 0.74}, 0.70, 0.05);
			B.Use(Skin::Cloth, {0.055f, 0.048f, 0.040f}, 0.6);
			B.Bar({0, 0.063, 0.30}, {0, 0.099, 0.70}, 0.62, 0.006);
			B.Use(Skin::Cloth, Case, 0.5);
			B.Use(Skin::Cloth, {0.075f, 0.068f, 0.058f}, 0.6);
			const size_t First = B.M.Verts.size();
			B.Lump(0, 0, 0.12, 0.30, 0.2, 0.10, 2310u + static_cast<uint32_t>(Variant), Lod == 0 ? 10 : 6);
			Soften(B, First);
			for (int32_t I = 0; I < (Lod == 0 ? 6 : 3); ++I) Garment(B, -0.9 + I * 0.36, (I & 1 ? 0.95 : -0.55) + 0.1 * I, Cloths[(I + Variant) % 5], 2320u + static_cast<uint32_t>(I), Lod);
		}
		else if (Variant == 2)  // a holdall and one pair of shoes
		{
			B.Use(Skin::Cloth, Case, 0.5);
			B.Rod({-0.34, 0.132, 0}, {0.34, 0.132, 0.05}, 0.137, Lod == 0 ? 10 : 6, true);
			B.Use(Skin::Rubber, {0.03f, 0.022f, 0.018f}, 0.5);
			for (const double S : {0.62, 0.78}) B.Bevel(S, 0, 0.2, S + 0.10, 0.09, 0.48, 0.03, All);
			Garment(B, -0.75, 0.3, Cloths[1], 2331u, Lod);
			Garment(B, 0.2, 0.62, Cloths[3], 2332u, Lod, 0.8);
		}
		else  // a child's things
		{
			B.Use(Skin::Cloth, {0.20f, 0.060f, 0.075f}, 0.4);
			B.Bevel(-0.15, 0, -0.13, 0.15, 0.25, 0.1, 0.05, All);
			B.Use(Skin::Cloth, {0.155f, 0.095f, 0.045f}, 0.5);
			B.Lump(0.5, 0.35, 0, 0.13, 0.10, 0.12, 2341u, 8);  // a bear, face down
			B.Lump(0.63, 0.42, 0, 0.08, 0.08, 0.11, 2342u, 7);
			if (Lod == 0) for (const double A : {0.6, 2.3, 3.9, 5.4}) B.Rod({0.5, 0.05, 0.35}, {0.5 + std::cos(A) * 0.17, 0.035, 0.35 + std::sin(A) * 0.15}, 0.035, 6, true);
			Garment(B, -0.6, 0.35, {0.10f, 0.13f, 0.19f}, 2343u, Lod, 0.7);
			B.Use(Skin::Paint, {0.24f, 0.17f, 0.03f}, 0.3, 0.3, 0.3);
			if (Lod == 0) for (int32_t I = 0; I < 5; ++I) { const double S = -0.3 + 0.17 * I, O = 0.62 + 0.08 * (I % 3); B.Box(S, 0, O, S + 0.055, 0.055, O + 0.055); }
		}
	}

	void Bedding(Brush& B, int32_t Lod, int32_t Variant)
	{
		// lies along S, head to the left, back edge against the wall
		static const Rgb Bags[] = {{0.035f, 0.060f, 0.085f}, {0.075f, 0.070f, 0.035f}, {0.115f, 0.032f, 0.022f}};
		if (Variant != 1)
		{
			B.Use(Skin::Cloth, {0.20f, 0.185f, 0.15f}, 0.85, 0.6);
			B.Bevel(-0.98, 0.0, 0.06, 0.98, 0.15, 0.92, 0.05, All);
		}
		else
		{
			B.Use(Skin::Boards, {0.17f, 0.115f, 0.062f}, 0.6);
			B.Bar({-1.0, 0.016, 0.45}, {0.1, 0.02, 0.5}, 0.95, 0.012);
			B.Bar({-0.1, 0.03, 0.46}, {1.0, 0.026, 0.42}, 0.9, 0.012);
		}
		const double Y = Variant == 1 ? 0.035 : 0.15;
		B.Use(Skin::Cloth, Bags[Variant % 3], 0.55);
		const int32_t N = Lod == 0 ? 7 : 3;
		for (int32_t I = 0; I < N; ++I)  // a sleeping bag in folds
		{
			const double A = -0.55 + 1.45 * I / N, C = A + 1.45 / N, H = Y + 0.06 + 0.035 * ((I * 5) % 3);
			B.Bevel(A, Y, 0.16 + 0.02 * (I % 2), C, H, 0.80 - 0.03 * (I % 3), 0.045, All);
		}
		B.Use(Skin::Cloth, {0.23f, 0.22f, 0.195f}, 0.6);
		B.Lump(-0.76, 0.48, Y, 0.17, 0.26, 0.10, 2400u, Lod == 0 ? 10 : 6);
		Soften(B, 0);
		if (Lod > 0) return;
		Tin(B, 1.15, 0.35, true, Labels[Variant % 5]);
		Tin(B, 1.22, 0.62, false, Labels[(Variant + 2) % 5], 0.8);
		Bottle(B, -1.25, 0.7, 1.9, {0.022f, 0.05f, 0.025f});
	}

	void Hearth(Brush& B, int32_t Lod, int32_t Variant)
	{
		if (Variant == 0)
		{
			B.Use(Skin::Rubber, Soot, 0.15);
			Patch(B, 0, 0, 0.008, 0.62, 0.6, 2501u, Lod == 0 ? 14 : 8);
			B.Use(Skin::Cloth, {0.12f, 0.115f, 0.11f}, 0.15);
			B.Lump(0, 0, 0, 0.27, 0.25, 0.07, 2502u, 8);
			const int32_t N = Lod == 0 ? 9 : 5;
			for (int32_t I = 0; I < N; ++I)
			{
				const double A = 2 * StoryPi * I / N;
				B.Use(Skin::Stone, I % 3 ? Rgb{0.115f, 0.11f, 0.10f} : Rgb{0.15f, 0.072f, 0.05f}, 0.3);
				B.Lump(std::cos(A) * 0.42, std::sin(A) * 0.42, 0, 0.12, 0.10, 0.13, 2510u + static_cast<uint32_t>(I), 6);
			}
			B.Use(Skin::RawWood, {0.022f, 0.018f, 0.015f}, 0.8);
			for (int32_t I = 0; I < 3; ++I) { const double A = 0.6 + I * 2.0; B.Rod({std::cos(A) * 0.33, 0.13, std::sin(A) * 0.33}, {-std::cos(A) * 0.1, 0.08, -std::sin(A) * 0.1}, 0.032, 6, true); }
			if (Lod == 0) { Tin(B, 0.7, 0.2, false, Labels[0], 1.1); Tin(B, 0.62, -0.35, true, Labels[3]); Tin(B, -0.72, 0.25, false, Labels[1], 2.8); }
		}
		else  // a gas ring with a pan still on it
		{
			B.Use(Skin::Paint, {0.03f, 0.055f, 0.11f}, 0.4, 0.4, 0.4);
			B.Drum(0, 0, 0, 0.11, 0.075, 0.075, 10);
			B.Use(Skin::Metal, {0.13f, 0.13f, 0.125f}, 0.5, 0.5, 0.6);
			B.Drum(0, 0, 0.14, 0.24, 0.11, 0.125, 12, false);
			B.Use(Skin::Paint, {0.05f, 0.032f, 0.018f}, 0.7);
			B.Drum(0, 0, 0.14, 0.19, 0.11, 0.115, 12);
			B.Use(Skin::Metal, {0.05f, 0.05f, 0.05f}, 0.5);
			B.Bar({0.12, 0.22, 0}, {0.32, 0.235, 0.05}, 0.025, 0.012);
			if (Lod == 0) { Tin(B, 0.3, 0.25, true, Labels[2]); Bottle(B, -0.45, 0.1, 0.4, {0.15f, 0.17f, 0.18f}); }
		}
	}

	/** a sheet stretched from the wall over a bed, held up by its cords. Its foot is the ground below */
	void Canopy(Brush& B, int32_t Lod, int32_t Variant)
	{
		static const Rgb Sheets[] = {{0.020f, 0.055f, 0.135f}, {0.050f, 0.062f, 0.033f}, {0.155f, 0.135f, 0.095f}};
		const int32_t N = Lod == 0 ? 8 : 3;
		const double Half = 1.45, Out = 1.75;
		auto At = [&](double U, double T) { return V3{(U * 2 - 1) * Half * (1 - 0.06 * std::sin(T * StoryPi)), 2.86 - 0.42 * T - 0.17 * std::sin(U * StoryPi) * std::sin(T * StoryPi) * 1.0 + (T > 0.99 ? 0.03 * std::cos(U * 19) : 0.0), 0.02 + Out * T}; };
		B.Use(Skin::Cloth, Sheets[Variant % 3], 0.6);
		for (int32_t I = 0; I < N; ++I) for (int32_t J = 0; J < N; ++J)
		{
			const double U0 = double(I) / N, U1 = double(I + 1) / N, T0 = double(J) / N, T1 = double(J + 1) / N;
			for (const double Up : {1.0, -1.0}) B.Quad(At(U0, T0), At(U1, T0), At(U1, T1), At(U0, T1), {0, Up, 0.2 * Up});
		}
		B.Use(Skin::Cloth, {0.20f, 0.185f, 0.15f}, 0.4);
		for (const double U : {0.0, 1.0}) B.Rod(At(U, 1.0), {(U * 2 - 1) * (Half + 0.25), 4.1, 0.03}, 0.008, 3);
		B.Rod(At(0.5, 1.0), {0.1, 4.2, 0.03}, 0.008, 3);
	}

	/** household things stacked against a way in, as deep as a wall's edge allows */
	void Heap(Brush& B, int32_t Lod, int32_t Variant)
	{
		Dice D(2600u + static_cast<uint32_t>(Variant));
		if (Variant == 0)  // a sofa stood on end, a table top and tyres
		{
			B.Use(Skin::Cloth, {0.085f, 0.052f, 0.036f}, 0.7);
			B.Bevel(-0.95, 0.0, 0.02, -0.20, 1.75, 0.28, 0.06, All);
			B.Bevel(-0.95, 0.0, 0.26, -0.20, 0.26, 0.44, 0.05, All);
			B.Bevel(-0.95, 1.52, 0.26, -0.20, 1.76, 0.44, 0.05, All);
			B.Use(Skin::RawWood, {0.12f, 0.07f, 0.038f}, 0.6);
			B.Bar({0.32, 0.0, 0.33}, {0.36, 1.30, 0.07}, 0.92, 0.04);
			if (Lod < 2) for (const double S : {-0.05, 0.72}) B.Bar({S, 0.35, 0.30}, {S + 0.02, 0.40, 0.44}, 0.06, 0.06);
			B.Use(Skin::Rubber, {0.022f, 0.022f, 0.021f}, 0.7);
			for (const double Y : {0.10, 0.30, 0.50}) B.Drum(1.10, 0.23, Y - 0.10, Y + 0.09, 0.21, 0.21, Lod == 0 ? 14 : 8);
		}
		else if (Variant == 1)  // cupboards and boards
		{
			B.Use(Skin::RawWood, {0.15f, 0.095f, 0.05f}, 0.55);
			B.Box(-1.05, 0.0, 0.02, -0.25, 1.85, 0.40, NoBack);
			B.Use(Skin::RawWood, {0.11f, 0.068f, 0.036f}, 0.5);
			if (Lod == 0) for (const double S : {-1.0, -0.63}) B.Box(S, 0.08, 0.40, S + 0.33, 1.77, 0.415, NoBack);
			B.Use(Skin::Paint, {0.21f, 0.21f, 0.195f}, 0.6, 0.4, 0.3);
			B.Bevel(-0.18, 0.0, 0.02, 0.44, 0.88, 0.44, 0.03);
			B.Use(Skin::RawWood, {0.21f, 0.15f, 0.09f}, 0.5);
			for (int32_t I = 0; I < (Lod < 2 ? 5 : 2); ++I) { const double S = 0.50 + I * 0.17; B.Bar({S, 0.0, 0.42 - 0.02 * I}, {S - D.Range(0.05, 0.35), D.Range(1.6, 2.05), 0.05}, 0.13, 0.028); }
			B.Use(Skin::Cloth, {0.12f, 0.10f, 0.075f}, 0.8);
			const size_t First = B.M.Verts.size();
			B.Lump(0.12, 0.23, 0.88, 0.27, 0.19, 0.30, 2611u, Lod == 0 ? 10 : 6);
			Soften(B, First);
		}
		else  // shop trolleys and pallets wired together
		{
			B.Use(Skin::RawWood, {0.17f, 0.125f, 0.08f}, 0.65);
			for (int32_t I = 0; I < 8; ++I) if (Lod < 2 || I % 2 == 0) B.Box(-1.1, 0.08 + I * 0.165, 0.30, 0.05, 0.08 + I * 0.165 + 0.1, 0.33, NoBack);
			for (const double S : {-1.05, -0.53, -0.02}) B.Box(S, 0.0, 0.18, S + 0.07, 1.36, 0.30, NoBack);
			B.Use(Skin::Metal, {0.17f, 0.17f, 0.165f}, 0.6, 0.6, 0.5);
			const double X0 = 0.18, X1 = 1.05;
			for (int32_t I = 0; I <= (Lod == 0 ? 8 : 3); ++I) { const double S = X0 + (X1 - X0) * I / (Lod == 0 ? 8 : 3); B.Bar({S, 0.42, 0.44}, {S, 0.92, 0.44}, 0.01, 0.01); }
			for (const double Y : {0.42, 0.60, 0.76, 0.92}) B.Bar({X0, Y, 0.44}, {X1, Y, 0.44}, 0.014, 0.014);
			for (const double S : {X0, X1}) { B.Bar({S, 0.10, 0.10}, {S, 0.10, 0.44}, 0.03, 0.03); B.Bar({S, 0.1, 0.42}, {S, 0.92, 0.44}, 0.025, 0.025); B.Bar({S, 0.42, 0.06}, {S, 0.92, 0.04}, 0.02, 0.02); }
			B.Use(Skin::Cloth, {0.055f, 0.065f, 0.045f}, 0.7);
			const size_t First = B.M.Verts.size();
			B.Lump(0.6, 0.24, 0.43, 0.38, 0.17, 0.42, 2621u, Lod == 0 ? 10 : 6);
			Soften(B, First);
		}
	}

	struct Words { const char* Top; const char* Low; int32_t Paint; };
	// sprayed by many hands: warnings, messages to the missing, and what the time did to people's humour
	const Words Sprayed[] = {
		{"THEY HEAR YOU", nullptr, 0}, {"MOM WE WENT", "NORTH TO HAVEN", 1}, {"NO MEDS", "NO FOOD", 0}, {"GOD LEFT", "FIRST", 2},
		{"DO NOT OPEN", nullptr, 0}, {"WATER AT", "THE STATION", 3}, {"STAY OFF THE", "MAIN ROAD", 0}, {"DAY 41", "STILL HERE", 2},
		{"ANNA CALL", "CHANNEL 9", 1}, {"LOOTERS", "SHOT", 0}, {"DEAD INSIDE", nullptr, 0}, {"SAFE TILL", "DARK", 3},
		{"DONT RUN", nullptr, 0}, {"ECHO TOOK", "EVERYONE", 2}, {"BEN I WAITED", nullptr, 1}, {"SILENCE", "IS LIFE", 2},
	};
	void Graffiti(Brush& B, int32_t Lod, int32_t Variant)
	{
		static const Rgb Cans[] = {{0.21f, 0.018f, 0.012f}, {0.30f, 0.295f, 0.275f}, {0.016f, 0.016f, 0.018f}, {0.055f, 0.135f, 0.205f}};
		const Words& W = Sprayed[Variant % 16];
		Dice D(2700u + static_cast<uint32_t>(Variant));
		B.Use(Skin::Paint, Cans[W.Paint], 0.3, 0.3);
		const double Tall = 0.36;
		auto Line = [&](const char* Text, double Y)
		{
			const double Wide = Brush::TextWidth(Text, Tall), S = -Wide * 0.5 + D.Range(-0.12, 0.12);
			B.Text(Text, S, Y, 0.012, 0.012, Tall, 0.062, false);
			if (Lod > 0) return;
			for (int32_t I = 0; I < 5; ++I) { const double At = S + D.Range(0.02, Wide), Run = D.Range(0.08, 0.34); B.Panel(At, Y - Run, At + 0.011, Y + 0.02, 0.011); }  // it ran
		};
		Line(W.Top, W.Low ? 1.62 : 1.40);
		if (W.Low) Line(W.Low, 1.12);
	}

	/** sheets pasted up by people looking for people */
	void Posters(Brush& B, int32_t Lod, int32_t Variant)
	{
		Dice D(2800u + static_cast<uint32_t>(Variant));
		const int32_t N = 7 + Variant * 2;
		for (int32_t I = 0; I < N; ++I)
		{
			const double S = -0.70 + 1.16 * (I % 4) / 3.0 + D.Range(-0.05, 0.05), Y = 0.95 + 0.40 * (I / 4) + D.Range(-0.07, 0.07), Lean = D.Range(-0.03, 0.03), O = 0.008 + 0.0022 * (I % 5);
			const float Old = static_cast<float>(D.Range(0.65, 1.0));
			B.Use(Skin::Paint, {0.40f * Old, 0.38f * Old, 0.32f * Old}, 0.5, 0.35);
			B.Quad({S, Y, O}, {S + 0.24, Y + Lean, O}, {S + 0.24 - Lean, Y + 0.33 + Lean, O + (I % 4 == 0 ? 0.05 : 0.0)}, {S - Lean, Y + 0.33, O}, {0, 0, 1});
			if (Lod > 0) continue;
			B.Use(Skin::Paint, {0.055f * Old, 0.048f, 0.045f}, 0.4);
			B.Panel(S + 0.055, Y + 0.12, S + 0.185, Y + 0.25, O + 0.004);  // a face, faded to a shape
			B.Use(Skin::Paint, {0.17f * Old, 0.12f * Old, 0.09f * Old}, 0.4);
			B.Panel(S + 0.09, Y + 0.15, S + 0.15, Y + 0.225, O + 0.0055);
			B.Use(Skin::Paint, {0.12f, 0.02f, 0.016f}, 0.4);
			B.Text("MISSING", S + 0.045, Y + 0.268, O + 0.0045, O + 0.0045, 0.035, 0.008, false);
			B.Use(Skin::Paint, {0.05f, 0.05f, 0.05f}, 0.4);
			for (const double L : {0.085, 0.06, 0.035}) B.Panel(S + 0.04, Y + L, S + 0.04 + D.Range(0.09, 0.16), Y + L + 0.008, O + 0.004);
		}
	}

	/** candles, flowers and photographs along the foot of a wall */
	void Memorial(Brush& B, int32_t Lod, int32_t Variant)
	{
		Dice D(2900u + static_cast<uint32_t>(Variant));
		for (int32_t I = 0; I < (Lod == 0 ? 17 : 6); ++I)
		{
			const double S = D.Range(-1.0, 1.0), O = D.Range(0.14, 0.5), Tall = D.Range(0.04, 0.17);
			if (I % 3 == 0) { B.Use(Skin::Spandrel, {0.20f, 0.028f, 0.018f}, 0.4, 0.4, 0.8); B.Drum(S, O, 0, 0.12, 0.034, 0.038, 8); }
			else { B.Use(Skin::Paint, {0.40f, 0.36f, 0.27f}, 0.35, 0.35, 0.25); B.Drum(S, O, 0, Tall, 0.028, 0.026, 7); }
		}
		for (int32_t I = 0; I < 3; ++I)
		{
			const double S = -0.62 + I * 0.6 + D.Range(-0.08, 0.08);
			B.Use(Skin::RawWood, I == 1 ? Rgb{0.19f, 0.14f, 0.05f} : Rgb{0.05f, 0.035f, 0.025f}, 0.4);
			B.Bar({S, 0.0, 0.17}, {S, 0.32, 0.05}, 0.25, 0.02);
			B.Use(Skin::Paint, {0.20f, 0.165f, 0.13f}, 0.3);
			B.Quad({S - 0.09, 0.045, 0.168}, {S + 0.09, 0.045, 0.168}, {S + 0.09, 0.275, 0.082}, {S - 0.09, 0.275, 0.082}, {0, 0.3, 1});
			B.Use(Skin::Paint, {0.055f, 0.045f, 0.04f}, 0.3);
			if (Lod == 0) B.Quad({S - 0.045, 0.06, 0.171}, {S + 0.045, 0.06, 0.171}, {S + 0.035, 0.21, 0.115}, {S - 0.035, 0.21, 0.115}, {0, 0.3, 1});
		}
		for (int32_t I = 0; I < 4; ++I)  // flowers, long dead
		{
			const double S = -0.85 + I * 0.55, O = 0.42 + 0.06 * (I & 1);
			B.Use(Skin::Cloth, {0.21f, 0.20f, 0.175f}, 0.5);
			B.Rod({S, 0.05, O}, {S + 0.34, 0.06, O + 0.05}, 0.022, 6, false, 0.07);
			B.Use(Skin::Leaf, I & 1 ? Rgb{0.085f, 0.030f, 0.022f} : Rgb{0.095f, 0.070f, 0.030f}, 0.6);
			B.Lump(S + 0.40, O + 0.055, 0.0, 0.10, 0.09, 0.12, 2910u + static_cast<uint32_t>(I), 7);
		}
		if (Variant == 1) { B.Use(Skin::RawWood, {0.16f, 0.115f, 0.07f}, 0.6); B.Bar({0.05, 0.0, 0.08}, {0.05, 1.05, 0.03}, 0.07, 0.035); B.Bar({-0.25, 0.75, 0.045}, {0.35, 0.74, 0.045}, 0.035, 0.08); }
	}

	/** a body under a sheet, lying along O from its head at O: the cloth falls from what holds it up */
	void Shrouded(Brush& B, double S, double O, double Tall, uint32_t Seed, int32_t Lod)
	{
		// along the body: how far on, how high, how wide it lies
		static const double Shape[][3] = {{0.00, 0.00, 0.10}, {0.05, 0.13, 0.15}, {0.13, 0.205, 0.17}, {0.21, 0.15, 0.19}, {0.29, 0.20, 0.27}, {0.42, 0.235, 0.29}, {0.62, 0.19, 0.25},
			{0.82, 0.185, 0.25}, {1.00, 0.15, 0.23}, {1.20, 0.165, 0.22}, {1.42, 0.115, 0.20}, {1.58, 0.15, 0.18}, {1.68, 0.225, 0.17}, {1.74, 0.19, 0.18}, {1.80, 0.00, 0.20}};
		constexpr int32_t Along = 15;
		const int32_t Across = Lod == 0 ? 12 : 6, Skip = Lod == 0 ? 1 : 2;
		Dice D(Seed);
		const double Lean = D.Range(-0.08, 0.08), Pleat = D.Range(0, 6);
		auto At = [&](int32_t I, int32_t K)
		{
			const double U = 2.0 * K / Across - 1.0, W = Shape[I][2] * (1.0 + 0.05 * std::sin(I * 1.9 + Pleat));
			// round on top, then the sheet runs out flat over the ground in folds
			const double Up = std::max(0.0, 1.0 - std::pow(std::fabs(U) / 0.78, 2.6)), Fold = std::fabs(U) > 0.6 ? 0.018 * (1.0 + std::sin(I * 2.7 + K * 1.3 + Pleat)) : 0.008 * std::sin(I * 1.7 + K * 2.1);
			return V3{S + U * W * 1.45 + Lean * Shape[I][0] / 1.8, 0.006 + std::max(0.0, Shape[I][1] * Up + (I == 0 || I == Along - 1 || K == 0 || K == Across ? 0.0 : Fold)), O + Shape[I][0] * Tall / 1.8};
		};
		for (int32_t I = 0; I + Skip < Along; I += Skip) for (int32_t K = 0; K < Across; ++K)
			B.Quad(At(I, K), At(I, K + 1), At(I + Skip, K + 1), At(I + Skip, K), {0, 1, 0});
	}

	/** three who were brought out and covered, side by side, feet to the street */
	void Covered(Brush& B, int32_t Lod, int32_t Variant)
	{
		static const Rgb Sheets[] = {{0.25f, 0.24f, 0.215f}, {0.018f, 0.018f, 0.020f}};
		for (int32_t I = 0; I < 3; ++I)
		{
			const bool bAlone = Variant == 2;  // somebody covered where they lay, with the piece's origin in their middle
			const double S = bAlone ? 0.0 : -0.85 + I * 0.85, O = bAlone ? -0.88 : 0.22 + 0.08 * (I % 2);
			if (Variant > 0 && I > (bAlone ? 0 : 1)) continue;  // one place left empty
			const float Worn = 1.0f - 0.12f * static_cast<float>(I);
			const Rgb C = Sheets[Variant % 2];
			B.Use(Skin::Cloth, {C.R * Worn, C.G * Worn, C.B * Worn}, 0.75, 0.5, Variant == 1 ? 0.35 : 0.0);
			Shrouded(B, S, O, 1.62 + 0.07 * ((I * 2 + Variant) % 3), 3000u + static_cast<uint32_t>(I + Variant * 7), Lod);
		}
		Soften(B, 0);
	}

	/** plastic tape that used to keep people back, down on the ground now */
	void Tape(Brush& B, int32_t Lod, int32_t Variant)
	{
		const int32_t N = Lod == 0 ? 26 : 9;
		for (int32_t I = 0; I < N; ++I)
		{
			auto At = [&](int32_t K) { const double T = double(K) / N; return std::pair<double, double>{-3.2 + 6.4 * T, 0.55 * std::sin(T * 7.0 + Variant * 2.1) + 0.2 * std::sin(T * 23.0)}; };
			const auto [Sa, Oa] = At(I);
			const auto [Sb, Ob] = At(I + 1);
			B.Use(Skin::Paint, I & 1 ? Rgb{0.36f, 0.27f, 0.015f} : Rgb{0.025f, 0.023f, 0.02f}, 0.35, 0.35, 0.2);
			const double Lift = 0.01 + (I % 7 == 3 ? 0.05 : 0.0), Next = 0.01 + ((I + 1) % 7 == 3 ? 0.05 : 0.0);
			B.Quad({Sa, Lift, Oa - 0.038}, {Sb, Next, Ob - 0.038}, {Sb, Next, Ob + 0.038}, {Sa, Lift, Oa + 0.038}, {0, 1, 0});
		}
	}

	/** where somebody stood and fired until there was nothing left to fire */
	void Casings(Brush& B, int32_t Lod)
	{
		Dice D(3100u);
		B.Use(Skin::Metal, {0.33f, 0.20f, 0.055f}, 0.25, 0.25, 0.8);
		for (int32_t I = 0; I < (Lod == 0 ? 46 : 12); ++I)
		{
			const double A = D.Range(0, 6.28), R = 0.75 * D.Next(), S = std::cos(A) * R, O = std::sin(A) * R, T = D.Range(0, 6.28), Big = Lod == 0 ? 1.0 : 1.8;
			B.Rod({S, 0.008, O}, {S + std::cos(T) * 0.034 * Big, 0.008, O + std::sin(T) * 0.034 * Big}, 0.0055 * Big, 4);
		}
		B.Use(Skin::Metal, {0.03f, 0.03f, 0.03f}, 0.4);
		for (int32_t I = 0; I < 3; ++I) { const double S = -0.5 + I * 0.45, T = 0.5 + I * 1.9; B.Bar({S, 0.014, 0.1 * I}, {S + std::cos(T) * 0.17, 0.014, 0.1 * I + std::sin(T) * 0.17}, 0.06, 0.024); }
	}

	void Bin(Brush& B, int32_t Lod, int32_t Variant)
	{
		static const Rgb Tubs[] = {{0.022f, 0.045f, 0.030f}, {0.028f, 0.030f, 0.034f}, {0.045f, 0.030f, 0.020f}};
		B.Use(Skin::Paint, Tubs[Variant % 3], 0.75, 0.45, 0.15);
		const double W0 = 0.21, W1 = 0.27;
		B.Quad({-W0, 0.07, 0.36}, {W0, 0.07, 0.36}, {W1, 0.95, 0.40}, {-W1, 0.95, 0.40}, {0, 0, 1});
		B.Quad({-W0, 0.07, 0.04}, {-W0, 0.07, 0.36}, {-W1, 0.95, 0.40}, {-W1, 0.95, 0.02}, {-1, 0, 0});
		B.Quad({W0, 0.07, 0.04}, {W0, 0.07, 0.36}, {W1, 0.95, 0.40}, {W1, 0.95, 0.02}, {1, 0, 0});
		if (Variant != 1) { B.Bevel(-0.285, 0.95, 0.01, 0.285, 1.01, 0.412, 0.02, All); }
		else  // stuffed, its lid thrown back on the wall
		{
			B.Bar({0, 0.96, 0.025}, {0, 1.42, 0.012}, 0.56, 0.02);
			B.Use(Skin::Rubber, {0.015f, 0.015f, 0.016f}, 0.4, 0.4, 0.5);
			B.Lump(0.03, 0.24, 0.9, 0.24, 0.18, 0.28, 3201u, Lod == 0 ? 9 : 5);
		}
		B.Use(Skin::Rubber, {0.012f, 0.012f, 0.012f}, 0.6);
		if (Lod < 2) for (const double S : {-0.24, 0.20}) B.Rod({S, 0.09, 0.08}, {S + 0.045, 0.09, 0.08}, 0.09, Lod == 0 ? 10 : 6, true);
	}

	void Phone(Brush& B, int32_t Lod)
	{
		B.Use(Skin::Metal, {0.045f, 0.06f, 0.085f}, 0.6, 0.5, 0.3);
		B.Box(-0.36, 1.0, 0, 0.36, 2.02, 0.03, NoBack);
		for (const double S : {-0.36, 0.33}) B.Box(S, 1.0, 0.03, S + 0.03, 2.02, 0.34);
		B.Box(-0.36, 1.99, 0.03, 0.36, 2.02, 0.34);
		B.Use(Skin::Metal, {0.115f, 0.115f, 0.11f}, 0.55, 0.5, 0.6);
		B.Bevel(-0.16, 1.18, 0.03, 0.18, 1.78, 0.17, 0.02);
		if (Lod > 1) return;
		B.Use(Skin::Rubber, {0.015f, 0.015f, 0.015f}, 0.4);
		// the receiver hangs by its cord
		std::vector<V3> Cord{{-0.13, 1.35, 0.15}, {-0.17, 1.05, 0.22}, {-0.16, 0.80, 0.20}, {-0.15, 0.62, 0.20}};
		for (size_t I = 0; I + 1 < Cord.size(); ++I) B.Rod(Cord[I], Cord[I + 1], 0.009, 4);
		B.Bar({-0.15, 0.40, 0.20}, {-0.15, 0.62, 0.20}, 0.045, 0.035);
		B.Use(Skin::Paint, {0.22f, 0.22f, 0.21f}, 0.4);
		if (Lod == 0) for (int32_t I = 0; I < 12; ++I) { const double S = -0.03 + 0.055 * (I % 3), Y = 1.36 + 0.055 * (I / 3); B.Panel(S, Y, S + 0.038, Y + 0.036, 0.1725); }
	}

	void Vending(Brush& B, int32_t Lod, int32_t Variant)
	{
		B.Use(Skin::Paint, Variant ? Rgb{0.028f, 0.05f, 0.10f} : Rgb{0.155f, 0.018f, 0.014f}, 0.75, 0.45, 0.3);
		B.Bevel(-0.48, 0.05, 0.0, 0.48, 1.86, 0.42, 0.03);
		B.Use(Skin::Paint, {0.012f, 0.012f, 0.012f}, 0.8);
		B.Panel(-0.41, 0.50, 0.20, 1.70, 0.424);
		if (Lod > 1) return;
		B.Use(Skin::Metal, {0.10f, 0.10f, 0.095f}, 0.6);
		for (int32_t I = 0; I < 5; ++I) B.Bar({-0.41, 0.60 + I * 0.22, 0.427}, {0.20, 0.60 + I * 0.22 - (I == 2 ? 0.06 : 0.0), 0.427}, 0.012, 0.03);  // coils' trays, one torn down
		B.Box(0.26, 0.95, 0.42, 0.42, 1.40, 0.432, NoBack);
		B.Use(Skin::Paint, {0.010f, 0.010f, 0.010f}, 0.7);
		B.Panel(-0.30, 0.16, 0.18, 0.34, 0.425);
		B.Use(Skin::Paint, {0.30f, 0.29f, 0.265f}, 0.4);
		const double Tall = 0.10;
		B.Text(Variant ? "COLD WATER" : "DRINK", -Brush::TextWidth(Variant ? "COLD WATER" : "DRINK", Tall) * 0.5, 1.735, 0.425, 0.425, Tall, 0.018, false);
	}

	/** what was dropped on the way out of a shop: 0 food, 1 tools and paint, 2 boxes, 3 clothes */
	void Goods(Brush& B, int32_t Lod, int32_t Variant)
	{
		Dice D(3300u + static_cast<uint32_t>(Variant));
		const int32_t N = Lod == 0 ? 15 : 5;
		auto Spot = [&](double& S, double& O) { S = D.Range(-1.3, 1.3); O = D.Range(0.1, 2.2); };
		double S, O;
		if (Variant == 0)
		{
			for (int32_t I = 0; I < N; ++I) { Spot(S, O); if (I % 4 == 3) Bottle(B, S, O, D.Range(0, 6), I & 4 ? Rgb{0.15f, 0.17f, 0.18f} : Rgb{0.03f, 0.055f, 0.025f}); else Tin(B, S, O, I % 5 == 0, Labels[I % 5], D.Range(0, 6)); }
			B.Use(Skin::Metal, {0.16f, 0.028f, 0.02f}, 0.5, 0.5, 0.3);  // the basket, on its side
			for (const double X : {0.0, 0.42}) { B.Bar({X, 0.0, 0.7}, {X, 0.0, 1.0}, 0.012, 0.012); B.Bar({X, 0.29, 0.7}, {X, 0.29, 1.0}, 0.012, 0.012); B.Bar({X, 0.0, 1.0}, {X, 0.29, 1.0}, 0.012, 0.012); B.Bar({X, 0.0, 0.7}, {X, 0.29, 0.7}, 0.012, 0.012); }
			if (Lod == 0) for (int32_t I = 0; I <= 7; ++I) { B.Bar({0, 0.29 * I / 7, 0.7}, {0.42, 0.29 * I / 7, 0.7}, 0.006, 0.006); B.Bar({0.06 * I, 0.0, 0.7}, {0.06 * I, 0.0, 1.0}, 0.006, 0.006); }
		}
		else if (Variant == 1)
		{
			static const Rgb Paints[] = {{0.26f, 0.25f, 0.22f}, {0.05f, 0.10f, 0.13f}, {0.18f, 0.045f, 0.02f}};
			for (int32_t I = 0; I < 3; ++I)
			{
				Spot(S, O);
				B.Use(Skin::Paint, Paints[I], 0.3, 0.3, 0.45);
				Patch(B, S + 0.25, O + 0.1, 0.007, 0.36, 0.22, 3310u + static_cast<uint32_t>(I), Lod == 0 ? 14 : 7);
				B.Use(Skin::Metal, {0.17f, 0.17f, 0.16f}, 0.5, 0.5, 0.6);
				B.Rod({S - 0.1, 0.09, O}, {S + 0.07, 0.09, O + 0.05}, 0.09, Lod == 0 ? 10 : 6, true);
			}
			for (int32_t I = 0; I < N / 2; ++I)
			{
				Spot(S, O);
				const double T = D.Range(0, 6.28), L = D.Range(0.18, 0.55);
				B.Use(Skin::RawWood, {0.17f, 0.11f, 0.055f}, 0.4);
				B.Rod({S, 0.02, O}, {S + std::cos(T) * L, 0.02, O + std::sin(T) * L}, 0.015, 5, true);
				B.Use(Skin::Metal, {0.075f, 0.075f, 0.075f}, 0.4, 0.4, 0.5);
				B.Bar({S + std::cos(T) * L - std::sin(T) * 0.06, 0.022, O + std::sin(T) * L + std::cos(T) * 0.06}, {S + std::cos(T) * L + std::sin(T) * 0.06, 0.022, O + std::sin(T) * L - std::cos(T) * 0.06}, 0.035, 0.03);
			}
		}
		else if (Variant == 2)
		{
			for (int32_t I = 0; I < std::max(3, N / 3); ++I)
			{
				Spot(S, O);
				const double T = D.Range(0, 1.5), L = D.Range(0.28, 0.46), H = I == 0 ? 0.28 : 0.02;
				B.Use(Skin::Boards, {0.19f, 0.125f, 0.066f}, 0.45);
				B.Bar({S, H * 0.5 + 0.004, O}, {S + std::cos(T) * L, H * 0.5 + 0.006, O + std::sin(T) * L}, L * 0.8, H);
			}
			B.Use(Skin::Cloth, {0.36f, 0.355f, 0.34f}, 0.3);
			for (int32_t I = 0; I < N; ++I) { Spot(S, O); B.Lump(S, O, 0, 0.045, 0.04, 0.05, 3330u + static_cast<uint32_t>(I), 5); }
		}
		else
		{
			static const Rgb Cloths[] = {{0.17f, 0.16f, 0.14f}, {0.13f, 0.030f, 0.028f}, {0.045f, 0.065f, 0.11f}, {0.17f, 0.12f, 0.055f}, {0.022f, 0.022f, 0.026f}};
			for (int32_t I = 0; I < N * 2 / 3 + 1; ++I) { Spot(S, O); Garment(B, S, O, Cloths[I % 5], 3340u + static_cast<uint32_t>(I), Lod); }
			B.Use(Skin::Metal, {0.2f, 0.2f, 0.19f}, 0.3, 0.3, 0.6);
			if (Lod == 0) for (int32_t I = 0; I < 5; ++I) { Spot(S, O); const double T = D.Range(0, 6.28); B.Rod({S, 0.01, O}, {S + std::cos(T) * 0.4, 0.01, O + std::sin(T) * 0.4}, 0.005, 3); B.Rod({S, 0.01, O}, {S + std::cos(T + 0.5) * 0.23, 0.012, O + std::sin(T + 0.5) * 0.23}, 0.005, 3); }
		}
	}
}

double GraffitiWidth(int32_t Variant)
{
	const Words& W = Sprayed[Variant % 16];
	return std::max(Brush::TextWidth(W.Top, 0.36), W.Low ? Brush::TextWidth(W.Low, 0.36) : 0.0) + 0.3;
}

bool StoryPiece(Brush& B, Part What, int32_t Variant, int32_t Lod)
{
	switch (What)
	{
	case Part::Skid: Skid(B, Lod, Variant); return true;
	case Part::Stain: Stain(B, Lod, Variant); return true;
	case Part::GlassSpill: GlassSpill(B, Lod, Variant); return true;
	case Part::Luggage: Luggage(B, Lod, Variant); return true;
	case Part::Bedding: Bedding(B, Lod, Variant); return true;
	case Part::Hearth: Hearth(B, Lod, Variant); return true;
	case Part::Canopy: Canopy(B, Lod, Variant); return true;
	case Part::Heap: Heap(B, Lod, Variant); return true;
	case Part::Graffiti: Graffiti(B, Lod, Variant); return true;
	case Part::Posters: Posters(B, Lod, Variant); return true;
	case Part::Memorial: Memorial(B, Lod, Variant); return true;
	case Part::Covered: Covered(B, Lod, Variant); return true;
	case Part::Tape: Tape(B, Lod, Variant); return true;
	case Part::Casings: Casings(B, Lod); return true;
	case Part::Bin: Bin(B, Lod, Variant); return true;
	case Part::Phone: Phone(B, Lod); return true;
	case Part::Vending: Vending(B, Lod, Variant); return true;
	case Part::Goods: Goods(B, Lod, Variant); return true;
	default: return false;
	}
}
}
