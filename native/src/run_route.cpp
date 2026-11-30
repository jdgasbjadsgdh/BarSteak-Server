#include "run_route.h"

#include "gds_rules.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

using namespace godot;

namespace {

const char *const SEPARATOR = "@";
// WorldRunState.DOOR_MP: a walk-in door's side, 100 logical px
constexpr int64_t DOOR_MP = 51200;

// WorldRunState's SC_RUNS and FOREST_RUNS (run_rules.cpp keeps the same lists)
bool sc_run(const String &map_id) { return map_id == "sc_run" || map_id == "esc_run"; }
bool forest_run(const String &map_id) { return map_id == "eff_run" || map_id == "ff_run"; }

// "%s#%d" % [base, run_seed]
String roles_id(const String &base, int64_t run_seed) { return base + String("#") + String::num_int64(run_seed); }

// The rows of `for row in x` when x is an Array; false where the script
// would stop or iterate something else (the script answers then). `none`:
// the loop runs no iteration.
bool rows_of(const Variant &value, Array &r_rows, bool &r_none) {
	r_none = false;
	if (gds::is_array(value)) {
		r_rows = value;
		return true;
	}
	r_none = gds::loops_none(value);
	return r_none;
}

} // namespace

Array RunRoute::maps() {
	return Array::make("fb_run", "tl_run", "fc_run", "st_run", "efb_run", "eff_run", "ff_run", "eub_run", "ub_run", "est_run", "egy_run",
			"etl_run", "efc_run", "sc_run", "esc_run", "evq_run", "vq_run", "derelict_run", "gy_run");
}

Array RunRoute::godot_runs() {
	return Array::make("efc_run", "fc_run");
}

String RunRoute::base_map(const String &map) {
	return map.get_slice(SEPARATOR, 0);
}

String RunRoute::map_role(const String &map) {
	return map.get_slice_count(SEPARATOR) > 1 ? map.get_slice(SEPARATOR, 1) : String("entry");
}

String RunRoute::map_entry(const String &map) {
	return map.get_slice_count(SEPARATOR) > 2 ? map.get_slice(SEPARATOR, 2) : String("default");
}

bool RunRoute::is_run(const String &map) {
	static const Array all = maps();
	return all.has(base_map(map));
}

bool RunRoute::is_sc_run(const String &map) {
	return sc_run(base_map(map));
}

String RunRoute::boss_destination(const String &map) {
	return base_map(map) + String(SEPARATOR) + String("boss") + String(SEPARATOR) + String("default");
}

String RunRoute::address(const String &map_id, const String &role, const String &at) {
	return map_id + String(SEPARATOR) + role + String(SEPARATOR) + at;
}

bool RunRoute::map_needs_roles(const String &destination) {
	return is_run(destination) && destination.get_slice_count(SEPARATOR) >= 2;
}

Dictionary RunRoute::map_answer(const String &destination, const Array &roles) {
	Dictionary out;
	const String role = map_role(destination);
	// (roles unknown -- no kernel here: the trip as before)
	if (roles.is_empty() || roles.has(role)) {
		out["ok"] = true;
		out["destination"] = destination;
		return out;
	}
	out["ok"] = false;
	out["message"] = base_map(destination) + String(" has no room '") + role + String("'. Its rooms: ") +
			String(", ").join(PackedStringArray(roles)) + String(".");
	return out;
}

