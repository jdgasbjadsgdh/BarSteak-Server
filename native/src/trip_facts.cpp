#include "trip_facts.h"

#include "elite_key.h"
#include "key_depository_rules.h"

#include <godot_cpp/core/class_db.hpp>

using namespace godot;

namespace {

// WorldMissions.base_map / WorldRunState.base_map (SEPARATOR "@")
String base_of(const String &map) { return map.get_slice("@", 0); }

Array list_of(const Dictionary &tables, const char *key) {
	const Variant v = tables.get(key, Array());
	return v.get_type() == Variant::ARRAY ? Array(v) : Array();
}

Dictionary dict_of(const Dictionary &tables, const char *key) {
	const Variant v = tables.get(key, Dictionary());
	return v.get_type() == Variant::DICTIONARY ? Dictionary(v) : Dictionary();
}

bool has_mission(const Dictionary &tables, const String &map_id) {
	const Array missions = list_of(tables, "missions");
	const String base = base_of(map_id);
	for (int64_t i = 0; i < missions.size(); ++i) {
		if (missions[i].get_type() != Variant::ARRAY) continue;
		const Array row = missions[i];
		if (!row.is_empty() && String(row[0]) == base) return true;
	}
	return false;
}

// room.gd is_mission_map
bool is_mission_map(const Dictionary &tables, const String &map_id) {
	return list_of(tables, "mission_maps").has(map_id) || has_mission(tables, map_id);
}

} // namespace

String TripFacts::mission_of(const Dictionary &tables, const String &map_id_in) {
	const String map_id = EliteKey::portal_map(map_id_in);
	if (list_of(tables, "runs").has(base_of(map_id))) return base_of(map_id);
	const String map = map_id.get_slice("@", 0);
	return is_mission_map(tables, map) ? map : String();
}

int64_t TripFacts::mission_zone(const Dictionary &tables, const String &map_id) {
	const String mission = mission_of(tables, map_id);
	if (mission.is_empty()) return -1;
	// key_depository.gd portal_zone: the Derelict's own zone for its run
	const int64_t derelict = mission.get_slice("@", 0) == String("derelict_run") ? (int64_t)tables.get("derelict_zone", (int64_t)-1) : -1;
	return KeyDepositoryRules::portal_zone(mission, dict_of(tables, "map_mission"), derelict);
}

bool TripFacts::ready(const Dictionary &tables, const String &map_id) {
	return Variant(dict_of(tables, "ready").get(base_of(map_id), false)).booleanize();
}

String TripFacts::entrance_map(const Dictionary &tables, const String &map_id) {
	const String full_run = dict_of(tables, "full_run_entrances").get(base_of(map_id), String());
	return !full_run.is_empty() && ready(tables, full_run) ? full_run : base_of(map_id);
}

String TripFacts::mission_titled(const Dictionary &tables, const String &name) {
	const Array missions = list_of(tables, "missions");
	for (int64_t i = 0; i < missions.size(); ++i) {
		if (missions[i].get_type() != Variant::ARRAY || Array(missions[i]).size() < 2) continue;
		const Array row = missions[i];
		const String id = row[0];
		if (String(row[1]) == name && entrance_map(tables, id) == id && ready(tables, id)) return id;
	}
	return String();
}

bool TripFacts::quick_on(bool portal_keys, const Variant &player_quick, bool server_quick, bool is_admin, const Dictionary &character) {
	if (portal_keys) {
		if (player_quick.get_type() != Variant::NIL) return player_quick.booleanize();
		return server_quick && is_admin;
	}
	const Dictionary sim = character.get("_simulator", Dictionary());
	return Variant(sim.get("quick_mode", false)).booleanize();
}

bool TripFacts::quick_start(bool portal_keys, const Variant &player_quick, bool server_quick, const Dictionary &character) {
	// a player's own /quick, else the server's (/quickserv)
	if (portal_keys) return player_quick.get_type() != Variant::NIL ? player_quick.booleanize() : server_quick;
	return quick_on(portal_keys, player_quick, server_quick, false, character);
}

Array TripFacts::run_entrance_rest(const Dictionary &tables, const String &run, bool quick, int64_t elite_held) {
	// the Derelict's portal opens its first room, /quick or not
	if (base_of(run) == String("derelict_run")) return Array::make(run, false);
	const String normal = quick ? run + String("@boss@default") : run;
	String chosen = EliteKey::destination(elite_held, normal);
	// the Elite full run where it is built, else the Elite boss
	if (chosen != normal && !ready(tables, chosen)) chosen = EliteKey::elite_map();
	return Array::make(chosen, chosen != normal);
}

Dictionary TripFacts::trip_ctx(const Dictionary &tables, const String &destination, const String &here, const String &here_map) {
	Dictionary ctx;
	ctx["destination"] = destination;
	ctx["mission"] = mission_of(tables, destination);
	ctx["here"] = here;
	ctx["here_mission"] = mission_of(tables, here_map);
	ctx["zone"] = mission_zone(tables, destination);
	return ctx;
}

void TripFacts::_bind_methods() {
	ClassDB::bind_static_method("TripFacts", D_METHOD("mission_of", "tables", "map_id"), &TripFacts::mission_of);
	ClassDB::bind_static_method("TripFacts", D_METHOD("mission_zone", "tables", "map_id"), &TripFacts::mission_zone);
	ClassDB::bind_static_method("TripFacts", D_METHOD("mission_titled", "tables", "name"), &TripFacts::mission_titled);
	ClassDB::bind_static_method("TripFacts", D_METHOD("entrance_map", "tables", "map_id"), &TripFacts::entrance_map);
	ClassDB::bind_static_method("TripFacts", D_METHOD("ready", "tables", "map_id"), &TripFacts::ready);
	ClassDB::bind_static_method("TripFacts", D_METHOD("quick_start", "portal_keys", "player_quick", "server_quick", "character"), &TripFacts::quick_start);
	ClassDB::bind_static_method("TripFacts", D_METHOD("quick_on", "portal_keys", "player_quick", "server_quick", "is_admin", "character"), &TripFacts::quick_on);
	ClassDB::bind_static_method("TripFacts", D_METHOD("run_entrance_rest", "tables", "run", "quick", "elite_held"), &TripFacts::run_entrance_rest);
	ClassDB::bind_static_method("TripFacts", D_METHOD("trip_ctx", "tables", "destination", "here", "here_map"), &TripFacts::trip_ctx);
}
