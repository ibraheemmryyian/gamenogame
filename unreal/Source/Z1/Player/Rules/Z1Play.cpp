#include "Z1Play.h"
#include "Z1Handling.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace z1::player
{
	namespace
	{
		/** like +v.toFixed(digits) in JSON */
		std::string PlayNum(double v, int digits)
		{
			char buf[64];
			std::snprintf(buf, sizeof(buf), "%.*f", digits, v);
			std::string s(buf);
			if (s.find('.') != std::string::npos)
			{
				while (!s.empty() && s.back() == '0') s.pop_back();
				if (!s.empty() && s.back() == '.') s.pop_back();
			}
			return s == "-0" ? std::string("0") : s;
		}
		std::string PlayBool(bool b) { return b ? "true" : "false"; }
		std::string PlayVec(const Vec3& v, int digits) { return "[" + PlayNum(v.x, digits) + "," + PlayNum(v.y, digits) + "," + PlayNum(v.z, digits) + "]"; }
		std::string PlayItemName(const char* id) { const ItemDef* d = FindItem(id); return d ? d->name : "ammunition"; }
	}

	namespace
	{
		constexpr double TriggerKept = .2;  // seconds an early click waits for the weapon to be ready
		constexpr double ShoveEvery = .9, ShoveCost = 14; // as SHOVE in server/game/unrealfeel.js
	}

	std::string Play::SeenAt() const { return weighted && viewTime > 0 ? ",\"at\":" + PlayNum(viewTime, 3) : std::string(); }

	void Play::Send(const char* type, const std::string& fields)
	{
		out.push_back({ type, std::string("{\"t\":\"") + type + "\"" + (fields.empty() ? "" : "," + fields) + "}" });
	}

	void Play::ToggleLight()
	{
		if (dead) return;
		for (const Slot& s : inv)
			if (s.id == "flashlight") { motor.light = !motor.light; return; }
		Say("You have no flashlight");
	}

	void Play::ToggleFireMode()
	{
		if (dead) return;
		const std::string m = hands.ToggleMode();
		if (!m.empty()) Say(m);
	}

	void Play::Equip(int i)
	{
		if (dead) return;
		if (i == slot) i = -1;
		slot = i; slotAt = t;
		pressedAt = -9; // a click meant for the last item must not fire this one
		climbed = 0; burst = 0;
		hands.Equip(i, inv);
		const bool has = i >= 0 && i < static_cast<int>(inv.size()) && !inv[i].id.empty();
		ammo = has ? inv[i].meta.mag : 0;
		const ItemDef* d = has ? FindItem(inv[i].id) : nullptr;
		if (weighted) raiseAt = t + FeelOfGun(hands.item).draw; // a heavy gun takes longer to bring up
		reserve = 0;
		if (d && d->ammo[0])
			for (const Slot& q : inv) if (q.id == d->ammo) reserve += q.count;
		Send("equip", "\"slot\":" + std::to_string(i));
		busy.active = false;
	}

	void Play::Wheel(int v)
	{
		if (dead) return;
		int k = slot;
		for (int i = 0; i < 6; i++)
		{
			k = ((k < 0 ? (v > 0 ? -1 : 6) : k) + v + 6) % 6;
			if (k < static_cast<int>(inv.size()) && !inv[k].id.empty()) break;
		}
		if (k != slot && k < static_cast<int>(inv.size()) && !inv[k].id.empty()) Equip(k);
	}

	void Play::Reload()
	{
		if (dead) return;
		if (hands.Reload(ammo, reserve))
		{
			Send("reload", weighted ? "\"v\":2" : "");
			Note(Feedback::ReloadStarted);
			return;
		}
		const ItemDef* d = hands.Def();
		if (d && d->Is("weapon") && !reserve && ammo < d->mag) Say("No " + PlayItemName(d->ammo) + " left");
	}

	void Play::UseItem(int i)
	{
		if (dead || i < 0 || i >= static_cast<int>(inv.size()) || inv[i].id.empty() || busy.active) return;
		const ItemDef* d = FindItem(inv[i].id);
		if (!d) return;
		const std::string body = "\"i\":" + std::to_string(i);
		if (d->Is("attach")) { Send("attach", body); return; }
		const double dur = d->use > 0 ? d->use : 1.2;
		Send("use", body);
		busy.active = true; busy.t = 0; busy.dur = dur; busy.anim = Anim::USE;
		Feedback f; f.kind = Feedback::UseStarted; f.item = inv[i].id; f.value = dur; feedback.push_back(f);
	}

	void Play::OnYou(const YouMsg& m, bool force)
	{
		const int mine = slot;
		if (m.hasInv) inv = m.inv;
		if (m.hasSlot) slot = m.slot;
		if (m.hasStamina) stamina = m.stamina;
		if (m.hasWeight) weight = m.weight;
		if (m.hasHp) hp = m.hp;
		if (m.hasReserve) reserve = m.reserve;
		if (!force && t - slotAt < .8) slot = mine; // our own choice is newer than this message
		if (m.hasInv)
		{
			if (force || hands.slot != slot) hands.Equip(slot, inv);
			else hands.Sync(inv);
		}
		if (m.hasAmmo) ammo = t - shotAt > .4 ? m.ammo : std::min(ammo, m.ammo);
	}

	void Play::OnHurt(double dmg, double dx, double dz)
	{
		motor.shake = std::min(2.2, motor.shake + dmg / 14);
		busy.active = false;
		Feedback f; f.kind = Feedback::Hurt; f.value = dmg; f.to = { dx, 0, dz }; feedback.push_back(f);
	}

	void Play::OnBlocked(double dmg, double dx, double dz)
	{
		motor.shake = std::min(2.2, motor.shake + .35);
		Feedback f; f.kind = Feedback::Blocked; f.value = dmg; f.to = { dx, 0, dz }; feedback.push_back(f);
	}

	void Play::OnHitMark(bool head, bool kill, bool melee, bool legs, const Vec3* point)
	{
		if (melee) motor.shake = std::min(2.2, motor.shake + (kill ? .3 : .2));
		Feedback f; f.kind = Feedback::HitMark; f.item = hands.item; f.head = head; f.kill = kill; f.melee = melee; f.legs = legs; if (point) { f.to = *point; f.hasPoint = true; } feedback.push_back(f);
	}

	void Play::OnDead()
	{
		dead = true; busy.active = false;
		Note(Feedback::Died);
	}

	void Play::OnSpawn(const YouMsg& m, double x, double y, double z, bool hasYaw, double yaw)
	{
		dead = false;
		OnYou(m, true);
		motor.crouch = false;
		motor.Place(x, y, z);
		if (hasYaw) motor.yaw = yaw;
		Note(Feedback::Spawned);
	}

	void Play::Swung(double dur)
	{
		swingAt = t; swingDur = Clamp(dur, .35, .8);
		Feedback f; f.kind = Feedback::Swung; f.item = hands.item; f.value = dur; feedback.push_back(f);
	}

	int Play::Anim() const
	{
		if (dead) return Anim::DEAD;
		if (t < animFire) return Anim::FIRE;
		if (t < animMelee) return Anim::MELEE;
		if (hands.reloadT > 0) return Anim::RELOAD;
		if (busy.active) return busy.anim;
		if (t < animWork) return Anim::WORK;
		if (t < animUse) return Anim::USE;
		if (motor.aim) return Anim::AIM;
		if (motor.moveState == Mv::SNEAK) return Anim::SNEAK;
		return motor.moveState ? Anim::MOVE : Anim::IDLE;
	}

	double Play::WallAhead() const
	{
		constexpr double reach = .62;
		const Vec3 d = cam.dir, a = { cam.pos.x, cam.pos.y - .05, cam.pos.z };
		const double k = world->Raycast(a, { a.x + d.x * reach, a.y + d.y * reach, a.z + d.z * reach });
		return k < 1 ? Clamp((1 - k) * 1.6, 0, 1) : 0;
	}

	void Play::Frame(double dt, const PlayInput& in, const std::vector<Target>& bodies)
	{
		t += dt;
		const bool play = in.active && !dead;
		if (play) motor.Look(in.lookX, in.lookY, sensitivity, invertY);
		if (weighted && motor.pitch < seenPitch) climbed = std::max(0.0, climbed - (seenPitch - motor.pitch)); // you pulled it down yourself
		const double over = weight > MaxCarryWeight() ? .3 : 0;
		const ItemDef* d = hands.Def();
		const bool gun = d && d->Is("weapon");
		MoveCmd cmd;
		cmd.mx = play ? in.mx : 0; cmd.mz = play ? in.mz : 0;
		cmd.sprint = play && in.sprint && !handsBusy;
		cmd.aim = play && in.aim && gun && !handsBusy && hands.reloadT == 0;
		cmd.stamina = dead ? 0 : stamina;
		cmd.slow = std::min(.85, over + extraSlow + (busy.active ? .55 : 0));
		cmd.weighted = weighted;
		hands.byShell = weighted;
		guard = weighted && play && in.aim && !handsBusy && !busy.active && (!d || d->Is("melee"));
		motor.aimRate = weighted ? FeelOfGun(hands.item).aimRate : 12;
		if (weighted && cmd.aim) cmd.slow = std::min(.85, cmd.slow + FeelOfGun(hands.item).heft);
		if (guard) { cmd.slow = std::min(.85, cmd.slow + .35); cmd.sprint = false; }
		if (weighted && play)
		{
			if (in.pressed) pressedAt = t;
			// pulling the trigger at a run slows to a walk and brings the gun up, where the web client just does nothing
			if (gun && !handsBusy && ammo > 0 && hands.reloadT == 0 && (in.fire || t - pressedAt < TriggerKept))
			{
				if (motor.moveState == Mv::RUN && !motor.aim && t >= readyUntil) raiseAt = std::max(raiseAt, t + FeelOfGun(hands.item).raise);
				readyUntil = t + .3;
			}
			if (t < readyUntil) cmd.sprint = false;
		}
		motor.Step(dt, cmd);
		motor.Rescue();
		for (const MotorEvent& e : motor.events)
		{
			if (e.kind == MotorEvent::Step) { Note(Feedback::Step); feedback.back().value = e.value; }
			else if (e.kind == MotorEvent::Land) { Note(Feedback::Land); feedback.back().value = e.value; if (e.value > 8) motor.shake += .8; }
			else if (e.kind == MotorEvent::Jump) Note(Feedback::Jumped);
			else Note(Feedback::Vaulted);
		}
		motor.events.clear();

		CameraOpts opts;
		opts.fov = fov; opts.zoom = hands.item == "rifle" ? 34 : 20; opts.now = t;
		opts.headBob = headBob;
		cam = motor.Camera(dt, opts);
		if (dead)
		{
			deadT += dt;
			const double k = 1 - std::exp(-deadT * .5);
			cam.pos.x -= cam.dir.x * k; cam.pos.y += k * 2.2; cam.pos.z -= cam.dir.z * k;
			cam.pitch = std::min(cam.pitch, -.75 * k); cam.firstPerson = false;
		}
		else deadT = 0;

		if (busy.active)
		{
			busy.t += dt;
			if (busy.t >= busy.dur || (motor.speed > 2.2 && busy.t > .15)) busy.active = false;
		}
		if (play) Act(dt, in, bodies);
		if (weighted) Settle(dt, play && gun && motor.aim);
		arc.clear();
		if (weighted && play && in.aim && d && d->Is("throw") && !handsBusy) TraceThrow();
		seenPitch = motor.pitch;

		if ((sendT += dt) >= .05)
		{
			sendT = std::min(.05, sendT - .05);
			if (!dead)
			{
				Send("state", "\"x\":" + PlayNum(motor.body.x, 3) + ",\"y\":" + PlayNum(motor.body.y, 3) + ",\"z\":" + PlayNum(motor.body.z, 3)
					+ ",\"yaw\":" + PlayNum(motor.yaw, 4) + ",\"pitch\":" + PlayNum(motor.pitch, 4) + ",\"mv\":" + std::to_string(motor.moveState)
					+ ",\"crouch\":" + PlayBool(motor.crouch) + ",\"aim\":" + PlayBool(motor.aim) + ",\"light\":" + PlayBool(motor.light)
					+ (guard ? ",\"block\":true" : "")
					+ ",\"seq\":" + std::to_string(++seq));
			}
		}
	}

	// the climb comes back once you stop, and the aimed sights are never quite still
	void Play::Settle(double dt, bool aimingGun)
	{
		if (t - shotAt > .16 && climbed > 0)
		{
			const double step = std::min(climbed, (climbed * 6 + .02) * dt);
			motor.pitch -= step; climbed -= step;
		}
		const double want = aimingGun ? FeelOfGun(hands.item).sway * (motor.crouch ? .5 : 1) * (stamina < 30 ? 2 : 1) : 0;
		swayAmount += (want - swayAmount) * (1 - std::exp(-dt * 5));
		double sy = 0, sp = 0;
		SwayAt(t, swayAmount, sy, sp);
		motor.yaw += sy - swayYaw; motor.pitch += sp - swayPitch;
		swayYaw = sy; swayPitch = sp;
	}

	// the server's own flight (_proj in server/game/combat.js): 15 m/s along the look, 2.5 up, stepped 20 times a second
	void Play::TraceThrow()
	{
		const AimResult a = AimPoint(*world, cam, {}, 60);
		Vec3 p = { motor.body.x, cam.eye.y, motor.body.z };
		const Vec3 dir = DirTo(p, a.p);
		Vec3 v = { dir.x * 15, dir.y * 15 + 2.5, dir.z * 15 };
		arc.push_back(p);
		for (int i = 0; i < 60; i++)
		{
			v.y -= 9.81 * .05;
			const Vec3 next = { p.x + v.x * .05, p.y + v.y * .05, p.z + v.z * .05 };
			const double f = world->Raycast(p, next);
			if (f < .999)
			{
				arc.push_back({ p.x + (next.x - p.x) * f, p.y + (next.y - p.y) * f, p.z + (next.z - p.z) * f });
				break;
			}
			p = next;
			arc.push_back(p);
		}
	}

	void Play::Act(double dt, const PlayInput& in, const std::vector<Target>& bodies)
	{
		if (handsBusy) { HandInput idle; idle.stamina = 0; hands.Update(dt, idle); return; }
		HandInput s;
		s.fire = in.fire && !busy.active; s.pressed = in.pressed && !busy.active;
		s.ammo = ammo; s.reserve = reserve; s.stamina = stamina;
		s.moving = motor.speed > 1; s.aim = motor.aim; s.run = motor.moveState == Mv::RUN && !motor.aim;
		if (weighted)
		{
			const ItemDef* held = hands.Def();
			const bool gun = held && held->Is("weapon");
			// guns and blows only: a second grenade or another nail must be asked for
			const bool strikes = !held || !(held->Is("throw") || held->Is("food") || held->Is("drink") || held->Is("med") || held->build);
			if (strikes && !busy.active && t - pressedAt < TriggerKept)
			{
				s.pressed = true;
				if (!gun) s.fire = true;
			}
			if (gun && t < raiseAt)
			{
				if (t - pressedAt < TriggerKept) pressedAt = t; // a click while it comes up fires when it is up
				s.pressed = false; s.fire = false;
			}
			s.weary = true;
			// a shot stops a shell-by-shell reload
			if (gun && hands.reloadT > 0 && FeelOfGun(hands.item).each > 0 && ammo > 0 && s.pressed) hands.reloadT = 0;
		}
		// the shove key, or the trigger with the guard up, shoves instead of swinging
		const bool shoveKey = t - shoveAsked < TriggerKept;
		if (weighted && !busy.active && (shoveKey || (guard && (in.pressed || t - pressedAt < TriggerKept))) && t >= shoveAt)
		{
			const bool spent = stamina < ShoveCost * .5;
			shoveAt = t + ShoveEvery * (spent ? 1.5 : 1); shoveAsked = -9; pressedAt = -9;
			Send("melee", "\"yaw\":" + PlayNum(motor.yaw, 4) + ",\"shove\":true,\"v\":2");
			stamina = std::max(0.0, stamina - ShoveCost);
			animMelee = t + .35;
			Note(Feedback::Shoved);
			Swung(.4);
			s.fire = false; s.pressed = false;
		}
		if (guard) { s.fire = false; s.pressed = false; }
		for (const HandEvent& e : hands.Update(dt, s))
		{
			const ItemDef* d = hands.Def();
			if (e.k == HandAction::Shot || e.k == HandAction::Melee || e.k == HandAction::Jam || e.k == HandAction::Dry || e.k == HandAction::Reload) pressedAt = -9;
			switch (e.k)
			{
			case HandAction::Reload: Reload(); break;
			case HandAction::Reloaded:
			{
				Note(Feedback::Reloaded);
				const GunFeel& feel = FeelOfGun(hands.item);
				if (!weighted || feel.each <= 0 || !d) break;
				if (reserve > 0 && ammo < MagOf(hands.item, hands.meta)) { ammo++; reserve--; }
				if (reserve > 0 && ammo < MagOf(hands.item, hands.meta)) hands.reloadT = hands.reloadDur = feel.each;
				break;
			}
			case HandAction::Dry: Note(Feedback::Dry); Say("No " + PlayItemName(d ? d->ammo : "") + " left"); break;
			case HandAction::Jam: Note(Feedback::Jam); Say("Jammed. Mend it with a repair kit"); break;
			case HandAction::Shot:
			{
				if (!d) break;
				const AimResult a = AimPoint(*world, cam, bodies, d->range);
				const Vec3 o = { motor.body.x, cam.eye.y, motor.body.z }, dir = DirTo(o, a.p);
				const long long seed = static_cast<long long>(std::floor((random ? random() : std::rand() / (RAND_MAX + 1.0)) * 1e9));
				Send("fire", "\"o\":" + PlayVec(o, 3) + ",\"d\":" + PlayVec(dir, 5) + ",\"seed\":" + std::to_string(seed) + (weighted ? ",\"v\":2" : "") + SeenAt());
				const double since = t - shotAt;
				ammo--; shotAt = t; animFire = t + .13;
				const double stance = (motor.aim ? .8 : 1.15) * (motor.crouch ? .8 : 1);
				const double wander = (random ? random() : std::rand() / (RAND_MAX + 1.0)) - .5;
				if (!weighted)
				{
					motor.Recoil(d->recoil * (motor.aim ? .8 : 1.15) * (motor.crouch ? .8 : 1));
					motor.yaw += wander * d->recoil * .35;
				}
				else
				{
					// each gun's own shape: a jolt that springs back, a climb that partly settles, a sideways pattern
					const GunFeel& feel = FeelOfGun(hands.item);
					burst = since > .35 ? 0 : burst + 1;
					motor.Recoil(d->recoil * stance * feel.kick);
					const double climb = d->recoil * feel.climb * stance;
					motor.pitch = std::min(1.3, motor.pitch + climb);
					climbed += climb * feel.recover;
					motor.yaw += d->recoil * (feel.side * feel.pattern[burst % 8] * stance + wander * .2);
				}
				motor.shake += d->recoil * 3;
				Feedback f; f.kind = Feedback::Shot; f.item = hands.item; f.from = o; f.to = a.p;
				f.hitSomething = a.t < d->range * .99; f.onBody = a.hitBody; f.suppressed = hands.meta.sup && d->suppressible;
				feedback.push_back(f);
				break;
			}
			case HandAction::Melee:
			{
				if (strikeTimber && strikeTimber()) { /* the axe went into timber */ }
				else if (!(e.chop && chopTree && chopTree()))
				{
					const Vec3 feet = { motor.body.x, motor.body.y, motor.body.z };
					Send("melee", "\"yaw\":" + PlayNum(MeleeYaw(*world, cam, bodies, e.reach, feet, motor.yaw), 4) + ",\"pitch\":" + PlayNum(motor.pitch, 4) + (weighted ? ",\"v\":2" : "") + SeenAt());
				}
				animMelee = t + std::min(.7, e.rate);
				Swung(e.rate);
				stamina = std::max(0.0, stamina - e.stamina);
				break;
			}
			case HandAction::Throw:
			{
				const AimResult a = AimPoint(*world, cam, {}, 60);
				const Vec3 o = { motor.body.x, cam.eye.y, motor.body.z };
				Send("throw", "\"d\":" + PlayVec(DirTo(o, a.p), 4));
				animUse = t + .4;
				Note(Feedback::Thrown);
				Swung(.55);
				break;
			}
			case HandAction::Use: UseItem(slot); break;
			case HandAction::Hammer:
				if (hammerBlow && hammerBlow()) animWork = t + .5;
				Note(Feedback::HammerBlow);
				Swung(.45);
				break;
			}
		}
	}
}