Variant RunRoute::known_roles(const String &map, int64_t run_seed, const Dictionary &run_caches, const Dictionary &roles_known) {
	const String base = base_map(map);
	// an open run of the same map and seed: its manifest's roles
	const Array keys = run_caches.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Variant key = keys[i];
		const Variant cache = run_caches[key];
		if (!gds::str_ok(key)) return Variant();
		if (String(key).get_slice("#", 0) != base || !gds::instance_valid(cache)) continue;
		Variant state;
		if (!gds::member(cache, "state", state)) return Variant();
		if (state.get_type() == Variant::NIL) continue;
		Variant seed_value;
		if (!gds::member(state, "seed_value", seed_value) || !gds::num_ok(seed_value)) return Variant();
		if (gds::as_int(seed_value) != run_seed) continue;
		Variant manifest;
		if (!gds::member(state, "manifest", manifest) || !gds::is_dict(manifest)) return Variant();
		if (Dictionary(manifest).is_empty()) continue;
		const Variant roles = Dictionary(manifest).get("roles", Array());
		if (!gds::array_ok(roles)) return Variant();
		return Array(roles);
	}
	const String id = roles_id(base, run_seed);
	if (roles_known.has(id)) {
		const Variant roles = roles_known[id];
		return gds::array_ok(roles) ? Variant(Array(roles)) : Variant();
	}
	// the Cathedral's room names are the same for every seed
	if (sc_run(base) && roles_known.has(base)) {
		const Variant roles = roles_known[base];
		return gds::array_ok(roles) ? Variant(Array(roles)) : Variant();
	}
	return false;
}

void RunRoute::remember_roles(Dictionary roles_known, const String &base, int64_t run_seed, const Array &roles) {
	// one entry a seed, and each run instance has its own: bounded
	if (roles_known.size() >= 256) roles_known.clear();
	if (roles.is_empty()) return;
	roles_known[roles_id(base, run_seed)] = roles;
	if (sc_run(base)) roles_known[base] = roles;
}

Variant RunRoute::midboss_exit_door(Dictionary recipe) {
	const Variant metadata = recipe.get("metadata", Dictionary());
	if (!gds::is_dict(metadata)) return Variant();
	const Variant scene = Dictionary(metadata).get("encounter_scene", Dictionary());
	int64_t right = 0;
	if (gds::is_dict(scene)) {
		const Variant value = Dictionary(scene).get("right", int64_t(0));
		if (!gds::num_ok(value)) return Variant();
		right = gds::mul(gds::as_int(value), 256);
	}
	const Variant links_value = recipe.get("links", Dictionary());
	if (!gds::is_dict(links_value)) return gds::loops_none(links_value) ? Variant(true) : Variant();
	const Dictionary links = links_value;
	const Array keys = links.keys();

	// First everything the script would read, in its order, changing nothing:
	// a recipe it stops on halfway is left whole for it.
	Array doors_links, doors_props;
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Variant key = keys[i];
		const Variant link_value = links[key];
		if (!gds::is_dict(link_value)) return Variant();
		const Dictionary link = link_value;
		const Variant interaction = link.get("interaction", "");
		if (!gds::str_ok(interaction)) return Variant();
		if (String(interaction) != "interact") continue;
		const Variant external = link.get("external", false);
		if (!gds::bool_ok(external)) return Variant();
		if (external.booleanize()) continue;
		Variant world, objects;
		if (!gds::member(recipe, "world", world) || !gds::member(world, "objects", objects)) return Variant();
		Array rows;
		bool none = false;
		if (!rows_of(objects, rows, none)) return Variant();
		Array matched;
		for (int64_t r = 0; r < rows.size(); ++r) {
			const Variant row_value = rows[r];
			if (!gds::is_array(row_value)) return Variant();
			const Array row = row_value;
			if (row.size() < 1 || !gds::num_ok(row[0]) || !gds::num_ok(key)) return Variant();
			if (gds::as_int(row[0]) != gds::as_int(key)) continue;
			if (row.size() < 2 || !gds::is_dict(row[1])) return Variant();
			const Dictionary p = row[1];
			if (!gds::num_ok(p.get("ymp", int64_t(0))) || !gds::num_ok(p.get("hmp", int64_t(0)))) return Variant();
			if (right <= 0 && (!gds::num_ok(p.get("xmp", int64_t(0))) || !gds::num_ok(p.get("wmp", int64_t(0))))) return Variant();
			matched.append(p);
		}
		doors_links.append(link);
		doors_props.append(matched);
	}

	for (int64_t i = 0; i < doors_links.size(); ++i) {
		Dictionary link = doors_links[i];
		link["interaction"] = "native-door-boundary";
		link["trigger"] = "native-door-boundary";
		link["evidence"] = "USER-STATED 2026-10-21: a door like the other rooms, replacing the SIM victory portal";
		const Array matched = doors_props[i];
		for (int64_t r = 0; r < matched.size(); ++r) {
			Dictionary p = matched[r];
			const int64_t bottom = gds::add(gds::as_int(p.get("ymp", int64_t(0))), gds::as_int(p.get("hmp", int64_t(0))));
			const int64_t edge = right > 0 ? right : gds::add(gds::as_int(p.get("xmp", int64_t(0))), gds::as_int(p.get("wmp", int64_t(0))));
			p.erase("interact");
			p.erase("interactdescription");
			Dictionary door;
			door["vid"] = "forest.nextdoor";
			door["xmp"] = gds::sub(edge, DOOR_MP);
			door["ymp"] = gds::sub(bottom, DOOR_MP);
			door["wmp"] = DOOR_MP;
			door["hmp"] = DOOR_MP;
			p.merge(door, true);
		}
	}
	return true;
}

