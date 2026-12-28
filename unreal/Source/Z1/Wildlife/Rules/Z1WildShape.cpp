#include "Z1WildShape.h"

#include <algorithm>
#include <cmath>

namespace z1::wild::shape
{
namespace
{
	constexpr double PI_ = 3.14159265358979323846;

	double Hash(int32_t X, int32_t Y, int32_t Z)
	{
		uint32_t H = static_cast<uint32_t>(X) * 374761393u + static_cast<uint32_t>(Y) * 668265263u + static_cast<uint32_t>(Z) * 2147483647u;
		H = (H ^ (H >> 13)) * 1274126177u;
		return ((H ^ (H >> 16)) & 0xFFFFFFu) / static_cast<double>(0x1000000);
	}
	double Ease(double T) { return T * T * (3.0 - 2.0 * T); }

	int32_t Put(Mesh& M, const V3& P, const V3& N, double U, double V, const Paint& C)
	{
		M.Verts.push_back({static_cast<float>(P.X), static_cast<float>(P.Y), static_cast<float>(P.Z),
			static_cast<float>(N.X), static_cast<float>(N.Y), static_cast<float>(N.Z), static_cast<float>(U), static_cast<float>(V),
			static_cast<float>(C.R), static_cast<float>(C.G), static_cast<float>(C.B), static_cast<float>(C.Rough)});
		return static_cast<int32_t>(M.Verts.size()) - 1;
	}

	/** wound so that the front is where the normals point (Unreal is left handed) */
	void Tri(Mesh& M, int32_t A, int32_t B, int32_t C)
	{
		const auto At = [&M](int32_t I) { return V3{M.Verts[I].X, M.Verts[I].Y, M.Verts[I].Z}; };
		const auto Nor = [&M](int32_t I) { return V3{M.Verts[I].Nx, M.Verts[I].Ny, M.Verts[I].Nz}; };
		const V3 Face = Cross(Sub(At(B), At(A)), Sub(At(C), At(A)));
		if (Dot(Face, Face) < 1e-14) return;
		const bool bFlip = Dot(Face, Add(Add(Nor(A), Nor(B)), Nor(C))) > 0.0;
		M.Tris.push_back(A);
		M.Tris.push_back(bFlip ? C : B);
		M.Tris.push_back(bFlip ? B : C);
	}

