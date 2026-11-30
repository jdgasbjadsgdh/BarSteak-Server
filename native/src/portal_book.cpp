#include "portal_book.h"

#include "portal_rules.h"
#include "script_values.h"

#include <godot_cpp/core/class_db.hpp>

#include <algorithm>
#include <vector>

using namespace godot;
using namespace script_values;

namespace {

bool is_dict(const Variant &v) { return v.get_type() == Variant::DICTIONARY; }

// `portals[key].instance`: a record with that key, a number
bool portal_instance(const Dictionary &portals, const Variant &key, int64_t &instance) {
	if (!is_dict(portals[key])) return false;
	const Dictionary portal = portals[key];
	if (!portal.has("instance") || !num_ok(portal["instance"])) return false;
	instance = as_int(portal["instance"]);
	return true;
}

} // namespace

int64_t PortalBook::instance_of(const String &key) { return key.contains("#") ? key.get_slice("#", 1).to_int() : 0; }

bool PortalBook::boss_portal(const String &mission) {
	if (PortalRules::untimed(mission)) return true;
	const String base = mission.get_slice("@", 0).get_slice("#", 0);
	return base == String("hive") || base == String("hive_elite");
}

int64_t PortalBook::capacity(const String &mission, int64_t override) { return override > 0 ? override : PortalRules::capacity(mission); }

Variant PortalBook::portal_holds(const Dictionary &portals, int64_t instance, int64_t now, int64_t capacity_override) {
	const Array keys = portals.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Variant key = keys[i];
		if (!is_dict(portals[key])) return Variant();
		const Dictionary portal = portals[key];
		// _portal_mission(key: String)
		if (key.get_type() != Variant::STRING && key.get_type() != Variant::STRING_NAME) return Variant();
		const Variant mission_v = portal.get("mission", key);
		if (!str_ok(mission_v)) return Variant();
		const String mission = mission_v;
		if (boss_portal(mission)) continue;
		if (!portal.has("instance") || !num_ok(portal["instance"])) return Variant();
		if (as_int(portal["instance"]) != instance) continue;
		if (!portal.has("closes_at") || !num_ok(portal["closes_at"])) return Variant();
		if (!(now < as_int(portal["closes_at"]))) continue;
		if (!portal.has("entered") || !num_ok(portal["entered"])) return Variant();
		if (!(as_int(portal["entered"]) < capacity(mission, capacity_override))) continue;
		if (!portal.get("wiped", false).booleanize()) return true;
	}
	return false;
}

bool PortalBook::hub_kept(const String &key, const Dictionary &locations, bool close_hubs) {
	if (close_hubs) return false;
	if (key == String("eschaton")) return true;
	return key.begins_with("home:") && locations.has(key.get_slice(":", 1).to_int());
}

Variant PortalBook::empty_rooms(Dictionary rooms, const Dictionary &locations, const Dictionary &remote_locations, const Dictionary &portals,
		const Dictionary &hub_holds, int64_t now, bool portal_keys, bool close_hubs, int64_t capacity_override, int64_t empty_ms) {
	Dictionary occupied, instances;
	const Array ids = locations.keys();
	for (int64_t i = 0; i < ids.size(); ++i) {
		const Variant at = locations[ids[i]];
		if (!str_ok(at)) return Variant();
		occupied[at] = true;
		instances[instance_of(String(at))] = true;
	}
	const Array remote = remote_locations.keys();
	for (int64_t i = 0; i < remote.size(); ++i) {
		const Variant at = remote_locations[remote[i]];
		if (!str_ok(at)) return Variant();
		instances[instance_of(String(at))] = true;
	}
	// read and check every room first: a deferral changes nothing
	enum Plan { KEEP, WAIT, CLOSE };
	std::vector<Plan> plans;
	const Array keys = rooms.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		if (keys[i].get_type() != Variant::STRING) return Variant(); // `for key: String`
		const String key = keys[i];
		if (!is_dict(rooms[key])) return Variant();
		const Dictionary record = rooms[key];
		const int64_t instance = instance_of(key);
		bool portal_open = false;
		if (portal_keys && instance > 0) {
			const Variant holds = portal_holds(portals, instance, now, capacity_override);
			if (holds.get_type() == Variant::NIL) return Variant();
			portal_open = bool(holds) || hub_holds.has(instance);
		}
		if (occupied.has(key) || (instance > 0 && instances.has(instance)) || !record.get("visited", false).booleanize() || portal_open ||
				hub_kept(key, locations, close_hubs)) {
			plans.push_back(KEEP);
			continue;
		}
		int64_t since = now;
		if (record.has("empty_since")) {
			if (!num_ok(record["empty_since"])) return Variant();
			since = as_int(record["empty_since"]);
		}
		plans.push_back(now - since < empty_ms ? WAIT : CLOSE);
	}
	Array due;
	for (int64_t i = 0; i < keys.size(); ++i) {
		Dictionary record = rooms[keys[i]];
		if (plans[i] == KEEP) {
			record.erase("empty_since");
			continue;
		}
		if (!record.has("empty_since")) record["empty_since"] = now;
		if (plans[i] == CLOSE) due.append(keys[i]);
	}
	return due;
}

