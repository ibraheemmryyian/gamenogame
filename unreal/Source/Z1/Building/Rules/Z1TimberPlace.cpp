// The snap solver and the axe: what would the held piece do here, and what a blow takes off.
#include "Z1Timber.h"
#include <cstring>
#include <functional>
#include <limits>

namespace z1
{
using namespace timber;

namespace
{
constexpr double SnapNotch = 0.2, SnapPi = 3.141592653589793;

struct Cand
{
	double c = 0;
	const char* label = "";
	Piece p;
};
struct PutOpt
{
	double lo = 0.25, hi = 0.75;
	bool hasU = false;
	Vec3 u;
	bool sp = false;
	bool hasAim = false;
	Vec3 aim;
	double turnK = 0;
};

Piece Trial(Wood k, int q, const Vec3& a, const Vec3& b, const PutOpt& o)
{
	Piece p;
	p.k = k; p.q = q; p.a = a; p.b = b; p.hasU = o.hasU; p.u = o.u; p.sp = o.sp;
	Shape(p);
	return p;
}
}

const Piece* Timber::PlanAt(const std::vector<Piece>& plans, const z1::Held& held, const Vec3& o, const Vec3& d)
{
	const Vec3 end = Add(o, d, 6.2);
	const auto wall = Hit(o, end);
	const Piece* best = nullptr;
	double bc = 1e9;
	for (const Piece& p : plans)
	{
		if (p.k != held.k || p.q != held.q) continue;
		const SegHit c = SegSeg(p.a, p.b, o, end);
		const double score = c.d + c.t * 0.7;
		if (c.d < 0.4 && score < bc && !(wall && wall->f < c.t - 0.06)) { best = &p; bc = score; }
	}
	return best;
}

std::optional<Plan> Timber::Propose(const Look& look)
{
	std::vector<Piece> close;
	if (look.plans)
		for (const Piece& p : *look.plans)
			if (Hypot(p.a.x - look.o.x, p.a.z - look.o.z) < 11) close.push_back(p);
	if (close.empty())
	{
		std::optional<Plan> built = ProposeBuilt(look);
		if (built) built->mark = !built->why && built->piece.k != Wood::Door;
		return built;
	}
	auto why = [this](Piece p) -> const char*
	{
		const char* e = Check(p);
		return e && std::string(e) == "Nothing holds it up there" ? "Build what is under it first" : e;
	};
	if (const Piece* P = PlanAt(close, look.held, look.o, look.d))
	{
		Plan out;
		out.piece.k = P->k; out.piece.q = P->q; out.piece.a = P->a; out.piece.b = P->b; out.piece.hasU = P->hasU; out.piece.u = P->u;
		out.piece.sp = look.held.sp;
		out.label = "Fill the plan";
		out.why = look.feet && BlocksBody(out.piece, *look.feet) ? "You are standing there" : why(out.piece);
		out.plan = P->id;
		return out;
	}
	std::optional<Plan> r = WithPlans(close, [&] { return ProposeBuilt(look); });
	if (!r) return r;
	r->mark = !r->why && r->piece.k != Wood::Door; // it may be marked out on top of a plan before it can be built
	if (!r->why) r->why = why(r->piece);
	return r;
}

std::optional<Plan> Timber::ProposeBuilt(const Look& look)
{
	World& w = World_;
	const Held& held = look.held;
	const Vec3 o = look.o, d = look.d;
	const double farM = 7, yaw = look.yaw, turn = look.turn;
	const auto hit = Hit(o, Add(o, d, farM));
	double f = MapRay(o, Add(o, d, farM));
	if (f < 0.999) f = Soil(o, d, farM, f);
	if (hit) f = std::min(f, hit->f);
	Vec3 A = Add(o, d, farM * f);
	const bool openAir = f >= 0.999;
	const double px = o.x, pz = o.z, rp = held.k == Wood::Log ? R : PlankT / 2;
	{
		const double dx = A.x - px, dz = A.z - pz, l = Hypot(dx, dz);
		if (l > 4.4 || openAir)
		{
			const double k = std::min(l, 4.4) / (l != 0 ? l : 1);
			A = {px + dx * k, 0, pz + dz * k};
			A.y = timberworld::FloorBelow(w, A.x, o.y - 1, A.z).y;
		}
	}
	const timberworld::Map map = Map();
	const bool nearer = hit && hit->f <= f + 1e-6;
	const bool onPeg = nearer && hit->p->peg;
	timberworld::Face face;
	bool hasFace = !openAir && (!nearer || onPeg) && timberworld::FaceAt(map, A, o, face);
	if (!hasFace || !timberworld::IsOpening(face.k))
	{
		timberworld::Face through;
		Vec3 at;
		if (timberworld::OpeningThrough(map, o, d, std::min(4.6, farM * f), through, at) && !(hit && hit->f * farM < Hypot(Sub(at, o))))
		{
			face = through;
			hasFace = true;
			A = at;
		}
	}
	const double fwx = std::sin(yaw + turn), fwz = std::cos(yaw + turn);
	double wantX = -fwz, wantZ = fwx;
	if (hasFace)
	{ // a wall of the map: work along its face
		const double off = timberworld::T2 + rp + 0.015;
		if (face.d == 1 || face.d == 3) A.x = face.line + face.nx * off;
		else A.z = face.line + face.nz * off;
		if (turn == 0) { wantX = face.ux; wantZ = face.uz; }
	}
	const Vec3 ray0 = o, ray1 = Add(o, d, 6.2);
	std::vector<Cand> cands;
	const double len = held.q * QL, refY = A.y + 0.25;
	std::vector<Piece*> pool;
	for (Piece* p : PiecesIn(A.x - 3.6, A.z - 3.6, A.x + 3.6, A.z + 3.6))
		if (p->ok) pool.push_back(p);
	const RayHit* on = nearer ? &*hit : nullptr;

	auto put = [&](const Vec3& a, const Vec3& b, const char* label, double cost, const PutOpt& opt)
	{
		double sd = 0, st = 0;
		if (opt.hasAim) sd = Hypot3(opt.aim.x - A.x, (opt.aim.y - A.y) * 0.5, opt.aim.z - A.z);
		else
		{
			const SegHit s = SegSeg(Mix(a, b, opt.lo), Mix(a, b, opt.hi), ray0, ray1);
			sd = s.d; st = s.t;
		}
		double c = cost + sd + st * 0.12;
		if (opt.turnK != 0)
		{
			double l = Hypot(b.x - a.x, b.z - a.z);
			if (l == 0) l = 1;
			c += opt.turnK * (1 - std::fabs((b.x - a.x) * wantX + (b.z - a.z) * wantZ) / l);
		}
		Cand cand;
		cand.c = c;
		cand.label = label;
		cand.p.k = held.k; cand.p.q = held.q; cand.p.a = R3(a); cand.p.b = R3(b);
		cand.p.hasU = opt.hasU; cand.p.u = opt.u; cand.p.sp = opt.sp;
		cands.push_back(cand);
	};
	auto opts = [](double lo, double hi) { PutOpt p; p.lo = lo; p.hi = hi; return p; };
	auto aimed = [](const Vec3& aim) { PutOpt p; p.hasAim = true; p.aim = aim; return p; };
	auto gy = [&](double x, double z, double up) { return timberworld::FloorBelow(w, x, refY, z).y + up; };
	auto sinkY = [&](double x, double z) { const timberworld::Below fl = timberworld::FloorBelow(w, x, refY, z); return fl.kind == timberworld::Ground::Soil ? fl.y - Sink : fl.y; };
	std::vector<Piece*> logs, ups;
	for (Piece* p : pool)
	{
		if (p->flat && p->k == Wood::Log) logs.push_back(p);
		if (p->up && p->k == Wood::Log) ups.push_back(p);
	}
	/** a piece from start point along a horizontal direction, its far end following the ground */
	auto follow = [&](const Vec3& s, double ux, double uz, double up)
	{
		Vec3 e;
		double y = gy(s.x + ux * len, s.z + uz * len, up);
		for (int i = 0; i < 4; i++)
		{
			const double dy = Clamp(y - s.y, -len * 0.6, len * 0.6), h = std::sqrt(len * len - dy * dy);
			e = {s.x + ux * h, s.y + dy, s.z + uz * h};
			y = gy(e.x, e.z, up);
		}
		return e;
	};
	auto fix = [&](const Vec3& a, const Vec3& b) { return Add(a, Norm(Sub(b, a)), len); }; // exact length

	if (look.mode == LayMode::Stand && held.k == Wood::Log)
	{
		auto post = [&](double x, double z, double y, const char* label, double cost) { put({x, y, z}, {x, y + len, z}, label, cost, aimed({x, A.y, z})); };
		if (!on || on->p->up) post(A.x, A.z, sinkY(A.x, A.z), timberworld::FloorBelow(w, A.x, refY, A.z).kind == timberworld::Ground::Soil ? "Stand it in the ground" : "Stand it on the floor", 0.42);
		for (Piece* S : ups)
		{
			const double dx = A.x - S->a.x, dz = A.z - S->a.z;
			double l = Hypot(dx, dz);
			if (l == 0) l = 1;
			double ux = dx / l, uz = dz / l;
			const Piece* row = nullptr;
			for (const Piece* q : ups)
				if (q != S && Hypot(q->a.x - S->a.x, q->a.z - S->a.z) < 0.5) { row = q; break; }
			if (S->earth.type == Earth::Planted && l < 0.95)
			{
				if (row)
				{
					const double rx = S->a.x - row->a.x, rz = S->a.z - row->a.z, q = Hypot(rx, rz);
					if (std::fabs(ux * rx + uz * rz) / q > 0.75) { const double g = Sign(ux * rx + uz * rz); ux = rx / q * g; uz = rz / q * g; }
				}
				post(S->a.x + ux * D * 0.985, S->a.z + uz * D * 0.985, sinkY(S->a.x + ux * D, S->a.z + uz * D), "Stand it tight beside the last", -0.15);
			}
			if (S->earth.type == Earth::Planted && std::fabs(l - Span) < 0.6)
			{
				bool hasAng = false;
				double angE = 0, angV = 0;
				for (const Piece* q : pool)
				{
					double vx = 0, vz = 0;
					if (q->up)
					{
						if (!(q != S && q->earth.type == Earth::Planted && Hypot(q->a.x - S->a.x, q->a.z - S->a.z) > 1)) continue;
						vx = q->a.x - S->a.x; vz = q->a.z - S->a.z;
					}
					else if (q->flat) { vx = q->dir.x; vz = q->dir.z; }
					else continue;
					const double b = std::atan2(vx, vz), t = std::atan2(ux, uz);
					for (int k = 0; k < 4; k++)
					{
						double e = t - b - k * SnapPi / 2;
						e = std::atan2(std::sin(e), std::cos(e));
						if (std::fabs(e) < 0.3 && (!hasAng || std::fabs(e) < std::fabs(angE))) { hasAng = true; angE = e; angV = t - e; }
					}
				}
				if (hasAng) { ux = std::sin(angV); uz = std::cos(angV); }
				const double x = S->a.x + ux * Span, z = S->a.z + uz * Span;
				post(x, z, sinkY(x, z), "Stand it one log away", -0.1);
			}
			if (!S->sp && S->b.y > A.y - 0.3) put(S->b, Add(S->b, {0, len, 0}), "Stand it on the post", 0.1, aimed(on && on->p == S && on->s > S->len - 0.5 ? A : Vec3{S->b.x, S->b.y + 0.4, S->b.z}));
		}
		if (on && !on->p->up && on->p->k != Wood::Door)
		{
			Piece* S = on->p;
			auto yAt = [&](double q) { return S->a.y + S->dir.y * q + (S->k == Wood::Plank ? PlankT / 2 : R); };
			std::vector<double> spots;
			if (S->k != Wood::Plank) spots = {SnapNotch, S->len / 2, S->len - SnapNotch};
			double s = Clamp(on->s, 0.1, S->len - 0.1), bd = 0.42;
			if (S->k == Wood::Log)
				for (const auto& [id, contact] : S->on)
				{
					const Piece* q = Find(id);
					if (q && q->up) spots.push_back(Dot(Sub(q->b, S->a), S->dir));
				}
			for (double q : spots)
				if (std::fabs(q - on->s) < bd) { bd = std::fabs(q - on->s); s = q; }
			const Vec3 c = Add(S->a, S->dir, s);
			put({c.x, yAt(s), c.z}, {c.x, yAt(s) + len, c.z}, S->k == Wood::Plank ? "Stand it on the floor" : "Stand it on the log", 0, aimed(A));
		}
		if (on && on->p->k == Wood::Plank)
		{
			const double y = Surface(A.x, A.z, A.y + 0.2);
			if (y > -1e8) put({A.x, y, A.z}, {A.x, y + len, A.z}, "Stand it on the floor", -0.05, aimed(A));
		}
	}
	else
	{
		const double wide = held.k == Wood::Plank ? PlankW : D;
		if (!on)
		{
			const double h = len / 2;
			Vec3 a{A.x - wantX * h, 0, A.z - wantZ * h};
			a.y = gy(a.x, a.z, rp - 0.03);
			Vec3 b = follow(a, wantX, wantZ, rp - 0.03);
			double up = 0;
			for (int i = 1; i < 6; i++)
			{
				const Vec3 q = Mix(a, b, i / 6.0);
				up = std::max(up, gy(q.x, q.z, rp - 0.05) - q.y);
			}
			a.y += up;
			b = Add(b, {0, up, 0});
			const Vec3 v = Norm(Sub(b, a));
			PutOpt opt = aimed(A);
			if (held.k == Wood::Plank) { opt.hasU = true; opt.u = Norm(Cross(Cross(v, {0, 1, 0}), v)); }
			put(a, b, "Lay it on the ground", 0.62, opt);
		}
		if (held.k == Wood::Log)
		{
			for (Piece* S : logs)
			{ // course on course, sliding by quarters when the lengths differ
				double ridge = 0;
				if (S->earth.type == Earth::None)
					for (const auto& [id, contact] : S->on)
					{
						const Piece* q = Find(id);
						if (q && q->up) ridge = 0.22; // on a beam or ridge people mean the floor or the roof first
					}
				for (int k = std::min(0, S->q - held.q); k <= std::max(0, S->q - held.q); k++)
				{
					Vec3 a = Add(S->a, S->dir, k * QL), b = Add(a, S->dir, len);
					int g = 0;
					auto crowded = [&]()
					{
						const Piece t = Trial(Wood::Log, held.q, a, b, PutOpt{});
						for (const Piece* q : pool)
							if (q->flat && q->k == Wood::Log && Overlaps(t, *q)) return true;
						return false;
					};
					do { a = Add(a, {0, D, 0}); b = Add(b, {0, D, 0}); } while (++g < 14 && crowded());
					put(a, b, g > 1 || !S->under.empty() || S->earth.type == Earth::None ? "Lay the next course" : "Stack it on the log", 0.02 + (on && on->p == S ? -0.12 : 0) + g * 0.015 + ridge, opts(0.05, 0.95));
				}
				for (int e = 0; e < 2; e++)
				{
					const Vec3 E = e ? S->b : S->a;
					const double out = e ? 1 : -1, ux = S->dir.x * out, uz = S->dir.z * out;
					double l = Hypot(ux, uz);
					if (l == 0) l = 1;
					const bool soil = S->earth.type != Earth::None && E.y - R - GroundAt(E.x, E.z) < 0.3;
					{
						const Vec3 b = soil ? follow(E, ux / l, uz / l, R - 0.03) : Add(E, S->dir, out * len);
						PutOpt opt;
						opt.turnK = 0.15;
						put(E, fix(E, b), "Carry the line on", 0.16, opt);
					}
					const Vec3 X = Add(S->a, S->dir, e ? S->len - SnapNotch : SnapNotch);
					for (int g = -1; g <= 1; g += 2)
						for (const double lift : {R, -R})
						{ // notched corner, half a course up or down
							const double nx = -uz / l * g, nz = ux / l * g;
							const Vec3 a{X.x - nx * SnapNotch, X.y + lift, X.z - nz * SnapNotch};
							double y = a.y;
							const double fx = X.x + nx * (len - SnapNotch), fz = X.z + nz * (len - SnapNotch), low = gy(fx, fz, R - 0.03);
							if (y < low || (soil && lift < 0)) y = low;
							const Piece* T = nullptr;
							for (const Piece* q : logs)
							{
								if (q == S || std::fabs(q->dir.x * nx + q->dir.z * nz) >= 0.35) continue;
								if (!(Hypot(q->a.x - fx, q->a.z - fz) < 0.5 || Hypot(q->b.x - fx, q->b.z - fz) < 0.5)) continue;
								if (std::fabs(q->a.y - S->a.y) < 0.25) { T = q; break; }
							}
							if (T)
							{
								const double s = Clamp((fx - T->a.x) * T->dir.x + (fz - T->a.z) * T->dir.z, 0, T->len);
								y = T->a.y + T->dir.y * s + lift;
							}
							if (std::fabs(y - a.y) > 0.7) continue;
							PutOpt opt;
							opt.turnK = 0.1;
							put(a, fix(a, {fx, y, fz}), "Notch it over the corner", 0.1 + (lift < 0 ? 0.04 : 0) + (T ? -0.08 : 0), opt);
						}
				}
			}
			for (size_t i = 0; i < ups.size(); i++)
				for (size_t j = i + 1; j < ups.size(); j++)
				{
					const Piece *S = ups[i], *T = ups[j];
					const double dx = T->b.x - S->b.x, dz = T->b.z - S->b.z, l = Hypot(dx, dz);
					if (l < std::max(0.6, len * 0.4) || l > len - 0.1) continue;
					const Vec3 c = Mix(S->b, T->b, 0.5), v = Norm({dx, T->b.y - S->b.y, dz});
					if (!S->sp && !T->sp && std::fabs(S->b.y - T->b.y) < 0.55)
					{
						const Vec3 m = Add(c, {0, R, 0});
						put(Add(m, v, -len / 2), Add(m, v, len / 2), "Lay it across the posts", -0.05, opts(0.1, 0.9));
					}
					const double g = GroundAt(c.x, c.z), y = SegSeg(S->a, S->b, ray0, ray1).x.y;
					if (on && (on->p == S || on->p == T) && y > g + 0.3 && y < std::min(S->b.y, T->b.y) - 0.15)
					{
						const double nx = -dz / l, nz = dx / l, q = (px - c.x) * nx + (pz - c.z) * nz > 0 ? 1 : -1;
						const Vec3 m{c.x + nx * q * D * 0.97, y, c.z + nz * q * D * 0.97}, h{dx / l, 0, dz / l};
						put(Add(m, h, -len / 2), Add(m, h, len / 2), "Lash it across the posts", 0.2, opts(0.2, 0.8));
					}
				}
			if (held.q <= 2)
				for (Piece* P : ups)
					for (int id : P->under)
					{ // a brace from the post up to what it carries
						const Piece* S = Find(id);
						if (!S || !S->flat || S->k != Wood::Log) continue;
						const double h = len / std::sqrt(2.0), s = Dot(Sub(P->b, S->a), S->dir);
						for (int g = -1; g <= 1; g += 2)
						{
							const double q = s + g * (h + 0.1);
							if (q < 0.1 || q > S->len - 0.1) continue;
							const Vec3 top = Add(S->a, S->dir, q), b{top.x, top.y - R - 0.03, top.z}, u{S->dir.x * g, 0, S->dir.z * g};
							const Vec3 a = Add({b.x, b.y - h, b.z}, Norm(u), -h);
							put(a, fix(a, b), "Brace the corner", -0.05, opts(0.3, 0.7));
						}
					}
		}
		auto topped = [&](const Piece* p)
		{
			for (int id : p->under)
			{
				const Piece* q = Find(id);
				if (q && !q->up && q->k == Wood::Log && std::fabs(Dot(q->dir, p->dir)) > 0.97) return true;
			}
			return false;
		};
		std::vector<Piece*> beams;
		for (Piece* p : pool)
			if (p->k == Wood::Log && !p->up && !topped(p)) beams.push_back(p);
		for (size_t i = 0; i < beams.size(); i++)
			for (size_t j = i + 1; j < beams.size(); j++)
			{
				const Piece *S = beams[i], *T0 = beams[j];
				if (std::fabs(Dot(S->dir, T0->dir)) < 0.97) continue;
				const SegHit c = SegSeg(S->a, S->b, ray0, ray1);
				const double ta = Clamp(Dot(Sub(c.x, T0->a), T0->dir), 0, T0->len);
				const Vec3 tp = Add(T0->a, T0->dir, ta), gapV = Sub(tp, c.x), hz = Norm(Cross(S->dir, {0, 1, 0}));
				const double sep = std::fabs(Dot(gapV, hz));
				if (sep < 0.5) continue;
				const Vec3 perp = Sub(gapV, Scale(S->dir, Dot(gapV, S->dir))), v = Norm(perp);
				const double span = Hypot(perp);
				const bool bridged = std::fabs(v.y) < 0.16 && span < len - 0.06 && span > len * 0.28;
				if (bridged && !S->flat && !T0->flat && S->earth.type != Earth::None && T0->earth.type != Earth::None && std::fabs(S->dir.y) < 0.9 && std::fabs(std::sin(turn)) < 0.7)
				{ // two logs leaned up side by side from the ground: steps across them. Turned a quarter, a board lies along the slope instead
					const bool upward = S->a.y <= S->b.y;
					const Vec3 low = upward ? S->a : S->b, dir = upward ? S->dir : Scale(S->dir, -1), level = Norm(Vec3{v.x, 0, v.z});
					const double drop = R * 0.6 / Hypot(S->dir.x, S->dir.z), foot = gy(low.x, low.z, 0); // notched into the two logs, not perched on them
					const int at = static_cast<int>(JsRound((SegSeg(low, Add(low, dir, S->len), ray0, ray1).x.y - foot - StairLift) / Stair));
					for (const int q : {0, -1, 1})
					{
						const int k = at + q;
						const double s = (foot + StairLift + k * Stair - rp - drop - low.y) / dir.y;
						if (k < 1 || s < 0.15 || s > S->len - 0.1) continue;
						const Vec3 on1 = Add(low, dir, s);
						const double far1 = Dot(Sub(Add(on1, v, span), T0->a), T0->dir);
						if (far1 < 0 || far1 > T0->len) continue;
						const Vec3 m = Add(Add(on1, v, span / 2), {0, drop, 0});
						PutOpt opt = opts(0.2, 0.8);
						if (held.k == Wood::Plank) { opt.hasU = true; opt.u = {0, 1, 0}; }
						put(Add(m, level, -len / 2), Add(m, level, len / 2), "Set it as a step", q ? 0.1 : -0.04, opt);
					}
				}
				else if (bridged)
				{ // across two: floor, joist or roof cover
					const Vec3 n = Norm(Cross(S->dir, v)), up = n.y < 0 ? Scale(n, -1) : n;
					const double ta0 = Dot(Sub(T0->a, S->a), S->dir), ta1 = Dot(Sub(T0->b, S->a), S->dir);
					const double s0 = std::max(0.0, std::min(ta0, ta1)), s1 = std::min(S->len, std::max(ta0, ta1));
					if (s1 - s0 < wide * 0.8) continue;
					const int kk = FloorInt((s1 - s0 + 0.02) / wide);
					const double pad = (s1 - s0 - kk * wide) / 2;
					const SegHit mr = SegSeg(Add(S->a, v, span / 2), Add(S->b, v, span / 2), ray0, ray1);
					for (const int q : {0, -1, 1})
					{
						const int k = ClampInt(FloorInt((mr.s * S->len - s0 - pad) / wide) + q, 0, kk - 1);
						const Vec3 m = Add(Add(Add(S->a, S->dir, s0 + pad + (k + 0.5) * wide), v, span / 2), up, R + rp);
						PutOpt opt = opts(0.1, 0.9);
						if (held.k == Wood::Plank) { opt.hasU = true; opt.u = R3(up); }
						put(Add(m, v, -len / 2), Add(m, v, len / 2), S->flat ? (held.k == Wood::Plank ? "Peg it down as floor" : "Lay it across the beams") : "Peg it on the rafters", q ? 0.12 : 0.03, opt);
					}
				}
				const Piece *U = gapV.y > 0 ? T0 : S, *V = gapV.y > 0 ? S : T0;
				const double rise = std::fabs(gapV.y);
				if (held.k == Wood::Log && S->flat && T0->flat && rise > 0.35 && rise < 2.6 && sep < 2.7)
				{ // rafter from ridge to plate
					const double s = Clamp(JsRound((SegSeg(U->a, U->b, ray0, ray1).s * U->len - SnapNotch) / 0.7) * 0.7 + SnapNotch, SnapNotch, U->len - SnapNotch);
					const Vec3 top = Add(U->a, U->dir, s);
					const double t = Clamp(Dot(Sub(top, V->a), V->dir), 0, V->len);
					const Vec3 bot = Add(V->a, V->dir, t), dn = Norm(Sub(bot, top));
					if (Hypot(Sub(bot, top)) > len - 0.02 || std::fabs(dn.y) > 0.9) continue;
					Vec3 nn = Cross(U->dir, dn);
					if (nn.y < 0) nn = Scale(nn, -1);
					nn = Norm(nn);
					const Vec3 a = Add(top, nn, D - 0.02), b = Add(a, dn, len);
					put(a, b, "Lean it as a rafter", -0.02, opts(0.1, 0.7));
				}
			}
		for (const Piece* S : beams)
		{ // climbing log or ramp up to something raised
			if (!S->flat) continue;
			const SegHit c = SegSeg(S->a, S->b, ray0, ray1);
			const Vec3 top = c.x;
			const double sx = -S->dir.z, sz = S->dir.x;
			double g = Sign((px - top.x) * sx + (pz - top.z) * sz);
			if (g == 0) g = 1;
			const double rise = top.y + R + rp - gy(top.x + sx * g * 1.5, top.z + sz * g * 1.5, 0);
			if (rise < 0.75 || rise > len * 0.95) continue;
			const double run = std::sqrt(std::max(0.01, len * len - rise * rise));
			// a steep one rests against the near shoulder: run past the top and it would go through what it leans on
			const double rest = rise > run * 0.9 ? 0.08 : -0.12;
			const Vec3 b{top.x + sx * g * rest, top.y + R + rp, top.z + sz * g * rest};
			Vec3 q{b.x + sx * g * run, 0, b.z + sz * g * run};
			q.y = gy(q.x, q.z, rp * 0.4);
			const Vec3 a = fix(b, q), v = Norm(Sub(b, a));
			PutOpt opt = opts(0.05, 0.6);
			opt.turnK = -0.12;
			if (held.k == Wood::Plank) { opt.hasU = true; opt.u = R3(Norm(Cross(Cross(v, {0, 1, 0}), v))); }
			put(a, b, held.k == Wood::Plank ? "Lean it as a ramp" : rise / run > 1 ? "Lean it as a climbing log" : "Lean it as a ramp", 0.3, opt);
		}
		if (hasFace && (!on || onPeg))
			for (const timberworld::Opening& O : timberworld::OpeningsOn(map, face))
			{ // bar a doorway or board up a window of the map's own buildings, from either side
				const double W = O.len, cx = (O.ax + O.bx) / 2, cz = (O.az + O.bz) / 2;
				const double off = timberworld::T2 + rp + 0.015, ox = cx + face.nx * off, oz = cz + face.nz * off, h = len / 2;
				const double vh = held.k == Wood::Log ? R : PlankW / 2, step = held.k == Wood::Log ? D : PlankW + 0.08, top = O.y0 + O.hi + 0.05;
				const double y0 = !O.window ? std::max(timberworld::FloorBelow(w, ox, O.y0 + 0.5, oz).y, O.y0 - 0.6) + vh : O.y0 + O.lo - 0.04 + vh;
				PutOpt board;
				if (held.k == Wood::Plank) { board.hasU = true; board.u = {face.nx, 0, face.nz}; }
				if (len >= W + 0.2 && len <= W + 2.5)
					for (double y = y0; y - vh < top; y += step)
					{
						const Vec3 a{ox - face.ux * h, y, oz - face.uz * h}, b{ox + face.ux * h, y, oz + face.uz * h};
						const Piece S = Trial(held.k, held.q, a, b, board);
						bool taken = false;
						for (const Piece* q : pool)
							if (Overlaps(S, *q)) { taken = true; break; }
						if (taken) continue;
						PutOpt opt = board;
						opt.lo = 0.1; opt.hi = 0.9;
						put(a, b, held.k == Wood::Log ? (!O.window ? "Bar the doorway" : "Bar the window") : !O.window ? "Board up the doorway" : "Board up the window", -0.35, opt);
						break;
					}
				if (held.k == Wood::Plank)
				{ // boards stood side by side over the gap: any width, foot on the sill or the ground, top nailed above the opening
					const double ax = O.ax + face.nx * off, az = O.az + face.nz * off, vx = (O.bx - O.ax) / W, vz = (O.bz - O.az) / W;
					const double foot = !O.window ? timberworld::FloorBelow(w, ox, O.y0 + 0.5, oz).y : O.y0 + O.lo - 0.1, need = O.y0 + O.hi + 0.1 - foot;
					if (len < need - 0.03 || len > need + 1.6) continue;
					const double sa = Clamp((A.x - ax) * vx + (A.z - az) * vz, 0, W);
					const int count = FloorInt((W + 0.01) / PlankW);
					std::vector<double> order;
					for (int i = 0; i < count; i++) order.push_back((i + 0.5) * PlankW + (W - count * PlankW) / 2);
					std::stable_sort(order.begin(), order.end(), [sa](double p, double q) { return std::fabs(p - sa) < std::fabs(q - sa); });
					for (const double s : order)
					{
						const Vec3 a{ax + vx * s, foot, az + vz * s}, b{a.x, foot + len, a.z};
						PutOpt ex;
						ex.hasU = true; ex.u = {face.nx, 0, face.nz};
						const Piece S = Trial(Wood::Plank, held.q, a, b, ex);
						bool taken = false;
						for (const Piece* q : pool)
							if (Overlaps(S, *q)) { taken = true; break; }
						if (taken) continue;
						ex.hasAim = true; ex.aim = {a.x, A.y, a.z};
						put(a, b, !O.window ? "Board up the doorway" : "Board up the window", -0.3, ex);
						break;
					}
				}
			}
		if (held.k == Wood::Log && held.sp && held.q <= 2 && !on)
		{
			const timberworld::Below fb = timberworld::FloorBelow(w, A.x, refY, A.z);
			if (fb.kind == timberworld::Ground::Soil)
			{ // leaning away from you, towards whatever comes
				const double t = 0.68;
				const Vec3 a{A.x - fwx * 0.2, fb.y - 0.38, A.z - fwz * 0.2}, v{fwx * std::sin(t), std::cos(t), fwz * std::sin(t)};
				PutOpt opt = aimed(A);
				opt.sp = true;
				put(a, Add(a, v, len), "Drive it in as a stake", -0.12, opt);
			}
		}
		if (held.k == Wood::Plank && held.q == 4 && held.n >= 4)
			for (const Piece& p : Openings(A))
			{
				Cand cand;
				cand.c = SegSeg(Add(Mix(p.a, p.b, 0.5), {0, 0.3, 0}), Add(Mix(p.a, p.b, 0.5), {0, p.h - 0.3, 0}), ray0, ray1).d - 0.3;
				cand.label = "Hang a door here";
				cand.p = p;
				cands.push_back(cand);
			}
	}
	std::stable_sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.c < b.c; });
	std::optional<Plan> first;
	const size_t limit = std::min<size_t>(24, cands.size());
	for (size_t i = 0; i < limit; i++)
	{
		Cand& c = cands[i];
		if (c.c > 1.05 && first) break;
		const char* e = look.feet && BlocksBody(c.p, *look.feet) ? "You are standing there" : Check(c.p);
		if (!e) return Plan{c.p, c.label, nullptr, c.c};
		if (!first) first = Plan{c.p, c.label, e, c.c};
	}
	return first;
}

