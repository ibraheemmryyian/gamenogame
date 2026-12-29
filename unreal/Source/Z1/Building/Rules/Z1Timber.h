// Freeform timber: geometry, contacts and support, nav rasterisation, collision, rays, snapping and cutting.
// A port of shared/timber.js. The server's copy is the truth; this one shows the truth early (the ghost,
// the "why not", collision). Plain C++: tested against the JavaScript by unreal/Tests/building_test.cpp.
#pragma once
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
#include "Z1TimberWorld.h"

namespace z1
{
namespace timber
{
constexpr double R = 0.175, D = R * 2, QL = 0.8, Sink = 0.4, PlankW = 0.3, PlankT = 0.06; // log radius, course height, a quarter of a log, post depth, plank
constexpr double Reach = 5.6, Step = 0.46, Span = QL * 4 - 0.4;
constexpr double Stair = 0.3, StairLift = 0.08; // rise from one step to the next (well within Step), and the first step's extra height
constexpr int CarryLogs = 2, CarryPlanks = 8;
constexpr double HpLog = 480, HpPlank = 90, HpDoor = 460;
constexpr int BlowsCross = 3, BlowsSplit = 3, BlowsSpike = 3, BlowsOpen = 2;
}

enum class Wood { Log, Plank, Door, Unknown };
const char* WoodName(Wood k);
Wood WoodFromName(const std::string& s);

struct Contact { double s0 = 0, s1 = 0; bool peg = false, lash = false; };
struct Earth
{
	enum Type { None, Planted, Span } type = None;
	double lo = 0, hi = 0;
};

struct Piece
{
	int id = 0;
	Wood k = Wood::Log;
	int q = 4; // quarters of a log
	Vec3 a, b;
	double hp = 0;
	bool hasU = false;
	Vec3 u;          // up vector of a plank's flat side
	bool sp = false; // sharpened
	double h = 0;    // door height
	bool open = false;
	int own = 0, cr = 0;

	// shape, filled by Timber
	double len = 0, r = 0;
	Vec3 dir, w;
	bool up = false, flat = false;
	// support
	Earth earth;
	bool peg = false, ok = true;
	std::vector<std::pair<int, Contact>> on; // what it rests on, in the order found
	std::vector<int> under;                  // what rests on it
	unsigned stamp = 0;
};

/** wood lying free */
struct Loose
{
	int id = 0;
	Wood k = Wood::Log;
	int q = 4;
	double x = 0, y = 0, z = 0, yaw = 0, pit = 0;
	bool sp = false;
};
/** wood on a shoulder */
struct Carried { Wood k = Wood::Log; int q = 4; bool sp = false; };

/** wood in a piece, in sixteenths of a log */
int Mass(Wood k, int q);
/** what the shoulder load costs: share of walking speed lost, fastest allowed, how much louder steps are */
struct LoadCost { double slow = 0, max = 0, step = 1; };
/** off: sixteenths somebody else is taking of it, holding the other end */
LoadCost Load(const std::vector<Carried>& c, double off = 0);
const char* SizeWord(Wood k, int q);

struct SegHit { double d = 0, s = 0, t = 0; Vec3 x, y; };
/** closest approach of two segments: distance and parameters */
SegHit SegSeg(const Vec3& p1, const Vec3& q1, const Vec3& p2, const Vec3& q2);
void Shape(Piece& p);

struct RayHit { double f = 0, s = 0; int id = 0; Piece* p = nullptr; };

struct WallBit { double y0 = 0, y1 = 0; std::vector<int> ids; };
/** a map edge the timber closes */
struct OwnedEdge
{
	int kind = 0, orig = 0;
	bool main = true;
	double g = 0, h = 0, px = 0, pz = 0;
	std::vector<WallBit> wall;
	std::vector<std::array<double, 4>> segs;
};

struct Held { Wood k = Wood::Log; int q = 4, n = 1; bool sp = false; };
enum class LayMode { Lay, Stand };
struct Body { double x = 0, y = 0, z = 0; };
struct Look
{
	Held held;
	LayMode mode = LayMode::Lay;
	Vec3 o, d; // eye and unit view direction
	double yaw = 0, turn = 0;
	std::optional<Body> feet;
	/** wood that is marked out but not built; the ghost snaps to it and on top of it */
	const std::vector<Piece>* plans = nullptr;
};
struct Plan
{
	Piece piece;
	std::string label;
	const char* why = nullptr; // null when it may stand there
	double cost = 0;
	int plan = 0;      // the mark this would fill
	bool mark = false; // may be marked out, even where it cannot be built yet
};

/** ground the dead-proof settlement keeps free of timber (cells) */
struct KeepClear { double x = 0, z = 0, r = 0; };

/** The timber standing on the map. It hooks itself into the map (z1::World::Timber), as shared/timber.js does. */
class Timber : public TimberHook
{
public:
	explicit Timber(World& world) : World_(world) { World_.Timber = this; }
	~Timber() override { if (World_.Timber == this) World_.Timber = nullptr; }
	Timber(const Timber&) = delete;
	Timber& operator=(const Timber&) = delete;

