// Checks the graphics rules (sun, weather, surfaces, ground cover). Not part of the Unreal build.
#include "Z1Budget.h"
#include "Z1Landmark.h"
#include "Z1Profile.h"
#include <algorithm>
#include "Z1Sky.h"
#include "Z1Surface.h"
#include "Z1Scatter.h"
#include "Z1Models.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <sstream>

using namespace z1;

static long Checks = 0, Failures = 0;
static void Ok(bool Good, const char* What)
{
	++Checks;
	if (!Good) { if (++Failures <= 20) std::printf("FAIL %s\n", What); }
}

static void Sky()
{
	Ok(sky::SunElevation(13.0) > 55.0, "noon is high");
	Ok(sky::SunElevation(1.0) < -30.0, "night is low");
	Ok(std::fabs(sky::SunElevation(sky::SUNRISE)) < 1e-6 && std::fabs(sky::SunElevation(sky::SUNSET)) < 1e-6, "horizon at rise and set");
	const sky::Conditions Clear = sky::Preset(sky::Weather::Clear);
	Ok(sky::Compose(13.0, Clear).LightIntensity > 6.0, "bright noon");
	Ok(sky::Compose(1.0, Clear).Moon && sky::Compose(1.0, Clear).LightIntensity < 1.0, "moonlight");
	Ok(sky::Compose(1.0, Clear).LightPitch < 0.0, "moon shines down");
	Ok(sky::Compose(1.0, Clear).ShadowTint[2] > sky::Compose(1.0, Clear).ShadowTint[0], "night shadows lean blue");
	Ok(sky::Compose(13.0, Clear).HighlightTint[0] > sky::Compose(13.0, Clear).HighlightTint[2], "day light leans warm");
	const sky::Conditions Heavy = sky::Preset(sky::Weather::Overcast);
	Ok(sky::Compose(13.0, Clear).CloudHeightKm < sky::Compose(13.0, Heavy).CloudHeightKm, "more cloud, deeper layer");
	Ok(sky::Compose(13.0, Clear).CloudBottomKm > sky::Compose(13.0, Heavy).CloudBottomKm, "more cloud, lower layer");
	Ok(sky::Compose(19.8, Clear).MieScale > sky::Compose(13.0, Clear).MieScale, "a glow around the low sun");
	Ok(sky::Compose(1.0, Clear).SkyGlow < 0.6 && sky::Compose(13.0, Clear).SkyGlow > 0.99, "dim night sky");
	Ok(sky::Compose(13.0, Clear).FogColor[2] > 0.1 && sky::Compose(1.0, Clear).FogColor[2] > 0.01, "haze in clear weather");
	// no jumps: walk a whole day in small steps in every weather
	for (int W = 0; W < static_cast<int>(sky::Weather::Count); ++W)
	{
		const sky::Conditions C = sky::Preset(static_cast<sky::Weather>(W));
		sky::Look Last = sky::Compose(0.0, C);
		for (double H = 0.01; H < 24.0; H += 0.01)
		{
			const sky::Look L = sky::Compose(H, C);
			Ok(std::fabs(L.LightIntensity - Last.LightIntensity) < 0.15, "light changes smoothly");
			Ok(std::fabs(L.Night - Last.Night) < 0.05 && std::fabs(L.FogDensity - Last.FogDensity) < 0.002, "sky changes smoothly");
			Ok(L.ExposureMin <= L.ExposureMax && L.FogDensity > 0.0 && L.LightIntensity >= 0.0, "values in range");
			Last = L;
		}
		sky::Weather Back;
		Ok(sky::Parse(sky::Name(static_cast<sky::Weather>(W)), Back) && static_cast<int>(Back) == W, "weather names");
	}
	// weather: repeatable, all kinds turn up, and it arrives gradually
	int Seen[static_cast<int>(sky::Weather::Count)] = {};
	for (int B = 0; B < 800; ++B)
	{
		Ok(sky::Pick(1337, B) == sky::Pick(1337, B), "weather repeats");
		++Seen[static_cast<int>(sky::Pick(1337, B))];
	}
	for (const int N : Seen) Ok(N > 0, "every weather happens");
	sky::Conditions Last = sky::At(1337, 1, 0.0);
	for (double T = 0.005; T < 72.0; T += 0.005)
	{
		const sky::Conditions C = sky::At(1337, 1 + static_cast<int>(T / 24.0), std::fmod(T, 24.0));
		Ok(std::fabs(C.Cloud - Last.Cloud) < 0.03 && std::fabs(C.Rain - Last.Rain) < 0.03 && std::fabs(C.Fog - Last.Fog) < 0.03, "weather blends");
		Last = C;
	}
	sky::Clock Clock;
	Clock.Observe(23.99);
	Clock.Advance(10.0);
	Ok(Clock.Hour() > 0.0 && Clock.Hour() < 0.3, "clock wraps at midnight");
	Clock.Observe(Clock.Hour() + 0.2);
	const double Before = Clock.Hour();
	Clock.Advance(0.1);
	Ok(Clock.Hour() > Before && Clock.Hour() < Before + 0.05, "clock eases towards the server");
	Clock.Observe(12.0);
	Ok(std::fabs(Clock.Hour() - 12.0) < 1e-9, "clock jumps when far off");
}

