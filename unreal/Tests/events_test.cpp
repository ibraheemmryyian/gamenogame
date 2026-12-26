// The events folder's plain C++ against the web client. Run by unreal/Tests/run.sh.
#include "Z1Events.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace z1::events;

static int Passed = 0, Failed = 0;
#define OK(Cond) do { if (Cond) ++Passed; else { ++Failed; if (Failed < 20) std::printf("FAIL line %d: %s\n", __LINE__, #Cond); } } while (0)
static bool Near(double A, double B, double Eps = 1e-6) { return std::fabs(A - B) <= Eps; }

static std::vector<std::string> Split(const std::string& Line)
{
	std::vector<std::string> Out;
	std::stringstream In(Line);
	std::string Part;
	while (std::getline(In, Part, '\t')) Out.push_back(Part);
	return Out;
}
static double Num(const std::string& S) { return std::atof(S.c_str()); }
static std::vector<Leg> Legs(const std::vector<std::string>& P, size_t& At, int Count)
{
	std::vector<Leg> Out;
	for (int I = 0; I < Count; ++I, At += 5) Out.push_back({Num(P[At]), Num(P[At + 1]), Num(P[At + 2]), Num(P[At + 3]), Num(P[At + 4])});
	return Out;
}

static void AgainstWeb(const std::string& File)
{
	std::ifstream In(File);
	std::string Line;
	Store S;
	News Last;
	std::vector<Mark> Marks;
	size_t NextMark = 0, Cases = 0;
	while (std::getline(In, Line))
	{
		const std::vector<std::string> P = Split(Line);
		if (P[0] == "L")
		{
			size_t At = 3;
			const std::vector<Leg> L = Legs(P, At, static_cast<int>(Num(P[2])));
			Spot Q;
			OK(LegPos(L, Num(P[1]), Q));
			OK(Near(Q.X, Num(P[At])) && Near(Q.Z, Num(P[At + 1])) && Near(Q.Yaw, Num(P[At + 2])));
			OK(Q.Leg == static_cast<int>(Num(P[At + 3])) && Q.Done == (Num(P[At + 4]) != 0));
		}
		else if (P[0] == "S") { S = Store(); ++Cases; }
		else if (P[0] == "E")
		{
			Event E;
			const double Recv = Num(P[1]);
			const bool Quiet = Num(P[2]) != 0;
			E.Id = static_cast<int>(Num(P[3])); E.Kind = P[4]; E.Phase = P[5]; E.Text = P[6];
			E.X = Num(P[7]); E.Y = Num(P[8]); E.Z = Num(P[9]); E.R = Num(P[10]);
			E.Open = Num(P[11]) != 0; E.Crash = Num(P[12]) != 0; E.Floor = static_cast<int>(Num(P[13])); E.At = Num(P[14]);
			size_t At = 16;
			E.Legs = Legs(P, At, static_cast<int>(Num(P[15])));
			Last = S.Set(E, Recv, Quiet);
		}
		else if (P[0] == "N")
		{
			const bool Toll = P[1].size() > 5 && P[1].compare(P[1].size() - 5, 5, "+toll") == 0;
			std::string Tone = Toll ? P[1].substr(0, P[1].size() - 5) : P[1];
			if (Tone == "-" || Tone == ".") Tone.clear();
			OK(Last.Say == (P[1] != "-"));
			OK(Last.Toll == Toll);
			OK(Last.Tone == Tone);
		}
		else if (P[0] == "M")
		{
			Marks = S.Marks(Num(P[1]));
			NextMark = 0;
			OK(Marks.size() == static_cast<size_t>(Num(P[2])));
		}
		else if (P[0] == "m")
		{
			// the web keeps them in the order they were first heard of, this keeps them by id
			bool Found = false;
			for (const Mark& M : Marks)
			{
				if (M.Key != P[1]) continue;
				Found = M.Label == P[2] && Near(M.X, Num(P[3])) && Near(M.Z, Num(P[4])) && Near(M.R, Num(P[5])) && Near(M.Near, Num(P[6]))
					&& M.Strong == (Num(P[7]) != 0) && M.Moving == (Num(P[8]) != 0);
			}
			OK(Found);
			++NextMark;
		}
		else if (P[0] == "T")
		{
			const Target T = S.Reach(Num(P[1]), Num(P[2]), Num(P[3]), Num(P[4]), Num(P[5]), Num(P[6]), Num(P[7]));
			OK((T.Found ? T.Id : 0) == static_cast<int>(Num(P[8])));
			OK((T.Found ? T.Name : std::string("-")) == P[9]);
		}
	}
	OK(Cases == 400);
}

static void Flying()
{
	Flight F;
	Event E;
	E.Kind = "drop"; E.Phase = "inbound"; E.At = 0; E.Legs = {{0, 0, 420, 0, 10}, {420, 0, 420, 420, 10}};
	Follow(F, E, 100);
	Pose P = Fly(F, 99, false);
	OK(!P.Visible && !P.Gone);
	P = Fly(F, 100.5, false);
	OK(P.Visible && Near(P.Alt, 55) && Near(P.X, 21));
	P = Fly(F, 110, false);
	OK(Near(P.Alt, 28));
	OK(Fly(F, 120.1, false).Gone);
	// coming down: it ends on the ground, rolled over, and stays
	E.Crash = true; E.Legs = {{0, 0, 420, 0, 10}};
	Follow(F, E, 100);
	P = Fly(F, 106.5, true);
	OK(P.Alt < 55 && P.Alt > 2.2 && P.Roll > 0);
	P = Fly(F, 130, true);
	OK(P.Visible && P.Wrecked && Near(P.Alt, 0.4) && !P.Gone);
	// joined after it went down
	Flight Late;
	Event Down;
	Down.Kind = "drop"; Down.Phase = "down"; Down.Crash = true; Down.X = 7; Down.Z = 9;
	Follow(Late, Down, 5);
	P = Fly(Late, 5, true);
	OK(P.Wrecked && Near(P.X, 7) && Near(P.Z, 9));
}

static void Prying()
{
	Pry P;
	P.Start(3, "stash", 0);
	OK(P.Active() && Near(P.Dur, 8) && P.Label == "Forcing the lockbox");
	OK(P.Step(1, 0) && Near(P.Fraction(), 0.125));
	OK(!P.Step(0.1, 3));                          // walked off
	P.Start(4, "drop", 6);
	OK(P.Step(0.1, 9));                           // the first instant is forgiven, as on the web
	OK(!P.Step(6, 0));                            // done
}

int main()
{
	const std::string Here = __FILE__;
	const std::string Root = Here.substr(0, Here.rfind("/unreal/Tests/"));
	const std::string Out = Root + "/unreal/Intermediate/z1-test";
	const std::string Make = "mkdir -p \"" + Out + "\" && node \"" + Root + "/tools/unreal-fixtures-events.mjs\" \"" + Out + "\"";
	OK(std::system(Make.c_str()) == 0);
	AgainstWeb(Out + "/events_cases.tsv");
	Flying();
	Prying();
	std::printf("events: %d passed, %d failed\n", Passed, Failed);
	return Failed ? 1 : 0;
}
