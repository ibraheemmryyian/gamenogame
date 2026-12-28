#include "Z1Models.h"
#include <cmath>

namespace z1::models
{
namespace
{
	constexpr double TAU_ = 6.28318530717958647692;

	struct P { double X, Y, Z; };
	P Add(const P& A, const P& B) { return {A.X + B.X, A.Y + B.Y, A.Z + B.Z}; }
	P Sub(const P& A, const P& B) { return {A.X - B.X, A.Y - B.Y, A.Z - B.Z}; }
	P Mul(const P& A, double S) { return {A.X * S, A.Y * S, A.Z * S}; }
	P Cross(const P& A, const P& B) { return {A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X}; }
	double Dot(const P& A, const P& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
	P Unit(const P& A)
	{
		const double L = std::sqrt(Dot(A, A));
		return L > 1e-9 ? Mul(A, 1.0 / L) : P{0, 0, 1};
	}

	struct Dice
	{
		uint32_t State;
		explicit Dice(uint32_t Seed) : State(Seed * 2654435761u | 1u) {}
		double Next()
		{
			State ^= State << 13;
			State ^= State >> 17;
			State ^= State << 5;
			return (State & 0xFFFFFFu) / static_cast<double>(0x1000000);
		}
		double Range(double A, double B) { return A + (B - A) * Next(); }
	};

	int32_t Put(Mesh& M, const P& At, const P& N, double U, double V, double Shade)
	{
		const P Nn = Unit(N);
		M.Verts.push_back({static_cast<float>(At.X), static_cast<float>(At.Y), static_cast<float>(At.Z),
			static_cast<float>(Nn.X), static_cast<float>(Nn.Y), static_cast<float>(Nn.Z),
			static_cast<float>(U), static_cast<float>(V), static_cast<float>(Shade)});
		return static_cast<int32_t>(M.Verts.size()) - 1;
	}

	/** wound so the front faces the way the vertex normals point (Unreal is left handed) */
	void Tri(Mesh& M, uint8_t Slot, int32_t A, int32_t B, int32_t C)
	{
		auto At = [&M](int32_t I) { return P{M.Verts[I].X, M.Verts[I].Y, M.Verts[I].Z}; };
		auto Nor = [&M](int32_t I) { return P{M.Verts[I].Nx, M.Verts[I].Ny, M.Verts[I].Nz}; };
		const P Face = Cross(Sub(At(B), At(A)), Sub(At(C), At(A)));
		const bool bFlip = Dot(Face, Add(Add(Nor(A), Nor(B)), Nor(C))) > 0.0;
		M.Tris.push_back(A);
		M.Tris.push_back(bFlip ? C : B);
		M.Tris.push_back(bFlip ? B : C);
		M.Slots.push_back(Slot);
	}

	/** a flat-shaded triangle facing away from Inside */
	void Face(Mesh& M, uint8_t Slot, const P& A, const P& B, const P& C, const P& Inside, double Shade, double V = 0.0)
	{
		P N = Unit(Cross(Sub(B, A), Sub(C, A)));
		if (Dot(N, Sub(A, Inside)) < 0.0) N = Mul(N, -1.0);
		Tri(M, Slot, Put(M, A, N, 0, V, Shade), Put(M, B, N, 1, V, Shade), Put(M, C, N, 0.5, V, Shade));
	}

	struct Ring { P Centre; double Rx, Ry; };

	/** a smooth skin over rings of ellipses stacked along any path, closed at both ends */
	void Loft(Mesh& M, uint8_t Slot, const std::vector<Ring>& Rings, int32_t Sides, double Shade)
	{
		std::vector<int32_t> First;
		for (size_t I = 0; I < Rings.size(); ++I)
		{
			const P Axis = Unit(Sub(Rings[I + 1 < Rings.size() ? I + 1 : I].Centre, Rings[I > 0 ? I - 1 : I].Centre));
			const P Side = Unit(Cross(std::fabs(Axis.X) < 0.9 ? P{1, 0, 0} : P{0, 1, 0}, Axis));
			const P Other = Cross(Axis, Side);
			// for an upright part: Other runs along x and Side along y
			First.push_back(static_cast<int32_t>(M.Verts.size()));
			for (int32_t S = 0; S < Sides; ++S)
			{
				const double A = TAU_ * S / Sides;
				const P Out = Add(Mul(Other, std::cos(A) * Rings[I].Rx), Mul(Side, std::sin(A) * Rings[I].Ry));
				Put(M, Add(Rings[I].Centre, Out), Unit(Out), static_cast<double>(S) / Sides, 0.0, Shade);
			}
		}
		for (size_t I = 0; I + 1 < Rings.size(); ++I)
		{
			for (int32_t S = 0; S < Sides; ++S)
			{
				const int32_t A = First[I] + S, B = First[I] + (S + 1) % Sides, C = First[I + 1] + S, D = First[I + 1] + (S + 1) % Sides;
				Tri(M, Slot, A, B, C);
				Tri(M, Slot, C, B, D);
			}
		}
		for (const size_t End : {static_cast<size_t>(0), Rings.size() - 1})
		{
			const P Beyond = Rings[End ? End - 1 : 1].Centre;
			const P N = Unit(Sub(Rings[End].Centre, Beyond));
			const int32_t Mid = Put(M, Rings[End].Centre, N, 0.5, 0.0, Shade);
			for (int32_t S = 0; S < Sides; ++S)
			{
				const Vertex A = M.Verts[First[End] + S], B = M.Verts[First[End] + (S + 1) % Sides];
				const int32_t Ia = Put(M, {A.X, A.Y, A.Z}, N, 0, 0, Shade), Ib = Put(M, {B.X, B.Y, B.Z}, N, 1, 0, Shade);
				Tri(M, Slot, Mid, Ia, Ib);
			}
		}
	}

	/** one conifer branch: a drooping, toothed blade with its sides folded down */
	void Frond(Mesh& M, const P& From, double Heading, double Length, double Droop, int32_t Teeth, double Shade, double Sway)
	{
		const P Out{std::cos(Heading), std::sin(Heading), 0.0}, Across{-Out.Y, Out.X, 0.0};
		auto Spine = [&](double T) { return Add(From, Add(Mul(Out, Length * T), P{0, 0, -Droop * Length * T * T})); };
		for (int32_t I = 0; I < Teeth; ++I)
		{
			const double T0 = static_cast<double>(I) / Teeth, T1 = static_cast<double>(I + 1) / Teeth;
			const double Wide = Length * 0.30 * (1.0 - T0 * 0.75);
			const P A = Spine(T0), B = Spine(T1);
			for (const double Side : {-1.0, 1.0})
			{
				// swept forward like needles, and uneven, so the branch does not read as a saw blade
				const double Ragged = 0.75 + 0.5 * std::fabs(std::sin((I * 7.3 + Side * 2.1 + Heading) * 3.7));
				const P Tip = Add(Spine(T0 + (T1 - T0) * 1.6), Add(Mul(Across, Side * Wide * Ragged), P{0, 0, -Wide * 0.45 * Ragged}));
				const P Up = Unit(Add(Add(Mul(Out, 0.35), Mul(Across, Side * 0.45)), P{0, 0, 0.85}));
				const int32_t Ia = Put(M, A, Up, 0, Sway * (0.5 + 0.5 * T0), Shade * 0.75);
				const int32_t Ib = Put(M, B, Up, 1, Sway * (0.5 + 0.5 * T1), Shade);
				const int32_t Ic = Put(M, Tip, Up, 0.5, Sway, Shade * 1.0);
				Tri(M, 1, Ia, Ib, Ic);
			}
		}
	}

	/** a cluster of small diamond leaves */
	void Leaves(Mesh& M, uint8_t Slot, const P& Centre, const P& Crown, double Radius, int32_t Count, double Size, Dice& D)
	{
		for (int32_t I = 0; I < Count; ++I)
		{
			const P Way = Unit({D.Range(-1, 1), D.Range(-1, 1), D.Range(-0.8, 0.8)});
			const P At = Add(Centre, Mul(Way, Radius * D.Range(0.45, 1.0)));
			const P A = Unit({D.Range(-1, 1), D.Range(-1, 1), D.Range(-1, 1)});
			const P B = Unit(Cross(A, {D.Range(-1, 1), D.Range(-1, 1), 1.0}));
			// lit as one round crown, not as hundreds of flat cards
			const P N = Unit(Add(Unit(Sub(At, Crown)), P{0, 0, 0.5}));
			const double High = 0.5 + 0.5 * Unit(Sub(At, Crown)).Z;
			const double Shade = D.Range(0.65, 1.0), V = 0.25 + 0.45 * High;
			const int32_t I0 = Put(M, Add(At, Mul(A, Size)), N, 1, V, Shade), I1 = Put(M, Add(At, Mul(B, Size * 0.55)), N, 0.5, V, Shade);
			const int32_t I2 = Put(M, Sub(At, Mul(A, Size)), N, 0, V, Shade), I3 = Put(M, Sub(At, Mul(B, Size * 0.55)), N, 0.5, V, Shade);
			Tri(M, Slot, I0, I1, I2);
			Tri(M, Slot, I0, I2, I3);
		}
	}

	Mesh Conifer(bool bFir, int32_t Variant, int32_t Lod)
	{
		Mesh M;
		Dice D(static_cast<uint32_t>(Variant * 7 + (bFir ? 101 : 11)));
		const double High = bFir ? 1650.0 : 1500.0;
		const double Start = bFir ? D.Range(140, 240) : D.Range(400, 560);
		const double Reach = bFir ? D.Range(270, 320) : D.Range(300, 370);
		Loft(M, 0, {{{0, 0, -30}, 27, 27}, {{0, 0, High * 0.45}, 17, 17}, {{0, 0, High * 0.96}, 3, 3}}, Lod == 0 ? 8 : 4, 1.0);
		if (Lod == 2)
		{
			// three crossed, stepped silhouettes
			for (int32_t K = 0; K < 3; ++K)
			{
				const double A = TAU_ * K / 6.0;
				const P Side{std::cos(A), std::sin(A), 0.0};
				for (int32_t Step = 0; Step < 3; ++Step)
				{
					const double Z0 = Start + (High - Start) * Step / 3.6, Z1 = Z0 + (High - Start) * 0.45;
					const double W = Reach * (1.0 - Step * 0.25);
					const P Top{0, 0, Z1 < High ? Z1 : High};
					const P N = Unit({-Side.Y * 0.4, Side.X * 0.4, 0.9});
					const int32_t I0 = Put(M, Add(Mul(Side, W), P{0, 0, Z0}), N, 0, 0.3, 0.75);
					const int32_t I1 = Put(M, Top, N, 0.5, 0.45, 0.9);
					const int32_t I2 = Put(M, Add(Mul(Side, -W), P{0, 0, Z0}), N, 1, 0.3, 0.75);
					Tri(M, 1, I0, I1, I2);
				}
			}
			return M;
		}
		const double Gap = (bFir ? 52.0 : 58.0) * (Lod == 0 ? 1.0 : 2.6);
		const int32_t Around = Lod == 0 ? (bFir ? 6 : 5) : 4, Teeth = Lod == 0 ? 9 : 3;
		double Turn = D.Range(0, TAU_);
		for (double Z = Start; Z < High - 60.0; Z += Gap)
		{
			const double Up = (Z - Start) / (High - Start);
			const double Length = Reach * (1.0 - Up * 0.82) * D.Range(0.85, 1.12) * (Lod == 0 ? 1.0 : 1.15);
			Turn += 0.7;
			for (int32_t B = 0; B < Around; ++B)
			{
				Frond(M, {0, 0, Z + D.Range(-18, 18)}, Turn + TAU_ * B / Around + D.Range(-0.25, 0.25), Length * D.Range(0.8, 1.1),
					D.Range(0.22, 0.42), Teeth, D.Range(0.7, 1.0), 0.35 + 0.35 * Up);
			}
		}
		// the leading shoot
		for (int32_t B = 0; B < 3; ++B) Frond(M, {0, 0, High * 0.96 - 12}, Turn + TAU_ * B / 3, 60.0, -0.6, 2, 0.95, 0.7);  // at the trunk's tip
		return M;
	}
}

Mesh Tree(TreeKind Kind, int32_t Variant, int32_t Lod)
{
	if (Kind == TreeKind::Pine || Kind == TreeKind::Fir) return Conifer(Kind == TreeKind::Fir, Variant, Lod);
	Mesh M;
	Dice D(static_cast<uint32_t>(Variant * 13 + (Kind == TreeKind::Dead ? 301 : 201)));
	const int32_t Sides = Lod == 0 ? 8 : 4;
	if (Kind == TreeKind::Dead)
	{
		Loft(M, 0, {{{0, 0, -30}, 30, 30}, {{D.Range(-20, 20), D.Range(-20, 20), 450}, 18, 18}, {{D.Range(-40, 40), D.Range(-40, 40), 900}, 4, 4}}, Sides, 0.8);
		for (int32_t B = 0; B < (Lod == 2 ? 3 : 7); ++B)
		{
			const double Z = D.Range(300, 780), A = D.Range(0, TAU_), L = D.Range(100, 250);
			Loft(M, 0, {{{0, 0, Z}, 9, 9}, {{std::cos(A) * L, std::sin(A) * L, Z + D.Range(40, 180)}, 2, 2}}, 4, 0.75);
		}
		return M;
	}
	const P Crown{0, 0, 830};
	Loft(M, 0, {{{0, 0, -30}, 34, 34}, {{0, 0, 260}, 23, 23}, {{D.Range(-25, 25), D.Range(-25, 25), 640}, 15, 15}}, Sides, 1.0);
	if (Lod == 0)
	{
		for (int32_t B = 0; B < 5; ++B)
		{
			const double A = TAU_ * B / 5 + D.Range(-0.4, 0.4), Z = D.Range(330, 560), L = D.Range(200, 320);
			Loft(M, 0, {{{0, 0, Z}, 11, 11}, {{std::cos(A) * L, std::sin(A) * L, Z + D.Range(160, 300)}, 3, 3}}, 4, 0.9);
		}
	}
	const int32_t Clumps = Lod == 0 ? 56 : (Lod == 1 ? 22 : 7);
	const int32_t Count = Lod == 0 ? 48 : (Lod == 1 ? 16 : 6);
	const double Size = Lod == 0 ? 14.0 : (Lod == 1 ? 36.0 : 105.0);
	for (int32_t C = 0; C < Clumps; ++C)
	{
		const P Way = Unit({D.Range(-1, 1), D.Range(-1, 1), D.Range(-1, 1)});
		const double Far = D.Range(0.35, 1.0);
		const P At = Add(Crown, {Way.X * 390 * Far, Way.Y * 390 * Far, Way.Z * 300 * Far});
		Leaves(M, 1, At, Crown, D.Range(80, 120), Count, Size, D);
	}
	return M;
}

Mesh Bush(int32_t Variant)
{
	Mesh M;
	Dice D(static_cast<uint32_t>(Variant * 17 + 401));
	for (int32_t C = 0; C < 7; ++C)
	{
		Leaves(M, 0, {D.Range(-40, 40), D.Range(-40, 40), D.Range(20, 65)}, {0, 0, 25}, D.Range(22, 36), 22, 9.0, D);
	}
	return M;
}

Mesh Fern(int32_t Variant)
{
	Mesh M;
	Dice D(static_cast<uint32_t>(Variant * 19 + 501));
	const int32_t Count = 8;
	for (int32_t B = 0; B < Count; ++B)
	{
		Frond(M, {0, 0, D.Range(22, 34)}, TAU_ * B / Count + D.Range(-0.3, 0.3), D.Range(45, 70), D.Range(0.35, 0.55), 3, D.Range(0.7, 1.0), 0.6);
	}
	for (uint8_t& Slot : M.Slots) Slot = 0;
	return M;
}

Mesh Rock(int32_t Variant)
{
	Mesh M;
	Dice D(static_cast<uint32_t>(Variant * 23 + 601));
	const int32_t Around = 9, Up = 5;
	std::vector<P> Points;
	for (int32_t J = 0; J <= Up; ++J)
	{
		const double Lat = -1.2 + 2.7 * J / Up;
		for (int32_t I = 0; I < Around; ++I)
		{
			const double A = TAU_ * I / Around, R = D.Range(0.7, 1.15);
			Points.push_back({std::cos(A) * std::cos(Lat) * 80 * R, std::sin(A) * std::cos(Lat) * 65 * R, std::sin(Lat) * 50 * R + 40});
		}
	}
	const P Inside{0, 0, 40};
	for (int32_t J = 0; J < Up; ++J)
	{
		for (int32_t I = 0; I < Around; ++I)
		{
			const P &A = Points[J * Around + I], &B = Points[J * Around + (I + 1) % Around];
			const P &C = Points[(J + 1) * Around + I], &E = Points[(J + 1) * Around + (I + 1) % Around];
			Face(M, 0, A, B, C, Inside, 1.0);
			Face(M, 0, C, B, E, Inside, 1.0);
		}
	}
	for (int32_t I = 1; I + 1 < Around; ++I)
	{
		Face(M, 0, Points[Up * Around], Points[Up * Around + I], Points[Up * Around + I + 1], Inside, 1.0);
	}
	return M;
}

Mesh Person(Figure Part)
{
	Mesh M;
	if (Part != Figure::Upper)
	{
		for (const double Side : {-1.0, 1.0})
		{
			Loft(M, 0, {{{0, Side * 19, -45}, 10, 9}, {{2, Side * 19, -25}, 14, 12}, {{0, Side * 18, 3}, 18, 16}}, 8, 0.8);
			// boots
			Loft(M, 0, {{{-6, Side * 19, -46.5}, 4, 11}, {{10, Side * 19, -46}, 5, 12}, {{34, Side * 19, -47}, 3, 8}}, 6, 0.55);
		}
		Loft(M, 0, {{{0, 0, -3}, 22, 30}, {{0, 0, 8}, 21, 29}}, 10, 0.75);
	}
	if (Part != Figure::Lower)
	{
		Loft(M, 0, {{{0, 0, 6}, 21, 27}, {{1, 0, 20}, 25, 31}, {{2, 0, 34}, 28, 40}, {{0, 0, 42}, 21, 38}, {{0, 0, 47}, 13, 17}, {{0, 0, 50}, 9, 10}}, 10, 1.0);
		for (const double Side : {-1.0, 1.0})
		{
			Loft(M, 0, {{{0, Side * 35, 40}, 13, 11}, {{-2, Side * 44, 22}, 11, 8}, {{6, Side * 45, 0}, 8, 6}}, 7, 0.9);
			Loft(M, 0, {{{6, Side * 45, 1}, 7, 5}, {{9, Side * 45, -9}, 8, 4}}, 6, 0.7);
		}
	}
	return M;
}

Mesh Lying()
{
	Mesh Stand = Person(Figure::Whole);
	Loft(Stand, 0, {{{0, 0, 50}, 8, 8}, {{0, 0, 55}, 18, 15}, {{0, 0, 63}, 20, 17}, {{0, 0, 70}, 10, 9}}, 10, 1.0);
	// tip it onto its back: feet to -x, head to +x, front up, then fit the cube
	Mesh M;
	for (const Vertex& V : Stand.Verts)
	{
		const double X = (V.Z - 10.0) * (100.0 / 120.0);
		const double Z = V.X * 1.6;
		Put(M, {X, V.Y * 0.95, Z}, {V.Nz * 1.2, V.Ny, V.Nx * 0.625}, V.U, V.V, V.Shade);
	}
	for (int32_t I = 0; I < Stand.Triangles(); ++I) Tri(M, 0, Stand.Tris[I * 3], Stand.Tris[I * 3 + 1], Stand.Tris[I * 3 + 2]);
	return M;
}

Mesh Arm()
{
	Mesh M;
	Loft(M, 0, {{{0, 0, -50}, 46, 46}, {{0, 0, -20}, 50, 50}, {{0, 0, 30}, 36, 36}, {{0, 0, 36}, 27, 30}, {{0, 0, 45}, 38, 42}, {{0, 0, 50}, 20, 28}}, 10, 1.0);
	return M;
}

Mesh Hair()
{
	Mesh M;
	Loft(M, 0, {{{-4, 0, 5}, 50, 52}, {{-5, 0, 24}, 49, 50}, {{-4, 0, 42}, 36, 37}, {{-2, 0, 52}, 8, 8}}, 12, 1.0);
	return M;
}

namespace
{
	/** two rings of eight corners joined, from a rectangle outline at each height with cut corners */
	struct Slice { double Z, X0, X1, HalfY, Cut; };
	Mesh Stack(const std::vector<Slice>& Slices)
	{
		Mesh M;
		std::vector<std::vector<P>> Rings;
		for (const Slice& S : Slices)
		{
			const double C = S.Cut, Y = S.HalfY;
			Rings.push_back({{S.X1, -Y + C, S.Z}, {S.X1, Y - C, S.Z}, {S.X1 - C, Y, S.Z}, {S.X0 + C, Y, S.Z},
				{S.X0, Y - C, S.Z}, {S.X0, -Y + C, S.Z}, {S.X0 + C, -Y, S.Z}, {S.X1 - C, -Y, S.Z}});
		}
		const double Mid = (Slices.front().Z + Slices.back().Z) * 0.5;
		const P Inside{(Slices.front().X0 + Slices.front().X1) * 0.5, 0, Mid};
		for (size_t R = 0; R + 1 < Rings.size(); ++R)
		{
			for (size_t I = 0; I < 8; ++I)
			{
				Face(M, 0, Rings[R][I], Rings[R][(I + 1) % 8], Rings[R + 1][I], Inside, 1.0);
				Face(M, 0, Rings[R + 1][I], Rings[R][(I + 1) % 8], Rings[R + 1][(I + 1) % 8], Inside, 1.0);
			}
		}
		for (size_t I = 1; I + 1 < 8; ++I)
		{
			Face(M, 0, Rings.front()[0], Rings.front()[I], Rings.front()[I + 1], Inside, 0.8);
			Face(M, 0, Rings.back()[0], Rings.back()[I], Rings.back()[I + 1], Inside, 1.0);
		}
		return M;
	}
}

Mesh SoftBox()
{
	return Stack({{-50, -40, 40, 40, 8}, {-36, -50, 50, 50, 14}, {36, -50, 50, 50, 14}, {50, -40, 40, 40, 8}});
}

Mesh CarBody()
{
	return Stack({{-50, -47, 46, 44, 8}, {-22, -50, 50, 50, 12}, {22, -50, 50, 50, 12}, {50, -46, 40, 45, 10}});
}

Mesh CarCab()
{
	return Stack({{-50, -50, 50, 50, 8}, {50, -36, 22, 41, 8}});
}
}