static void Surfaces()
{
	using look::Shape;
	using look::Surface;
	auto Is = [](Shape S, float R, float G, float B, Surface Want, const char* What) { Ok(look::Classify(S, R, G, B) == Want, What); };
	// the colours in World/Z1Terrain.cpp, Z1WorldActor.cpp and Z1Buildings.cpp
	Is(Shape::Ground, 0.055f, 0.095f, 0.025f, Surface::Grass, "grass");
	Is(Shape::Ground, 0.13f, 0.12f, 0.105f, Surface::Rock, "rock");
	Is(Shape::Ground, 0.24f, 0.19f, 0.11f, Surface::Sand, "sand");
	Is(Shape::Ground, 0.025f, 0.025f, 0.028f, Surface::Asphalt, "asphalt");
	Is(Shape::Ground, 0.11f, 0.07f, 0.035f, Surface::Dirt, "dirt");
	Is(Shape::Ground, 0.16f, 0.16f, 0.155f, Surface::Pavement, "pavement");
	Is(Shape::Plane, 0.01f, 0.05f, 0.09f, Surface::Water, "water");
	Is(Shape::Cylinder, 0.07f, 0.04f, 0.02f, Surface::Bark, "bark");
	Is(Shape::Cylinder, 0.09f, 0.095f, 0.1f, Surface::Metal, "pole");
	Is(Shape::Cylinder, 0.25f, 0.02f, 0.01f, Surface::Paint, "hydrant");
	Is(Shape::Cone, 0.015f, 0.055f, 0.025f, Surface::Needles, "pine");
	Is(Shape::Cone, 0.012f, 0.04f, 0.022f, Surface::Needles, "fir");
	Is(Shape::Sphere, 0.05f, 0.11f, 0.02f, Surface::Leaves, "leaves");
	Is(Shape::Sphere, 0.16f, 0.15f, 0.14f, Surface::Stone, "stone");
	Is(Shape::Sphere, 0.012f, 0.012f, 0.014f, Surface::Paint, "bin bag");
	Is(Shape::Cube, 0.05f, 0.12f, 0.16f, Surface::Glass, "glass");
	Is(Shape::Cube, 0.09f, 0.045f, 0.02f, Surface::Trim, "door");
	// wall colours vary 0.85..1.15 by building
	for (float K = 0.85f; K <= 1.15f; K += 0.01f)
	{
		Is(Shape::Cube, 0.14f * K, 0.075f * K, 0.035f * K, Surface::WallWood, "cabin wall");
		Is(Shape::Cube, 0.3f * K, 0.14f * K, 0.09f * K, Surface::WallBrick, "apartment wall");
		Is(Shape::Cube, 0.28f * K, 0.2f * K, 0.15f * K, Surface::WallBrick, "highrise wall");
		Is(Shape::Cube, 0.32f * K, 0.27f * K, 0.2f * K, Surface::WallPlaster, "house wall");
		Is(Shape::Cube, 0.45f * K, 0.47f * K, 0.45f * K, Surface::WallConcrete, "hospital wall");
		Is(Shape::Cube, 0.1f * K, 0.13f * K, 0.17f * K, Surface::WallConcrete, "tower wall");
		Is(Shape::Cube, 0.22f * K, 0.24f * K, 0.26f * K, Surface::WallConcrete, "office wall");
		Is(Shape::Cube, 0.14f * K, 0.16f * K, 0.13f * K, Surface::WallConcrete, "warehouse wall");
	}
	Is(Shape::Cube, 0.12f, 0.11f, 0.1f, Surface::Floor, "floor");
	Is(Shape::Cube, 0.14f, 0.09f, 0.05f, Surface::WallWood, "fence");
}

