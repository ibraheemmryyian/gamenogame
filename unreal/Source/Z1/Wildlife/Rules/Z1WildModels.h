// The shapes of the wild things, made in code: animals in seven moving parts, birds in three, and what people left
// behind. Bodies are smooth blends of muscles (a distance field turned into triangles), not boxes. Plain C++.
// Unreal local space: centimetres, z up, facing +x. Our own work, free to use (CC0).
#pragma once
#include <cstdint>
#include <vector>

namespace z1::wild
{
struct Vert
{
	float X, Y, Z;
	float Nx, Ny, Nz;
	float U, V;
	float R, G, B;   // linear colour
	float Rough;     // 0..1; above 1 it glows by the rest
};
struct Mesh
{
	std::vector<Vert> Verts;
	std::vector<int32_t> Tris;    // three per triangle, wound for Unreal
	int32_t Triangles() const { return static_cast<int32_t>(Tris.size() / 3); }
};

/** the order of ANIMALS and FLOCKS in shared/wildlife.js */
enum class Beast : uint8_t { Deer, Boar, Rabbit, Fox, Dog, Rat, Count };
enum class Bird : uint8_t { Starling, Crow, Pigeon, Duck, Count };

enum class Part : uint8_t { Body, Head, Tail, ForeUpper, ForeLower, HindUpper, HindLower, Count };
constexpr int32_t PART_COUNT = static_cast<int32_t>(Part::Count);

struct V3 { double X = 0, Y = 0, Z = 0; };

/** where a species' joints are, in cm from the ground under its middle. Legs: the left one; the right is at -Y */
struct Frame
{
	V3 Neck, Tail, Shoulder, Knee, Hip, Hock;
	double Stand = 0;        // height of the middle of the body
	double Side = 0;         // half the body's width: how high it lies when dead
	double Hoof = 0;         // length of the leg below the shoulder
	double WalkStride = 60, RunStride = 200;
	double TailLong = 10, TailDrop = 0.5;    // and how steeply it hangs, radians
};
const Frame& FrameOf(Beast Kind);

constexpr int32_t VARIANTS = 2;
constexpr int32_t LODS = 3;
/** one part about its own joint (the body about the ground under it). Variant 0 or 1: antlers, or another coat. Lod 0..2 */
Mesh BeastPart(Beast Kind, Part What, int32_t Variant, int32_t Lod);

enum class BirdPart : uint8_t { Body, LeftWing, RightWing, Folded, Count };
/** wings are about the shoulder and lie flat; Folded is a whole bird at rest */
Mesh BirdShape(Bird Kind, BirdPart What, int32_t Lod);
/** where the left wing joins, in cm */
V3 WingJoint(Bird Kind);

/** in the order of SCENES in shared/wildlife.js */
enum class Scene : uint8_t { Camp, Stand, Graves, Roadblock, Hunter, Triage, Count };
/** a whole scene about the middle of it, on flat ground */
Mesh SceneShape(Scene Kind);
/** a dried pool or splash, a metre across, lying flat */
Mesh BloodShape(int32_t Variant);
/** a few footprints going the way of +X, pressed into soft ground */
enum class Print : uint8_t { Hoof, Paw, Boot, Count };
Mesh PrintShape(Print Kind);
/** a firefly, a butterfly's wing, a fly */
enum class Mote : uint8_t { Firefly, Butterfly, Fly, Count };
Mesh MoteShape(Mote Kind);
}