// --- the axe
const char* CutName(char m) { return m == 'c' ? "cross" : m == 's' ? "split" : m == 'k' ? "spike" : ""; }

Cut CutAt(const Piece& p, double s)
{
	const double len = p.q * QL;
	if (p.k == Wood::Door) return {};
	if (p.k == Wood::Log && p.up && !p.sp && s > len - 0.75) return {'k', 0, BlowsSpike};
	const double end = std::min(s, len - s);
	if (p.k == Wood::Log && !p.up && (p.q == 1 || end < 0.3)) return {'s', 0, BlowsSplit};
	if (p.q < 2) return {};
	return {'c', ClampInt(static_cast<int>(JsRound(s / QL)), 1, p.q - 1), BlowsCross};
}

namespace
{
Piece Part(Wood k, int q, const Vec3& a, const Vec3& b)
{
	Piece p;
	p.k = k; p.q = q; p.a = R3(a); p.b = R3(b);
	return p;
}
}

std::vector<Piece> CutPiece(const Piece& p, char m, int at)
{
	if (m == 'k')
	{
		Piece s = Part(Wood::Log, p.q, p.a, p.b);
		s.sp = true;
		return {s};
	}
	if (m == 'c')
	{
		const Vec3 c = Mix(p.a, p.b, static_cast<double>(at) / p.q);
		Piece one = Part(p.k, at, p.a, c), two = Part(p.k, p.q - at, c, p.b);
		one.hasU = two.hasU = p.hasU;
		one.u = two.u = p.u;
		two.sp = p.sp;
		return {one, two};
	}
	if (m == 's')
	{
		const Vec3 v = Norm(Sub(p.b, p.a)), w = Norm(Cross(v, std::fabs(v.y) > 0.9 ? Vec3{1, 0, 0} : Vec3{0, 1, 0})), u = Norm(Cross(w, v));
		std::vector<Piece> out;
		for (int i = 0; i < 4; i++)
		{
			const Vec3 o = Add(Scale(w, (i - 1.5) * 0.3), u, -R + 0.04);
			Piece board = Part(Wood::Plank, p.q, Add(p.a, o), Add(p.b, o));
			board.hasU = true;
			board.u = R3(u);
			out.push_back(board);
		}
		return out;
	}
	return {};
}

