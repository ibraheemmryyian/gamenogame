// The field book's plain C++ against the web client. Run by unreal/Tests/run.sh (argv[1]: the world fixtures).
#include "Z1Book.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

using namespace z1;
using namespace z1::book;

static int Passed = 0, Failed = 0;
#define OK(Cond) do { if (Cond) ++Passed; else { ++Failed; if (Failed < 25) std::printf("FAIL line %d (case %d): %s\n", __LINE__, CaseNo, #Cond); } } while (0)
static int CaseNo = 0;
static bool Near(double A, double B) { return std::fabs(A - B) <= 1e-6; }

static std::vector<std::string> Split(const std::string& Line, char By = '\t')
{
	std::vector<std::string> Out;
	std::stringstream In(Line);
	std::string Part;
	while (std::getline(In, Part, By)) Out.push_back(Part);
	return Out;
}
static double Num(const std::string& S) { return std::atof(S.c_str()); }
static std::vector<std::string> List(const std::string& S) { return S == "." ? std::vector<std::string>() : Split(S, ','); }

static Catalog Load(const std::string& File)
{
	Catalog C;
	std::ifstream In(File);
	std::string Line;
	while (std::getline(In, Line))
	{
		const std::vector<std::string> P = Split(Line);
		if (P[0] == "item")
		{
			ItemDef D;
			D.Id = P[1]; D.Name = P[2]; D.Kind = P[3]; D.Ammo = P[4];
			D.Weight = Num(P[5]); D.Dmg = Num(P[6]); D.Range = Num(P[7]); D.Rate = Num(P[8]); D.Stamina = Num(P[9]); D.Food = Num(P[10]); D.Water = Num(P[11]);
			D.Heal = Num(P[12]); D.Repair = Num(P[13]); D.MagX = Num(P[14]); D.Fuel = Num(P[15]); D.Wear = Num(P[16]); D.Stack = static_cast<int>(Num(P[17]));
			D.Mag = static_cast<int>(Num(P[18])); D.Pellets = static_cast<int>(Num(P[19]));
			D.StopsBleed = P[20] == "1"; D.Cures = P[21] == "1"; D.StealthKill = P[22] == "1"; D.Chop = P[23] == "1"; D.Build = P[24] == "1"; D.Suppressible = P[25] == "1";
			for (size_t I = 26; I < P.size(); ++I) D.Fits.push_back(P[I]);
			C.Items[D.Id] = D;
		}
		else if (P[0] == "recipe")
		{
			Recipe R;
			R.Id = P[1]; R.Out = P[2]; R.Noise = P[3]; R.OutN = static_cast<int>(Num(P[4])); R.Time = Num(P[5]); R.Bench = P[6] == "1"; R.Learn = P[7] == "1";
			for (size_t I = 8; I + 1 < P.size(); I += 2) R.In.push_back({P[I], static_cast<int>(Num(P[I + 1]))});
			C.Recipes.push_back(R);
		}
		else if (P[0] == "tier") C.Tier[P[1]] = static_cast<int>(Num(P[2]));
		else if (P[0] == "rarity") C.Rarity.push_back(P[1]);
		else if (P[0] == "stage")
		{
			Stage S;
			S.Rank = P[1]; S.About = P[2];
			for (size_t I = 3; I + 1 < P.size(); I += 2) S.Kit.push_back({P[I], static_cast<int>(Num(P[I + 1]))});
			C.Stages.push_back(S);
		}
		else if (P[0] == "milestone") C.Stages.back().Milestones.push_back({P[1], P[2], static_cast<int>(Num(P[3]))});
		else if (P[0] == "count") C.Counts[P[1]] = P[2];
		else if (P[0] == "skill") C.Skills.push_back({P[1], P[2], P[3]});
		else if (P[0] == "levels") for (size_t I = 1; I < P.size(); ++I) C.Levels.push_back(Num(P[I]));
		else if (P[0] == "max") { C.MaxLevel = static_cast<int>(Num(P[1])); C.MaxWeight = Num(P[2]); }
	}
	return C;
}

static Inventory Read(const std::string& S)
{
	Inventory Out;
	for (const std::string& Part : Split(S, ';'))
	{
		Slot Cell;
		if (Part != "-")
		{
			const std::vector<std::string> F = Split(Part, ',');
			Cell.Id = F[0]; Cell.N = static_cast<int>(Num(F[1])); Cell.Cond = Num(F[2]); Cell.Mag = static_cast<int>(Num(F[3]));
			Cell.Sup = F[4] == "1"; Cell.Ext = F[5] == "1";
			if (F.size() > 6) Cell.Teaches = F[6];
		}
		Out.push_back(Cell);
	}
	return Out;
}
static std::string Write(const Inventory& Inv)
{
	std::string Out;
	for (size_t I = 0; I < Inv.size(); ++I)
	{
		const Slot& S = Inv[I];
		if (I) Out += ";";
		Out += S.Empty() ? std::string("-") : S.Id + "," + std::to_string(S.N) + "," + Number(S.Cond) + "," + std::to_string(S.Mag) + "," + (S.Sup ? "1" : "0") + "," + (S.Ext ? "1" : "0") + "," + S.Teaches;
	}
	return Out;
}