Variant PortalBook::portal_expired(const Dictionary &portal, int64_t now, int64_t capacity) {
	if (portal.is_empty()) return String();
	if (!portal.has("closes_at") || !num_ok(portal["closes_at"])) return Variant();
	if (now >= as_int(portal["closes_at"])) return String("timer");
	if (!portal.has("entered") || !num_ok(portal["entered"])) return Variant();
	return as_int(portal["entered"]) >= capacity ? String("full") : String();
}

Dictionary PortalBook::portal_open(int64_t instance, const String &mission, int64_t now, int64_t closes_at, const String &entrance, int64_t gate) {
	Dictionary portal;
	portal["instance"] = instance;
	portal["mission"] = mission;
	portal["opened_at"] = now;
	portal["closes_at"] = closes_at;
	portal["entered"] = 0;
	portal["entrance"] = entrance;
	if (gate > 0) portal["gate"] = gate;
	return portal;
}

Variant PortalBook::portal_enter(Dictionary portal, int64_t now, bool untimed, int64_t capacity, int64_t crowd, int64_t crowd_ms) {
	if (!portal.has("entered") || !num_ok(portal["entered"])) return Variant();
	if (!portal.has("instance") || !num_ok(portal["instance"])) return Variant();
	const int64_t entered = as_int(portal["entered"]) + 1;
	const bool crowded = entered > crowd && !untimed;
	if (crowded && (!portal.has("closes_at") || !num_ok(portal["closes_at"]))) return Variant();
	portal["entered"] = entered;
	if (crowded) portal["closes_at"] = std::min<int64_t>(as_int(portal["closes_at"]), now + crowd_ms);
	return Array::make(as_int(portal["instance"]), entered, portal.get("closes_at", Variant()), entered >= capacity);
}

Variant PortalBook::instance_portals(const Dictionary &portals, int64_t instance) {
	Array out;
	const Array keys = portals.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		int64_t own = 0;
		if (!portal_instance(portals, keys[i], own)) return Variant();
		if (own == instance) out.append(keys[i]);
	}
	return out;
}

Variant PortalBook::mark_wiped(Dictionary portals, int64_t instance) {
	const Variant keys = instance_portals(portals, instance);
	if (keys.get_type() == Variant::NIL) return Variant();
	const Array marked = keys;
	for (int64_t i = 0; i < marked.size(); ++i) {
		Dictionary portal = portals[marked[i]];
		portal["wiped"] = true;
	}
	return marked;
}

Variant PortalBook::clear_wiped(Dictionary portals, int64_t instance) {
	const Variant keys = instance_portals(portals, instance);
	if (keys.get_type() == Variant::NIL) return Variant();
	const Array cleared = keys;
	for (int64_t i = 0; i < cleared.size(); ++i) {
		Dictionary portal = portals[cleared[i]];
		portal.erase("wiped");
	}
	return cleared;
}

namespace {

// character.accountprops.progress.keys: an Array of {zone, count} records
bool key_rows(const Dictionary &character, Dictionary &account, Dictionary &progress, Array &rows) {
	const Variant account_v = character.get("accountprops", Dictionary());
	if (!is_dict(account_v)) return false;
	account = account_v;
	const Variant progress_v = account.get("progress", Dictionary());
	if (!is_dict(progress_v)) return false;
	progress = progress_v;
	const Variant rows_v = progress.get("keys", Array());
	if (rows_v.get_type() != Variant::ARRAY) return false;
	rows = rows_v;
	return true;
}

} // namespace

Variant PortalBook::held_keys(const Dictionary &character, int64_t zone) {
	if (character.is_empty()) return -1;
	Dictionary account, progress;
	Array rows;
	if (!key_rows(character, account, progress, rows)) return Variant();
	for (int64_t i = 0; i < rows.size(); ++i) {
		if (!is_dict(rows[i])) return Variant();
		const Dictionary entry = rows[i];
		if (!num_ok(entry.get("zone", -1))) return Variant();
		if (as_int(entry.get("zone", -1)) != zone) continue;
		if (!num_ok(entry.get("count", 0))) return Variant();
		return as_int(entry.get("count", 0));
	}
	return 0;
}

Variant PortalBook::spend_key(Dictionary character, int64_t zone) {
	if (character.is_empty()) return -1;
	Dictionary account, progress;
	Array rows;
	if (!key_rows(character, account, progress, rows)) return Variant();
	for (int64_t i = 0; i < rows.size(); ++i) {
		if (!is_dict(rows[i])) return Variant();
		Dictionary entry = rows[i];
		if (!num_ok(entry.get("zone", -1))) return Variant();
		if (as_int(entry.get("zone", -1)) != zone) continue;
		if (!num_ok(entry.get("count", 0))) return Variant();
		if (as_int(entry.get("count", 0)) <= 0) continue;
		const int64_t left = as_int(entry["count"]) - 1;
		entry["count"] = left;
		progress["keys"] = rows;
		account["progress"] = progress;
		character["accountprops"] = account;
		return left;
	}
	return -1;
}

