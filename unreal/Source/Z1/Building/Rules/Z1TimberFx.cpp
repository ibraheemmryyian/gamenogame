#include "Z1TimberFx.h"
#include <algorithm>
#include <cmath>

namespace z1::timberfx
{
namespace
{
constexpr double Tau = 6.283185307179586;
constexpr size_t MostBits = 400;
double Smooth(double k) { return k * k * (3 - 2 * k); }
}

Vec3 Offset(const Motion& a)
{
	const double k = a.s > 0 ? std::min(1.0, a.t / a.s) : 1.0;
	if (k >= 1) return {};
	if (a.kind == Move::Lay)
	{
		const double e = Smooth(std::min(1.0, k * 1.18));
		const double settle = k > 0.85 ? std::sin((k - 0.85) / 0.15 * Tau / 2) * 0.012 : 0;
		Vec3 o = Scale(a.from, 1 - e);
		o.y += std::sin(e * Tau / 2) * 0.22 * (1 - e * 0.3) - settle;
		return o;
	}
	if (a.kind == Move::Fly && a.thrown)
	{
		const Vec3 path{a.from.x + a.vel.x * a.t, a.from.y + a.vel.y * a.t - 4.905 * a.t * a.t, a.from.z + a.vel.z * a.t};
		return Scale(path, 1 - k * k * k * k);
	}
	return {a.from.x * (1 - k), a.from.y * (1 - k * k), a.from.z * (1 - k)};
}

bool Step(Motion& a, double dt)
{
	if (a.delay > 0)
	{
		a.delay -= dt;
		return false;
	}
	a.t += dt;
	return a.t >= a.s;
}

double FallSeconds(double height) { return std::max(0.16, std::sqrt(2 * std::max(0.05, height) / 9.8)); }

Vec3 Creak(double time, int id, double age)
{
	const double w = std::min(1.0, age * 1.2);
	return {std::sin(time * 41 + id) * 0.006 * w, -0.035 * w * w + std::sin(time * 53 + id * 2) * 0.005 * w, std::cos(time * 37 + id) * 0.006 * w};
}

double Bits::Rnd(double a, double b)
{
	seed = seed * 1664525u + 1013904223u;
	return a + (b - a) * static_cast<double>(seed >> 8) / 16777216.0;
}

void Bits::Chips(const Vec3& at, int n)
{
	for (int i = 0; i < n && list.size() < MostBits; i++)
	{
		Bit b;
		b.at = {at.x + Rnd(-0.05, 0.05), at.y + Rnd(-0.04, 0.06), at.z + Rnd(-0.05, 0.05)};
		b.vel = {Rnd(-1.6, 1.6), Rnd(0.8, 3.2), Rnd(-1.6, 1.6)};
		b.life = Rnd(0.5, 1.1);
		b.size = Rnd(0.012, 0.034);
		list.push_back(b);
	}
}

void Bits::Dust(const Vec3& at, double k)
{
	const int n = static_cast<int>(JsRound(5 * k));
	for (int i = 0; i < n && list.size() < MostBits; i++)
	{
		Bit b;
		b.at = {at.x + Rnd(-0.5, 0.5), at.y, at.z + Rnd(-0.5, 0.5)};
		b.vel = {Rnd(-0.7, 0.7), Rnd(0.1, 0.35), Rnd(-0.7, 0.7)};
		b.life = 1.1;
		b.size = 0.06;
		b.dust = true;
		list.push_back(b);
	}
}

void Bits::Step(double dt)
{
	for (Bit& b : list)
	{
		b.age += dt;
		if (b.dust)
		{
			b.vel = Scale(b.vel, std::exp(-dt * 2.5));
			b.size += dt * 0.12;
		}
		else b.vel.y -= 9.8 * dt;
		b.at = Add(b.at, b.vel, dt);
	}
	list.erase(std::remove_if(list.begin(), list.end(), [](const Bit& b) { return b.age >= b.life; }), list.end());
}

std::vector<Dash> CutMark(const Vec3& a, const Vec3& b, Wood k, int q, char m, int at, bool endB)
{
	std::vector<Dash> out;
	const Vec3 v = Norm(Sub(b, a));
	const Vec3 x = Norm(Cross(std::fabs(v.y) > 0.9 ? Vec3{1, 0, 0} : Vec3{0, 1, 0}, v));
	const Vec3 y = Cross(v, x);
	const double r = timber::R + 0.016, len = q * timber::QL;
	auto On = [&](double s, double ang, double out_) { return Add(Add(Add(a, v, s), x, std::cos(ang) * out_), y, std::sin(ang) * out_); };
	if (m == 'c')
	{
		const double s = at * timber::QL;
		if (k == Wood::Plank)
		{
			const Vec3 up{0, timber::PlankT / 2 + 0.01, 0};
			out.push_back({Add(On(s, 0, timber::PlankW / 2), up), Add(On(s, Tau / 2, timber::PlankW / 2), up)});
		}
		else
		{
			for (int i = 0; i < 14; i++) out.push_back({On(s, i / 14.0 * Tau, r), On(s, (i + 0.62) / 14.0 * Tau, r)});
		}
	}
	else if (m == 's')
	{
		const double e = endB ? len + 0.012 : -0.012;
		const double pairs[3][2] = {{0.52, 2.62}, {0, Tau / 2}, {-0.52, -2.62}};
		for (const auto& p : pairs) out.push_back({On(e, p[0], timber::R * 0.96), On(e, p[1], timber::R * 0.96)});
		for (const double g : {Tau / 4 - 0.52, Tau / 4 + 0.52}) out.push_back({On(0, g, r), On(len, g, r)});
	}
	else if (m == 'k')
	{
		for (int i = 0; i < 6; i++) out.push_back({On(len - 0.5, i / 6.0 * Tau, r), On(len + 0.02, i / 6.0 * Tau, 0.015)});
	}
	return out;
}

std::vector<Dash> OpeningMark(const OpeningCut& o)
{
	std::vector<Dash> out;
	const Vec3 d = o.dir, n{-d.z, 0, d.x};
	for (const double side : {-1.0, 1.0})
	{
		auto At = [&](double i, double h) { return Vec3{o.c.x + d.x * i * o.h + n.x * side * (timber::R + 0.02), h, o.c.z + d.z * i * o.h + n.z * side * (timber::R + 0.02)}; };
		out.push_back({At(-1, o.y0), At(-1, o.y1)});
		out.push_back({At(1, o.y0), At(1, o.y1)});
		out.push_back({At(-1, o.y1), At(1, o.y1)});
		out.push_back({At(-1, o.y0), At(1, o.y0)});
	}
	return out;
}
}