std::optional<OpeningCut> OpeningAt(Timber& T, Piece& p, double /*s*/, bool door)
{
	if (p.k != Wood::Log || !p.flat || p.q < 3) return std::nullopt;
	const int from = 1, to = p.q - 1;
	const Vec3 c = Add(p.a, p.dir, (from + to) / 2.0 * QL);
	const double g = std::max(T.GroundAt(c.x, c.z), std::min(1e9, T.Surface(c.x - p.dir.z * 0.6, c.z + p.dir.x * 0.6, p.a.y - 3))), base = std::max(g, T.GroundAt(c.x, c.z));
	struct Course { Piece* p; double y, t; };
	std::vector<Course> col;
	for (Piece* q : T.PiecesIn(c.x - 0.1, c.z - 0.1, c.x + 0.1, c.z + 0.1))
	{
		if (q->k != Wood::Log || !q->flat || std::fabs(Dot(q->dir, p.dir)) < 0.985) continue;
		const double t = Dot(Sub(c, q->a), q->dir);
		const Vec3 o = Add(q->a, q->dir, t);
		if (t < 0 || t > q->len || Hypot(o.x - c.x, o.z - c.z) > 0.15) continue;
		col.push_back({q, o.y - base, t});
	}
	std::stable_sort(col.begin(), col.end(), [](const Course& a, const Course& b) { return a.y < b.y; });
	if (col.size() < 2) return std::nullopt;
	const double lo = door ? -1 : 0.75, hi = door ? 2.02 : 1.72;
	OpeningCut out;
	for (size_t i = 0; i < col.size(); i++)
	{
		const Course& q = col[i];
		if (q.y < lo || q.y > hi || i + 1 == col.size()) continue;
		const double half = (to - from) / 2.0;
		const int a = static_cast<int>(JsRound(q.t / QL - half)), b = a + (to - from);
		if (q.p->q < 3 || a < 1 || b > q.p->q - 1) continue;
		out.list.push_back({q.p, a, b});
	}
	if (out.list.empty()) return std::nullopt;
	double lowest = std::numeric_limits<double>::infinity(), highest = -std::numeric_limits<double>::infinity();
	for (size_t i = 0; i + 1 < col.size(); i++)
		if (col[i].y >= lo && col[i].y <= hi) { lowest = std::min(lowest, col[i].y); highest = std::max(highest, col[i].y); }
	std::reverse(out.list.begin(), out.list.end());
	out.tall = static_cast<int>(col.size());
	out.c = c;
	out.h = (to - from) / 2.0 * QL;
	out.dir = p.dir;
	out.y0 = base + std::max(0.0, lowest - R);
	out.y1 = base + highest + R;
	return out;
}