Variant PortalBook::left_mission(Dictionary mission_damage, const Dictionary &rooms, const Variant &id, const String &from_key, const String &to_key, bool dead) {
	if (!is_dict(rooms.get(from_key, Variant()))) return Variant();
	const Variant tally_v = Dictionary(rooms[from_key]).get("tally", from_key);
	if (!str_ok(tally_v)) return Variant();
	const String tally = tally_v;
	if (!to_key.is_empty() && rooms.has(to_key)) {
		if (!is_dict(rooms[to_key])) return Variant();
		const Variant other = Dictionary(rooms[to_key]).get("tally", to_key);
		if (!str_ok(other)) return Variant();
		if (String(other) == tally) return 0;
	}
	if (dead && !to_key.is_empty()) return 1;
	Dictionary entry;
	if (mission_damage.has(tally)) {
		if (!is_dict(mission_damage[tally])) return Variant();
		entry = mission_damage[tally];
		if (entry.has("left") && !is_dict(entry["left"])) return Variant();
	} else {
		entry["damage"] = Dictionary();
		entry["called"] = false;
		mission_damage[tally] = entry;
	}
	if (!entry.has("left")) entry["left"] = Dictionary();
	Dictionary left = entry["left"];
	const bool first = !left.has(id);
	left[id] = true;
	return first ? 2 : 3;
}

Variant PortalBook::set_instance_seed(Dictionary seeds, int64_t instance, int64_t run_seed) {
	if (seeds.has(instance)) {
		if (!num_ok(seeds[instance])) return Variant();
		if (as_int(seeds[instance]) == run_seed) return false;
	}
	seeds[instance] = run_seed;
	// closed instances' seeds go once there are many (instance ids only grow)
	while (seeds.size() > SEEDS_KEPT) seeds.erase(seeds.keys()[0]);
	return true;
}

// 1 .. 2^30-1: positive in every field it goes into
int64_t PortalBook::new_run_seed(int64_t random) { return 1 + random % 0x3ffffffe; }

void PortalBook::_bind_methods() {
	ClassDB::bind_static_method("PortalBook", D_METHOD("instance_of", "key"), &PortalBook::instance_of);
	ClassDB::bind_static_method("PortalBook", D_METHOD("boss_portal", "mission"), &PortalBook::boss_portal);
	ClassDB::bind_static_method("PortalBook", D_METHOD("capacity", "mission", "override"), &PortalBook::capacity);
	ClassDB::bind_static_method("PortalBook", D_METHOD("portal_holds", "portals", "instance", "now", "capacity_override"), &PortalBook::portal_holds);
	ClassDB::bind_static_method("PortalBook", D_METHOD("hub_kept", "key", "locations", "close_hubs"), &PortalBook::hub_kept);
	ClassDB::bind_static_method("PortalBook", D_METHOD("empty_rooms", "rooms", "locations", "remote_locations", "portals", "hub_holds", "now", "portal_keys", "close_hubs", "capacity_override", "empty_ms"),
			&PortalBook::empty_rooms);
	ClassDB::bind_static_method("PortalBook", D_METHOD("portal_expired", "portal", "now", "capacity"), &PortalBook::portal_expired);
	ClassDB::bind_static_method("PortalBook", D_METHOD("portal_open", "instance", "mission", "now", "closes_at", "entrance", "gate"), &PortalBook::portal_open);
	ClassDB::bind_static_method("PortalBook", D_METHOD("portal_enter", "portal", "now", "untimed", "capacity", "crowd", "crowd_ms"), &PortalBook::portal_enter);
	ClassDB::bind_static_method("PortalBook", D_METHOD("instance_portals", "portals", "instance"), &PortalBook::instance_portals);
	ClassDB::bind_static_method("PortalBook", D_METHOD("mark_wiped", "portals", "instance"), &PortalBook::mark_wiped);
	ClassDB::bind_static_method("PortalBook", D_METHOD("clear_wiped", "portals", "instance"), &PortalBook::clear_wiped);
	ClassDB::bind_static_method("PortalBook", D_METHOD("held_keys", "character", "zone"), &PortalBook::held_keys);
	ClassDB::bind_static_method("PortalBook", D_METHOD("spend_key", "character", "zone"), &PortalBook::spend_key);
	ClassDB::bind_static_method("PortalBook", D_METHOD("left_mission", "mission_damage", "rooms", "id", "from_key", "to_key", "dead"), &PortalBook::left_mission);
	ClassDB::bind_static_method("PortalBook", D_METHOD("set_instance_seed", "seeds", "instance", "run_seed"), &PortalBook::set_instance_seed);
	ClassDB::bind_static_method("PortalBook", D_METHOD("new_run_seed", "random"), &PortalBook::new_run_seed);
}
