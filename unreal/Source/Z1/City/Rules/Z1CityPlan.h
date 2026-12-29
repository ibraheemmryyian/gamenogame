// What stands downtown and how each building is dressed: read from the server's own map, so openings, doors and
// storeys are exactly where it collides. Plain C++.
#pragma once
#include <string>
#include <vector>
#include "Z1CityMesh.h"
#include "Z1World.h"

namespace z1::city
{
/** how the front of a building is put together */
enum class Facade : uint8_t { Punched, Curtain, Bands, Grid, Shop, Shed };

/** what is laid over a pitched roof's space */
enum class Cap : uint8_t { Gable, Barrel, Sawtooth };

struct Finish { Skin Kind; Rgb Tint; };

struct Style
{
	Facade How = Facade::Punched;
	Finish Wall{Skin::Brick, {0.2f, 0.08f, 0.05f}};
	Finish Base{Skin::Stone, {0.2f, 0.19f, 0.17f}};
	Finish Trim{Skin::Stone, {0.3f, 0.28f, 0.24f}};
	Rgb Frame{0.05f, 0.055f, 0.05f};
	Rgb Accent{0.2f, 0.03f, 0.02f};
	double Stand = 0.16;       // how far the outside face stands off the server's wall line
	double Glass = -0.05;      // where the panes sit
	double Parapet = 0.9;
	double Pitch = 0.0;        // a pitched roof's slope, as shared/timber-world.js has it
	bool Cornice = false, Belt = false, Lintels = false, Sash = false;
	int32_t Piers = 0;         // a pier every so many metres
	int32_t StoneFloors = 0;   // storeys faced in Base
	const char* Sign = nullptr;
	bool bArches = false;      // round-headed windows
	bool bSurrounds = false;   // a painted frame round every window
	bool bShutters = false;    // louvred shutters beside them
	bool bQuoins = false;      // dressed corner stones
	bool bStepped = false;     // a parapet that steps up in the middle, with piers through it
	bool bBalconies = false;   // stacks of them between the piers
	bool bBusiness = false;    // offices let to small firms along the pavement, each with its board
	double Mansard = 0.0;      // height of a slated top storey over the last one
	Finish Cover{Skin::Ribbed, {0.17f, 0.165f, 0.155f}};  // what a pitched roof is laid with
	int32_t Shopfront = 0;     // which of the four kinds
	Cap Over = Cap::Gable;
	const char* Painted = nullptr;   // big letters on the walls of a shed
	const char* RoofSign = nullptr;  // standing letters along the front of a flat roof
	bool bGallery = false;     // a walkway along the upper rooms, as motels have
	bool bBigDoors = false;    // a hangar's sliding leaves either side of the way in
};

constexpr double MansardIn = 1.35;  // how far its deck stands in from the wall

/** one building, with the kinds of its outer edges as the map was generated */
struct Plan
{
	int32_t Id = 0, W = 0, D = 0, Floors = 1, Face = 0;
	uint32_t Seed = 0;
	int32_t Rank = 0;                  // how many of its type come before it, so that looks and names go round
	std::string Type, Site;
	int32_t SiteRank = 0;              // the same, counted at its own place
	double X0 = 0, Z0 = 0, BaseY = 0;  // game position of the min corner
	double Drop = 0.2;                 // how far the ground falls below the floor round the walls
	Style Look;
	std::vector<uint8_t> Kinds[4];     // per side: Floors * Len(side)
	std::vector<float> Ground[4];      // per side and metre: the ground just outside, from the ground floor

	int32_t Len(int32_t Way) const { return Way & 1 ? D : W; }
	double Top() const { return Floors * FLOOR_H; }
	double Deck() const { return Top() + Look.Mansard + 0.03; }  // the flat of the roof
	uint8_t Kind(int32_t Way, int32_t Floor, int32_t S) const
	{
		return S < 0 || S >= Len(Way) || Floor < 0 || Floor >= Floors ? static_cast<uint8_t>(Edge::WALL) : Kinds[Way][Floor * Len(Way) + S];
	}
	double GroundAt(int32_t Way, double S) const
	{
		const int32_t N = Len(Way), I = S < 0 ? 0 : S >= N ? N - 1 : static_cast<int32_t>(S);
		return Ground[Way].empty() ? -0.12 : Ground[Way][I];
	}
	/** sides are the server's directions: 0 -z, 1 +x, 2 +z, 3 -x. S runs to the right as seen from outside */
	Frame Side(int32_t Way) const;
	/** the cell inside side Way at S */
	void Cell(int32_t Way, int32_t S, int32_t& X, int32_t& Z) const;
};

inline bool IsWindow(uint8_t K) { return K == Edge::WINDOW || K == Edge::WINDOW_BROKEN; }
inline bool IsDoor(uint8_t K) { return K == Edge::DOOR || K == Edge::DOOR_OPEN || K == Edge::DOORWAY; }

/** building types this folder draws the outside of */
bool Draws(const std::string& Type);
Plan Survey(const World& Map, const Building& B);

/** the outside walls, roof edge and signs, round the building's own min corner. Lod 0 near, 1 middle, 2 far */
Mesh Shell(const Plan& P, int32_t Lod);
}
