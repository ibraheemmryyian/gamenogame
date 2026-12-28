// What each piece of the placeholder world is made of, told from its shape and flat colour, so real materials can
// replace the flat ones without the world code knowing. Plain C++. Slot names are those of docs/unreal/ASSETS.md.
#pragma once
#include <cstdint>

namespace z1::look
{
enum class Shape : uint8_t { Ground, Cube, Cylinder, Cone, Sphere, Plane };
enum class Surface : uint8_t
{
	None,  // leave it as it is
	Grass, Rock, Sand, Asphalt, Dirt, Pavement,
	WallWood, WallBrick, WallPlaster, WallConcrete, Floor, Trim, Glass,
	Water, Bark, Needles, Leaves, Stone, Metal, Paint, Count
};

Surface Classify(Shape S, float R, float G, float B);
/** the material slot a pack can fill, under Z1/Art/<Category>/; empty when there is none */
const char* SlotName(Surface S);
const char* SlotCategory(Surface S);

/** the photo textures (ambientCG, CC0) that unreal/Tools/import_art.py brings in for a slot; its tables, repeated */
struct Photo
{
	const char* Slot;
	const char* Asset;
	int TileCm;  // how far one copy of the texture reaches
};
/** null when the slot has no photo set */
const Photo* PhotoFor(const char* Slot);
}
