// Draws downtown as the city code builds it, without Unreal: a small path tracer with a plain sun and sky.
// The shapes, the placing and the wall and glass shaders are the ones the game uses. The light, the ground, the
// cars and the trees are stand-ins, so this shows shape and surface, not what the game's own light will look like.
// usage: see run.sh
#include "hlsl.h"
#include "shaders.inc"
#include "Z1CityBreak.h"
#include "Z1CityKit.h"
#include "Z1CityInside.h"
#include "Z1Models.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <thread>

using namespace z1;
using namespace z1::city;

enum Mat : uint8_t { MCity, MGlass, MBroken, MGround, MCar, MLeaf, MDark };

struct TriRec { float3 A, E1, E2; float3 N[3]; float2 UV[3]; float2 What; float3 C[3]; float G[3]; Mat M; };
struct Node { float3 Lo, Hi; int32_t Left, Count; };

static std::vector<TriRec> Tris;
static std::vector<Node> Nodes;
static std::vector<uint8_t> Surface;
static World Map;

static void AddMesh(const Mesh& M, const Placed* At, Mat Kind)
{
	const double Cy = At ? std::cos(At->Yaw / 57.29577951308232) : 1, Sy = At ? std::sin(At->Yaw / 57.29577951308232) : 0;
	const double Cr = At ? std::cos(At->Roll / 57.29577951308232) : 1, Sr = At ? std::sin(At->Roll / 57.29577951308232) : 0, Cp = At ? std::cos(At->Pitch / 57.29577951308232) : 1, Sp = At ? std::sin(At->Pitch / 57.29577951308232) : 0;
	auto Turn = [&](double X0, double Y0, double Z0) { const double Y = Y0 * Cr + Z0 * Sr, Z1 = Z0 * Cr - Y0 * Sr, X = X0 * Cp - Z1 * Sp; const float Z = float(X0 * Sp + Z1 * Cp); return mk3(float(X * Cy - Y * Sy), float(X * Sy + Y * Cy), Z); };
	for (int32_t T = 0; T < M.Triangles(); ++T)
	{
		TriRec R;
		float3 P[3];
		for (int K = 0; K < 3; ++K)
		{
			const Vert& V = M.Verts[M.Tris[T * 3 + K]];
			P[K] = At ? Turn(V.X * At->Sx, V.Y * At->Sy, V.Z * At->Sz) + mk3(float(At->X * 100), float(At->Z * 100), float(At->Y * 100)) : mk3(V.X, V.Y, V.Z);
			R.N[K] = hl::normalize(At ? Turn(V.Nx / At->Sx, V.Ny / At->Sy, V.Nz / At->Sz) : mk3(V.Nx, V.Ny, V.Nz));
			R.UV[K] = mk2(V.U, V.V);
			R.G[K] = V.Grime;
			R.What = mk2(V.Kind, V.Gloss);
			R.C[K] = mk3(V.R, V.G, V.B);
		}
		R.A = P[0]; R.E1 = P[1] - P[0]; R.E2 = P[2] - P[0]; R.M = Kind;
		Tris.push_back(R);
	}
}

static void AddModel(const models::Mesh& M, const Placed& At, float3 C0, float3 C1, Mat K0, Mat K1)
{
	Mesh Out;
	for (const models::Vertex& V : M.Verts) Out.Verts.push_back({V.X, V.Y, V.Z, V.Nx, V.Ny, V.Nz, V.U, V.V, 0, 0.6f, V.Shade, V.Shade, V.Shade, 0.4f});
	for (int S = 0; S < 2; ++S)
	{
		Mesh One = Out;
		for (int32_t T = 0; T < M.Triangles(); ++T) if ((M.Slots[T] ? 1 : 0) == S) { for (int K = 0; K < 3; ++K) One.Tris.push_back(M.Tris[T * 3 + K]); One.Slots.push_back(0); }
		const size_t From = Tris.size();
		AddMesh(One, &At, S ? K1 : K0);
		for (size_t I = From; I < Tris.size(); ++I) for (float3& C : Tris[I].C) C = C * (S ? C1 : C0);
	}
}

// ------------------------------------------------------------------------------------------------ rays

