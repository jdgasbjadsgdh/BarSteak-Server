#include "run_rewards.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>

#include <cmath>

using namespace godot;

namespace {

// GDScript String(x) / float(x) without an error (MEASURED, Godot 4.7.1)
bool str_ok(const Variant &v) {
	const Variant::Type t = v.get_type();
	return t == Variant::STRING || t == Variant::STRING_NAME || t == Variant::NODE_PATH;
}
bool num_ok(const Variant &v) {
	const Variant::Type t = v.get_type();
	return t == Variant::INT || t == Variant::FLOAT || t == Variant::BOOL || t == Variant::STRING || t == Variant::STRING_NAME;
}
double as_float(const Variant &v) {
	const Variant::Type t = v.get_type();
	return t == Variant::STRING || t == Variant::STRING_NAME ? String(v).to_float() : double(v);
}

// WorldRunState's GRAVEYARD_RUNS and SC_RUNS (run_rules.cpp keeps the same lists)
bool graveyard_run(const String &map_id) { return map_id == "egy_run" || map_id == "gy_run"; }
bool sc_run(const String &map_id) { return map_id == "sc_run" || map_id == "esc_run"; }

} // namespace

bool RunRewards::boss_room(const String &role) {
	return role == "boss" || role.begins_with("mid") || role.ends_with("_mid");
}

Variant RunRewards::chest_due(const String &map_id, const String &role, const Dictionary &status, bool defeated, bool early_win) {
	// derelict_reward: map_id == "derelict_run" and role == "boss" and
	// String(_status.phase) == "death" and float(_status.death_age) >= 0.25
	bool derelict_reward = false;
	if (map_id == "derelict_run" && role == "boss") {
		const Variant phase = status.get("phase", "");
		if (!str_ok(phase)) return Variant();
		if (String(phase) == "death") {
			const Variant age = status.get("death_age", 0.0);
			if (!num_ok(age)) return Variant();
			derelict_reward = as_float(age) >= 0.25;
		}
	}
	if (!(boss_room(role) || role == "wave_chamber")) return false;
	return defeated || (early_win && role == "boss") || derelict_reward;
}

Variant RunRewards::chest_feet(const String &map_id, const String &role, const Dictionary &status, const Vector2 &recorded,
		const Vector2 &boss_feet) {
	Vector2 feet = recorded;
	if (feet == Vector2(INFINITY, INFINITY)) feet = boss_feet;
	// the Derelict's boss and midboss: the kernel's reward point
	if (map_id == "derelict_run" && (role == "boss" || role == "mid")) {
		const Variant reward = status.get("reward_feet", Array());
		// `var reward: Array = ...`: anything else stops the script
		if (reward.get_type() != Variant::ARRAY) return Variant();
		const Array point = reward;
		if (point.size() == 2) {
			if (!num_ok(point[0]) || !num_ok(point[1])) return Variant();
			feet = Vector2(real_t(as_float(point[0])), real_t(as_float(point[1])));
		}
	}
	// the Graveyard's midboss: maps/egy_run/encounters/mid/scene.json reward_mp / WorldRoom.MP
	if (graveyard_run(map_id) && role == "mid") feet = Vector2(278528, 188416) / real_t(512.0);
	// the Cathedral's Patriarch: ScPatriarchMission.CHEST_FEET
	if (sc_run(map_id) && role == "mid_patriarch") feet = Vector2(256.0, 360.0);
	return feet;
}

void RunRewards::_bind_methods() {
	ClassDB::bind_static_method("RunRewards", D_METHOD("boss_room", "role"), &RunRewards::boss_room);
	ClassDB::bind_static_method("RunRewards", D_METHOD("chest_due", "map_id", "role", "status", "defeated", "early_win"), &RunRewards::chest_due);
	ClassDB::bind_static_method("RunRewards", D_METHOD("chest_feet", "map_id", "role", "status", "recorded", "boss_feet"), &RunRewards::chest_feet);
	ClassDB::bind_method(D_METHOD("due", "map_id", "role", "status", "defeated", "early_win"), &RunRewards::due);
}
