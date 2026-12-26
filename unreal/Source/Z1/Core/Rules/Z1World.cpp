// Port of shared/world.js. Keep it step for step the same: the server is the authority and collides with that code.
#include "Z1World.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace z1
{
namespace
{
	constexpr int32_t GROUND = MAP_N * MAP_N;
	int32_t ClampI(int32_t V, int32_t Lo, int32_t Hi) { return V < Lo ? Lo : V > Hi ? Hi : V; }
}

bool World::LoadNav(const uint8_t* Raw, size_t Len)
{
	const size_t N = static_cast<size_t>(NodeCount);
	if (NodeCount < GROUND || Len != N * 9) return false;
	Edges.assign(Raw, Raw + N * 4);
	Flags.assign(Raw + N * 4, Raw + N * 5);
	Ramp.assign(Raw + N * 5, Raw + N * 6);
	RampStep.assign(Raw + N * 6, Raw + N * 7);
	BOf.resize(N);
	std::memcpy(BOf.data(), Raw + N * 7, N * 2);
	EdgesAtStart = Edges;
	FlagsAtStart = Flags;
	return true;
}

void World::IndexTrees()
{
	TreeAt.clear();
	for (const Tree& T : Trees) if (!T.Felled) TreeAt[GroundCell(T.X, T.Z)] = T.Id;
}

void World::Reset()
{
	Edges = EdgesAtStart;
	Flags = FlagsAtStart;
	for (Tree& T : Trees) T.Felled = false;
	IndexTrees();
}

double World::CellHeight(double X, double Z) const
{
	const double Gx = std::min(TN - 1.001, std::max(0.0, X / TGRID)), Gz = std::min(TN - 1.001, std::max(0.0, Z / TGRID));
	const int32_t I = static_cast<int32_t>(Gx), J = static_cast<int32_t>(Gz);
	const double U = Gx - I, V = Gz - J;
	const int32_t Q = J * TN + I;
	return (Height[Q] * (1 - U) + Height[Q + 1] * U) * (1 - V) + (Height[Q + TN] * (1 - U) + Height[Q + TN + 1] * U) * V;
}

int32_t World::GroundCell(double X, double Z) const
{
	const int32_t Cx = ClampI(static_cast<int32_t>(std::floor(X + MAP_HALF)), 0, MAP_N - 1);
	const int32_t Cz = ClampI(static_cast<int32_t>(std::floor(Z + MAP_HALF)), 0, MAP_N - 1);
	return Cz * MAP_N + Cx;
}

int32_t World::FloorOf(int32_t N) const
{
	if (N < GROUND) return 0;
	const Building& B = Buildings[BOf[N]];
	return 1 + (N - B.NodeBase) / (B.W * B.D);
}

int32_t World::CellX(int32_t N) const
{
	if (N < GROUND) return N % MAP_N;
	const Building& B = Buildings[BOf[N]];
	return B.Cx + ((N - B.NodeBase) % (B.W * B.D)) % B.W;
}

int32_t World::CellZ(int32_t N) const
{
	if (N < GROUND) return N / MAP_N;
	const Building& B = Buildings[BOf[N]];
	return B.Cz + ((N - B.NodeBase) % (B.W * B.D)) / B.W;
}

double World::NodeY(int32_t N, double X, double Z) const
{
	const int32_t Bi = BOf[N];
	if (Bi < 0) return HeightAt(X, Z);
	const Building& B = Buildings[Bi];
	const double Y = B.BaseY + FloorOf(N) * FLOOR_H;
	const uint8_t Rp = Ramp[N];
	if (!Rp) return Y;
	const double Fx = X + MAP_HALF - CellX(N), Fz = Z + MAP_HALF - CellZ(N);
	const int32_t Dir = Rp - 1;
	double T = Dir == 0 ? 1 - Fz : Dir == 1 ? Fx : Dir == 2 ? Fz : 1 - Fx;
	T = T < 0 ? 0 : T > 1 ? 1 : T;
	return Y + (RampStep[N] + T) * FLOOR_H / STAIR_LEN;
}

double World::GroundAt(int32_t N, double X, double Z, double Y) const
{
	const double G = NodeY(N, X, Z);
	return Timber == nullptr ? G : std::max(G, Timber->Surface(X, Z, std::max(Y, G) + 0.46));
}

int32_t World::NodeAt(double X, double Z, double Y) const
{
	const int32_t C = GroundCell(X, Z), Bi = BOf[C];
	if (Bi < 0) return C;
	const Building& B = Buildings[Bi];
	int32_t F = static_cast<int32_t>(std::max(0.0, std::min(B.Floors - 1.0, std::floor((Y - B.BaseY + 0.9) / FLOOR_H))));
	const int32_t Lx = C % MAP_N - B.Cx, Lz = C / MAP_N - B.Cz;
	int32_t N = BNode(B, F, Lx, Lz);
	while (F > 0 && (Flags[N] & Nf::HOLE)) { --F; N = BNode(B, F, Lx, Lz); }
	return N;
}

int32_t World::Neighbor(int32_t N, int32_t Dir) const
{
	const auto L = Links.find(N * 4 + Dir);
	if (L != Links.end() && (Ramp[N] || N >= GROUND)) return L->second;
	const int32_t X = CellX(N) + DIR_X[Dir], Z = CellZ(N) + DIR_Z[Dir];
	if (X < 0 || Z < 0 || X >= MAP_N || Z >= MAP_N) return -1;
	if (N < GROUND) return Z * MAP_N + X;
	const Building& B = Buildings[BOf[N]];
	if (X >= B.Cx && Z >= B.Cz && X < B.Cx + B.W && Z < B.Cz + B.D) return N + (DIR_X[Dir] + DIR_Z[Dir] * B.W);
	return Z * MAP_N + X;
}

void World::SetEdge(int32_t N, int32_t Dir, uint8_t Kind)
{
	if (N < 0 || N >= NodeCount || Dir < 0 || Dir > 3) return;
	Edges[N * 4 + Dir] = Kind;
	if (Links.count(N * 4 + Dir)) return;
	const int32_t M = Neighbor(N, Dir);
	if (M >= 0 && !(N >= GROUND && M < GROUND)) Edges[M * 4 + (Dir + 2) % 4] = Kind;
}

bool World::CanPass(int32_t N, int32_t Dir) const
{
	if (!Passable(Edges[N * 4 + Dir])) return false;
	const int32_t M = Neighbor(N, Dir);
	return M >= 0 && !(Flags[M] & Nf::BLOCKED);
}

bool World::FellTree(int32_t Id)
{
	if (Id < 0 || Id >= static_cast<int32_t>(Trees.size()) || Trees[Id].Felled) return false;
	Trees[Id].Felled = true;
	const int32_t C = GroundCell(Trees[Id].X, Trees[Id].Z);
	TreeAt.erase(C);
	Flags[C] &= static_cast<uint8_t>(~Nf::BLOCKED);
	return true;
}

void World::Move(Mover& E, double Dx, double Dz, double R) const
{
	const double Dist = std::hypot(Dx, Dz);
	const int32_t Steps = std::max(1, static_cast<int32_t>(std::ceil(Dist / 0.3)));
	for (int32_t S = 0; S < Steps; ++S)
	{
		E.X += Dx / Steps; E.Z += Dz / Steps;
		if (Timber != nullptr && E.HasY && !E.Vault) Timber->Push(E, R, E.Y, E.IsActor);
		Resolve(E, R);
	}
}

void World::Resolve(Mover& E, double R) const
{
	const double Rr = R + WALL_T / 2;
	for (int32_t It = 0; It < 2; ++It)
	{
		const double Cx = CellX(E.Node) - MAP_HALF, Cz = CellZ(E.Node) - MAP_HALF;
		double Fx = E.X - Cx, Fz = E.Z - Cz;
		const int32_t N = E.Node;
		const bool Op[4] = {Open(N, 0), Open(N, 1), Open(N, 2), Open(N, 3)};
		if (!Op[3] && Fx < Rr) Fx = Rr;
		if (!Op[1] && Fx > 1 - Rr) Fx = 1 - Rr;
		if (!Op[0] && Fz < Rr) Fz = Rr;
		if (!Op[2] && Fz > 1 - Rr) Fz = 1 - Rr;
		// wall ends poking into this cell's corners
		static const int32_t Corner[4][4] = {{0, 3, 0, 0}, {0, 1, 1, 0}, {2, 3, 0, 1}, {2, 1, 1, 1}};
		for (const auto& C : Corner)
		{
			const int32_t A = C[0], B = C[1];
			if (!Op[A] || !Op[B]) continue;
			const int32_t Na = Neighbor(N, A), Nb = Neighbor(N, B);
			if (Open(Na, B) && Open(Nb, A)) continue;
			const double Ox = Fx - C[2], Oz = Fz - C[3], Dd = std::hypot(Ox, Oz);
			if (Dd < Rr && Dd > 1e-5) { Fx = C[2] + Ox / Dd * Rr; Fz = C[3] + Oz / Dd * Rr; }
		}
		// trees are round
		if (N < GROUND)
		{
			for (int32_t J = -1; J <= 1; ++J) for (int32_t I = -1; I <= 1; ++I)
			{
				const auto Found = TreeAt.find(N + J * MAP_N + I);
				if (Found == TreeAt.end()) continue;
				const Tree& T = Trees[Found->second];
				const double Ox = Cx + Fx - T.X, Oz = Cz + Fz - T.Z, Dd = std::hypot(Ox, Oz), Reach = R + 0.28 * T.S;
				if (Dd < Reach && Dd > 1e-5) { Fx += Ox / Dd * (Reach - Dd); Fz += Oz / Dd * (Reach - Dd); }
			}
		}
		E.X = Cx + Fx; E.Z = Cz + Fz;
		int32_t Dir = -1;
		if (Fx < 0) Dir = 3; else if (Fx >= 1) Dir = 1; else if (Fz < 0) Dir = 0; else if (Fz >= 1) Dir = 2;
		if (Dir < 0) return;
		if (Op[Dir]) E.Node = Neighbor(N, Dir);
		else
		{
			E.X = Cx + std::min(1 - Rr, std::max(Rr, Fx)); E.Z = Cz + std::min(1 - Rr, std::max(Rr, Fz));
			return;
		}
	}
}

uint8_t World::BaseKind(int32_t N, int32_t Dir) const
{
	uint8_t Kind = 0;
	if (Timber != nullptr && Timber->Original(N, Dir, Kind)) return Kind;
	return Edges[N * 4 + Dir];
}

bool World::Open(int32_t N, int32_t Dir) const
{
	if (N < 0) return false;
	// timber stops bodies by its real shape, not by cells; a shut door behind it is still shut
	if (Timber != nullptr && Timber->Owns(N, Dir)) { if (!Passable(BaseKind(N, Dir))) return false; }
	else if (!Passable(Edges[N * 4 + Dir])) return false;
	const int32_t M = Neighbor(N, Dir);
	if (M < 0) return false;
	return !(Flags[M] & Nf::BLOCKED) || (M < GROUND && TreeAt.count(M));
}

int32_t World::NodeAtAir(int32_t Cx, int32_t Cz, double Y) const
{
	if (Cx < 0 || Cz < 0 || Cx >= MAP_N || Cz >= MAP_N) return -2;
	const int32_t C = Cz * MAP_N + Cx, Bi = BOf[C];
	if (Bi < 0) return C;
	const Building& B = Buildings[Bi];
	const int32_t F = static_cast<int32_t>(std::floor((Y - B.BaseY) / FLOOR_H));
	return F >= B.Floors ? -1 : BNode(B, std::max(0, F), Cx - B.Cx, Cz - B.Cz);
}

bool World::SeeEdge(int32_t N, int32_t Dir, double Y) const
{
	const uint8_t K = BaseKind(N, Dir);
	if (K == Edge::OPEN || K == Edge::RAIL) return true;
	const double H = Y - (BOf[N] < 0 ? HeightAt(WorldX(N), WorldZ(N)) : Buildings[BOf[N]].BaseY + FloorOf(N) * FLOOR_H);
	if (K == Edge::WINDOW || K == Edge::WINDOW_BROKEN) return H > SILL_H && H < WIN_TOP;
	if (K == Edge::DOORWAY || K == Edge::DOOR_OPEN) return H < DOOR_H;
	if (K == Edge::FENCE || K == Edge::STRUCT) return H > 2.6;
	return false;
}

double World::Raycast(double X0, double Y0, double Z0, double X1, double Y1, double Z1) const
{
	const double F = RaycastMap(X0, Y0, Z0, X1, Y1, Z1);
	double H = 1;
	if (Timber != nullptr && Timber->Hit(X0, Y0, Z0, X1, Y1, Z1, H) && H < F) return H;
	return F;
}

double World::RaycastMap(double X0, double Y0, double Z0, double X1, double Y1, double Z1) const
{
	const double Inf = std::numeric_limits<double>::infinity();
	const double Dx = X1 - X0, Dz = Z1 - Z0, Dy = Y1 - Y0;
	int32_t Cx = static_cast<int32_t>(std::floor(X0 + MAP_HALF)), Cz = static_cast<int32_t>(std::floor(Z0 + MAP_HALF));
	const int32_t Sx = Dx > 0 ? 1 : Dx < 0 ? -1 : 0, Sz = Dz > 0 ? 1 : Dz < 0 ? -1 : 0;
	const double Ix = Dx != 0 ? std::fabs(1 / Dx) : Inf, Iz = Dz != 0 ? std::fabs(1 / Dz) : Inf;
	double Tx = Dx != 0 ? (Sx > 0 ? Cx + 1 - (X0 + MAP_HALF) : X0 + MAP_HALF - Cx) * Ix : Inf;
	double Tz = Dz != 0 ? (Sz > 0 ? Cz + 1 - (Z0 + MAP_HALF) : Z0 + MAP_HALF - Cz) * Iz : Inf;
	int32_t Cur = NodeAtAir(Cx, Cz, Y0);
	double Last = 0;
	for (int32_t G = 0; G < 4000; ++G)
	{
		const double T = std::min(Tx, Tz), Y = Y0 + Dy * std::min(1.0, T);
		// floors crossed while staying inside this column
		if (Cur >= 0 && BOf[Cur] >= 0)
		{
			const int32_t N2 = NodeAtAir(Cx, Cz, Y);
			if (N2 != Cur)
			{
				const int32_t Upper = N2 == -1 ? -1 : std::max(Cur, N2);
				if (Upper == -1 || !(Flags[Upper] & Nf::HOLE)) return (Last + std::min(1.0, T)) / 2;
				Cur = N2;
			}
		}
		else if (Cur >= 0) { const double M = std::min(1.0, T); if (Y < HeightAt(X0 + Dx * M, Z0 + Dz * M) - 0.05) return M; }
		else if (Cur == -1) { if (NodeAtAir(Cx, Cz, Y) >= 0) return std::min(1.0, T); }
		if (T >= 1) return 1;
		const int32_t Dir = Tx < Tz ? (Sx > 0 ? 1 : 3) : (Sz > 0 ? 2 : 0);
		Cx += DIR_X[Dir]; Cz += DIR_Z[Dir];
		if (Tx < Tz) Tx += Ix; else Tz += Iz;
		const int32_t Nx = NodeAtAir(Cx, Cz, Y);
		if (Nx == -2) return T;
		if (Cur >= 0 && BOf[Cur] >= 0) { if (!SeeEdge(Cur, Dir, Y)) return T; }
		else if (Nx >= 0 && BOf[Nx] >= 0) { if (!SeeEdge(Nx, (Dir + 2) % 4, Y)) return T; }
		else if (Cur >= 0 && !SeeEdge(Cur, Dir, Y)) return T;
		Cur = Nx; Last = T;
	}
	return 1;
}
}
