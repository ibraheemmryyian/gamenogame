// Blueprint building on the client: snapping the ghost, saying why not, what a finished structure does to
// the map for prediction, and the words of the use prompt. A port of client/src/build.js, of structAction in
// client/src/player.js, and of the material order in server/game/structs.js. The server decides.
#pragma once
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
#include "Z1Buildables.h"
#include "../../Core/Rules/Z1World.h"
#include "Z1Math.h"

namespace z1
{
namespace build
{
constexpr double BuildReach = 6;

/** a structure as the server describes it (message `struct`) */
struct Struct
{
	int id = 0;
	std::string def;
	int x = 0, z = 0, node = -1, rot = 0;
	double y = 0, hp = 0, fuel = 0;
	int done = 0, need = 0, stock = 0, queue = 0, logs = 0;
	bool on = false, open = false;
	int owner = 0;
	bool Built() const { return done >= need; }
};
using Structs = std::vector<Struct>;

struct Footing { std::vector<std::pair<int, int>> edges; std::vector<int> cells; };
/** nodes and edges a structure occupies, on whichever storey it is. False = part of it has no floor */
bool Placed(const Buildable& def, const World& w, int x, int z, int node, int rot, Footing& out);
/** wall runs across the view: which edge direction faces away from a player looking along yaw */
int RotFromYaw(double yaw);

struct Spot { int x = 0, z = 0, node = 0, rot = 0; };
/** snap a point (world metres) to cells or edges; empty when nothing fits (openings) */
std::optional<Spot> Snap(const Buildable& def, const World& w, double px, double pz, int rot, int playerNode);
struct Builder { double x = 0, z = 0, yaw = 0; int node = 0; };
/** null when the blueprint fits, else a short reason to show the player */
const char* WhyNot(const Buildable& def, const World& w, const Structs& structs, const std::optional<Spot>& p, const Builder* player);

struct Ghost { Spot at; const char* why = nullptr; };
/** the ghost for what you aim at (world metres); turn = quarter turns added by the player */
std::optional<Ghost> Aim(const Buildable& def, const World& w, const Structs& structs, double aimX, double aimZ, int turn, const Builder& player);

struct Centre { double x = 0, y = 0, z = 0; };
Centre CentreOf(const Struct& s, const World& w);

/** which material the next hammer blow takes; null when you carry none of what is still missing */
const char* NextMaterial(const Buildable& def, const std::vector<std::pair<std::string, int>>& got, const std::vector<std::pair<std::string, int>>& carried);

struct CostLine { std::string id, name; int need = 0, have = 0; bool ok = false; };
std::vector<CostLine> CostLines(const Buildable& def, const std::vector<std::pair<std::string, int>>& carried);
/** how loud a buildable is: while hammering, and forever after */
struct BuildNoise { int blows = 0; const char* running = nullptr; };
BuildNoise NoiseOf(const Buildable& def);

/** metres a noise carries (shared/noise.js) for the kinds building uses */
int NoiseRadius(const std::string& kind);

struct Action { std::string name, verb, detail, act; double repeat = 0; };
/** what the use prompt says on a structure. verb empty = nothing to press */
Action StructAction(const Struct& s, const Buildable& def, bool standingOnIt);

/**
 * Layers finished structures over the map for prediction: walls close edges, blocking things block cells.
 * Feed it `struct`, `structGone` and `edge` messages.
 */
class StructLayer
{
public:
	explicit StructLayer(World& w) : World_(w) { World_.Decks.clear(); }
	void Set(const Struct& s);
	void Remove(int id);
	/** a door or window changed underneath: remembered when a structure covers it */
	void SetEdge(int node, int dir, int kind);
	void UnderEdge(int node, int dir, int kind);
	const Structs& All() const { return Structs_; }
	/** is this edge closed by a finished structure? */
	bool Covered(int node, int dir) const { return Over_.count(Key(node, dir)) != 0; }
	/** something else wrote to a covered edge: put the structure back */
	void Recover(int node, int dir);
	const Struct* Find(int id) const;

private:
	long long Key(int node, int dir) const;
	void ListDecks();
	void Undo(int id);
	struct Over { int id, base, node, dir; };
	struct Cell { int id; bool was; };
	World& World_;
	Structs Structs_;
	std::unordered_map<long long, Over> Over_;
	std::unordered_map<int, Cell> Cells_;
};
}
}
