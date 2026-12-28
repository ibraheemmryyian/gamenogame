// How the wild shapes are made: smooth bodies from blended blobs, tubes, plates and bevelled boxes. Plain C++, only for
// this folder's Z1WildModels.cpp and Z1WildScenes.cpp.
#pragma once
#include "Z1WildModels.h"

#include <functional>

namespace z1::wild::shape
{
inline V3 Add(const V3& A, const V3& B) { return {A.X + B.X, A.Y + B.Y, A.Z + B.Z}; }
inline V3 Sub(const V3& A, const V3& B) { return {A.X - B.X, A.Y - B.Y, A.Z - B.Z}; }
inline V3 Mul(const V3& A, double S) { return {A.X * S, A.Y * S, A.Z * S}; }
inline double Dot(const V3& A, const V3& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
inline V3 Cross(const V3& A, const V3& B) { return {A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X}; }
double Len(const V3& A);
V3 Unit(const V3& A);

struct Paint { double R = 0.5, G = 0.5, B = 0.5, Rough = 0.9; };
Paint Mix(const Paint& A, const Paint& B, double T);
double Smooth(double A, double B, double X);
/** smooth noise 0..1 */
double Noise(const V3& P);
/** the colour at a point with its normal */
using Painter = std::function<Paint(const V3&, const V3&)>;
Painter Plain(const Paint& C, double Mottle = 0.12, double Grain = 0.25);

/** a cone with round ends; the body is all of them melted together */
struct Blob { V3 A, B; double Ra, Rb; };
/** Flat > 1 squeezes the whole from the sides. Cell is the size of the triangles, Melt how softly blobs join */
void Melt(Mesh& M, const std::vector<Blob>& Blobs, double Flat, double Cell, double MeltBy, const Painter& Look, const V3& Origin = {});
struct Ring { V3 At; double Rx, Ry; };
/** a skin over rings along a path: legs, ears, tails, poles. Rx is measured fore and aft (or up), Ry sideways */
void Tube(Mesh& M, const std::vector<Ring>& Rings, int32_t Sides, const Painter& Look, const V3& Origin = {});
/** a box with cut edges, turned by degrees: Yaw about z, then Pitch (nose up), then Roll */
void Box(Mesh& M, const V3& Centre, const V3& Size, const Painter& Look, double Yaw = 0, double Pitch = 0, double Roll = 0, double Bevel = 0.8);
/** a thin sheet seen from both sides. Grid rows of points, all the same length */
void Sheet(Mesh& M, const std::vector<std::vector<V3>>& Grid, const Painter& Look);
void Append(Mesh& To, const Mesh& From, const V3& At, double Yaw = 0, double Scale = 1);
}
