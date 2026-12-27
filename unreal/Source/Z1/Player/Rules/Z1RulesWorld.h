// The player's view of the shared map rules (Core/Rules/Z1World, the port of shared/world.js), plus the one rule
// client/src/player.js adds on top: broken windows block walking, so they need a vault.
#pragma once
#include "Z1PlayerWorld.h"
#include "Z1World.h"
#include <cmath>

namespace z1::player
{
	class RulesWorld : public IWorld
	{
	public:
		explicit RulesWorld(World& inMap) : map(inMap) {}

		int NodeAt(double x, double z, double y) const override { return map.NodeAt(x, z, y); }
		int GroundCell(double x, double z) const override { return map.GroundCell(x, z); }
		int EdgeKind(int node, int dir) const override { return map.EdgeKind(node, dir); }
		int CellX(int node) const override { return map.CellX(node); }
		int CellZ(int node) const override { return map.CellZ(node); }
		double WorldX(int node) const override { return map.WorldX(node); }
		double WorldZ(int node) const override { return map.WorldZ(node); }
		int Neighbor(int node, int dir) const override { return map.Neighbor(node, dir); }
		double NodeY(int node, double x, double z) const override { return map.NodeY(node, x, z); }
		bool TimberOwns(int node, int dir) const override { return map.Timber && map.Timber->Owns(node, dir); }
		double GroundAt(int node, double x, double z, double y) const override { return map.GroundAt(node, x, z, y); }
		double HeightAt(double x, double z) const override { return map.HeightAt(x, z); }
		bool IsIndoor(int node) const override { return map.BOf[node] >= 0; }
		bool IsRamp(int node) const override { return map.Ramp[node] != 0; }
		bool IsWater(int node) const override { return (map.Flags[node] & Nf::WATER) != 0; }
		void Move(Body& body, double dx, double dz, double r, bool windowsShut) const override;
		double Raycast(const Vec3& a, const Vec3& b) const override { return map.Raycast(a.x, a.y, a.z, b.x, b.y, b.z); }
		bool DeckAt(double x, double y, double z, Deck& out) const override
		{
			const double cx = std::floor(x + MAP_HALF), cz = std::floor(z + MAP_HALF), m = PLAYER_R + .1;
			for (const RaisedDeck& d : map.Decks)
			{
				if (cx < d.Cx || cz < d.Cz || cx >= d.Cx + d.W || cz >= d.Cz + d.D) continue;
				if (!(y > d.FloorY - 1)) return false;
				out = { d.Id, d.Cx - MAP_HALF + m, d.Cx - MAP_HALF + d.W - m, d.Cz - MAP_HALF + m, d.Cz - MAP_HALF + d.D - m, d.FloorY };
				return true;
			}
			return false;
		}

	private:
		World& map;
	};
}
