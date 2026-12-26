// World events on the client, as plain C++. The server decides everything (server/game/events.js); this is what
// the player is told and can reach for. Port of client/src/events.js, shared/events.js legPos and the flying in
// client/src/render/events.js. Positions are the server's: metres, y up.
#pragma once

#include <map>
#include <string>
#include <vector>

namespace z1::events
{
constexpr double PryReach = 2.4;
constexpr double HerdShow = 650, FarShow = 1600;
constexpr double PryHold = 0.3;                  // seconds E is held before prying starts

struct Leg { double X0 = 0, Z0 = 0, X1 = 0, Z1 = 0, Dur = 0; };
struct Spot { double X = 0, Z = 0, Yaw = 0; int Leg = 0; bool Done = false; };
// where a helicopter is, At seconds after the first leg began; false when there are no legs
bool LegPos(const std::vector<Leg>& Legs, double At, Spot& Out);

struct Event
{
	int Id = 0;
	std::string Kind, Phase, Name, Text;         // kind: drop, herd, truce, stash
	double X = 0, Y = 0, Z = 0, R = 0, Ends = 0;
	bool Open = false, Crash = false;
	int Floor = 0;
	double Flare = 0;                            // seconds of flare left when the message arrived
	std::vector<Leg> Legs;                       // only while the helicopter is flying
	double At = 0;                               // seconds into the flight when the message arrived
	double Recv = 0;                             // local time it arrived
};

struct News { bool Say = false, Toll = false; std::string Tone; };   // tone: "", "warn" or "bad"
struct Mark
{
	std::string Key, Label;
	double X = 0, Z = 0, R = 0, Near = 0;        // Near: shown within this many metres (0 = FarShow)
	bool Strong = false, Moving = false;
};
struct Target { bool Found = false; int Id = 0; std::string Kind, Name; };

class Store
{
public:
	std::map<int, Event> All;                    // by id; ids only grow

	// Quiet: from a welcome, announce nothing. A herd says where it is every few seconds; only news is announced.
	News Set(Event E, double Now, bool Quiet = false);
	void Gone(int Id) { All.erase(Id); }
	void Welcome(const std::vector<Event>& List, double Now);
	const Event* Find(int Id) const;

	bool Heli(const Event& E, double Now, Spot& Out) const;
	std::vector<Mark> Marks(double Now) const;
	// the crate or lockbox within reach of the player and in front of the camera
	Target Reach(double Px, double Py, double Pz, double CamX, double CamZ, double DirX, double DirZ) const;
};

double PrySeconds(const std::string& Kind);      // 0 when it cannot be pried

// the helicopter as it is drawn: height and attitude as well as where
struct Flight
{
	std::vector<Leg> Legs;
	double At = 0, LegTime = 0;                  // seconds into the flight, and when that was true
	bool Flown = false;                          // gone over the edge; do not bring it back
};
struct Pose { bool Visible = false, Gone = false, Wrecked = false; double X = 0, Z = 0, Yaw = 0, Alt = 0, Pitch = 0, Roll = 0; };
Pose Fly(const Flight& F, double Now, bool Crash);
// keep the legs the server sent; if we joined after it went down, make just the wreck
void Follow(Flight& F, const Event& E, double Now);

// prying: the server does it, this is the bar on screen. False once it is over or walked away from.
struct Pry
{
	int Id = 0;
	std::string Label;
	double T = 0, Dur = 0;
	bool Active() const { return Dur > 0; }
	void Start(int NewId, const std::string& Kind, double Seconds);
	bool Step(double Dt, double Speed);
	void Stop() { Dur = 0; T = 0; }
	double Fraction() const { return Dur > 0 ? T / Dur : 0; }
};
}
