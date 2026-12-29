// How moving and fighting feel: a camera that leans into a strafe, widens when you sprint, is shoved by your own
// shots and by what hits you, lurches into a blow, and hands that stop for an instant when a blade lands.
// It only moves the picture. Where you aim, where you walk and what the server is told are untouched, except
// that the camera's small shifts are a few centimetres. Not part of the web client.
#pragma once
#include "Z1PlayerMath.h"

namespace z1::player
{
	/** what the body is doing this frame */
	struct FeelIn
	{
		double forward = 0, right = 0;   // velocity as seen by the camera, m/s
		double yawRate = 0;              // how fast the view turns, radians per second (positive towards the left)
		double aim = 0;                  // 0..1
		bool running = false, grounded = true, thirdPerson = false;
		double motion = 1;               // the head-bob setting: 0 keeps the picture still
	};

	/** what to add to the camera */
	struct FeelOut
	{
		double right = 0, up = 0, forward = 0; // metres, in the camera's own axes
		double roll = 0;                       // degrees, positive tips the head to the right
		double fov = 0;                        // degrees of vertical field of view
		double lag = 0;                        // seconds the hands are behind: they hold still when a blade bites
	};

	class Feel
	{
	public:
		/** your gun went off; recoil is the item's */
		void Shot(double recoil, double side);
		/** a swing started and will take this long */
		void Swing(double seconds);
		/** the server says you hit someone */
		void Hit(bool melee, bool head, bool kill);
		/** you were hit from this side (right and ahead of the camera, -1..1) */
		void Hurt(double fromRight, double fromAhead, double damage);
		/** you came down at this speed, m/s */
		void Land(double speed);
		/** a foot came down while running */
		void Footfall(bool running);
		void Reset();
		FeelOut Update(double dt, const FeelIn& in);

	private:
		struct Spring
		{
			double x = 0, v = 0;
			void Step(double h, double target, double stiffness)
			{
				// critically damped: gets there without swinging past
				v += (stiffness * (target - x) - 2 * std::sqrt(stiffness) * v) * h;
				x += v * h;
			}
		};
		Spring right, up, forward, roll, fov, lean, wide, trailRight, trailForward;
		double hold = 0, lag = 0;
		double strikeIn = -1;           // seconds until the swing reaches the target
		double swingSide = 1;           // blows come from alternate sides
	};
}
