#include "Z1RulesWorld.h"
#include <vector>

namespace z1::player
{
	void RulesWorld::Move(Body& body, double dx, double dz, double r, bool windowsShut) const
	{
		// as Player._walk does: shut the broken windows around the body for this one move, then put them back
		std::vector<size_t> shut;
		if (windowsShut)
		{
			const int n = body.node;
			auto scan = [this, &shut](int node)
			{
				if (node < 0) return;
				for (int d = 0; d < 4; d++)
				{
					const size_t at = static_cast<size_t>(node) * 4 + d;
					if (map.Edges[at] == Edge::WINDOW_BROKEN) { map.Edges[at] = Edge::WINDOW; shut.push_back(at); }
				}
			};
			scan(n);
			for (int d = 0; d < 4; d++) scan(map.Neighbor(n, d));
		}
		Mover e;
		e.X = body.x; e.Z = body.z; e.Node = body.node; e.Y = body.y; e.HasY = true; e.Vault = body.vaulting;
		map.Move(e, dx, dz, r);
		body.x = e.X; body.z = e.Z; body.node = e.Node;
		for (const size_t at : shut) map.Edges[at] = Edge::WINDOW_BROKEN;
	}
}
