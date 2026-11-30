// The standalone server's Godot-driven run rooms (lane MB): see
// godot_run_room.hpp. Each function names the GDScript it follows; that
// script is the reference. The publication (create_world, publish and their
// helpers), the links and the doors are retail_game.gd's and FullRun's, as
// lane W's RetailRunRoom (run_room.cpp) carries them out for a kernel room:
// the same code over this room's store (kept apart so neither lane edits the
// other's file; a shared helper is the obvious next step).
#include "godot_run_room.hpp"
#include "room_targets.hpp"

#include "../data/world_data.hpp"

#include <efc_floor.h>
#include <hp_object_cap.h>
#include <kill_drops.h>
#include <run_objects.h>
#include <run_rows.h>
#include <run_rules.h>
#include <secret_rooms.h>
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
#include <cmath>
#include <limits>
#include <vector>

using namespace godot;

namespace standalone {

namespace {

constexpr int64_t SPAWN_ID = 1999999;
constexpr int64_t GATE_HP = 1;
constexpr int64_t REFUSED_MS = 500; // retail_game.gd REFUSED_MS

// RetailRunRoom's data (run_rooms.json), read again here
struct GodotRoomData {
	bool loaded = false;
	Dictionary tile_vids, godot_runs, invultime, pvid, hit_sounds;
	Array silent_prefixes, boss_telepads;
	int64_t beacon_id = 1999997;
	int64_t hp_budget = HpObjectCap::BUDGET;
};

GodotRoomData &data() {
	static GodotRoomData *d = new GodotRoomData();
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

Dictionary sub(const Dictionary &retail_record, const char *name) {
	return D(retail_record.get(name, Variant()));
}

Dictionary held(Dictionary retail_record, const char *name) {
	if (retail_record.get(name, Variant()).get_type() != Variant::DICTIONARY) retail_record[name] = Dictionary();
	return retail_record[name];
}

String base_of(const String &map) {
	return map.get_slice("@", 0);
}

// FullRun._dynamic_ids_script (`mid`: its _mid's dynamic_ids, a boss room's)
Array run_dynamic_ids(const Dictionary &recipe, const Dictionary &manifest, const Array &mid = Array()) {
	Array ids = A(recipe.get("dynamic_ids", Array())).duplicate();
	const Array links = D(recipe.get("links", Dictionary())).keys();
	for (int64_t i = 0; i < links.size(); ++i) ids.append(String(links[i]).to_int());
	const Array switches = D(recipe.get("switches", Dictionary())).keys();
	for (int64_t i = 0; i < switches.size(); ++i) ids.append(String(switches[i]).to_int());
	ids.append_array(A(D(recipe.get("metadata", Dictionary())).get("encounter_managed_initial_ids", Array())));
	ids.append_array(mid);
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

// WorldRoom.setup's spawn: the adapter's, else the world document's own
int64_t spawn_of(int64_t override_id, const Dictionary &world_doc) {
	return override_id >= 0 ? override_id : I(world_doc.get("spawn", int64_t(0)));
}

bool walk_in(const Dictionary &link) {
	const String trigger = link.get("trigger", link.get("interaction", ""));
	return trigger == "native-door-boundary" || trigger == "boundary";
}

// WorldRunState._basket_hash: hash([run_seed, role])
Callable basket_hash() {
	return Callable([](const Variant **args, int count) -> Variant {
		Array key;
		key.push_back(count > 0 ? *args[0] : Variant());
		key.push_back(count > 1 ? *args[1] : Variant());
		return int64_t(Variant(key).hash());
	});
}

// EfcFloorBuilder.data: the Elite run's parts (WorldData.ints), once
const Dictionary &efc_parts() {
	static Dictionary *parts = nullptr;
	if (parts == nullptr) {
		parts = new Dictionary();
		const Variant loaded = bs::data::WorldData::load("efc_run", "parts");
		if (loaded.get_type() == Variant::DICTIONARY) *parts = Dictionary(WorldRoomData::ints(loaded));
	}
	return *parts;
}

// ---- retail_game.gd's publication rules (as run_room.cpp carries them) ----

void rearm(Dictionary retail_record, const Variant &oid) {
	held(retail_record, "rearm")[oid] = true;
}

void ungated_max(Dictionary retail_record, const Dictionary &previous, const Variant &oid, Dictionary props) {
	Dictionary ungated = sub(retail_record, "ungated");
	const bool was_gate = bool(D(previous.get(oid, Dictionary())).get("gate", false)) || sub(retail_record, "floors").has(oid);
	sub(retail_record, "floors").erase(oid);
	if (!was_gate && !ungated.has(oid)) return;
	if (props.has("maxhitpoints") && !ungated.has(oid)) return;
	const int64_t hp = I(props["hitpoints"]);
	if (was_gate || hp > I(ungated.get(oid, int64_t(0)))) {
		retail_record["gate_revision"] = I(retail_record.get("gate_revision", int64_t(0))) + 1;
		ungated[oid] = hp + I(retail_record["gate_revision"]);
		retail_record["ungated"] = ungated;
	}
	props["maxhitpoints"] = I(ungated[oid]);
}

void floor_max(Dictionary retail_record, const Variant &oid, Dictionary props) {
	Dictionary floors = sub(retail_record, "floors");
	if (!floors.has(oid)) {
		retail_record["gate_revision"] = I(retail_record.get("gate_revision", int64_t(0))) + 1;
		const int64_t revision = I(retail_record["gate_revision"]);
		const int64_t own_max = I(props.get("maxhitpoints", int64_t(0)));
		floors[oid] = own_max > 1000 + revision && I(props["hitpoints"]) >= GATE_HP ? own_max - revision : int64_t(0);
		retail_record["floors"] = floors;
	}
	sub(retail_record, "ungated").erase(oid);
	if (I(floors[oid]) > 0) props["maxhitpoints"] = I(floors[oid]);
}

Dictionary gate(Dictionary retail_record, const Dictionary &previous, const Variant &oid, int64_t own_max) {
	Dictionary entry = D(previous.get(oid, Variant()));
	sub(retail_record, "ungated").erase(oid);
	sub(retail_record, "floors").erase(oid);
	const bool gated = bool(entry.get("gate", false));
	if (!gated || I(entry["low"]) < I(entry["base"])) {
		const int64_t base = gated && I(entry["base"]) == GATE_HP ? GATE_HP + 1 : GATE_HP;
		retail_record["gate_revision"] = I(retail_record.get("gate_revision", int64_t(0))) + 1;
		const int64_t revision = I(retail_record["gate_revision"]);
		const int64_t max_hp = own_max > 1000 + revision ? own_max - revision : GATE_HP + revision;
		Dictionary fresh;
		fresh["gate"] = true;
		fresh["base"] = base;
		fresh["low"] = base;
		fresh["revision"] = revision;
		fresh["seq"] = I(retail_record.get("pub_seq", int64_t(0)));
		fresh["max"] = max_hp;
		entry = fresh;
	}
	Dictionary pools = retail_record["damage_pools"];
	pools[oid] = entry;
	return entry;
}

void pool_gated(Dictionary retail_record, const Dictionary &previous, const Variant &oid, Dictionary props) {
	if (!props.has("hitpoints")) return;
	const int64_t hp = I(props["hitpoints"]);
	if (hp > GATE_HP) {
		ungated_max(retail_record, previous, oid, props);
		return;
	}
	if (hp == -1) return;
	if (I(props.get("ownertype", int64_t(0))) == 1) return;
	if (props.has("removetype") && (I(props["removetype"]) & 1)) return;
	const bool placeholder = hp == 1 && I(props.get("maxhitpoints", int64_t(1))) <= 1;
	const bool counter = I(props.get("removetype", int64_t(1))) == 0;
	if (!(placeholder || counter)) return;
	if (bool(props.get("invulnerable", false))) {
		floor_max(retail_record, oid, props);
		return;
	}
	const Dictionary entry = gate(retail_record, previous, oid, I(props.get("maxhitpoints", int64_t(0))));
	props["hitpoints"] = I(entry["base"]);
	props["maxhitpoints"] = I(entry["max"]);
}

void refusing_state(Dictionary retail_record, const Variant &oid, bool refusing) {
	Dictionary refused = sub(retail_record, "refusing");
	if (refusing) {
		refused[oid] = true;
		retail_record["refusing"] = refused;
		sub(retail_record, "own_credit").erase(oid);
		sub(retail_record, "rearm").erase(oid);
		return;
	}
	if (!refused.has(oid)) return;
	refused.erase(oid);
	Dictionary ends = sub(retail_record, "refusal_end");
	ends[oid] = I(retail_record.get("pub_seq", int64_t(0)));
	retail_record["refusal_end"] = ends;
	rearm(retail_record, oid);
}

int64_t unechoed(Dictionary retail_record, const Variant &oid, int64_t hp) {
	Dictionary own = sub(retail_record, "own_credit");
	int64_t value = hp;
	if (own.has(oid)) {
		const Array entry = own[oid];
		if (hp != I(entry[1])) {
			own.erase(oid);
			if (hp > I(entry[1])) rearm(retail_record, oid);
		} else {
			value = hp + I(entry[0]);
		}
	}
	Dictionary r = sub(retail_record, "rearm");
	if (r.has(oid)) {
		r.erase(oid);
		if (value == I(D(sub(retail_record, "objects").get(oid, Dictionary())).get("hitpoints", value - 1))) value += 1;
	}
	return value;
}

void client_law(Dictionary retail_record, const Variant &oid, const Dictionary &meta, const Dictionary &props, Dictionary row) {
	Dictionary laws = held(retail_record, "client_laws");
	if (RunObjects::publish_steered(props, meta, row)) {
		laws[oid] = true;
		return;
	}
	const Variant law = props.get("move", Variant());
	const bool law_dict = law.get_type() == Variant::DICTIONARY;
	// (retail_game.gd _marker_flight: the Cathedral boss's summons only)
	const bool flown = law_dict && !Dictionary(law).is_empty() && !Dictionary(law).has("to") && !bool(meta.get("placed", false));
	if (!laws.has(oid)) laws[oid] = flown && !sub(retail_record, "objects").has(oid);
	if (flown && bool(laws[oid])) {
		row["move"] = law;
		return;
	}
	laws[oid] = false;
	row.erase("move");
}

} // namespace

// ------------------------------------------------------------------ data

bool GodotRunRoom::load_data(const String &path, std::string *r_error) {
	const String text = FileAccess::get_file_as_string(path);
	const Variant parsed = JSON::parse_string(text);
	if (parsed.get_type() != Variant::DICTIONARY) {
		*r_error = "Could not read " + std::string(path.utf8().get_data());
		return false;
	}
	const Dictionary d = WorldRoomData::ints(parsed);
	GodotRoomData &out = data();
	out.tile_vids = set_of(d.get("tile_vids", Array()));
	out.godot_runs = set_of(D(d.get("runs", Dictionary())).get("godot", Array()));
	out.invultime = D(d.get("invultime", Dictionary()));
	out.pvid = D(d.get("pvid", Dictionary()));
	out.hit_sounds = D(d.get("hit_sounds", Dictionary()));
	out.silent_prefixes = A(d.get("silent_sound_prefixes", Array()));
	out.boss_telepads = A(d.get("boss_telepads", Array()));
	out.beacon_id = I(d.get("gate_beacon_id", int64_t(1999997)));
	out.hp_budget = I(d.get("hp_budget", int64_t(HpObjectCap::BUDGET)));
	out.loaded = !out.tile_vids.is_empty() && !out.godot_runs.is_empty();
	if (!out.loaded) *r_error = "run_rooms.json has no tile vids or Godot runs";
	return out.loaded;
}

bool GodotRunRoom::data_loaded() {
	return data().loaded;
}

bool GodotRunRoom::hosts(const String &map_id, const String &role) {
	const String base = base_of(map_id);
	if (base == "dumb_wave" || base == "dumb_normal_wave" || base == "dumb_mid" || base == "dumb_boss" || base == "cave_boss" || base == "ice_mid" ||
			base == "ice_boss" || base == "sc_bonesaw" || base == "sc_patriarch" || base == "lab_mid" ||
			base == "lab_hard")
		return role == "entry";
	// WorldRunState.GODOT_RUNS (their boss: CaveBossMission, nested)
	return data().godot_runs.has(base) && (base == "efc_run" || base == "fc_run");
}

// Room._build_world_room for a mission map (WorldMissions.make_adapter):
// its world document, the adapter's objects, dynamic and spawn ids, the
// partition, then WorldHost.begin
bool GodotRunRoom::open_mission(std::string *r_error) {
	mission = dumbmission::Mission::make(map, run_seed);
	if (!mission) {
		*r_error = "not a mission room";
		return false;
	}
	mission_host = std::make_unique<dumbmission::StoreHost>();
	mission->bind(mission_host.get());
	const Variant loaded = bs::data::WorldData::load(map, "world");
	if (loaded.get_type() != Variant::DICTIONARY) {
		*r_error = "the mission's world is missing";
		return false;
	}
	world = loaded;
	if (!mission->load_pack(r_error)) return false;
	room_objects = mission->objects();
	const Dictionary tiles = data().tile_vids;
	const Callable is_tiles([tiles](const Variant **args, int count) -> Variant { return count > 0 && tiles.has(*args[0]); });
	const Variant parted = WorldRoomData::partition(room_objects, spawn_of(mission->spawn_id(), world), Dictionary(), Dictionary(), mission->dynamic_ids(), is_tiles);
	if (parted.get_type() != Variant::DICTIONARY) {
		*r_error = "the room's partition failed";
		return false;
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
	objects_store = RunObjects::make_store(true);
	RunObjects::begin(objects_store, fight_objects);
	RunObjects::set_terrain(objects_store, parts["solid_rects"], parts["ledge_rects"], parts["solid_polygons"], parts["ledge_polygons"]);
	mission_host->store = objects_store;
	retail_record["key"] = map;
	retail_record["data"] = world.duplicate(true);
	is_initialized = true;
	return true;
}

// Room._build_world_room for the Fungus Cave boss mission (cave_boss)
bool GodotRunRoom::open_cave_mission(std::string *r_error) {
	boss = std::make_unique<cavemission::Boss>(run_seed);
	boss_host = std::make_unique<cavemission::StoreHost>();
	boss->host = boss_host.get();
	const Variant loaded = bs::data::WorldData::load(map, "world");
	if (loaded.get_type() != Variant::DICTIONARY) {
		*r_error = "the mission's world is missing";
		return false;
	}
	world = loaded;
	const Variant rows = boss->objects(r_error);
	if (rows.get_type() != Variant::ARRAY) return false;
	room_objects = rows;
	const Dictionary tiles = data().tile_vids;
	const Callable is_tiles([tiles](const Variant **args, int count) -> Variant { return count > 0 && tiles.has(*args[0]); });
	const Variant parted = WorldRoomData::partition(room_objects, spawn_of(boss->spawn_id(), world), Dictionary(), Dictionary(), boss->dynamic_ids(), is_tiles);
	if (parted.get_type() != Variant::DICTIONARY) {
		*r_error = "the room's partition failed";
		return false;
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
	objects_store = RunObjects::make_store(true);
	RunObjects::begin(objects_store, fight_objects);
	RunObjects::set_terrain(objects_store, parts["solid_rects"], parts["ledge_rects"], parts["solid_polygons"], parts["ledge_polygons"]);
	boss_host->store = objects_store;
	retail_record["key"] = map;
	retail_record["data"] = world.duplicate(true);
	is_initialized = true;
	return true;
}

// Room._build_world_room for a MissionAdapter mission (ice_mid, ice_boss,
// sc_bonesaw, sc_patriarch, lab_mid, lab_hard)
bool GodotRunRoom::open_adapter_mission(std::string *r_error) {
	adapter = mbmission::Adapter::make(map, run_seed);
	if (!adapter) {
		*r_error = "not a mission room";
		return false;
	}
	adapter_host = std::make_unique<cavemission::StoreHost>();
	adapter->host = adapter_host.get();
	// WorldHost._victory_chest: the adapter's chest_feet, where it names one
	adapter_host->chest_feet = adapter->chest_feet();
	const Variant loaded = bs::data::WorldData::load(map, "world");
	if (loaded.get_type() != Variant::DICTIONARY) {
		*r_error = "the mission's world is missing";
		return false;
	}
	world = loaded;
	const Variant rows = adapter->objects(r_error);
	if (rows.get_type() != Variant::ARRAY) return false;
	room_objects = rows;
	const Dictionary tiles = data().tile_vids;
	const Callable is_tiles([tiles](const Variant **args, int count) -> Variant { return count > 0 && tiles.has(*args[0]); });
	const Variant parted = WorldRoomData::partition(room_objects, spawn_of(adapter->spawn_id(), world), Dictionary(), Dictionary(), adapter->dynamic_ids(), is_tiles);
	if (parted.get_type() != Variant::DICTIONARY) {
		*r_error = "the room's partition failed";
		return false;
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
	objects_store = RunObjects::make_store(true);
	RunObjects::begin(objects_store, fight_objects);
	RunObjects::set_terrain(objects_store, parts["solid_rects"], parts["ledge_rects"], parts["solid_polygons"], parts["ledge_polygons"]);
	adapter_host->store = objects_store;
	retail_record["key"] = map;
	retail_record["data"] = world.duplicate(true);
	is_initialized = true;
	return true;
}

void GodotRunRoom::drain_adapter() {
	effects.append_array(adapter_host->effects);
	adapter_host->effects = Array();
	notes.append_array(adapter_host->notes);
	adapter_host->notes = Array();
	room_phase = adapter->phase;
}

// WorldHost.players_for_controller: {key: {"center": box centre in
// mPixels, real_t, "alive": true}}
Dictionary GodotRunRoom::boss_players(const Array &players, bool with_names, bool with_boxes) const {
	Dictionary out;
	for (int64_t i = 0; i < players.size(); ++i) {
		const Dictionary row = players[i];
		const Rect2 box = row.get("box", Rect2());
		const Vector2 c = box.get_center() * real_t(2.0) * real_t(256.0);
		Array center;
		center.push_back(double(c.x));
		center.push_back(double(c.y));
		Dictionary p;
		p["center"] = center;
		p["alive"] = true;
		if (with_names) p["name"] = String(row.get("name", "Player"));
		if (with_boxes) p["box"] = box;
		out[row.get("objid", int64_t(0))] = p;
	}
	return out;
}

void GodotRunRoom::drain_boss() {
	effects.append_array(boss_host->effects);
	boss_host->effects = Array();
	notes.append_array(boss_host->notes);
	boss_host->notes = Array();
	room_phase = boss->phase;
}

// the trigger objects' players (WorldObject._check_trigger, swept), each
// entry -> on_trigger (FullRun.on_trigger: the boss's own boxes; the
// mission's exit too)
void GodotRunRoom::boss_triggers(const Array &players) {
	Array boxes;
	for (int64_t i = 0; i < players.size(); ++i) {
		const Dictionary row = players[i];
		Array pair;
		pair.push_back(row.get("objid", int64_t(0)));
		pair.push_back(row.get("box", Rect2()));
		boxes.push_back(pair);
	}
	const Array entered = RunObjects::check_triggers(objects_store, boxes, true);
	for (int64_t i = 0; i < entered.size(); ++i) {
		const int64_t id = I(Array(entered[i])[0]);
		if (boss_run && id == boss->exit_id()) continue;
		boss->on_trigger(id);
	}
}

// the mission's host effects and notes since the last drain
void GodotRunRoom::drain_mission() {
	effects.append_array(mission_host->effects);
	mission_host->effects = Array();
	notes.append_array(mission_host->notes);
	mission_host->notes = Array();
	room_phase = mission->phase;
}

// WorldStepper's ends of objects (lifetimes, blocked projectiles), each
// reported as WorldObject.remove(reason, true) reports it, in the objects'
// order
void GodotRunRoom::report_step(const Array &order, const Dictionary &ended) {
	Dictionary reasons;
	for (const char *list : { "expired", "blocked" }) {
		const Array ids = A(ended.get(list, Array()));
		for (int64_t i = 0; i < ids.size(); ++i) reasons[ids[i]] = String(list) == "expired" ? int64_t(6) : int64_t(5);
	}
	for (int64_t i = 0; i < order.size() && !reasons.is_empty(); ++i) {
		if (!reasons.has(order[i])) continue;
		if (mission) mission->on_native_destroy(I(order[i]), I(reasons[order[i]]));
		else if (boss) boss->on_native_destroy(I(order[i]), I(reasons[order[i]]));
		else if (adapter) adapter->on_native_destroy(I(order[i]), I(reasons[order[i]]));
		else cave->room.native_destroy(I(order[i]), I(reasons[order[i]]));
		reasons.erase(order[i]);
	}
}

GodotRunRoom::GodotRunRoom() :
		cave(std::make_unique<cavefsm::StoreRoom>()) {}
GodotRunRoom::~GodotRunRoom() = default;

int64_t GodotRunRoom::publications() const {
	return I(retail_record.get("pub_seq", int64_t(0)));
}

// ------------------------------------------------------------------ open

bool GodotRunRoom::open(const String &map_id, int64_t seed, const String &role, std::string *r_error) {
	if (!data().loaded) {
		*r_error = "run room data not loaded";
		return false;
	}
	map = base_of(map_id);
	room_role = role;
	run_seed = seed;
	if (!hosts(map, role)) {
		*r_error = std::string("not a Godot run room: ") + map.utf8().get_data() + "@" + role.utf8().get_data();
		return false;
	}
	if (map.begins_with("dumb_")) return open_mission(r_error);
	if (map == "cave_boss") return open_cave_mission(r_error);
	if (map == "ice_mid" || map == "ice_boss" || map == "sc_bonesaw" || map == "sc_patriarch" || map == "lab_mid" ||
			map == "lab_hard")
		return open_adapter_mission(r_error);
	// WorldRunState._init: the run's manifest (schema 2) and its plan
	const Variant loaded = bs::data::WorldData::load(map, "run");
	if (loaded.get_type() != Variant::DICTIONARY || I(Dictionary(loaded).get("schema", int64_t(0))) != 2) {
		*r_error = "Full run content is missing for " + std::string(map.utf8().get_data());
		return false;
	}
	manifest = loaded;
	const Variant compiled = RunRules::compiled_plan(manifest, seed, basket_hash());
	if (compiled.get_type() != Variant::DICTIONARY) {
		*r_error = "the run's plan did not compile";
		return false;
	}
	run_plan = D(Dictionary(compiled).get("plan", Dictionary()));
	// the Elite run's recorded secret door floor (SecretRooms): floor 6
	// whole, the secret room behind it, "secret" listed last
	if (map == "efc_run" && SecretRooms::efc_door(seed)) {
		const Dictionary recorded = SecretRooms::efc_rooms();
		run_plan = run_plan.duplicate(true);
		Array listed = run_plan["roles"];
		listed.append("secret");
		Dictionary planned = run_plan["rooms"];
		planned["floor6"] = recorded["floor6"];
		planned["secret"] = recorded["secret"];
		run_plan["secret_door"] = true;
	}
	roles = A(run_plan.get("roles", Array()));
	const Dictionary planned = D(run_plan.get("rooms", Dictionary()));
	if (!planned.has(role)) {
		*r_error = std::string("the run has no room ") + role.utf8().get_data();
		return false;
	}
	// WorldRunState.room: the Elite run's built floors (EfcFloorBuilder),
	// else the recorded room
	const bool built = map == "efc_run" && D(efc_parts().get("baskets", Dictionary())).has(role) &&
			!(role == "floor6" && bool(run_plan.get("secret_door", false)));
	if (built) {
		const int64_t at = roles.find(role);
		const String prev = at > 0 ? String(roles[at - 1]) : String();
		const String next = at + 1 < roles.size() ? String(roles[at + 1]) : String();
		const Variant made = EfcFloor::build(role, seed, prev, next, efc_parts());
		if (made.get_type() != Variant::DICTIONARY) {
			*r_error = "the floor did not assemble";
			return false;
		}
		room_recipe = made;
	} else {
		const Variant raw = bs::data::WorldData::load(map, String(planned[role]));
		if (raw.get_type() != Variant::DICTIONARY) {
			*r_error = "the room's recipe is missing";
			return false;
		}
		room_recipe = Dictionary(WorldRoomData::ints(raw)).duplicate(true);
	}
	progress = object({ { "completed", false }, { "mid_defeated", false }, { "sc", Dictionary() } });
	activated = object({ { "green", false }, { "purple", false }, { "yellow", false } });
	rooms[role] = object({ { "recipe", room_recipe }, { "flags", Dictionary() }, { "visits", int64_t(0) }, { "runtime", Variant() },
			{ "world_room", Variant() }, { "host", Variant() } });
	// Room._build_world_room (FullRun.objects: a boss room's are its
	// CaveBossMission's pack, efc_run's cave_boss and fc_run's fc_boss)
	world = D(room_recipe.get("world", Dictionary()));
	Array mid_ids;
	if (role == "boss") {
		boss_run = true;
		const int64_t boss_seed = I(room_recipe.get("source_seed", int64_t(0))) ^ seed;
		boss = map == "fc_run" ? std::make_unique<cavemission::Boss>(boss_seed, "fc_boss", "fc_run") : std::make_unique<cavemission::Boss>(boss_seed);
		boss_host = std::make_unique<cavemission::StoreHost>();
		boss->host = boss_host.get();
		const Variant pack = boss->objects(r_error);
		if (pack.get_type() != Variant::ARRAY) return false;
		room_objects = pack;
		mid_ids = boss->dynamic_ids();
	} else {
		const Variant rows = WorldRoomData::object_rows(world.get("objects", Array()));
		if (rows.get_type() != Variant::ARRAY) {
			*r_error = "the room's objects are malformed";
			return false;
		}
		room_objects = rows;
	}
	const Array extra = run_dynamic_ids(room_recipe, manifest, mid_ids);
	const Variant spawn_marker = D(room_recipe.get("metadata", Dictionary())).get("spawn_marker_id", Variant());
	const Dictionary tiles = data().tile_vids;
	const Callable is_tiles([tiles](const Variant **args, int count) -> Variant { return count > 0 && tiles.has(*args[0]); });
	const Variant parted = WorldRoomData::partition(room_objects, I(spawn_marker), Dictionary(), Dictionary(), extra, is_tiles);
	if (parted.get_type() != Variant::DICTIONARY) {
		*r_error = "the room's partition failed";
		return false;
	}
	const Dictionary parts = parted;
	dynamic_ids = parts["dynamic"];
	fight_objects = parts["fight_objects"];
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
	// WorldHost.begin
	objects_store = RunObjects::make_store(true);
	RunObjects::begin(objects_store, fight_objects);
	RunObjects::set_terrain(objects_store, parts["solid_rects"], parts["ledge_rects"], parts["solid_polygons"], parts["ledge_polygons"]);
	retail_record["key"] = map + "@" + role + "@default";
	retail_record["data"] = world.duplicate(true);
	// FullRun.begin: walk-in doors, the visit, the room's machines
	{
		Dictionary doors = objects_store["walk_in_doors"];
		const Dictionary links = D(room_recipe.get("links", Dictionary()));
		const Array keys = links.keys();
		for (int64_t i = 0; i < keys.size(); ++i)
			if (walk_in(links[keys[i]])) doors[String(keys[i]).to_int()] = true;
	}
	Dictionary visited = rooms[role];
	visited["visits"] = int64_t(1);
	const Dictionary metadata = D(room_recipe.get("metadata", Dictionary()));
	if (boss_run) {
		// FullRun.begin: _mid.begin (nothing), the links
		boss_host->store = objects_store;
		is_initialized = true;
		refresh_links();
		return true;
	}
	// full_run_efc.gd populate: rng.seed = source_seed ^ 0xEFC, ids from
	// dynamic_id_start + 1000
	cave->populate(objects_store, A(world.get("objects", Array())), D(manifest.get("dynamic_templates", Dictionary())),
			I(room_recipe.get("source_seed", int64_t(0))) ^ 0xEFC, I(metadata.get("dynamic_id_start", int64_t(100000))) + 1000);
	drain_cave();
	is_initialized = true;
	refresh_links();
	// a secret room's pile, once a run (SecretPile.place: not here yet)
	if (metadata.get("loot", Variant()).get_type() == Variant::DICTIONARY) notes.append(object({ { "kind", "secret_pile" }, { "loot", metadata["loot"] } }));
	return true;
}

Vector2 GodotRunRoom::spawn_feet(const String &entry) const {
	// a mission room: Room._arrival_point (WorldRoom.spawn_point)
	if (mission || adapter || (boss && !boss_run)) {
		if (spawn_props.is_empty()) return map_rect.get_center();
		return Vector2(float((double(I(spawn_props.get("xmp", 0))) + double(I(spawn_props.get("wmp", 0))) * 0.5) / 512.0),
				float((double(I(spawn_props.get("ymp", 0))) + double(I(spawn_props.get("hmp", 0)))) / 512.0));
	}
	const Variant feet = RunRules::entry_feet(room_recipe, entry);
	if (feet.get_type() == Variant::VECTOR2) return feet;
	const Dictionary entries = D(room_recipe.get("entries", room_recipe.get("anchors", Dictionary())));
	Variant point = entries.get(entry, entries.get("default", room_recipe.get("spawn", Variant())));
	if (point.get_type() == Variant::DICTIONARY) {
		const Dictionary d = point;
		point = d.get("spawn", d.get("position", d.get("pos", Variant())));
	}
	const float inf = std::numeric_limits<float>::infinity();
	if (point.get_type() != Variant::ARRAY || Array(point).size() != 2) return Vector2(inf, inf);
	const Array footprint = A(D(room_recipe.get("metadata", Dictionary())).get("spawn_footprint_mp", Array()));
	const double fw = footprint.size() >= 2 ? double(footprint[0]) : 10240.0, fh = footprint.size() >= 2 ? double(footprint[1]) : 20480.0;
	const Array p = point;
	return Vector2(float(double(p[0]) + fw * 0.5), float(double(p[1]) + fh)) / 512.0;
}

// retail_game.gd _travel's LoadPVid (RetailRunRoom::art_pvid)
String GodotRunRoom::art_pvid() const {
	String pvid = data().pvid.get(map, "");
	// a mission: Room.trip_art, its exported map's pvid
	if (mission || adapter || (boss && !boss_run)) pvid = String(D(bs::data::WorldData::load(map, "map")).get("pvid", ""));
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

Dictionary GodotRunRoom::create_world(int64_t world_id, const Vector2 &spawn, bool quick, int64_t population) {
	retail_record.erase("own_credit");
	Dictionary objects = objects_rows(population, clock());
	retail_record["objects"] = objects;
	objects[SPAWN_ID] = object({ { "xmp", int64_t(UtilityFunctions::roundi(double(spawn.x) * 512)) }, { "ymp", int64_t(UtilityFunctions::roundi(double(spawn.y) * 512)) },
			{ "wmp", int64_t(0) }, { "hmp", int64_t(0) }, { "draw", false }, { "spawn", true }, { "invulnerable", true }, { "removetype", int64_t(0) } });
	retail_record["spawn"] = Dictionary(objects[SPAWN_ID]).duplicate(true);
	Array rows;
	const Array ids = objects.keys();
	for (int64_t i = 0; i < ids.size(); ++i) rows.append(object({ { "objid", I(ids[i]) }, { "props", objects[ids[i]] } }));
	const Dictionary room_data = retail_record["data"];
	Dictionary props = object({ { "zoneid", int64_t(1) }, { "gameid", int64_t(1) }, { "zone", retail_record["key"] }, { "floor", int64_t(0) }, { "gdv", int64_t(0) },
			{ "seed", run_seed }, { "safe", false } });
	props.merge(D(room_data.get("props", Dictionary())), true);
	const Dictionary decoration = D(room_data.get("decoration", Dictionary()));
	if (decoration.has("name")) props["decoration"] = decoration;
	else props.erase("decoration");
	const Dictionary invul = D(data().invultime.get(map, Dictionary()));
	props["invultime"] = I(invul.get(room_role, invul.get("default", int64_t(5000))));
	// a mission: RoomProperties.of (EXPORTED_INVULTIME_MS)
	if (mission || adapter || (boss && !boss_run)) props["invultime"] = int64_t(map == "dumb_wave" || map == "dumb_normal_wave" || map == "dumb_mid" ? 4000 : 5000);
	if (quick) props["invultime"] = int64_t(0);
	return object({ { "worldid", world_id }, { "worldprops", props }, { "spawnobj", object({ { "worldid", int64_t(1) }, { "objid", SPAWN_ID } }) },
			{ "worldstate", object({ { "serverworld", object({ { "ownerid", int64_t(1) }, { "obj", rows } }) }, { "clientworld", Array() } }) } });
}

Dictionary GodotRunRoom::publish(int64_t population, int64_t now_ms) {
	Dictionary objects = objects_rows(population, now_ms < 0 ? clock() : now_ms);
	retail_record["objects"] = objects;
	return objects;
}

int64_t GodotRunRoom::clock() const {
	return int64_t(clock_ms);
}

// retail_game.gd _objects for a run room, then _cap_hp_objects
Dictionary GodotRunRoom::objects_rows(int64_t population, int64_t now_ms) {
	const GodotRoomData &d = data();
	Dictionary out;
	retail_record["pub_seq"] = I(retail_record.get("pub_seq", int64_t(0))) + 1;
	if (retail_record.has("spawn")) out[SPAWN_ID] = Dictionary(retail_record["spawn"]).duplicate(true);
	// _keep_target_boxes, then the targets made anew (object_rows adds the
	// room's interactable objects; as RetailRunRoom::objects_rows): before,
	// no press reached a mission room (its exit, doors, pads)
	RunRows::press_targets_begin(retail_record, int64_t(Time::get_singleton()->get_ticks_msec()));
	{
		const Dictionary dynamic = objects_store["objects"];
		Dictionary copies = held(retail_record, "static_rows");
		const Array rows = A(D(retail_record["data"]).get("objects", Array()));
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
	const Dictionary pools = sub(retail_record, "damage_pools");
	retail_record["damage_pools"] = Dictionary();
	retail_record["receiver_pools_prev"] = pools;
	const bool solo = population == 1;
	if (!solo && retail_record.has("own_credit")) retail_record.erase("own_credit");
	retail_record["hidden_mode"] = false;
	retail_record["hidden"] = Dictionary();
	object_rows(out, pools, solo, now_ms);
	// The Endless Wave's orange pad, its way out (Wave::on_interact). The
	// recorded room's spawn object (35) is that pad's anchor, a teleport use
	// (interact 1, interactdescription type 6: MEASURED data/world/dumb_wave);
	// the live server sent it as a world object (the CreateWorld's spawnobj).
	// Here the spawn marker stands in for it, so the client had no use to
	// press on the pad it arrives on. INFERRED: the anchor as recorded
	// (without its spawn flag: the marker stays the spawn), a press target.
	if (mission && map == "dumb_wave") {
		const int64_t pad = mission->spawn_id();
		const Variant recorded = mission->templates.get(String::num_int64(pad), Variant());
		if (pad >= 0 && !out.has(pad) && recorded.get_type() == Variant::DICTIONARY) {
			Dictionary row = WorldRoomData::with_defaults(Dictionary(recorded).duplicate(true));
			row.erase("spawn");
			out[pad] = row;
			RunRows::press_target(retail_record, pad, row);
		}
	}
	{
		Dictionary first_seq = held(retail_record, "first_seq"), value_seq = held(retail_record, "value_seq");
		const Dictionary last = sub(retail_record, "objects");
		const int64_t seq = I(retail_record["pub_seq"]);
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
		if (!retail_record.has("gate_at")) retail_record["gate_at"] = map_rect.position - Vector2(4100, 4100);
		const Vector2 at = retail_record["gate_at"];
		out[d.beacon_id] = object({ { "xmp", int64_t(UtilityFunctions::roundi(double(at.x) * 512)) }, { "ymp", int64_t(UtilityFunctions::roundi(double(at.y) * 512)) },
				{ "wmp", int64_t(0) }, { "hmp", int64_t(0) }, { "draw", false }, { "ownertype", int64_t(1) }, { "hitpoints", seq }, { "removetype", int64_t(0) },
				{ "boundsworld", false }, { "invulnerable", true } });
	}
	for (const char *name : { "ungated", "floors", "refusing", "refusal_end" }) {
		Dictionary table = sub(retail_record, name);
		const Array keys = table.keys();
		for (int64_t i = 0; i < keys.size(); ++i)
			if (!out.has(keys[i])) table.erase(keys[i]);
	}
	// _boss_telepad_reactions: the Underground Base boss room's anchors
	if (map == "dumb_boss") {
		for (int64_t i = 0; i < d.boss_telepads.size(); ++i) {
			const Array pair = d.boss_telepads[i];
			const int64_t anchor = I(pair[0]) - 1;
			if (!out.has(anchor)) continue;
			Dictionary row = Dictionary(out[anchor]).duplicate(true);
			const int64_t interact = I(row.get("interact", int64_t(0)));
			row["interact"] = interact != 255 ? std::max<int64_t>(interact, 1) : int64_t(255);
			row["interactdescription"] = object({ { "type", int64_t(6) } });
			row["interactreaction"] = object({ { "sound", "dumb.teleport" }, { "teleport", object({ { "worldid", int64_t(1) }, { "objid", I(pair[1]) } }) } });
			out[anchor] = row;
		}
	}
	// The wave rooms' telepads, as _boss_telepad_reactions makes the boss
	// room's: the original client moves itself (Reaction.teleport), and the
	// rooms' data (r4's, whose CreateWorlds carry no teleport reaction in any
	// room, the Elite run's included) gave their anchors neither a reaction
	// nor a use mark, so a press on a pad did nothing (Wave::teleport lights
	// the pads only; dumb_common.gd use_telepad returns for the original
	// client's player). USER-REPORTED 2026-11-29: "teleporters don't work in
	// ub". The pairs: each room's scene.json "telepads" (source pad ->
	// destination pad); the anchor is the pad's id - 1, as everywhere in the
	// Underground Base, and the reaction lands on the destination's anchor
	// (feet on its pad's floor, as Wave::teleport's destination point).
	if (mission && (map == "dumb_wave" || map == "dumb_normal_wave")) {
		const Array pads = A(mission->scene.get("telepads", Array()));
		for (int64_t i = 0; i < pads.size(); ++i) {
			const Dictionary pair = pads[i];
			const int64_t anchor = I(pair.get("source", int64_t(0))) - 1, target = I(pair.get("destination", int64_t(0))) - 1;
			if (!out.has(anchor) || !out.has(target)) continue;
			Dictionary row = Dictionary(out[anchor]).duplicate(true);
			const int64_t interact = I(row.get("interact", int64_t(0)));
			row["interact"] = interact != 255 ? std::max<int64_t>(interact, 1) : int64_t(255);
			row["interactdescription"] = object({ { "type", int64_t(6) } });
			row["interactreaction"] = object({ { "sound", "dumb.teleport" }, { "teleport", object({ { "worldid", int64_t(1) }, { "objid", target } }) } });
			out[anchor] = row;
		}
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
void GodotRunRoom::object_rows(Dictionary &out, const Dictionary &pools, bool solo, int64_t now_ms) {
	const Dictionary objects = objects_store["objects"];
	const Dictionary metas = objects_store["meta"];
	{
		Dictionary laws = sub(retail_record, "client_laws");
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
		// _refused: the server's own credit (credited_at, store meta, on the
		// clock publish() is given) that the encounter has not taken within
		// REFUSED_MS: the object's hit points go back to the encounter's
		if (!refusing && meta.has("credited_at") && meta.has("encounter_hp")) {
			Dictionary live = objects[oids[i]];
			const int64_t own = I(meta["encounter_hp"]);
			const int64_t hp = I(live.get("hitpoints", own));
			if (hp >= own || I(live.get("removetype", int64_t(1))) != 0) {
				meta.erase("credited_at");
			} else if (now_ms - I(meta["credited_at"]) >= REFUSED_MS) {
				meta.erase("credited_at");
				live["hitpoints"] = own;
				sub(retail_record, "own_credit").erase(oid);
				rearm(retail_record, oid);
				UtilityFunctions::print("RETAIL_HP_REFUSED ", retail_record.get("key", ""), " ", oid, " ", hp, " -> ", own);
			}
		}
		Dictionary row = props.duplicate(true);
		out[oid] = row;
		if (row.has("hitpoints") && I(row.get("ownertype", int64_t(0))) != 1) row["boundsworld"] = false;
		if (refusing) {
			if (row.has("hitpoints")) floor_max(retail_record, oid, row);
		} else if (!(meta.has("encounter_hp") && I(meta["encounter_hp"]) > GATE_HP && I(row.get("hitpoints", GATE_HP + 1)) <= GATE_HP)) {
			pool_gated(retail_record, pools, oid, row);
		}
		refusing_state(retail_record, oid, refusing);
		const Dictionary damage_pools = retail_record["damage_pools"];
		if (solo && (sub(retail_record, "own_credit").has(oid) || sub(retail_record, "rearm").has(oid)) && row.has("hitpoints") && !damage_pools.has(oid))
			row["hitpoints"] = unechoed(retail_record, oid, I(props.get("hitpoints", int64_t(0))));
		if (refusing && row.has("hitpoints")) row["hitpoints"] = I(D(sub(retail_record, "objects").get(oid, Dictionary())).get("hitpoints", row["hitpoints"]));
		client_law(retail_record, oid, meta, props, row);
		row.erase("interactlabel");
		// _object_rows_script: an interactable object is a press target
		RunRows::press_target(retail_record, I(oid), props);
	}
}

// ------------------------------------------------------------------ links

bool GodotRunRoom::allows(const Dictionary &link) {
	const int64_t answer = RunRules::allows(map, progress, activated, defeated, roles, room_role, rooms, link, room_role);
	if (answer == RunRules::ALLOWED) return true;
	if (answer != RunRules::REFUSED)
		UtilityFunctions::print("STANDALONE_GODOT_RUN_ROOM allows deferred (", answer, ") ", map, "@", room_role, " ", JSON::stringify(link));
	return false;
}

// FullRun._refresh_links (a Godot run: no route fixtures)
void GodotRunRoom::refresh_links() {
	Dictionary objects = objects_store["objects"];
	const Dictionary links = D(room_recipe.get("links", Dictionary()));
	const Array keys = links.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Dictionary link = links[keys[i]];
		const int64_t id = String(keys[i]).to_int();
		Dictionary values;
		values["interact"] = int64_t(allows(link) ? 1 : 0);
		if (walk_in(link)) values["interact"] = int64_t(0);
		const Variant current = objects.get(id, Variant());
		if (current.get_type() == Variant::DICTIONARY && link_values.get(id, Variant()) == Variant(values) &&
				UtilityFunctions::is_same(link_objects.get(id, Variant()), current))
			continue;
		link_values[id] = values;
		link_objects[id] = current;
		RunObjects::set_props(objects_store, id, values);
	}
}

// FullRun._check_boundaries (PlayerHurt.box: the player's own box)
void GodotRunRoom::check_boundaries(const Array &players) {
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
			const Rect2 box = row.get("box", Rect2());
			if (!box.intersects(Rect2(rect))) {
				armed[armed_key] = true;
			} else if (bool(armed.get(armed_key, false)) && allows(link)) {
				armed.erase(armed_key);
				notes.append(object({ { "kind", "travel" }, { "link", link }, { "player", row.get("objid", int64_t(0)) } }));
			}
		}
	}
}

// ------------------------------------------------------------------ play

// retail_player.gd update_native's box (PlayerHurt.box of the stand-in) and
// full_run.gd _players' row
Dictionary GodotRunRoom::player_row(int64_t objid, const String &name, const Dictionary &state) {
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

// the machines' effects since the last drain: each is on the store already;
// a drop roll is the hub's (full_run_efc.gd _lost: a "drop" note)
void GodotRunRoom::drain_cave() {
	const Array done = cave->drain();
	for (int64_t i = 0; i < done.size(); ++i) {
		const Array e = done[i];
		if (String(e[0]) != "drop") continue;
		notes.append(object({ { "kind", "drop" }, { "id", e[1] }, { "reason", e[2] }, { "vid", e[3] }, { "pos", e[4] }, { "size", e[5] },
				{ "no_drop", e[6] } }));
	}
}

// FullRun.step for a Godot run, then the objects' own step
void GodotRunRoom::frame(const Array &players, double dt) {
	clock_ms += dt * 1000.0;
	RunObjects::begin_frame(objects_store);
	// WorldHost.players_for_controller: what the mission, adapter, boss and
	// cave machines get (never a Spark; room_targets.hpp); the trigger
	// objects and the walk-in doors below take every player
	const Array targets_now = targetable_rows(players);
	if (mission) {
		// MissionAdapter.step (WorldHost._physics_process), then the stepper
		mission->step(dt, targets_now);
		drain_mission();
		const Array order = Dictionary(objects_store["objects"]).keys();
		report_step(order, RunObjects::step(objects_store, dt * 1000.0));
		drain_mission();
		return;
	}
	if (adapter) {
		// MissionAdapter.step, then the stepper
		adapter->step(dt, boss_players(targets_now, adapter->wants_names(), adapter->wants_boxes()));
		drain_adapter();
		const Array order = Dictionary(objects_store["objects"]).keys();
		report_step(order, RunObjects::step(objects_store, dt * 1000.0));
		drain_adapter();
		return;
	}
	if (boss) {
		// CaveBossMission.step (FullRun.step: _mid.step; its defeat marks the
		// room and opens its links), the doors, then the stepper and the
		// trigger objects
		boss->step(dt, boss_players(targets_now));
		drain_boss();
		if (boss_run) {
			if (boss->phase == "done" && !defeated.has(room_role)) {
				defeated[room_role] = true;
				if (room_role == "boss") progress["completed"] = true;
				refresh_links();
			}
			if (!won_rearmed && defeated.has(room_role)) {
				won_rearmed = true;
				armed.clear();
			}
			check_boundaries(players);
			// FullRun._maybe_chest: the boss room's chest, once (the hub's)
			if (defeated.has(room_role) && !chest_offered) {
				chest_offered = true;
				notes.append(object({ { "kind", "chest_due" }, { "role", room_role } }));
			}
		}
		const Array order = Dictionary(objects_store["objects"]).keys();
		report_step(order, RunObjects::step(objects_store, dt * 1000.0));
		boss_triggers(players);
		drain_boss();
		return;
	}
	// full_run_efc.gd step: the players' hurt boxes; a player's key stays
	// valid while it is in the room
	std::vector<cavefsm::Target> targets;
	std::vector<Variant> connected;
	for (int64_t i = 0; i < players.size(); ++i) {
		const Dictionary row = players[i];
		if (bool(row.get("targetable", true))) targets.push_back({ row.get("objid", int64_t(0)), Rect2(row.get("box", Rect2())) });
		connected.push_back(row.get("objid", int64_t(0)));
	}
	cave->step(dt, targets, connected);
	drain_cave();
	if (!won_rearmed && defeated.has(room_role)) {
		won_rearmed = true;
		armed.clear();
	}
	check_boundaries(players);
	// WorldStepper: lifetimes, motion laws, clips, blocked projectiles; each
	// object it ends is reported (WorldObject.remove(reason, true) ->
	// FullRun.on_native_destroy), in the objects' order
	const Array order = Dictionary(objects_store["objects"]).keys();
	report_step(order, RunObjects::step(objects_store, dt * 1000.0));
	drain_cave();
}

void GodotRunRoom::arrived(int64_t player_objid) {
	const String suffix = ":" + String::num_int64(player_objid);
	const Array keys = armed.keys();
	for (int64_t i = 0; i < keys.size(); ++i)
		if (String(keys[i]).ends_with(suffix)) armed.erase(keys[i]);
}

// FullRun.on_damage (a Godot run): the machine's damaged
void GodotRunRoom::damage(int64_t id, int64_t dealt, int64_t player_objid) {
	if (adapter) {
		adapter->hitter = player_objid;
		adapter->on_damage(id, dealt);
		drain_adapter();
		return;
	}
	if (boss) {
		boss->on_damage(id, dealt);
		drain_boss();
		return;
	}
	if (mission) {
		mission->on_damage(id, dealt);
		drain_mission();
		return;
	}
	cave->room.damaged(id, dealt);
	drain_cave();
}

// a client's end of an object (WorldObject.remove(reason, true)): gone from
// the room, then FullRun.on_native_destroy (the machine's end, its drop)
// a client ended an object (WorldHost.on_native_destroy); a victory it
// brings on carries "fallen_feet" where WorldHost._victory_chest would read
// the boss's fall (last_native_destroyed, still valid in that call: an enemy
// with 1000 hit points or more at some time, its box's bottom middle in
// logical px, _fallen_feet_script)
void GodotRunRoom::destroyed(int64_t id, int64_t reason) {
	Variant fallen;
	{
		const Dictionary objects = objects_store.get("objects", Dictionary());
		const Dictionary meta = D(D(objects_store.get("meta", Dictionary())).get(id, Dictionary()));
		if (objects.has(id)) {
			const Dictionary p = objects[id];
			if (I(p.get("ownertype", int64_t(0))) == 2 && I(meta.get("most_hitpoints", int64_t(0))) >= 1000) {
				const Rect2 box(Vector2(real_t(I(p.get("xmp", int64_t(0)))), real_t(I(p.get("ymp", int64_t(0))))) / real_t(512.0),
						Vector2(real_t(I(p.get("wmp", int64_t(0)))), real_t(I(p.get("hmp", int64_t(0))))) / real_t(512.0));
				fallen = Vector2(box.get_center().x, box.get_end().y);
			}
		}
	}
	const int64_t before = notes.size();
	destroyed_now(id, reason);
	if (fallen.get_type() == Variant::NIL) return;
	for (int64_t i = before; i < notes.size(); ++i) {
		Dictionary note = notes[i];
		if (String(note.get("kind", "")) == "victory") note["fallen_feet"] = fallen;
	}
}

void GodotRunRoom::destroyed_now(int64_t id, int64_t reason) {
	const Dictionary objects = objects_store["objects"];
	const Dictionary props = objects.has(id) ? Dictionary(objects[id]).duplicate(true) : Dictionary();
	RunObjects::destroy(objects_store, id, reason);
	if (adapter) {
		adapter->on_native_destroy(id, reason);
		drain_adapter();
		return;
	}
	if (boss) {
		// FullRun.on_native_destroy: a kill's drop (FullRun._drop_for: the hub's)
		if (boss_run && reason == 2) notes.append(object({ { "kind", "kill" }, { "id", id }, { "props", props } }));
		boss->on_native_destroy(id, reason);
		drain_boss();
		return;
	}
	if (mission) {
		mission->on_native_destroy(id, reason);
		drain_mission();
		return;
	}
	const int64_t before = notes.size();
	cave->room.native_destroy(id, reason);
	drain_cave();
	// full_run_efc.gd _lost: never a NOLEECH object's or a shot's drop
	for (int64_t i = before; i < notes.size(); ++i) {
		Dictionary note = notes[i];
		if (String(note.get("kind", "")) != "drop") continue;
		note["props"] = props;
		note["can_drop"] = props.is_empty() || KillDrops::can_drop(props);
	}
}

// FullRun._on_interact_script (a Godot run's floor: its links)
void GodotRunRoom::interact(int64_t id, int64_t player_objid) {
	const int64_t before = notes.size();
	[&]() {
		if (adapter) {
			adapter->on_interact(id);
			drain_adapter();
			return;
		}
		// MissionAdapter.on_interact (the Fungus Cave boss mission's way home)
		if (boss && !boss_run) {
			if (boss->phase == "done" && id == boss->exit_id()) boss_host->leave();
			drain_boss();
			return;
		}
		if (mission) {
			mission->on_interact(id);
			drain_mission();
			return;
		}
		const Dictionary link = D(D(room_recipe.get("links", Dictionary())).get(String::num_int64(id), Dictionary()));
		if (!link.is_empty()) {
			if (String(link.get("trigger", link.get("interaction", "interact"))) == "interact" && allows(link))
				notes.append(object({ { "kind", "travel" }, { "link", link }, { "player", player_objid } }));
			return;
		}
		const Dictionary objects = objects_store["objects"];
		if (bool(progress.get("completed", false)) && objects.has(id) && String(Dictionary(objects[id]).get("vid", "")).contains("portal"))
			notes.append(object({ { "kind", "leave" } }));
	}();
	// A press's way out takes the one who pressed (WorldHost.leave_mission:
	// retail_room.gd retail_leave(interact_user), that player alone to
	// Eschaton). The room's "leave" named nobody, which the hub reads as
	// everyone in the room (Hub::run_notes): one player at a mission's exit
	// sent the whole party out.
	for (int64_t i = before; i < notes.size(); ++i) {
		Dictionary note = notes[i];
		if (String(note.get("kind", "")) == "leave" && !note.has("player")) note["player"] = player_objid;
	}
}

Array GodotRunRoom::take_effects() {
	Array out = effects;
	effects = Array();
	return out;
}

Array GodotRunRoom::take_commands() {
	Array out = commands;
	commands = Array();
	return out;
}

// one win a room, as WorldHost.declare_victory's `won` (a repeat is dropped
// and named in the log)
Array GodotRunRoom::take_notes() {
	Array out;
	for (int64_t i = 0; i < notes.size(); ++i) {
		const Dictionary note = notes[i];
		if (String(note.get("kind", "")) == "victory") {
			if (victory_noted) {
				UtilityFunctions::print("GODOT_RUN_ROOM_VICTORY_REPEAT ", map, "@", room_role, " dropped");
				continue;
			}
			victory_noted = true;
		}
		out.push_back(note);
	}
	notes = Array();
	return out;
}

Dictionary GodotRunRoom::take_removed_reasons() {
	Dictionary reasons = objects_store.get("removed_reasons", Dictionary());
	Dictionary out = reasons.duplicate();
	reasons.clear();
	return out;
}

} // namespace standalone
