// Draws the wild animals, birds and scenes without Unreal, to check their shape, colour and pose: a small software
// renderer with a sun, its shadow and a plain sky. The meshes and poses are the ones the game uses; its light is not.
// usage: preview <out.ppm> <width> <height> <what> [n]     what: beasts, gaits, moods, birds, flock, scene<k>
#include "Z1Wild.h"
#include "Z1WildModels.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

using namespace z1::wild;

struct Tri3 { V3 P[3], N[3], L[3]; float C[3][4]; };
static std::vector<Tri3> Scene_;
static V3 Sub(V3 A, V3 B) { return {A.X - B.X, A.Y - B.Y, A.Z - B.Z}; }
static double Dot(V3 A, V3 B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
static V3 Cross(V3 A, V3 B) { return {A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X}; }
static V3 Unit(V3 A) { const double L = std::sqrt(Dot(A, A)); return L > 0 ? V3{A.X / L, A.Y / L, A.Z / L} : A; }

// the material's own look (z1_wild.py), written out again in C++
static double Fr(double A) { return A - std::floor(A); }
static double H3(V3 P) { double X = Fr(P.X * 0.1031), Y = Fr(P.Y * 0.1031), Z = Fr(P.Z * 0.1031); const double D = X * (Z + 31.32) + Y * (Y + 31.32) + Z * (X + 31.32); X += D; Y += D; Z += D; return Fr((X + Y) * Z); }
static double N3(V3 P)
{
	const V3 I{std::floor(P.X), std::floor(P.Y), std::floor(P.Z)}; V3 F{P.X - I.X, P.Y - I.Y, P.Z - I.Z}; F = {F.X * F.X * (3 - 2 * F.X), F.Y * F.Y * (3 - 2 * F.Y), F.Z * F.Z * (3 - 2 * F.Z)};
	const auto At = [&](double X, double Y, double Z) { return H3({I.X + X, I.Y + Y, I.Z + Z}); }; const auto Mixed = [](double A, double B, double T) { return A + (B - A) * T; };
	return Mixed(Mixed(Mixed(At(0, 0, 0), At(1, 0, 0), F.X), Mixed(At(0, 1, 0), At(1, 1, 0), F.X), F.Y), Mixed(Mixed(At(0, 0, 1), At(1, 0, 1), F.X), Mixed(At(0, 1, 1), At(1, 1, 1), F.X), F.Y), F.Z);
}
static double Hair(V3 P) { return 0.65 * N3({P.X * 0.55, P.Y * 3.1, P.Z * 3.1}) + 0.35 * N3({P.X * 1.3 + 13.7, P.Y * 7.3 + 13.7, P.Z * 7.3 + 13.7}); }

static int Wrong = 0;
static void Put(const Mesh& M, const Axes& At)
{
	for (int32_t T = 0; T < M.Triangles(); ++T)
	{
		Tri3 R;
		for (int K = 0; K < 3; ++K)
		{
			const Vert& V = M.Verts[M.Tris[T * 3 + K]];
			R.P[K] = At.At({V.X, V.Y, V.Z}); R.N[K] = Unit(At.Turn({V.Nx, V.Ny, V.Nz})); R.L[K] = {V.X, V.Y, V.Z};
			R.C[K][0] = V.R; R.C[K][1] = V.G; R.C[K][2] = V.B; R.C[K][3] = V.Rough;
		}
		if (Dot(Cross(Sub(R.P[1], R.P[0]), Sub(R.P[2], R.P[0])), R.N[0]) > 0) ++Wrong;   // Unreal shows the other side
		Scene_.push_back(R);
	}
}
static void PutBeast(const Piece (&P)[PIECES], Beast K, int Variant, int Lod) { for (const Piece& Q : P) Put(BeastPart(K, Q.What, Variant, Lod), Q.At); }
static void PutBird(Bird K, const Wing& W, int Lod)
{
	if (W.Folded) { Put(BirdShape(K, BirdPart::Folded, Lod), W.At); return; }
	Put(BirdShape(K, BirdPart::Body, Lod), W.At);
	const V3 J = WingJoint(K);
	Put(BirdShape(K, BirdPart::LeftWing, Lod), W.At * Turned(0, 0, -W.Beat, J));
	Put(BirdShape(K, BirdPart::RightWing, Lod), W.At * Turned(0, 0, W.Beat, {J.X, -J.Y, J.Z}));
}

int main(int Argc, char** Argv)
{
	if (Argc < 5) return 2;
	const int W = std::atoi(Argv[2]), H = std::atoi(Argv[3]), S = 3;
	const std::string What = Argv[4];
	const int Arg = Argc > 5 ? std::atoi(Argv[5]) : 0;
	V3 Eye{-520, -900, 330}, Look{0, 0, 60};
	double Fov = 38;
	const auto Beast_ = [](Beast K, double X, double Y, double YawDeg, Doing D, double Speed, double Phase, int Variant, int Lod, double T = 3)
	{
		Animal A; A.Id = 5; A.Kind = K; A.X = X; A.Z = Y; A.Yaw = (90 - YawDeg) / 57.29578; A.Speed = Speed; A.Phase = Phase; A.Variant = Variant; A.Mood[0] = 0; A.Mood[static_cast<int>(D)] = 1;
		Piece P[PIECES]; Pose(A, T, P); PutBeast(P, K, Variant, Lod);
	};
	if (What == "beasts")
	{
		Beast_(Beast::Deer, 0.2, 0.9, 0, Doing::Alert, 0, 0, 0, Arg); Beast_(Beast::Deer, 2.5, 1.1, -20, Doing::Graze, 0, 0, 1, Arg); Beast_(Beast::Boar, -1.9, 0.5, 10, Doing::Threat, 0, 0, 0, Arg);
		Beast_(Beast::Dog, 1.35, -0.9, 0, Doing::Threat, 0, 0, 0, Arg); Beast_(Beast::Dog, 2.7, -1.0, 20, Doing::Walk, 1.4, 0.2, 1, Arg); Beast_(Beast::Fox, -0.2, -1.1, 0, Doing::Walk, 1.2, 0.3, 0, Arg); Beast_(Beast::Rabbit, -1.25, -1.6, 15, Doing::Alert, 0, 0, 0, Arg); Beast_(Beast::Rat, -0.7, -2.1, 5, Doing::Walk, 0.6, 0.1, 0, Arg);
		Eye = {-100, -1000, 210}; Look = {45, 0, 58}; Fov = 34;
	}
	else if (What == "one") { const Beast K = static_cast<Beast>(Arg); const double Z = FrameOf(K).Stand; Beast_(K, 0, 0, 0, Doing::Alert, 0, 0, 0, 0); Eye = {Z * 2.0, -Z * 4.2, Z * 1.7}; Look = {Z * 0.1, 0, Z * 0.85}; Fov = 34; if (Argc > 6) { const double M = std::atof(Argv[6]); Eye = {M * 55, -M * 80, Z * 0.4 + 90}; Look = {Z * 0.2, 0, Z * 0.9}; Fov = 60; } }
	else if (What == "gaits")
	{
		const Beast K = static_cast<Beast>(Arg); const double Z = FrameOf(K).Stand / 80;
		for (int I = 0; I < 6; ++I) { Beast_(K, (I - 2.5) * 2.3 * Z, 1.4 * Z, 0, Doing::Walk, 1.2 * Z, I / 6.0, 1, 0); Beast_(K, (I - 2.5) * 2.3 * Z, -1.4 * Z, 0, Doing::Run, 10 * Z, I / 6.0, 1, 0); }
		Eye = {0, -1500 * Z, 420 * Z}; Look = {0, 0, 55 * Z}; Fov = 48;
	}
	else if (What == "moods")
	{
		const Beast K = static_cast<Beast>(Arg); const double Z = FrameOf(K).Stand / 80; const Doing D[] = {Doing::Graze, Doing::Alert, Doing::Threat, Doing::Rest, Doing::Bite};
		for (int I = 0; I < 5; ++I) Beast_(K, (I - 2.5) * 2.2 * Z, 0, 0, D[I], 0, 0, 0, 0);
		Piece P[PIECES]; PoseDead(K, 2.6 * 2.2 * Z, 0, 0, 1.57, 1, false, P); PutBeast(P, K, 0, 0);
		Eye = {0, -1300 * Z, 420 * Z}; Look = {0, 0, 45 * Z}; Fov = 50;
	}
	else if (What == "birds")
	{
		for (int K = 0; K < 4; ++K)
		{
			const Bird B = static_cast<Bird>(K); const double X = (K - 1.5) * 95;
			Wing A; A.Folded = true; A.At = Turned(-0.5, 0, 0, {X, -40, 0}); PutBird(B, A, Arg);
			Wing F; F.Beat = 0.35; F.At = Turned(-0.9, 0.1, 0.25, {X, 40, 95}); PutBird(B, F, Arg);
		}
		Eye = {0, -520, 130}; Look = {0, 0, 55}; Fov = 40;
	}
	else if (What == "flock")
	{
		Birds B; B.Id = 9; B.Kind = Bird::Starling; B.Count = 24; B.State = Flock::Feed; B.R = 3; Flocks F; F.Set(B); B.State = Flock::Fly; B.To = Flock::Feed; B.X0 = 0; B.X = 60; B.Seconds = 5; B.Up = true; F.Set(B);
		for (int I = 0; I < B.Count; ++I) PutBird(B.Kind, PoseBird(F.All[9], I, 0.4 + Arg * 0.3, [](double, double) { return 0.0; }), 0);
		Eye = {300, -1500, 200}; Look = {300, 0, 350}; Fov = 55;
	}
	else if (What == "prints")   // hooves, paws and boots, from standing height
	{
		for (int K = 0; K < static_cast<int>(Print::Count); ++K) for (int I = 0; I < 3; ++I) { Axes At{}; At.O = {I * 160.0 - 160, K * 70.0 - 70, 0}; Put(PrintShape(static_cast<Print>(K)), At); }
		Eye = {-230, -190, 170}; Look = {0, 0, 0}; Fov = 50;
	}
	else if (What.rfind("scene", 0) == 0)
	{
		Put(SceneShape(static_cast<Scene>(Arg)), Axes{});
		Eye = {-560, -760, 420}; Look = {0, 0, 40}; Fov = 44;
	}
	const V3 Sun = Unit({-0.45, -0.75, 0.75});
	// the sun's own view, for shadows
	const int Sm = 2048; const double Reach = 900;
	const V3 Sx = Unit(Cross({0, 0, 1}, Sun)), Sy = Cross(Sun, Sx);
	std::vector<float> Shade(Sm * Sm, -1e9f);
	const auto ToSun = [&](V3 P) { return V3{(Dot(P, Sx) / Reach * 0.5 + 0.5) * Sm, (Dot(P, Sy) / Reach * 0.5 + 0.5) * Sm, Dot(P, Sun)}; };
	const auto Fill = [](const V3* P, int Wd, int Ht, auto&& Each)
	{
		const double Area = (P[1].X - P[0].X) * (P[2].Y - P[0].Y) - (P[1].Y - P[0].Y) * (P[2].X - P[0].X); if (std::fabs(Area) < 1e-9) return;
		const int X0 = std::max(0, int(std::floor(std::min({P[0].X, P[1].X, P[2].X})))), X1 = std::min(Wd - 1, int(std::ceil(std::max({P[0].X, P[1].X, P[2].X})))), Y0 = std::max(0, int(std::floor(std::min({P[0].Y, P[1].Y, P[2].Y})))), Y1 = std::min(Ht - 1, int(std::ceil(std::max({P[0].Y, P[1].Y, P[2].Y}))));
		for (int Y = Y0; Y <= Y1; ++Y) for (int X = X0; X <= X1; ++X)
		{
			const double Px = X + 0.5, Py = Y + 0.5, B1 = ((Px - P[0].X) * (P[2].Y - P[0].Y) - (Py - P[0].Y) * (P[2].X - P[0].X)) / Area, B2 = ((P[1].X - P[0].X) * (Py - P[0].Y) - (P[1].Y - P[0].Y) * (Px - P[0].X)) / Area, B0 = 1 - B1 - B2;
			if (B0 >= -1e-6 && B1 >= -1e-6 && B2 >= -1e-6) Each(X, Y, B0, B1, B2);
		}
	};
	for (const Tri3& T : Scene_) { V3 P[3]; for (int K = 0; K < 3; ++K) P[K] = ToSun(T.P[K]); Fill(P, Sm, Sm, [&](int X, int Y, double A, double B, double C) { float& D = Shade[Y * Sm + X]; D = std::max(D, float(A * P[0].Z + B * P[1].Z + C * P[2].Z)); }); }
	const auto Lit = [&](V3 P) { const V3 Q = ToSun(P); double L = 0; for (int J = -1; J <= 1; ++J) for (int I = -1; I <= 1; ++I) { const int X = int(Q.X) + I, Y = int(Q.Y) + J; L += X < 0 || Y < 0 || X >= Sm || Y >= Sm || Shade[Y * Sm + X] < Q.Z + 2.0 ? 1 : 0; } return L / 9; };

	const int Wd = W * S, Ht = H * S;
	const V3 Fwd = Unit(Sub(Look, Eye)), Right = Unit(Cross({0, 0, 1}, Fwd)), Up = Cross(Fwd, Right);   // left handed: right is +Y when looking along +X
	const double F = 0.5 * Wd / std::tan(Fov / 2 / 57.29578);
	std::vector<float> Depth(Wd * Ht, 1e9f); std::vector<V3> Pix(Wd * Ht);
	for (int Y = 0; Y < Ht; ++Y) for (int X = 0; X < Wd; ++X)   // sky and ground
	{
		const V3 D = Unit({Fwd.X + Right.X * (X - Wd / 2.0) / F + Up.X * (Ht / 2.0 - Y) / F, Fwd.Y + Right.Y * (X - Wd / 2.0) / F + Up.Y * (Ht / 2.0 - Y) / F, Fwd.Z + Right.Z * (X - Wd / 2.0) / F + Up.Z * (Ht / 2.0 - Y) / F});
		V3 C{0.42 + 0.25 * (1 - D.Z), 0.52 + 0.2 * (1 - D.Z), 0.68};
		if (D.Z < -1e-4) { const double T = -Eye.Z / D.Z; const V3 P{Eye.X + D.X * T, Eye.Y + D.Y * T, 0}; const double L = Lit(P), N = 0.9 + 0.2 * Hash01(uint32_t(int(P.X / 3) + 5000), uint32_t(int(P.Y / 3) + 5000)), Far = std::min(1.0, T / 6000); const V3 G{0.105 * N, 0.115 * N, 0.055 * N}; const double E = 0.4 + 1.5 * L * Sun.Z; C = {G.X * E * (1 - Far) + C.X * Far, G.Y * E * (1 - Far) + C.Y * Far, G.Z * E * 1.1 * (1 - Far) + C.Z * Far}; }
		Pix[Y * Wd + X] = C;
	}
	for (const Tri3& T : Scene_)
	{
		if (Dot(Cross(Sub(T.P[1], T.P[0]), Sub(T.P[2], T.P[0])), Sub(Eye, T.P[0])) > 0) continue;   // seen from behind, as Unreal culls it
		V3 P[3]; bool Behind = false; for (int K = 0; K < 3; ++K) { const V3 D = Sub(T.P[K], Eye); const double Z = Dot(D, Fwd); if (Z < 1) Behind = true; P[K] = {Wd / 2.0 + Dot(D, Right) / Z * F, Ht / 2.0 - Dot(D, Up) / Z * F, 1 / Z}; } if (Behind) continue;
		Fill(P, Wd, Ht, [&](int X, int Y, double A, double B, double C)
		{
			const double Iz = A * P[0].Z + B * P[1].Z + C * P[2].Z, Z = 1 / Iz; float& D = Depth[Y * Wd + X]; if (Z >= D) return; D = float(Z);
			const double Q[3] = {A * P[0].Z * Z, B * P[1].Z * Z, C * P[2].Z * Z}; V3 N{}, W3{}, L3{}; double Col[4] = {0, 0, 0, 0};
			for (int K = 0; K < 3; ++K) { N = {N.X + T.N[K].X * Q[K], N.Y + T.N[K].Y * Q[K], N.Z + T.N[K].Z * Q[K]}; W3 = {W3.X + T.P[K].X * Q[K], W3.Y + T.P[K].Y * Q[K], W3.Z + T.P[K].Z * Q[K]}; L3 = {L3.X + T.L[K].X * Q[K], L3.Y + T.L[K].Y * Q[K], L3.Z + T.L[K].Z * Q[K]}; for (int J = 0; J < 4; ++J) Col[J] += T.C[K][J] * Q[K]; }
			N = Unit(N);
			{
				const double Furry = std::clamp((Col[3] - 0.6) * 4, 0.0, 1.0) * (Col[3] < 1.5 ? 1 : 0), Close = std::clamp(1 - Z / 2600, 0.0, 1.0), G0 = Hair(L3), S0 = 0.22;
				for (int J = 0; J < 3; ++J) Col[J] *= 1 + (G0 - 0.5) * 0.75 * Furry * Close;
				V3 G{Hair({L3.X + S0, L3.Y, L3.Z}) - Hair({L3.X - S0, L3.Y, L3.Z}), Hair({L3.X, L3.Y + S0, L3.Z}) - Hair({L3.X, L3.Y - S0, L3.Z}), Hair({L3.X, L3.Y, L3.Z + S0}) - Hair({L3.X, L3.Y, L3.Z - S0})};
				const double D = Dot(N, G); N = Unit({N.X - (G.X - N.X * D) * 0.35 * Furry * Close, N.Y - (G.Y - N.Y * D) * 0.35 * Furry * Close, N.Z - (G.Z - N.Z * D) * 0.35 * Furry * Close});
			}
			const V3 V = Unit(Sub(Eye, W3)), Hv = Unit({V.X + Sun.X, V.Y + Sun.Y, V.Z + Sun.Z}); const double L = Lit({W3.X + N.X * 1.5, W3.Y + N.Y * 1.5, W3.Z + N.Z * 1.5}) * std::max(0.0, Dot(N, Sun)), Sky = 0.30 + 0.28 * N.Z, Rough = std::clamp(Col[3], 0.05, 1.0);
			const double Rim = std::pow(1 - std::max(0.0, Dot(N, V)), 4) * 0.5, Spec = L * std::pow(std::max(0.0, Dot(N, Hv)), 2 / (Rough * Rough * Rough * Rough) ) * (1 - Rough) * 2.0; const double E = 1.5 * L + Sky;
			Pix[Y * Wd + X] = {Col[0] * (E * 1.06 + Rim) + Spec + 0.02 * Rim, Col[1] * (E + Rim) + Spec + 0.02 * Rim, Col[2] * (E * 0.98 + Rim) + Spec + 0.02 * Rim};
		});
	}
	FILE* Out = std::fopen(Argv[1], "wb"); if (!Out) return 1; std::fprintf(Out, "P6\n%d %d\n255\n", W, H);
	for (int Y = 0; Y < H; ++Y) for (int X = 0; X < W; ++X)
	{
		double C[3] = {0, 0, 0}; for (int J = 0; J < S; ++J) for (int I = 0; I < S; ++I) { const V3& P = Pix[(Y * S + J) * Wd + X * S + I]; const double Q[3] = {P.X, P.Y, P.Z}; for (int K = 0; K < 3; ++K) { const double A = Q[K] * 1.05; C[K] += std::clamp(A * (2.51 * A + 0.03) / (A * (2.43 * A + 0.59) + 0.14), 0.0, 1.0); } }
		unsigned char B[3]; for (int K = 0; K < 3; ++K) B[K] = static_cast<unsigned char>(255 * std::pow(C[K] / (S * S), 1 / 2.2) + 0.5); std::fwrite(B, 1, 3, Out);
	}
	std::fclose(Out); std::printf("%zu triangles, %d the wrong way round\n", Scene_.size(), Wrong); return 0;
}