static void Build(int32_t At, int32_t From, int32_t To, std::vector<float3>& Mid)
{
	float3 Lo = mk3(1e30f, 1e30f, 1e30f), Hi = -Lo, Ml = Lo, Mh = Hi;
	for (int32_t I = From; I < To; ++I)
	{
		for (const float3& P : {Tris[I].A, Tris[I].A + Tris[I].E1, Tris[I].A + Tris[I].E2}) for (int K = 0; K < 3; ++K) { Lo[K] = std::min(Lo[K], P[K]); Hi[K] = std::max(Hi[K], P[K]); }
		for (int K = 0; K < 3; ++K) { Ml[K] = std::min(Ml[K], Mid[I][K]); Mh[K] = std::max(Mh[K], Mid[I][K]); }
	}
	Nodes[At].Lo = Lo; Nodes[At].Hi = Hi;
	if (To - From <= 4) { Nodes[At].Left = From; Nodes[At].Count = To - From; return; }
	int Best = -1, BestAt = 0; float BestCost = 1e30f;
	constexpr int Bins = 12;
	for (int K = 0; K < 3; ++K)
	{
		if (Mh[K] - Ml[K] < 1e-4f) continue;
		float3 Bl[Bins], Bh[Bins]; int Bn[Bins] = {};
		for (int I = 0; I < Bins; ++I) { Bl[I] = mk3(1e30f, 1e30f, 1e30f); Bh[I] = -Bl[I]; }
		const float Sc = Bins * 0.9999f / (Mh[K] - Ml[K]);
		for (int32_t I = From; I < To; ++I)
		{
			const int B = int((Mid[I][K] - Ml[K]) * Sc); ++Bn[B];
			for (const float3& P : {Tris[I].A, Tris[I].A + Tris[I].E1, Tris[I].A + Tris[I].E2}) for (int Q = 0; Q < 3; ++Q) { Bl[B][Q] = std::min(Bl[B][Q], P[Q]); Bh[B][Q] = std::max(Bh[B][Q], P[Q]); }
		}
		auto Area = [](float3 A, float3 B) { const float3 D = B - A; return D.x < 0 ? 0.f : D.x * D.y + D.y * D.z + D.z * D.x; };
		float Ra[Bins]; int Rn[Bins]; float3 L = mk3(1e30f, 1e30f, 1e30f), H = -L; int N = 0;
		for (int I = Bins - 1; I > 0; --I) { for (int Q = 0; Q < 3; ++Q) { L[Q] = std::min(L[Q], Bl[I][Q]); H[Q] = std::max(H[Q], Bh[I][Q]); } N += Bn[I]; Ra[I] = Area(L, H); Rn[I] = N; }
		L = mk3(1e30f, 1e30f, 1e30f); H = -L; N = 0;
		for (int I = 0; I < Bins - 1; ++I)
		{
			for (int Q = 0; Q < 3; ++Q) { L[Q] = std::min(L[Q], Bl[I][Q]); H[Q] = std::max(H[Q], Bh[I][Q]); } N += Bn[I];
			if (!N || !Rn[I + 1]) continue;
			const float Cost = Area(L, H) * N + Ra[I + 1] * Rn[I + 1];
			if (Cost < BestCost) { BestCost = Cost; Best = K; BestAt = I; }
		}
	}
	int32_t Cut = (From + To) / 2;
	if (Best >= 0)
	{
		const float Sc = Bins * 0.9999f / (Mh[Best] - Ml[Best]);
		int32_t I = From, J = To - 1;
		while (I <= J) { if (int((Mid[I][Best] - Ml[Best]) * Sc) <= BestAt) ++I; else { std::swap(Tris[I], Tris[J]); std::swap(Mid[I], Mid[J]); --J; } }
		Cut = I;
	}
	const int32_t L = int32_t(Nodes.size());
	Nodes.push_back({}); Nodes.push_back({});
	Nodes[At].Left = L; Nodes[At].Count = 0;
	Build(L, From, Cut, Mid); Build(L + 1, Cut, To, Mid);
}

struct Hit { float T = 1e30f; int32_t I = -1; float U = 0, V = 0; };

