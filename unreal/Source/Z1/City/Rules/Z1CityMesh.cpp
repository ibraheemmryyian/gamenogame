#include "Z1CityMesh.h"
#include <algorithm>
#include <initializer_list>
#include <cmath>
#include <cstring>

namespace z1::city
{
namespace
{
	constexpr double Pi = 3.14159265358979323846;
	V3 Sub(const V3& A, const V3& B) { return {A.X - B.X, A.Y - B.Y, A.Z - B.Z}; }
	V3 Add(const V3& A, const V3& B) { return {A.X + B.X, A.Y + B.Y, A.Z + B.Z}; }
	V3 Mul(const V3& A, double S) { return {A.X * S, A.Y * S, A.Z * S}; }
	V3 Cross(const V3& A, const V3& B) { return {A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X}; }
	double Dot(const V3& A, const V3& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
	V3 Unit(const V3& A)
	{
		const double L = std::sqrt(Dot(A, A));
		return L > 1e-12 ? Mul(A, 1.0 / L) : V3{0, 1, 0};
	}

	// Strokes on a grid 4 wide and 6 high: pairs of points, two digits each (across, up)
	struct Glyph { char Letter; const char* Strokes; };
	const Glyph Font[] = {
		{'A', "00050516 16363645 45400343"}, {'B', "00060636 36454544 44330333 33424241 41303000"},
		{'C', "45363616 16050501 01101030 3041"}, {'D', "00060626 26444442 42202000"}, {'E', "46060600 00400333"},
		{'F', "46060600 0333"}, {'G', "45363616 16050501 01101030 30414143 4323"}, {'H', "00064046 0343"},
		{'I', "20261636 1030"}, {'J', "46414130 30101001"}, {'K', "00064603 0340"}, {'L', "06000040"},
		{'M', "00060623 23464640"}, {'N', "00060640 4046"}, {'O', "10010105 05161636 36454541 41303010"},
		{'P', "00060636 36454544 44333303"}, {'Q', "10010105 05161636 36454541 41303010 2240"},
		{'R', "00060636 36454544 44333303 2340"}, {'S', "45363616 16050504 04133333 33424241 41303010 1001"},
		{'T', "06462620"}, {'U', "06010110 10303041 4146"}, {'V', "06202046"}, {'W', "06101023 23303046"},
		{'X', "00460640"}, {'Y', "06234623 2320"}, {'Z', "06464600 0040"},
		{'0', "10010105 05161636 36454541 41303010"}, {'1', "15262620 1030"}, {'2', "05161636 36454544 44000040"},
		{'3', "05161636 36454544 44333323 33424241 41303010 1001"}, {'4', "36020242 3630"},
		{'5', "46060603 03333342 42414130 30101001"}, {'6', "45363616 16050501 01101030 30414142 42333303"},
		{'7', "06464620"}, {'8', "13040405 05161636 36454544 44333313 13020201 01101030 30414142 4233"},
		{'9', "01101030 30414145 45363616 16050504 04131343"}, {'&', "40040405 05161625 25240201 01101020 2042"},
		{'\'', "2625"}, {'-', "1333"}, {'.', "2021"}, {'!', "26222120"}, {'/', "0046"},
	};
	const char* StrokesOf(char C)
	{
		for (const Glyph& G : Font) if (G.Letter == C) return G.Strokes;
		return nullptr;
	}
}

uint32_t Hash(uint32_t A, uint32_t B, uint32_t C)
{
	uint32_t H = A * 0x9E3779B1u ^ (B + 0x7F4A7C15u) * 0x85EBCA77u ^ (C + 0x165667B1u) * 0xC2B2AE3Du;
	H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 12; H *= 0x297A2D39u; H ^= H >> 15;
	return H;
}

void Brush::Use(Skin Kind, Rgb Colour, double GrimeLow, double GrimeHigh, double Glossy)
{
	K = Kind;
	Tint = Colour;
	Lo = GrimeLow;
	Hi = GrimeHigh < 0.0 ? GrimeLow : GrimeHigh;
	Shine = Glossy;
}

int32_t Brush::Put(const V3& Local, const V3& Normal, double U, double V, double Dirt)
{
	const V3 P = F.At(Local.X, Local.Y, Local.Z), N = Unit(F.Dir(Normal.X, Normal.Y, Normal.Z));
	// game (x, y up, z) is Unreal (x, z, y)
	M.Verts.push_back({static_cast<float>(P.X * 100), static_cast<float>(P.Z * 100), static_cast<float>(P.Y * 100),
		static_cast<float>(N.X), static_cast<float>(N.Z), static_cast<float>(N.Y),
		static_cast<float>(U), static_cast<float>(V), static_cast<float>(K), static_cast<float>(Shine),
		Tint.R, Tint.G, Tint.B, static_cast<float>(std::clamp(Dirt, 0.0, 1.0))});
	return static_cast<int32_t>(M.Verts.size()) - 1;
}

void Brush::Wind(int32_t A, int32_t B, int32_t C)
{
	const Vert &Va = M.Verts[A], &Vb = M.Verts[B], &Vc = M.Verts[C];
	const V3 Face = Cross({Vb.X - Va.X, Vb.Y - Va.Y, Vb.Z - Va.Z}, {Vc.X - Va.X, Vc.Y - Va.Y, Vc.Z - Va.Z});
	const V3 Want{Va.Nx + Vb.Nx + Vc.Nx, Va.Ny + Vb.Ny + Vc.Ny, Va.Nz + Vb.Nz + Vc.Nz};
	if (Dot(Face, Face) < 1e-10) return;  // no area
	// Unreal is left handed: the front of a triangle is where this cross product points away from
	const bool bFlip = Dot(Face, Want) > 0.0;
	M.Tris.insert(M.Tris.end(), {A, bFlip ? C : B, bFlip ? B : C});
	M.Slots.push_back(Into);
}

void Brush::Quad(V3 A, V3 B, V3 C, V3 D, V3 Out)
{
	V3 N = Cross(Sub(C, A), Sub(D, B));
	if (Dot(N, Out) < 0.0) N = Mul(N, -1.0);
	const V3 Along = Unit(Sub(B, A)), Up = Unit(Cross(Unit(N), Along));
	const double Y0 = std::min({A.Y, B.Y, C.Y, D.Y}), Y1 = std::max({A.Y, B.Y, C.Y, D.Y});
	int32_t I[4];
	int32_t Q = 0;
	for (const V3& P : {A, B, C, D})
	{
		const double T = Y1 - Y0 > 1e-6 ? (P.Y - Y0) / (Y1 - Y0) : 0.5;
		I[Q++] = Put(P, N, Dot(P, Along), Dot(P, Up), Lo + (Hi - Lo) * T);
	}
	Wind(I[0], I[1], I[2]);
	Wind(I[0], I[2], I[3]);
}

void Brush::Tri(V3 A, V3 B, V3 C, V3 Out)
{
	V3 N = Cross(Sub(B, A), Sub(C, A));
	if (Dot(N, Out) < 0.0) N = Mul(N, -1.0);
	const V3 Along = Unit(Sub(B, A)), Up = Unit(Cross(Unit(N), Along));
	int32_t I[3];
	int32_t Q = 0;
	for (const V3& P : {A, B, C}) I[Q++] = Put(P, N, Dot(P, Along), Dot(P, Up), Lo);
	Wind(I[0], I[1], I[2]);
}

void Brush::Panel(double S0, double Y0, double S1, double Y1, double O)
{
	if (S1 - S0 < 1e-4 || Y1 - Y0 < 1e-4) return;
	Quad({S0, Y0, O}, {S1, Y0, O}, {S1, Y1, O}, {S0, Y1, O}, {0, 0, 1});
}

void Brush::PanelIn(double S0, double Y0, double S1, double Y1, double O)
{
	if (S1 - S0 < 1e-4 || Y1 - Y0 < 1e-4) return;
	Quad({S0, Y0, O}, {S1, Y0, O}, {S1, Y1, O}, {S0, Y1, O}, {0, 0, -1});
}

void Brush::Box(double S0, double Y0, double O0, double S1, double Y1, double O1, uint32_t Which)
{
	if (Which & Front) Quad({S0, Y0, O1}, {S1, Y0, O1}, {S1, Y1, O1}, {S0, Y1, O1}, {0, 0, 1});
	if (Which & Back) Quad({S0, Y0, O0}, {S1, Y0, O0}, {S1, Y1, O0}, {S0, Y1, O0}, {0, 0, -1});
	if (Which & Left) Quad({S0, Y0, O0}, {S0, Y0, O1}, {S0, Y1, O1}, {S0, Y1, O0}, {-1, 0, 0});
	if (Which & Right) Quad({S1, Y0, O0}, {S1, Y0, O1}, {S1, Y1, O1}, {S1, Y1, O0}, {1, 0, 0});
	if (Which & Top) Quad({S0, Y1, O0}, {S1, Y1, O0}, {S1, Y1, O1}, {S0, Y1, O1}, {0, 1, 0});
	if (Which & Bottom) Quad({S0, Y0, O0}, {S1, Y0, O0}, {S1, Y0, O1}, {S0, Y0, O1}, {0, -1, 0});
}

void Brush::Bevel(double S0, double Y0, double O0, double S1, double Y1, double O1, double C, uint32_t Which)
{
	Quad({S0 + C, Y0 + C, O1}, {S1 - C, Y0 + C, O1}, {S1 - C, Y1 - C, O1}, {S0 + C, Y1 - C, O1}, {0, 0, 1});
	Quad({S0, Y0, O1 - C}, {S1, Y0, O1 - C}, {S1 - C, Y0 + C, O1}, {S0 + C, Y0 + C, O1}, {0, -1, 1});
	Quad({S0 + C, Y1 - C, O1}, {S1 - C, Y1 - C, O1}, {S1, Y1, O1 - C}, {S0, Y1, O1 - C}, {0, 1, 1});
	Quad({S0, Y0, O1 - C}, {S0 + C, Y0 + C, O1}, {S0 + C, Y1 - C, O1}, {S0, Y1, O1 - C}, {-1, 0, 1});
	Quad({S1 - C, Y0 + C, O1}, {S1, Y0, O1 - C}, {S1, Y1, O1 - C}, {S1 - C, Y1 - C, O1}, {1, 0, 1});
	Box(S0, Y0, O0, S1, Y1, O1 - C, Which & ~static_cast<uint32_t>(Front));
}

void Brush::Rod(V3 A, V3 B, double Radius, int32_t Sides, bool Caps, double Radius2)
{
	const double Rb = Radius2 < 0.0 ? Radius : Radius2;
	const V3 Axis = Unit(Sub(B, A));
	const V3 U = Unit(Cross(std::fabs(Axis.Y) < 0.9 ? V3{0, 1, 0} : V3{1, 0, 0}, Axis)), W = Cross(Axis, U);
	const double Len = std::sqrt(Dot(Sub(B, A), Sub(B, A)));
	const int32_t First = static_cast<int32_t>(M.Verts.size());
	for (int32_t I = 0; I <= Sides; ++I)
	{
		const double T = 2.0 * Pi * I / Sides;
		const V3 Out = Add(Mul(U, std::cos(T)), Mul(W, std::sin(T)));
		const V3 Lean = Unit(Add(Mul(Out, std::max(Len, 1e-6)), Mul(Axis, Radius - Rb)));  // a taper faces its thin end
		Put(Add(A, Mul(Out, Radius)), Lean, T * Radius, 0.0, Lo);
		Put(Add(B, Mul(Out, Rb)), Lean, T * Radius, Len, Hi);
	}
	for (int32_t I = 0; I < Sides; ++I)
	{
		const int32_t Q = First + I * 2;
		Wind(Q, Q + 2, Q + 3);
		Wind(Q, Q + 3, Q + 1);
	}
	if (!Caps) return;
	for (int32_t End = 0; End < 2; ++End)
	{
		const V3 C = End ? B : A, N = End ? Axis : Mul(Axis, -1.0);
		const double R = End ? Rb : Radius;
		const int32_t Mid = Put(C, N, 0, 0, Lo);
		int32_t Prev = -1;
		for (int32_t I = 0; I <= Sides; ++I)
		{
			const double T = 2.0 * Pi * I / Sides;
			const int32_t Now = Put(Add(C, Add(Mul(U, std::cos(T) * R), Mul(W, std::sin(T) * R))), N, std::cos(T) * R, std::sin(T) * R, Lo);
			if (Prev >= 0) Wind(Mid, Prev, Now);
			Prev = Now;
		}
	}
}

void Brush::Bar(V3 A, V3 B, double Wide, double Deep)
{
	const V3 Axis = Unit(Sub(B, A));
	const V3 U = Mul(Unit(Cross(std::fabs(Axis.Y) < 0.95 ? V3{0, 1, 0} : V3{0, 0, 1}, Axis)), Wide * 0.5);
	const V3 W = Mul(Unit(Cross(Axis, U)), Deep * 0.5);
	const V3 Corner[4] = {Add(U, W), Sub(W, U), Mul(Add(U, W), -1.0), Sub(U, W)};
	for (int32_t I = 0; I < 4; ++I)
	{
		const V3 C0 = Corner[I], C1 = Corner[(I + 1) % 4];
		Quad(Add(A, C0), Add(B, C0), Add(B, C1), Add(A, C1), Add(C0, C1));
	}
	Quad(Add(A, Corner[0]), Add(A, Corner[1]), Add(A, Corner[2]), Add(A, Corner[3]), Mul(Axis, -1.0));
	Quad(Add(B, Corner[0]), Add(B, Corner[1]), Add(B, Corner[2]), Add(B, Corner[3]), Axis);
}

void Brush::Drum(double S, double O, double Y0, double Y1, double R0, double R1, int32_t Sides, bool TopCap)
{
	Rod({S, Y0, O}, {S, Y1, O}, R0, Sides, false, R1);
	if (!TopCap || R1 < 1e-4) return;
	const int32_t Mid = Put({S, Y1, O}, {0, 1, 0}, 0, 0, Lo);
	int32_t Prev = -1;
	for (int32_t I = 0; I <= Sides; ++I)
	{
		const double T = 2.0 * Pi * I / Sides;
		const int32_t Now = Put({S + std::cos(T) * R1, Y1, O + std::sin(T) * R1}, {0, 1, 0}, std::cos(T) * R1, std::sin(T) * R1, Lo);
		if (Prev >= 0) Wind(Mid, Prev, Now);
		Prev = Now;
	}
}

void Brush::Moulding(double S0, double S1, const std::vector<std::pair<double, double>>& Outline, bool Ends)
{
	for (size_t I = 0; I + 1 < Outline.size(); ++I)
	{
		const auto [Oa, Ya] = Outline[I];
		const auto [Ob, Yb] = Outline[I + 1];
		// going up the outline, outside is to the right of the direction of travel
		Quad({S0, Ya, Oa}, {S1, Ya, Oa}, {S1, Yb, Ob}, {S0, Yb, Ob}, {0, -(Ob - Oa), Yb - Ya});
	}
	if (!Ends || Outline.size() < 3) return;
	for (const double S : {S0, S1})
	{
		for (size_t I = 1; I + 1 < Outline.size(); ++I)
		{
			Tri({S, Outline[0].second, Outline[0].first}, {S, Outline[I].second, Outline[I].first},
				{S, Outline[I + 1].second, Outline[I + 1].first}, {S == S0 ? -1.0 : 1.0, 0, 0});
		}
	}
}

void Brush::Lump(double S, double O, double Y, double Rs, double Ro, double H, uint32_t Seed, int32_t Sides)
{
	Dice D(Seed);
	const V3 Peak{S + D.Range(-0.2, 0.2) * Rs, Y + H, O + D.Range(-0.2, 0.2) * Ro};
	std::vector<V3> Low, Mid;
	for (int32_t I = 0; I < Sides; ++I)
	{
		const double T = 2.0 * Pi * I / Sides, R = D.Range(0.8, 1.15), Q = D.Range(0.45, 0.68);
		Low.push_back({S + std::cos(T) * Rs * R, Y, O + std::sin(T) * Ro * R});
		Mid.push_back({S + std::cos(T) * Rs * Q, Y + H * D.Range(0.6, 0.95), O + std::sin(T) * Ro * Q});
	}
	for (int32_t I = 0; I < Sides; ++I)
	{
		const int32_t J = (I + 1) % Sides;
		const V3 Out{Low[I].X + Low[J].X - 2 * S, H * 0.6, Low[I].Z + Low[J].Z - 2 * O};
		Tri(Low[I], Low[J], Mid[J], Out);
		Tri(Low[I], Mid[J], Mid[I], Out);
		Tri(Mid[I], Mid[J], Peak, {Out.X * 0.4, 1, Out.Z * 0.4});
	}
}

double Brush::TextWidth(const char* Words, double Height)
{
	const double Cell = Height / 6.0;
	double At = 0.0;
	for (const char* C = Words; *C; ++C) At += (*C == ' ' ? 3.2 : *C == 'I' || *C == '\'' || *C == '.' ? 3.8 : 5.6) * Cell;
	return At > 0.0 ? At - 1.6 * Cell : 0.0;
}

double Brush::Text(const char* Words, double S, double Y, double O0, double O1, double Height, double Thick, bool Sides)
{
	const double Cell = Height / 6.0, Half = Thick * 0.5;
	double At = S;
	for (const char* C = Words; *C; ++C)
	{
		const bool bNarrow = *C == 'I' || *C == '\'' || *C == '.';
		if (const char* Strokes = StrokesOf(*C))
		{
			const double From = At - (bNarrow ? Cell : 0.0);
			int32_t Digits[4], Have = 0;
			for (const char* P = Strokes; *P; ++P)
			{
				if (*P == ' ') continue;
				Digits[Have++] = *P - '0';
				if (Have < 4) continue;
				Have = 0;
				double Ax = From + Digits[0] * Cell, Ay = Y + Digits[1] * Cell, Bx = From + Digits[2] * Cell, By = Y + Digits[3] * Cell;
				const double L = std::hypot(Bx - Ax, By - Ay);
				if (L < 1e-6) continue;
				const double Dx = (Bx - Ax) / L, Dy = (By - Ay) / L;
				// run on by half a stroke so the corners close
				Ax -= Dx * Half * 0.8; Ay -= Dy * Half * 0.8; Bx += Dx * Half * 0.8; By += Dy * Half * 0.8;
				const double Px = -Dy * Half, Py = Dx * Half;
				const V3 Q[4] = {{Ax + Px, Ay + Py, O1}, {Bx + Px, By + Py, O1}, {Bx - Px, By - Py, O1}, {Ax - Px, Ay - Py, O1}};
				Quad(Q[0], Q[1], Q[2], Q[3], {0, 0, 1});
				for (int32_t I = 0; Sides && I < 4; ++I)
				{
					const V3 A = Q[I], B = Q[(I + 1) % 4];
					Quad(A, B, {B.X, B.Y, O0}, {A.X, A.Y, O0}, {(A.X + B.X) * 0.5 - (Ax + Bx) * 0.5, (A.Y + B.Y) * 0.5 - (Ay + By) * 0.5, 0});
				}
			}
		}
		At += (*C == ' ' ? 3.2 : bNarrow ? 3.8 : 5.6) * Cell;
	}
	return At - S - 1.6 * Cell;
}
}
