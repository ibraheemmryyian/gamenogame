// The local player's frame: what client/src/main.js does in playFrame, act, equip, reload, you and hitmark.
// It owns movement, the camera, the hands and the belt, decides what to send the server, and reports what
// happened so the engine side can draw and the sound and HUD code can react. The server decides every result.
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "Z1Hands.h"
#include "Z1Aim.h"

namespace z1::player
{
	/** one message to the server: `json` is the whole text frame, ready to send */
	struct OutMsg
	{
		std::string type;
		std::string json;
	};

	/** a `you` or `welcome.you` message: only the fields that arrived are set */
	struct YouMsg
	{
		bool hasInv = false, hasSlot = false, hasAmmo = false, hasReserve = false, hasStamina = false, hasWeight = false, hasHp = false;
		Inventory inv;
		int slot = -1, ammo = 0, reserve = 0;
		double stamina = 100, weight = 0, hp = 100;
	};

	struct Feedback
	{
		enum Kind
		{
			Step, Land, Jumped, Vaulted, Shot, Dry, Jam, Swung, Thrown, ReloadStarted, Reloaded, UseStarted,
			HammerBlow, HitMark, Hurt, Died, Spawned, Notice, Blocked, Shoved
		} kind;
		std::string item;
		std::string text;
		Vec3 from, to;           // Shot: muzzle side and where the crosshair rested
		double value = 0;        // Step: mv, Land: speed, Swung: seconds, Hurt: damage
		bool head = false, kill = false, melee = false, onBody = false, hitSomething = false, suppressed = false;
		bool legs = false, hasPoint = false; // HitMark from a shot: where it landed (`to`), when the server says
	};

	struct PlayInput
	{
		double lookX = 0, lookY = 0;    // mouse movement in pixels since the last frame
		double mx = 0, mz = 0;          // right, forward
		bool sprint = false, aim = false, fire = false;
		bool pressed = false;           // fire went down this frame
		bool active = true;             // false while a menu is open
	};

	class Play
	{
	public:
		explicit Play(const IWorld* inWorld) : world(inWorld), motor(inWorld) {}
		void SetWorld(const IWorld* inWorld) { world = inWorld; motor.SetWorld(inWorld); }

		// --- settings
		double fov = 70, sensitivity = 1, headBob = 1;
		bool weighted = false; // movement with weight (Unreal); false walks exactly as the web client does
		bool invertY = false;

		// --- what other systems hook into
		/** building code: return true when the blow went into timber (timber.strike() on the web) */
		std::function<bool()> strikeTimber;
		/** interaction code: return true when a chopping blow was aimed at a tree and it sent its own message */
		std::function<bool()> chopTree;
		/** building code: a hammer blow. Return true when it struck a structure (the body then plays the work animation). */
		std::function<bool()> hammerBlow;
		/** true while carrying or placing logs: the hands are not free */
		bool handsBusy = false;
		/** server time of the bodies on screen, so a shot or a blow is judged against what you saw; 0 = not known */
		double viewTime = 0;
		double extraSlow = 0;

		// --- state
		const IWorld* world;
		Motor motor;
		Hands hands;
		Inventory inv;
		int slot = -1;
		double hp = 100, stamina = 100, weight = 0;
		int ammo = 0, reserve = 0;
		bool dead = false;
		struct Busy { bool active = false; double t = 0, dur = 0; int anim = 0; } busy;
		CameraOut cam;
		double t = 0, shotAt = -9, swingAt = -9, swingDur = .5;

		std::vector<OutMsg> out;        // drained by the caller
		std::vector<Feedback> feedback; // drained by the caller

		// --- keys
		void Jump() { if (!dead) motor.Jump(); }
		void ToggleCrouch() { if (!dead) motor.crouch = !motor.crouch; }
		void ToggleView() { if (!dead) motor.firstPersonView = !motor.firstPersonView; }
		void SwapShoulder() { if (!dead) motor.shoulder *= -1; }
		void ToggleLight();
		void ToggleFireMode();
		/** the shove key: push away what is close, whatever is in your hands (weighted only) */
		void Shove() { if (!dead && weighted) shoveAsked = t; }
		void EmptyHands() { if (!dead && slot >= 0) Equip(slot); }
		void Equip(int i);
		void Wheel(int v);
		void Reload();
		void UseItem(int i);

		// --- server
		void OnYou(const YouMsg& m, bool force);
		void OnPos(double x, double y, double z) { motor.Place(x, y, z, false); }
		void OnHurt(double dmg, double dx, double dz);
		void OnHitMark(bool head, bool kill, bool melee, bool legs = false, const Vec3* point = nullptr);
		/** the server says a raised guard took a blow */
		void OnBlocked(double dmg, double dx, double dz);
		/** true while a hand weapon or bare hands are held up to parry (weighted only) */
		bool guard = false;
		/** while aiming something to throw: the path it would fly, from the hand to the first thing it meets (weighted only) */
		std::vector<Vec3> arc;
		void OnDead();
		/** welcome or spawned: put the player where the server says */
		void OnSpawn(const YouMsg& m, double x, double y, double z, bool hasYaw, double yaw);

		void Frame(double dt, const PlayInput& in, const std::vector<Target>& bodies);
		/** which animation the body plays (ANIM in shared/protocol.js) */
		int Anim() const;
		/** 0..1: how close a wall is in front of the eye, for lowering what is in your hands */
		double WallAhead() const;

	private:
		double sendT = 0, slotAt = -9, deadT = 0;
		double animFire = 0, animMelee = 0, animUse = 0, animWork = 0;
		long long seq = 0;
		bool jamTold = false;
		// only with `weighted`: a click that comes a moment early is kept, and shooting from a sprint raises the gun first
		double pressedAt = -9, raiseAt = -9, readyUntil = -9;
		double climbed = 0;              // aim lifted by recoil that will settle back
		double seenPitch = 0;            // to notice the player pulling down on their own
		double swayAmount = 0, swayYaw = 0, swayPitch = 0;
		double shoveAt = -9, shoveAsked = -9;
		int burst = 0;                   // shots into this burst, for the recoil pattern
		void Settle(double dt, bool aimingGun);
		void TraceThrow();
		std::string SeenAt() const;
		void Act(double dt, const PlayInput& in, const std::vector<Target>& bodies);
		void Swung(double dur);
		void Send(const char* type, const std::string& fields);
		void Note(Feedback::Kind k) { Feedback f; f.kind = k; f.item = hands.item; feedback.push_back(f); }
		void Say(const std::string& text) { Feedback f; f.kind = Feedback::Notice; f.text = text; feedback.push_back(f); }

	public:
		/** seeds and recoil wander; tests replace it */
		std::function<double()> random;
	};
}
