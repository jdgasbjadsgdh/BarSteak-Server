#include "room_travel.h"

#include "rw_rules.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>

using namespace godot;

namespace room_travel {

// `value in tables.key` for an Array table (the script's own constants)
bool listed(const Dictionary &tables, const char *key, const Variant &value) {
	const Variant list = tables.get(key, Variant());
	if (list.get_type() != Variant::ARRAY) return false;
	return Array(list).has(value);
}

Dictionary table(const Dictionary &tables, const char *key) {
	const Variant value = tables.get(key, Variant());
	return value.get_type() == Variant::DICTIONARY ? Dictionary(value) : Dictionary();
}

} // namespace room_travel

using namespace room_travel;

String RoomTravel::base_map(const String &map) {
	return map.get_slice("@", 0);
}

String RoomTravel::map_role(const String &map) {
	return map.get_slice_count("@") > 1 ? map.get_slice("@", 1) : String("entry");
}

bool RoomTravel::is_run(const String &map, const Dictionary &tables) {
	return listed(tables, "runs", base_map(map));
}

bool RoomTravel::is_hive_map(const String &map_id) {
	return map_id == "hive" || map_id == "hive_elite";
}

bool RoomTravel::is_sc_map(const String &map_id) {
	return map_id == "sc" || map_id == "sc_boss_elite";
}

bool RoomTravel::is_egy_map(const String &map_id) {
	return map_id == "egy" || map_id == "hulk_normal" || map_id.begins_with("egy_run@boss@") || map_id.begins_with("gy_run@boss@");
}

bool RoomTravel::is_normal_egy_map(const String &map_id) {
	return map_id == "hulk_normal" || map_id.begins_with("gy_run@boss@");
}

bool RoomTravel::is_mission_map(const String &map_id, const Dictionary &tables) {
	return listed(tables, "mission_maps", map_id) || table(tables, "missions").has(base_map(map_id));
}

bool RoomTravel::is_boss_map(const String &map_id, const Dictionary &tables) {
	if (is_egy_map(map_id) || is_hive_map(map_id) || is_sc_map(map_id)) return true;
	if (is_run(map_id, tables)) return map_role(map_id) == "boss";
	return table(tables, "missions").has(base_map(map_id)) && !base_map(map_id).contains("wave");
}

bool RoomTravel::is_rapid_map(const String &map_id, const Dictionary &tables) {
	return is_boss_map(map_id, tables) || is_mission_map(map_id, tables);
}

bool RoomTravel::is_zone_teleport(const String &map_id, const String &from_map, const Dictionary &tables) {
	return is_mission_map(map_id, tables) && (listed(tables, "hub_maps", from_map) || from_map == map_id);
}

bool RoomTravel::keeps(const String &map_id, bool background, const Dictionary &tables) {
	return !background && listed(tables, "hub_maps", map_id);
}

Variant RoomTravel::map_music(const String &map_id, const Dictionary &tables) {
	const String base = base_map(map_id);
	const Dictionary music = table(tables, "music");
	const Variant zone = music.get(base, "lobby");
	Variant track = zone;
	if (is_run(map_id, tables) && map_role(map_id) == "boss") track = table(tables, "boss_music").get(base, zone);
	if (!rw::str_ok(track)) return Variant();
	return String(track);
}

Variant RoomTravel::portal_destination(const String &map_id, const String &current_map, bool quick, const Dictionary &tables) {
	if (quick && current_map == "eschaton" && listed(tables, "runs", map_id)) return base_map(map_id) + "@boss@default";
	return map_id;
}

String RoomTravel::fixed_art(const String &map_id, const Dictionary &tables) {
	const Dictionary art = table(tables, "art");
	const char *key = nullptr;
	if (map_id == "home") key = "home";
	else if (map_id == "eschaton") key = "eschaton";
	else if (is_hive_map(map_id)) key = "hive";
	else if (is_sc_map(map_id)) key = "sc";
	else if (is_egy_map(map_id)) key = "egy";
	if (key == nullptr) return String();
	const Variant set = art.get(key, Variant());
	return rw::str_ok(set) ? String(set) : String();
}

Variant RoomTravel::art_of(const Variant &map) {
	if (map.get_type() != Variant::DICTIONARY) return String();
	const Variant pvid = Dictionary(map).get("pvid", "");
	if (!rw::str_ok(pvid)) return Variant();
	return String(pvid);
}

