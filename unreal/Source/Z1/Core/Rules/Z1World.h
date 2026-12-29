// The map's walkable grid and the queries on it: a port of shared/world.js, which the server collides with. Plain C++.
// Data comes from unreal/Content/Data/world (tools/unreal-export.mjs). Coordinates are the game's (metres, +y up).
// Node ids: 0..MAP_N*MAP_N-1 are ground cells (z*MAP_N+x); upper storeys are appended per building.
#pragma once
#include "Z1Constants.h"
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace z1
{
struct Building
{
	int32_t Id = 0;
	std::string Type;
	int32_t Cx = 0, Cz = 0;  // min corner, cell indices
	int32_t W = 0, D = 0, Floors = 1, Face = 0;
	uint32_t Seed = 0;
	std::string Site;        // which place it belongs to: city, suburb, or a site's id (shared/worldgen.js, shared/places.js)
	double BaseY = 0;
	int32_t NodeBase = 0;
	bool OwnShell = false;  // the City folder draws the outside; World draws only the rooms
	bool OwnStairs = false; // the City folder draws the stairs and railings
};

struct Tree
{
	int32_t Id = 0;
	uint8_t Kind = 0;  // 0 pine, 1 fir, 2 broadleaf, 3 dead
	double X = 0, Y = 0, Z = 0, S = 1, Rot = 0;
	bool Felled = false;
};

/** what World::Move pushes around */
struct Mover
{
	double X = 0, Z = 0;
	int32_t Node = 0;
	double Y = 0;
	bool HasY = false;   // set true when Y is meaningful (needed for timber)
	bool Vault = false;  // climbing through a window: timber does not push
	bool IsActor = false;
};

/** a player-built tower's deck: feet above FloorY-1 inside its footprint stand on it (client/src/player.js) */
struct RaisedDeck
{
	int32_t Id = 0;
	int32_t Cx = 0, Cz = 0, W = 0, D = 0;  // footprint, cells
	double FloorY = 0;
};

/** player-built timber (shared/timber.js). The building code implements this and sets World::Timber. */
class TimberHook
{
public:
	virtual ~TimberHook() = default;
	/** highest piece top at x,z that is at or below Max, else a very low number */
	virtual double Surface(double X, double Z, double Max) { return -1e300; }
	virtual void Push(Mover& E, double R, double Y, bool Lenient) {}
	virtual bool Owns(int32_t Node, int32_t Dir) const { return false; }
	/** true and the edge kind underneath when timber replaced the map's edge */
	virtual bool Original(int32_t Node, int32_t Dir, uint8_t& Kind) const { return false; }
	/** true and the fraction along the segment when a piece is hit */
	virtual bool Hit(double X0, double Y0, double Z0, double X1, double Y1, double Z1, double& F) { return false; }
};

class World
{
public:
	uint32_t Seed = 0;
	std::vector<float> Height;            // TN*TN
	std::vector<Tree> Trees;
	std::vector<Building> Buildings;      // index == Building::Id
	std::unordered_map<int32_t, int32_t> Links;   // node*4+dir -> node
	std::unordered_map<int32_t, int32_t> TreeAt;  // ground cell -> tree id
	int32_t NodeCount = 0;
	std::vector<uint8_t> Edges, Flags, Ramp, RampStep;
	std::vector<int16_t> BOf;             // building index per node, -1 outdoors
	TimberHook* Timber = nullptr;
	std::vector<RaisedDeck> Decks;        // filled by the building code

	bool OwnFences = false;               // the City folder draws the fences
	/** the cells (Lo to Hi, Hi left out) whose kerbs and street furniture the City folder draws; empty until it says so */
	int32_t DressedLo[2] = {0, 0}, DressedHi[2] = {0, 0};
	bool Dressed(double Cx, double Cz) const { return Cx >= DressedLo[0] && Cz >= DressedLo[1] && Cx < DressedHi[0] && Cz < DressedHi[1]; }

	/** Raw = the unzipped nav.bin: edges u8x4, flags, ramp, rampStep, bOf i16, back to back. Set NodeCount first. */
	bool LoadNav(const uint8_t* Raw, size_t Len);
	/** fill TreeAt from Trees; call after loading */
	void IndexTrees();
	/** put doors, windows, structures and trees back to how the map was generated (before applying a welcome) */
	void Reset();
	bool Loaded() const { return NodeCount > 0 && !Edges.empty() && !Height.empty(); }

	double CellHeight(double X, double Z) const;  // cell space
	double HeightAt(double X, double Z) const { return CellHeight(X + MAP_HALF, Z + MAP_HALF); }
	int32_t BNode(const Building& B, int32_t F, int32_t X, int32_t Z) const { return F == 0 ? (B.Cz + Z) * MAP_N + B.Cx + X : B.NodeBase + (F - 1) * B.W * B.D + Z * B.W + X; }
	int32_t GroundCell(double X, double Z) const;
	int32_t FloorOf(int32_t N) const;
	int32_t CellX(int32_t N) const;
	int32_t CellZ(int32_t N) const;
	double WorldX(int32_t N) const { return CellX(N) + 0.5 - MAP_HALF; }
	double WorldZ(int32_t N) const { return CellZ(N) + 0.5 - MAP_HALF; }
	double NodeY(int32_t N, double X, double Z) const;
	double GroundAt(int32_t N, double X, double Z, double Y) const;
	int32_t NodeAt(double X, double Z, double Y = -1e9) const;
	int32_t Neighbor(int32_t N, int32_t Dir) const;  // -1 = none
	uint8_t EdgeKind(int32_t N, int32_t Dir) const { return Edges[N * 4 + Dir]; }
	static bool Passable(uint8_t Kind) { return Kind == Edge::OPEN || Kind == Edge::DOORWAY || Kind == Edge::DOOR_OPEN || Kind == Edge::WINDOW_BROKEN; }
	void SetEdge(int32_t N, int32_t Dir, uint8_t Kind);
	bool CanPass(int32_t N, int32_t Dir) const;
	bool FellTree(int32_t Id);
	/** slide a circle of radius R by (Dx,Dz); changes X, Z and Node. Height is the caller's job (GroundAt). */
	void Move(Mover& E, double Dx, double Dz, double R = PLAYER_R) const;
	/** 3D line test against walls, floors, terrain and timber: fraction travelled in [0,1], 1 = clear */
	double Raycast(double X0, double Y0, double Z0, double X1, double Y1, double Z1) const;

private:
	std::vector<uint8_t> EdgesAtStart, FlagsAtStart;
	void Resolve(Mover& E, double R) const;
	bool Open(int32_t N, int32_t Dir) const;
	uint8_t BaseKind(int32_t N, int32_t Dir) const;
	int32_t NodeAtAir(int32_t Cx, int32_t Cz, double Y) const;
	bool SeeEdge(int32_t N, int32_t Dir, double Y) const;
	double RaycastMap(double X0, double Y0, double Z0, double X1, double Y1, double Z1) const;
};
}
