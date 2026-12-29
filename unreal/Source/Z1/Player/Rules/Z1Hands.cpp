#include "Z1Hands.h"
#include "Z1Handling.h"
#include <algorithm>
#include <cmath>

namespace z1::player
{
	void Hands::Equip(int inSlot, const Inventory& inv)
	{
		slot = inSlot; Sync(inv); reloadT = useT = 0; cool = std::max(cool, .28);
	}

	void Hands::Sync(const Inventory& inv)
	{
		const bool has = slot >= 0 && slot < static_cast<int>(inv.size()) && !inv[slot].id.empty();
		const std::string id = has ? inv[slot].id : std::string();
		if (id != item) reloadT = useT = 0;
		item = id;
		meta = has ? inv[slot].meta : ItemMeta();
	}

	bool Hands::Auto() const
	{
		const ItemDef* d = Def();
		const auto it = semi.find(item);
		return d && d->automatic && !(it != semi.end() && it->second);
	}

	std::string Hands::ToggleMode()
	{
		const ItemDef* d = Def();
		if (!d || !d->automatic) return std::string();
		semi[item] = !semi[item];
		return Auto() ? "Automatic" : "Single shots";
	}

	double Hands::UseTime() const
	{
		const ItemDef* d = Def();
		return d && d->use > 0 ? d->use : 1.2;
	}

	std::vector<HandEvent> Hands::Update(double dt, const HandInput& s)
	{
		std::vector<HandEvent> out;
		const ItemDef* d = Def();
		cool = std::max(0.0, cool - dt);
		const bool gun = d && d->Is("weapon");
		const double rest = gun ? d->spread * (s.aim ? 1 : 2.6) + (s.run ? .06 : s.moving ? .012 : 0) : 0;
		spread += (rest - spread) * (1 - std::exp(-dt * 9));
		if (reloadT > 0)
		{
			reloadT -= dt;
			if (reloadT <= 0) { reloadT = 0; out.push_back({ HandAction::Reloaded }); }
		}
		if (gun)
		{
			if ((s.pressed || (s.fire && Auto())) && cool <= 0 && reloadT == 0 && !s.run)
			{
				if (meta.cond <= 0) { if (s.pressed) { cool = .25; out.push_back({ HandAction::Jam }); } } // the server refuses a jammed gun
				else if (s.ammo > 0) { cool = 60 / d->rpm; spread = std::min(.16, spread + d->recoil * .7); out.push_back({ HandAction::Shot }); }
				else if (s.pressed) { cool = .25; out.push_back({ s.reserve > 0 ? HandAction::Reload : HandAction::Dry }); }
			}
		}
		else if (d && d->Is("throw"))
		{
			if (s.pressed && cool <= 0) { cool = .8; out.push_back({ HandAction::Throw }); }
		}
		else if (d && (d->Is("food") || d->Is("drink") || d->Is("med")))
		{
			if (s.fire && cool <= 0)
			{
				useT += dt;
				if (useT >= UseTime()) { useT = 0; cool = .4; out.push_back({ HandAction::Use }); }
			}
			else useT = 0;
		}
		else if (d && d->build)
		{
			if (s.fire && cool <= 0) { cool = .45; out.push_back({ HandAction::Hammer }); }
		}
		else if (s.fire && cool <= 0)
		{
			const bool blade = d && d->Is("melee");
			const HandEvent e{ HandAction::Melee, blade ? d->reach : 1.4, blade ? d->rate : .6, blade ? d->stamina : 4.0, blade && d->chop };
			const double tired = 1.35 - .35 * std::min(1.0, std::max(0.0, s.stamina / 30.0)); // as weary() in server/game/unrealfeel.js
			if (s.stamina > e.stamina * .5 || s.weary) { cool = e.rate * (s.weary && s.stamina < 30 ? tired + .03 : 1.0); out.push_back(e); }
		}
		return out;
	}

	bool Hands::Reload(int ammo, int reserve)
	{
		const ItemDef* d = Def();
		if (!d || !d->Is("weapon") || reloadT > 0 || reserve <= 0 || ammo >= MagOf(item, meta)) return false;
		const GunFeel& feel = FeelOfGun(item);
		reloadT = reloadDur = byShell && feel.each > 0 ? feel.start + feel.each : d->reload;
		return true;
	}
}
