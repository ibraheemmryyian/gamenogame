#include "Z1Book.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace z1::book
{
namespace
{
bool Contains(const std::vector<std::string>& List, const std::string& S) { return std::find(List.begin(), List.end(), S) != List.end(); }
double Round(double V) { return std::floor(V + 0.5); }
}

const ItemDef* Catalog::Item(const std::string& Id) const
{
	const auto It = Items.find(Id);
	return It == Items.end() ? nullptr : &It->second;
}

double WeightOf(const Catalog& C, const Inventory& Inv)
{
	double Sum = 0;
	for (const Slot& S : Inv) if (const ItemDef* D = C.Item(S.Id)) Sum += D->Weight * S.N;
	return Sum;
}

bool Move(const Catalog& C, const Inventory& Inv, int From, int To, int N, Inventory& Out)
{
	const int Size = static_cast<int>(Inv.size());
	if (From < 0 || From >= Size || To < 0 || To >= Size || From == To || Inv[From].Empty()) return false;
	const Slot A = Inv[From];
	N = std::max(1, std::min(N, A.N));
	Out = Inv;
	const ItemDef* D = C.Item(A.Id);
	const int Max = D ? D->Stack : 1;
	const Slot B = Inv[To];
	if (B.Empty())
	{
		Out[To] = A;
		Out[To].N = N;
		if (N == A.N) Out[From] = Slot();
		else Out[From].N -= N;
		return true;
	}
	if (B.Id == A.Id && Max > 1)
	{
		const int K = std::min(N, Max - B.N);
		if (K <= 0) return false;
		Out[To].N += K;
		if (K == A.N) Out[From] = Slot();
		else Out[From].N -= K;
		return true;
	}
	if (N != A.N) return false;
	std::swap(Out[From], Out[To]);
	return true;
}

int Split(int N) { return std::max(1, N / 2); }

std::vector<std::string> Actions(const Catalog& C, const Inventory& Inv, int I, int Held)
{
	std::vector<std::string> Out;
	if (I < 0 || I >= static_cast<int>(Inv.size()) || Inv[I].Empty()) return Out;
	const Slot& S = Inv[I];
	const ItemDef* D = C.Item(S.Id);
	if (!D) return {"drop"};
	const Slot* G = Held >= 0 && Held < static_cast<int>(Inv.size()) && !Inv[Held].Empty() ? &Inv[Held] : nullptr;
	const ItemDef* Gd = G ? C.Item(G->Id) : nullptr;
	const std::string& K = D->Kind;
	if (K == "food" || K == "drink" || K == "med" || K == "note") Out.push_back("use");
	if (K == "repair" && Gd && Gd->Wear > 0 && G->Cond < 100) Out.push_back("use");
	if (D->Id == "suppressor" && Gd && Gd->Suppressible && !G->Sup) Out.push_back("attach");
	if (D->Id == "ext_mag" && Gd && Contains(D->Fits, Gd->Id) && !G->Ext) Out.push_back("attach");
	if ((K == "weapon" || K == "melee" || K == "tool" || K == "throw") && I < 6) Out.push_back("hold");
	if (I >= 6 && K != "ammo" && K != "material") Out.push_back("belt");
	if (S.N > 1 && std::any_of(Inv.begin(), Inv.end(), [](const Slot& Q) { return Q.Empty(); })) Out.push_back("split");
	Out.push_back("drop");
	return Out;
}

RecipeState State(const Recipe& R, const Inventory& Inv, bool NearBench, const std::vector<std::string>& Known)
{
	RecipeState Out;
	bool All = true;
	for (const Need& Q : R.In)
	{
		int Count = 0;
		for (const Slot& S : Inv) if (S.Id == Q.Id) Count += S.N;
		Out.Needs.push_back({Q.Id, Q.N, Count, Count >= Q.N});
		All = All && Count >= Q.N;
	}
	Out.Locked = R.Learn && !Contains(Known, R.Id);
	Out.NeedsBench = R.Bench && !NearBench;
	Out.Ok = !Out.Locked && All && (!R.Bench || NearBench);
	return Out;
}

std::vector<int> SortedRecipes(const Catalog& C, const Inventory& Inv, bool NearBench, const std::vector<std::string>& Known)
{
	std::vector<std::pair<int, int>> Ranked;     // rank, index
	for (int I = 0; I < static_cast<int>(C.Recipes.size()); ++I)
	{
		const RecipeState S = State(C.Recipes[I], Inv, NearBench, Known);
		Ranked.push_back({S.Ok ? 0 : (S.Locked ? 2 : 1), I});
	}
	std::stable_sort(Ranked.begin(), Ranked.end(), [](const auto& A, const auto& B) { return A.first < B.first; });
	std::vector<int> Out;
	for (const auto& R : Ranked) Out.push_back(R.second);
	return Out;
}

std::string Number(double V)
{
	char Buffer[32];
	std::snprintf(Buffer, sizeof(Buffer), "%.12g", V);
	return Buffer;
}

std::string CondWord(double C) { return C <= 0 ? "Broken" : C < 25 ? "Falling apart" : C < 50 ? "Worn" : C < 80 ? "Used" : "Good"; }

std::vector<Fact> Facts(const Catalog& C, const Slot& S, const std::vector<std::string>& Known)
{
	std::vector<Fact> F;
	const ItemDef* D = C.Item(S.Id);
	if (!D) return F;
	const ItemDef* ExtMag = C.Item("ext_mag");
	const int Magazine = D->Mag ? static_cast<int>(Round(D->Mag * (S.Ext && ExtMag ? ExtMag->MagX : 1.0))) : 0;
	const auto Tier = C.Tier.find(S.Id);
	if (Tier != C.Tier.end() && Tier->second > 0 && Tier->second < static_cast<int>(C.Rarity.size())) F.push_back({"Rarity", C.Rarity[Tier->second]});
	if (D->Wear > 0)
	{
		std::string Word = CondWord(S.Cond);
		for (char& Ch : Word) if (Ch >= 'A' && Ch <= 'Z') Ch = static_cast<char>(Ch - 'A' + 'a');
		F.push_back({"Condition", Number(Round(S.Cond)) + "%, " + Word});
	}
	auto NameOf = [&C](const std::string& Id) { const ItemDef* X = C.Item(Id); return X ? X->Name : Id; };
	if (D->Kind == "weapon")
	{
		F.push_back({"Damage", D->Pellets ? Number(D->Dmg) + " x " + std::to_string(D->Pellets) : Number(D->Dmg)});
		F.push_back({"Range", Number(D->Range) + " m"});
		F.push_back({"Magazine", S.Mag >= 0 ? std::to_string(S.Mag) + " of " + std::to_string(Magazine) : std::to_string(Magazine)});
		F.push_back({"Takes", NameOf(D->Ammo)});
		if (S.Ext) F.push_back({"Fitted", "Long magazine"});
	}
	if (!D->Fits.empty())
	{
		std::string Names;
		for (const std::string& Id : D->Fits) Names += (Names.empty() ? "" : ", ") + NameOf(Id);
		F.push_back({"Fits", Names});
		F.push_back({"Holds", Number(Round((D->MagX - 1) * 100)) + "% more rounds"});
	}
	if (D->Repair > 0) F.push_back({"Mends", "+" + Number(D->Repair) + "% to the weapon in your hand"});
	if (S.Id == "schematic")
	{
		const auto R = std::find_if(C.Recipes.begin(), C.Recipes.end(), [&S](const Recipe& Q) { return Q.Id == S.Teaches; });
		if (R != C.Recipes.end()) F.push_back({"Teaches", NameOf(R->Out) + (Contains(Known, R->Id) ? " (you know it)" : "")});
		else F.push_back({"Teaches", "Nothing, the pages are ruined"});
	}
	if (D->Kind == "melee")
	{
		F.push_back({"Damage", Number(D->Dmg)});
		F.push_back({"Swing", Number(D->Rate) + " s"});
		F.push_back({"Effort", Number(D->Stamina)});
	}
	if (D->Food > 0) F.push_back({"Food", "+" + Number(D->Food)});
	if (D->Water > 0) F.push_back({"Water", "+" + Number(D->Water)});
	if (D->Heal > 0) F.push_back({"Health", "+" + Number(D->Heal)});
	if (D->StopsBleed) F.push_back({"Bleeding", "Stops it"});
	if (D->Cures) F.push_back({"Infection", "Clears it"});
	if (D->StealthKill) F.push_back({"From behind", "Silent kill"});
	if (D->Chop) F.push_back({"Use", "Fells trees"});
	if (D->Build) F.push_back({"Use", "Builds and repairs"});
	if (D->Fuel > 0) F.push_back({"Runs a generator", Number(D->Fuel) + " s"});
	F.push_back({"Weighs", Number(Round(D->Weight * 100) / 100) + " kg"});
	return F;
}

std::string StandingWord(double V) { return V <= -60 ? "Shoot on sight" : V <= -20 ? "Distrusted" : V < 20 ? "Stranger" : V < 60 ? "Welcome" : "One of us"; }

std::string Clock(double Hour)
{
	const int M = static_cast<int>(std::floor(std::fmod(std::fmod(Hour, 24.0) + 24.0, 24.0) * 60 + 1e-6));
	char Buffer[16];
	std::snprintf(Buffer, sizeof(Buffer), "%02d:%02d", (M / 60) % 100, M % 60);
	return Buffer;
}

int RankOf(const Catalog& C, const std::vector<std::string>& Done)
{
	int K = 0;
	while (K + 1 < static_cast<int>(C.Stages.size())
		&& std::all_of(C.Stages[K + 1].Milestones.begin(), C.Stages[K + 1].Milestones.end(), [&Done](const Milestone& M) { return Contains(Done, M.Id); })) ++K;
	return K;
}

int LevelOf(const Catalog& C, double Xp)
{
	int L = 0;
	while (L < C.MaxLevel && L + 1 < static_cast<int>(C.Levels.size()) && Xp >= C.Levels[L + 1]) ++L;
	return L;
}

double ToNext(const Catalog& C, double Xp)
{
	const int L = LevelOf(C, Xp);
	if (L >= C.MaxLevel || L + 1 >= static_cast<int>(C.Levels.size())) return 1;
	return (Xp - C.Levels[L]) / (C.Levels[L + 1] - C.Levels[L]);
}

std::vector<MilestoneView> Progress(const Catalog& C, int Stage, const Record& R)
{
	std::vector<MilestoneView> Out;
	if (Stage < 0 || Stage >= static_cast<int>(C.Stages.size())) return Out;
	for (const Milestone& M : C.Stages[Stage].Milestones)
	{
		const bool Done = Contains(R.Done, M.Id);
		double Have = 0;
		const auto Field = C.Counts.find(M.Id);
		if (Field != C.Counts.end())
		{
			const auto Value = R.Counts.find(Field->second);
			if (Value != R.Counts.end()) Have = Value->second;
		}
		Out.push_back({M.Text, Done, Done ? M.Goal : std::min(M.Goal, static_cast<int>(std::floor(Have))), M.Goal});
	}
	return Out;
}

Goal NextGoal(const Catalog& C, const Record& R, int Max)
{
	Goal Out;
	const int Stage = RankOf(C, R.Done) + 1;
	if (Stage >= static_cast<int>(C.Stages.size())) return Out;
	Out.Rank = C.Stages[Stage].Rank;
	for (const MilestoneView& M : Progress(C, Stage, R))
	{
		++Out.Total;
		if (M.Done) ++Out.Done;
		else if (static_cast<int>(Out.Open.size()) < Max) Out.Open.push_back(M);
	}
	return Out;
}

bool AtPlace(const Place& P, double X, double Y, double Z)
{
	return std::fabs(X - P.X) <= P.W / 2 && std::fabs(Z - P.Z) <= P.D / 2 && std::fabs(Y - P.Y) < 1.8;
}

bool InReach(const Place& P, double X, double Y, double Z)
{
	return std::hypot(X - P.X, Z - P.Z) <= 2.8 && std::fabs(Y - P.Y) < 1.8;
}

std::string Countdown(double Seconds)
{
	const int S = static_cast<int>(std::ceil(std::max(0.0, Seconds)));
	const int Rest = S % 60;
	return std::to_string(S / 60) + (Rest < 10 ? ":0" : ":") + std::to_string(Rest);
}

void Offer(Pile& P, int Index, int Count)
{
	const auto It = P.find(Index);
	const int Have = It == P.end() ? 0 : It->second;
	if (Have >= Count) { P.erase(Index); return; }
	P[Index] = std::min(Count, Have + std::max(1, (Count + 9) / 10));
}

Deal Weigh(const Inventory& Mine, const Pile& Give, const std::map<std::string, double>& Buy, const std::vector<double>& Price, const Pile& Take, double Credit)
{
	Deal D;
	for (const auto& Q : Give)
	{
		if (Q.first < 0 || Q.first >= static_cast<int>(Mine.size())) continue;
		const auto Worth = Buy.find(Mine[Q.first].Id);
		if (Worth != Buy.end()) D.Give += Worth->second * Q.second;
	}
	for (const auto& Q : Take) if (Q.first >= 0 && Q.first < static_cast<int>(Price.size())) D.Take += Price[Q.first] * Q.second;
	D.Any = !Give.empty() || !Take.empty();
	D.Short = D.Give + Credit + 1e-6 < D.Take;
	if (D.Any)
	{
		D.Verdict = D.Short ? "That is " + Number(std::ceil(D.Take - D.Give - Credit)) + " short."
			: D.Take - D.Give > 0.5 ? Number(std::ceil(D.Take - D.Give)) + " comes off your credit."
			: D.Give - D.Take > 0.5 ? Number(std::floor(D.Give - D.Take)) + " goes on your credit."
			: "An even trade.";
	}
	return D;
}

std::string WriteNotes(const std::vector<Note>& Notes)
{
	std::string Out;
	for (const Note& N : Notes)
	{
		std::string Text = N.Text;
		for (char& C : Text) if (C == '\t' || C == '\n' || C == '\r') C = ' ';
		Out += Number(Round(N.X)) + "\t" + Number(Round(N.Z)) + "\t" + Text + "\n";
	}
	return Out;
}

std::vector<Note> ReadNotes(const std::string& Text)
{
	std::vector<Note> Out;
	size_t At = 0;
	while (At < Text.size())
	{
		size_t End = Text.find('\n', At);
		if (End == std::string::npos) End = Text.size();
		const std::string Line = Text.substr(At, End - At);
		At = End + 1;
		const size_t A = Line.find('\t'), B = A == std::string::npos ? A : Line.find('\t', A + 1);
		if (B == std::string::npos) continue;
		Out.push_back({std::atof(Line.c_str()), std::atof(Line.c_str() + A + 1), Line.substr(B + 1)});
	}
	return Out;
}

std::vector<uint8_t> DrawMap(const World& W, const std::vector<uint8_t>& Surface, int Size)
{
	std::vector<uint8_t> Out(static_cast<size_t>(Size) * Size * 4, 255);
	if (!W.Loaded() || Size <= 0) return Out;
	const double PerPixel = static_cast<double>(MAP_N) / Size;
	// woods as soft tone
	std::vector<float> Wood(static_cast<size_t>(Size) * Size, 0.f);
	const int Spread = std::max(1, static_cast<int>(4 / PerPixel));
	for (const Tree& T : W.Trees)
	{
		const int I = static_cast<int>((T.X + MAP_HALF) / PerPixel), J = static_cast<int>((T.Z + MAP_HALF) / PerPixel);
		for (int A = -Spread; A <= Spread; ++A)
			for (int B = -Spread; B <= Spread; ++B)
			{
				const int X = I + B, Y = J + A;
				if (X >= 0 && Y >= 0 && X < Size && Y < Size) Wood[static_cast<size_t>(Y) * Size + X] += 0.06f;
			}
	}
	auto Put = [&Out, Size](int X, int Y, int R, int G, int B, double Alpha)
	{
		uint8_t* P = &Out[(static_cast<size_t>(Y) * Size + X) * 4];
		const double A = std::max(0.0, std::min(1.0, Alpha));
		P[0] = static_cast<uint8_t>(P[0] + (B - P[0]) * A);
		P[1] = static_cast<uint8_t>(P[1] + (G - P[1]) * A);
		P[2] = static_cast<uint8_t>(P[2] + (R - P[2]) * A);
	};
	std::vector<double> Heights(static_cast<size_t>(Size) * Size);
	for (int Y = 0; Y < Size; ++Y)
		for (int X = 0; X < Size; ++X) Heights[static_cast<size_t>(Y) * Size + X] = W.CellHeight((X + 0.5) * PerPixel, (Y + 0.5) * PerPixel);
	for (int Y = 0; Y < Size; ++Y)
	{
		for (int X = 0; X < Size; ++X)
		{
			const size_t At = static_cast<size_t>(Y) * Size + X;
			const double H = Heights[At];
			Put(X, Y, 0xc3, 0xc9, 0xb4, 1);
			if (H < 0) Put(X, Y, 84, 116, 122, 0.7);
			else
			{
				Put(X, Y, 80, 92, 58, std::min(1.f, Wood[At]) * 0.45);
				// a contour every five metres: where the step changes towards the right or downwards
				const double Right = X + 1 < Size ? Heights[At + 1] : H, Below = Y + 1 < Size ? Heights[At + Size] : H;
				const int Step = static_cast<int>(std::floor(H / 5)), Rs = static_cast<int>(std::floor(Right / 5)), Bs = static_cast<int>(std::floor(Below / 5));
				if (Step != Rs || Step != Bs) Put(X, Y, 122, 92, 58, std::max({Step, Rs, Bs}) % 5 == 0 ? 0.55 : 0.28);
			}
			const int Cx = static_cast<int>((X + 0.5) * PerPixel), Cz = static_cast<int>((Y + 0.5) * PerPixel);
			const size_t Cell = static_cast<size_t>(Cz) * MAP_N + Cx;
			const uint8_t Ground = Cell < Surface.size() ? Surface[Cell] : 0;
			if (Ground == 1 || Ground == 2) Put(X, Y, 0xdf, 0xe0, 0xcc, 1);
			else if (Ground == 3) Put(X, Y, 0x6d, 0x66, 0x50, 0.9);
		}
	}
	for (const Building& B : W.Buildings)
	{
		const bool Hospital = B.Type == "hospital";
		for (int Y = static_cast<int>(B.Cz / PerPixel); Y <= static_cast<int>((B.Cz + B.D - 1) / PerPixel); ++Y)
			for (int X = static_cast<int>(B.Cx / PerPixel); X <= static_cast<int>((B.Cx + B.W - 1) / PerPixel); ++X)
				if (X >= 0 && Y >= 0 && X < Size && Y < Size) Put(X, Y, Hospital ? 0x7d : 0x2b, Hospital ? 0x2a : 0x30, Hospital ? 0x20 : 0x26, 1);
	}
	return Out;
}

Reach Find(const World& W, const Player& P, const Eye& E, const std::vector<Person>& People)
{
	Reach Best;
	double BestScore = 1e300;
	const int DX[4] = {0, 1, 0, -1}, DZ[4] = {-1, 0, 1, 0};
	// close enough, and on the crosshair: judged from the camera, that is where the crosshair is
	auto Score = [&E](double X, double Y, double Z, double Far, double Slack, double& Out)
	{
		const double Vx = X - E.X, Vy = Y - E.Y, Vz = Z - E.Z;
		if (std::hypot(Vx, Vz) > Far || std::fabs(Vy) > 2.6) return false;
		const double Cx = X - E.CamX, Cy = Y - E.CamY, Cz = Z - E.CamZ, Along = Cx * E.DirX + Cy * E.DirY + Cz * E.DirZ;
		if (Along <= 0) return false;
		const double Off = std::sqrt(std::max(0.0, Cx * Cx + Cy * Cy + Cz * Cz - Along * Along));
		if (Off > Slack) return false;
		Out = Off / Slack + std::sqrt(Vx * Vx + Vy * Vy + Vz * Vz) * 0.12;
		return true;
	};
	if (W.Loaded() && P.Node >= 0 && P.Node < W.NodeCount)
	{
		int Near[5] = {P.Node, -1, -1, -1, -1};
		for (int Q = 0; Q < 4; ++Q) Near[Q + 1] = W.Neighbor(P.Node, Q);
		for (const int N : Near)
		{
			if (N < 0) continue;
			for (int Q = 0; Q < 4; ++Q)
			{
				const uint8_t K = W.EdgeKind(N, Q);
				if (K != Edge::DOOR && K != Edge::DOOR_OPEN) continue;
				const double X = W.WorldX(N) + DX[Q] * 0.5, Z = W.WorldZ(N) + DZ[Q] * 0.5, Y = W.NodeY(N, W.WorldX(N), W.WorldZ(N)) + 1.15;
				double S;
				if (!Score(X, Y, Z, 2.3, 0.85, S) || S >= BestScore) continue;
				BestScore = S;
				Best = Reach();
				Best.Kind = Reach::EKind::Door;
				Best.Node = N;
				Best.Dir = Q;
				Best.Open = K == Edge::DOOR_OPEN;
				Best.Name = "Door";
			}
		}
	}
	for (const Person& A : People)
	{
		// ANIM.DEAD = 9; AF.NPC = 1, AF.HOSTILE = 2
		if (std::fabs(A.X - P.X) >= 4 || std::fabs(A.Z - P.Z) >= 4 || A.Anim == 9 || !(A.Npc || (A.Flags & 1)) || (A.Flags & 2)) continue;
		double S;
		if (!Score(A.X, A.Y + 1.3, A.Z, 3.2, 0.75, S) || S >= BestScore) continue;
		if (W.Loaded() && W.Raycast(E.X, E.Y, E.Z, A.X, A.Y + 1.3, A.Z) < 0.9) continue;
		BestScore = S;
		Best = Reach();
		Best.Kind = Reach::EKind::Npc;
		Best.Id = A.Id;
		Best.Name = A.Name.empty() ? "Stranger" : A.Name;
		Best.Role = A.Role;
	}
	return Best;
}
}
