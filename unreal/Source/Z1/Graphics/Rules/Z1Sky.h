// Day, night and weather as numbers: where the sun is, what the sky does, how the picture is graded. Plain C++.
// The server has no weather, so it is worked out from the world seed and the game clock: every client sees the same.
#pragma once
#include <cstdint>
#include <string>

namespace z1::sky
{
// the server calls it dark before 6 and after 20.5 (server/game/sim.js), so the sun is up a little either side
constexpr double SUNRISE = 5.5;
constexpr double SUNSET = 20.5;
constexpr double DAY_LENGTH = 1800.0;          // real seconds per game day (shared/constants.js DAY_SECONDS)
constexpr double BLOCK_HOURS = 3.0;            // one kind of weather lasts this long
constexpr double CHANGE_HOURS = 0.75;          // and takes this long to arrive

enum class Weather : uint8_t { Clear, Cloudy, Overcast, Fog, Rain, Storm, Count };

/** what the weather is doing, each 0..1 */
struct Conditions
{
	double Cloud = 0, Fog = 0, Rain = 0, Wind = 0, Wet = 0;
};

/** everything the renderer sets for a given time and weather */
struct Look
{
	double Elevation = 0;                      // of the sun, degrees
	bool Moon = false;                         // the one directional light is the moon
	double LightPitch = 0, LightYaw = 0;       // UE degrees: the way the light travels
	double LightIntensity = 0;
	double LightColor[3] = {1, 1, 1};
	double LightShafts = 0;
	double Volumetric = 1;                     // how strongly the light shows in fog
	double SkyLight = 1;
	double Night = 0;                          // 0 day, 1 night
	double FogDensity = 0, FogFalloff = 0;
	double FogColor[3] = {0, 0, 0};
	double ExposureMin = 0.1, ExposureMax = 4, ExposureBias = 0;
	double SkyGlow = 1;                        // how bright the sky itself is drawn
	double FilmToe = 0.4;                      // lower lifts the darkest parts (Unreal's own is 0.55)
	double WhiteTemp = 6500, Saturation = 1, Contrast = 1;
	// the grade: what the dark and the bright parts of the picture are multiplied by
	double ShadowTint[3] = {1, 1, 1};
	double HighlightTint[3] = {1, 1, 1};
	// the air: how much it scatters forward around the sun (Unreal's clear day is 0.004)
	double MieScale = 0.004;
	// the cloud layer, kilometres: a thin high one gives scattered clouds, a deep low one a closed sky
	double CloudBottomKm = 4, CloudHeightKm = 1;
};

Conditions Preset(Weather W);
const char* Name(Weather W);
bool Parse(const std::string& Text, Weather& Out);
/** the weather of one block of BLOCK_HOURS; Block counts from day 0, hour 0 */
Weather Pick(uint32_t Seed, int64_t Block);
/** the blended conditions at a moment */
Conditions At(uint32_t Seed, int Day, double Hour);
double SunElevation(double Hour);
Look Compose(double Hour, const Conditions& C);

/** a smooth game clock between the server's time messages */
class Clock
{
public:
	/** the server said it is this hour */
	void Observe(double ServerHour);
	void Advance(double Seconds);
	double Hour() const { return Now; }

private:
	double Now = 9.0, Error = 0.0;
	bool Seen = false;
};
}
