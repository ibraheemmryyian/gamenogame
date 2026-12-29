// The third person body until there are character meshes: a jointed figure posed from what the person is doing.
// Two-bone arms and legs reach for hand and foot targets, so a gesture only says where the hands go.
// Body space in metres from the feet: x right, y up, z forward.
#pragma once
#include "Z1Gesture.h"
#include "Z1ViewPose.h"

namespace z1::player
{
	struct RigInput
	{
		double speed = 0, phase = 0;   // metres a second, and where the stride is (radians)
		double crouch = 0;             // 0..1
		double pitch = 0;              // where they look, radians up
		PoseKind kind = PoseKind::Fist;// what is in the hand
		bool aim = false;
		bool carrying = false;         // timber on the right shoulder
		bool down = false;             // downed: on their knees
		const GesturePose* gesture = nullptr;
		double weight = 0;             // of the gesture
		bool gestureLeft = true, leftOnTool = false;
		bool keepRight = false;         // the gesture leaves the right hand and what it holds alone
		double reload = -1;            // 0..1 through a reload, below 0 for none
	};

	struct Rig
	{
		Vec3 pelvis, chest, neck, head;
		Vec3 shoulderR, shoulderL, elbowR, elbowL, handR, handL;
		Vec3 hipR, hipL, kneeR, kneeL, footR, footL;
		Vec3 tool;        // rotation of what the right hand holds, as in GesturePose
	};

	constexpr double UpperArm = .31, ForeArm = .31, Thigh = .46, Shin = .46;

	/** the joint between two bones of lengths a and b from `from` to `to`, bent towards `pole`; `end` is where it gets to */
	Vec3 TwoBone(const Vec3& from, const Vec3& to, double a, double b, const Vec3& pole, Vec3& end);
	/** the direction an item points (its +x in Unreal) for a rotation as in GesturePose */
	Vec3 ToolForward(const Vec3& rot);

	Rig BuildRig(const RigInput& in);

	/** how far the left hand has gone down for the next magazine or shells, 0..1, at this point of a reload */
	double ReloadReach(double t);
	/** where in a reload the magazine seats and the bolt closes */
	constexpr double ReloadSeats = .6, ReloadCloses = .85;
	/** how you swing what is in your hand: an overhead blow, a cut or a punch */
	GestureKind SwingGesture(const ItemDef* def);
}