CutOutResult CutOut(const Piece& p, int from, int to)
{
	auto at = [&](int i) { return R3(Mix(p.a, p.b, static_cast<double>(i) / p.q)); };
	CutOutResult r;
	r.keep = {Part(Wood::Log, from, at(0), at(from)), Part(Wood::Log, p.q - to, at(to), at(p.q))};
	r.out = Part(Wood::Log, to - from, at(from), at(to));
	return r;
}

std::array<Vec3, 2> LooseEnds(const Loose& l)
{
	const double h = l.q * QL / 2, c = std::cos(l.pit);
	const Vec3 v{std::sin(l.yaw) * c, std::sin(l.pit), std::cos(l.yaw) * c}, at{l.x, l.y, l.z};
	return {Add(at, v, -h), Add(at, v, h)};
}

std::optional<LooseHit> HitLoose(const std::vector<Loose>& list, const Vec3& o, const Vec3& d, double farM)
{
	std::optional<LooseHit> best;
	for (const Loose& l : list)
	{
		const auto ends = LooseEnds(l);
		const SegHit c = SegSeg(ends[0], ends[1], o, Add(o, d, farM));
		const double r = l.k == Wood::Log ? R + 0.06 : 0.16;
		if (c.d < r && (!best || c.t < best->f)) best = LooseHit{c.t, c.s * l.q * QL, &l};
	}
	return best;
}
}