static std::vector<uint8_t> ReadBin(const std::string& Name)
{
	std::ifstream F(Name, std::ios::binary);
	return std::vector<uint8_t>(std::istreambuf_iterator<char>(F), {});
}
static void LoadWorld(World& W, const std::string& Dir)
{
	const auto H = ReadBin(Dir + "/height.bin");
	W.Height.assign(reinterpret_cast<const float*>(H.data()), reinterpret_cast<const float*>(H.data() + H.size()));
	{ std::ifstream F(Dir + "/buildings.txt"); Building B; while (F >> B.Id >> B.Type >> B.Cx >> B.Cz >> B.W >> B.D >> B.Floors >> B.BaseY >> B.NodeBase) W.Buildings.push_back(B); }
	{ std::ifstream F(Dir + "/trees.txt"); Tree T; while (F >> T.Id >> T.X >> T.Y >> T.Z >> T.S) W.Trees.push_back(T); }
	{ std::ifstream F(Dir + "/links.txt"); int32_t K, V; while (F >> K >> V) W.Links[K] = V; }
	const auto Nav = ReadBin(Dir + "/nav.bin");
	W.NodeCount = static_cast<int32_t>(Nav.size() / 9);
	W.LoadNav(Nav.data(), Nav.size());
}

int main(int Argc, char** Argv)
{
	const std::string Here = __FILE__;
	const std::string Root = Here.substr(0, Here.rfind("/unreal/Tests/"));
	const std::string Out = Root + "/unreal/Intermediate/z1-test";
	const std::string Make = "mkdir -p \"" + Out + "\" && node \"" + Root + "/tools/unreal-fixtures-book.mjs\" \"" + Out + "\"";
	OK(std::system(Make.c_str()) == 0);
	const Catalog C = Load(Out + "/book_tables.tsv");
	OK(C.Items.size() > 40 && C.Recipes.size() > 15 && C.Stages.size() > 4);
	World W;
	if (Argc > 1) LoadWorld(W, Argv[1]);
	OK(W.Loaded());

	std::ifstream In(Out + "/book_cases.tsv");
	std::string Line;
	Inventory Inv;
	while (std::getline(In, Line))
	{
		++CaseNo;
		const std::vector<std::string> P = Split(Line);
		if (P[0] == "I") { Inv = Read(P[1]); OK(Near(WeightOf(C, Inv), Num(P[2]))); }
		else if (P[0] == "V")
		{
			Inventory Next;
			const bool Moved = Move(C, Inv, static_cast<int>(Num(P[1])), static_cast<int>(Num(P[2])), static_cast<int>(Num(P[3])), Next);
			OK(Moved == (P[4] != "no"));
			if (Moved && P[4] != "no") OK(Write(Next) == Write(Read(P[4])));
		}
		else if (P[0] == "A")
		{
			const auto Got = Actions(C, Inv, static_cast<int>(Num(P[1])), static_cast<int>(Num(P[2])));
			OK(Got == List(P[3]));
		}
		else if (P[0] == "F")
		{
			std::string Got;
			for (const Fact& F : Facts(C, Inv[static_cast<int>(Num(P[1]))], List(P[2]))) Got += (Got.empty() ? "" : "|") + F.Name + "=" + F.Value;
			if (Got != (P.size() > 3 ? P[3] : "")) std::printf("facts: got %s\n  web %s\n", Got.c_str(), P.size() > 3 ? P[3].c_str() : "");
			OK(Got == (P.size() > 3 ? P[3] : ""));
		}
		else if (P[0] == "R")
		{
			const bool Bench = P[1] == "1";
			const auto Known = List(P[2]);
			std::string Got;
			for (const int I : SortedRecipes(C, Inv, Bench, Known))
			{
				const RecipeState S = State(C.Recipes[I], Inv, Bench, Known);
				Got += (Got.empty() ? "" : ",") + C.Recipes[I].Id + ":" + (S.Ok ? "1" : "0") + (S.NeedsBench ? "1" : "0") + (S.Locked ? "1" : "0");
			}
			OK(Got == P[3]);
		}
		else if (P[0] == "W") { OK(Clock(Num(P[1])) == P[2]); OK(StandingWord(Num(P[3])) == P[4]); }
		else if (P[0] == "P")
		{
			Record R;
			R.Done = List(P[1]);
			for (const std::string& Pair : Split(P[2], ',')) { const auto KV = Split(Pair, '='); R.Counts[KV[0]] = Num(KV[1]); }
			OK(RankOf(C, R.Done) == static_cast<int>(Num(P[3])) && RankOf(C, R.Done) == static_cast<int>(Num(P[5])));
			std::string Got;
			for (int S = 0; S < static_cast<int>(C.Stages.size()); ++S)
			{
				std::string Line2;
				for (const MilestoneView& M : Progress(C, S, R)) Line2 += (Line2.empty() ? "" : " ") + std::to_string(M.Have) + "/" + std::to_string(M.Goal) + "/" + (M.Done ? "1" : "0");
				Got += (S ? ";" : "") + Line2;
			}
			OK(Got == P[4]);
			OK(LevelOf(C, Num(P[6])) == static_cast<int>(Num(P[7])) && Near(ToNext(C, Num(P[6])), Num(P[8])));
		}
		else if (P[0] == "D")
		{
			const Player Me{Num(P[1]), Num(P[2]), Num(P[3]), static_cast<int>(Num(P[4]))};
			const Eye E{Me.X, Me.Y + 1.6, Me.Z, Num(P[5]), Num(P[6]), Num(P[7]), Num(P[8]), Num(P[9]), Num(P[10])};
			std::vector<Person> People;
			if (P[12] != ".")
				for (const std::string& One : Split(P[12], ';'))
				{
					const auto F = Split(One, ',');
					People.push_back({static_cast<int>(Num(F[0])), Num(F[1]), Num(F[2]), Num(F[3]), static_cast<int>(Num(F[4])), static_cast<int>(Num(F[5])), false, F[6], ""});
				}
			int Node = -1, Dir = 0;
			if (P[13] != "-") { const auto F = Split(P[13], ':'); Node = static_cast<int>(Num(F[0])); Dir = static_cast<int>(Num(F[1])); W.SetEdge(Node, Dir, Edge::DOOR_OPEN); }
			const Reach Got = Find(W, Me, E, People);
			std::string What = "-";
			if (Got.Kind == Reach::EKind::Door) What = "door:" + std::to_string(Got.Node) + ":" + std::to_string(Got.Dir) + ":" + (Got.Open ? "1" : "0");
			else if (Got.Kind == Reach::EKind::Npc) What = "npc:" + std::to_string(Got.Id);
			OK(What == P[11]);
			if (Node >= 0) W.SetEdge(Node, Dir, Edge::DOOR);
		}
	}

	// trading: a click adds a tenth, a full pile clears; the verdict is worded as on the web
	Pile Give, Take;
	Offer(Give, 0, 25); OK(Give[0] == 3);
	for (int I = 0; I < 8; ++I) Offer(Give, 0, 25);
	OK(Give[0] == 25);
	Offer(Give, 0, 25); OK(Give.empty());
	Inventory Mine(2); Mine[0].Id = "cloth"; Mine[0].N = 10;
	Offer(Give, 0, 10); Offer(Take, 1, 1);
	Deal D = Weigh(Mine, Give, {{"cloth", 0.5}}, {0, 4}, Take, 0);
	OK(D.Short && D.Verdict == "That is 4 short.");
	D = Weigh(Mine, Give, {{"cloth", 0.5}}, {0, 4}, Take, 10);
	OK(!D.Short && D.Verdict == "4 comes off your credit.");

	const auto Notes = ReadNotes(WriteNotes({{12.4, -7.6, "water\there"}, {0, 0, "x"}}) + "junk\n");
	OK(Notes.size() == 2 && Notes[0].X == 12 && Notes[0].Z == -8 && Notes[0].Text == "water here");

	// the paper map: buildings are inked, and it is the size asked for
	const std::vector<uint8_t> Surface(static_cast<size_t>(MAP_N) * MAP_N, 0);
	const auto Map = DrawMap(W, Surface, 512);
	OK(Map.size() == 512u * 512u * 4u);
	if (!W.Buildings.empty())
	{
		const Building& B = W.Buildings.back();
		const size_t At = (static_cast<size_t>((B.Cz + B.D / 2) / 3) * 512 + (B.Cx + B.W / 2) / 3) * 4;
		OK(Map[At + 1] < 0x80);
	}

	std::printf("book: %d passed, %d failed\n", Passed, Failed);
	return Failed ? 1 : 0;
}
