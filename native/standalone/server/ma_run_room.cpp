// The standalone server's rooms of lane MA's missions: see ma_run_room.hpp.
// Each function names the GDScript it follows; that script is the
// reference. The publication (create_world, publish and their helpers) is
// retail_game.gd's as lane MB's GodotRunRoom carries it out for a mission
// room (godot_run_room.cpp, itself lane W's run_room.cpp): the same code over
// this room's store, kept apart so no lane edits another's file (a shared
// helper is the obvious next step).
#include "ma_run_room.hpp"
#include "room_targets.hpp"

#include "../data/world_data.hpp"

#include <hp_object_cap.h>
#include <run_rules.h>
#include <run_objects.h>
#include <run_rows.h>
#include <world_decor_state.h>
#include <world_room_data.h>

#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rect2i.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <type_traits>
#include <utility>
#include <cmath>
#include <limits>

using namespace godot;

namespace standalone {

namespace {

constexpr int64_t SPAWN_ID = 1999999;
constexpr int64_t GATE_HP = 1;

// the ready missions MaMission plays (WorldMissions.MISSIONS' maps)
const char *const MAPS[] = { "city_mid", "city_boss", "forest_mid", "forest_boss", "jungle_mid", "jungle_boss", "hulk_mid" };

// RetailRunRoom's data (run_rooms.json): what a mission room's publication reads
struct MaRoomData {
	bool loaded = false;
	Dictionary tile_vids, hit_sounds, pvid, invultime;
	Array silent_prefixes;
	int64_t beacon_id = 1999997;
	int64_t hp_budget = HpObjectCap::BUDGET;
};

MaRoomData &data() {
	static MaRoomData *d = new MaRoomData();
	return *d;
}

Dictionary set_of(const Variant &list) {
	Dictionary out;
	if (list.get_type() != Variant::ARRAY) return out;
	const Array a = list;
	for (int64_t i = 0; i < a.size(); ++i) out[a[i]] = true;
	return out;
}

int64_t I(const Variant &v) {
	return int64_t(v);
}

Dictionary D(const Variant &v) {
	return v.get_type() == Variant::DICTIONARY ? Dictionary(v) : Dictionary();
}

Array A(const Variant &v) {
	return v.get_type() == Variant::ARRAY ? Array(v) : Array();
}

Dictionary object(std::initializer_list<std::pair<const char *, Variant>> fields) {
	Dictionary out;
	for (const auto &field : fields) out[field.first] = field.second;
	return out;
}

Dictionary sub(const Dictionary &record, const char *name) {
	return D(record.get(name, Variant()));
}

Dictionary held(Dictionary record, const char *name) {
	if (record.get(name, Variant()).get_type() != Variant::DICTIONARY) record[name] = Dictionary();
	return record[name];
}

Array arr3(const Variant &a, const Variant &b, const Variant &c) {
	Array out;
	out.push_back(a);
	out.push_back(b);
	out.push_back(c);
	return out;
}

String base_of(const String &map) {
	return map.get_slice("@", 0);
}

// the Vanquished runs, whose mid and boss rooms are the city fights
bool vanquished(const String &map) {
	return map == "evq_run" || map == "vq_run";
}

// WorldRunState.GRAVEYARD_RUNS, whose mid room is hulk_mid's fight
bool graveyard(const String &map) {
	return map == "egy_run" || map == "gy_run";
}

// ---- the Graveyard run's shared state (WorldRunState: activated colours,
// mid_defeated), which lane W's RetailRun keeps. These go through RetailRun's
// accessors where it has them (agreed with lane W: activate(colour),
// activated_colours(), mid_defeated(), set_mid_defeated()); a RetailRun
// without them leaves the state to this room alone (graveyard_local), so a
// link that needs the mid's fall stays shut for RetailRun::allows.

template <typename R, typename = void>
struct shares_graveyard : std::false_type {};
template <typename R>
struct shares_graveyard<R, std::void_t<decltype(std::declval<R &>().set_mid_defeated()), decltype(std::declval<R &>().activate(String())),
								  decltype(std::declval<const R &>().activated_colours()), decltype(std::declval<const R &>().mid_defeated())>>
		: std::true_type {};

template <typename R>
bool run_mid_defeated(const R &run, const MaGraveyardLocal &local) {
	if constexpr (shares_graveyard<R>::value) return run.mid_defeated();
	else return local.mid;
}

template <typename R>
void run_set_mid_defeated(R &run, MaGraveyardLocal &local) {
	if constexpr (shares_graveyard<R>::value) run.set_mid_defeated();
	else local.mid = true;
}

template <typename R>
Dictionary run_activated(const R &run, const MaGraveyardLocal &local) {
	if constexpr (shares_graveyard<R>::value) return run.activated_colours();
	else return local.colours;
}

// WorldRunState.activate: true when the colour was switched on now
template <typename R>
bool run_activate(R &run, MaGraveyardLocal &local, const String &colour) {
	if constexpr (shares_graveyard<R>::value) return run.activate(colour);
	else {
		if (!local.colours.has(colour) || bool(local.colours[colour])) return false;
		if (colour == "yellow" && !local.mid) return false;
		local.colours[colour] = true;
		return true;
	}
}

bool walk_in(const Dictionary &link) {
	const String trigger = link.get("trigger", link.get("interaction", ""));
	return trigger == "native-door-boundary" || trigger == "boundary";
}

// FullRun._dynamic_ids_script with the nested fight's (_mid.dynamic_ids())
Array run_dynamic_ids(const Dictionary &recipe, const Dictionary &manifest, const Array &mission_ids) {
	Array ids = A(recipe.get("dynamic_ids", Array())).duplicate();
	const Array links = D(recipe.get("links", Dictionary())).keys();
	for (int64_t i = 0; i < links.size(); ++i) ids.append(String(links[i]).to_int());
	const Array switches = D(recipe.get("switches", Dictionary())).keys();
	for (int64_t i = 0; i < switches.size(); ++i) ids.append(String(switches[i]).to_int());
	ids.append_array(A(D(recipe.get("metadata", Dictionary())).get("encounter_managed_initial_ids", Array())));
	ids.append_array(mission_ids);
	const Array live_terrain = A(manifest.get("live_terrain_vids", Array()));
	const Array rows = A(D(recipe.get("world", Dictionary())).get("objects", Array()));
	for (int64_t i = 0; i < rows.size(); ++i) {
		const Array row = rows[i];
		const Dictionary p = row[1];
		const String vid = p.get("vid", "");
		if (p.has("move") || I(p.get("hitpoints", int64_t(-1))) >= 0 || vid.contains("forcefield") || live_terrain.has(vid)) ids.append(I(row[0]));
	}
	return ids;
}

// ---- retail_game.gd's publication rules (as godot_run_room.cpp carries them) ----

void rearm(Dictionary record, const Variant &oid) {
	held(record, "rearm")[oid] = true;
}

void ungated_max(Dictionary record, const Dictionary &previous, const Variant &oid, Dictionary props) {
	Dictionary ungated = sub(record, "ungated");
	const bool was_gate = bool(D(previous.get(oid, Dictionary())).get("gate", false)) || sub(record, "floors").has(oid);
	sub(record, "floors").erase(oid);
	if (!was_gate && !ungated.has(oid)) return;
	if (props.has("maxhitpoints") && !ungated.has(oid)) return;
	const int64_t hp = I(props["hitpoints"]);
	if (was_gate || hp > I(ungated.get(oid, int64_t(0)))) {
		record["gate_revision"] = I(record.get("gate_revision", int64_t(0))) + 1;
		ungated[oid] = hp + I(record["gate_revision"]);
		record["ungated"] = ungated;
	}
	props["maxhitpoints"] = I(ungated[oid]);
}

void floor_max(Dictionary record, const Variant &oid, Dictionary props) {
	Dictionary floors = sub(record, "floors");
	if (!floors.has(oid)) {
		record["gate_revision"] = I(record.get("gate_revision", int64_t(0))) + 1;
		const int64_t revision = I(record["gate_revision"]);
		const int64_t own_max = I(props.get("maxhitpoints", int64_t(0)));
		floors[oid] = own_max > 1000 + revision && I(props["hitpoints"]) >= GATE_HP ? own_max - revision : int64_t(0);
		record["floors"] = floors;
	}
	sub(record, "ungated").erase(oid);
	if (I(floors[oid]) > 0) props["maxhitpoints"] = I(floors[oid]);
}

Dictionary gate(Dictionary record, const Dictionary &previous, const Variant &oid, int64_t own_max) {
	Dictionary entry = D(previous.get(oid, Variant()));
	sub(record, "ungated").erase(oid);
	sub(record, "floors").erase(oid);
	const bool gated = bool(entry.get("gate", false));
	if (!gated || I(entry["low"]) < I(entry["base"])) {
		const int64_t base = gated && I(entry["base"]) == GATE_HP ? GATE_HP + 1 : GATE_HP;
		record["gate_revision"] = I(record.get("gate_revision", int64_t(0))) + 1;
		const int64_t revision = I(record["gate_revision"]);
		const int64_t max_hp = own_max > 1000 + revision ? own_max - revision : GATE_HP + revision;
		Dictionary fresh;
		fresh["gate"] = true;
		fresh["base"] = base;
		fresh["low"] = base;
		fresh["revision"] = revision;
		fresh["seq"] = I(record.get("pub_seq", int64_t(0)));
		fresh["max"] = max_hp;
		entry = fresh;
	}
	Dictionary pools = record["damage_pools"];
	pools[oid] = entry;
	return entry;
}

void pool_gated(Dictionary record, const Dictionary &previous, const Variant &oid, Dictionary props) {
	if (!props.has("hitpoints")) return;
	const int64_t hp = I(props["hitpoints"]);
	if (hp > GATE_HP) {
		ungated_max(record, previous, oid, props);
		return;
	}
	if (hp == -1) return;
	if (I(props.get("ownertype", int64_t(0))) == 1) return;
	if (props.has("removetype") && (I(props["removetype"]) & 1)) return;
	const bool placeholder = hp == 1 && I(props.get("maxhitpoints", int64_t(1))) <= 1;
	const bool counter = I(props.get("removetype", int64_t(1))) == 0;
	if (!(placeholder || counter)) return;
	if (bool(props.get("invulnerable", false))) {
		floor_max(record, oid, props);
		return;
	}
	const Dictionary entry = gate(record, previous, oid, I(props.get("maxhitpoints", int64_t(0))));
	props["hitpoints"] = I(entry["base"]);
	props["maxhitpoints"] = I(entry["max"]);
}

void refusing_state(Dictionary record, const Variant &oid, bool refusing) {
	Dictionary refused = sub(record, "refusing");
	if (refusing) {
		refused[oid] = true;
		record["refusing"] = refused;
		sub(record, "own_credit").erase(oid);
		sub(record, "rearm").erase(oid);
		return;
	}
	if (!refused.has(oid)) return;
	refused.erase(oid);
	Dictionary ends = sub(record, "refusal_end");
	ends[oid] = I(record.get("pub_seq", int64_t(0)));
	record["refusal_end"] = ends;
	rearm(record, oid);
}

int64_t unechoed(Dictionary record, const Variant &oid, int64_t hp) {
	Dictionary own = sub(record, "own_credit");
	int64_t value = hp;
	if (own.has(oid)) {
		const Array entry = own[oid];
		if (hp != I(entry[1])) {
			own.erase(oid);
			if (hp > I(entry[1])) rearm(record, oid);
		} else {
			value = hp + I(entry[0]);
		}
	}
	Dictionary r = sub(record, "rearm");
	if (r.has(oid)) {
		r.erase(oid);
		if (value == I(D(sub(record, "objects").get(oid, Dictionary())).get("hitpoints", value - 1))) value += 1;
	}
	return value;
}

void client_law(Dictionary record, const Variant &oid, const Dictionary &meta, const Dictionary &props, Dictionary row) {
	Dictionary laws = held(record, "client_laws");
	const Variant law = props.get("move", Variant());
	const bool law_dict = law.get_type() == Variant::DICTIONARY;
	// (retail_game.gd _marker_flight: the Cathedral boss's summons only)
	const bool flown = law_dict && !Dictionary(law).is_empty() && !Dictionary(law).has("to") && !bool(meta.get("placed", false));
	if (!laws.has(oid)) laws[oid] = flown && !sub(record, "objects").has(oid);
	if (flown && bool(laws[oid])) {
		row["move"] = law;
		return;
	}
	laws[oid] = false;
	row.erase("move");
}

} // namespace

// ------------------------------------------------------------------ data

bool MaRunRoom::load_data(const String &path, std::string *r_error) {
	const String text = FileAccess::get_file_as_string(path);
	const Variant parsed = JSON::parse_string(text);
	if (parsed.get_type() != Variant::DICTIONARY) {
		*r_error = "Could not read " + std::string(path.utf8().get_data());
		return false;
	}
	const Dictionary d = WorldRoomData::ints(parsed);
	MaRoomData &out = data();
	out.tile_vids = set_of(d.get("tile_vids", Array()));
	out.hit_sounds = D(d.get("hit_sounds", Dictionary()));
	out.pvid = D(d.get("pvid", Dictionary()));
	out.invultime = D(d.get("invultime", Dictionary()));
	out.silent_prefixes = A(d.get("silent_sound_prefixes", Array()));
	out.beacon_id = I(d.get("gate_beacon_id", int64_t(1999997)));
	out.hp_budget = I(d.get("hp_budget", int64_t(HpObjectCap::BUDGET)));
	out.loaded = !out.tile_vids.is_empty();
	if (!out.loaded) *r_error = "run_rooms.json has no tile vids";
	return out.loaded;
}

bool MaRunRoom::data_loaded() {
	return data().loaded;
}

bool MaRunRoom::hosts(const String &map_id, const String &role) {
	const String base = base_of(map_id);
	// FullRun.objects: the Vanquished fights Godot plays (RetailRunRoom::hosts refuses them)
	if (vanquished(base)) return role == "mid" || role == "boss";
	// the Graveyard runs' mid: hulk_mid's fight (their other rooms: lane W's)
	if (graveyard(base)) return role == "mid";
	for (const char *m : MAPS) {
		if (base == m) return role == "entry";
	}
	return false;
}

PackedStringArray MaRunRoom::rooms() {
	PackedStringArray out;
	for (const char *m : MAPS) out.push_back(String(m) + "@entry");
	for (const char *run_map : { "evq_run", "vq_run" })
		for (const char *r : { "mid", "boss" }) out.push_back(String(run_map) + "@" + r);
	for (const char *run_map : { "egy_run", "gy_run" }) out.push_back(String(run_map) + "@mid");
	return out;
}

MaRunRoom::MaRunRoom() = default;
MaRunRoom::~MaRunRoom() = default;

String MaRunRoom::phase() const {
	return adapter.is_valid() ? adapter->get_phase() : String("waiting");
}

int64_t MaRunRoom::publications() const {
	return I(retail_record.get("pub_seq", int64_t(0)));
}

// ------------------------------------------------------------------ open

bool MaRunRoom::fail(const std::string &why, std::string *r_error) {
	*r_error = why;
	has_failed = true;
	failure = why;
	return false;
}

bool MaRunRoom::open(const String &map_id, int64_t seed, const String &role, std::string *r_error) {
	if (!data().loaded) return fail("run room data not loaded", r_error);
	if (!hosts(base_of(map_id), role))
		return fail(std::string("not a room of lane MA's: ") + base_of(map_id).utf8().get_data() + "@" + role.utf8().get_data(), r_error);
	if (vanquished(base_of(map_id)) || graveyard(base_of(map_id))) {
		// a run of its own (RetailRunRoom::open's)
		const std::shared_ptr<RetailRun> made = RetailRun::open(base_of(map_id), seed, r_error);
		if (!made) return fail(*r_error, r_error);
		return open_in(made, role, r_error);
	}
	map = base_of(map_id);
	room_role = role;
	room_seed = seed;
	return open_mission(r_error);
}

// Room._build_world_room for a mission map: its world document, the
// adapter's objects, dynamic and spawn ids, the partition, then
// WorldHost.begin
bool MaRunRoom::open_mission(std::string *r_error) {
	const Variant loaded = bs::data::WorldData::load(map, "world");
	if (loaded.get_type() != Variant::DICTIONARY) {
		return fail("the mission's world is missing", r_error);
	}
	world = loaded;
	// WorldMissions.make_adapter(map, seed) and its objects(world): the
	// tables the adapter's objects() loads (WorldData.load(map, name))
	adapter.instantiate();
	Dictionary tables;
	const PackedStringArray names = MaMission::tables_for(map);
	for (int64_t i = 0; i < names.size(); ++i) tables[names[i]] = bs::data::WorldData::load(map, names[i]);
	room_objects = adapter->open(map, room_seed, tables, world, Dictionary());
	if (room_objects.is_empty()) {
		return fail("the mission made no objects", r_error);
	}
	// WorldRoom.setup's partition
	const Dictionary tiles = data().tile_vids;
	const Callable is_tiles([tiles](const Variant **args, int count) -> Variant { return count > 0 && tiles.has(*args[0]); });
	// (WorldRoom.setup: the adapter's spawn id, else the world's "spawn")
	const int64_t own_spawn = adapter->spawn_id();
	const Variant spawn_id = own_spawn >= 0 ? Variant(own_spawn) : world.get("spawn", int64_t(0));
	const Variant parted = WorldRoomData::partition(room_objects, spawn_id, Dictionary(), Dictionary(), adapter->dynamic_ids(), is_tiles);
	if (parted.get_type() != Variant::DICTIONARY) {
		return fail("the room's partition failed", r_error);
	}
	const Dictionary parts = parted;
	dynamic_ids = parts["dynamic"];
	fight_objects = parts["fight_objects"];
	spawn_props = D(parts.get("spawn", Dictionary()));
	{
		Rect2 fallback;
		const Variant bounds = WorldDecorState::bounds(room_objects);
		if (bounds.get_type() == Variant::ARRAY && bool(Array(bounds)[2])) {
			const Rect2i wb = Array(bounds)[0];
			fallback = Rect2(Vector2(wb.position) * 0.5, Vector2(wb.size) * 0.5);
		}
		const Variant player_bounds = WorldRoomData::player_bounds(room_objects, fallback);
		map_rect = player_bounds.get_type() == Variant::RECT2 ? Rect2(player_bounds) : fallback;
	}
	// WorldHost.begin: the fight objects (its keep_removed_reasons: retail's)
	objects_store = RunObjects::make_store(true);
	RunObjects::begin(objects_store, fight_objects);
	RunObjects::set_terrain(objects_store, parts["solid_rects"], parts["ledge_rects"], parts["solid_polygons"], parts["ledge_polygons"]);
	retail_record["key"] = map;
	retail_record["data"] = world.duplicate(true);
	is_initialized = true;
	return true;
}

// Room._build_world_room for a Vanquished run's room (FullRun as the
// adapter: world_document, objects, dynamic_ids, spawn_id; WorldRoom.setup),
// WorldHost.begin, then FullRun.begin (its walk-in doors, the run's AI kernel
// told the room is active, _refresh_links)
bool MaRunRoom::open_in(const std::shared_ptr<RetailRun> &owner, const String &role, std::string *r_error) {
	if (!data().loaded) return fail("run room data not loaded", r_error);
	run = owner;
	map = run->map_id();
	room_role = role;
	room_seed = run->seed();
	if (!hosts(map, role)) return fail(std::string("not a room of lane MA's: ") + map.utf8().get_data() + "@" + role.utf8().get_data(), r_error);
	cursor_role = role;
	cursor_entry = "default";
	const Dictionary instance = run->room(role, r_error);
	if (instance.is_empty()) return fail(*r_error, r_error);
	room_recipe = instance["recipe"];
	world = D(room_recipe.get("world", Dictionary()));
	adapter.instantiate();
	graveyard_local.colours = object({ { "green", false }, { "purple", false }, { "yellow", false } });
	if (graveyard(map)) {
		if (!open_graveyard_mid()) return fail("the Graveyard mid's fight did not open", r_error);
	} else {
		// FullRun.objects: CityMission.new(source_seed ^ seed, city_mid | city_boss)
		// with, in the normal Vanquished, its normal-stats; its objects(recipe.world)
		const String city = role == "mid" ? "city_mid" : "city_boss";
		Dictionary tables;
		const PackedStringArray names = MaMission::tables_for(city);
		for (int64_t i = 0; i < names.size(); ++i) tables[names[i]] = bs::data::WorldData::load(city, names[i]);
		Dictionary options;
		if (map == "vq_run") {
			const Variant normal = bs::data::WorldData::load("vq_run", "normal-stats");
			if (normal.get_type() == Variant::DICTIONARY) options["normal_rules"] = normal;
		}
		room_objects = adapter->open(city, I(room_recipe.get("source_seed", int64_t(0))) ^ room_seed, tables, world, options);
	}
	if (room_objects.is_empty()) return fail("the room's fight made no objects", r_error);
	const Array extra = run_dynamic_ids(room_recipe, run->descriptor(), adapter->dynamic_ids());
	const Variant spawn_marker = D(room_recipe.get("metadata", Dictionary())).get("spawn_marker_id", Variant());
	const Dictionary tiles = data().tile_vids;
	const Callable is_tiles([tiles](const Variant **args, int count) -> Variant { return count > 0 && tiles.has(*args[0]); });
	const Variant parted = WorldRoomData::partition(room_objects, I(spawn_marker), Dictionary(), Dictionary(), extra, is_tiles);
	if (parted.get_type() != Variant::DICTIONARY) return fail("the room's partition failed", r_error);
	const Dictionary parts = parted;
	dynamic_ids = parts["dynamic"];
	fight_objects = parts["fight_objects"];
	spawn_props = D(parts.get("spawn", Dictionary()));
	{
		Rect2 fallback;
		const Variant bounds = WorldDecorState::bounds(room_objects);
		if (bounds.get_type() == Variant::ARRAY && bool(Array(bounds)[2])) {
			const Rect2i wb = Array(bounds)[0];
			fallback = Rect2(Vector2(wb.position) * 0.5, Vector2(wb.size) * 0.5);
		}
		const Variant player_bounds = WorldRoomData::player_bounds(room_objects, fallback);
		map_rect = player_bounds.get_type() == Variant::RECT2 ? Rect2(player_bounds) : fallback;
	}
	objects_store = RunObjects::make_store(true);
	RunObjects::begin(objects_store, fight_objects);
	RunObjects::set_terrain(objects_store, parts["solid_rects"], parts["ledge_rects"], parts["solid_polygons"], parts["ledge_polygons"]);
	retail_record["key"] = map + "@" + role + "@default";
	retail_record["data"] = world.duplicate(true);
	// FullRun.begin: its walk-in doors never prompt
	{
		Dictionary doors = objects_store["walk_in_doors"];
		const Dictionary links = D(room_recipe.get("links", Dictionary()));
		const Array keys = links.keys();
		for (int64_t i = 0; i < keys.size(); ++i)
			if (walk_in(links[keys[i]])) doors[String(keys[i]).to_int()] = true;
	}
	run->send(object({ { "op", "activate" }, { "role", role } }), role);
	refresh_links();
	is_initialized = true;
	return true;
}

// FullRun.objects for a Graveyard run's mid: the room is the recipe's world
// (WorldData.objects), hulk_mid's fight (HulkMidMission.new(source_seed): its
// pack and roll, objects(WorldData.load("hulk_mid"))) plays on it -- its
// objects_mp the room's rows, next_id the recipe's dynamic_id_start + 1000,
// and in the normal Graveyard (gy_run) _normal_graveyard_mid's rules
bool MaRunRoom::open_graveyard_mid() {
	const Variant rows = WorldRoomData::object_rows(world.get("objects", Array()));
	if (rows.get_type() != Variant::ARRAY) return false;
	Dictionary tables;
	const PackedStringArray names = MaMission::tables_for("hulk_mid");
	for (int64_t i = 0; i < names.size(); ++i) tables[names[i]] = bs::data::WorldData::load("hulk_mid", names[i]);
	if (adapter->open("hulk_mid", I(room_recipe.get("source_seed", int64_t(0))), tables, Dictionary(), Dictionary()).is_empty()) return false;
	room_objects = rows;
	Dictionary state = adapter->get_state();
	Dictionary objects_mp = state["objects_mp"];
	objects_mp.clear();
	for (int64_t i = 0; i < room_objects.size(); ++i) {
		const Dictionary row = room_objects[i];
		objects_mp[I(row["id"])] = Dictionary(row["props"]).duplicate(true);
	}
	state["next_id"] = I(D(room_recipe.get("metadata", Dictionary())).get("dynamic_id_start", int64_t(0))) + 1000;
	if (map == "gy_run") {
		// _normal_graveyard_mid: data/world/gy_run/mid-rules over the pack's own
		const Variant loaded = bs::data::WorldData::load("gy_run", "mid-rules");
		if (loaded.get_type() == Variant::DICTIONARY) {
			const Dictionary rules = WorldRoomData::ints(loaded);
			Dictionary pack = state["pack"];
			Dictionary scene = pack["scene"], entities = pack["entities"], dynamic = pack["dynamic_templates"];
			const Dictionary rs = D(rules.get("scene", Dictionary())), re = D(rules.get("entities", Dictionary())),
							 rd = D(rules.get("dynamic_templates", Dictionary()));
			const Array skeys = rs.keys(), ekeys = re.keys(), dkeys = rd.keys();
			for (int64_t i = 0; i < skeys.size(); ++i) scene[skeys[i]] = rs[skeys[i]];
			for (int64_t i = 0; i < ekeys.size(); ++i)
				if (entities.has(ekeys[i])) Dictionary(entities[ekeys[i]]).merge(re[ekeys[i]], true);
			for (int64_t i = 0; i < dkeys.size(); ++i)
				if (dynamic.has(dkeys[i])) Dictionary(dynamic[dkeys[i]]).merge(rd[dkeys[i]], true);
			Dictionary traps = state["traps"];
			const Dictionary trap_rules = D(entities.get("traps", Dictionary()));
			const Array tkeys = traps.keys();
			for (int64_t i = 0; i < tkeys.size(); ++i) {
				Dictionary trap = traps[tkeys[i]];
				trap["hp"] = I(trap_rules.get("hp", trap["hp"]));
			}
		}
	}
	return true;
}

void MaRunRoom::resumed() {
	if (!run) return;
	armed.clear();
	run->send(object({ { "op", "activate" }, { "role", room_role } }), room_role);
	refresh_links();
}

// Room._arrival_point: WorldRoom.spawn_point (the spawn object's bottom
// centre; the map's centre without one)
Vector2 MaRunRoom::spawn_feet(const String &entry) const {
	// a run room: WorldRunState.destination_spawn
	if (run) return run->destination_spawn(room_role, entry);
	if (spawn_props.is_empty()) return map_rect.get_center();
	return Vector2(float((double(I(spawn_props.get("xmp", 0))) + double(I(spawn_props.get("wmp", 0))) * 0.5) / 512.0),
			float((double(I(spawn_props.get("ymp", 0))) + double(I(spawn_props.get("hmp", 0)))) / 512.0));
}

// retail_game.gd _travel's LoadPVid for a mission: Room.trip_art, its
// exported map's pvid (a decoration's scboss set, a zone's "-s" pack for a
// secret room, as RetailRunRoom::art_pvid)
String MaRunRoom::art_pvid() const {
	// (a run room: the run's map pvid, RetailRunRoom::art_pvid's)
	String pvid = run ? String(data().pvid.get(map, "")) : String(D(bs::data::WorldData::load(map, "map")).get("pvid", ""));
	const String decoration = JSON::stringify(D(D(retail_record.get("data", Dictionary())).get("decoration", Dictionary())));
	if (pvid != "scboss" && decoration.contains("\"scboss.")) pvid = "scboss";
	static const char *SECRET_PACKS[] = { "cave", "city", "dumb", "forest", "hulk", "jungle", "lab" };
	for (const char *pack : SECRET_PACKS) {
		if (pvid != pack) continue;
		const String mark = String("\"") + pack + "-s";
		bool secret = decoration.contains(mark);
		const Dictionary objects = objects_store.get("objects", Dictionary());
		const Array ids = objects.keys();
		for (int64_t i = 0; !secret && i < ids.size(); ++i)
			secret = String(Dictionary(objects[ids[i]]).get("vid", "")).begins_with(String(pack) + "-s.");
		const Array rows = A(D(retail_record.get("data", Dictionary())).get("objects", Array()));
		for (int64_t i = 0; !secret && i < rows.size(); ++i) secret = String(Dictionary(Array(rows[i])[1]).get("vid", "")).begins_with(String(pack) + "-s.");
		if (secret) pvid += "-s";
	}
	return pvid;
}

// ------------------------------------------------------------------ publication

Dictionary MaRunRoom::create_world(int64_t world_id, const Vector2 &spawn, bool quick, int64_t population) {
	retail_record.erase("own_credit");
	Dictionary objects = objects_rows(population);
	retail_record["objects"] = objects;
	objects[SPAWN_ID] = object({ { "xmp", int64_t(UtilityFunctions::roundi(double(spawn.x) * 512)) }, { "ymp", int64_t(UtilityFunctions::roundi(double(spawn.y) * 512)) },
			{ "wmp", int64_t(0) }, { "hmp", int64_t(0) }, { "draw", false }, { "spawn", true }, { "invulnerable", true }, { "removetype", int64_t(0) } });
	retail_record["spawn"] = Dictionary(objects[SPAWN_ID]).duplicate(true);
	Array rows;
	const Array ids = objects.keys();
	for (int64_t i = 0; i < ids.size(); ++i) rows.append(object({ { "objid", I(ids[i]) }, { "props", objects[ids[i]] } }));
	const Dictionary room_data = retail_record["data"];
	Dictionary props = object({ { "zoneid", int64_t(1) }, { "gameid", int64_t(1) }, { "zone", retail_record["key"] }, { "floor", int64_t(0) }, { "gdv", int64_t(0) },
			{ "seed", room_seed }, { "safe", false } });
	props.merge(D(room_data.get("props", Dictionary())), true);
	const Dictionary decoration = D(room_data.get("decoration", Dictionary()));
	if (decoration.has("name")) props["decoration"] = decoration;
	else props.erase("decoration");
	// RoomProperties.of: EXPORTED_INVULTIME_MS (hulk_mid's 10000, the
	// others' 5000: jungle_boss exported, the rest the default)
	props["invultime"] = int64_t(map == "hulk_mid" ? 10000 : 5000);
	if (run) {
		// a run room: the run's own table (RetailRunRoom::create_world)
		const Dictionary invul = D(data().invultime.get(map, Dictionary()));
		props["invultime"] = I(invul.get(room_role, invul.get("default", int64_t(5000))));
	}
	if (quick) props["invultime"] = int64_t(0);
	return object({ { "worldid", world_id }, { "worldprops", props }, { "spawnobj", object({ { "worldid", int64_t(1) }, { "objid", SPAWN_ID } }) },
			{ "worldstate", object({ { "serverworld", object({ { "ownerid", int64_t(1) }, { "obj", rows } }) }, { "clientworld", Array() } }) } });
}

Dictionary MaRunRoom::publish(int64_t population) {
	Dictionary objects = objects_rows(population);
	retail_record["objects"] = objects;
	return objects;
}

// retail_game.gd _objects for a mission room, then _cap_hp_objects
Dictionary MaRunRoom::objects_rows(int64_t population) {
	const MaRoomData &d = data();
	Dictionary &record = retail_record;
	Dictionary out;
	record["pub_seq"] = I(record.get("pub_seq", int64_t(0))) + 1;
	if (record.has("spawn")) out[SPAWN_ID] = Dictionary(record["spawn"]).duplicate(true);
	// _keep_target_boxes, then the targets made anew (object_rows adds the
	// room's interactable objects; as RetailRunRoom::objects_rows)
	RunRows::press_targets_begin(record, int64_t(Time::get_singleton()->get_ticks_msec()));
	{
		const Dictionary dynamic = objects_store["objects"];
		Dictionary copies = held(record, "static_rows");
		const Array rows = A(D(record["data"]).get("objects", Array()));
		for (int64_t i = 0; i < rows.size(); ++i) {
			const Array entry = rows[i];
			const int64_t oid = I(entry[0]);
			if (dynamic.has(oid) || dynamic_ids.has(oid)) continue;
			const Dictionary row = entry[1];
			if (I(row.get("terraintype", int64_t(0))) == 0) continue;
			Array cached = A(copies.get(oid, Variant()));
			if (cached.is_empty() || !UtilityFunctions::is_same(cached[0], row)) {
				cached = Array();
				cached.push_back(row);
				cached.push_back(row.duplicate(true));
				copies[oid] = cached;
			}
			out[oid] = cached[1];
		}
	}
	const Dictionary pools = sub(record, "damage_pools");
	record["damage_pools"] = Dictionary();
	record["receiver_pools_prev"] = pools;
	const bool solo = population == 1;
	if (!solo && record.has("own_credit")) record.erase("own_credit");
	record["hidden_mode"] = false;
	record["hidden"] = Dictionary();
	object_rows(out, pools, solo);
	{
		Dictionary first_seq = held(record, "first_seq"), value_seq = held(record, "value_seq");
		const Dictionary last = sub(record, "objects");
		const int64_t seq = I(record["pub_seq"]);
		const Array keys = out.keys();
		for (int64_t i = 0; i < keys.size(); ++i) {
			const Dictionary row = out[keys[i]];
			if (!row.has("hitpoints")) continue;
			if (!first_seq.has(keys[i])) first_seq[keys[i]] = seq;
			if (I(D(last.get(keys[i], Dictionary())).get("hitpoints", int64_t(-2147483648LL))) != I(row["hitpoints"])) value_seq[keys[i]] = seq;
		}
		const Array firsts = first_seq.keys();
		for (int64_t i = 0; i < firsts.size(); ++i) {
			if (out.has(firsts[i])) continue;
			first_seq.erase(firsts[i]);
			value_seq.erase(firsts[i]);
		}
		if (!record.has("gate_at")) record["gate_at"] = map_rect.position - Vector2(4100, 4100);
		const Vector2 at = record["gate_at"];
		out[d.beacon_id] = object({ { "xmp", int64_t(UtilityFunctions::roundi(double(at.x) * 512)) }, { "ymp", int64_t(UtilityFunctions::roundi(double(at.y) * 512)) },
				{ "wmp", int64_t(0) }, { "hmp", int64_t(0) }, { "draw", false }, { "ownertype", int64_t(1) }, { "hitpoints", seq }, { "removetype", int64_t(0) },
				{ "boundsworld", false }, { "invulnerable", true } });
	}
	for (const char *name : { "ungated", "floors", "refusing", "refusal_end" }) {
		Dictionary table = sub(record, name);
		const Array keys = table.keys();
		for (int64_t i = 0; i < keys.size(); ++i)
			if (!out.has(keys[i])) table.erase(keys[i]);
	}
	{
		const Array values = out.values();
		for (int64_t i = 0; i < values.size(); ++i) {
			if (values[i].get_type() != Variant::DICTIONARY) continue;
			Dictionary row = values[i];
			if (!row.has("hitpoints")) continue;
			const String vid = row.get("vid", "");
			if (!d.hit_sounds.has(vid) || I(row.get("ownertype", int64_t(0))) != 2) continue;
			const String own = row.get("soundprefix", "");
			if (own.is_empty() || d.silent_prefixes.has(own)) row["soundprefix"] = d.hit_sounds[vid];
		}
	}
	HpObjectCap::cap(out, d.hp_budget);
	return out;
}

// retail_game.gd _object_rows_script over the store's live objects
void MaRunRoom::object_rows(Dictionary &out, const Dictionary &pools, bool solo) {
	Dictionary &record = retail_record;
	const Dictionary objects = objects_store["objects"];
	const Dictionary metas = objects_store["meta"];
	{
		Dictionary laws = sub(record, "client_laws");
		const Array keys = laws.keys();
		for (int64_t i = 0; i < keys.size(); ++i)
			if (!objects.has(keys[i])) laws.erase(keys[i]);
	}
	const Array oids = objects.keys();
	for (int64_t i = 0; i < oids.size(); ++i) {
		const Variant oid = I(oids[i]);
		const Dictionary props = objects[oids[i]];
		Dictionary meta = D(metas.get(oids[i], Dictionary()));
		const bool refusing = bool(meta.get("refusing", false));
		Dictionary row = props.duplicate(true);
		out[oid] = row;
		if (row.has("hitpoints") && I(row.get("ownertype", int64_t(0))) != 1) row["boundsworld"] = false;
		if (refusing) {
			if (row.has("hitpoints")) floor_max(record, oid, row);
		} else if (!(meta.has("encounter_hp") && I(meta["encounter_hp"]) > GATE_HP && I(row.get("hitpoints", GATE_HP + 1)) <= GATE_HP)) {
			pool_gated(record, pools, oid, row);
		}
		refusing_state(record, oid, refusing);
		const Dictionary damage_pools = record["damage_pools"];
		if (solo && (sub(record, "own_credit").has(oid) || sub(record, "rearm").has(oid)) && row.has("hitpoints") && !damage_pools.has(oid))
			row["hitpoints"] = unechoed(record, oid, I(props.get("hitpoints", int64_t(0))));
		if (refusing && row.has("hitpoints")) row["hitpoints"] = I(D(sub(record, "objects").get(oid, Dictionary())).get("hitpoints", row["hitpoints"]));
		client_law(record, oid, meta, props, row);
		row.erase("interactlabel");
		// _object_rows_script: an interactable object is a press target
		RunRows::press_target(record, I(oid), props);
	}
}

// ------------------------------------------------------------------ play

// GodotRunRoom::player_row (retail_player.gd update_native's box, PlayerHurt.box)
Dictionary MaRunRoom::player_row(int64_t objid, const String &name, const Dictionary &state) {
	const Vector2 size = Vector2(float(double(state.get("wmp_", int64_t(7680)))), float(double(state.get("hmp_", int64_t(17920))))) / 512.0;
	const Vector2 feet = Vector2(float(double(state.get("xmp_", int64_t(0)))), float(double(state.get("ymp_", int64_t(0))))) / 512.0 +
			Vector2(size.x * 0.5f, size.y);
	const int64_t facing_in = I(state.get("facing_", int64_t(0)));
	return object({ { "objid", objid }, { "worldid", int64_t(2) }, { "name", name },
			{ "xmp", int64_t(UtilityFunctions::roundi(double((feet.x - size.x * 0.5f) * 512.0f))) },
			{ "ymp", int64_t(UtilityFunctions::roundi(double((feet.y - size.y) * 512.0f))) },
			{ "wmp", int64_t(UtilityFunctions::roundi(double(size.x * 512.0f))) }, { "hmp", int64_t(UtilityFunctions::roundi(double(size.y * 512.0f))) },
			{ "facing", int64_t(facing_in > 90 && facing_in < 270 ? 180 : 0) }, { "hp", I(state.get("hitpoints_", int64_t(150))) },
			{ "maxhp", I(state.get("maxhitpoints_", int64_t(150))) }, { "alive", true },
			{ "box", Rect2(feet - Vector2(size.x * 0.5f, size.y), size) } });
}

// MaMission's effects as WorldHost's calls on the store (dumbmission::StoreHost's
// forms for the ones it has)
void MaRunRoom::apply(const Array &effects_in, int64_t player_objid) {
	for (int64_t i = 0; i < effects_in.size(); ++i) {
		const Array e = effects_in[i];
		switch (I(e[0])) {
			case MaMission::CREATE:
				// WorldHost.create: WorldObject.setup's ints and the client's defaults
				RunObjects::create(objects_store, I(e[1]), WorldRoomData::with_defaults(Dictionary(WorldRoomData::ints(Dictionary(e[2]).duplicate(true)))));
				break;
			case MaMission::DESTROY:
				RunObjects::destroy(objects_store, I(e[1]), I(e[2]));
				break;
			case MaMission::DROP_SUPPLY:
				// the hub's MissionDrops roll (WorldHost.drop_supply)
				notes.append(object({ { "kind", "drop_supply" }, { "map", e[1] }, { "feet", e[2] } }));
				break;
			case MaMission::MOVE_TO_MP:
				RunObjects::move_to_mp(objects_store, I(e[1]), double(e[2]), double(e[3]), I(e[4]));
				break;
			case MaMission::SET_PROPS:
				RunObjects::set_props(objects_store, I(e[1]), e[2]);
				break;
			case MaMission::ANIM: {
				// WorldHost.anim: the live object's play_anim
				if (!Dictionary(objects_store.get("objects", Dictionary())).has(I(e[1]))) break;
				const int64_t ms = I(e[3]);
				Dictionary clip = object({ { "animid", I(e[2]) }, { "time", ms > 1 ? ms : int64_t(1) }, { "pos", int64_t(0) }, { "loop", false } });
				RunObjects::set_props(objects_store, I(e[1]), object({ { "animprops", clip } }));
				break;
			}
			case MaMission::SOUND:
				// retail_game.gd's server_sound_sink
				effects.append(arr3("sound", I(e[1]), String(e[2])));
				break;
			case MaMission::VICTORY: {
				// WorldHost.declare_victory: a run room asks FullRun.room_victory
				// first; once; its chest is the hub's
				if (run && !room_victory()) break;
				if (won) break;
				won = true;
				if (run) {
					// Room._on_world_victory: a room with no way out gets an
					// Eschaton portal at its spawn point (RetailRunRoom's note)
					Dictionary note = object({ { "kind", "victory" }, { "exit_id", exit_id() } });
					if (exit_id() < 0) {
						const Vector2 at = spawn_props.is_empty() ? map_rect.get_center()
								: Vector2(float((double(I(spawn_props.get("xmp", 0))) + double(I(spawn_props.get("wmp", 0))) * 0.5) / 512.0),
										  float((double(I(spawn_props.get("ymp", 0))) + double(I(spawn_props.get("hmp", 0)))) / 512.0));
						note["portal_feet"] = at;
					}
					notes.append(note);
					break;
				}
				const Variant feet = adapter->chest_feet();
				notes.append(object({ { "kind", "victory" }, { "exit_id", adapter->exit_id() },
						{ "chest_feet", feet.get_type() == Variant::VECTOR2 ? feet : Variant(Vector2(INFINITY, INFINITY)) },
						{ "fallen", fallen.is_empty() ? Variant() : Variant(fallen.duplicate(true)) } }));
				break;
			}
			case MaMission::WORLD_SOUND:
			case MaMission::DAMAGE_NUMBER:
				// Godot's own clients' (no retail sink)
				break;
			case MaMission::SHAKE:
				// retail_game.gd's server_shake_sink
				effects.append(arr3("shake", I(e[1]), I(e[2])));
				break;
			case MaMission::MOVE_TO:
				// WorldHost.move_to: client px to mPixel
				RunObjects::move_to_mp(objects_store, I(e[1]), double(e[2]) * 256.0, double(e[3]) * 256.0, I(e[4]));
				break;
			case MaMission::LEAVE:
				notes.append(object({ { "kind", "leave" }, { "player", player_objid } }));
				break;
			case MaMission::GUARD: {
				// _sync_boss_guard: WorldObject.set_meta("refusing") on each live part
				const Array ids = e[1];
				const Dictionary live = objects_store.get("objects", Dictionary());
				Dictionary metas = objects_store.get("meta", Dictionary());
				for (int64_t j = 0; j < ids.size(); ++j) {
					const int64_t oid = I(ids[j]);
					if (!live.has(oid) || !metas.has(oid)) continue;
					Dictionary meta = metas[oid];
					meta["refusing"] = bool(e[2]);
				}
				break;
			}
			default:
				UtilityFunctions::push_error("MaRunRoom: an effect it does not know: ", JSON::stringify(e));
		}
	}
}

// WorldStepper's ends of objects (lifetimes, blocked projectiles), each
// reported as WorldObject.remove(reason, true) reports it, in the objects'
// order (GodotRunRoom::report_step)
void MaRunRoom::report_step(const Array &order, const Dictionary &before, const Dictionary &ended) {
	Dictionary reasons;
	for (const char *list : { "expired", "blocked" }) {
		const Array ids = A(ended.get(list, Array()));
		for (int64_t i = 0; i < ids.size(); ++i) reasons[ids[i]] = String(list) == "expired" ? int64_t(6) : int64_t(5);
	}
	for (int64_t i = 0; i < order.size() && !reasons.is_empty(); ++i) {
		if (!reasons.has(order[i])) continue;
		fallen = object({ { "id", I(order[i]) }, { "props", D(before.get(order[i], Variant())).duplicate(true) } });
		apply(adapter->native_destroy(I(order[i]), I(reasons[order[i]])));
		reasons.erase(order[i]);
	}
}

// WorldHost._physics_process (the adapter's step with
// players_for_controller), then the objects' own step
void MaRunRoom::frame(const Array &players, double dt) {
	if (!is_initialized) return;
	RunObjects::begin_frame(objects_store);
	// players_for_controller: {instance id: {center: the hurt box's centre in
	// mPixel (box.get_center() * 2 * CLIENT), alive, node}}; the box for the
	// Elite Strands rooms (PlayerHurt.box of the node)
	Dictionary controller_players;
	for (int64_t i = 0; i < players.size(); ++i) {
		const Dictionary row = players[i];
		// (is_enemy_targetable, never a Spark: room_targets.hpp)
		if (!bool(row.get("alive", true)) || !bool(row.get("targetable", true))) continue;
		const Rect2 box = row.get("box", Rect2());
		const Vector2 c = box.get_center() * 2.0f * 256.0f;
		Array center;
		center.push_back(double(c.x));
		center.push_back(double(c.y));
		controller_players[row.get("objid", int64_t(0))] = object({ { "center", center }, { "alive", true }, { "box", box } });
	}
	apply(adapter->step(dt, controller_players));
	if (run) {
		// FullRun.step: the fight's fall marks the room defeated (its doors
		// open); the step a room is won its doors re-arm; the walk-in doors
		// (the Graveyard's flag is its run's: WorldRunState.mid_defeated)
		const bool fallen_before = graveyard(map) ? run_mid_defeated(*run, graveyard_local) : mid_defeated;
		if (adapter->get_phase() == "done" && !fallen_before) {
			mid_defeated = true;
			if (graveyard(map)) run_set_mid_defeated(*run, graveyard_local);
			run->mark_defeated(room_role);
			refresh_links();
		}
		if (!won_rearmed && run->defeated_roles().has(room_role)) {
			won_rearmed = true;
			armed.clear();
		}
		check_boundaries(players);
	}
	const Dictionary live = objects_store["objects"];
	const Array order = live.keys();
	const Dictionary before = live.duplicate();
	report_step(order, before, RunObjects::step(objects_store, dt * 1000.0));
}

// FullRun.player_arrived: a player back in the room is out of its doors first
void MaRunRoom::arrived(int64_t player_objid) {
	const String suffix = ":" + String::num_int64(player_objid);
	const Array keys = armed.keys();
	for (int64_t i = 0; i < keys.size(); ++i)
		if (String(keys[i]).ends_with(suffix)) armed.erase(keys[i]);
}

// WorldHost.on_damage: the adapter's on_damage
void MaRunRoom::damage(int64_t id, int64_t dealt, int64_t player_objid) {
	if (!is_initialized) return;
	apply(adapter->damage(id, dealt), player_objid);
}

// a client's end of an object (WorldObject.remove(reason, true)): gone from
// the room, then WorldHost.on_native_destroy (last_native_destroyed, the
// adapter's on_native_destroy)
void MaRunRoom::destroyed(int64_t id, int64_t reason) {
	if (!is_initialized) return;
	const Dictionary objects = objects_store["objects"];
	const Dictionary metas = objects_store.get("meta", Dictionary());
	const Dictionary meta = D(metas.get(id, Dictionary())).duplicate(true);
	if (objects.has(id)) fallen = object({ { "id", id }, { "props", Dictionary(objects[id]).duplicate(true) } });
	RunObjects::destroy(objects_store, id, reason);
	// a run room's client kill: FullRun._drop_for (the hub's RunKillDrops roll)
	if (run && reason == 2 && !fallen.is_empty() && I(fallen["id"]) == id)
		notes.append(object({ { "kind", "kill" }, { "id", id }, { "reason", reason }, { "props", fallen["props"] }, { "meta", meta } }));
	apply(adapter->native_destroy(id, reason));
}

// WorldHost.on_interact: the adapter's on_interact (its way out)
void MaRunRoom::interact(int64_t id, int64_t player_objid) {
	if (!is_initialized) return;
	if (run) {
		// FullRun.on_interact (RunHandlers.interact_plan): a link's trip, the
		// won run's portal home
		const Dictionary link = D(D(room_recipe.get("links", Dictionary())).get(String::num_int64(id), Dictionary()));
		if (!link.is_empty()) {
			if (String(link.get("trigger", link.get("interaction", "interact"))) == "interact") travel(link, player_objid);
			return;
		}
		const Dictionary objects = objects_store["objects"];
		if (run->completed() && objects.has(id) && String(Dictionary(objects[id]).get("vid", "")).contains("portal")) {
			notes.append(object({ { "kind", "leave" }, { "player", player_objid } }));
			return;
		}
		// a Graveyard switch: its colour on (WorldRunState.activate), the links refreshed
		if (graveyard(map)) {
			const String colour = D(room_recipe.get("switches", Dictionary())).get(String::num_int64(id), "");
			if (!colour.is_empty() && run_activate(*run, graveyard_local, colour)) refresh_links();
		}
		return;
	}
	apply(adapter->interact(id), player_objid);
}

// ------------------------------------------------------------------ a run room's links

bool MaRunRoom::allows(const Dictionary &link) {
	return run->allows(link, room_role, cursor_role);
}

// FullRun._refresh_links (RetailRunRoom::refresh_links, no Cathedral fixtures)
void MaRunRoom::refresh_links() {
	if (!run) return;
	const Dictionary objects = objects_store["objects"];
	const Dictionary links = D(room_recipe.get("links", Dictionary()));
	const Array keys = links.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Dictionary link = links[keys[i]];
		const int64_t id = String(keys[i]).to_int();
		Dictionary values;
		const bool enabled = allows(link);
		values["interact"] = int64_t(enabled ? 1 : 0);
		if (walk_in(link)) values["interact"] = int64_t(0);
		// a Graveyard run's coloured gate shows only once open
		const String requires = link.get("requires", "");
		if (graveyard(map) && (requires == "green" || requires == "purple" || requires == "yellow")) values["draw"] = enabled;
		const Variant current = objects.get(id, Variant());
		if (current.get_type() == Variant::DICTIONARY && link_values.get(id, Variant()) == Variant(values) &&
				UtilityFunctions::is_same(link_objects.get(id, Variant()), current))
			continue;
		link_values[id] = values;
		link_objects[id] = current;
		RunObjects::set_props(objects_store, id, values);
	}
	if (!graveyard(map)) return;
	// the Graveyard's switches: each colour's, open once activated, the
	// yellow one live only after the mid's fall (the hall's forcefields and
	// boss gate are lane W's room)
	const Dictionary colours = run_activated(*run, graveyard_local);
	const bool fell = run_mid_defeated(*run, graveyard_local);
	const Dictionary switches = D(room_recipe.get("switches", Dictionary()));
	const Array skeys = switches.keys();
	for (int64_t i = 0; i < skeys.size(); ++i) {
		const String colour = switches[skeys[i]];
		const int64_t number = colour == "green" ? 1 : colour == "purple" ? 2 : colour == "yellow" ? 3 : 0;
		const bool opened = bool(colours.get(colour, false));
		const bool live = colour != "yellow" || fell;
		RunObjects::set_props(objects_store, String(skeys[i]).to_int(),
				object({ { "vid", "hulk.switch" + String::num_int64(number) + (opened || !live ? "open" : "") },
						{ "interact", int64_t(opened ? 255 : live ? 1 : 0) } }));
	}
}