static void Ground(const std::string& Dir)
{
	World W;
	W.Seed = 1337;
	std::ifstream F(Dir + "/height.bin", std::ios::binary);
	const std::vector<char> H((std::istreambuf_iterator<char>(F)), {});
	W.Height.assign(reinterpret_cast<const float*>(H.data()), reinterpret_cast<const float*>(H.data() + H.size()));
	Ok(W.Height.size() == static_cast<size_t>(TN) * TN, "height loads");
	size_t Total = 0, Biggest = 0;
	for (int32_t Tz = -20; Tz < 20; ++Tz)
	{
		for (int32_t Tx = -20; Tx < 20; ++Tx)
		{
			const auto A = scatter::Grow(W, nullptr, Tx, Tz, 1.0);
			Total += A.size();
			Biggest = A.size() > Biggest ? A.size() : Biggest;
			for (const scatter::Item& I : A)
			{
				Ok(I.X >= Tx * scatter::TILE && I.X < (Tx + 1) * scatter::TILE && I.Z >= Tz * scatter::TILE && I.Z < (Tz + 1) * scatter::TILE, "stays in its tile");
				Ok(I.Y >= WATER_Y + 0.6, "not under water");
			}
			if (Tx == 0 && Tz == 0)
			{
				const auto B = scatter::Grow(W, nullptr, Tx, Tz, 1.0);
				Ok(A.size() == B.size(), "grows the same twice");
				Ok(scatter::Grow(W, nullptr, Tx, Tz, 0.4).size() <= A.size(), "thins out");
			}
		}
	}
	Ok(Total > 10000, "something grows");
	scatter::Mesh M;
	scatter::Item Clump;
	Clump.Variant = 7;
	scatter::Blades(Clump, M);
	Ok(M.Vertices() == 30 && M.Index.size() == 54 && M.UV.size() == 60 && M.Tint.size() == 30, "a clump's blades");
	for (const int32_t I : M.Index) Ok(I >= 0 && I < M.Vertices(), "index in range");
	std::printf("ground cover: %.1f items per tile, most %zu\n", Total / 1600.0, Biggest);
}

static void Sound(const models::Mesh& M, double Lo, double Hi, const char* What)
{
	Ok(M.Triangles() > 0 && M.Tris.size() == M.Slots.size() * 3, What);
	for (const int32_t I : M.Tris) Ok(I >= 0 && I < static_cast<int32_t>(M.Verts.size()), What);
	for (const models::Vertex& V : M.Verts)
	{
		Ok(std::isfinite(V.X + V.Y + V.Z) && std::fabs(V.Nx * V.Nx + V.Ny * V.Ny + V.Nz * V.Nz - 1.0) < 1e-3, What);
		Ok(V.X >= Lo && V.X <= Hi && V.Y >= Lo && V.Y <= Hi, What);
	}
}

// the surface shader reads the weather values from the folder the start-up script writes: the numbers must agree
static std::string FileText(const std::string& FromTests)
{
	std::string Path = __FILE__;
	const size_t Cut = Path.find_last_of("/\\");
	std::ifstream In((Cut == std::string::npos ? std::string(".") : Path.substr(0, Cut)) + "/" + FromTests);
	std::stringstream Text;
	Text << In.rdbuf();
	return Text.str();
}