static bool Trace(float3 O, float3 D, Hit& H, bool bAny)
{
	const float3 Inv = mk3(1 / (std::fabs(D.x) < 1e-9f ? 1e-9f : D.x), 1 / (std::fabs(D.y) < 1e-9f ? 1e-9f : D.y), 1 / (std::fabs(D.z) < 1e-9f ? 1e-9f : D.z));
	int32_t Stack[96], Top = 0;
	Stack[Top++] = 0;
	while (Top)
	{
		const Node& N = Nodes[Stack[--Top]];
		const float3 A = (N.Lo - O) * Inv, B = (N.Hi - O) * Inv;
		const float T0 = std::max({std::min(A.x, B.x), std::min(A.y, B.y), std::min(A.z, B.z), 0.f}), T1 = std::min({std::max(A.x, B.x), std::max(A.y, B.y), std::max(A.z, B.z), H.T});
		if (T0 > T1) continue;
		if (!N.Count)
		{
			// nearer child last on the stack
			const Node& L = Nodes[N.Left]; const Node& R = Nodes[N.Left + 1];
			const bool bSwap = hl::dot((L.Lo + L.Hi) - (R.Lo + R.Hi), D) < 0;
			Stack[Top++] = bSwap ? N.Left + 1 : N.Left; Stack[Top++] = bSwap ? N.Left : N.Left + 1;
			continue;
		}
		for (int32_t I = N.Left; I < N.Left + N.Count; ++I)
		{
			const TriRec& R = Tris[I];
			const float3 P = hl::cross(D, R.E2); const float Det = hl::dot(R.E1, P);
			if (std::fabs(Det) < 1e-9f) continue;
			// one-sided, as in Unreal: Det's sign says which face is seen
			if (Det > 0 && !bAny) continue;
			const float3 S = O - R.A; const float U = hl::dot(S, P) / Det;
			if (U < 0 || U > 1) continue;
			const float3 Q = hl::cross(S, R.E1); const float V = hl::dot(D, Q) / Det;
			if (V < 0 || U + V > 1) continue;
			const float T = hl::dot(R.E2, Q) / Det;
			if (T > 0.02f && T < H.T) { H.T = T; H.I = I; H.U = U; H.V = V; if (bAny) return true; }
		}
	}
	return H.I >= 0;
}

// ------------------------------------------------------------------------------------------------ light

static float3 SunDir, SunCol;
static float SkyUp = 1.7f;
static float Fill = 0;  // indoors: light that has bounced about too often to follow, as a fixed glow
static float3 Sky(float3 D, bool bSeen)
{
	const float Up = std::max(D.z, 0.f);
	float3 C = hl::lerp(mk3(0.62f, 0.66f, 0.70f), mk3(0.16f, 0.27f, 0.50f), std::pow(Up, 0.55f));
	// thin high cloud
	if (D.z > 0.02f)
	{
		const float X = D.x / D.z * 1.3f, Y = D.y / D.z * 1.3f;
		float N = 0, A = 0.5f, Fx = X, Fy = Y;
		for (int I = 0; I < 5; ++I)
		{
			auto H = [](float A0, float B0) { const float S = std::sin(A0 * 127.1f + B0 * 311.7f) * 43758.5f; return S - std::floor(S); };
			const float Ix = std::floor(Fx), Iy = std::floor(Fy); float Qx = Fx - Ix, Qy = Fy - Iy; Qx = Qx * Qx * (3 - 2 * Qx); Qy = Qy * Qy * (3 - 2 * Qy);
			N += A * hl::lerp(hl::lerp(H(Ix, Iy), H(Ix + 1, Iy), Qx), hl::lerp(H(Ix, Iy + 1), H(Ix + 1, Iy + 1), Qx), Qy);
			A *= 0.5f; Fx = Fx * 2.1f + 3; Fy = Fy * 2.1f + 7;
		}
		C = hl::lerp(C, mk3(0.80f, 0.80f, 0.80f), hl::smoothstep(0.42f, 0.8f, N) * std::min(1.f, D.z * 5) * 0.75f);
	}
	C = C * SkyUp;
	if (bSeen) C = C + SunCol * 0.6f * std::pow(std::max(hl::dot(D, SunDir), 0.f), 600.f);
	return C;
}

struct Rand
{
	uint32_t S;
	float Next() { S ^= S << 13; S ^= S >> 17; S ^= S << 5; return (S >> 8) * (1.f / 16777216.f); }
};

static float3 Around(float3 N, float U, float V)
{
	const float3 T = hl::normalize(hl::cross(std::fabs(N.z) < 0.9f ? mk3(0, 0, 1) : mk3(1, 0, 0), N)), B = hl::cross(N, T);
	const float R = std::sqrt(U), A = 6.2831853f * V;
	return hl::normalize(T * (R * std::cos(A)) + B * (R * std::sin(A)) + N * std::sqrt(std::max(0.f, 1 - U)));
}

struct Skinned { float3 C, N; float Rough, Metal, Spec; };

static float Hash1(float A, float B) { const float S = std::sin(A * 12.99f + B * 78.23f) * 43758.55f; return S - std::floor(S); }
static float Smooth(float X, float Y)
{
	const float Ix = std::floor(X), Iy = std::floor(Y); float U = X - Ix, V = Y - Iy; U = U * U * (3 - 2 * U); V = V * V * (3 - 2 * V);
	return hl::lerp(hl::lerp(Hash1(Ix, Iy), Hash1(Ix + 1, Iy), U), hl::lerp(Hash1(Ix, Iy + 1), Hash1(Ix + 1, Iy + 1), U), V);
}

