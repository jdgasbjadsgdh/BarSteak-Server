#include "world_rules.h"

#include "gds_rules.h"
#include "kill_drops.h"
#include "run_route.h"

#include <godot_cpp/core/class_db.hpp>

#include <cmath>

using namespace godot;

namespace {

constexpr double MP = 512.0; // WorldRoom.MP

// roundi(x)
int64_t roundi(double value) {
	return int64_t(std::round(value));
}

} // namespace

Variant WorldRules::without_prompt(const Dictionary &values) {
	for (const char *key : { "INTERACT", "interact" }) {
		if (!gds::num_ok(values.get(key, int64_t(0)))) return Variant();
	}
	Dictionary out = values;
	for (const char *key : { "INTERACT", "interact" }) {
		if (gds::as_int(out.get(key, int64_t(0))) == 0) continue;
		out = out.duplicate();
		out[key] = int64_t(0);
	}
	return out;
}

String WorldRules::sound_path(const String &sound_name) {
	if (sound_name.is_empty()) return String();
	const bool packed = sound_name.contains(".");
	const String pack = packed ? sound_name.get_slice(".", 0) : String("pc");
	const String file = packed ? sound_name.substr(sound_name.find(".") + 1) : sound_name;
	return String("res://assets/sfx/") + pack + String("/") + file + String(".ogg");
}

bool WorldRules::holds(const Rect2 &bounds, const Vector2 &point) {
	return !bounds.has_area() || bounds.has_point(point);
}

bool WorldRules::chest_mid(const String &map_id) {
	const String base = map_id.get_slice("@", 0);
	// the Underground Base wave mission: its wave chamber's midboss-style chest
	return base.ends_with("_mid") || base == "sc_patriarch" || base == "sc_hive" || base == "sc_bonesaw" || base == "dumb_normal_wave";
}

Variant WorldRules::fallen_feet(Object *fallen) {
	const Vector2 none(INFINITY, INFINITY);
	if (fallen == nullptr) return none;
	// fallen.is_enemy(): int(props.get("ownertype", 0)) == 2
	const Variant props = fallen->get("props");
	if (!gds::is_dict(props)) return Variant();
	const Variant owner = Dictionary(props).get("ownertype", int64_t(0));
	if (!gds::num_ok(owner)) return Variant();
	if (gds::as_int(owner) != 2) return none;
	const Variant most = fallen->get("most_hitpoints");
	if (most.get_type() != Variant::INT) return Variant();
	if (int64_t(most) < 1000) return none;
	const Rect2 box = fallen->call("rect_logical");
	return Vector2(box.get_center().x, box.get_end().y);
}

Variant WorldRules::recorded_spot(const String &map_id, bool boss, const Dictionary &spots, const Dictionary &roll_tables) {
	const Vector2 none(INFINITY, INFINITY);
	if (!boss || map_id.get_slice("@", 0) == "derelict_run") return none;
	const Variant spot = spots.get(KillDrops::mission_family(map_id, roll_tables), none);
	return spot.get_type() == Variant::VECTOR2 ? spot : Variant();
}

Variant WorldRules::is_elite(const String &map_id, const Dictionary &missions, const Dictionary &roll_tables) {
	const String base = map_id.get_slice("@", 0);
	// WorldMissions' flag where it has one
	if (missions.has(base)) {
		Variant flag;
		if (!gds::row_at(missions[base], 3, flag) || !gds::bool_ok(flag)) return Variant();
		return flag.booleanize();
	}
	// the Elite Hive and every elite family otherwise; the Hive and the Star Cathedral are not
	if (base.begins_with("hive")) return base == "hive_elite";
	const String family = KillDrops::mission_family(map_id, roll_tables);
	return !family.is_empty() && family != "sc";
}

Variant WorldRules::loot_tier(const String &map_id, bool boss, const Dictionary &missions, const Dictionary &roll_tables) {
	const String family = KillDrops::mission_family(map_id, roll_tables);
	const Variant elite_mission = is_elite(map_id, missions, roll_tables);
	if (elite_mission.get_type() != Variant::BOOL) return Variant();
	const bool elite = bool(elite_mission) || family == "sc";
	return int64_t((boss ? 4 : 3) - (elite ? 0 : 1));
}

bool WorldRules::midboss(const String &map_id) {
	const String base = map_id.get_slice("@", 0);
	return base.ends_with("_mid") || base == "sc_patriarch" || base == "sc_bonesaw";
}

bool WorldRules::final_boss(const String &map_id) {
	if (midboss(map_id)) return false;
	return !(RunRoute::is_run(map_id) && RunRoute::map_role(map_id).contains("mid"));
}

bool WorldRules::internal_trip(const String &from_map, const String &to_map) {
	return RunRoute::is_run(from_map) && RunRoute::is_run(to_map) && RunRoute::base_map(from_map) == RunRoute::base_map(to_map);
}

Dictionary WorldRules::arrival_props(const Vector2 &feet) {
	Dictionary props;
	props["xmp"] = roundi(double(feet.x) * MP);
	props["ymp"] = roundi(double(feet.y) * MP);
	props["wmp"] = int64_t(0);
	props["hmp"] = int64_t(0);
	props["spawn"] = true;
	return props;
}

String WorldRules::run_key(const String &map, int64_t run_seed) {
	return map.get_slice("@", 0) + String(":") + String::num_int64(run_seed);
}

void WorldRules::_bind_methods() {
	ClassDB::bind_static_method("WorldRules", D_METHOD("without_prompt", "values"), &WorldRules::without_prompt);
	ClassDB::bind_static_method("WorldRules", D_METHOD("sound_path", "sound_name"), &WorldRules::sound_path);
	ClassDB::bind_static_method("WorldRules", D_METHOD("holds", "bounds", "point"), &WorldRules::holds);
	ClassDB::bind_static_method("WorldRules", D_METHOD("chest_mid", "map_id"), &WorldRules::chest_mid);
	ClassDB::bind_static_method("WorldRules", D_METHOD("fallen_feet", "fallen"), &WorldRules::fallen_feet);
	ClassDB::bind_static_method("WorldRules", D_METHOD("recorded_spot", "map_id", "boss", "spots", "roll_tables"), &WorldRules::recorded_spot);
	ClassDB::bind_static_method("WorldRules", D_METHOD("is_elite", "map_id", "missions", "roll_tables"), &WorldRules::is_elite);
	ClassDB::bind_static_method("WorldRules", D_METHOD("loot_tier", "map_id", "boss", "missions", "roll_tables"), &WorldRules::loot_tier);
	ClassDB::bind_static_method("WorldRules", D_METHOD("midboss", "map_id"), &WorldRules::midboss);
	ClassDB::bind_static_method("WorldRules", D_METHOD("final_boss", "map_id"), &WorldRules::final_boss);
	ClassDB::bind_static_method("WorldRules", D_METHOD("internal_trip", "from_map", "to_map"), &WorldRules::internal_trip);
	ClassDB::bind_static_method("WorldRules", D_METHOD("arrival_props", "feet"), &WorldRules::arrival_props);
	ClassDB::bind_static_method("WorldRules", D_METHOD("run_key", "map", "run_seed"), &WorldRules::run_key);
}