Variant RunRoute::replaced_doors(const String &map_id, const String &role, const String &current, const Dictionary &rooms) {
	Dictionary out;
	if (!forest_run(map_id) || (role.is_empty() ? current : role) != "mid") return out;
	if (!rooms.has("mid")) return int64_t(NEEDS_ROOM);
	const Variant record = rooms["mid"];
	Variant recipe;
	if (!gds::is_dict(record) || !gds::member(record, "recipe", recipe) || !gds::is_dict(recipe)) return Variant();
	const Variant links = Dictionary(recipe).get("links", Dictionary());
	Array keys;
	if (!gds::iterate(links, keys)) return Variant();
	for (int64_t i = 0; i < keys.size(); ++i) {
		if (!gds::num_ok(keys[i])) return Variant();
		out[gds::as_int(keys[i])] = true;
	}
	return out;
}

Variant RunRoute::unlock(const Dictionary &rooms, const String &current, const String &key, const String &role) {
	const String name = role.is_empty() ? current : role;
	if (!rooms.has(name)) return int64_t(NEEDS_ROOM);
	const Variant record = rooms[name];
	if (!gds::is_dict(record)) return Variant();
	if (Dictionary(record).is_empty()) return false;
	Variant flags_value;
	if (!gds::member(record, "flags", flags_value) || !gds::is_dict(flags_value)) return Variant();
	Dictionary flags = flags_value;
	if (flags.get(key, false).booleanize()) return false;
	flags[key] = true;
	return true;
}

bool RunRoute::mark_defeated(Dictionary defeated, Dictionary progress, const String &current, const String &role) {
	const String name = role.is_empty() ? current : role;
	if (defeated.has(name)) return false;
	defeated[name] = true;
	// `progress.completed = true`: a key the script adds this way is a
	// StringName (an existing "completed" key is kept as it is)
	if (name == "boss") progress[StringName("completed")] = true;
	return true;
}

Variant RunRoute::activate(Dictionary activated, const Dictionary &progress, const String &colour) {
	if (!activated.has(colour) || activated[colour].booleanize()) return false;
	if (colour == "yellow") {
		// mid_defeated: bool(progress.mid_defeated)
		if (!progress.has("mid_defeated") || !gds::bool_ok(progress["mid_defeated"])) return Variant();
		if (!progress["mid_defeated"].booleanize()) return false;
	}
	activated[colour] = true;
	return true;
}

Variant RunRoute::boss_open(const Dictionary &activated) {
	for (const char *colour : { "green", "purple", "yellow" }) {
		if (!activated.has(colour)) return Variant();
		if (!activated[colour].booleanize()) return false;
	}
	return true;
}

