// The wild things between the server's messages and the screen: where each animal and bird is right now and how it holds
// itself. Port of nothing: the server says where and what (shared/wildlife.js), this decides how it looks. Plain C++.
// Game space (metres, y up) for positions; poses come out in Unreal's space (centimetres, z up).
#pragma once
#include "Z1WildModels.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace z1::wild
{
/** shared/wildlife.js BEAST and BIRD */
enum class Doing : uint8_t { Graze, Walk, Alert, Run, Threat, Rest, Bite };
enum class Flock : uint8_t { Perch, Feed, Fly, Circle, Swim };

/** three axes and an origin: what FMatrix takes */
struct Axes
{
	V3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1}, O;
	V3 Turn(const V3& P) const;                 // a direction
	V3 At(const V3& P) const;                   // a point
	Axes operator*(const Axes& Inner) const;    // Inner is given in this one's space
};
/** Yaw turns +X towards +Y, Pitch lifts +X, Roll drops the +Y side; radians */
Axes Turned(double Yaw, double Pitch, double Roll, const V3& O = {}, double Scale = 1);

using Height = std::function<double(double X, double Z)>;   // game metres

// ------------------------------------------------------------------------------------------------ animals
struct Animal
{
	int32_t Id = 0;
	Beast Kind = Beast::Deer;
	Doing State = Doing::Graze;
	double X = 0, Z = 0, Yaw = 0, Speed = 0;    // smoothed, as drawn; Yaw is the game's
	double Size = 1;
	int32_t Variant = 0;
	double Phase = 0;                           // of the gait, 0..1
	double Mood[7] = {1, 0, 0, 0, 0, 0, 0};     // how much of each state shows: they blend into one another
	double Look = 0;                            // of the head to the side, radians
	double Slope = 0;                           // of the ground along the body, radians
	double Y = 0;                               // of the ground, metres
	// what the server last said
	double Tx = 0, Tz = 0, Tyaw = 0, Tspeed = 0, Heard = 0;
	double Stepped = 0;                         // for hoofbeats: metres since the last one
};
/** a hoofbeat or a pad on the ground, for the ears */
struct Footfall { Beast Kind; double X = 0, Y = 0, Z = 0, Speed = 0; };

class Herd
{
public:
	/** the numbers of one `fauna` message, seven to an animal */
	void Hear(const std::vector<int32_t>& List, double Now);
	void Update(double Now, double Dt, const Height& Ground);
	const std::map<int32_t, Animal>& All() const { return Animals; }
	void Clear() { Animals.clear(); }
	std::vector<Footfall> Footfalls;            // since the caller last emptied it

private:
	std::map<int32_t, Animal> Animals;
};

struct Piece { Part What; Axes At; };
constexpr int32_t PIECES = 11;                  // body, head, tail and four legs of two parts
/** where every part of a living animal is */
void Pose(const Animal& A, double Now, Piece (&Out)[PIECES]);
/** a dead one on its side. Eaten 0 whole, 1 nothing left but the frame */
void PoseDead(Beast Kind, double X, double Y, double Z, double Yaw, double Size, bool Eaten, Piece (&Out)[PIECES]);

// ------------------------------------------------------------------------------------------------ birds
struct Birds
{
	int32_t Id = 0;
	Bird Kind = Bird::Crow;
	int32_t Count = 0;
	Flock State = Flock::Perch, Was = Flock::Perch, To = Flock::Perch;   // Was and To matter while flying
	double X = 0, Y = 0, Z = 0, R = 3;          // where they are, or are going
	bool Line = false, WasLine = false;         // along the edge of a roof
	double X0 = 0, Y0 = 0, Z0 = 0, R0 = 3, Start = 0, Seconds = 1;
	bool Up = false;                            // put up by something, not just moving on
};
struct Wing
{
	Axes At;
	bool Folded = false;
	double Beat = 0;                            // of the wings, radians: up is positive
};
class Flocks
{
public:
	void Set(const Birds& B);
	void Gone(int32_t Id) { All.erase(Id); }
	void Clear() { All.clear(); }
	std::map<int32_t, Birds> All;
};
/** where the middle of the flock is (game space); the same curve as flightAt in shared/wildlife.js */
V3 Middle(const Birds& B, double Now);
/** one bird of a flock */
Wing PoseBird(const Birds& B, int32_t Index, double Now, const Height& Ground);

double Hash01(uint32_t A, uint32_t B);
}