static void Versions()
{
	const std::string Python = "../Plugins/Z1Graphics/Content/Python/";
	const std::string Start = FileText(Python + "init_unreal.py");
	const size_t At = Start.find("\nVERSION = \"");
	Ok(At != std::string::npos, "the start-up script has a version");
	if (At == std::string::npos) return;
	const std::string V = Start.substr(At + 12, Start.find('"', At + 12) - At - 12);
	const std::string Surface = FileText(Python + "z1_surface.py");
	Ok(Surface.find("/Z1Graphics/Materials/V" + V + "/MPC_Z1_Weather") != std::string::npos, "same weather folder");
	Ok(Surface.find("-" + V + "\"\n") != std::string::npos, "rebuilt when the weather folder moves");
	Ok(FileText("../Source/Z1/Graphics/Z1Graphics.cpp").find("/Z1Graphics/Materials/V" + V + "/") != std::string::npos, "the game looks there");
	Ok(FileText("../Source/Z1/Graphics/Z1SkyModule.cpp").find("/Z1Graphics/Materials/V" + V + "/") != std::string::npos, "the sky looks there");
}

static void Places()
{
	// every kind of place the world has, so a new one cannot go dark unnoticed
	for (const char* Kind : {"camp", "raiders", "settlement", "village", "farm", "orchard", "lumber", "works", "quarry", "gas",
		"station", "hospital", "military", "airfield", "motel", "landing"})
	{
		places::Light Mark;
		Ok(places::LightFor(Kind, Mark) && Mark.Candela > 0.0 && Mark.Height > 0.0, "a place has its light");
	}
	places::Light Mark;
	Ok(!places::LightFor("city", Mark) && !places::LightFor("street", Mark), "the city is lit by its lamps");
	for (int I = 0; I < 400; ++I)
	{
		for (places::Motion Move : {places::Motion::Steady, places::Motion::Fire, places::Motion::Beacon})
		{
			const double B = places::Beat(Move, I * 0.037);
			Ok(B > 0.0 && B <= 1.0, "a light flickers within its strength");
		}
	}
}

static void Drying()
{
	// after rain the ground stays damp through the next block, with no drops landing on it
	int Seen = 0;
	for (int Block = 1; Block < 400; ++Block)
	{
		if (sky::Preset(sky::Pick(7, Block - 1)).Rain <= 0.1 || sky::Preset(sky::Pick(7, Block)).Rain > 0.1) continue;
		const double Hour = Block * sky::BLOCK_HOURS + 1.5;
		const sky::Conditions C = sky::At(7, static_cast<int>(Hour / 24.0), std::fmod(Hour, 24.0));
		Ok(C.Wet > 0.25 && C.Wet < 0.7, "still damp an hour and a half after");
		++Seen;
	}
	Ok(Seen > 0, "it rained and then stopped");
	Ok(sky::Compose(6.2, sky::Preset(sky::Weather::Clear)).FogColor[2] > sky::Compose(19.8, sky::Preset(sky::Weather::Clear)).FogColor[2], "morning is bluer than evening");
}

static void Profiling()
{
	profile::Run Run;
	std::vector<std::string> Commands;
	Run.Start(67.0, Commands);
	Ok(Run.Running() && Commands.empty(), "starts with everything on");
	// a machine where the clouds cost 2 ms and the trees 5
	std::vector<std::string> Off;
	bool bDone = false;
	for (int I = 0; I < 40000 && !bDone; ++I)
	{
		double Seconds = 0.018;
		if (Run.Now() == "clouds") Seconds = 0.016;
		if (Run.Now() == "trees, plants and other copies") Seconds = 0.013;
		std::vector<std::string> Said;
		bDone = Run.Tick(Seconds, Said);
		Off.insert(Off.end(), Said.begin(), Said.end());
	}
	Ok(bDone && !Run.Running(), "finishes");
	int Hidden = 0, Given = 0;
	for (const std::string& C : Off)
	{
		if (C.rfind("ShowFlag.", 0) == 0) (C.back() == '0' ? Hidden : Given) += 1;
	}
	Ok(Hidden > 10 && Hidden == Given, "everything switched off is switched back");
	Ok(!Off.empty() && std::find(Off.begin(), Off.end(), "r.ScreenPercentage 67") != Off.end(), "the resolution is put back");
	const std::string Report = Run.Report();
	Ok(Report.find("whole frame 18.0 ms") != std::string::npos, "says the whole frame");
	Ok(Report.find("clouds") != std::string::npos && Report.find("2.0 ms") != std::string::npos && Report.find("5.0 ms") != std::string::npos, "and what each cost");

	Run.Start(67.0, Commands);
	for (int I = 0; I < 300; ++I) { std::vector<std::string> Said; Run.Tick(0.018, Said); }
	Commands.clear();
	Run.Stop(Commands);
	Ok(!Run.Running() && Commands.size() == 1, "stopping puts back what was off");
}

