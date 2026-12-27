// Falling, laying and cut marks (Building/Rules/Z1TimberFx): everything ends where the server put it.
#include <cmath>
#include <cstdio>
#include "Z1TimberFx.h"

using namespace z1;
using namespace z1::timberfx;

int main()
{
	int checks = 0, failed = 0;
	auto Ok = [&](bool b, const char* what) { checks++; if (!b) { failed++; std::printf("timberfx: %s\n", what); } };

	for (const Move kind : {Move::Lay, Move::Fall, Move::Fly})
	{
		Motion a;
		a.kind = kind; a.s = 0.4; a.from = {1, 2, -0.5}; a.thrown = kind == Move::Fly; a.vel = {2, 3, 0};
		const Vec3 start = Offset(a);
		Ok(Hypot(Sub(start, a.from)) < 1e-9, "starts where it was");
		int frames = 0;
		while (!Step(a, 1.0 / 60) && frames < 100) frames++;
		Ok(frames >= 22 && frames <= 25, "takes its time");
		Ok(Hypot(Offset(a)) == 0, "ends at rest");
	}
	{
		Motion a; a.delay = 0.1; a.s = 0.1;
		Ok(!Step(a, 0.05) && a.t == 0, "waits its turn");
		Ok(std::fabs(FallSeconds(4.9) - 1.0) < 1e-9, "a fall obeys gravity");
		Ok(FallSeconds(0) == 0.16, "never instant");
		Ok(Hypot(Creak(3.0, 7, 0)) == 0 && Hypot(Creak(3.0, 7, 5)) < 0.05, "the shudder is small");
	}
	{
		Bits bits;
		bits.Chips({0, 1, 0}, 26);
		bits.Dust({0, 0, 0}, 1.4);
		Ok(bits.All().size() == 33, "chips and dust");
		for (int i = 0; i < 80; i++) bits.Step(1.0 / 60);
		Ok(bits.All().empty(), "they settle and go");
		bits.Chips({0, 0, 0}, 9999);
		Ok(bits.All().size() == 400, "never more than the cap");
	}
	{
		const Vec3 a{0, 1, 0}, b{3.2, 1, 0};
		for (const Dash& d : CutMark(a, b, Wood::Log, 4, 'c', 2, true))
		{
			Ok(std::fabs(d.first.x - 1.6) < 1e-9 && std::fabs(std::hypot(d.first.y - 1, d.first.z) - (timber::R + 0.016)) < 1e-9, "a ring round the middle");
		}
		Ok(CutMark(a, b, Wood::Log, 4, 's', 0, true).size() == 5, "split marks");
		Ok(CutMark(a, b, Wood::Log, 4, 's', 0, true)[0].first.x > 3.2, "split marks on the far end");
		Ok(CutMark(a, b, Wood::Log, 4, 'k', 0, true).size() == 6, "point marks");
		Ok(CutMark(a, b, Wood::Plank, 4, 'c', 1, true).size() == 1, "one line across a plank");
		OpeningCut o; o.c = {1, 0, 1}; o.dir = {1, 0, 0}; o.h = 0.6; o.y0 = 0; o.y1 = 2;
		Ok(OpeningMark(o).size() == 8, "a frame on each face");
	}
	std::printf("timberfx: %d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}