// FullRun._check_boundaries: a walk-in door's trigger, once a player who was
// out of it comes into it (RetailRunRoom::check_boundaries)
void MaRunRoom::check_boundaries(const Array &players) {
	const Dictionary objects = objects_store["objects"];
	const Dictionary links = D(room_recipe.get("links", Dictionary()));
	const Array keys = links.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Dictionary link = links[keys[i]];
		if (!walk_in(link)) continue;
		const int64_t trigger = link.has("trigger_id") ? I(link["trigger_id"]) : String(keys[i]).to_int();
		if (!objects.has(trigger)) continue;
		const Variant rect = RunRules::boundary_rect(objects[trigger]);
		if (rect.get_type() != Variant::RECT2) continue;
		for (int64_t j = 0; j < players.size(); ++j) {
			const Dictionary row = players[j];
			const String armed_key = String(keys[i]) + ":" + String::num_int64(I(row.get("objid", int64_t(0))));
			const Rect2 box = Rect2(float(double(I(row.get("xmp", int64_t(0)))) / 512.0), float(double(I(row.get("ymp", int64_t(0)))) / 512.0),
					float(double(I(row.get("wmp", int64_t(0)))) / 512.0), float(double(I(row.get("hmp", int64_t(0)))) / 512.0));
			if (!box.intersects(Rect2(rect))) {
				armed[armed_key] = true;
			} else if (bool(armed.get(armed_key, false)) && allows(link)) {
				armed.erase(armed_key);
				travel(link, I(row.get("objid", int64_t(0))));
			}
		}
	}
}

