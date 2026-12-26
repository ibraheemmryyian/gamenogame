#include "Z1Progress.h"
#include <algorithm>
#include <cmath>

namespace z1
{
namespace loot
{
static bool Has(const std::vector<std::string>& v, const std::string& s) { return std::find(v.begin(), v.end(), s) != v.end(); }

int MaxLevel() { return static_cast<int>(Levels().size()) - 1; }
int LevelOf(double xp)
{
	int l = 0;
	while (l < MaxLevel() && xp >= Levels()[l + 1]) l++;
	return l;
}
double ToNext(double xp)
{
	const int l = LevelOf(xp);
	return l >= MaxLevel() ? 1 : (xp - Levels()[l]) / (Levels()[l + 1] - Levels()[l]);
}

double CountOf(const Record& r, const std::string& c)
{
	if (c.rfind("built:", 0) == 0) return Has(r.built, c.substr(6)) ? 1 : 0;
	if (c == "searched") return r.searched;
	if (c == "made") return r.made;
	if (c == "mended") return r.mended;
	if (c == "learned") return r.learned;
	if (c == "rare") return r.rare;
	if (c == "downtown") return r.downtown;
	if (c == "military") return r.military;
	if (c == "floor") return r.floor;
	if (c == "bestDays") return r.bestDays;
	return 0;
}

bool Met(const Milestone& m, const Record& r, int known, int allLearnable)
{
	if (std::string(m.id) == "learnall") return known >= allLearnable;
	return CountOf(r, m.counts) >= m.goal;
}

int RankOf(const std::vector<std::string>& done)
{
	int k = 0;
	const auto& S = Stages();
	while (k + 1 < static_cast<int>(S.size()) && std::all_of(S[k + 1].milestones.begin(), S[k + 1].milestones.end(), [&](const Milestone& m) { return Has(done, m.id); })) k++;
	return k;
}

std::vector<Amount> KitFor(int rank)
{
	std::vector<Amount> out;
	for (int i = 1; i <= rank && i < static_cast<int>(Stages().size()); i++)
		out.insert(out.end(), Stages()[i].kit.begin(), Stages()[i].kit.end());
	return out;
}

Noted Note(Record& r, int known)
{
	const int was = RankOf(r.done);
	r.learned = known;
	Noted out;
	for (const Stage& st : Stages())
		for (const Milestone& m : st.milestones)
			if (!Has(r.done, m.id) && Met(m, r, known, static_cast<int>(Learnable().size())))
			{
				r.done.push_back(m.id);
				out.finished.push_back(&m);
			}
	out.rank = RankOf(r.done);
	out.rankedUp = out.rank > was;
	return out;
}
}
}
