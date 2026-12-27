// What makes timber feel physical: a log swinging into place, falling, flying when thrown, shuddering before it
// gives way, chips and dust, and the dashes that mark where the axe would bite. The numbers are those of
// client/src/render/timber.js. Only translation: a moving piece keeps the angle it comes to rest at.
#pragma once
#include <utility>
#include <vector>
#include "Z1Timber.h"

namespace z1::timberfx
{
enum class Move { Lay, Fall, Fly };

struct Motion
{
	Move kind = Move::Fall;
	double t = 0, s = 0.3, delay = 0;
	Vec3 from;  // where it starts, relative to where it comes to rest
	Vec3 vel;   // a thrown log's starting speed
	bool thrown = false;
};

/** where the wood is now, relative to its resting place */
Vec3 Offset(const Motion& a);
/** advances; true once it has come to rest */
bool Step(Motion& a, double dt);
/** how long a drop of this height takes, never less than a blink */
double FallSeconds(double height);
/** the shudder of wood about to give way; age = seconds since it began */
Vec3 Creak(double time, int id, double age);

struct Bit
{
	Vec3 at, vel;
	double age = 0, life = 1, size = 0.02;
	bool dust = false;
};

/** wood chips (they fall) and dust (it drifts and grows) */
class Bits
{
public:
	void Chips(const Vec3& at, int n);
	void Dust(const Vec3& at, double k);
	void Step(double dt);
	const std::vector<Bit>& All() const { return list; }

private:
	double Rnd(double a, double b);
	std::vector<Bit> list;
	unsigned seed = 1;
};

using Dash = std::pair<Vec3, Vec3>;
/** a cut in a piece running a to b: m as in z1::Cut ('c' across, 's' split, 'k' point), at in quarters, endB = the aim is on the b half */
std::vector<Dash> CutMark(const Vec3& a, const Vec3& b, Wood k, int q, char m, int at, bool endB);
/** the outline of a doorway or window on both faces of a wall */
std::vector<Dash> OpeningMark(const OpeningCut& o);
}