static void Budget()
{
	for (int Level = 1; Level < 4; ++Level)
	{
		const budget::Extras Less = budget::For(Level - 1), More = budget::For(Level);
		Ok(More.StreetLights > Less.StreetLights && More.RoomLights > Less.RoomLights && More.Litter > Less.Litter, "a higher level gets more");
	}
	budget::Governor G;
	Ok(G.Step(budget::TARGET, 0.67) == 0.67, "starts at what was asked");
	for (int I = 0; I < 600; ++I) G.Step(1.0 / 40.0, 0.67);
	Ok(G.Scale() < 0.6 && G.Scale() >= budget::LOWEST_SCALE, "long frames lower the resolution");
	for (int I = 0; I < 3000; ++I) G.Step(1.0 / 30.0, 0.67);
	Ok(G.Scale() == budget::LOWEST_SCALE, "never below the floor");
	for (int I = 0; I < 20000; ++I) G.Step(1.0 / 70.0, 0.67);
	Ok(G.Scale() == 0.67, "comes back, and no further than asked");
	const double Before = G.Scale();
	G.Step(2.0, 0.67);
	Ok(G.Scale() == Before, "a hitch is ignored");
	Ok(G.Step(1.0 / 30.0, 0.4) == 0.4, "a lower choice of the player's is left alone");
}

static void Models()
{
	using models::TreeKind;
	const double Height[4] = {1500, 1650, 1200, 900};
	for (int K = 0; K < 4; ++K)
	{
		for (int V = 0; V < 3; ++V)
		{
			int Last = 1000000;
			for (int Lod = 0; Lod < 3; ++Lod)
			{
				const models::Mesh M = models::Tree(static_cast<TreeKind>(K), V, Lod);
				Sound(M, -700, 700, "tree");
				double Top = 0;
				bool Bark = false, Leaf = false;
				for (const models::Vertex& P : M.Verts) Top = P.Z > Top ? P.Z : Top;
				for (const uint8_t S : M.Slots) { Bark = Bark || S == 0; Leaf = Leaf || S == 1; }
				Ok(Bark && (Leaf || K == 3), "both materials at every level");
				Ok(Top > Height[K] * 0.8 && Top < Height[K] * 1.2, "tree height");
				Ok(M.Triangles() < Last, "lighter further away");
				Last = M.Triangles();
				if (V == 0) std::printf("tree %d lod %d: %d triangles, top %.0f\n", K, Lod, M.Triangles(), Top);
			}
		}
	}
	Sound(models::Bush(0), -100, 100, "bush");
	Sound(models::Fern(0), -100, 100, "fern");
	Sound(models::Rock(0), -100, 100, "rock");
	for (const models::Mesh& M : {models::Person(models::Figure::Whole), models::Person(models::Figure::Upper), models::Person(models::Figure::Lower),
		models::Lying(), models::Arm(), models::Hair(), models::SoftBox(), models::CarBody(), models::CarCab()})
	{
		Sound(M, -56, 56, "fits the cube");
	}
}

int main(int Argc, char** Argv)
{
	Sky();
	Budget();
	Places();
	Drying();
	Profiling();
	Versions();
	Surfaces();
	Models();
	Ground(Argc > 1 ? Argv[1] : ".");
	std::printf("graphics: %ld checks, %ld failed\n", Checks, Failures);
	return Failures ? 1 : 0;
}