	void Clear();
	/** put a piece in, link its contacts, update nav. Returns nav cells that changed */
	std::vector<int> Insert(const Piece& p, bool raster = true);
	std::vector<int> Remove(int id, bool raster = true);
	Piece* Find(int id);
	const std::vector<int>& Order() const { return Order_; }
	int Count() const { return static_cast<int>(Order_.size()); }
	/** pieces whose footprint comes within the box */
	std::vector<Piece*> PiecesIn(double x0, double z0, double x1, double z1);
	/** pieces around the box of a piece */
	std::vector<Piece*> Around(const Piece& p, double pad = 0.5);

	// support
	double GroundAt(double x, double z) const { return World_.HeightAt(x, z); }
	/** could this new piece stand where it is? It is not added */
	bool WouldStand(Piece& p);
	std::vector<int> Dependents(const std::vector<int>& ids);
	/** settle what depended on `ids` from the ground up; returns those nothing holds any more */
	std::vector<int> Settle(const std::vector<int>& ids);
	std::vector<Piece*> Feet(Piece& p);
	bool Braced(const Piece& p);

	// nav
	bool Owns(int32_t n, int32_t d) const override { return Owned_.count(Key(n, d)) != 0; }
	const OwnedEdge* OwnedAt(int n, int d) const;
	bool Original(int32_t n, int32_t d, uint8_t& kind) const override;
	std::vector<int> Raster(const Piece& p);
	Piece* Target(int n, int d);
	double EdgeHp(int n, int d);
	/** distance to the wall as motion measures distance to a cell edge: .34 when touching */
	double ReachTo(int n, int d, double x, double z) const;
	void HoldDead(int n, double& x, double& z, double r) const;

	// bodies
	/** highest wood a person at x,z can stand on without it being above `max`; -inf if none */
	double Surface(double x, double z, double max) override;
	Piece* Stood() const { return Stood_; }
	/** push a living body (feet at y) out of solid wood; true if it moved */
	bool Push(double& x, double& z, bool crouch, double r, double y, bool lenient = false);
	/** the map's own move calls these two */
	void Push(Mover& e, double r, double y, bool lenient) override { Push(e.X, e.Z, Crouched, r, y, lenient); }
	bool Hit(double x0, double y0, double z0, double x1, double y1, double z1, double& f) override;
	/** the mover carries no stance, so whoever moves the local player says whether they crouch */
	bool Crouched = false;
	/** Haven's ground stays clear; set it from the map's sites */
	void SetKeepClear(const KeepClear& site) { Clear_ = site; }
	std::optional<RayHit> Hit(const Vec3& a, const Vec3& b, const Piece* skip = nullptr);
	Piece* Between(const Vec3& a, const Vec3& b);
	int NodeFor(double x, double y, double z, int node);

