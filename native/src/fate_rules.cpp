#include "fate_rules.h"

#include "script_values.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/rect2i.hpp>

#include <vector>

using namespace godot;
using namespace script_values;

namespace fate_rules {

bool dict_ok(const Variant &v) { return v.get_type() == Variant::DICTIONARY; }
bool rect_ok(const Variant &v) { return v.get_type() == Variant::RECT2 || v.get_type() == Variant::RECT2I; }
Rect2 as_rect(const Variant &v) { return v.get_type() == Variant::RECT2I ? Rect2(Rect2i(v)) : Rect2(v); }

} // namespace fate_rules

using namespace fate_rules;

Variant FateRules::death_plan(const Variant &id, const String &key, bool bot, bool portal_keys, bool rapid, bool in_mission, const Dictionary &locations,
		const Dictionary &downed, const Dictionary &sparks) {
	// an AI teammate is not a Spark and loses nothing (_bot_down)
	if (bot) return String("bot");
	// /rapid first: a mission room's death is then the room again
	if (portal_keys && !rapid) return String("shell_lost");
	if (!in_mission) return String("restore");
	const Array others = locations.keys();
	for (int64_t i = 0; i < others.size(); ++i) {
		const Variant other = others[i];
		if (other == id) continue;
		// `locations[other] == key`: a text or nothing; anything else stops the script
		const Variant at = locations[other];
		if (at.get_type() == Variant::NIL) continue;
		if (at.get_type() != Variant::STRING && at.get_type() != Variant::STRING_NAME) return Variant();
		if (String(at) != key) continue;
		if (downed.has(other)) continue;
		// with /rapid on, a Spark who lost their shell before cannot fall
		if (rapid && sparks.has(other)) continue;
		return String("spark");
	}
	return String("party_fell");
}

Variant FateRules::walk_in(const Dictionary &walkins, Dictionary armed, const Rect2 &feet, int64_t player_iid) {
	// the script arms each target as it goes and stops at the first it
	// enters: those steps, kept until every target read is known good
	Array arm;
	const Array oids = walkins.keys();
	for (int64_t i = 0; i < oids.size(); ++i) {
		const Variant oid = oids[i];
		const Variant target_v = walkins[oid];
		// "%d" % oid: a number (an int or a float), nothing else
		if (!dict_ok(target_v) || (oid.get_type() != Variant::INT && oid.get_type() != Variant::FLOAT)) return Variant();
		const Dictionary target = target_v;
		if (!target.has("box") || !rect_ok(target["box"])) return Variant();
		const String key = num(as_int(oid)) + String(":") + num(player_iid);
		if (!feet.intersects(as_rect(target["box"]))) {
			arm.append(key);
		} else if (armed.get(key, false).booleanize()) {
			for (int64_t j = 0; j < arm.size(); ++j) armed[arm[j]] = true;
			armed.erase(key);
			return oid;
		}
	}
	for (int64_t j = 0; j < arm.size(); ++j) armed[arm[j]] = true;
	return (int64_t)-1;
}

Variant FateRules::walk_in_action(const Dictionary &target, bool exit_rapid) {
	const Variant destination = target.get("destination", String("eschaton"));
	if (!str_ok(destination)) return Variant();
	if (String(destination) == String("eschaton") && exit_rapid) return Array::make(String("rapid"));
	return Array::make(String("travel"), String(destination));
}

Variant FateRules::homing_plan(bool nohome, bool homing, bool portal_keys, bool safe, bool window, bool spark, int64_t now, const String &key, int64_t hp,
		int64_t home_ms, int64_t spark_ms) {
	if (nohome || homing) return Array();
	// Singleplayer, or a safe world (Eschaton, Home): at once
	if (!portal_keys || safe) return Array::make(String("travel"));
	if (window) return Array::make(String("window"));
	Dictionary entry;
	entry["due"] = now + (spark ? spark_ms : home_ms);
	entry["key"] = key;
	entry["spark"] = spark;
	entry["hp"] = hp;
	return Array::make(String("countdown"), entry);
}

Variant FateRules::home_window(const Variant &arrived, int64_t now, int64_t window_ms) {
	// (no arrival kept: not in the window; int() of anything else stops the script)
	if (arrived.get_type() == Variant::NIL) return false;
	if (!num_ok(arrived)) return Variant();
	return now - as_int(arrived) <= window_ms;
}

Variant FateRules::homing_due(Dictionary homing, const Dictionary &locations, int64_t now) {
	enum Plan { KEEP, DROP, HOME };
	std::vector<Plan> plans;
	const Array ids = homing.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		const Variant entry_v = homing[ids[i]];
		if (!dict_ok(entry_v)) return Variant();
		const Dictionary entry = entry_v;
		const Variant at = locations.get(ids[i], String());
		if (!str_ok(at) || !entry.has("key") || !str_ok(entry["key"])) return Variant();
		// one whose player left the room first (a door, a wipe, a disconnect) is dropped
		if (String(at) != String(entry["key"])) {
			plans.push_back(DROP);
			continue;
		}
		if (!entry.has("due") || !num_ok(entry["due"])) return Variant();
		plans.push_back(now >= as_int(entry["due"]) ? HOME : KEEP);
	}
	Array home;
	for (int64_t i = 0; i < ids.size(); ++i) {
		if (plans[i] == KEEP) continue;
		homing.erase(ids[i]);
		if (plans[i] == HOME) home.append(ids[i]);
	}
	return home;
}

void FateRules::_bind_methods() {
	ClassDB::bind_static_method("FateRules",
			D_METHOD("death_plan", "id", "key", "bot", "portal_keys", "rapid", "in_mission", "locations", "downed", "sparks"), &FateRules::death_plan);
	ClassDB::bind_static_method("FateRules", D_METHOD("walk_in", "walkins", "armed", "feet", "player_iid"), &FateRules::walk_in);
	ClassDB::bind_static_method("FateRules", D_METHOD("walk_in_action", "target", "exit_rapid"), &FateRules::walk_in_action);
	ClassDB::bind_static_method("FateRules",
			D_METHOD("homing_plan", "nohome", "homing", "portal_keys", "safe", "window", "spark", "now", "key", "hp", "home_ms", "spark_ms"),
			&FateRules::homing_plan);
	ClassDB::bind_static_method("FateRules", D_METHOD("home_window", "arrived", "now", "window_ms"), &FateRules::home_window);
	ClassDB::bind_static_method("FateRules", D_METHOD("homing_due", "homing", "locations", "now"), &FateRules::homing_due);
}
