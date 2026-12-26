// What timber meets in the map itself: the walls, floors and roofs of its buildings. A port of shared/timber-world.js.
#pragma once
#include <string>
#include <utility>
#include <vector>
#include "../../Core/Rules/Z1World.h"
#include "Z1Math.h"

namespace z1
{
class Timber;

/** top of a building's walls (its flat roof) */
inline double TopY(const Building& b) { return b.BaseY + b.Floors * FLOOR_H; }

namespace timberworld
{
constexpr double T2 = WALL_T / 2, Slab = 0.2, RailH = 1.05;

/** gable roofs, rise over run; every other type has a flat roof you can build on */
double RoofPitch(const std::string& type);
bool IsOpening(int kind);
bool IsWindow(int kind);

struct Band { double y0, y1; };
/** the solid height bands of one storey's cell edge, from the storey's floor */
std::vector<Band> Bands(int kind);

/** the map plus the timber on it (timber may be null) */
struct Map
{
	const World& w;
	const Timber* timber = nullptr;
	/** what an edge is underneath any timber that closes it */
	int BaseKind(int node, int dir) const;
};

double RoofY(const Building& b, double x, double z);
bool Inside(const Building& b, double x, double z, double m = 0);
/** buildings whose footprint comes within m of x,z (indices) */
std::vector<int> BuildingsNear(const World& w, double x, double z, double m);
/** does a ball of radius r at x,y,z cut into any building? */
bool Solid(const Map& map, double x, double y, double z, double r);
bool SolidIn(const Map& map, const Building& b, double x, double y, double z, double r, double eps = 0.03);

enum class Ground { Soil, Floor, Roof, Slope };
struct Below { double y; Ground kind; };
/** what a piece's underside at x,y,z can rest on: the surface at or below y (+ a little) */
Below FloorBelow(const World& w, double x, double y, double z);

/** the building face a point on (or just in front of) a wall belongs to */
struct Face
{
	double s = 0;
	int building = -1, f = 0, cx = 0, cz = 0, d = 0, k = 0;
	double nx = 0, nz = 0, ux = 0, uz = 0, line = 0, y0 = 0;
};
bool FaceAt(const Map& map, const Vec3& p, const Vec3& from, Face& out);

/** a run of openings along the wall line of a face */
struct Opening
{
	bool window = false;
	double ax = 0, az = 0, bx = 0, bz = 0, len = 0, y0 = 0, lo = 0, hi = 0;
};
std::vector<Opening> OpeningsOn(const Map& map, const Face& F, int reach = 3);

/** the first door or window of a building a sight line passes through, within `reachM` metres */
bool OpeningThrough(const Map& map, const Vec3& o, const Vec3& d, double reachM, Face& face, Vec3& at);
}
}
