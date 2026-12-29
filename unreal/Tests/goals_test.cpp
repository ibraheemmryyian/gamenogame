// The on-screen goal: which milestones of the next rank are still open. Run by unreal/Tests/run.sh.
#include "Z1Book.h"

#include <cstdio>

using namespace z1::book;

static int Passed = 0, Failed = 0;
#define OK(Cond) do { if (Cond) ++Passed; else { ++Failed; std::printf("FAIL line %d: %s\n", __LINE__, #Cond); } } while (0)

int main()
{
	Catalog C;
	C.Stages.push_back({"Drifter", "", {}, {}});
	C.Stages.push_back({"Scavenger", "", {}, {{"search10", "Search 10 places", 10}, {"make1", "Make something", 1}, {"day1", "Live a day", 1}}});
	C.Stages.push_back({"Settler", "", {}, {{"bed", "Build a bed", 1}, {"bench", "Build a bench", 1}, {"wall", "Raise a wall", 1}, {"make15", "Make 15 things", 15}}});
	C.Counts = {{"search10", "searched"}, {"make1", "made"}, {"day1", "bestDays"}, {"make15", "made"}};

	Record R;
	Goal G = NextGoal(C, R);
	OK(G.Rank == "Scavenger" && G.Done == 0 && G.Total == 3 && G.Open.size() == 3);

	R.Counts["searched"] = 4;
	R.Done = {"make1"};
	G = NextGoal(C, R);
	OK(G.Done == 1 && G.Open.size() == 2 && G.Open[0].Have == 4 && G.Open[0].Goal == 10 && G.Open[1].Text == "Live a day");

	// the rank is reached: the next one shows, at most Max lines, with what was already done counted
	R.Done = {"search10", "make1", "day1", "wall"};
	G = NextGoal(C, R);
	OK(G.Rank == "Settler" && G.Done == 1 && G.Total == 4 && G.Open.size() == 3);
	OK(NextGoal(C, R, 1).Open.size() == 1);

	// the end of the road
	R.Done = {"search10", "make1", "day1", "bed", "bench", "wall", "make15"};
	G = NextGoal(C, R);
	OK(G.Rank.empty() && G.Open.empty());

	// the top floor of a tower: inside its footprint and at its height
	const Place Top{100, 105, -40, 20, 16};
	OK(AtPlace(Top, 100, 105, -40) && AtPlace(Top, 109.9, 106, -47.9));
	OK(!AtPlace(Top, 111, 105, -40) && !AtPlace(Top, 100, 101.5, -40) && !AtPlace(Top, 100, 105, -31));
	const Place Note{10, 2, 10, 0, 0};
	OK(InReach(Note, 12, 2.5, 11) && !InReach(Note, 13.5, 2, 10) && !InReach(Note, 10, 5.5, 10));
	OK(Countdown(300) == "5:00" && Countdown(64.2) == "1:05" && Countdown(-3) == "0:00");

	std::printf("goals: %d passed, %d failed\n", Passed, Failed);
	return Failed ? 1 : 0;
}
