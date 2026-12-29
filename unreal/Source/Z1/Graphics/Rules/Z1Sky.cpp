#include "Z1Sky.h"
#include <cmath>

namespace z1::sky
{
namespace
{
	constexpr double PI_ = 3.14159265358979323846;

	double Clamp01(double V) { return V < 0 ? 0 : (V > 1 ? 1 : V); }
	double Lerp(double A, double B, double T) { return A + (B - A) * T; }
	double Smooth(double Edge0, double Edge1, double V)
	{
		const double T = Clamp01((V - Edge0) / (Edge1 - Edge0));
		return T * T * (3 - 2 * T);
	}
	double Wrap24(double H)
	{
		H = std::fmod(H, 24.0);
		return H < 0 ? H + 24.0 : H;
	}
	uint32_t Hash(uint32_t A, uint32_t B)
	{
		uint32_t H = A * 0x9E3779B1u ^ (B + 0x7F4A7C15u);
		H ^= H >> 16;
		H *= 0x85EBCA6Bu;
		H ^= H >> 13;
		H *= 0xC2B2AE35u;
		return H ^ (H >> 16);
	}
}

Conditions Preset(Weather W)
{
	switch (W)
	{
	case Weather::Cloudy:   return {0.45, 0.10, 0.0, 0.40, 0.0};
	case Weather::Overcast: return {0.80, 0.30, 0.0, 0.35, 0.1};
	case Weather::Fog:      return {0.35, 1.00, 0.0, 0.10, 0.35};
	case Weather::Rain:     return {0.90, 0.45, 0.65, 0.55, 0.85};
	case Weather::Storm:    return {1.00, 0.55, 1.00, 1.00, 1.0};
	default:                return {0.18, 0.04, 0.0, 0.25, 0.0};
	}
}

const char* Name(Weather W)
{
	static const char* Names[] = {"clear", "cloudy", "overcast", "fog", "rain", "storm"};
	const int I = static_cast<int>(W);
	return I >= 0 && I < static_cast<int>(Weather::Count) ? Names[I] : "clear";
}

bool Parse(const std::string& Text, Weather& Out)
{
	for (int I = 0; I < static_cast<int>(Weather::Count); ++I)
	{
		if (Text == Name(static_cast<Weather>(I)))
		{
			Out = static_cast<Weather>(I);
			return true;
		}
	}
	return false;
}

Weather Pick(uint32_t Seed, int64_t Block)
{
	const uint32_t Roll = Hash(Seed, static_cast<uint32_t>(Block)) % 100u;
	const double StartHour = Wrap24(static_cast<double>(Block) * BLOCK_HOURS);
	// misty mornings
	if (StartHour >= 3.0 && StartHour < 9.0 && Roll < 40) return Weather::Fog;
	if (Roll < 40) return Weather::Clear;
	if (Roll < 62) return Weather::Cloudy;
	if (Roll < 74) return Weather::Overcast;
	if (Roll < 80) return Weather::Fog;
	if (Roll < 93) return Weather::Rain;
	return Weather::Storm;
}

// the server plays by the same weather (shared/weather.js): change both, wildlife_test.cpp compares them
Conditions At(uint32_t Seed, int Day, double Hour)
{
	const double Total = static_cast<double>(Day) * 24.0 + Hour;
	const int64_t Block = static_cast<int64_t>(std::floor(Total / BLOCK_HOURS));
	const double Into = Total - static_cast<double>(Block) * BLOCK_HOURS;
	Conditions Now = Preset(Pick(Seed, Block));
	const Conditions Before = Preset(Pick(Seed, Block - 1));
	if (Into < CHANGE_HOURS)
	{
		const double T = Smooth(0.0, CHANGE_HOURS, Into);
		Now = {Lerp(Before.Cloud, Now.Cloud, T), Lerp(Before.Fog, Now.Fog, T), Lerp(Before.Rain, Now.Rain, T),
			Lerp(Before.Wind, Now.Wind, T), Lerp(Before.Wet, Now.Wet, T)};
	}
	// the ground takes its time to dry after rain. Kept under 0.7: above that the materials draw drops landing.
	if (Before.Rain > 0.1) Now.Wet = std::fmax(Now.Wet, 0.65 * (1.0 - Into / BLOCK_HOURS));
	return Now;
}

double SunElevation(double Hour)
{
	Hour = Wrap24(Hour);
	const double DayHours = SUNSET - SUNRISE;
	if (Hour >= SUNRISE && Hour <= SUNSET) return std::sin((Hour - SUNRISE) / DayHours * PI_) * 56.0;
	const double Since = Wrap24(Hour - SUNSET);
	return -std::sin(Since / (24.0 - DayHours) * PI_) * 40.0;
}

Look Compose(double Hour, const Conditions& C)
{
	Hour = Wrap24(Hour);
	Look L;
	L.Elevation = SunElevation(Hour);
	const double Day = Smooth(-6.0, 8.0, L.Elevation);
	L.Night = 1.0 - Day;
	// low sun: warm, long shadows, haze that catches it
	const double Golden = Smooth(-4.0, 2.0, L.Elevation) * (1.0 - Smooth(8.0, 28.0, L.Elevation));
	const double Grey = Smooth(0.3, 0.95, C.Cloud);

	L.Moon = L.Elevation < -6.0;
	if (!L.Moon)
	{
		// sunrise in the east (+X), noon in the south (game +z, UE +Y), sunset in the west
		const double Across = Clamp01((Hour - SUNRISE) / (SUNSET - SUNRISE));
		L.LightYaw = 180.0 + 180.0 * Across;
		L.LightPitch = -L.Elevation;
		const double Up = Smooth(-3.0, 10.0, L.Elevation);
		L.LightIntensity = 9.0 * Up * Lerp(1.0, 0.12, Grey);
		const double Warm = 1.0 - Smooth(0.0, 25.0, L.Elevation);
		L.LightColor[0] = 1.0;
		L.LightColor[1] = Lerp(0.96, 0.90, Warm);
		L.LightColor[2] = Lerp(0.91, 0.82, Warm);
		for (int I = 0; I < 3; ++I) L.LightColor[I] = Lerp(L.LightColor[I], I == 2 ? 0.95 : 0.88, Grey);
	}
	else
	{
		L.LightYaw = 60.0;
		L.LightPitch = -38.0;
		L.LightIntensity = 0.6 * Smooth(6.0, 14.0, -L.Elevation) * Lerp(1.0, 0.25, Grey);
		L.LightColor[0] = 0.45;
		L.LightColor[1] = 0.58;
		L.LightColor[2] = 0.90;
	}
	L.LightShafts = L.Moon ? 0.0 : (0.08 + 0.30 * Golden) * (1.0 - Grey);
	L.Volumetric = 1.0 + 2.5 * Golden + 1.5 * C.Fog;

	// well above 1 so the side away from the sun is shaded, not black
	// the night sky is drawn dim, so moonlit ground is not lost against it; the sky light makes that dimness back
	L.SkyGlow = Lerp(0.4, 1.0, Day);
	L.SkyLight = Lerp(2.6, 1.6, Day) * Lerp(1.0, 1.35, Grey * Day);

	// fog thickens at night, around dawn and with the weather
	const double Dawn = std::exp(-std::pow((Hour - 6.2) / 1.4, 2.0));
	L.FogDensity = 0.008 + 0.075 * C.Fog * C.Fog + 0.014 * Dawn + 0.002 * L.Night + 0.012 * C.Rain;
	// at dawn it lies low, in the hollows and over the water
	L.FogFalloff = Lerp(Lerp(0.08, 0.035, C.Fog), 0.16, Dawn * (1.0 - C.Fog));
	// the sky atmosphere already tints the fog; this adds the grey of cloud and mist
	const double Haze = Clamp01(0.25 * Grey + 0.75 * C.Fog) * Lerp(0.02, 0.45, Day);
	// clear air has its own blue haze, so near and far read apart; warm when the sun is low
	const double ByDay[3] = {0.13, 0.17, 0.24}, ByNight[3] = {0.008, 0.015, 0.032};
	// a morning is rose and grey, an evening amber, so the two are not taken for each other
	const double Morning[3] = {0.23, 0.18, 0.22}, Evening[3] = {0.29, 0.17, 0.09};
	const double* Low = Hour < 12.0 ? Morning : Evening;
	const double Weathered[3] = {0.90, 0.96, 1.05};
	for (int I = 0; I < 3; ++I)
	{
		const double Air = Lerp(Lerp(ByNight[I], ByDay[I], Day), Low[I], 0.6 * Golden);
		L.FogColor[I] = Air * (1.0 - 0.5 * Grey) + Haze * Weathered[I];
	}

	// low enough by day that shade under trees and indoors can still be opened up
	L.ExposureMin = Lerp(0.03, 0.08, Day);
	// at night the eye may not stop down far for a bright sky or a lamp, or everything else goes black
	L.ExposureMax = Lerp(0.14, 4.0, Day);
	L.ExposureBias = 0.25 * Day - 0.35 * C.Cloud * Day + 0.5 * L.Night + 0.25 * Golden;
	L.FilmToe = Lerp(0.42, 0.30, L.Night);
	L.WhiteTemp = Lerp(7100.0, 6300.0, Golden) - 900.0 * L.Night - 300.0 * Grey * Day;
	// muted greens and a cold, flat look in bad weather and at night
	L.Saturation = 1.02 - 0.02 * Golden - 0.18 * Grey - 0.20 * L.Night;
	L.Contrast = 1.06 - 0.05 * C.Fog + 0.03 * L.Night;
	// thicker air when the sun is low makes the glow around it; mist thickens it at any hour
	L.MieScale = 0.004 + 0.008 * Golden * (1.0 - Grey) + 0.012 * C.Fog;
	L.CloudBottomKm = Lerp(4.5, 1.4, Smooth(0.1, 0.9, C.Cloud));
	L.CloudHeightKm = Lerp(0.7, 4.0, Smooth(0.1, 0.9, C.Cloud));
	// by day cool shadows under warm light; a stronger split when the sun is low; a blue night; bad weather stays flat
	const double ShadowDay[3] = {0.95, 1.00, 1.05}, ShadowLow[3] = {0.91, 0.98, 1.10}, ShadowNight[3] = {0.90, 0.97, 1.12};
	const double LightDay[3] = {1.03, 1.00, 0.95}, LightLow[3] = {1.08, 1.00, 0.90}, LightNight[3] = {0.96, 0.99, 1.06};
	for (int I = 0; I < 3; ++I)
	{
		const double Shadow = Lerp(Lerp(ShadowDay[I], ShadowLow[I], Golden), ShadowNight[I], L.Night);
		const double Light = Lerp(Lerp(LightDay[I], LightLow[I], Golden), LightNight[I], L.Night);
		L.ShadowTint[I] = Lerp(Shadow, 1.0, 0.7 * Grey);
		L.HighlightTint[I] = Lerp(Light, 1.0, 0.7 * Grey);
	}
	return L;
}

void Clock::Observe(double ServerHour)
{
	ServerHour = Wrap24(ServerHour);
	double Diff = ServerHour - Now;
	if (Diff > 12.0) Diff -= 24.0;
	if (Diff < -12.0) Diff += 24.0;
	if (!Seen || std::fabs(Diff) > 0.5)
	{
		Now = ServerHour;
		Error = 0.0;
	}
	else Error = Diff;
	Seen = true;
}

void Clock::Advance(double Seconds)
{
	const double Share = Clamp01(Seconds * 0.5);
	const double Fix = Error * Share;
	Error -= Fix;
	Now = Wrap24(Now + Seconds * 24.0 / DAY_LENGTH + Fix);
}
}