// FullRun._travel (RetailRunRoom::travel): a link's trip, for the hub to make
void MaRunRoom::travel(const Dictionary &link, int64_t player_objid) {
	if (!allows(link)) return;
	const String target = link.get("destination", "");
	if (run->roles().has(target)) {
		const Dictionary to = run->move(link, room_role, cursor_role, cursor_entry);
		if (to.is_empty()) return;
		notes.append(object({ { "kind", "travel" }, { "player", player_objid }, { "destination", run->address(to["role"], to["entry"]) },
				{ "role", to["role"] }, { "entry", to["entry"] }, { "link", link } }));
	} else if (target == "home" || target == "lobby" || target == "eschaton") {
		notes.append(object({ { "kind", "leave" }, { "player", player_objid }, { "link", link } }));
	} else if (String(link.get("mission", "")) == target && !target.is_empty()) {
		notes.append(object({ { "kind", "travel" }, { "player", player_objid }, { "destination", target }, { "mission", true }, { "link", link } }));
	}
}

// FullRun._room_victory_script for the nested city fight (RunHandlers.room_victory, nested 2)
bool MaRunRoom::room_victory() {
	// the Grand Overseer's fall (CityMission's victory) wins the Vanquished run
	if (room_role == "boss" && adapter->get_phase() == "done") {
		run->mark_defeated("boss");
		refresh_links();
		return true;
	}
	if (room_role == "mid") {
		run->mark_defeated(room_role);
		if (graveyard(map)) {
			mid_defeated = true;
			run_set_mid_defeated(*run, graveyard_local);
		}
		refresh_links();
		return false;
	}
	return run->completed();
}

