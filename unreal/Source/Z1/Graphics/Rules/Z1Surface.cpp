#include "Z1Surface.h"
#include <cstring>

namespace z1::look
{
const Photo* PhotoFor(const char* Slot)
{
	static const Photo All[] = {
		{"M_ground_grass", "Ground037", 400}, {"M_ground_dirt", "Ground048", 400}, {"M_ground_asphalt", "Asphalt025C", 400},
		{"M_ground_pavement", "PavingStones092", 300}, {"M_ground_rock", "Rocks012", 400},
		{"M_wall_cabin", "Planks023C", 250}, {"M_wall_barn", "Planks023C", 300}, {"M_wall_hardware", "Planks023C", 300},
		{"M_wall_apartment", "Bricks059", 250}, {"M_wall_police", "Bricks059", 250}, {"M_wall_store", "Bricks059", 250},
		{"M_wall_house", "Plaster001", 300}, {"M_wall_hospital", "PaintedPlaster001", 300}, {"M_wall_gas", "PaintedPlaster001", 300},
		{"M_wall_office", "Concrete034", 320}, {"M_wall_tower", "Concrete049", 320}, {"M_wall_highrise", "Concrete049", 320},
		{"M_wall_warehouse", "CorrugatedSteel005", 250}, {"M_wall_barracks", "CorrugatedSteel005", 250},
		{"M_floor", "WoodFloor040", 250}, {"M_door", "Wood023", 150},
	};
	for (const Photo& P : All)
	{
		if (Slot && std::strcmp(P.Slot, Slot) == 0) return &P;
	}
	return nullptr;
}

Surface Classify(Shape S, float R, float G, float B)
{
	switch (S)
	{
	case Shape::Ground:
		// World/Z1Terrain.cpp GroundColor
		if (R < 0.04f && G < 0.04f) return Surface::Asphalt;
		if (G > R * 1.4f && G > B * 2.0f) return Surface::Grass;
		if (R > 0.2f && G > 0.15f) return Surface::Sand;
		if (R > G * 1.3f) return Surface::Dirt;
		if (R > 0.145f) return Surface::Pavement;
		return Surface::Rock;
	case Shape::Plane:
		return B > R * 2.0f ? Surface::Water : Surface::None;
	case Shape::Cone:
		return G > R * 1.5f ? Surface::Needles : Surface::None;
	case Shape::Sphere:
		if (G > R * 1.5f && G > B * 1.5f) return Surface::Leaves;
		if (R < 0.03f && G < 0.03f) return Surface::Paint;  // bin bags
		return Surface::Stone;
	case Shape::Cylinder:
		if (R > B * 2.5f && R < 0.1f) return Surface::Bark;
		if (R > G * 4.0f) return Surface::Paint;  // hydrants
		return Surface::Metal;
	case Shape::Cube:
		if (B > R * 2.0f && R < 0.1f) return Surface::Glass;
		if (R < 0.11f && R > G * 1.6f) return Surface::Trim;  // doors, roofs, rails
		if (R < 0.14f * 1.2f && G < R * 0.7f) return Surface::WallWood;  // cabins and barns
		if (R >= 0.1f && R < 0.17f && G < R * 0.7f) return Surface::WallWood;  // fences
		if (G < R * 0.76f) return Surface::WallBrick;
		if (R > 0.09f && R < 0.15f && G < R * 0.95f && B < R * 0.9f) return Surface::Floor;
		if (G < R * 0.9f && B < R * 0.75f) return Surface::WallPlaster;
		return Surface::WallConcrete;
	}
	return Surface::None;
}

const char* SlotName(Surface S)
{
	switch (S)
	{
	case Surface::Grass:        return "M_ground_grass";
	case Surface::Rock:         return "M_ground_rock";
	case Surface::Sand:         return "M_ground_sand";
	case Surface::Asphalt:      return "M_ground_asphalt";
	case Surface::Dirt:         return "M_ground_dirt";
	case Surface::Pavement:     return "M_ground_pavement";
	case Surface::WallWood:     return "M_wall_cabin";
	case Surface::WallBrick:    return "M_wall_apartment";
	case Surface::WallPlaster:  return "M_wall_house";
	case Surface::WallConcrete: return "M_wall_office";
	case Surface::Floor:        return "M_floor";
	case Surface::Trim:         return "M_door";
	case Surface::Glass:        return "M_glass";
	default:                    return "";
	}
}

const char* SlotCategory(Surface S)
{
	if (S >= Surface::Grass && S <= Surface::Pavement) return "Ground";
	if (S >= Surface::WallWood && S <= Surface::Glass) return "Buildings";
	return "";
}
}