static Skinned Shade(const TriRec& R, const Hit& H, float3 P, float3 Eye)
{
	Skinned S;
	const float W = 1 - H.U - H.V;
	S.N = hl::normalize(R.N[0] * W + R.N[1] * H.U + R.N[2] * H.V);
	S.Spec = 0.5f; S.Metal = 0;
	if (R.M == MCity)
	{
		const float Gr = R.G[0] * W + R.G[1] * H.U + R.G[2] * H.V;
		const float4 C = CITY_COLOUR(P, S.N, Eye, R.What, R.C[0] * W + R.C[1] * H.U + R.C[2] * H.V, Gr, 0);
		S.C = C.xyz; S.Rough = C.w; S.Metal = CITY_METAL(R.What);
		S.N = CITY_NORMAL(P, S.N, Eye, R.What);
		return S;
	}
	if (R.M == MGlass || R.M == MBroken)
	{
		const float2 UV = R.UV[0] * W + R.UV[1] * H.U + R.UV[2] * H.V;
		const float4 C = GLASS_COLOUR(P, S.N, Eye, UV, R.M == MBroken, 0);
		S.C = C.xyz; S.Rough = C.w; S.Spec = GLASS_SPECULAR(R.M == MBroken);
		return S;
	}
	if (R.M == MGround)
	{
		const float X = P.x * 0.01f, Y = P.y * 0.01f;
		const int32_t Cx = std::clamp(int32_t(X + MAP_HALF), 0, MAP_N - 1), Cz = std::clamp(int32_t(Y + MAP_HALF), 0, MAP_N - 1);
		const int32_t K = Surface[Cz * MAP_N + Cx];
		const float Big = Smooth(X / 6, Y / 6) * 0.6f + Smooth(X / 1.7f, Y / 1.7f) * 0.4f, Grain = Smooth(X * 30, Y * 30);
		if (K == 1 || K == 2)
		{
			S.C = mk3(0.052f, 0.051f, 0.050f) * (0.7f + 0.5f * Big + 0.35f * Grain);
			const float Crack = std::fabs(Smooth(X / 2.3f + 9, Y / 2.3f) + 0.5f * Smooth(X * 1.1f, Y * 1.1f) - 0.75f);
			if (Crack < 0.006f) S.C = S.C * 0.4f;
		}
		else if (K == 4)
		{
			S.C = mk3(0.175f, 0.170f, 0.158f) * (0.7f + 0.45f * Big + 0.25f * Grain);
			const float Jx = X / 1.5f - std::floor(X / 1.5f), Jy = Y / 1.5f - std::floor(Y / 1.5f);
			if (Jx < 0.014f || Jy < 0.014f) S.C = S.C * 0.4f;
			S.C = S.C * (0.85f + 0.25f * Hash1(std::floor(X / 1.5f), std::floor(Y / 1.5f)));
		}
		else S.C = hl::lerp(mk3(0.06f, 0.085f, 0.028f), mk3(0.12f, 0.10f, 0.05f), Big) * (0.7f + 0.6f * Grain);
		S.Rough = 0.9f;
		return S;
	}
	S.C = R.C[0]; S.Rough = R.M == MCar ? 0.35f : 0.9f; S.Spec = R.M == MCar ? 0.5f : 0.1f;
	return S;
}

