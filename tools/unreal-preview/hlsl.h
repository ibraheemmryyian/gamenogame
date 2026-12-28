// Just enough HLSL for clang to compile the material code as C++ (vectors with swizzles, and the intrinsics it uses).
#pragma once
#include <cmath>
typedef float float2 __attribute__((ext_vector_type(2)));
typedef float float3 __attribute__((ext_vector_type(3)));
typedef float float4 __attribute__((ext_vector_type(4)));
inline float2 mk2(float x, float y) { float2 r; r.x = x; r.y = y; return r; }
inline float2 mk2(float x) { return mk2(x, x); }
inline float3 mk3(float x, float y, float z) { float3 r; r.x = x; r.y = y; r.z = z; return r; }
inline float3 mk3(float3 v) { return v; }
inline float3 mk3(float2 v, float z) { return mk3(v.x, v.y, z); }
inline float4 mk4(float3 v, float w) { float4 r; r.xyz = v; r.w = w; return r; }
#define float2(...) mk2(__VA_ARGS__)
#define float3(...) mk3(__VA_ARGS__)
#define float4(...) mk4(__VA_ARGS__)
namespace hl
{
#define Z1_EACH1(name, expr) \
	inline float name(float a) { return expr(a); } \
	inline float2 name(float2 a) { return mk2(expr(a.x), expr(a.y)); } \
	inline float3 name(float3 a) { return mk3(expr(a.x), expr(a.y), expr(a.z)); }
inline float frac1(float a) { return a - std::floor(a); }
inline float sat1(float a) { return a < 0 ? 0 : a > 1 ? 1 : a; }
Z1_EACH1(floor, std::floor)
Z1_EACH1(frac, frac1)
Z1_EACH1(abs, std::fabs)
Z1_EACH1(saturate, sat1)
inline float sin(float a) { return std::sin(a); }
inline float cos(float a) { return std::cos(a); }
inline float exp(float a) { return std::exp(a); }
inline float atan2(float a, float b) { return std::atan2(a, b); }
inline float fmod(float a, float b) { return std::fmod(a, b); }
inline float max(float a, float b) { return a > b ? a : b; }
inline float min(float a, float b) { return a < b ? a : b; }
inline float3 max(float3 a, float b) { return mk3(max(a.x, b), max(a.y, b), max(a.z, b)); }
inline float3 min(float3 a, float b) { return mk3(min(a.x, b), min(a.y, b), min(a.z, b)); }
inline float step(float e, float x) { return x >= e ? 1.f : 0.f; }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float3 lerp(float3 a, float3 b, float t) { return a + (b - a) * t; }
inline float smoothstep(float a, float b, float x) { const float t = sat1((x - a) / (b - a)); return t * t * (3 - 2 * t); }
inline float dot(float2 a, float2 b) { return a.x * b.x + a.y * b.y; }
inline float dot(float3 a, float3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float3 cross(float3 a, float3 b) { return mk3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
inline float length(float2 a) { return std::sqrt(dot(a, a)); }
inline float length(float3 a) { return std::sqrt(dot(a, a)); }
inline float2 normalize(float2 a) { return a / length(a); }
inline float3 normalize(float3 a) { return a / length(a); }
}
