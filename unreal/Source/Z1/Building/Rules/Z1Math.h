// Small maths that behaves like the JavaScript in shared/, so both sides land on the same numbers. Plain C++, no engine types.
#pragma once
#include <algorithm>
#include <cmath>

namespace z1
{
/** metres, +y up, the map centred on 0, the same axes as the server */
struct Vec3
{
	double x = 0, y = 0, z = 0;
	double operator[](int i) const { return i == 0 ? x : i == 1 ? y : z; }
	bool operator==(const Vec3& o) const { return x == o.x && y == o.y && z == o.z; }
};

/** Math.hypot as V8 computes it */
inline double Hypot3(double a, double b, double c)
{
	const double v[3] = {std::fabs(a), std::fabs(b), std::fabs(c)};
	double m = 0;
	for (double q : v) m = q > m ? q : m;
	if (m == 0) return 0;
	double sum = 0, comp = 0;
	for (double q : v)
	{
		const double n = q / m, s = n * n - comp, pre = sum + s;
		comp = (pre - sum) - s;
		sum = pre;
	}
	return std::sqrt(sum) * m;
}
inline double Hypot(double a, double b) { return Hypot3(a, b, 0); }
inline double Hypot(const Vec3& a) { return Hypot3(a.x, a.y, a.z); }

/** Math.round: halves go up, also below zero */
inline double JsRound(double v) { const double f = std::floor(v); return v - f >= 0.5 ? f + 1 : f; }
inline double R3(double v) { return JsRound(v * 1000) / 1000; }
inline Vec3 R3(const Vec3& a) { return {R3(a.x), R3(a.y), R3(a.z)}; }
inline int FloorInt(double v) { return static_cast<int>(std::floor(v)); }
inline double Clamp(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
inline int ClampInt(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
inline double Sign(double v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }

inline Vec3 Add(const Vec3& a, const Vec3& b, double k = 1) { return {a.x + b.x * k, a.y + b.y * k, a.z + b.z * k}; }
inline Vec3 Sub(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 Scale(const Vec3& a, double k) { return {a.x * k, a.y * k, a.z * k}; }
inline double Dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 Cross(const Vec3& a, const Vec3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline Vec3 Norm(const Vec3& a) { double l = Hypot(a); if (l == 0) l = 1; return {a.x / l, a.y / l, a.z / l}; }
inline Vec3 Mix(const Vec3& a, const Vec3& b, double t) { return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t}; }
}