static float3 Radiance(float3 O, float3 D, Rand& R)
{
	float3 Sum = mk3(0, 0, 0), Tint = mk3(1, 1, 1);
	const float3 Eye = O;
	for (int Bounce = 0; Bounce < 4; ++Bounce)
	{
		Hit H;
		if (!Trace(O, D, H, false)) { Sum = Sum + Tint * Sky(D, Bounce == 0); break; }
		const float3 P = O + D * H.T;
		const Skinned S = Shade(Tris[H.I], H, P, Bounce == 0 ? Eye : O);
		const float3 Ng = hl::normalize(hl::cross(Tris[H.I].E1, Tris[H.I].E2)) ;
		const float3 Face = hl::dot(Ng, D) > 0 ? -Ng : Ng;
		const float3 From = P + Face * 0.05f;
		float3 N = S.N; if (hl::dot(N, D) > -0.02f) N = Face;
		const float Cos = std::max(-hl::dot(D, N), 0.f), F0 = 0.08f * S.Spec, Fr = F0 + (1 - F0) * std::pow(1 - Cos, 5.f) * (1 - S.Rough * 0.8f) * (S.Spec > 0 ? 1.f : 0.f);
		const float Pm = std::clamp(S.Metal + Fr, 0.f, 1.f);
		const bool bMirror = R.Next() < std::max(Pm, 0.08f) && Pm > 0.001f;
		const float Chance = Pm > 0.001f ? std::max(Pm, 0.08f) : 0.f;
		// sun
		const float Sd = hl::dot(N, SunDir);
		if (Sd > 0 && hl::dot(Face, SunDir) > 0)
		{
			Hit Sh; const float3 J = Around(SunDir, 0.00003f * R.Next(), R.Next());
			if (!Trace(From, J, Sh, true))
			{
				Sum = Sum + Tint * S.C * (1 - S.Metal * 0.8f) * SunCol * Sd * (bMirror ? 0.f : 1.f / (1 - Chance));
				if (!bMirror || true)
				{
					const float3 Hv = hl::normalize(SunDir - D); const float A = S.Rough * S.Rough, A2 = A * A + 1e-4f, Nh = std::max(hl::dot(N, Hv), 0.f), Dn = Nh * Nh * (A2 - 1) + 1;
					Sum = Sum + Tint * SunCol * hl::lerp(mk3(F0, F0, F0), S.C, S.Metal) * std::min(A2 / (4 * Dn * Dn), 30.f) * Sd * 0.6f;
				}
			}
		}
		if (Fill > 0 && Bounce >= 1 && !bMirror) { Sum = Sum + Tint * S.C * Fill * (1 / (1 - Chance)); if (Bounce >= 2) break; }
		if (bMirror)
		{
			const float3 M = Around(N, S.Rough * S.Rough * S.Rough * R.Next(), R.Next());
			D = hl::normalize(D - M * 2 * hl::dot(D, M));
			if (hl::dot(D, Face) <= 0.01f) break;
			Tint = Tint * hl::lerp(mk3(Fr, Fr, Fr), S.C + mk3(Fr, Fr, Fr), S.Metal) * (1 / Chance);
		}
		else
		{
			Tint = Tint * S.C * (1 - S.Metal * 0.6f) * (1 / (1 - Chance));
			D = Around(N, R.Next(), R.Next());
			if (hl::dot(D, Face) <= 0.001f) break;
		}
		O = From;
		if (Bounce > 1) { const float Q = std::min(0.9f, std::max({Tint.x, Tint.y, Tint.z})); if (R.Next() > Q) break; Tint = Tint * (1 / Q); }
	}
	return Sum;
}

// ------------------------------------------------------------------------------------------------ scene

static std::string Dir;
static std::vector<uint8_t> Bin(const char* Name) { std::ifstream F(Dir + "/" + Name, std::ios::binary); return {std::istreambuf_iterator<char>(F), {}}; }

