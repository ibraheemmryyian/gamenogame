#include "Z1TimberWorld.h"
#include "Z1Timber.h"

namespace z1
{
namespace timberworld
{
double RoofPitch(const std::string& type)
{
	if (type == "house") return 0.62;
	if (type == "cabin") return 0.7;
	if (type == "barn") return 0.75;
	if (type == "barracks") return 0.22;
	if (type == "warehouse") return 0.2;
	return 0;
}

bool IsOpening(int k) { return k == Edge::DOOR || k == Edge::DOOR_OPEN || k == Edge::DOORWAY || k == Edge::WINDOW || k == Edge::WINDOW_BROKEN; }
bool IsWindow(int k) { return k == Edge::WINDOW || k == Edge::WINDOW_BROKEN; }

std::vector<Band> Bands(int k)
{
	if (k == Edge::OPEN) return {};
	if (k == Edge::RAIL) return {{0, RailH}};
	if (k == Edge::DOOR || k == Edge::DOOR_OPEN || k == Edge::DOORWAY) return {{DOOR_H, FLOOR_H}};
	if (IsWindow(k)) return {{0, SILL_H}, {WIN_TOP, FLOOR_H}};
	return {{0, FLOOR_H}}; // walls, and an opening someone boarded with a blueprint
}

int Map::BaseKind(int node, int dir) const
{
	uint8_t orig = 0;
	if (timber && timber->Original(node, dir, orig)) return orig;
	return w.EdgeKind(node, dir);
}

double RoofY(const Building& b, double x, double z)
{
	const double p = RoofPitch(b.Type);
	if (p == 0) return TopY(b);
	const bool ax = b.W >= b.D;
	const double run = (ax ? b.D : b.W) / 2.0, off = ax ? z + MAP_HALF - b.Cz - b.D / 2.0 : x + MAP_HALF - b.Cx - b.W / 2.0;
	return TopY(b) + p * std::max(0.0, run - std::fabs(off));
}

bool Inside(const Building& b, double x, double z, double m)
{
	const double lx = x + MAP_HALF - b.Cx, lz = z + MAP_HALF - b.Cz;
	return lx > -m && lz > -m && lx < b.W + m && lz < b.D + m;
}

std::vector<int> BuildingsNear(const World& w, double x, double z, double m)
{
	std::vector<int> out;
	const int x0 = FloorInt(x + MAP_HALF - m), x1 = FloorInt(x + MAP_HALF + m), z0 = FloorInt(z + MAP_HALF - m), z1 = FloorInt(z + MAP_HALF + m);
	for (int j = z0; j <= z1; j++)
		for (int i = x0; i <= x1; i++)
		{
			if (i < 0 || j < 0 || i >= MAP_N || j >= MAP_N) continue;
			const int b = w.BOf[j * MAP_N + i];
			if (b >= 0 && std::find(out.begin(), out.end(), b) == out.end()) out.push_back(b);
		}
	return out;
}

static int StoreyOf(const Building& b, double y) { return FloorInt((y - b.BaseY) / FLOOR_H); }
static int LocalNode(const World& w, const Building& b, int f, int gx, int gz) { return w.BNode(b, f, gx - b.Cx, gz - b.Cz); }

/** squared distance in plan from x,z to the border segment on side d of cell gx,gz */
static double ToBorder(int gx, int gz, int d, double x, double z)
{
	const double X = gx - MAP_HALF, Z = gz - MAP_HALF;
	double ax, az, bx, bz;
	if (d == 0) { ax = X; az = Z; bx = X + 1; bz = Z; }
	else if (d == 2) { ax = X; az = Z + 1; bx = X + 1; bz = Z + 1; }
	else if (d == 1) { ax = X + 1; az = Z; bx = X + 1; bz = Z + 1; }
	else { ax = X; az = Z; bx = X; bz = Z + 1; }
	const double ux = bx - ax, uz = bz - az, t = std::max(0.0, std::min(1.0, (x - ax) * ux + (z - az) * uz)), px = ax + ux * t - x, pz = az + uz * t - z;
	return px * px + pz * pz;
}

bool Solid(const Map& map, double x, double y, double z, double r)
{
	for (int i : BuildingsNear(map.w, x, z, r + T2))
		if (SolidIn(map, map.w.Buildings[i], x, y, z, r)) return true;
	return false;
}

bool SolidIn(const Map& map, const Building& b, double x, double y, double z, double r, double eps)
{
	const World& w = map.w;
	const double roof = TopY(b);
	const bool flat = RoofPitch(b.Type) == 0;
	if (Inside(b, x, z))
	{
		if (y - r < b.BaseY - eps && y + r > b.BaseY - 3) return true; // the floor slab and the foundation under it
		if (!flat && y - r < RoofY(b, x, z) - eps && y + r > roof - Slab) return true;
		if (y - r < roof - eps && y + r > roof - Slab + eps) return true; // the roof slab
		if (y > b.BaseY && y < roof)
		{ // floors between storeys: the slab under storey f+1 is [floor(f+1) - SLAB, floor(f+1)]
			const int gx = FloorInt(x + MAP_HALF), gz = FloorInt(z + MAP_HALF);
			for (int f = 1; f < b.Floors; f++)
			{
				const double fy = b.BaseY + f * FLOOR_H;
				if (y - r < fy - eps && y + r > fy - Slab + eps && !(w.Flags[LocalNode(w, b, f, gx, gz)] & Nf::HOLE)) return true;
			}
		}
	}
	if (y + r < b.BaseY || y - r > roof) return false;
	const double rr = (r + T2 - eps) * (r + T2 - eps);
	const int gx0 = std::max(b.Cx, FloorInt(x + MAP_HALF - r - T2)), gx1 = std::min(b.Cx + b.W - 1, FloorInt(x + MAP_HALF + r + T2));
	const int gz0 = std::max(b.Cz, FloorInt(z + MAP_HALF - r - T2)), gz1 = std::min(b.Cz + b.D - 1, FloorInt(z + MAP_HALF + r + T2));
	const int f0 = std::max(0, StoreyOf(b, y - r)), f1 = std::min(b.Floors - 1, StoreyOf(b, y + r));
	for (int f = f0; f <= f1; f++)
	{
		const double fy = b.BaseY + f * FLOOR_H, lo = y - r - fy, hi = y + r - fy;
		for (int gz = gz0; gz <= gz1; gz++)
			for (int gx = gx0; gx <= gx1; gx++)
			{
				const int n = LocalNode(w, b, f, gx, gz);
				for (int d = 0; d < 4; d++)
				{
					const int k = map.BaseKind(n, d);
					if (k == Edge::OPEN) continue;
					if (ToBorder(gx, gz, d, x, z) >= rr) continue;
					for (const Band& band : Bands(k))
						if (hi > band.y0 + eps && lo < band.y1 - eps) return true;
				}
			}
	}
	return false;
}

Below FloorBelow(const World& w, double x, double y, double z)
{
	const int c = w.GroundCell(x, z), bi = w.BOf[c];
	if (bi < 0) return {w.HeightAt(x, z), Ground::Soil};
	const Building& b = w.Buildings[bi];
	if (y >= TopY(b) - 0.05) return RoofPitch(b.Type) != 0 ? Below{RoofY(b, x, z), Ground::Slope} : Below{TopY(b), Ground::Roof};
	int f = std::max(0, std::min(b.Floors - 1, StoreyOf(b, y + 0.05)));
	const int gx = c % MAP_N, gz = c / MAP_N;
	while (f > 0 && (w.Flags[LocalNode(w, b, f, gx, gz)] & Nf::HOLE)) f--;
	return {b.BaseY + f * FLOOR_H, Ground::Floor};
}

bool FaceAt(const Map& map, const Vec3& p, const Vec3& from, Face& out)
{
	const World& w = map.w;
	bool found = false;
	for (int bi : BuildingsNear(w, p.x, p.z, 0.4))
	{
		const Building& b = w.Buildings[bi];
		if (p.y < b.BaseY - 0.2 || p.y > TopY(b) + 0.1) continue;
		const int f = std::max(0, std::min(b.Floors - 1, StoreyOf(b, p.y))), gx = FloorInt(p.x + MAP_HALF), gz = FloorInt(p.z + MAP_HALF);
		for (int j = -1; j <= 1; j++)
			for (int i = -1; i <= 1; i++)
			{
				const int cx = gx + i, cz = gz + j;
				if (cx < b.Cx || cz < b.Cz || cx >= b.Cx + b.W || cz >= b.Cz + b.D) continue;
				const int n = LocalNode(w, b, f, cx, cz);
				for (int d = 0; d < 4; d++)
				{
					const int k = map.BaseKind(n, d);
					if (k == Edge::OPEN || k == Edge::RAIL) continue;
					const double s = std::sqrt(ToBorder(cx, cz, d, p.x, p.z));
					if (s > T2 + 0.25) continue;
					const int nx = DIR_X[d], nz = DIR_Z[d];
					const double line = d == 1 || d == 3 ? cx - MAP_HALF + (d == 1 ? 1 : 0) : cz - MAP_HALF + (d == 2 ? 1 : 0);
					const int side = (d == 1 || d == 3 ? from.x - line : from.z - line) * (nx + nz) > 0 ? 1 : -1; // the viewer is outside this edge (1) or inside the wall's cell
					const double sc = s - (side > 0 ? 0 : 0.01);
					if (!found || sc < out.s)
					{
						found = true;
						out = Face{sc, bi, f, cx, cz, d, k, static_cast<double>(nx * side), static_cast<double>(nz * side), static_cast<double>(-nz), static_cast<double>(nx), line, b.BaseY + f * FLOOR_H};
					}
				}
			}
	}
	return found;
}

std::vector<Opening> OpeningsOn(const Map& map, const Face& F, int reach)
{
	const Building& b = map.w.Buildings[F.building];
	const bool alongX = F.d == 0 || F.d == 2;
	struct Run { bool window; int i0, i1; };
	std::vector<Run> runs;
	Run run{false, 0, 0};
	bool open = false;
	auto cellX = [&](int i) { return alongX ? F.cx + i : F.cx; };
	auto cellZ = [&](int i) { return alongX ? F.cz : F.cz + i; };
	for (int i = -reach; i <= reach; i++)
	{
		const int cx = cellX(i), cz = cellZ(i);
		int k = -1;
		if (cx >= b.Cx && cz >= b.Cz && cx < b.Cx + b.W && cz < b.Cz + b.D) k = map.BaseKind(LocalNode(map.w, b, F.f, cx, cz), F.d);
		const bool kind = k >= 0 && IsOpening(k), win = kind && IsWindow(k);
		if (kind && open && run.window == win && run.i1 == i - 1) { run.i1 = i; continue; }
		if (open) runs.push_back(run);
		open = kind;
		if (kind) run = {win, i, i};
	}
	if (open) runs.push_back(run);
	std::vector<Opening> out;
	for (const Run& r : runs)
	{
		const int ax = cellX(r.i0), az = cellZ(r.i0), bx = cellX(r.i1), bz = cellZ(r.i1);
		Opening o;
		o.window = r.window;
		o.len = r.i1 - r.i0 + 1; // the gap, from jamb to jamb
		o.ax = alongX ? ax - MAP_HALF : F.line;
		o.az = alongX ? F.line : az - MAP_HALF;
		o.bx = alongX ? bx + 1 - MAP_HALF : F.line;
		o.bz = alongX ? F.line : bz + 1 - MAP_HALF;
		o.y0 = F.y0;
		o.lo = r.window ? SILL_H : 0;
		o.hi = r.window ? WIN_TOP : DOOR_H;
		out.push_back(o);
	}
	return out;
}

bool OpeningThrough(const Map& map, const Vec3& o, const Vec3& d, double reachM, Face& face, Vec3& at)
{
	if (BuildingsNear(map.w, o.x, o.z, reachM + 1).empty()) return false;
	for (double t = 0.3; t < reachM; t += 0.07)
	{
		const Vec3 p{o.x + d.x * t, o.y + d.y * t, o.z + d.z * t};
		Face F;
		if (!FaceAt(map, p, o, F) || F.s > T2 + 0.05 || !IsOpening(F.k)) continue;
		const double h = p.y - F.y0;
		if (IsWindow(F.k) ? h > SILL_H - 0.1 && h < WIN_TOP + 0.1 : h > -0.1 && h < DOOR_H + 0.1) { face = F; at = p; return true; }
	}
	return false;
}
}
}
