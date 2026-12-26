// What the player needs to know about the world, one for one with the calls client/src/player.js makes on
// shared/world.js. The world itself belongs to the world/server code; implement this over it.
#pragma once
#include "Z1Constants.h"
#include "Z1PlayerMath.h"

namespace z1::player
{
	/** the moving body that the world's collision updates (x, z and the nav node it is in) */
	struct Body
	{
		double x = 0, y = 0, z = 0;
		int node = 0;
		bool vaulting = false;
	};

	/** a raised deck the player stands on (a player-built tower): walking is clamped to it */
	struct Deck
	{
		int id = 0;                                   // 0 = none
		double minX = 0, maxX = 0, minZ = 0, maxZ = 0;  // already inset by the body radius
		double floorY = 0;
	};

	class IWorld
	{
	public:
		virtual ~IWorld() = default;

		virtual int NodeAt(double x, double z, double y) const = 0;
		virtual int GroundCell(double x, double z) const = 0;
		/** EDGE value on side dir (0 = -z, 1 = +x, 2 = +z, 3 = -x) */
		virtual int EdgeKind(int node, int dir) const = 0;
		virtual double WorldX(int node) const = 0;
		virtual double WorldZ(int node) const = 0;
		virtual int CellX(int node) const = 0;
		virtual int CellZ(int node) const = 0;
		virtual int Neighbor(int node, int dir) const = 0;
		/** floor height of this node at world x, z */
		virtual double NodeY(int node, double x, double z) const = 0;
		/** true where freeform timber owns this edge (it is then only tested by its real shape, in Raycast) */
		virtual bool TimberOwns(int /*node*/, int /*dir*/) const { return false; }
		/** what feet at height y stand on inside this node */
		virtual double GroundAt(int node, double x, double z, double y) const = 0;
		virtual double HeightAt(double x, double z) const = 0;
		virtual bool IsIndoor(int node) const = 0;
		virtual bool IsRamp(int node) const = 0;
		virtual bool IsWater(int node) const = 0;
		/** world.move: slide a circle of radius r. While windowsShut, broken windows block (they need a vault). */
		virtual void Move(Body& body, double dx, double dz, double r, bool windowsShut) const = 0;
		/** fraction 0..1 of the segment that is clear */
		virtual double Raycast(const Vec3& a, const Vec3& b) const = 0;
		/** the deck under someone at (x, y, z), if any */
		virtual bool DeckAt(double /*x*/, double /*y*/, double /*z*/, Deck& /*out*/) const { return false; }
	};
}
