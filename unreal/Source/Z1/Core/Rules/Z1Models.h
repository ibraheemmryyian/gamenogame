// Our own placeholder models, as triangles: trees, bushes, ferns, rocks, people and car bodies. Plain C++.
// Unreal local space: centimetres, z up, facing +x. Free to use (CC0).
#pragma once
#include <cstdint>
#include <vector>

namespace z1::models
{
struct Vertex
{
	float X, Y, Z;     // position
	float Nx, Ny, Nz;  // normal
	float U, V;        // V is how much a leaf sways and lightens, 0..1
	float Shade;       // 0..1 brightness
};

struct Mesh
{
	std::vector<Vertex> Verts;
	std::vector<int32_t> Tris;    // three per triangle
	std::vector<uint8_t> Slots;   // material slot, one per triangle
	int32_t Triangles() const { return static_cast<int32_t>(Slots.size()); }
};

enum class TreeKind : uint8_t { Pine, Fir, Broadleaf, Dead };

/** trees are full size (pine 15 m, fir 16.5, broadleaf 12, dead 9). Slot 0 bark, slot 1 leaves. Lod 0..2 */
Mesh Tree(TreeKind Kind, int32_t Variant, int32_t Lod);
Mesh Bush(int32_t Variant);
Mesh Fern(int32_t Variant);
Mesh Rock(int32_t Variant);

// Everything below fills the cube from -50 to 50, so it drops into the transforms the plain shapes had.
enum class Figure : uint8_t { Whole, Upper, Lower };
/** a person from the feet to the neck, facing +x, arms at the sides */
Mesh Person(Figure Part);
/** a person with a head, lying along +x */
Mesh Lying();
/** a tapered sleeve along z */
Mesh Arm();
Mesh Hair();
/** a box with its edges cut off */
Mesh SoftBox();
/** the lower half of a car, and the cabin with sloped windows, both facing +x */
Mesh CarBody();
Mesh CarCab();
}