Variant RoomTravel::arrival_seconds(const String &current_map, bool teleport, bool quick, int64_t invultime_ms, const Dictionary &tables) {
	const Variant teleport_ms = tables.get("teleport_ms", Variant());
	if (teleport_ms.get_type() != Variant::INT) return Variant();
	if (quick && is_mission_map(current_map, tables)) return 0.0;
	return double(teleport ? int64_t(teleport_ms) : invultime_ms) / 1000.0;
}

String RoomTravel::death_plan(const String &current_map, bool rapid, bool background) {
	if (rapid) return "restart";
	if (current_map == "eschaton") return "stay";
	if (background) return "evacuate";
	return "travel";
}

Variant RoomTravel::completion(const String &mission_name, const String &map_id, const Dictionary &facts) {
	const String name = mission_name.strip_edges();
	Variant v;
	if (!rw::member(facts, "reported", v) || !rw::bool_ok(v)) return Variant();
	bool reported = rw::as_bool(v);
	Array steps;
	Dictionary out;
	out["name"] = name;
	out["steps"] = steps;
	out["reported"] = reported;
	if (name.is_empty()) return out;
	if (!rw::member(facts, "background", v) || !rw::bool_ok(v)) return Variant();
	if (rw::as_bool(v)) {
		steps.append("announce");
		return out;
	}
	if (map_id.get_slice("@", 0) == "derelict_run" && !reported) {
		reported = true;
		steps.append("show_derelict");
	}
	if (!is_egy_map(map_id)) {
		if (!rw::member(facts, "client", v) || !rw::bool_ok(v)) return Variant();
		if (!rw::as_bool(v) && !reported) {
			if (!rw::member(facts, "mission_key", v) || !rw::str_ok(v)) return Variant();
			if (!String(v).is_empty()) {
				reported = true;
				steps.append("score");
			}
		}
	}
	steps.append("emit");
	out["reported"] = reported;
	return out;
}

void RoomTravel::_bind_methods() {
	ClassDB::bind_static_method("RoomTravel", D_METHOD("completion", "mission_name", "map_id", "facts"), &RoomTravel::completion);
	ClassDB::bind_static_method("RoomTravel", D_METHOD("map_music", "map_id", "tables"), &RoomTravel::map_music);
	ClassDB::bind_static_method("RoomTravel", D_METHOD("portal_destination", "map_id", "current_map", "quick", "tables"), &RoomTravel::portal_destination);
	ClassDB::bind_static_method("RoomTravel", D_METHOD("fixed_art", "map_id", "tables"), &RoomTravel::fixed_art);
	ClassDB::bind_static_method("RoomTravel", D_METHOD("art_of", "map"), &RoomTravel::art_of);
	ClassDB::bind_static_method("RoomTravel", D_METHOD("arrival_seconds", "current_map", "teleport", "quick", "invultime_ms", "tables"), &RoomTravel::arrival_seconds);
	ClassDB::bind_static_method("RoomTravel", D_METHOD("death_plan", "current_map", "rapid", "background"), &RoomTravel::death_plan);
	ClassDB::bind_static_method("RoomTravel", D_METHOD("is_hive_map", "map_id"), &RoomTravel::is_hive_map);
	ClassDB::bind_static_method("RoomTravel", D_METHOD("is_sc_map", "map_id"), &RoomTravel::is_sc_map);
	ClassDB::bind_static_method("RoomTravel", D_METHOD("is_egy_map", "map_id"), &RoomTravel::is_egy_map);
	ClassDB::bind_static_method("RoomTravel", D_METHOD("is_normal_egy_map", "map_id"), &RoomTravel::is_normal_egy_map);
	ClassDB::bind_static_method("RoomTravel", D_METHOD("is_boss_map", "map_id", "tables"), &RoomTravel::is_boss_map);
	ClassDB::bind_static_method("RoomTravel", D_METHOD("is_rapid_map", "map_id", "tables"), &RoomTravel::is_rapid_map);
	ClassDB::bind_static_method("RoomTravel", D_METHOD("is_mission_map", "map_id", "tables"), &RoomTravel::is_mission_map);
	ClassDB::bind_static_method("RoomTravel", D_METHOD("is_zone_teleport", "map_id", "from_map", "tables"), &RoomTravel::is_zone_teleport);
	ClassDB::bind_static_method("RoomTravel", D_METHOD("keeps", "map_id", "background", "tables"), &RoomTravel::keeps);
	ClassDB::bind_static_method("RoomTravel", D_METHOD("base_map", "map"), &RoomTravel::base_map);
	ClassDB::bind_static_method("RoomTravel", D_METHOD("map_role", "map"), &RoomTravel::map_role);
	ClassDB::bind_static_method("RoomTravel", D_METHOD("is_run", "map", "tables"), &RoomTravel::is_run);
}