	struct Field
	{
		const std::vector<Blob>& Blobs;
		double Flat, K;
		double At(const V3& P0) const
		{
			const V3 P{P0.X, P0.Y * Flat, P0.Z};
			double Out = 1e9;
			for (const Blob& B : Blobs)
			{
				const V3 A{B.A.X, B.A.Y * Flat, B.A.Z}, Along = Sub(V3{B.B.X, B.B.Y * Flat, B.B.Z}, A), From = Sub(P, A);
				const double L2 = Dot(Along, Along), T = L2 > 1e-9 ? std::clamp(Dot(From, Along) / L2, 0.0, 1.0) : 0.0;
				const double D = Len(Sub(From, Mul(Along, T))) - (B.Ra + (B.Rb - B.Ra) * T);
				const double H = std::max(K - std::fabs(Out - D), 0.0) / K;
				Out = std::min(Out, D) - H * H * K * 0.25;
			}
			return Out;
		}
		V3 Slope(const V3& P, double E) const
		{
			return Unit({At({P.X + E, P.Y, P.Z}) - At({P.X - E, P.Y, P.Z}), At({P.X, P.Y + E, P.Z}) - At({P.X, P.Y - E, P.Z}), At({P.X, P.Y, P.Z + E}) - At({P.X, P.Y, P.Z - E})});
		}
	};
}

double Len(const V3& A) { return std::sqrt(Dot(A, A)); }
V3 Unit(const V3& A)
{
	const double L = Len(A);
	return L > 1e-9 ? Mul(A, 1.0 / L) : V3{0, 0, 1};
}
Paint Mix(const Paint& A, const Paint& B, double T)
{
	T = std::clamp(T, 0.0, 1.0);
	return {A.R + (B.R - A.R) * T, A.G + (B.G - A.G) * T, A.B + (B.B - A.B) * T, A.Rough + (B.Rough - A.Rough) * T};
}
double Smooth(double A, double B, double X) { return Ease(std::clamp((X - A) / (B - A), 0.0, 1.0)); }
double Noise(const V3& P)
{
	const int32_t X = static_cast<int32_t>(std::floor(P.X)), Y = static_cast<int32_t>(std::floor(P.Y)), Z = static_cast<int32_t>(std::floor(P.Z));
	const double U = Ease(P.X - X), V = Ease(P.Y - Y), W = Ease(P.Z - Z);
	const auto Lerp = [](double A, double B, double T) { return A + (B - A) * T; };
	const auto Row = [&](int32_t J, int32_t K) { return Lerp(Hash(X, Y + J, Z + K), Hash(X + 1, Y + J, Z + K), U); };
	return Lerp(Lerp(Row(0, 0), Row(1, 0), V), Lerp(Row(0, 1), Row(1, 1), V), W);
}
Painter Plain(const Paint& C, double Mottle, double Grain)
{
	return [C, Mottle, Grain](const V3& P, const V3&)
	{
		const double S = 1.0 + Mottle * 2.0 * (Noise(Mul(P, Grain)) - 0.5);
		return Paint{C.R * S, C.G * S, C.B * S, C.Rough};
	};
}

void Melt(Mesh& M, const std::vector<Blob>& Blobs, double Flat, double Cell, double MeltBy, const Painter& Look, const V3& Origin)
{
	V3 Lo{1e9, 1e9, 1e9}, Hi{-1e9, -1e9, -1e9};
	for (const Blob& B : Blobs)
	{
		for (const auto& [P, R] : {std::pair<V3, double>{B.A, B.Ra}, std::pair<V3, double>{B.B, B.Rb}})
		{
			const double E = R + MeltBy * 0.3 + Cell * 1.5;
			Lo = {std::min(Lo.X, P.X - E), std::min(Lo.Y, P.Y - E), std::min(Lo.Z, P.Z - E)};
			Hi = {std::max(Hi.X, P.X + E), std::max(Hi.Y, P.Y + E), std::max(Hi.Z, P.Z + E)};
		}
	}
	const Field F{Blobs, Flat, std::max(MeltBy, 1e-3)};
	const int32_t Nx = static_cast<int32_t>((Hi.X - Lo.X) / Cell) + 2, Ny = static_cast<int32_t>((Hi.Y - Lo.Y) / Cell) + 2, Nz = static_cast<int32_t>((Hi.Z - Lo.Z) / Cell) + 2;
	std::vector<float> D(static_cast<size_t>(Nx) * Ny * Nz);
	const auto Id = [Nx, Ny](int32_t X, int32_t Y, int32_t Z) { return (static_cast<size_t>(Z) * Ny + Y) * Nx + X; };
	const auto Spot = [&](double X, double Y, double Z) { return V3{Lo.X + X * Cell, Lo.Y + Y * Cell, Lo.Z + Z * Cell}; };
	for (int32_t Z = 0; Z < Nz; ++Z) for (int32_t Y = 0; Y < Ny; ++Y) for (int32_t X = 0; X < Nx; ++X) D[Id(X, Y, Z)] = static_cast<float>(F.At(Spot(X, Y, Z)));

	// one vertex in every cell the surface passes through, pulled onto the surface, then a square across every edge it cuts
	std::vector<int32_t> At(D.size(), -1);
	for (int32_t Z = 0; Z + 1 < Nz; ++Z) for (int32_t Y = 0; Y + 1 < Ny; ++Y) for (int32_t X = 0; X + 1 < Nx; ++X)
	{
		V3 Sum;
		int32_t Hits = 0;
		for (int32_t E = 0; E < 12; ++E)
		{
			const int32_t Axis = E >> 2, P = E & 1, Q = (E >> 1) & 1;
			int32_t A[3] = {0, 0, 0};
			A[(Axis + 1) % 3] = P;
			A[(Axis + 2) % 3] = Q;
			int32_t B[3] = {A[0], A[1], A[2]};
			B[Axis] = 1;
			const double Da = D[Id(X + A[0], Y + A[1], Z + A[2])], Db = D[Id(X + B[0], Y + B[1], Z + B[2])];
			if ((Da < 0) == (Db < 0)) continue;
			const double T = Da / (Da - Db);
			Sum = Add(Sum, {A[0] + (B[0] - A[0]) * T, A[1] + (B[1] - A[1]) * T, A[2] + (B[2] - A[2]) * T});
			++Hits;
		}
		if (!Hits) continue;
		V3 P = Spot(X + Sum.X / Hits, Y + Sum.Y / Hits, Z + Sum.Z / Hits);
		V3 N = F.Slope(P, Cell * 0.3);
		for (int32_t K = 0; K < 2; ++K)
		{
			P = Sub(P, Mul(N, std::clamp(F.At(P), -Cell * 0.4, Cell * 0.4)));
			N = F.Slope(P, Cell * 0.3);
		}
		At[Id(X, Y, Z)] = Put(M, Sub(P, Origin), N, P.X * 0.05, (P.Z + P.Y) * 0.05, Look(P, N));
	}
	const auto Quad = [&](int32_t A, int32_t B, int32_t C, int32_t E)
	{
		if (A < 0 || B < 0 || C < 0 || E < 0) return;
		Tri(M, A, B, C);
		Tri(M, A, C, E);
	};
	for (int32_t Z = 1; Z + 1 < Nz; ++Z) for (int32_t Y = 1; Y + 1 < Ny; ++Y) for (int32_t X = 1; X + 1 < Nx; ++X)
	{
		const bool In = D[Id(X, Y, Z)] < 0;
		if (In != (D[Id(X + 1, Y, Z)] < 0)) Quad(At[Id(X, Y - 1, Z - 1)], At[Id(X, Y, Z - 1)], At[Id(X, Y, Z)], At[Id(X, Y - 1, Z)]);
		if (In != (D[Id(X, Y + 1, Z)] < 0)) Quad(At[Id(X - 1, Y, Z - 1)], At[Id(X, Y, Z - 1)], At[Id(X, Y, Z)], At[Id(X - 1, Y, Z)]);
		if (In != (D[Id(X, Y, Z + 1)] < 0)) Quad(At[Id(X - 1, Y - 1, Z)], At[Id(X, Y - 1, Z)], At[Id(X, Y, Z)], At[Id(X - 1, Y, Z)]);
	}
}

void Tube(Mesh& M, const std::vector<Ring>& Rings, int32_t Sides, const Painter& Look, const V3& Origin)
{
	if (Rings.size() < 2) return;
	const int32_t First = static_cast<int32_t>(M.Verts.size());
	for (size_t I = 0; I < Rings.size(); ++I)
	{
		const Ring& Before = Rings[I ? I - 1 : 0];
		const Ring& After = Rings[I + 1 < Rings.size() ? I + 1 : I];
		const V3 Axis = Unit(Sub(After.At, Before.At));
		const V3 Side = Unit(Cross(Axis, std::fabs(Axis.Y) < 0.9 ? V3{0, 1, 0} : V3{0, 0, 1}));   // fore and aft for an upright tube
		const V3 Across = Cross(Side, Axis);
		const double Lean = ((Before.Rx + Before.Ry) - (After.Rx + After.Ry)) * 0.5 / std::max(1e-6, Len(Sub(After.At, Before.At)));
		for (int32_t S = 0; S < Sides; ++S)
		{
			const double A = 2 * PI_ * S / Sides, C = std::cos(A), Q = std::sin(A);
			const V3 P = Add(Rings[I].At, Add(Mul(Side, C * Rings[I].Rx), Mul(Across, Q * Rings[I].Ry)));
			const V3 Out = Unit(Add(Mul(Side, C * std::max(0.05, Rings[I].Ry)), Mul(Across, Q * std::max(0.05, Rings[I].Rx))));
			const V3 N = Unit(Add(Out, Mul(Axis, Lean)));
			Put(M, Sub(P, Origin), N, static_cast<double>(S) / Sides, static_cast<double>(I), Look(P, N));
		}
	}
	for (size_t I = 0; I + 1 < Rings.size(); ++I)
	{
		for (int32_t S = 0; S < Sides; ++S)
		{
			const int32_t A = First + static_cast<int32_t>(I) * Sides + S, B = First + static_cast<int32_t>(I) * Sides + (S + 1) % Sides;
			Tri(M, A, B, A + Sides);
			Tri(M, A + Sides, B, B + Sides);
		}
	}
	for (const bool bEnd : {false, true})
	{
		const size_t I = bEnd ? Rings.size() - 1 : 0;
		const V3 N = Unit(Sub(Rings[I].At, Rings[bEnd ? I - 1 : 1].At));
		const int32_t Mid = Put(M, Sub(Rings[I].At, Origin), N, 0.5, 0, Look(Rings[I].At, N));
		const int32_t From = First + static_cast<int32_t>(I) * Sides;
		int32_t Rim = static_cast<int32_t>(M.Verts.size());
		for (int32_t S = 0; S < Sides; ++S)
		{
			Vert V = M.Verts[From + S];
			V.Nx = static_cast<float>(N.X); V.Ny = static_cast<float>(N.Y); V.Nz = static_cast<float>(N.Z);
			M.Verts.push_back(V);
		}
		for (int32_t S = 0; S < Sides; ++S) Tri(M, Mid, Rim + S, Rim + (S + 1) % Sides);
	}
}

void Box(Mesh& M, const V3& Centre, const V3& Size, const Painter& Look, double Yaw, double Pitch, double Roll, double Bevel)
{
	const double Cy = std::cos(Yaw * PI_ / 180), Sy = std::sin(Yaw * PI_ / 180), Cp = std::cos(Pitch * PI_ / 180), Sp = std::sin(Pitch * PI_ / 180), Cr = std::cos(Roll * PI_ / 180), Sr = std::sin(Roll * PI_ / 180);
	const auto Turn = [&](const V3& P)
	{
		const V3 A{P.X, P.Y * Cr - P.Z * Sr, P.Y * Sr + P.Z * Cr};
		const V3 B{A.X * Cp - A.Z * Sp, A.Y, A.X * Sp + A.Z * Cp};
		return V3{B.X * Cy - B.Y * Sy, B.X * Sy + B.Y * Cy, B.Z};
	};
	const double H[3] = {Size.X / 2, Size.Y / 2, Size.Z / 2}, C = std::min({Bevel, H[0] * 0.6, H[1] * 0.6, H[2] * 0.6});
	const auto Make = [&](const double* P) { return V3{P[0], P[1], P[2]}; };
	const auto Corner = [&](const V3& P, const V3& N) { return Put(M, Add(Centre, Turn(P)), Turn(N), (P.X + P.Y) * 0.05, P.Z * 0.05, Look(Add(Centre, Turn(P)), Turn(N))); };
	int32_t Id[3][2][2][2];   // face axis, its side, and the corner of that face
	for (int32_t A = 0; A < 3; ++A) for (int32_t S = 0; S < 2; ++S)
	{
		double N[3] = {0, 0, 0};
		N[A] = S ? 1 : -1;
		for (int32_t I = 0; I < 2; ++I) for (int32_t J = 0; J < 2; ++J)
		{
			double P[3];
			P[A] = S ? H[A] : -H[A];
			P[(A + 1) % 3] = (I ? 1 : -1) * (H[(A + 1) % 3] - C);
			P[(A + 2) % 3] = (J ? 1 : -1) * (H[(A + 2) % 3] - C);
			Id[A][S][I][J] = Corner(Make(P), Make(N));
		}
		Tri(M, Id[A][S][0][0], Id[A][S][1][0], Id[A][S][1][1]);
		Tri(M, Id[A][S][0][0], Id[A][S][1][1], Id[A][S][0][1]);
	}
	// the cut edges: between face A and face B = A + 1, along the third axis
	for (int32_t A = 0; A < 3; ++A)
	{
		const int32_t B = (A + 1) % 3;
		for (int32_t Sa = 0; Sa < 2; ++Sa) for (int32_t Sb = 0; Sb < 2; ++Sb)
		{
			const int32_t P0 = Id[A][Sa][Sb][0], P1 = Id[A][Sa][Sb][1], Q0 = Id[B][Sb][0][Sa], Q1 = Id[B][Sb][1][Sa];
			Tri(M, P0, P1, Q0);
			Tri(M, Q0, P1, Q1);
		}
	}
	for (int32_t X = 0; X < 2; ++X) for (int32_t Y = 0; Y < 2; ++Y) for (int32_t Z = 0; Z < 2; ++Z) Tri(M, Id[0][X][Y][Z], Id[1][Y][Z][X], Id[2][Z][X][Y]);
}

void Sheet(Mesh& M, const std::vector<std::vector<V3>>& Grid, const Painter& Look)
{
	const int32_t Rows = static_cast<int32_t>(Grid.size()), Cols = static_cast<int32_t>(Grid[0].size());
	for (const double S : {1.0, -1.0})
	{
		const int32_t First = static_cast<int32_t>(M.Verts.size());
		for (int32_t R = 0; R < Rows; ++R) for (int32_t C = 0; C < Cols; ++C)
		{
			const V3 Du = Sub(Grid[R][std::min(C + 1, Cols - 1)], Grid[R][std::max(C - 1, 0)]), Dv = Sub(Grid[std::min(R + 1, Rows - 1)][C], Grid[std::max(R - 1, 0)][C]);
			const V3 N = Mul(Unit(Cross(Du, Dv)), S);
			Put(M, Add(Grid[R][C], Mul(N, 0.02)), N, static_cast<double>(C) / std::max(1, Cols - 1), static_cast<double>(R) / std::max(1, Rows - 1), Look(Grid[R][C], N));
		}
		for (int32_t R = 0; R + 1 < Rows; ++R) for (int32_t C = 0; C + 1 < Cols; ++C)
		{
			const int32_t A = First + R * Cols + C;
			Tri(M, A, A + 1, A + Cols);
			Tri(M, A + 1, A + Cols + 1, A + Cols);
		}
	}
}

void Append(Mesh& To, const Mesh& From, const V3& At, double Yaw, double Scale)
{
	const double C = std::cos(Yaw * PI_ / 180), S = std::sin(Yaw * PI_ / 180);
	const int32_t First = static_cast<int32_t>(To.Verts.size());
	for (Vert V : From.Verts)
	{
		const double X = V.X * Scale, Y = V.Y * Scale, Nx = V.Nx, Ny = V.Ny;
		V.X = static_cast<float>(At.X + X * C - Y * S); V.Y = static_cast<float>(At.Y + X * S + Y * C); V.Z = static_cast<float>(At.Z + V.Z * Scale);
		V.Nx = static_cast<float>(Nx * C - Ny * S); V.Ny = static_cast<float>(Nx * S + Ny * C);
		To.Verts.push_back(V);
	}
	for (const int32_t T : From.Tris) To.Tris.push_back(First + T);
}
}