int main(int argc, char** argv)
{
	if (argc < 12) { std::printf("usage: preview <fixtures> <out.ppm> <width> <height> <samples> eyeX eyeY eyeZ lookX lookY lookZ [fov] [sunHour] [reach] [lod]   (game metres)\n"); return 1; }
	Dir = argv[1];
	const int W = std::atoi(argv[3]), Hh = std::atoi(argv[4]), Spp = std::atoi(argv[5]);
	auto Arg = [&](int I, double Or) { return argc > I ? std::atof(argv[I]) : Or; };
	const double Ex = Arg(6, 0), Ey = Arg(7, 0), Ez = Arg(8, 0), Lx = Arg(9, 0), Ly = Arg(10, 0), Lz = Arg(11, 0), Fov = Arg(12, 65), Reach = Arg(14, 160);
	const int ForceLod = int(Arg(15, -1));
	{
		const double Hour = Arg(13, 10), Az = (Hour - 12) * 0.32 + 0.9, El = 0.62 - 0.04 * std::fabs(Hour - 12);
		SunDir = mk3(float(std::sin(Az) * std::cos(El)), float(std::cos(Az) * std::cos(El)), float(std::sin(El)));
		SunCol = mk3(4.2f, 3.7f, 3.0f);
	}
	const auto Hb = Bin("height.bin"), Nav = Bin("nav.bin"); Surface = Bin("surface.bin");
	Map.Height.assign(reinterpret_cast<const float*>(Hb.data()), reinterpret_cast<const float*>(Hb.data() + Hb.size()));
	{ std::ifstream F(Dir + "/city-buildings.txt"); Building B; while (F >> B.Id >> B.Type >> B.Cx >> B.Cz >> B.W >> B.D >> B.Floors >> B.Face >> B.Seed >> B.BaseY >> B.NodeBase >> B.Site) Map.Buildings.push_back(B); }
	Map.NodeCount = int32_t(Nav.size() / 9);
	Map.LoadNav(Nav.data(), Nav.size());

	std::vector<Plan> Plans; std::vector<Prop> Props; std::vector<Placed> Put;
	for (const Building& B : Map.Buildings) if (Draws(B.Type)) Plans.push_back(Survey(Map, B));
	{
		std::ifstream F(Dir + "/city-props.txt"); std::string M; Prop P;
		while (F >> M >> P.X >> P.Y >> P.Z >> P.Rot)
		{
			for (int32_t K = 0; K < int32_t(Part::Count); ++K) if ("SM_" + M == Info(Part(K)).Slot) P.What = Part(K);
			if (M == "street_lamp") P.What = Part::Lamp;
			Props.push_back(P);
		}
	}
	std::vector<Shard> Air;
	std::vector<Leaf> Doors = HangDoors(Map, Plans);
	if (const char* Break = std::getenv("Z1_BREAK"))  // "x z radius seconds": windows and doors round there give, that long ago
	{
		double Bx = 0, Bz = 0, Br = 0, Ago = 0; std::sscanf(Break, "%lf %lf %lf %lf", &Bx, &Bz, &Br, &Ago);
		for (Leaf& L : Doors) if (std::hypot(L.X - Bx, L.Z - Bz) < Br) { Map.SetEdge(L.Node, L.Dir, Edge::DOOR_OPEN); L.bOpen = L.bBroken = true; Splinter(Air, L, 5u); for (double T = 0; T < Ago; T += 0.01) Swing(L, 0.01); }
		for (const Plan& P : Plans) for (int32_t Side = 0; Side < 4; ++Side) for (int32_t Fl = 0; Fl < P.Floors; ++Fl) for (int32_t S = 0; S < P.Len(Side); ++S)
		{
			if (!IsWindow(P.Kind(Side, Fl, S)) || Hash(P.Seed, uint32_t(S), uint32_t(Side * 40 + Fl)) % 3 == 0) continue;
			const Frame F = P.Side(Side); const V3 V = F.At(S + 0.5, Fl * FLOOR_H, 0);
			const double X = P.X0 + V.X, Z = P.Z0 + V.Z;
			if (std::hypot(X - Bx, Z - Bz) > Br) continue;
			int32_t Cx, Cz; P.Cell(Side, S, Cx, Cz);
			Map.SetEdge(Map.BNode(Map.Buildings[P.Id], Fl, Cx, Cz), Side, Edge::WINDOW_BROKEN);
			Burst(Air, {X, P.BaseY + V.Y, Z}, F.Ox, F.Oz, P.BaseY + Fl * FLOOR_H, Map.HeightAt(X + F.Ox, Z + F.Oz), 1, uint32_t(S * 31 + Side));
			Spilled(P, Map, Side, Fl, S, Put);
		}
		std::vector<Shard> Kept; for (Shard& S : Air) { bool bHere = true; for (double T = 0; T < Ago && bHere; T += 0.01) bHere = Fly(S, 0.01); if (bHere) Kept.push_back(S); } Air.swap(Kept);
	}
	const auto T0 = std::chrono::steady_clock::now();
	const Mesh PaneMesh = Pane();
	const char* Gallery = std::getenv("Z1_GALLERY");  // "first count": pieces of the kit stood in rows from the eye's target
	bool bIndoors = false;
	for (const Building& Q : Map.Buildings)  // rooms, on the eye's storey and those beside it
	{
		const double Dx = std::max({Q.Cx - MAP_HALF - Ex, 0.0, Ex - Q.Cx - Q.W + MAP_HALF}), Dz = std::max({Q.Cz - MAP_HALF - Ez, 0.0, Ez - Q.Cz - Q.D + MAP_HALF});
		if (std::hypot(Dx, Dz) > 24 || Gallery) continue;
		const Layout L = LayoutRooms(Q);
		const int Fl = std::clamp(int(std::floor((Ey - Q.BaseY) / FLOOR_H)), 0, Q.Floors - 1);
		if (Dx + Dz == 0) { bIndoors = true; Fill = 0.5f; }
		for (int F = std::max(0, Fl - 1); F <= std::min(Q.Floors - 1, Fl + 1); ++F)
		{
			const Mesh In = Inside(Map, Q, L, F);
			const Placed At{Part::Count, 0, Q.Cx - double(MAP_HALF), Q.BaseY, Q.Cz - double(MAP_HALF), 0};
			AddMesh(In, &At, MCity);
			FurnishStorey(Map, Q, L, F, Put);
		}
	}
	if (Gallery)
	{
		int From = 0, Count = 0; std::sscanf(Gallery, "%d %d", &From, &Count);
		int N = 0;
		for (int K = From; K < From + Count && K < int(Part::Count); ++K) for (int V = 0; V < Info(Part(K)).Variants; ++V, ++N)
			Put.push_back({Part(K), uint8_t(V), Lx + (N / 8) * 2.6, Map.HeightAt(Lx, Lz) + (Part(K) == Part::CeilingLamp ? 2.0 : 0.05), Lz + (N % 8) * 1.9, 180});
	}
	std::vector<Claim> Claims;
	{
		std::vector<Car> Cars; std::ifstream F(Dir + "/city-cars.txt"); std::string M; Car C{0, 0, 0, 0, 0};
		while (F >> M >> C.X >> C.Y >> C.Z >> C.Rot) { Cars.push_back(C); ++C.Id; }
		if (!Gallery) TellStories(Map, WholeCity(), Surface.data(), Plans, Cars, Props, Put, Claims);
		if (std::getenv("Z1_LIST")) for (const Placed& P : Put) std::printf("%s %d %.1f %.1f %.1f %.0f %d\n", Info(P.What).Slot, P.Variant, P.X, P.Y, P.Z, P.Yaw, P.Building);
	}
	for (const Plan& P : Plans)
	{
		const double D = std::max(0.0, std::hypot(P.X0 + P.W * 0.5 - Ex, P.Z0 + P.D * 0.5 - Ez) - 14);
		if (D > Reach * 6 || Gallery) continue;
		const int Lod = ForceLod >= 0 ? ForceLod : D < Reach * 0.45 ? 0 : D < Reach ? 1 : 2;
		Mesh S = Shell(P, Lod);
		const Placed At{Part::Count, 0, P.X0, P.BaseY, P.Z0, 0};
		AddMesh(S, &At, MCity);
		for (int32_t Side = 0; Side < 4; ++Side)
		{
			const Frame F = P.Side(Side);
			for (int32_t Fl = 0; Fl < P.Floors; ++Fl) for (int32_t C = 0; C < P.Len(Side); ++C)
			{
				if (!IsWindow(P.Kind(Side, Fl, C))) continue;
				int32_t Cx, Cz; P.Cell(Side, C, Cx, Cz);
				const uint8_t Now = Map.EdgeKind(Map.BNode(Map.Buildings[P.Id], Fl, Cx, Cz), Side);
				if (Now == Edge::WINDOW_BROKEN && D < 60) { const V3 W1 = F.At(C + 0.5, Fl * FLOOR_H, P.Look.Glass); Placed G{Part::Count, 0, P.X0 + W1.X, P.BaseY + W1.Y, P.Z0 + W1.Z, std::atan2(F.Oz, F.Ox) * 57.29577951308232}; if ((C * 7 + Fl * 3 + Side) % 5 >= 2) G.Sy = -1; AddMesh(Shards(0), &G, MCity); }
				if (D < 24 && std::fabs(P.BaseY + (Fl + 0.5) * FLOOR_H - Ey) < 4.9) continue;  // clear panes there
				const V3 V = F.At(C + 0.5, Fl * FLOOR_H, P.Look.Glass);
				const Placed G{Part::Count, 0, P.X0 + V.X, P.BaseY + V.Y, P.Z0 + V.Z, std::atan2(F.Oz, F.Ox) * 57.29577951308232};
				AddMesh(PaneMesh, &G, Now == Edge::WINDOW_BROKEN ? MBroken : MGlass);
			}
		}
		DressBuilding(P, Claims, Put);
	}
	for (const Leaf& L : Doors) if (!Gallery) Put.push_back(Pose(L));
	for (const Shard& S : Air) { const Placed Q{Part::Count, 0, S.P.X, S.P.Y, S.P.Z, S.Yaw, S.Size, S.Size, S.Size, -1, S.Pitch, S.Roll}; AddMesh(ShardMesh(S.bWood), &Q, MCity); }
	if (!Gallery) DressFences(Map, Put);
	DressStreets(Map, WholeCity(), Surface.data(), Plans, Props, Put);
	std::map<int32_t, Mesh> Kit;
	for (const Placed& P : Put)
	{
		const double D = std::hypot(P.X - Ex, P.Z - Ez);
		if (D > std::min(Info(P.What).Seen, Reach * 6)) continue;
		const int Lod = ForceLod >= 0 ? ForceLod : D < 45 ? 0 : D < 120 ? 1 : 2;
		const int32_t Key = int32_t(P.What) * 100 + P.Variant * 4 + Lod;
		if (!Kit.count(Key)) Kit[Key] = Piece(P.What, P.Variant, Lod);
		AddMesh(Kit[Key], &P, MCity);
	}
	{
		std::ifstream F(Dir + "/city-cars.txt"); std::string M; double X, Y, Z, Rot; int N = 0;
		while (F >> M >> X >> Y >> Z >> Rot)
		{
			if (std::hypot(X - Ex, Z - Ez) > Reach) continue;
			const float3 Paints[] = {mk3(0.16f, 0.16f, 0.155f), mk3(0.11f, 0.022f, 0.018f), mk3(0.03f, 0.05f, 0.085f), mk3(0.21f, 0.20f, 0.175f)};
			const double Long = M == "car_van" ? 5.1 : 4.6;
			Placed B{Part::Count, 0, X, Y + 0.55, Z, 90 - Rot * 57.29577951308232, Long, 1.8, 0.75};
			AddModel(models::CarBody(), B, Paints[N++ % 4], mk3(0.02f, 0.02f, 0.02f), MCar, MCar);
			B.Y = Y + 1.18; B.Sx = Long * 0.55; B.Sy = 1.55; B.Sz = 0.6;
			AddModel(models::CarCab(), B, mk3(0.02f, 0.025f, 0.028f), mk3(0.02f, 0.025f, 0.028f), MCar, MCar);
		}
	}
	{
		const int32_t Gx = int32_t(Ex), Gz = int32_t(Ez), Rr = int32_t(Reach * 6), Step = 4;
		for (int32_t Z = Gz - Rr; Z < Gz + Rr; Z += Step) for (int32_t X = Gx - Rr; X < Gx + Rr; X += Step)
		{
			auto Pt = [&](int32_t A, int32_t B) { return mk3(A * 100.f, B * 100.f, float(Map.HeightAt(A, B) * 100)); };
			const float3 A = Pt(X, Z), B = Pt(X + Step, Z), C = Pt(X + Step, Z + Step), D = Pt(X, Z + Step);
			for (int K = 0; K < 2; ++K)
			{
				TriRec R{}; R.A = A; R.E1 = (K ? C : B) - A; R.E2 = (K ? D : C) - A; R.M = MGround;
				if (hl::cross(R.E1, R.E2).z > 0) std::swap(R.E1, R.E2);
				R.N[0] = R.N[1] = R.N[2] = mk3(0, 0, 1);
				Tris.push_back(R);
			}
		}
	}
	std::vector<float3> Mid; Mid.reserve(Tris.size());
	for (const TriRec& R : Tris) Mid.push_back(R.A + (R.E1 + R.E2) * (1 / 3.f));
	Nodes.reserve(Tris.size()); Nodes.push_back({});
	Build(0, 0, int32_t(Tris.size()), Mid);
	// Unreal's winding: the front face is where cross(E1, E2) points away from the viewer's side
	const double Setup = std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();

	const float3 Eye = mk3(float(Ex * 100), float(Ez * 100), float(Ey * 100)), To = mk3(float(Lx * 100), float(Lz * 100), float(Ly * 100));
	const float3 Fw = hl::normalize(To - Eye), Right = hl::normalize(hl::cross(mk3(0, 0, 1), Fw)), Up = hl::cross(Fw, Right);
	const float Tan = std::tan(float(Fov) * 0.5f / 57.29578f);
	std::vector<float3> Img(size_t(W) * Hh);
	std::atomic<int> Row{0};
	std::vector<std::thread> Pool;
	for (unsigned Th = 0; Th < std::max(1u, std::thread::hardware_concurrency()); ++Th) Pool.emplace_back([&]
	{
		for (int Y; (Y = Row++) < Hh;) for (int X = 0; X < W; ++X)
		{
			Rand R{uint32_t(X * 9781 + Y * 6271 + 1) * 2654435761u | 1u};
			float3 S = mk3(0, 0, 0);
			for (int K = 0; K < Spp; ++K)
			{
				const float U = ((X + R.Next()) / W * 2 - 1) * Tan, V = (1 - (Y + R.Next()) / Hh * 2) * Tan * Hh / W;
				float3 C = Radiance(Eye, hl::normalize(Fw + Right * U + Up * V), R);
				const float M = std::max({C.x, C.y, C.z}); if (M > 8) C = C * (8 / M);
				S = S + C;
			}
			Img[size_t(Y) * W + X] = S / float(Spp);
		}
	});
	for (auto& T : Pool) T.join();
	float Expose = 0.85f;
	if (bIndoors)  // the eye gets used to the dark, as the game's exposure does
	{
		double Sum = 0;
		for (const float3& C : Img) Sum += std::log(0.001 + std::max({C.x, C.y, C.z}));
		Expose = std::clamp(float(0.15 / std::exp(Sum / Img.size())), 0.85f, 12.f);
	}
	std::ofstream Out(argv[2], std::ios::binary);
	Out << "P6\n" << W << " " << Hh << "\n255\n";
	for (const float3& C : Img) for (int K = 0; K < 3; ++K)
	{
		const float X = C[K] * Expose, A = (X * (2.51f * X + 0.03f)) / (X * (2.43f * X + 0.59f) + 0.14f);
		Out.put(char(uint8_t(std::pow(std::clamp(A, 0.f, 1.f), 1 / 2.2f) * 255 + 0.5f)));
	}
	std::printf("%zu triangles, %zu pieces, set up in %.1f s, drawn in %.1f s\n", Tris.size(), Put.size(), Setup, std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count() - Setup);
	return 0;
}