	// placing
	bool Overlaps(const Piece& p, const Piece& s) const;
	/** null when it may stand there, else the reason to show */
	const char* Check(Piece& p);
	bool BlocksBody(const Piece& p, const Body& a, double r = 0.3) const;
	/** gaps between jambs that a door would close, near a point */
	std::vector<Piece> Openings(const Vec3& A);
	/** what would the held piece do here */
	std::optional<Plan> Propose(const Look& look);
	/** run fn as though the plans stood, so that a plan can rest on a plan */
	template <class F> auto WithPlans(const std::vector<Piece>& plans, F&& fn)
	{
		std::vector<int> added;
		for (const Piece& p : plans)
			if (!Find(p.id)) { Insert(p, false); added.push_back(p.id); }
		auto result = fn();
		for (auto it = added.rbegin(); it != added.rend(); ++it) Remove(*it, false);
		Stood_ = nullptr;
		return result;
	}
	/** the plan under the eye that the held wood would fill, or null */
	const Piece* PlanAt(const std::vector<Piece>& plans, const z1::Held& held, const Vec3& o, const Vec3& d);

	World& Rules() { return World_; }
	timberworld::Map Map() const { return {World_, this}; }

private:
	static long long Key(int n, int d) { return static_cast<long long>(n) * 4 + d; }
	template <class F> void ForNear(double x0, double z0, double x1, double z1, F&& cb);
	template <class F> void ForCells(const Piece& p, double pad, F&& cb) const;
	Earth TouchEarth(Piece& p);
	std::optional<Contact> ContactOf(const Piece& P, const Piece& S) const;
	bool Held_(const Piece& P, const std::vector<Contact>& spans) const;
	bool Stands(const Piece& P);
	double Top(const Piece& p, double x, double z, double slack = 0.1) const; // NaN when nothing there
	bool Window(double x, double z) const;
	/** walls, floors and terrain only (world._raycast) */
	double MapRay(const Vec3& a, const Vec3& b);
	double Soil(const Vec3& o, const Vec3& d, double farM, double f) const;

	struct Line
	{
		double ax = 0, az = 0, bx = 0, bz = 0, ay = 0, by = 0, lo = 0, hi = 0, ext = 0;
		std::vector<int> ids;
	};
	std::vector<Line> Lines(const std::vector<Piece*>& list) const;
	std::optional<OwnedEdge> EdgeAt(int n, int d, const std::vector<Line>& lines, int orig) const;
	void LowFloor(int n, const std::vector<Piece*>& list);

	World& World_;
	std::unordered_map<int, std::unique_ptr<Piece>> Pieces_;
	std::vector<int> Order_;
	std::unordered_map<int, std::vector<Piece*>> Grid_;
	std::map<long long, OwnedEdge> Owned_;
	std::unordered_map<int, double> Low_;
	unsigned Stamp_ = 0;
	Piece* Stood_ = nullptr;
	std::optional<KeepClear> Clear_;
	std::optional<Plan> ProposeBuilt(const Look& look);
	bool MapOnly_ = false;
	bool HasBox_ = false;
	double Box_[5] = {};
};

// --- the axe
struct Cut { char m = 0; int at = 0, blows = 0; }; // m: 'c' cross, 's' split, 'k' spike, 0 = nothing
const char* CutName(char m);
/** what a blow at s metres along a piece would begin */
Cut CutAt(const Piece& p, double s);
/** pieces after a cut; wood in = wood out */
std::vector<Piece> CutPiece(const Piece& p, char m, int at);
struct OpeningCourse { Piece* p = nullptr; int from = 0, to = 0; };
struct OpeningCut { std::vector<OpeningCourse> list; int tall = 0; Vec3 c, dir; double h = 0, y0 = 0, y1 = 0; };
/** the courses of a wall that a doorway or window at this spot goes through, top first */
std::optional<OpeningCut> OpeningAt(Timber& T, Piece& p, double s, bool door);
struct CutOutResult { std::vector<Piece> keep; Piece out; };
CutOutResult CutOut(const Piece& p, int from, int to);

/** a log or plank lying free: its two ends */
std::array<Vec3, 2> LooseEnds(const Loose& l);
struct LooseHit { double f = 0, s = 0; const Loose* l = nullptr; };
std::optional<LooseHit> HitLoose(const std::vector<Loose>& list, const Vec3& o, const Vec3& d, double farM);
}
