#include "Z1Soundscape.h"

#include <algorithm>
#include <cmath>

namespace z1::audio
{
namespace
{
	float Length(float X, float Y, float Z) { return std::sqrt(X * X + Y * Y + Z * Z); }
}

void Footsteps::See(int32_t Id, const Vec3& At, float Speed)
{
	const auto Found = Bodies.find(Id);
	if (Found == Bodies.end())
	{
		Bodies.emplace(Id, Body{At, Speed, 0});
		return;
	}
	Body& B = Found->second;
	const float Moved = std::hypot(At.X - B.At.X, At.Z - B.At.Z);
	if (Moved < 6.f) B.Walk += Moved;            // further than that is a jump, not walking
	B.At = At;
	B.Speed = Speed;
}

std::vector<StepDue> Footsteps::Due(const Vec3& Ears, float Range, int Budget)
{
	std::vector<StepDue> Out;
	for (auto& Pair : Bodies)
	{
		Body& B = Pair.second;
		if (B.Walk < (B.Speed > 4 ? LongAt : ShortAt)) continue;
		B.Walk = 0;
		if (static_cast<int>(Out.size()) < Budget && std::hypot(B.At.X - Ears.X, B.At.Z - Ears.Z) < Range)
			Out.push_back({B.At, B.Speed});
	}
	return Out;
}

const Vec3* Footsteps::Where(int32_t Id) const
{
	const auto Found = Bodies.find(Id);
	return Found == Bodies.end() ? nullptr : &Found->second.At;
}

std::vector<int32_t> Footsteps::Ids() const
{
	std::vector<int32_t> Out;
	Out.reserve(Bodies.size());
	for (const auto& Pair : Bodies) Out.push_back(Pair.first);
	return Out;
}

std::vector<Vec3> Footsteps::All() const
{
	std::vector<Vec3> Out;
	Out.reserve(Bodies.size());
	for (const auto& Pair : Bodies) Out.push_back(Pair.second.At);
	return Out;
}

int MoveFromSpeed(float MetresPerSecond) { return MetresPerSecond < 2.2f ? 1 : (MetresPerSecond < 4.3f ? 2 : 3); }

std::string SurfaceName(bool Water, const std::string& Building, uint8_t Ground)
{
	if (Water) return "water";
	if (!Building.empty()) return Building == "cabin" || Building == "house" || Building == "barn" ? "wood" : "concrete";
	if (Ground == 1 || Ground == 2) return "asphalt";
	if (Ground == 3) return "dirt";
	return Ground == 4 ? "concrete" : "grass";
}

std::string ImpactKind(const std::string& Building, float AboveGround, const std::string& Surface, bool NearCar)
{
	if (!Building.empty()) return Building == "cabin" || Building == "house" || Building == "barn" ? "wood" : "hard";
	if (AboveGround < 0.25f)
	{
		if (Surface == "asphalt" || Surface == "concrete") return "hard";
		return Surface == "water" ? "water" : "dirt";
	}
	// above open ground: a car, a tree or something built
	return NearCar ? "metal" : "wood";
}

float CityAt(float X, float Z)
{
	// shared/worldgen.js CITY: a 392 m square. These are world coordinates, which did not move when the map grew
	constexpr float MidX = 606.f + 196.f - 768.f, MidZ = 526.f + 196.f - 768.f;
	return std::clamp(1.25f - std::hypot(X - MidX, Z - MidZ) / 420.f, 0.f, 1.f);
}

float Agitation(const std::vector<Stirring>& Places, float X, float Z)
{
	float Out = 0;
	for (const Stirring& P : Places)
	{
		const float D = std::max(0.f, std::hypot(P.CentreX - X, P.CentreZ - Z) - P.Size / 2);
		Out = std::max(Out, P.Level * std::clamp(1.05f - D / 190.f, 0.f, 1.f));
	}
	return Out;
}

float Tension(const HordeSummary& H, float Agitated, bool ShotLately, float Hp)
{
	return std::clamp(H.Near / 5.f * 0.55f + H.Mid / 22.f * 0.45f + Agitated * 0.55f
		+ (ShotLately ? 0.12f : 0.f) + (Hp < 30 ? 0.15f : 0.f), 0.f, 1.f);
}

bool WhizzAt(const Vec3& Origin, const Vec3& Dir, const Vec3& Hit, const Vec3& Ears, Vec3& Out)
{
	const float T = (Ears.X - Origin.X) * Dir.X + (Ears.Y - Origin.Y) * Dir.Y + (Ears.Z - Origin.Z) * Dir.Z;
	const float Flight = Length(Hit.X - Origin.X, Hit.Y - Origin.Y, Hit.Z - Origin.Z);
	if (T < 4 || T > Flight) return false;
	Out = {Origin.X + Dir.X * T, Origin.Y + Dir.Y * T, Origin.Z + Dir.Z * T};
	return Length(Out.X - Ears.X, Out.Y - Ears.Y, Out.Z - Ears.Z) < 2.4f;
}

bool HitsBody(const Vec3& Origin, const Vec3& Dir, float Range, const std::vector<Vec3>& Bodies)
{
	const float Flat = Dir.X * Dir.X + Dir.Z * Dir.Z;
	if (Flat < 1e-6f) return false;
	for (const Vec3& B : Bodies)
	{
		// closest approach on the ground plan, then the height there
		const float T = ((B.X - Origin.X) * Dir.X + (B.Z - Origin.Z) * Dir.Z) / Flat;
		if (T < 0 || T > Range) continue;
		if (std::hypot(Origin.X + Dir.X * T - B.X, Origin.Z + Dir.Z * T - B.Z) > 0.42f) continue;
		const float Y = Origin.Y + Dir.Y * T;
		if (Y >= B.Y && Y <= B.Y + 1.85f) return true;
	}
	return false;
}
}
