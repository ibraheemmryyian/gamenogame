#include "Z1Cars.h"
#include <cmath>

namespace z1
{
namespace cars
{
const Spec& SpecOf(const std::string& model)
{
	for (const Spec& s : Specs())
		if (model == s.model) return s;
	return Specs().front(); // the sedan, as the web client falls back
}

std::array<double, 3> SizeOf(const Spec& s) { return {s.halfWidth * 2, s.height, s.length}; }

Pose PoseOf(const HeightFn& height, double x, double z, double rot, const std::array<double, 3>& size)
{
	const double sx = size[0], sz = size[2], s = std::sin(rot), k = std::cos(rot), wx = sx * 0.4, lz = sz * 0.3, bz = sz * 0.47;
	auto at = [&](double u, double v) { return height(x + k * u + s * v, z - s * u + k * v); };
	const double fl = at(-wx, lz), fr = at(wx, lz), rl = at(-wx, -lz), rr = at(wx, -lz);
	// forward and right along the ground, then up = forward x right
	Vec3 F{s * 2 * lz, (fl + fr - rl - rr) / 2, k * 2 * lz}, R{k * 2 * wx, (fr + rr - fl - rl) / 2, -s * 2 * wx};
	Vec3 up = Norm(Cross(F, R));
	const double mx = std::sin(MaxTiltDeg * 3.14159265358979323846 / 180), h = Hypot(up.x, up.z);
	if (h > mx)
	{
		const double q = mx / h;
		up = {up.x * q, std::sqrt(1 - mx * mx), up.z * q};
	}
	F = Norm(F);
	const double d = Dot(F, up);
	F = Norm(Sub(F, Scale(up, d)));
	R = Cross(up, F);
	const double mid = (fl + fr + rl + rr) / 4;
	double lift = 0;
	const double pts[8][2] = {{-wx, bz}, {wx, bz}, {-wx, -bz}, {wx, -bz}, {0, bz}, {0, -bz}, {-wx, 0}, {wx, 0}};
	for (const auto& p : pts) lift = std::max(lift, at(p[0], p[1]) - (mid + R.y * p[0] + F.y * p[1]) - 0.1);
	return {R, up, F, mid + lift, height(x, z), std::acos(std::min(1.0, up.y))};
}

std::vector<int> Cells(const World& w, const Car& c)
{
	std::vector<int> out;
	for (double u = -1.6; u <= 1.6; u += 0.8)
		for (const double v : {-0.5, 0.5})
		{
			const int n = w.GroundCell(c.x + std::sin(c.rot) * u + std::cos(c.rot) * v, c.z + std::cos(c.rot) * u - std::sin(c.rot) * v);
			if (w.BOf[n] < 0) out.push_back(n);
		}
	return out;
}

double PromptScore(const Vec3& eye, const Vec3& camera, const Vec3& dir, const Car& car)
{
	const Vec3 at{car.x, car.y + 0.9, car.z}, v = Sub(at, eye);
	if (Hypot(v.x, v.z) > PromptReach || std::fabs(v.y) > 2.6) return -1;
	const Vec3 c = Sub(at, camera);
	const double along = Dot(c, dir);
	if (along <= 0) return -1;
	const double off = std::sqrt(std::max(0.0, Dot(c, c) - along * along));
	if (off > PromptSlack) return -1;
	return off / PromptSlack + Hypot(v) * 0.12;
}

bool Yard::AlarmDead(int id, double now) const
{
	const auto a = AlarmUntil_.find(id);
	return a != AlarmUntil_.end() && now < a->second + 600;
}

bool Yard::Alarm(const Car& c, double now)
{
	if (!c.alarm || AlarmDead(c.id, now)) return false;
	AlarmUntil_[c.id] = now + AlarmSeconds;
	return true;
}

bool Yard::AlreadySearched(int id, double now) const
{
	const auto st = Searched_.find(id);
	return st != Searched_.end() && st->second != 0 && now - st->second < Restock * 2;
}

Searched Yard::Search(uint32_t seed, const Car* c, double px, double py, double pz, double now)
{
	Searched out;
	if (!c) { out.why = "No such car"; return out; }
	if (Hypot(c->x - px, c->z - pz) > ServerReach || std::fabs(c->y - py) > 2.5) { out.why = "Too far away"; return out; }
	if (AlreadySearched(c->id, now)) { out.why = "Already searched"; return out; }
	if (c->alarm && !AlarmDead(c->id, now)) out.setOffAlarm = Alarm(*c, now);
	const auto st = Searched_.find(c->id);
	const int epoch = st == Searched_.end() ? 0 : static_cast<int>(std::floor(st->second));
	Searched_[c->id] = now;
	Rng rng(Hash32(seed, static_cast<uint32_t>(c->id + 31337), static_cast<uint32_t>(epoch)));
	const std::string zone = loot::ZoneAt(c->x + MAP_HALF, c->z + MAP_HALF);
	double r = rng.Next() * 10; // nothing 3, one find 5, two finds 2
	const int k = (r -= 3) <= 0 ? 0 : (r -= 5) <= 0 ? 1 : 2;
	static const char* tables[] = {"home", "tools", "fuel", "food"};
	for (int i = 0; i < k; i++)
	{
		const char* table = tables[loot::PickIndex(rng, 4)];
		out.finds.push_back(loot::Roll(rng, table, zone));
	}
	return out;
}
}
}
