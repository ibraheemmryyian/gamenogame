// The small life of a place: which quiet sounds you hear around you and which small things float in the air there, from
// where you are, the hour, the weather and who is about. No server: nothing here changes the game, it only tells you
// things, such as crickets stopping when something walks past them. Plain C++, game space.
#pragma once
#include "Z1Wild.h"

namespace z1::wild
{
/** where the listener is and what it is like there. Shares are 0..1 of the ground within about 40 m */
struct Place
{
	double X = 0, Y = 0, Z = 0;
	double Hour = 12, Rain = 0, Wind = 0.2, Fog = 0;
	double Trees = 0;            // how wooded: 1 is a tree every ten metres
	double Water = 0, Paved = 0, Built = 0;
	bool Indoors = false;
	double Wet = 0;
	std::string Site;            // the kind of place this is on the map (village, works, quarry...), empty in open country
	double Danger = 0;           // zombies or gunfire near, 0..1: everything small goes quiet
};
/** one sound to play: a name for the audio folder and where from */
struct Voice { std::string Name; double X = 0, Y = 0, Z = 0; };

/** the names Voice can carry, and the server's cries: each needs a recipe in tools/lib/wild-sounds.mjs */
const std::vector<std::string>& VoiceNames();

class Air
{
public:
	/** Crowd holds x, z of everything that walks (people, the dead, large animals) and makes small things hush. Call a few times a second */
	void Listen(const Place& P, const std::vector<std::pair<double, double>>& Crowd, double Now, std::vector<Voice>& Out);
	/** something loud happened: birds and insects stop for a while */
	void Hush(double Now, double Seconds) { if (Now + Seconds > QuietUntil) QuietUntil = Now + Seconds; }
	/** how much each voice wants to be heard here, for tests: chances a second */
	static double Rate(const std::string& Name, const Place& P);
	void Clear();

private:
	struct Singer { std::string Name; double X, Y, Z, Next, Until; };
	std::vector<Singer> Singers;                 // crickets and frogs sit in one place and go on and on
	std::map<std::string, double> Next;
	double QuietUntil = 0;
	uint32_t Dice = 77;
	double Roll();
};

/** how many fireflies and butterflies are out, 0..1 */
double Fireflies(const Place& P);
double Butterflies(const Place& P);
/** one of them, wandering about its own spot near X, Z. Glow 0..1 for a firefly, wing angle in radians for a butterfly */
struct Drift { double X = 0, Up = 0, Z = 0, Yaw = 0, Beat = 0; };
Drift Wander(Mote Kind, int32_t Index, double CentreX, double CentreZ, double Reach, double Now);
}