// FullRun._exit_id_script: the room's external link, a boss room's recorded
// lobbyportal, else -2; a ready mission's: its adapter's
int64_t MaRunRoom::exit_id() const {
	if (!run) return adapter.is_valid() ? adapter->exit_id() : int64_t(-1);
	const Dictionary links = D(room_recipe.get("links", Dictionary()));
	const Array keys = links.keys();
	for (int64_t i = 0; i < keys.size(); ++i)
		if (bool(Dictionary(links[keys[i]]).get("external", false))) return String(keys[i]).to_int();
	if (room_role == "boss") {
		const Array rows = A(world.get("objects", Array()));
		for (int64_t i = 0; i < rows.size(); ++i) {
			const Array row = rows[i];
			const Dictionary p = row[1];
			const Variant described = p.get("interactdescription", Dictionary());
			const String gate = described.get_type() == Variant::DICTIONARY ? String(Dictionary(described).get("gatename", "")) : String();
			if (String(p.get("vid", "")) == "lobbyportal" || gate == "Eschaton") return I(row[0]);
		}
	}
	return -2;
}

// what full_run.gd _maybe_chest reads (a nested room's FullRun._status stays
// empty: it polls no replies)
ChestRoomView MaRunRoom::chest_view() const {
	ChestRoomView view;
	view.defeated = run && run->defeated_roles().has(room_role);
	view.early_win = false;
	view.bounds = map_rect;
	return view;
}

Array MaRunRoom::take_effects() {
	Array out = effects;
	effects = Array();
	return out;
}

Array MaRunRoom::take_commands() {
	Array out = commands;
	commands = Array();
	return out;
}

Array MaRunRoom::take_notes() {
	Array out = notes;
	notes = Array();
	return out;
}

Dictionary MaRunRoom::take_removed_reasons() {
	Dictionary reasons = objects_store.get("removed_reasons", Dictionary());
	Dictionary out = reasons.duplicate();
	reasons.clear();
	return out;
}

} // namespace standalone