Variant RunRoute::status(const String &map_id, int64_t seed, int64_t source_seed, int64_t plan_index, const String &current,
		const String &entry, const Dictionary &progress, const Dictionary &defeated, const Dictionary &activated, int64_t transitions) {
	if (!progress.has("completed") || !gds::bool_ok(progress["completed"])) return Variant();
	if (!progress.has("mid_defeated") || !gds::bool_ok(progress["mid_defeated"])) return Variant();
	Dictionary out;
	out["map"] = map_id;
	out["seed"] = seed;
	out["source_seed"] = source_seed;
	out["plan"] = plan_index;
	out["room"] = current;
	out["entry"] = entry;
	out["completed"] = progress["completed"].booleanize();
	out["defeated"] = defeated.keys();
	out["switches"] = activated.duplicate();
	out["mid_defeated"] = progress["mid_defeated"].booleanize();
	out["transitions"] = transitions;
	return out;
}

Variant RunRoute::link_target(const Dictionary &link) {
	const Variant destination = link.get("destination", "");
	const Variant entry = link.get("entry", "default");
	if (!gds::str_ok(destination) || !gds::str_ok(entry)) return Variant();
	return Array::make(String(destination), String(entry));
}

void RunRoute::_bind_methods() {
	ClassDB::bind_static_method("RunRoute", D_METHOD("maps"), &RunRoute::maps);
	ClassDB::bind_static_method("RunRoute", D_METHOD("godot_runs"), &RunRoute::godot_runs);
	ClassDB::bind_static_method("RunRoute", D_METHOD("base_map", "map"), &RunRoute::base_map);
	ClassDB::bind_static_method("RunRoute", D_METHOD("map_role", "map"), &RunRoute::map_role);
	ClassDB::bind_static_method("RunRoute", D_METHOD("map_entry", "map"), &RunRoute::map_entry);
	ClassDB::bind_static_method("RunRoute", D_METHOD("is_run", "map"), &RunRoute::is_run);
	ClassDB::bind_static_method("RunRoute", D_METHOD("is_sc_run", "map"), &RunRoute::is_sc_run);
	ClassDB::bind_static_method("RunRoute", D_METHOD("boss_destination", "map"), &RunRoute::boss_destination);
	ClassDB::bind_static_method("RunRoute", D_METHOD("address", "map_id", "role", "at"), &RunRoute::address);
	ClassDB::bind_static_method("RunRoute", D_METHOD("map_needs_roles", "destination"), &RunRoute::map_needs_roles);
	ClassDB::bind_static_method("RunRoute", D_METHOD("map_answer", "destination", "roles"), &RunRoute::map_answer);
	ClassDB::bind_static_method("RunRoute", D_METHOD("known_roles", "map", "run_seed", "run_caches", "roles_known"), &RunRoute::known_roles);
	ClassDB::bind_static_method("RunRoute", D_METHOD("remember_roles", "roles_known", "base", "run_seed", "roles"), &RunRoute::remember_roles);
	ClassDB::bind_static_method("RunRoute", D_METHOD("midboss_exit_door", "recipe"), &RunRoute::midboss_exit_door);
	ClassDB::bind_static_method("RunRoute", D_METHOD("replaced_doors", "map_id", "role", "current", "rooms"), &RunRoute::replaced_doors);
	ClassDB::bind_static_method("RunRoute", D_METHOD("unlock", "rooms", "current", "key", "role"), &RunRoute::unlock);
	ClassDB::bind_static_method("RunRoute", D_METHOD("mark_defeated", "defeated", "progress", "current", "role"), &RunRoute::mark_defeated);
	ClassDB::bind_static_method("RunRoute", D_METHOD("activate", "activated", "progress", "colour"), &RunRoute::activate);
	ClassDB::bind_static_method("RunRoute", D_METHOD("boss_open", "activated"), &RunRoute::boss_open);
	ClassDB::bind_static_method("RunRoute", D_METHOD("status", "map_id", "seed", "source_seed", "plan_index", "current", "entry", "progress",
			"defeated", "activated", "transitions"), &RunRoute::status);
	ClassDB::bind_static_method("RunRoute", D_METHOD("link_target", "link"), &RunRoute::link_target);
}
