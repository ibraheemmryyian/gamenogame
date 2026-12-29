// The action animations: felling, splitting, cutting, sharpening, hammering, shouldering and laying timber,
// dropping and throwing it, crafting, fighting with blade and fist, searching and picking up, pushing doors,
// pulling things down, butchering, bandaging, lobbing, fitting parts, vaulting a sill, climbing, hauling a sled and shoving. Keyframed poses for both views, the moment each blow lands, its sounds
// and what the camera feels. Procedural, so it plays on the placeholder shapes with no art. Unreal only draws it.
// First person ("grip", "rot", "left"): the web client's camera space as in Z1ViewPose.h.
// Third person ("handR", "handL", "tool"): body space in metres from the feet, x right, y up, z forward.
// Item rotations everywhere: x tips up, y turns left, z rolls the head over to the left.
#pragma once
#include <string>
#include <vector>
#include "Z1PlayerMath.h"

namespace z1::player
{
	enum class GestureKind
	{
		None, Fell, Split, CrossCut, Whittle, Cleave, Strike, Hammer,
		Lay, Shoulder, Drop, Throw, TakeBack, MarkOut, Eat, Craft, Slash, Punch, Search, PickUp, Push, Pry, Butcher, Wrap, Lob, Fit, Hew, Forge, Vault, Climb, Haul, Shove, Count
	};

	enum class GestureEase { Smooth, In, Out, Linear };

	/** everything a gesture sets at one moment */
	struct GesturePose
	{
		Vec3 grip, rot, left;                    // first person
		Vec3 handR, handL, tool;                 // third person
		double lean = 0, twist = 0, dip = 0;     // torso: radians forward, radians to the right, metres down
		double camPitch = 0, camYaw = 0, camRoll = 0, camDrop = 0; // degrees (up, right, right side down), metres down
		double carry = 0;                        // metres the carried load still hangs below the shoulder
	};

	struct GestureKey
	{
		double t;           // 0..1 of the gesture
		GesturePose pose;
		GestureEase ease;   // how this key is approached
	};

	struct GestureSound
	{
		double t;
		const char* name;   // a recipe of client/src/audio/synth.js
	};

	struct GestureDef
	{
		std::vector<GestureKey> keys;
		std::vector<GestureSound> sounds;
		double seconds = .6;       // when the caller gives none
		double impact = -1;        // 0..1: the blow lands; below 0 for none
		double hitStop = 0;        // seconds the tool sits in the wood
		double kick = 0;           // how hard the camera feels it
		bool loop = false;
		bool leftOnTool = false;   // the left hand holds the handle, ahead of the right
		bool useLeft = true;
		bool hideItem = false;     // what you held is put away for the moment
		const char* tool = nullptr;// shown in the hand if you hold something else
		bool keepRight = false;    // only the left hand moves: what is in the right stays where it was
	};

	const GestureDef& GestureOf(GestureKind kind);

	/** how near the edge a blow lands on something upright or lying: 0 dead centre, 1 just touching, more is past it.
	    The thing is the line a..b (a trunk, a body) of this radius; look is where the eye points, length 1 */
	double GlanceOf(const Vec3& eye, const Vec3& look, const Vec3& a, const Vec3& b, double radius);
	constexpr double GLANCE = 0.9; // past this the tool skids off

	struct GestureEvent
	{
		enum Type { Sound, Impact } type = Sound;
		const char* sound = nullptr;
	};

	class GesturePlayer
	{
	public:
		/** seconds <= 0 takes the gesture's own length; looping gestures run until Stop */
		void Start(GestureKind kind, double seconds = 0);
		/** let go: the hands ease back to whatever they were doing */
		void Stop();
		void Clear();
		void Update(double dt, std::vector<GestureEvent>& out);

		bool Active() const { return kind != GestureKind::None; }
		bool Stopping() const { return stopping; }
		GestureKind Kind() const { return kind; }
		const GestureDef& Def() const { return GestureOf(kind); }
		double Elapsed() const { return elapsed; }
		/** how much of the pose replaces the base one, 0..1 */
		double Weight() const;
		GesturePose Pose() const;
		/** seconds until the blow lands, 0 when it has or there is none */
		double ImpactIn() const;

		/** how the blow that just landed took (GlanceOf): square on it bites and has to be wrenched free, near the edge it skids off */
		void Strike(double glance);
		bool Glanced() const { return took == 2; }
		/** only what Strike did, to lay over hands something else is moving */
		GesturePose Aftermath() const { GesturePose p; if (Active()) Took(p); return p; }

		/** the camera's recoil from blows, degrees; runs on after the gesture ends */
		double ShakePitch() const { return shakeP; }
		double ShakeRoll() const { return shakeR; }
		void Shake(double strength);

	private:
		GestureKind kind = GestureKind::None;
		double elapsed = 0, total = .6, fade = 1;
		bool stopping = false, struck = false;
		size_t nextSound = 0;
		double shakeP = 0, shakeR = 0, shakeVP = 0, shakeVR = 0;
		int blows = 0;
		int took = 0;       // 0 nothing yet, 1 bit, 2 glanced
		double since = 0;   // seconds since Strike
		void Took(GesturePose& pose) const;
		GesturePose from;
		double fromWeight = 0, cross = 1; // 0..1 of the way from the gesture this one cut into
		GesturePose OwnPose() const;
		double OwnWeight() const;
		double AnimLength() const;
		double Progress() const;
	};
}
