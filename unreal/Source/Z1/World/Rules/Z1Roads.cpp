#include "Z1Roads.h"
#include "Z1World.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace z1::roads
{
namespace
{
constexpr double Spacing = 2.0;   // metres between cross-sections
constexpr double Corner = 12.0;   // how far back from a bend the curve starts

struct Point { double X, Z; };
/** a cross-section: where the centre is, the unit vector to one side, and the distance along the road */
struct Section { double X, Z, Sx, Sz, S; };

double Hash(int32_t X, int32_t Z)
{
	uint32_t H = static_cast<uint32_t>(X) * 374761393u + static_cast<uint32_t>(Z) * 668265263u;
	H = (H ^ (H >> 13)) * 1274126177u;
	return static_cast<double>((H ^ (H >> 16)) & 0xffffffu) / 16777215.0;
}

double Length(Point A, Point B) { return std::hypot(B.X - A.X, B.Z - A.Z); }
Point Towards(Point A, Point B, double Distance)
{
	const double L = Length(A, B);
	const double K = L > 0.0 ? Distance / L : 0.0;
	return {A.X + (B.X - A.X) * K, A.Z + (B.Z - A.Z) * K};
}

/** the centre line with its bends rounded */
std::vector<Point> Rounded(const Line& Road)
{
	std::vector<Point> In;
	for (size_t I = 0; I + 1 < Road.Xz.size(); I += 2) In.push_back({Road.Xz[I], Road.Xz[I + 1]});
	if (In.size() < 3) return In;
	std::vector<Point> Out{In.front()};
	for (size_t I = 1; I + 1 < In.size(); ++I)
	{
		const Point B = In[I];
		const double Back = std::min({Corner, Length(In[I - 1], B) * 0.4, Length(B, In[I + 1]) * 0.4});
		const Point A = Towards(B, In[I - 1], Back), C = Towards(B, In[I + 1], Back);
		for (int32_t K = 0; K <= 8; ++K)
		{
			const double T = K / 8.0, U = 1.0 - T;
			Out.push_back({U * U * A.X + 2.0 * U * T * B.X + T * T * C.X, U * U * A.Z + 2.0 * U * T * B.Z + T * T * C.Z});
		}
	}
	Out.push_back(In.back());
	return Out;
}

/** cross-sections every Spacing metres, plus one at each distance in Also */
std::vector<Section> Cut(const std::vector<Point>& Path, const std::vector<double>& Also)
{
	std::vector<double> At{0.0};
	std::vector<double> Along{0.0};
	for (size_t I = 1; I < Path.size(); ++I) Along.push_back(Along.back() + Length(Path[I - 1], Path[I]));
	const double Total = Along.back();
	if (Total <= 0.0) return {};
	const int32_t Count = std::max(1, static_cast<int32_t>(std::ceil(Total / Spacing)));
	for (int32_t I = 1; I <= Count; ++I) At.push_back(Total * I / Count);
	for (const double S : Also) if (S > 0.0 && S < Total) At.push_back(S);
	std::sort(At.begin(), At.end());
	At.erase(std::unique(At.begin(), At.end(), [](double A, double B) { return std::abs(A - B) < 0.01; }), At.end());

	auto Where = [&](double S)
	{
		S = std::min(Total, std::max(0.0, S));
		size_t I = 1;
		while (I + 1 < Path.size() && Along[I] < S) ++I;
		return Towards(Path[I - 1], Path[I], S - Along[I - 1]);
	};
	std::vector<Section> Out;
	for (const double S : At)
	{
		const Point P = Where(S), A = Where(S - 1.0), B = Where(S + 1.0);
		const double L = Length(A, B);
		if (L <= 0.0) continue;
		Out.push_back({P.X, P.Z, -(B.Z - A.Z) / L, (B.X - A.X) / L, S});
	}
	return Out;
}

struct Builder
{
	std::vector<Quad>& Out;

	/** the piece of road between cross-sections A and B, from offset A0..A1 at A to B0..B1 at B */
	void Add(const Section& A, const Section& B, double A0, double A1, double B0, double B1, double Lift, Paint Colour, bool bFar)
	{
		Quad Q;
		const double X[4] = {A.X + A.Sx * A0, A.X + A.Sx * A1, B.X + B.Sx * B0, B.X + B.Sx * B1};
		const double Z[4] = {A.Z + A.Sz * A0, A.Z + A.Sz * A1, B.Z + B.Sz * B0, B.Z + B.Sz * B1};
		for (int32_t I = 0; I < 4; ++I) { Q.X[I] = static_cast<float>(X[I]); Q.Z[I] = static_cast<float>(Z[I]); }
		// face up: the same turn as the terrain's (x, z), (x, z+1), (x+1, z)
		if ((X[1] - X[0]) * (Z[2] - Z[0]) - (Z[1] - Z[0]) * (X[2] - X[0]) > 0.0)
		{
			std::swap(Q.X[0], Q.X[1]); std::swap(Q.Z[0], Q.Z[1]);
			std::swap(Q.X[2], Q.X[3]); std::swap(Q.Z[2], Q.Z[3]);
		}
		Q.Lift = static_cast<float>(Lift);
		Q.Colour = Colour;
		Q.bFar = bFar;
		Out.push_back(Q);
	}

	void Strip(const Section& A, const Section& B, double From, double To, double Lift, Paint Colour, bool bFar)
	{
		Add(A, B, From, To, From, To, Lift, Colour, bFar);
	}

	/** a strip whose two edges wander: each is Base plus up to Wander metres, by where on the map it is */
	void Ragged(const Section& A, const Section& B, double From, double FromWander, double To, double ToWander, double Side, double Lift, Paint Colour, bool bFar)
	{
		auto Edge = [Side](const Section& C, double Base, double Wander)
		{
			const double X = C.X + C.Sx * Base * Side, Z = C.Z + C.Sz * Base * Side;
			return (Base + (Noise(X / 2.7, Z / 2.7) - 0.5) * 2.0 * Wander) * Side;
		};
		Add(A, B, Edge(A, From, FromWander), Edge(A, To, ToWander), Edge(B, From, FromWander), Edge(B, To, ToWander), Lift, Colour, bFar);
	}
};

/** how far along street A each other street crosses it (the grid is square to the axes) */
std::vector<double> Crossings(const Line& A, const std::vector<Line>& Lines)
{
	std::vector<double> Out;
	const double Ax = A.Xz[0], Az = A.Xz[1], Bx = A.Xz[2], Bz = A.Xz[3];
	const bool bAlongX = std::abs(Bx - Ax) > std::abs(Bz - Az);
	for (const Line& Other : Lines)
	{
		if (Other.Type != Kind::Street || Other.Xz.size() < 4) continue;
		const bool bOtherAlongX = std::abs(Other.Xz[2] - Other.Xz[0]) > std::abs(Other.Xz[3] - Other.Xz[1]);
		if (bOtherAlongX == bAlongX) continue;
		const double S = bAlongX ? (Other.Xz[0] - Ax) * (Bx > Ax ? 1.0 : -1.0) : (Other.Xz[1] - Az) * (Bz > Az ? 1.0 : -1.0);
		Out.push_back(S);
	}
	std::sort(Out.begin(), Out.end());
	return Out;
}

void Street(Builder& Make, const Line& Road, const std::vector<Line>& Lines)
{
	if (Road.Xz.size() < 4) return;
	const std::vector<double> Cross = Crossings(Road, Lines);
	const bool bAlongX = std::abs(Road.Xz[2] - Road.Xz[0]) > std::abs(Road.Xz[3] - Road.Xz[1]);
	const double Half = Road.Half;
	// cuts where things begin and end, so nothing overruns a junction
	std::vector<double> Also;
	for (const double C : Cross)
		for (const double D : {Half, 7.0, 10.0, 10.6, 11.0, 12.0}) { Also.push_back(C - D); Also.push_back(C + D); }
	const std::vector<Section> Cuts = Cut(Rounded(Road), Also);
	for (size_t I = 0; I + 1 < Cuts.size(); ++I)
	{
		const Section& A = Cuts[I];
		const Section& B = Cuts[I + 1];
		const double Mid = (A.S + B.S) * 0.5;
		double Near = 1e9, Signed = 0.0;
		for (const double C : Cross) if (std::abs(Mid - C) < Near) { Near = std::abs(Mid - C); Signed = Mid - C; }
		const bool bJunction = Near < Half;
		// a junction's surface is drawn once, by the north-south street
		if (!(bJunction && bAlongX))
		{
			const int32_t Lanes = 5;
			for (int32_t L = 0; L < Lanes; ++L)
				Make.Strip(A, B, -Half + 2.0 * Half * L / Lanes, -Half + 2.0 * Half * (L + 1) / Lanes, 0.06, Paint::Asphalt, true);
		}
		if (bJunction) continue;
		if (Near > 7.0 && Near < 10.0)
		{
			// zebra crossing
			for (double O = -Half + 0.9; O < Half - 1.2; O += 1.2) Make.Strip(A, B, O, O + 0.6, 0.072, Paint::White, false);
		}
		else if (Near > 10.6 && Near < 11.0)
		{
			// stop line, across the half that drives into the junction
			const double Side = Signed > 0.0 ? 1.0 : -1.0;
			Make.Strip(A, B, Side * 0.3, Side * (Half - 0.5), 0.072, Paint::White, false);
		}
		else if (Near > 11.0)
		{
			for (const double O : {-0.17, 0.17}) Make.Strip(A, B, O - 0.06, O + 0.06, 0.072, Paint::Yellow, false);
			if (std::fmod(Mid, 8.0) < 3.0)
				for (const double O : {-3.0, 3.0}) Make.Strip(A, B, O - 0.06, O + 0.06, 0.072, Paint::White, false);
		}
	}
}

void Highway(Builder& Make, const Line& Road)
{
	const std::vector<Section> Cuts = Cut(Rounded(Road), {});
	const double Half = Road.Half;
	for (size_t I = 0; I + 1 < Cuts.size(); ++I)
	{
		const Section& A = Cuts[I];
		const Section& B = Cuts[I + 1];
		const int32_t Across = std::max(4, static_cast<int32_t>(std::ceil(Half / 3.0)));  // the runway is wider than a road
		for (int32_t L = 0; L < Across; ++L) Make.Strip(A, B, -Half + 2.0 * Half * L / Across, -Half + 2.0 * Half * (L + 1) / Across, 0.04, Paint::Asphalt, true);
		for (const double Side : {-1.0, 1.0})
		{
			Make.Ragged(A, B, Half - 0.1, 0.0, Half + 1.2, 0.45, Side, 0.026, Paint::Gravel, true);
			// worn earth between the gravel and the grass, so the edge does not end in one line
			Make.Ragged(A, B, Half + 0.7, 0.2, Half + 1.9, 0.9, Side, 0.014, Paint::Verge, false);
			Make.Strip(A, B, Side * (Half - 0.5), Side * (Half - 0.35), 0.05, Paint::White, false);
		}
		if (std::fmod((A.S + B.S) * 0.5, 9.0) < 4.0) Make.Strip(A, B, -0.09, 0.09, 0.05, Paint::Yellow, true);
	}
}

void DirtTrack(Builder& Make, const Line& Road)
{
	const std::vector<Section> Cuts = Cut(Rounded(Road), {});
	const double Half = Road.Half;
	for (size_t I = 0; I + 1 < Cuts.size(); ++I)
	{
		const Section& A = Cuts[I];
		const Section& B = Cuts[I + 1];
		for (const double Side : {-1.0, 1.0})
		{
			Make.Ragged(A, B, 0.0, 0.0, Half, 0.45, Side, 0.03, Paint::Earth, true);
			Make.Ragged(A, B, Half - 0.35, 0.3, Half + 0.6, 0.55, Side, 0.016, Paint::Verge, false);
			Make.Ragged(A, B, Half * 0.42 - 0.28, 0.1, Half * 0.42 + 0.28, 0.12, Side, 0.036, Paint::Rut, false);
		}
		// grass coming back between the wheels
		if (Noise(A.X / 5.0, A.Z / 5.0) > 0.42)
			for (const double Side : {-1.0, 1.0}) Make.Ragged(A, B, 0.0, 0.0, 0.22, 0.18, Side, 0.037, Paint::Tuft, false);
	}
}

/** whether the ground on fine chunks rises through this piece somewhere between its corners */
bool Bulges(const World& Map, const Quad& Q)
{
	for (const auto& [A, B] : {std::pair<int32_t, int32_t>{0, 1}, {2, 3}, {0, 2}, {1, 3}, {1, 2}})
	{
		const double Ends = (GroundY(Map, Q.X[A], Q.Z[A], 1) + GroundY(Map, Q.X[B], Q.Z[B], 1)) * 0.5;
		const double Middle = GroundY(Map, (Q.X[A] + Q.X[B]) * 0.5, (Q.Z[A] + Q.Z[B]) * 0.5, 1);
		if (Middle - Ends > Q.Lift * 0.7) return true;
	}
	return false;
}

void Fit(const World& Map, const Quad& Q, int32_t Depth, std::vector<Quad>& Out)
{
	if (Depth == 0 || !Bulges(Map, Q))
	{
		Out.push_back(Q);
		return;
	}
	// the point halfway across U and along V of the piece
	float X[3][3], Z[3][3];
	for (int32_t V = 0; V < 3; ++V)
		for (int32_t U = 0; U < 3; ++U)
		{
			const float Fu = U * 0.5f, Fv = V * 0.5f;
			X[V][U] = (Q.X[0] * (1 - Fu) + Q.X[1] * Fu) * (1 - Fv) + (Q.X[2] * (1 - Fu) + Q.X[3] * Fu) * Fv;
			Z[V][U] = (Q.Z[0] * (1 - Fu) + Q.Z[1] * Fu) * (1 - Fv) + (Q.Z[2] * (1 - Fu) + Q.Z[3] * Fu) * Fv;
		}
	for (int32_t V = 0; V < 2; ++V)
		for (int32_t U = 0; U < 2; ++U)
		{
			Quad Part = Q;
			for (int32_t K = 0; K < 4; ++K)
			{
				Part.X[K] = X[V + K / 2][U + K % 2];
				Part.Z[K] = Z[V + K / 2][U + K % 2];
			}
			Fit(Map, Part, Depth - 1, Out);
		}
}
}

double Noise(double X, double Z)
{
	const double Fx = std::floor(X), Fz = std::floor(Z);
	const int32_t I = static_cast<int32_t>(Fx), J = static_cast<int32_t>(Fz);
	double U = X - Fx, V = Z - Fz;
	U = U * U * (3.0 - 2.0 * U);
	V = V * V * (3.0 - 2.0 * V);
	const double A = Hash(I, J) + (Hash(I + 1, J) - Hash(I, J)) * U;
	const double B = Hash(I, J + 1) + (Hash(I + 1, J + 1) - Hash(I, J + 1)) * U;
	return A + (B - A) * V;
}

std::vector<Quad> Build(const std::vector<Line>& Lines, const World& Map)
{
	std::vector<Quad> Flat;
	Builder Make{Flat};
	for (const Line& Road : Lines)
	{
		if (Road.Type == Kind::Street) Street(Make, Road, Lines);
		else if (Road.Type == Kind::Highway) Highway(Make, Road);
		else DirtTrack(Make, Road);
	}
	std::vector<Quad> Out;
	Out.reserve(Flat.size());
	for (const Quad& Q : Flat) Fit(Map, Q, 3, Out);
	return Out;
}

double GroundY(const World& Map, double X, double Z, int32_t Step)
{
	const double Cx = X + MAP_HALF, Cz = Z + MAP_HALF;
	const double Gx = std::floor(Cx / Step) * Step, Gz = std::floor(Cz / Step) * Step;
	const double U = (Cx - Gx) / Step, V = (Cz - Gz) / Step;
	const double H10 = Map.CellHeight(Gx + Step, Gz), H01 = Map.CellHeight(Gx, Gz + Step);
	if (U + V <= 1.0)
	{
		const double H00 = Map.CellHeight(Gx, Gz);
		return H00 + (H10 - H00) * U + (H01 - H00) * V;
	}
	const double H11 = Map.CellHeight(Gx + Step, Gz + Step);
	return H11 + (H01 - H11) * (1.0 - U) + (H10 - H11) * (1.0 - V);
}
}
