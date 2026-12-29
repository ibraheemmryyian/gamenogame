#include "Z1Budget.h"

namespace z1::budget
{
Extras For(int Level)
{
	static const Extras All[4] = {{4, 2, 0, 0, 2}, {8, 3, 60, 0, 3}, {14, 4, 140, 1, 5}, {24, 6, 300, 3, 8}};
	return All[Level < 0 ? 0 : (Level > 3 ? 3 : Level)];
}

double Governor::Step(double Seconds, double Asked)
{
	if (Asked < LOWEST_SCALE) return Now = Asked;  // the player chose less than the governor would ever go to
	if (Now <= 0.0 || Now > Asked) Now = Asked;
	// a hitch (loading, a window drag) says nothing about what the picture costs
	if (Seconds <= 0.0 || Seconds > 0.25) return Now;
	Smooth += (Seconds - Smooth) * (Seconds * 2.0 < 1.0 ? Seconds * 2.0 : 1.0);
	const bool bSlow = Smooth > TARGET * 1.12, bFast = Smooth < TARGET * 1.03;
	Slow = bSlow ? Slow + Seconds : 0.0;
	Fast = bFast && Now < Asked ? Fast + Seconds : 0.0;
	// quick to give way, slow to take back, so it does not swing to and fro
	if (Slow > 2.0)
	{
		Slow = 0.0;
		Now = Now - 0.05 < LOWEST_SCALE ? LOWEST_SCALE : Now - 0.05;
	}
	if (Fast > 8.0)
	{
		Fast = 0.0;
		Now = Now + 0.03 > Asked ? Asked : Now + 0.03;
	}
	return Now;
}
}
