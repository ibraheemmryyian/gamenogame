// What a survivor keeps between lives: recipes, skills and the road of ranks. A port of shared/progress.js.
#pragma once
#include <string>
#include <vector>
#include "Z1Tables.h"

namespace z1
{
namespace loot
{
constexpr double KeepOnDeath = 0.5; // share of skill experience kept when you die

int MaxLevel();
int LevelOf(double xp);
/** 0..1 towards the next level (1 at the top) */
double ToNext(double xp);
inline double ScavExtra(int l) { return l * 0.05; }      // chance of a bonus common find per search
inline double CraftTime(int l) { return 1 - l * 0.06; }  // craft and repair time factor
inline double RepairBonus(int l) { return l * 5; }       // extra condition per repair kit
inline double MedHeal(int l) { return 1 + l * 0.08; }    // healing factor
inline double MedTime(int l) { return 1 - l * 0.05; }    // treatment time factor

struct Record
{
	int deaths = 0, searched = 0, made = 0, mended = 0, learned = 0, rare = 0, downtown = 0, military = 0, floor = 0;
	double bestDays = 0, totalDays = 0;
	std::vector<std::string> built, done;
};
struct SkillXp { double scav = 0, craft = 0, med = 0; };

/** the number a milestone counts */
double CountOf(const Record& r, const std::string& counts);
bool Met(const Milestone& m, const Record& r, int known, int allLearnable);
/** rank index: stages whose milestones are all done, counted from the start without gaps */
int RankOf(const std::vector<std::string>& done);
/** the kit a fresh start gets at this rank: everything earned on the way */
std::vector<Amount> KitFor(int rank);
struct Noted { std::vector<const Milestone*> finished; int rank = 0; bool rankedUp = false; };
/** after the record changed, see which milestones on the road that finishes */
Noted Note(Record& r, int known);
}
}
