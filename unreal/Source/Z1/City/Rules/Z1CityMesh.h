// Triangles for downtown, and the small tools that make them: boxes, tubes, swept mouldings and block letters.
// Plain C++. Shapes are built in metres in a "side frame": S to the right as seen from in front, Y up, O outwards.
// The result is in Unreal's axes and centimetres.
#pragma once
#include <cstdint>
#include <vector>

namespace z1::city
{
/** what a surface is made of: the material draws its pattern from this (UV1.x) */
enum class Skin : uint8_t
{
	Paint, Boards, Brick, Concrete, Ribbed, Stone, Stucco, Metal, Gravel, Cloth, Spandrel, Shutter, Leaf, RawWood, Paving, Rubber,
	Tile, Wallpaper, Checker, Floorboards, CeilTile, Clapboard, Shingle, Count
};

struct Rgb { float R, G, B; };

struct Vert
{
	float X, Y, Z;     // cm
	float Nx, Ny, Nz;
	float U, V;        // metres on the face
	float Kind, Gloss; // Skin, and 0 rough .. 1 shiny
	float R, G, B;     // linear tint
	float Grime;       // 0 clean .. 1 filthy
};

/** material slots of a mesh */
enum Slot : uint8_t { SlotWall = 0, SlotTrim = 1 };

struct Mesh
{
	std::vector<Vert> Verts;
	std::vector<int32_t> Tris;   // three per triangle, wound for Unreal
	std::vector<uint8_t> Slots;  // one per triangle
	int32_t Triangles() const { return static_cast<int32_t>(Slots.size()); }
	bool Empty() const { return Slots.empty(); }
};

struct V3 { double X, Y, Z; };

/** repeatable random numbers */
struct Dice
{
	uint32_t State;
	explicit Dice(uint32_t Seed) : State((Seed ^ 0x9E3779B9u) * 2654435761u | 1u) { Next(); }
	double Next()
	{
		State ^= State << 13;
		State ^= State >> 17;
		State ^= State << 5;
		return (State & 0xFFFFFFu) / static_cast<double>(0x1000000);
	}
	double Range(double A, double B) { return A + (B - A) * Next(); }
	int32_t Int(int32_t A, int32_t B) { return A + static_cast<int32_t>(Next() * (B - A + 1)); }
	bool Chance(double P) { return Next() < P; }
};
uint32_t Hash(uint32_t A, uint32_t B, uint32_t C = 0);

/** Where a side frame sits: origin plus the directions of S and O on the ground (game x, z), in metres. */
struct Frame
{
	double X = 0, Y = 0, Z = 0;
	double Sx = 0, Sz = -1, Ox = 1, Oz = 0;  // the default faces +X, as every prop does
	V3 At(double S, double Up, double O) const { return {X + Sx * S + Ox * O, Y + Up, Z + Sz * S + Oz * O}; }
	V3 Dir(double S, double Up, double O) const { return {Sx * S + Ox * O, Up, Sz * S + Oz * O}; }
};

/** box faces to leave out */
enum Faces : uint32_t { Front = 1, Back = 2, Left = 4, Right = 8, Top = 16, Bottom = 32, All = 63, NoBack = All & ~Back };

class Brush
{
public:
	Mesh M;
	Frame F;

	void Use(Skin K, Rgb Tint, double GrimeLow = 0.3, double GrimeHigh = -1.0, double Shine = 0.0);
	void To(Slot S) { Into = S; }
	/** four corners in order round the face; the normal is worked out and turned to face Out (a frame direction) */
	void Quad(V3 A, V3 B, V3 C, V3 D, V3 Out);
	void Tri(V3 A, V3 B, V3 C, V3 Out);
	/** a wall piece at depth O facing out, with the dirt going from GrimeLow at Y0 to GrimeHigh at Y1 */
	void Panel(double S0, double Y0, double S1, double Y1, double O);
	void PanelIn(double S0, double Y0, double S1, double Y1, double O);
	void Box(double S0, double Y0, double O0, double S1, double Y1, double O1, uint32_t Which = All);
	/** a box with its four front edges cut off, so they catch the light */
	void Bevel(double S0, double Y0, double O0, double S1, double Y1, double O1, double Cut, uint32_t Which = NoBack);
	/** a rod between two points of the frame */
	void Rod(V3 A, V3 B, double Radius, int32_t Sides = 6, bool Caps = false, double Radius2 = -1.0);
	/** a square bar between two points */
	void Bar(V3 A, V3 B, double Wide, double Deep);
	/** an upright cylinder or cone frustum */
	void Drum(double S, double O, double Y0, double Y1, double R0, double R1, int32_t Sides, bool TopCap = true);
	/** a moulding: outline points (O, Y) from bottom to top, pulled along S and closed at both ends */
	void Moulding(double S0, double S1, const std::vector<std::pair<double, double>>& Outline, bool Ends = true);
	/** an uneven lump lying on the ground */
	void Lump(double S, double O, double Y, double Rs, double Ro, double H, uint32_t Seed, int32_t Sides = 9);
	/** block letters: Height tall, Thick strokes, sticking out from O0 to O1. Returns the width used */
	double Text(const char* Words, double S, double Y, double O0, double O1, double Height, double Thick, bool Sides = true);
	static double TextWidth(const char* Words, double Height);

	Rgb Tint{0.5f, 0.5f, 0.5f};

private:
	int32_t Put(const V3& Local, const V3& Normal, double U, double V, double Dirt);
	void Wind(int32_t A, int32_t B, int32_t C);
	Skin K = Skin::Paint;
	double Lo = 0.3, Hi = 0.3, Shine = 0.0;
	Slot Into = SlotTrim;
};
}
