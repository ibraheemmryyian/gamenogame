// What the web client works out around the mixer (client/src/main.js, audio/index.js): whose feet are
// heard, what a surface is called, how tense things are, and where a passing or stopping bullet sounds.
// Plain C++; positions are the server's metres, y up.
#pragma once

#include "Z1Mixer.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace z1::audio
{
// feet: the server only says where bodies are, so steps are counted from the distance they cover
struct StepDue { Vec3 At; float Speed = 0; };
class Footsteps
{
public:
	float LongAt = 1.4f, ShortAt = 0.75f;        // metres per step: faster than 4 m/s, and otherwise
	void See(int32_t Id, const Vec3& At, float Speed);
	void Forget(int32_t Id) { Bodies.erase(Id); }
	void Clear() { Bodies.clear(); }
	// steps due now; those out of earshot or over Budget are dropped, as on the web
	std::vector<StepDue> Due(const Vec3& Ears, float Range, int Budget);
	const Vec3* Where(int32_t Id) const;
	std::vector<int32_t> Ids() const;
	std::vector<Vec3> All() const;

private:
	struct Body { Vec3 At; float Speed = 0, Walk = 0; };
	std::map<int32_t, Body> Bodies;
};

// your own step events don't say how fast you were going
int MoveFromSpeed(float MetresPerSecond);                 // 1 sneak, 2 walk, 3 run

// NodeFlagWater: standing in water. Building: "" outdoors, else its type. Ground: the map's surface byte.
std::string SurfaceName(bool Water, const std::string& Building, uint8_t Ground);
// what a bullet stopped by the world sounds like
std::string ImpactKind(const std::string& Building, float AboveGround, const std::string& Surface, bool NearCar);

// 1 in the middle of the city, 0 well outside it (game coordinates, origin at the map's centre)
float CityAt(float X, float Z);

// a tower block or house the dead are stirring in
struct Stirring { float Level = 0, CentreX = 0, CentreZ = 0, Size = 0; };
float Agitation(const std::vector<Stirring>& Places, float X, float Z);
float Tension(const HordeSummary& H, float Agitated, bool ShotLately, float Hp);

// a bullet from Origin along Dir (unit) that ends at Hit: where it passes your head, if near enough
bool WhizzAt(const Vec3& Origin, const Vec3& Dir, const Vec3& Hit, const Vec3& Ears, Vec3& Out);
// does a shot from Origin along Dir meet a standing body (feet positions) before Range?
bool HitsBody(const Vec3& Origin, const Vec3& Dir, float Range, const std::vector<Vec3>& Bodies);
}
