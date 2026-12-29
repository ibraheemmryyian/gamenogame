// A standing tree under the axe (Player/Rules/Z1Fell): it leans as it is cut, shudders, and falls from where it leans.
#include <cmath>
#include <cstdio>
#include "Z1Fell.h"

using namespace z1::player;

int main()
{
	int checks = 0, failed = 0;
	auto Ok = [&](bool b, const char* what) { checks++; if (!b) { failed++; std::printf("fell: %s\n", what); } };

	Ok(TreeLean(1.0) == 0 && TreeLean(0.7) == 0, "a tree barely touched stands straight");
	Ok(TreeLean(0.3) > 0.5 && TreeLean(0.0) == 6.0, "it leans as it is cut, six degrees at most");
	for (double left = 1.0; left > 0.05; left -= 0.05)
	{
		Ok(TreeLean(left - 0.05) >= TreeLean(left), "never stands up again");
		Ok(NotchHeight(left - 0.05) > NotchHeight(left), "the cut only opens");
	}
	Ok(TreeShudder(0, 1) == 0 && TreeShudder(2, 0) == 0, "still before and after");
	Ok(std::fabs(TreeShudder(0.075, 0.1)) > std::fabs(TreeShudder(0.075, 0.9)), "a deep cut shakes it more");
	for (double age = 0; age < 1.3; age += 0.01) Ok(std::fabs(TreeShudder(age, 0)) <= 1.5, "the shudder is small");
	Ok(TreeCreaks(0.6, 0.45) && TreeCreaks(0.3, 0.2) && !TreeCreaks(0.45, 0.3) && !TreeCreaks(1.0, 0.8), "creaks twice on the way");
	Ok(TreeFallAngle(0, 6) == 6 && TreeFallAngle(1, 6) == 90, "from its lean to the ground");
	double last = 0;
	for (double u = 0; u <= 1.0; u += 0.02)
	{
		const double a = TreeFallAngle(u, 3);
		Ok(a >= last - 1e-9 && a <= 90, "only ever goes down");
		last = a;
	}
	Ok(TreeFallAngle(1.12, 0) < 90 && TreeFallAngle(1.3, 0) == 90, "one bounce, then it lies");

	std::printf("fell: %d passed, %d failed\n", checks - failed, failed);
	return failed ? 1 : 0;
}
