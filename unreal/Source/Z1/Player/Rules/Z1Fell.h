// How a standing tree takes an axe and how it goes over: plain numbers, so they can be tested without Unreal.
// The server decides when it falls and which way; this is only what that looks like.
#pragma once

namespace z1::player
{
	constexpr double TRUNK_RADIUS = 0.28; // metres at axe height, for a tree of size 1

	/** degrees it already leans; left: 1 is a whole tree, 0 is cut through */
	double TreeLean(double left);
	/** degrees: the jolt of one blow dying away, worse the further it is cut. age: seconds since the blow */
	double TreeShudder(double age, double left);
	/** metres: how tall the mouth of the cut is */
	double NotchHeight(double left);
	/** did this blow take it past a point where the wood complains aloud */
	bool TreeCreaks(double before, double after);
	/** degrees from upright (90 is down), u: 0..1 of the fall, past 1 it bounces; from: the lean it had */
	double TreeFallAngle(double u, double from);
}
