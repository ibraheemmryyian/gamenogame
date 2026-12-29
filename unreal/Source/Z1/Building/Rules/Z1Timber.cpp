#include "Z1Timber.h"
#include <cstdlib>
#include <cstring>
#include <limits>

namespace z1
{
using namespace timber;

namespace
{
constexpr double Tol = 0.07, GTol = 0.26, Ext = 0.2, Notch = 0.2;
constexpr int Bucket = 2, BucketN = MAP_N / Bucket;
constexpr double TimberInf = std::numeric_limits<double>::infinity();
constexpr double TimberPi = 3.14159265358979323846;

/** how shut an edge is: timber may only make the map's edges more shut */
int Rank(int kind)
{
	switch (kind)
	{
	case Edge::OPEN: case Edge::DOORWAY: case Edge::DOOR_OPEN: return 0;
	case Edge::WINDOW_BROKEN: return 1;
	case Edge::DOOR: case Edge::WINDOW: return 2;
	case Edge::STRUCT: return 3;
	default: return -1;
	}
}

/** distance from a point to the surface of a piece (negative inside) */
double Surf(const Piece& S, const Vec3& x)
{
	const Vec3 m = Sub(x, S.a);
	const double s = Dot(m, S.dir);
	if (S.k == Wood::Plank)
	{
		const double a = std::max({0.0, -s, s - S.len}), b = std::max(0.0, std::fabs(Dot(m, S.w)) - PlankW / 2), c = std::fabs(Dot(m, S.u)) - PlankT / 2;
		return a != 0 || b != 0 ? Hypot3(a, b, std::max(0.0, c)) : c;
	}
	const Vec3 c = Add(S.a, S.dir, Clamp(s, 0, S.len));
	return Hypot(Sub(x, c)) - S.r;
}

std::optional<RayHit> RayLog(const Vec3& o, const Vec3& d, const Piece& p)
{
	const Vec3& u = p.dir;
	const Vec3 m = Sub(o, p.a);
	const double du = Dot(d, u), mu = Dot(m, u), A = Dot(d, d) - du * du, C = Dot(m, m) - mu * mu - R * R;
	if (C < 0 && mu > 0 && mu < p.len) return std::nullopt; // starts inside
	if (A > 1e-9)
	{
		const double b = Dot(d, m) - du * mu, q = b * b - A * C;
		if (q >= 0)
		{
			const double t = (-b - std::sqrt(q)) / A, s = mu + du * t;
			if (t >= 0 && t <= 1 && s >= 0 && s <= p.len) return RayHit{t, s};
		}
	}
	if (std::fabs(du) > 1e-9)
	{
		const double s = du > 0 ? 0 : p.len, t = (s - mu) / du;
		if (t >= 0 && t <= 1)
		{
			const Vec3 x = Add(m, d, t);
			if (Dot(x, x) - s * s <= R * R) return RayHit{t, s};
		}
	}
	return std::nullopt;
}

std::optional<RayHit> RayBox(const Vec3& o, const Vec3& d, const Piece& p) // planks and doors
{
	Vec3 ax[3], c;
	double h[3];
	if (p.k == Wood::Door)
	{
		if (p.open) return std::nullopt;
		const Vec3 w = Norm({p.b.x - p.a.x, 0, p.b.z - p.a.z});
		ax[0] = w; ax[1] = {0, 1, 0}; ax[2] = {-w.z, 0, w.x};
		c = Add(Mix(p.a, p.b, 0.5), {0, p.h / 2, 0});
		h[0] = p.len / 2; h[1] = p.h / 2; h[2] = 0.04;
	}
	else
	{
		ax[0] = p.dir; ax[1] = p.u; ax[2] = p.w;
		c = Mix(p.a, p.b, 0.5);
		h[0] = p.len / 2; h[1] = PlankT / 2; h[2] = PlankW / 2;
	}
	const Vec3 m = Sub(o, c);
	double lo = 0, hi = 1;
	for (int i = 0; i < 3; i++)
	{
		const double a = Dot(m, ax[i]), b = Dot(d, ax[i]);
		if (std::fabs(b) < 1e-9) { if (std::fabs(a) > h[i]) return std::nullopt; continue; }
		double t0 = (-h[i] - a) / b, t1 = (h[i] - a) / b;
		if (t0 > t1) std::swap(t0, t1);
		lo = std::max(lo, t0);
		hi = std::min(hi, t1);
		if (lo > hi) return std::nullopt;
	}
	if (lo <= 0) return std::nullopt;
	return RayHit{lo, Dot(Add(m, d, lo), ax[0]) + h[0]};
}

Piece Span2(Wood k, int q, const Vec3& a, const Vec3& b)
{
	Piece p;
	p.k = k; p.q = q; p.a = R3(a); p.b = R3(b);
	return p;
}

bool Contains(const std::vector<int>& v, int id) { return std::find(v.begin(), v.end(), id) != v.end(); }
}

const char* WoodName(Wood k)
{
	return k == Wood::Log ? "log" : k == Wood::Plank ? "plank" : k == Wood::Door ? "door" : "";
}
Wood WoodFromName(const std::string& s)
{
	return s == "log" ? Wood::Log : s == "plank" ? Wood::Plank : s == "door" ? Wood::Door : Wood::Unknown;
}

int Mass(Wood k, int q) { return k == Wood::Log ? q * 4 : k == Wood::Plank ? q : k == Wood::Door ? 16 : 0; }

LoadCost Load(const std::vector<Carried>& c, double off)
{
	if (c.empty()) return {0, TimberInf, 1};
	double m = -off;
	for (const Carried& q : c) m += Mass(q.k, q.q);
	const double k = std::min(2.0, m / 16), slow = JsRound((0.08 + k * 0.14) * 100) / 100;
	return {slow, 3 * (1 - slow) * 1.25, 1 + k * 0.35};
}

const char* SizeWord(Wood k, int q)
{
	if (k == Wood::Plank) return q == 4 ? "plank" : "short plank";
	static const char* names[] = {"", "quarter log", "half log", "long log", "log"};
	return q >= 0 && q <= 4 ? names[q] : "";
}

SegHit SegSeg(const Vec3& p1, const Vec3& q1, const Vec3& p2, const Vec3& q2)
{
	const Vec3 d1 = Sub(q1, p1), d2 = Sub(q2, p2), r = Sub(p1, p2);
	const double a = Dot(d1, d1), e = Dot(d2, d2), f = Dot(d2, r), c = Dot(d1, r), b = Dot(d1, d2), den = a * e - b * b;
	double s = den > 1e-9 * a * e ? Clamp((b * f - c * e) / den, 0, 1) : 0.5, t = (b * s + f) / e;
	if (t < 0) { t = 0; s = Clamp(-c / a, 0, 1); }
	else if (t > 1) { t = 1; s = Clamp((b - c) / a, 0, 1); }
	const Vec3 x = Add(p1, d1, s), y = Add(p2, d2, t);
	return {Hypot(Sub(x, y)), s, t, x, y};
}

void Shape(Piece& p)
{
	p.len = p.k == Wood::Door ? Hypot(p.b.x - p.a.x, p.b.z - p.a.z) : p.q * QL;
	p.dir = Norm(Sub(p.b, p.a));
	p.up = std::fabs(p.dir.y) > 0.97 && p.k != Wood::Door;
	p.flat = std::fabs(p.dir.y) < 0.26 && p.k != Wood::Door;
	p.r = p.k == Wood::Log ? R : PlankT / 2;
	if (p.k == Wood::Plank)
	{
		if (!p.hasU) { p.hasU = true; p.u = {0, 1, 0}; }
		p.w = Norm(Cross(p.dir, p.u));
	}
	if (p.up && p.b.y < p.a.y) { std::swap(p.a, p.b); p.dir = Scale(p.dir, -1); }
}

template <class F> void Timber::ForCells(const Piece& p, double pad, F&& cb) const
{
	const double x0 = std::min(p.a.x, p.b.x) - pad + MAP_HALF, x1 = std::max(p.a.x, p.b.x) + pad + MAP_HALF, z0 = std::min(p.a.z, p.b.z) - pad + MAP_HALF, z1 = std::max(p.a.z, p.b.z) + pad + MAP_HALF;
	for (int j = FloorInt(z0 / Bucket); j <= FloorInt(z1 / Bucket); j++)
		for (int i = FloorInt(x0 / Bucket); i <= FloorInt(x1 / Bucket); i++) cb(j * BucketN + i);
}

/** pieces whose footprint comes within the box */
template <class F> void Timber::ForNear(double x0, double z0, double x1, double z1, F&& cb)
{
	const unsigned st = ++Stamp_;
	for (int j = FloorInt((z0 + MAP_HALF) / Bucket), J = FloorInt((z1 + MAP_HALF) / Bucket); j <= J; j++)
		for (int i = FloorInt((x0 + MAP_HALF) / Bucket), I = FloorInt((x1 + MAP_HALF) / Bucket); i <= I; i++)
		{
			const auto g = Grid_.find(j * BucketN + i);
			if (g == Grid_.end()) continue;
			for (Piece* p : g->second)
				if (p->stamp != st) { p->stamp = st; cb(p); }
		}
}

Piece* Timber::Find(int id)
{
	const auto it = Pieces_.find(id);
	return it == Pieces_.end() ? nullptr : it->second.get();
}

std::vector<Piece*> Timber::PiecesIn(double x0, double z0, double x1, double z1)
{
	std::vector<Piece*> out;
	ForNear(x0, z0, x1, z1, [&](Piece* q) { out.push_back(q); });
	return out;
}

std::vector<Piece*> Timber::Around(const Piece& p, double pad)
{
	std::vector<Piece*> out;
	ForNear(std::min(p.a.x, p.b.x) - pad, std::min(p.a.z, p.b.z) - pad, std::max(p.a.x, p.b.x) + pad, std::max(p.a.z, p.b.z) + pad, [&](Piece* q) { if (q != &p) out.push_back(q); });
	return out;
}

void Timber::Clear()
{
	for (const auto& [k, o] : Owned_)
		if (o.main) World_.SetEdge(static_cast<int>(k >> 2), static_cast<int>(k & 3), o.orig);
	Pieces_.clear(); Order_.clear(); Grid_.clear(); Owned_.clear(); Low_.clear();
	HasBox_ = false;
	Stood_ = nullptr;
}

std::vector<int> Timber::Insert(const Piece& in, bool raster)
{
	if (Find(in.id)) Remove(in.id, raster);
	auto owned = std::make_unique<Piece>(in);
	Piece* p = owned.get();
	Shape(*p);
	Pieces_[p->id] = std::move(owned);
	Order_.push_back(p->id);
	p->on.clear(); p->under.clear(); p->ok = true; p->stamp = 0;
	ForCells(*p, 0.25, [&](int k) { Grid_[k].push_back(p); });
	p->earth = TouchEarth(*p);
	if (!HasBox_) { HasBox_ = true; Box_[0] = 1e9; Box_[1] = 1e9; Box_[2] = -1e9; Box_[3] = -1e9; Box_[4] = -1e9; }
	Box_[0] = std::min({Box_[0], p->a.x, p->b.x});
	Box_[1] = std::min({Box_[1], p->a.z, p->b.z});
	Box_[2] = std::max({Box_[2], p->a.x, p->b.x});
	Box_[3] = std::max({Box_[3], p->a.z, p->b.z});
	Box_[4] = std::max({Box_[4], p->a.y, p->b.y, p->k == Wood::Door ? p->a.y + p->h : -1e9});
	for (Piece* S : Around(*p))
	{
		if (const auto c = ContactOf(*p, *S)) { p->on.push_back({S->id, *c}); S->under.push_back(p->id); }
		if (const auto e = ContactOf(*S, *p)) { S->on.push_back({p->id, *e}); p->under.push_back(S->id); }
	}
	return raster ? Raster(*p) : std::vector<int>{};
}

std::vector<int> Timber::Remove(int id, bool raster)
{
	const auto it = Pieces_.find(id);
	if (it == Pieces_.end()) return {};
	std::unique_ptr<Piece> gone = std::move(it->second);
	Piece* p = gone.get();
	Pieces_.erase(it);
	Order_.erase(std::find(Order_.begin(), Order_.end(), id));
	ForCells(*p, 0.25, [&](int k)
	{
		const auto g = Grid_.find(k);
		if (g == Grid_.end()) return;
		auto& v = g->second;
		v.erase(std::remove(v.begin(), v.end(), p), v.end());
		if (v.empty()) Grid_.erase(g);
	});
	for (const auto& [other, c] : p->on)
		if (Piece* S = Find(other)) S->under.erase(std::remove(S->under.begin(), S->under.end(), id), S->under.end());
	for (int other : p->under)
		if (Piece* S = Find(other)) S->on.erase(std::remove_if(S->on.begin(), S->on.end(), [id](const auto& e) { return e.first == id; }), S->on.end());
	if (Stood_ == p) Stood_ = nullptr;
	return raster ? Raster(*p) : std::vector<int>{};
}

/** where a piece touches the soil */
Earth Timber::TouchEarth(Piece& p)
{
	const World& w = World_;
	const timberworld::Map map = Map();
	p.peg = false;
	const Earth none{}, planted{Earth::Planted};
	auto touch = [&](double s) { const Vec3 q = Mix(p.a, p.b, s); return timberworld::Solid(map, q.x, q.y, q.z, (p.k == Wood::Log ? R : 0.02) + Tol); };
	const double ins = p.k == Wood::Log ? std::min(0.3, R / p.len) : 0;
	auto walls = [&]() { const Vec3 m = Mix(p.a, p.b, 0.5); return !timberworld::BuildingsNear(w, m.x, m.z, p.len / 2 + 0.5).empty(); };
	if (p.up)
	{ // a post stands sunk in soil, or on a floor or a flat roof; a board stands nailed over an opening, its foot on the sill or the ground
		const timberworld::Below f = timberworld::FloorBelow(w, p.a.x, p.a.y + 0.3, p.a.z);
		const bool on = f.kind != timberworld::Ground::Slope && std::fabs(p.a.y - f.y) < 0.1;
		if (f.kind == timberworld::Ground::Soil ? p.a.y < f.y - 0.12 : on) return planted;
		if (walls() && touch(1 - ins) && (on || touch(ins))) { p.peg = true; return planted; }
		return none;
	}
	if (p.k == Wood::Door) return none;
	double lo = 2, hi = -1;
	const int n = std::max(2, static_cast<int>(std::ceil(p.len / 0.4))), low = p.a.y <= p.b.y ? 0 : 1;
	for (int i = 0; i <= n; i++)
	{
		const double s = static_cast<double>(i) / n;
		const Vec3 q = Mix(p.a, p.b, s);
		const timberworld::Below f = timberworld::FloorBelow(w, q.x, q.y, q.z);
		if (f.kind == timberworld::Ground::Slope) continue;
		if (q.y - p.r - f.y < (i == 0 || i == n || p.flat ? GTol : 0.05)) { lo = std::min(lo, s); hi = std::max(hi, s); }
	}
	if (!p.flat && p.k == Wood::Log)
	{
		const Vec3 e = low ? p.b : p.a;
		const timberworld::Below f = timberworld::FloorBelow(w, e.x, e.y + 0.5, e.z);
		if (f.kind == timberworld::Ground::Soil && e.y < f.y - 0.25) return planted; // a stake: its foot driven into the soil
	}
	if (!walls()) return hi < 0 ? none : Earth{Earth::Span, lo, hi};
	if (p.flat && touch(ins) && touch(1 - ins)) { p.peg = true; return Earth{Earth::Span, 0, 1}; } // spiked or nailed to the walls at both ends
	if (!p.flat && hi >= 0 && touch(low ? ins : 1 - ins)) { const double s = low ? 0 : 1; lo = std::min(lo, s); hi = std::max(hi, s); } // foot on the floor, top leaning on a wall
	return hi < 0 ? none : Earth{Earth::Span, lo, hi};
}

/** does P rest on or hang from S? -> [s0,s1] along P */
std::optional<Contact> Timber::ContactOf(const Piece& P, const Piece& S) const
{
	if (S.k == Wood::Door)
	{
		// a hung door is a frame: the cut ends beside it are keyed into it
		if (P.k != Wood::Log || !P.flat || std::fabs(Dot(P.dir, S.dir)) < 0.97) return std::nullopt;
		int end = 0;
		for (const Vec3& e : {P.a, P.b})
		{
			if (e.y > S.a.y - 0.1 && e.y < S.a.y + S.h + 0.15)
				for (const Vec3& d : {S.a, S.b})
					if (Hypot(e.x - d.x, e.z - d.z) < 0.25) return Contact{static_cast<double>(end), static_cast<double>(end)};
			++end;
		}
		return std::nullopt;
	}
	if (P.k == Wood::Door)
	{
		for (const Vec3& e : {P.a, P.b})
			if (Surf(S, {e.x, e.y + 0.5, e.z}) < 0.3 || Surf(S, {e.x, e.y + 0.16, e.z}) < 0.22) return Contact{0, 1};
		return std::nullopt;
	}
	const double co = std::fabs(Dot(P.dir, S.dir));
	if (P.up)
	{
		const Vec3& f = P.a;
		const double g = Surf(S, f);
		if (S.up)
		{
			if (S.sp) return std::nullopt;
			if (Hypot(f.x - S.b.x, f.z - S.b.z) < 0.2 && std::fabs(f.y - S.b.y) < 0.12) return Contact{0, 0};
			return std::nullopt;
		}
		if (g < Tol + 0.02 && f.y > S.a.y + (S.b.y - S.a.y) * Clamp(Dot(Sub(f, S.a), S.dir) / S.len, 0, 1) - 0.02) return Contact{0, 0};
		return std::nullopt;
	}
	if (!S.up && co > 0.97)
	{ // side by side along their length
		const double s0 = Dot(Sub(S.a, P.a), P.dir), s1 = Dot(Sub(S.b, P.a), P.dir), lo = std::max(0.0, std::min(s0, s1)), hi = std::min(P.len, std::max(s0, s1));
		if (hi - lo < 0.12) return std::nullopt;
		const Vec3 m = Add(P.a, P.dir, (lo + hi) / 2);
		const double t = Clamp(Dot(Sub(m, S.a), S.dir), 0, S.len);
		const Vec3 c = Add(S.a, S.dir, t);
		if (Surf(S, m) < P.r + Tol && m.y - c.y > 0.25 * (P.r + S.r)) return Contact{lo / P.len, hi / P.len};
		return std::nullopt;
	}
	const SegHit c = SegSeg(P.a, P.b, S.a, S.b);
	if (Surf(S, c.x) > P.r + Tol) return std::nullopt;
	const double dy = c.x.y - c.y.y;
	if (S.up)
	{
		if (!P.flat && (c.s * P.len < 0.3 || (1 - c.s) * P.len < 0.3)) return Contact{c.s, c.s, true, false};
		return Contact{c.s, c.s, false, true};
	}
	if (dy > (P.flat && S.flat ? 0.25 * (P.r + S.r) : 0.02)) return Contact{c.s, c.s};
	return std::nullopt;
}

/** would these spans hold a piece level? */
bool Timber::Held_(const Piece& P, const std::vector<Contact>& spans) const
{
	if (P.earth.type == Earth::Planted) return true;
	if (P.k == Wood::Door) return !spans.empty();
	if (P.up) return !spans.empty();
	if (!P.flat)
		for (const Contact& c : spans)
			if (c.peg) return true;
	double lo = 2, hi = -1;
	bool mid = false;
	auto see = [&](double a, double b) { lo = std::min(lo, a); hi = std::max(hi, b); if (a <= 0.62 && b >= 0.38) mid = true; };
	if (P.earth.type == Earth::Span) see(P.earth.lo, P.earth.hi);
	for (const Contact& c : spans) see(c.s0, c.s1);
	return lo <= 0.55 && hi >= 0.45 && (hi - lo > 0.22 || mid);
}

bool Timber::Stands(const Piece& P)
{
	std::vector<Contact> l;
	for (const auto& [id, c] : P.on)
	{
		const Piece* s = Find(id);
		if (s && s->ok) l.push_back(c);
	}
	return Held_(P, l);
}

bool Timber::WouldStand(Piece& P)
{
	Shape(P);
	P.earth = TouchEarth(P);
	std::vector<Contact> l;
	for (const Piece* S : Around(P))
		if (S->ok)
			if (const auto c = ContactOf(P, *S)) l.push_back(*c);
	return Held_(P, l);
}

/** everything that leans on these pieces, directly or not */
std::vector<int> Timber::Dependents(const std::vector<int>& ids)
{
	std::vector<int> set, q = ids;
	while (!q.empty())
	{
		const int at = q.back(); q.pop_back();
		if (const Piece* p = Find(at))
			for (int id : p->under)
				if (!Contains(set, id)) { set.push_back(id); q.push_back(id); }
	}
	return set;
}

std::vector<int> Timber::Settle(const std::vector<int>& ids)
{
	std::vector<int> C, q = ids;
	for (int id : ids)
		if (!Contains(C, id)) C.push_back(id);
	while (!q.empty())
	{
		const int at = q.back(); q.pop_back();
		if (const Piece* p = Find(at))
			for (int id : p->under)
				if (!Contains(C, id)) { C.push_back(id); q.push_back(id); }
	}
	std::vector<Piece*> L;
	for (int id : C)
		if (Piece* p = Find(id)) L.push_back(p);
	for (Piece* p : L) p->ok = false;
	std::vector<Piece*> work = L;
	while (!work.empty())
	{
		Piece* p = work.back(); work.pop_back();
		if (p->ok || !Stands(*p)) continue;
		p->ok = true;
		for (int id : p->under)
		{
			Piece* u = Find(id);
			if (u && !u->ok) work.push_back(u);
		}
	}
	std::vector<int> out;
	for (const Piece* p : L)
		if (!p->ok) out.push_back(p->id);
	return out;
}

/** planted pieces that in the end carry p */
std::vector<Piece*> Timber::Feet(Piece& p)
{
	std::vector<int> seen{p.id};
	std::vector<Piece*> q{&p}, out;
	while (!q.empty())
	{
		Piece* c = q.back(); q.pop_back();
		if (c->earth.type != Earth::None) out.push_back(c);
		for (const auto& [id, contact] : c->on)
		{
			Piece* s = Find(id);
			if (s && s->ok && !Contains(seen, id)) { seen.push_back(id); q.push_back(s); }
		}
	}
	return out;
}

bool Timber::Braced(const Piece& p)
{
	for (int id : p.under)
		if (const Piece* u = Find(id))
			for (const auto& [other, c] : u->on)
				if (other == p.id && c.peg) return true;
	return false;
}

const OwnedEdge* Timber::OwnedAt(int n, int d) const
{
	const auto it = Owned_.find(Key(n, d));
	return it == Owned_.end() ? nullptr : &it->second;
}
bool Timber::Original(int32_t n, int32_t d, uint8_t& kind) const
{
	const OwnedEdge* o = OwnedAt(n, d);
	if (!o) return false;
	kind = static_cast<uint8_t>(o->orig);
	return true;
}

bool Timber::Hit(double x0, double y0, double z0, double x1, double y1, double z1, double& f)
{
	if (MapOnly_) return false;
	const auto h = Hit({x0, y0, z0}, {x1, y1, z1});
	if (!h) return false;
	f = h->f;
	return true;
}

double Timber::MapRay(const Vec3& a, const Vec3& b)
{
	MapOnly_ = true;
	const double f = World_.Raycast(a.x, a.y, a.z, b.x, b.y, b.z);
	MapOnly_ = false;
	return f;
}

std::vector<int> Timber::Raster(const Piece& p)
{
	const double pad = 1.6;
	const int x0 = FloorInt(std::min(p.a.x, p.b.x) - pad + MAP_HALF), x1 = FloorInt(std::max(p.a.x, p.b.x) + pad + MAP_HALF);
	const int z0 = FloorInt(std::min(p.a.z, p.b.z) - pad + MAP_HALF), z1 = FloorInt(std::max(p.a.z, p.b.z) + pad + MAP_HALF);
	std::vector<Piece*> list;
	ForNear(x0 - MAP_HALF, z0 - MAP_HALF, x1 + 1 - MAP_HALF, z1 + 1 - MAP_HALF, [&](Piece* q) { list.push_back(q); });
	std::vector<int> changed;
	const std::vector<Line> lines = Lines(list);
	for (int z = z0; z <= z1; z++)
		for (int x = x0; x <= x1; x++) LowFloor(z * MAP_N + x, list);
	for (int z = z0; z <= z1; z++)
		for (int x = x0; x <= x1; x++)
			for (int d = 1; d <= 2; d++)
			{
				const int n = z * MAP_N + x, m = n + (d == 1 ? 1 : MAP_N);
				if (x < 1 || z < 1 || x >= MAP_N - 2 || z >= MAP_N - 2) continue;
				const long long k = Key(n, d);
				const auto was = Owned_.find(k);
				const bool had = was != Owned_.end();
				const int orig = had ? was->second.orig : World_.EdgeKind(n, d);
				const int wasKind = had ? was->second.kind : orig;
				const bool bld = World_.BOf[n] >= 0 || World_.BOf[m] >= 0;
				if (!had && orig != Edge::OPEN && !(bld && timberworld::IsOpening(orig))) continue; // open ground, a room's open floor, or a door or window of the map: never a wall
				std::optional<OwnedEdge> e = EdgeAt(n, d, lines, bld ? orig : Edge::OPEN);
				if (e && Rank(orig) >= 0 && Rank(e->kind) <= Rank(orig)) e.reset(); // timber never opens what the map had shut
				const int kind = e ? e->kind : orig;
				const long long back = Key(m, (d + 2) % 4);
				if (e)
				{
					e->main = true; e->orig = orig;
					Owned_[k] = *e;
					e->main = false;
					Owned_[back] = *e;
				}
				else if (had) { Owned_.erase(k); Owned_.erase(back); }
				if (wasKind != kind) { World_.SetEdge(n, d, kind); changed.push_back(n); }
			}
	return changed;
}

/** ground plan of a set of pieces as segments; uprights a body cannot pass between are joined */
std::vector<Timber::Line> Timber::Lines(const std::vector<Piece*>& list) const
{
	std::vector<Line> out;
	std::vector<const Piece*> ups;
	for (const Piece* p : list)
	{
		if (p->up) ups.push_back(p);
		else if (p->k != Wood::Door || !p->open)
		{
			const bool door = p->k == Wood::Door;
			out.push_back({p->a.x, p->a.z, p->b.x, p->b.z, p->a.y, p->b.y, door ? 0 : -p->r, door ? p->h : p->r, door ? 0.05 : Ext, {p->id}});
		}
	}
	for (size_t i = 0; i < ups.size(); i++)
		for (size_t j = i + 1; j < ups.size(); j++)
		{
			const Piece &a = *ups[i], &b = *ups[j];
			const double d = Hypot(a.a.x - b.a.x, a.a.z - b.a.z);
			if (d < 0.05 || d > 0.78 || std::min(a.b.y, b.b.y) < std::max(a.a.y, b.a.y)) continue;
			const double lo = std::max(a.a.y, b.a.y), hi = std::min(a.b.y, b.b.y);
			out.push_back({a.a.x, a.a.z, b.a.x, b.a.z, lo, lo, 0, hi - lo, Ext, {a.id, b.id}});
		}
	return out;
}

std::optional<OwnedEdge> Timber::EdgeAt(int n, int d, const std::vector<Line>& lines, int orig) const
{
	const double x0 = World_.WorldX(n), z0 = World_.WorldZ(n), x1 = x0 + DIR_X[d], z1 = z0 + DIR_Z[d]; // from cell centre to cell centre
	struct Iv { double lo, hi; const Line* l; double px, pz; };
	std::vector<Iv> iv;
	for (const Line& l : lines)
	{
		const double ux = l.bx - l.ax, uz = l.bz - l.az, L = Hypot(ux, uz);
		if (L < 0.05) continue;
		const double s0 = (ux * (z0 - l.az) - uz * (x0 - l.ax)) / L, s1 = (ux * (z1 - l.az) - uz * (x1 - l.ax)) / L;
		if ((s0 >= 0) == (s1 >= 0)) continue; // one rule for a centre exactly on the line
		const double k = s0 / (s0 - s1), px = x0 + (x1 - x0) * k, pz = z0 + (z1 - z0) * k, t = ((px - l.ax) * ux + (pz - l.az) * uz) / (L * L);
		if (t < -l.ext / L || t > 1 + l.ext / L) continue;
		const double y = l.ay + (l.by - l.ay) * Clamp(t, 0, 1);
		iv.push_back({y + l.lo, y + l.hi, &l, px, pz});
	}
	if (iv.empty()) return std::nullopt;
	const int m = n + (d == 1 ? 1 : MAP_N);
	// the ground is sampled at whichever crossing is first in the list at the time, so after the sort it is the lowest one
	auto floorOf = [&](int c) { const int b = World_.BOf[c]; return b >= 0 ? World_.Buildings[b].BaseY : GroundAt(iv[0].px, iv[0].pz); };
	static const Line bare{};
	if (orig != Edge::OPEN)
	{ // the jambs, sill and lintel the map already has
		const double y0 = std::max(floorOf(n), floorOf(m)), mx = (x0 + x1) / 2, mz = (z0 + z1) / 2;
		for (const timberworld::Band& band : timberworld::Bands(orig)) iv.push_back({y0 + band.y0, y0 + band.y1, &bare, mx, mz});
	}
	std::stable_sort(iv.begin(), iv.end(), [](const Iv& a, const Iv& b) { return a.lo < b.lo; });
	const auto lowN = Low_.find(n), lowM = Low_.find(m);
	const double g = std::max({floorOf(n), floorOf(m), std::min(lowN != Low_.end() ? lowN->second : -1e9, lowM != Low_.end() ? lowM->second : -1e9)});
	double at = g, top = g;
	int best = Edge::STRUCT;
	std::vector<const Iv*> wall;
	auto gap = [&](double lo, double hi)
	{
		const double h = hi - lo, b = lo - g;
		if (b <= 0.55 && h >= 1.35) best = Edge::OPEN;
		else if (b <= 1.25 && h >= 0.65 && best != Edge::OPEN) best = Edge::WINDOW_BROKEN;
	};
	for (const Iv& q : iv)
	{
		if (q.hi <= at) { if (q.hi > g + 0.1) wall.push_back(&q); continue; }
		if (q.lo > at) { gap(at, q.lo); if (q.lo - at > 0.65 && at > g) break; }
		wall.push_back(&q);
		at = q.hi;
		top = at;
		if (at > g + 6) break;
	}
	gap(at, at + 9);
	if (best == Edge::OPEN) return std::nullopt;
	OwnedEdge e;
	e.kind = best;
	e.g = g;
	e.h = std::max(0.6, top - g);
	for (const Iv* q : wall) e.wall.push_back({q->lo - g, q->hi - g, q->l->ids});
	for (const Iv* q : wall)
		if (e.segs.size() < 4 && q->lo - g < 1.7 && !q->l->ids.empty()) e.segs.push_back({q->l->ax, q->l->az, q->l->bx, q->l->bz});
	e.px = iv[0].px;
	e.pz = iv[0].pz;
	return e;
}

/** a floor low enough for the dead to walk on lifts them */
void Timber::LowFloor(int n, const std::vector<Piece*>& list)
{
	if (n < 0 || n >= MAP_N * MAP_N) return;
	const double x = World_.WorldX(n), z = World_.WorldZ(n), g = GroundAt(x, z);
	double y = -1e9;
	for (const Piece* p : list)
		if (p->flat)
		{
			const double t = Top(*p, x, z, 0);
			if (!std::isnan(t) && t < g + 0.75 && t > g + 0.12) y = std::max(y, t);
		}
	if (y > g) Low_[n] = y;
	else Low_.erase(n);
}

/** what the dead hit in a closed edge */
Piece* Timber::Target(int n, int d)
{
	const OwnedEdge* e = OwnedAt(n, d);
	if (!e) return nullptr;
	std::vector<Piece*> c;
	for (const WallBit& q : e->wall)
		if (q.y1 > 0.25 && q.y0 < 1.75)
			for (int id : q.ids)
			{
				Piece* p = Find(id);
				if (p && std::find(c.begin(), c.end(), p) == c.end()) c.push_back(p);
			}
	if (c.empty()) return nullptr;
	bool special = c.size() == 1;
	for (const Piece* p : c)
		if (p->up || p->k == Wood::Door) special = true;
	if (special)
	{
		Piece* a = c[0];
		for (size_t i = 1; i < c.size(); i++)
			if (c[i]->hp < a->hp || (c[i]->hp == a->hp && c[i]->id < a->id)) a = c[i];
		return a;
	}
	size_t bi = 0;
	double bv = TimberInf;
	const int count = static_cast<int>(c.size());
	for (int i = 0; i + 1 < count; i++)
	{
		const double v = c[i]->hp + c[i + 1]->hp + std::abs(i + 1 - std::min(3, count - 1)) * 6;
		if (v < bv) { bv = v; bi = i; }
	}
	return c[bi]->hp <= c[bi + 1]->hp ? c[bi] : c[bi + 1];
}

double Timber::EdgeHp(int n, int d)
{
	const Piece* t = Target(n, d);
	if (!t) return 0;
	return t->k == Wood::Log && !t->up ? t->hp * 2 : t->hp;
}

namespace
{
/** which side of the wall a cell belongs to, and how far a body is from the wood */
struct SideOf { double ux, uz, L, c, d, t; };
SideOf WallSide(const std::array<double, 4>& s, double cx, double cz, double x, double z)
{
	const double ux = s[2] - s[0], uz = s[3] - s[1];
	double L = Hypot(ux, uz);
	if (L == 0) L = 1;
	const double c = (ux * (cz - s[1]) - uz * (cx - s[0])) / L >= 0 ? 1 : -1;
	return {ux / L, uz / L, L, c, c * (ux * (z - s[1]) - uz * (x - s[0])) / L, ((x - s[0]) * ux + (z - s[1]) * uz) / L};
}
}

double Timber::ReachTo(int n, int d, double x, double z) const
{
	const OwnedEdge* e = OwnedAt(n, d);
	if (!e || e->kind != Edge::STRUCT) return TimberInf;
	const double cx = World_.WorldX(n), cz = World_.WorldZ(n);
	double b = TimberInf;
	for (const auto& s : e->segs)
	{
		const SideOf q = WallSide(s, cx, cz, x, z);
		if (q.t > -0.5 && q.t < q.L + 0.5) b = std::min(b, q.d - R + 0.1);
	}
	return b;
}

/** keep one of the dead on its own side of the real wood */
void Timber::HoldDead(int n, double& x, double& z, double r) const
{
	const double cx = World_.WorldX(n), cz = World_.WorldZ(n);
	for (int d = 0; d < 4; d++)
	{
		const OwnedEdge* e = OwnedAt(n, d);
		if (!e || e->kind != Edge::STRUCT) continue;
		for (const auto& s : e->segs)
		{
			const SideOf q = WallSide(s, cx, cz, x, z);
			const double need = r + R;
			if (q.t < -0.1 || q.t > q.L + 0.1 || q.d >= need) continue;
			const double k = (need - q.d) * q.c;
			x -= q.uz * k;
			z += q.ux * k;
		}
	}
	x = Clamp(x, cx - 0.5, cx + 0.4999);
	z = Clamp(z, cz - 0.5, cz + 0.4999);
}

/** height of the top of a piece under x,z, NaN when nothing there */
double Timber::Top(const Piece& p, double x, double z, double slack) const
{
	const double none = std::numeric_limits<double>::quiet_NaN();
	if (p.k == Wood::Door) return none;
	if (p.up) return !p.sp && Hypot(x - p.b.x, z - p.b.z) < R + slack ? p.b.y : none;
	const double ux = p.b.x - p.a.x, uz = p.b.z - p.a.z, L2 = ux * ux + uz * uz, L = std::sqrt(L2);
	if (L < 0.05) return none;
	const double s = ((x - p.a.x) * ux + (z - p.a.z) * uz) / L2, off = std::fabs((x - p.a.x) * uz - (z - p.a.z) * ux) / L;
	const double half = p.k == Wood::Plank ? PlankW / 2 * std::fabs(p.u.y) : p.flat ? R : 0.4;
	if (off > half + slack || s < -slack / L || s > 1 + slack / L) return none;
	const double c = Clamp(s, 0, 1);
	return p.a.y + (p.b.y - p.a.y) * c + p.r / std::max(0.35, std::fabs(Hypot(p.dir.x, p.dir.z)));
}

double Timber::Surface(double x, double z, double max)
{
	double y = -TimberInf;
	Stood_ = nullptr;
	if (Order_.empty()) return y;
	ForNear(x - 0.45, z - 0.45, x + 0.45, z + 0.45, [&](Piece* p)
	{
		const double t = Top(*p, x, z);
		if (!std::isnan(t) && t <= max && t > y) { y = t; Stood_ = p; }
	});
	return y;
}

bool Timber::Push(double& x, double& z, bool crouch, double r, double y, bool lenient)
{
	if (Order_.empty()) return false;
	bool moved = false;
	const double lo = y + (lenient ? 0.95 : Step), hi = y + (crouch ? 1.15 : 1.62);
	for (int it = 0; it < 3; it++)
	{
		bool any = false;
		ForNear(x - 0.6, z - 0.6, x + 0.6, z + 0.6, [&](Piece* p)
		{
			if (p->k == Wood::Door && p->open) return;
			const double ux = p->b.x - p->a.x, uz = p->b.z - p->a.z, L2 = p->up ? 0 : ux * ux + uz * uz;
			const double t = L2 > 0.0025 ? Clamp(((x - p->a.x) * ux + (z - p->a.z) * uz) / L2, 0, 1) : 0, cy = p->a.y + (p->b.y - p->a.y) * t;
			const double y0 = p->up || p->k == Wood::Door ? p->a.y : cy - p->r, y1 = p->up ? p->b.y : p->k == Wood::Door ? p->a.y + p->h : cy + p->r;
			if (y1 <= lo || y0 >= hi) return;
			if (lenient && !p->up && p->k != Wood::Door && Window(x, z)) return;
			const double dx = x - (p->a.x + ux * t), dz = z - (p->a.z + uz * t), d = Hypot(dx, dz), need = r + (p->k == Wood::Log ? R : p->k == Wood::Plank ? 0.1 : 0.06);
			if (d >= need) return;
			any = moved = true;
			if (d < 1e-4)
			{
				double l = Hypot(ux, uz);
				if (l == 0) l = 1;
				x += -uz / l * need;
				z += ux / l * need;
				return;
			}
			x += dx / d * (need - d);
			z += dz / d * (need - d);
		});
		if (!any) break;
	}
	return moved;
}

bool Timber::Window(double x, double z) const
{
	const int n = World_.GroundCell(x, z);
	for (int d = 0; d < 4; d++)
	{
		const OwnedEdge* e = OwnedAt(n, d);
		if (e && e->kind == Edge::WINDOW_BROKEN && Hypot(e->px - x, e->pz - z) < 0.85) return true;
	}
	return false;
}

/** nearest wood on a segment (s = metres along the piece) */
std::optional<RayHit> Timber::Hit(const Vec3& a, const Vec3& b, const Piece* skip)
{
	std::optional<RayHit> best;
	if (Order_.empty() || !HasBox_) return best;
	if (std::max(a.x, b.x) < Box_[0] - 0.3 || std::min(a.x, b.x) > Box_[2] + 0.3 || std::max(a.z, b.z) < Box_[1] - 0.3 || std::min(a.z, b.z) > Box_[3] + 0.3 || std::min(a.y, b.y) > Box_[4] + 0.3) return best;
	const Vec3 o = a, d = Sub(b, a);
	const unsigned st = ++Stamp_;
	int i = FloorInt((a.x + MAP_HALF) / Bucket), j = FloorInt((a.z + MAP_HALF) / Bucket);
	const int I = FloorInt((b.x + MAP_HALF) / Bucket), J = FloorInt((b.z + MAP_HALF) / Bucket), sx = static_cast<int>(Sign(d.x)), sz = static_cast<int>(Sign(d.z));
	const double ix = d.x != 0 ? Bucket / std::fabs(d.x) : TimberInf, iz = d.z != 0 ? Bucket / std::fabs(d.z) : TimberInf;
	double tx = d.x != 0 ? ((sx > 0 ? i + 1 : i) * Bucket - MAP_HALF - a.x) / d.x : TimberInf, tz = d.z != 0 ? ((sz > 0 ? j + 1 : j) * Bucket - MAP_HALF - a.z) / d.z : TimberInf;
	for (int g = 0; g < 2000; g++)
	{
		const auto c = Grid_.find(j * BucketN + i);
		if (c != Grid_.end())
			for (Piece* p : c->second)
			{
				if (p->stamp == st || p == skip) continue;
				p->stamp = st;
				const auto h = p->k == Wood::Log ? RayLog(o, d, *p) : RayBox(o, d, *p);
				if (h && (!best || h->f < best->f)) best = RayHit{h->f, h->s, p->id, p};
			}
		if (best && best->f <= std::min(tx, tz)) break;
		if (i == I && j == J) break;
		if (tx < tz) { i += sx; tx += ix; }
		else { j += sz; tz += iz; }
		if (std::min(tx, tz) > 1 + std::max(ix == TimberInf ? 0 : ix, iz == TimberInf ? 0 : iz)) break;
	}
	return best;
}

/** solid wood between two bodies at both knee and chest height */
Piece* Timber::Between(const Vec3& a, const Vec3& b)
{
	const auto lo = Hit({a.x, a.y + 0.55, a.z}, {b.x, b.y + 0.55, b.z});
	if (!lo) return nullptr;
	const auto hi = Hit({a.x, a.y + 1.15, a.z}, {b.x, b.y + 1.15, b.z});
	if (!hi) return nullptr;
	return hi->p->k == Wood::Door || lo->p->hp < hi->p->hp ? lo->p : hi->p;
}

/** the cell the dead should think this person is in */
int Timber::NodeFor(double x, double y, double z, int n)
{
	if (Order_.empty() || n >= MAP_N * MAP_N || World_.BOf[n] >= 0) return n;
	auto free = [&](int m) { return !Between({x, y, z}, {World_.WorldX(m), y, World_.WorldZ(m)}); };
	bool close = false;
	for (int d = 0; d < 4 && !close; d++) close = Owns(n, d);
	if (!close || free(n)) return n;
	int best = n;
	double bd = 9;
	for (int j = -1; j <= 1; j++)
		for (int i = -1; i <= 1; i++)
		{
			const int m = n + j * MAP_N + i;
			if (m == n || World_.BOf[m] >= 0 || (World_.Flags[m] & Nf::BLOCKED)) continue;
			const double d = Hypot(World_.WorldX(m) - x, World_.WorldZ(m) - z);
			if (d < bd && free(m)) { bd = d; best = m; }
		}
	return best;
}

bool Timber::Overlaps(const Piece& P, const Piece& S) const
{
	if (S.k == Wood::Door || P.k == Wood::Door) return false;
	const double co = std::fabs(Dot(P.dir, S.dir));
	if (co > 0.94)
	{
		const double s0 = Dot(Sub(S.a, P.a), P.dir), s1 = Dot(Sub(S.b, P.a), P.dir), lo = std::max(0.0, std::min(s0, s1)), hi = std::min(P.len, std::max(s0, s1));
		if (hi - lo < 0.12) return false;
		const Vec3 m = Add(P.a, P.dir, (lo + hi) / 2);
		if (P.k == Wood::Plank && S.k == Wood::Plank)
		{
			const Vec3 q = Sub(m, S.a);
			return std::fabs(Dot(q, S.u)) < PlankT * 0.8 && std::fabs(Dot(q, S.w)) < PlankW * 0.9;
		}
		const Vec3 c = Add(S.a, S.dir, Clamp(Dot(Sub(m, S.a), S.dir), 0, S.len));
		return Hypot(Sub(m, c)) < 0.84 * (P.r + S.r);
	}
	const SegHit c = SegSeg(P.a, P.b, S.a, S.b);
	if (P.up != S.up)
	{
		const Piece& F = P.up ? S : P;
		const double s = P.up ? c.t : c.s;
		if (s * F.len < 0.28 || (1 - s) * F.len < 0.28) return false;
	}
	return c.d < 0.4 * (P.r + S.r);
}

const char* Timber::Check(Piece& P)
{
	const World& w = World_;
	if (P.k == Wood::Unknown) return "Unknown piece";
	for (const Vec3& e : {P.a, P.b})
		if (!std::isfinite(e.x) || !std::isfinite(e.y) || !std::isfinite(e.z) || std::fabs(e.x) > MAP_HALF - 6 || std::fabs(e.z) > MAP_HALF - 6) return "Out of bounds";
	if (P.k == Wood::Door)
	{
		const double l = Hypot(P.b.x - P.a.x, P.b.z - P.a.z);
		if (!(l > 0.7 && l < 2.3 && P.h > 1.3 && P.h <= 2.3) || std::fabs(P.a.y - P.b.y) > 0.3) return "That opening does not take a door";
	}
	else if (P.q < 1 || P.q > 4 || std::fabs(Hypot(Sub(P.b, P.a)) - P.q * QL) > 0.02) return "Wrong length";
	if (P.k == Wood::Plank && (!P.hasU || !std::isfinite(P.u.x) || !std::isfinite(P.u.y) || !std::isfinite(P.u.z) || std::fabs(Hypot(P.u) - 1) > 0.02 || std::fabs(Dot(P.u, Norm(Sub(P.b, P.a)))) > 0.03)) return "A plank needs a flat side";
	Shape(P);
	if (!P.up && !P.flat && P.k != Wood::Door && P.dir.y * P.dir.y > 0.75 && P.k == Wood::Plank) return "Too steep";
	const int n = static_cast<int>(std::ceil(P.len / 0.4));
	const Vec3 mid = Mix(P.a, P.b, 0.5);
	const timberworld::Map map = Map();
	if (!timberworld::BuildingsNear(w, mid.x, mid.z, P.len / 2 + 0.6).empty())
	{ // the map's walls, floors and roofs: lean on them, never through them
		const double r = P.k == Wood::Log ? R * 0.92 : 0.025, ins = P.k == Wood::Log ? R / P.len : 0;
		const int k = static_cast<int>(std::ceil(P.len / 0.14));
		std::vector<double> ys{0};
		if (P.k == Wood::Door) ys = {0.12, P.h / 2, P.h - 0.12};
		for (int i = 0; i <= k; i++)
		{
			const Vec3 q = Mix(P.a, P.b, ins + (1 - 2 * ins) * i / k);
			for (double dy : ys)
				if (timberworld::Solid(map, q.x, q.y + dy, q.z, r)) return "A wall is in the way";
		}
	}
	for (int i = 0; i <= n; i++)
	{
		const Vec3 at = Mix(P.a, P.b, static_cast<double>(i) / n);
		const double x = at.x, y = at.y, z = at.z;
		const int c = w.GroundCell(x, z);
		const timberworld::Below fb = timberworld::FloorBelow(w, x, y, z);
		const double g = fb.y;
		const int nd = w.BOf[c] >= 0 ? w.NodeAt(x, z, y) : c;
		if (Clear_ && std::fabs(c % MAP_N - Clear_->x) < Clear_->r + 3 && std::fabs(c / MAP_N - Clear_->z) < Clear_->r + 3) return "Haven keeps this ground clear";
		if (y - g < 1.4)
		{
			if (w.Flags[nd] & Nf::WATER) return "Too wet to build";
			if ((w.Flags[nd] & Nf::BLOCKED) && !w.TreeAt.count(c)) return "Something is in the way";
		}
		if (!P.up && P.k != Wood::Door && y + P.r < g + 0.03 && !(P.sp && fb.kind == timberworld::Ground::Soil && std::min(Hypot(x - P.a.x, z - P.a.z), Hypot(x - P.b.x, z - P.b.z)) < 0.5)) return "It would be buried";
		if (y - g < 9)
			for (int j = -1; j <= 1; j++)
				for (int k = -1; k <= 1; k++)
				{
					const auto t = w.TreeAt.find(c + j * MAP_N + k);
					if (t == w.TreeAt.end()) continue;
					const Tree& T = w.Trees[t->second];
					if (Hypot(T.X - x, T.Z - z) < 0.24 * T.S + P.r) return "A tree is in the way";
				}
	}
	if (P.up)
	{
		const Vec3 f = P.a;
		const double g = timberworld::FloorBelow(w, f.x, f.y + 0.5, f.z).y;
		if (f.y < g - Sink - 0.25) return "Too deep";
	}
	if (P.k == Wood::Door)
		for (int id : Order_)
		{
			const Piece& S = *Pieces_.at(id);
			if (S.k == Wood::Door && Hypot3(S.a.x - P.a.x, S.a.z - P.a.z, S.a.y - P.a.y) < 0.8 && Hypot(S.b.x - P.b.x, S.b.z - P.b.z) < 0.8) return "A door hangs there already";
		}
	for (const Piece* S : Around(P))
		if (Overlaps(P, *S)) return "Another piece is there";
	return WouldStand(P) ? nullptr : "Nothing holds it up there";
}

bool Timber::BlocksBody(const Piece& P, const Body& a, double r) const
{
	const double lo = a.y + Step, hi = a.y + 1.7;
	if (P.k == Wood::Door)
	{
		const SegHit s = SegSeg(P.a, P.b, {a.x, P.a.y, a.z}, {a.x, P.a.y + 0.01, a.z});
		return s.d < r && P.a.y < hi && P.a.y + P.h > lo;
	}
	const double ux = P.b.x - P.a.x, uz = P.b.z - P.a.z, L2 = ux * ux + uz * uz, t = L2 > 0.01 ? Clamp(((a.x - P.a.x) * ux + (a.z - P.a.z) * uz) / L2, 0, 1) : 0, rp = P.k == Wood::Log ? R : PlankT / 2;
	const bool up = L2 <= 0.01;
	const double y = P.a.y + (P.b.y - P.a.y) * t, y0 = up ? std::min(P.a.y, P.b.y) : y - rp, y1 = up ? std::max(P.a.y, P.b.y) : y + rp;
	return y1 > lo && y0 < hi && Hypot(a.x - P.a.x - ux * t, a.z - P.a.z - uz * t) < r + (P.k == Wood::Log ? R : PlankW / 2) - 0.04;
}

/** world rays stop at cell borders; find where this one really enters the ground */
double Timber::Soil(const Vec3& o, const Vec3& d, double farM, double f) const
{
	double lo = std::max(0.0, f - 1.5 / farM), hi = f;
	auto below = [&](double t) { const Vec3 p = Add(o, d, farM * t); return p.y < GroundAt(p.x, p.z); };
	if (!below(hi) || below(lo)) return f;
	for (int i = 0; i < 12; i++)
	{
		const double m = (lo + hi) / 2;
		if (below(m)) hi = m;
		else lo = m;
	}
	return hi;
}

std::vector<Piece> Timber::Openings(const Vec3& A)
{
	std::vector<Piece*> logs, ups;
	std::vector<Piece> out;
	ForNear(A.x - 3, A.z - 3, A.x + 3, A.z + 3, [&](Piece* p)
	{
		if (p->k != Wood::Log || !p->ok) return;
		if (p->up) ups.push_back(p);
		else if (p->flat) logs.push_back(p);
	});
	auto tryIt = [&](const Vec3& a, const Vec3& b)
	{
		const double l = Hypot(b.x - a.x, b.z - a.z);
		if (l < 0.75 || l > 2.2) return;
		const double mx = (a.x + b.x) / 2, mz = (a.z + b.z) / 2, ground = GroundAt(mx, mz);
		const double base = std::max(ground, std::min(Surface(mx, mz, std::min(a.y, b.y) + 0.3), 1e9)), y = std::isfinite(base) ? base : ground;
		if (Hit({a.x + (b.x - a.x) * 0.1, y + 1, a.z + (b.z - a.z) * 0.1}, {b.x - (b.x - a.x) * 0.1, y + 1, b.z - (b.z - a.z) * 0.1})) return;
		const auto up = Hit({mx, y + 0.2, mz}, {mx, y + 3.2, mz});
		const double h = std::min(2.15, up ? 0.2 + up->f * 3 - 0.03 : 2.15);
		if (h < 1.45) return;
		for (const Piece& o : out)
			if (Hypot(o.a.x - a.x, o.a.z - a.z) < 0.2 && Hypot(o.b.x - b.x, o.b.z - b.z) < 0.2) return;
		Piece door = Span2(Wood::Door, 4, {a.x, y + 0.03, a.z}, {b.x, y + 0.03, b.z});
		door.h = R3(h);
		out.push_back(door);
	};
	// a gap too wide for one door takes two, each hinged on its own side and meeting in the middle: a gate
	auto span = [&](const Vec3& a, const Vec3& b)
	{
		const double l = Hypot(b.x - a.x, b.z - a.z);
		if (l <= 2.2) tryIt(a, b);
		else if (l <= 4.4)
		{
			const Vec3 m = Mix(a, b, 0.5);
			tryIt(a, m);
			tryIt(b, m);
		}
	};
	for (size_t i = 0; i < logs.size(); i++)
		for (size_t j = 0; j < logs.size(); j++)
		{
			const Piece &S = *logs[i], &T = *logs[j];
			if (i == j || std::fabs(Dot(S.dir, T.dir)) < 0.985 || std::fabs(S.a.y - T.a.y) > 0.3 || S.id > T.id) continue;
			const Vec3 v = Sub(T.a, S.a);
			const double off = std::fabs(v.x * S.dir.z - v.z * S.dir.x);
			if (off > 0.15) continue;
			bool has = false;
			double bl = 0;
			Vec3 bp, bq;
			for (const Vec3& p : {S.a, S.b})
				for (const Vec3& q : {T.a, T.b})
				{
					const double l = Hypot(p.x - q.x, p.z - q.z);
					if (!has || l < bl) { has = true; bl = l; bp = p; bq = q; }
				}
			span(bp, bq);
		}
	for (size_t i = 0; i < ups.size(); i++)
		for (size_t j = i + 1; j < ups.size(); j++)
		{
			const Vec3 S = ups[i]->a, T = ups[j]->a;
			const double l = Hypot(T.x - S.x, T.z - S.z);
			if (l < 1.1 || l > 4.7) continue;
			const double ux = (T.x - S.x) / l * R, uz = (T.z - S.z) / l * R;
			span({S.x + ux, S.y + 1, S.z + uz}, {T.x - ux, T.y + 1, T.z - uz});
		}
	return out;
}
}
