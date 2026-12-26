// The abandoned cars: parked where worldgen left them, resting on their four wheels, solid to walk into and
// searchable. There is no driving: the web game has none and it has not been decided.
// Search rules port server/game/loot.js car(); the pose ports carPose in client/src/render/scenery.js.
#pragma once
#include <array>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>
#include "../../Core/Rules/Z1World.h"
#include "../../Building/Rules/Z1Math.h"
#include "../../Loot/Rules/Z1Inventory.h"
#include "../../Loot/Rules/Z1LootRules.h"

namespace z1
{
namespace cars
{
constexpr double PromptReach = 3.2;  // a car is offered within this of the eye
constexpr double PromptSlack = 1.7;  // how far off the crosshair it may be
constexpr double ServerReach = 3.6;  // further than this is "Too far away"
constexpr double HoldSeconds = 1.5;  // the use key is held this long to search
constexpr double Restock = 3600;     // a car fills again after twice this
constexpr double AlarmSeconds = 25;
constexpr double MaxTiltDeg = 24;

struct Spec { const char* model; double length, halfWidth, wheelRadius, height; };
const std::vector<Spec>& Specs(); // generated from tools/models/cars.mjs
const std::vector<std::array<double, 3>>& Paint();
const Spec& SpecOf(const std::string& model);

struct Car
{
	int id = 0; // the index the server's interact {kind: "car", id} uses
	std::string model;
	double x = 0, y = 0, z = 0, rot = 0;
	int tint = 0;
	bool alarm = false;
};

struct Pose
{
	Vec3 right, up, forward; // the car's axes in world space
	double y = 0, ground = 0, tilt = 0;
};
using HeightFn = std::function<double(double x, double z)>;
/** how a parked car sits on the ground: size = {width, height, length} */
Pose PoseOf(const HeightFn& height, double x, double z, double rot, const std::array<double, 3>& size);
std::array<double, 3> SizeOf(const Spec& s);

/** ground cells a car stands on (same footprint the server blocks) */
std::vector<int> Cells(const World& w, const Car& c);

/** how the use prompt weighs a car: -1 when out of reach or off the crosshair, else lower is better */
double PromptScore(const Vec3& eye, const Vec3& camera, const Vec3& dir, const Car& c);

struct Searched
{
	std::string why;               // empty = searched
	std::vector<loot::Find> finds; // empty = "Nothing useful"
	bool setOffAlarm = false;
};
/** who has been searched and whose alarm is going: the server's rules */
class Yard
{
public:
	/** now = server seconds */
	Searched Search(uint32_t seed, const Car* car, double playerX, double playerY, double playerZ, double now);
	/** a knock or a shot: true when the alarm starts */
	bool Alarm(const Car& c, double now);
	bool AlarmDead(int id, double now) const;
	bool AlreadySearched(int id, double now) const;

private:
	std::unordered_map<int, double> Searched_, AlarmUntil_;
};
}
}
