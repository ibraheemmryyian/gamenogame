// The local player's predicted movement and camera: a port of class Player in client/src/player.js.
// Same speeds, acceleration, gravity, jump, slope and water slowdown, step smoothing, vault, recoil spring,
// shoulder camera and first-person head camera, so the server's movement checks accept what this predicts.
#pragma once
#include <vector>
#include "Z1PlayerWorld.h"

namespace z1::player
{
	struct MoveCmd
	{
		double mx = 0;        // right +1
		double mz = 0;        // forward +1
		bool sprint = false;
		bool aim = false;
		double stamina = 100;
		double slow = 0;      // 0..1
		bool weighted = false; // a body with weight: it takes a moment to get going and to stop, and a hard landing drags
	};

	struct MotorEvent
	{
		enum Kind { Step, Land, Jump, Vault } kind;
		double value;         // Step: mv, Land: fall speed
	};

	struct CameraOut
	{
		Vec3 pos;
		double yaw = 0, pitch = 0, fov = 70;
		Vec3 dir;
		bool firstPerson = false;
		Vec3 eye;
		Vec3 body;
	};

	struct CameraOpts
	{
		double fov = 70;
		double zoom = 18;
		bool canAim = true;
		double now = 0;       // seconds, drives the shake wobble
		double headBob = 1;   // the first-person setting, 0..1
	};

	/** like Raycast for the camera's short legs, but glass and window frames stop it too: the view never leaves the room */
	double CameraRay(const IWorld& world, int node, const Vec3& a, const Vec3& b);

	/** where a body is on its way up or down a watchtower, k 0..1. Up: it climbs first and steps over onto the deck at the end; down: it steps off first */
	Vec3 ClimbPath(const Vec3& from, const Vec3& to, double k);
	/** seconds a climb of this many metres takes */
	double ClimbSeconds(double rise);

	class Motor
	{
	public:
		explicit Motor(const IWorld* inWorld) : world(inWorld) {}
		void SetWorld(const IWorld* inWorld) { world = inWorld; }

		/** spawn or server correction: small corrections glide, big ones cut */
		void Place(double px, double py, double pz, bool hard = true);
		void Look(double dx, double dy, double sens, bool invert);
		void Step(double dt, const MoveCmd& cmd);
		/** nobody belongs under the map: put a body that got there back on the lowest floor. True if it had to */
		bool Rescue();
		/** Space: climb through a broken window you face, stand up from a crouch, otherwise jump */
		void Jump();
		void Recoil(double amount) { kickV += amount * 14; }
		CameraOut Camera(double dt, const CameraOpts& opts);

		Body body;
		double vx = 0, vz = 0, vy = 0;
		double yaw = 0, pitch = 0;
		bool grounded = true, crouch = false, aim = false, light = false, tired = false, firstPersonView = false;
		int moveState = Mv::IDLE;
		double speed = 0;
		Vec3 off;             // render-only smoothing
		double eye = 1.62, stepY = 0, kick = 0, kickV = 0, shake = 0;
		double shoulder = 1, sh = 1, aimT = 0, camDist = 2.6, dip = 0, load = 0;
		double aimRate = 12;  // how fast the sights come up; the web client uses 12 for everything
		double bobPh = 0, bobA = 0, stride = 0, moveYaw = 0;
		std::vector<MotorEvent> events;  // drained by the caller
		Deck deck;

		struct VaultState
		{
			bool active = false;
			double t = 0;
			int dir = 0;
			double x = 0, z = 0, y = 0, travelled = 0;
			int from = 0;
		} vault;

		/** up or down a watchtower: the body is already where the server put it, this is the way the eyes get there */
		struct ClimbState
		{
			bool active = false;
			double t = 0, seconds = 0;
			Vec3 from;
		} climb;

	private:
		const IWorld* world;
		Vec3 safe;            // the last position that made sense
		bool hasSafe = false;
		bool heavy = false;   // this step is weighted
		double GroundY() const;
		double SlopeAhead(double dx, double dz) const;
		void Walk(double dx, double dz);
		void Vertical(double dt);
		void StepVault(double dt);
		bool WindowAhead(int& outDir, int& outKind) const;
	};
}
