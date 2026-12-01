// The standalone server's run room (lane W): see run_room.hpp. Each function
// names the GDScript it follows; that script is the reference.
#include "run_room.hpp"
#include "room_books.hpp"
#include "room_targets.hpp"

#include "egy_room.h"
// the Graveyard's mini-Seekers: lane MB's host, once its header is in the tree
#if __has_include(<mb_egy_minis_host.h>)
#include <mb_egy_minis_host.h>
#define BARSTEAK_EGY_MINIS 1
#endif

#include <capture_rows.h>
#include <credit_rules.h>
#include <shot_rows.h>

#include <fullrun_kernel.h>
#include <fullrun_step60.h>
#include <chest_rolls.h>
#include <hp_object_cap.h>
#include <kill_drops.h>
#include <run_rows.h>
#include <telepad_fx.h>
#include <mb_run_driver.h>
#include <mb_run_driver_live.h>
#include <run_objects.h>
#include <run_rules.h>
#include <rw_rules.h>
#include <world_decor_state.h>
#include <world_room_data.h>

#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rect2i.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace godot;

namespace standalone {

namespace {

constexpr int64_t SPAWN_ID = 1999999;

struct RunRoomData {
	bool loaded = false;
	Dictionary tile_vids;   // vid -> true
	Dictionary generated, godot_runs, graveyard, cathedral, forest; // map -> true
	Dictionary invultime, pvid, hit_sounds;
	Array silent_prefixes, boss_telepads;
	int64_t beacon_id = 1999997;
	int64_t gate_hp = 1;
	int64_t hp_budget = HpObjectCap::BUDGET;
	Dictionary roll_tables;
	int64_t boost_kind = 3;
	double upper_roll_4 = 0.26;
};

RunRoomData &data() {
	static RunRoomData *d = new RunRoomData();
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

// record.get(name, {}) as GDScript gives it (ServerGlue's `sub`): the
// record's own Dictionary, or a new one nothing keeps
Dictionary sub(const Dictionary &retail_record, const char *name) {
	return D(retail_record.get(name, Variant()));
}

Dictionary held(Dictionary retail_record, const char *name) {
	if (retail_record.get(name, Variant()).get_type() != Variant::DICTIONARY) retail_record[name] = Dictionary();
	return retail_record[name];
}

// WorldRunState.base_map / map_role
String base_of(const String &map) {
	return map.get_slice("@", 0);
}

// WorldRunState._midboss_exit_door_script (FOREST_RUNS, role mid)
constexpr int64_t DOOR_MP = 51200;
void midboss_exit_door(Dictionary recipe) {
	const Variant scene = D(recipe.get("metadata", Dictionary())).get("encounter_scene", Dictionary());
	const int64_t right = scene.get_type() == Variant::DICTIONARY ? I(Dictionary(scene).get("right", int64_t(0))) * 256 : 0;
	const Dictionary links = D(recipe.get("links", Dictionary()));
	const Array keys = links.keys();
	const Array rows = A(D(recipe.get("world", Dictionary())).get("objects", Array()));
	for (int64_t i = 0; i < keys.size(); ++i) {
		Dictionary link = links[keys[i]];
		if (String(link.get("interaction", "")) != "interact" || bool(link.get("external", false))) continue;
		link["interaction"] = "native-door-boundary";
		link["trigger"] = "native-door-boundary";
		link["evidence"] = "USER-STATED 2026-10-21: a door like the other rooms, replacing the SIM victory portal";
		const int64_t key = String(keys[i]).to_int();
		for (int64_t j = 0; j < rows.size(); ++j) {
			const Array row = rows[j];
			if (I(row[0]) != key) continue;
			Dictionary p = row[1];
			const int64_t bottom = I(p.get("ymp", int64_t(0))) + I(p.get("hmp", int64_t(0)));
			const int64_t edge = right > 0 ? right : I(p.get("xmp", int64_t(0))) + I(p.get("wmp", int64_t(0)));
			p.erase("interact");
			p.erase("interactdescription");
			p.merge(object({ { "vid", "forest.nextdoor" }, { "xmp", edge - DOOR_MP }, { "ymp", bottom - DOOR_MP }, { "wmp", DOOR_MP }, { "hmp", DOOR_MP } }), true);
		}
	}
}

// FullRun._dynamic_ids_script (no _mid: the kernel's rooms)
Array run_dynamic_ids(const Dictionary &recipe, const Dictionary &manifest) {
	Array ids = A(recipe.get("dynamic_ids", Array())).duplicate();
	const Array links = D(recipe.get("links", Dictionary())).keys();
	for (int64_t i = 0; i < links.size(); ++i) ids.append(String(links[i]).to_int());
	const Array switches = D(recipe.get("switches", Dictionary())).keys();
	for (int64_t i = 0; i < switches.size(); ++i) ids.append(String(switches[i]).to_int());
	ids.append_array(A(D(recipe.get("metadata", Dictionary())).get("encounter_managed_initial_ids", Array())));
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

// FullRun._route_fixtures_script (SC_RUNS)
void run_route_fixtures(const Dictionary &recipe, Dictionary out) {
	Dictionary ids;
	const Dictionary links = D(recipe.get("links", Dictionary()));
	const Array keys = links.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Dictionary link = links[keys[i]];
		if (link.get("trigger", Variant()) != Variant("boundary") || bool(link.get("requires", Variant()))) continue;
		ids[String(keys[i]).to_int()] = true;
		if (link.has("trigger_id")) ids[I(link["trigger_id"])] = true;
	}
	const Array rows = A(D(recipe.get("world", Dictionary())).get("objects", Array()));
	for (int64_t i = 0; i < rows.size(); ++i) {
		const Array row = rows[i];
		if (ids.has(I(row[0]))) out[I(row[0])] = Dictionary(row[1]).duplicate(true);
	}
}

// the trigger of a link a player walks through (FullRun._walk_in_doors_script)
bool walk_in(const Dictionary &link) {
	const String trigger = link.get("trigger", link.get("interaction", ""));
	return trigger == "native-door-boundary" || trigger == "boundary";
}

// FullRun._phase_wait_script: a Cathedral room's first wait on a server
double phase_wait(double step_s, int64_t ticks_per_second, int64_t phase) {
	const int64_t ticks = std::max<int64_t>(1, int64_t(std::llround(step_s * double(ticks_per_second))));
	return -double(phase % ticks) / double(ticks_per_second);
}
int64_t step_phase = 0;

// retail_game.gd _marker_flight
bool marker_flight(const Variant &law, const Variant &vid) {
	if (vid != Variant("scboss.summonsb") || law.get_type() != Variant::DICTIONARY) return false;
	const Variant to = Dictionary(law).get("to", Variant());
	return to.get_type() == Variant::DICTIONARY && I(Dictionary(to).get("dt", int64_t(0))) >= 500;
}

} // namespace

bool RetailRunRoom::load_data(const String &path, std::string *r_error) {
	const String text = FileAccess::get_file_as_string(path);
	const Variant parsed = JSON::parse_string(text);
	if (parsed.get_type() != Variant::DICTIONARY) {
		*r_error = "Could not read " + std::string(path.utf8().get_data());
		return false;
	}
	const Dictionary d = WorldRoomData::ints(parsed);
	RunRoomData &out = data();
	out.tile_vids = set_of(d.get("tile_vids", Array()));
	const Dictionary runs = D(d.get("runs", Dictionary()));
	out.generated = set_of(runs.get("generated", Array()));
	out.godot_runs = set_of(runs.get("godot", Array()));
	out.graveyard = set_of(runs.get("graveyard", Array()));
	out.cathedral = set_of(runs.get("cathedral", Array()));
	out.forest = set_of(runs.get("forest", Array()));
	// lane W G4: the Graveyard's tables, beside this file
	{
		String egy_error;
		::egymob::load_file(path.get_base_dir().path_join("egy_tables.json"), &egy_error);
	}
	out.invultime = D(d.get("invultime", Dictionary()));
	out.pvid = D(d.get("pvid", Dictionary()));
	out.hit_sounds = D(d.get("hit_sounds", Dictionary()));
	out.silent_prefixes = A(d.get("silent_sound_prefixes", Array()));
	out.boss_telepads = A(d.get("boss_telepads", Array()));
	out.beacon_id = I(d.get("gate_beacon_id", int64_t(1999997)));
	out.gate_hp = I(d.get("gate_hp", int64_t(1)));
	out.hp_budget = I(d.get("hp_budget", int64_t(HpObjectCap::BUDGET)));
	out.roll_tables = D(d.get("roll_tables", Dictionary()));
	out.boost_kind = I(d.get("boost_kind", int64_t(3)));
	out.upper_roll_4 = double(d.get("upper_roll_4", 0.26));
	out.loaded = !out.tile_vids.is_empty() && !out.generated.is_empty();
	if (!out.loaded) *r_error = "run_rooms.json has no tile vids or runs";
	return out.loaded;
}

bool RetailRunRoom::data_loaded() {
	return data().loaded;
}

bool RetailRunRoom::hosts(const String &map_id, const String &role) {
	const RunRoomData &d = data();
	const String base = base_of(map_id);
	if (!d.generated.has(base) || d.godot_runs.has(base)) return false;
	// the Graveyard's (lane W G4): its rooms but the mid (lane MA's hulk_mid)
	// and the boss (room.gd builds it as the EGY arena, EgyFight's Dropship
	// fight, with no world room: not a kernel room)
	if (d.graveyard.has(base) && (role == "mid" || role == "boss" || !::egymob::loaded())) return false;
	// FullRun.objects: the Fungus Cave and Vanquished fights Godot plays
	if ((base == "efc_run" || base == "fc_run") && role == "boss") return false;
	if ((base == "evq_run" || base == "vq_run") && (role == "mid" || role == "boss")) return false;
	return FullRunKernel::supports(base);
}

RetailRunRoom::RetailRunRoom() = default;
RetailRunRoom::~RetailRunRoom() = default;

int64_t RetailRunRoom::publications() const {
	return I(retail_record.get("pub_seq", int64_t(0)));
}

// NativeRunBridge.send: JSON.stringify(command) to request_json (the kernel
// reads the text as the worker's json.loads; the reply comes in Godot JSON's
// shapes, every number a float)
static Dictionary kernel_request(FullRunKernel *k, const Dictionary &command) {
	return D(k->request_json(JSON::stringify(command)));
}

// ---------------------------------------------------------------- the run

std::shared_ptr<RetailRun> RetailRun::open(const String &map_id, int64_t seed, std::string *r_error) {
	if (!data().loaded) {
		*r_error = "run room data not loaded";
		return nullptr;
	}
	std::shared_ptr<RetailRun> run(new RetailRun());
	run->map = base_of(map_id);
	run->run_seed = seed;
	if (!data().generated.has(run->map) || !FullRunKernel::supports(run->map)) {
		*r_error = std::string("not a generated kernel run: ") + run->map.utf8().get_data();
		return nullptr;
	}
	run->cathedral = data().cathedral.has(run->map);
	run->forest = data().forest.has(run->map);
	// GeneratedRun.for_run: the run's descriptor (bridge.launch(map, seed,
	// "entry", true)); its rooms later (generate_room)
	run->generation.instantiate();
	const Dictionary described = kernel_request(run->generation.ptr(), object({ { "op", "init_generation" }, { "map", run->map }, { "seed", seed },
																				{ "role", "entry" }, { "retail_floors", true } }));
	if (!bool(described.get("ok", false))) {
		*r_error = String(described.get("error", "Room generation failed")).utf8().get_data();
		return nullptr;
	}
	run->run_descriptor = D(described.get("descriptor", Dictionary()));
	// WorldRunState._init: the generated plan
	const Variant plan = RunRules::generated_plan(run->run_descriptor, seed);
	if (plan.get_type() == Variant::DICTIONARY) {
		run->run_plan = plan;
	} else {
		Dictionary placeholders;
		const Array listed = A(run->run_descriptor.get("roles", Array()));
		for (int64_t i = 0; i < listed.size(); ++i) placeholders[listed[i]] = listed[i];
		run->run_plan = object({ { "seed", seed }, { "roles", listed }, { "rooms", placeholders }, { "typed_route", run->run_descriptor.get("typed_route", Variant()) },
				{ "procedural", true } });
	}
	run->role_list = A(run->run_plan.get("roles", Array()));
	run->progress = object({ { "completed", false }, { "mid_defeated", false }, { "sc", Dictionary() } });
	run->activated = object({ { "green", false }, { "purple", false }, { "yellow", false } });
	return run;
}

// WorldRunState.room: the room's record, its recipe generated once
// (GeneratedRun.room: generate_room, WorldData.ints; the Fire Forest midboss
// door)
Dictionary RetailRun::room(const String &role, std::string *r_error) {
	if (rooms.has(role)) return rooms[role];
	if (!D(run_plan.get("rooms", Dictionary())).has(role) || !A(run_descriptor.get("roles", Array())).has(role)) {
		*r_error = std::string("the run has no room ") + role.utf8().get_data() + " (its rooms: " +
				JSON::stringify(run_descriptor.get("roles", Array())).utf8().get_data() + ")";
		return Dictionary();
	}
	const Dictionary generated = kernel_request(generation.ptr(), object({ { "op", "generate_room" }, { "role", role } }));
	const Variant raw = generated.get("recipe", Dictionary());
	if (!bool(generated.get("ok", false)) || raw.get_type() != Variant::DICTIONARY || Dictionary(raw).is_empty()) {
		*r_error = String(generated.get("error", "Generated recipe missing")).utf8().get_data();
		return Dictionary();
	}
	Dictionary recipe = Dictionary(WorldRoomData::ints(raw)).duplicate(true);
	if (forest && role == "mid") midboss_exit_door(recipe);
	const Dictionary retail_record = object({ { "recipe", recipe }, { "flags", Dictionary() }, { "visits", int64_t(0) }, { "runtime", Variant() },
			{ "world_room", Variant() }, { "host", Variant() } });
	rooms[role] = retail_record;
	return retail_record;
}

// RunRules.allows (WorldRunState.allows); `current`: the asking room's cursor
bool RetailRun::allows(const Dictionary &link, const String &role, const String &current) {
	const int64_t answer = RunRules::allows(map, progress, activated, defeated, role_list, current, rooms, link, role);
	if (answer == RunRules::ALLOWED) return true;
	if (answer != RunRules::REFUSED)
		UtilityFunctions::print("STANDALONE_RUN_ROOM allows deferred (", answer, ") ", map, "@", role, " ", JSON::stringify(link));
	return false;
}

// WorldRunState.destination_spawn
Vector2 RetailRun::destination_spawn(const String &role, const String &at) {
	const float inf = std::numeric_limits<float>::infinity();
	std::string error;
	const Dictionary retail_record = room(role, &error);
	if (retail_record.is_empty()) return Vector2(inf, inf);
	const Dictionary recipe = retail_record["recipe"];
	const Variant feet = RunRules::entry_feet(recipe, at);
	if (feet.get_type() == Variant::VECTOR2) return feet;
	const Dictionary entries = D(recipe.get("entries", recipe.get("anchors", Dictionary())));
	Variant point = entries.get(at, entries.get("default", recipe.get("spawn", Variant())));
	if (point.get_type() == Variant::DICTIONARY) {
		const Dictionary d = point;
		point = d.get("spawn", d.get("position", d.get("pos", Variant())));
	}
	if (point.get_type() != Variant::ARRAY || Array(point).size() != 2) return Vector2(inf, inf);
	const Array footprint = A(D(recipe.get("metadata", Dictionary())).get("spawn_footprint_mp", Array()));
	const double fw = footprint.size() >= 2 ? double(footprint[0]) : 10240.0, fh = footprint.size() >= 2 ? double(footprint[1]) : 20480.0;
	const Array p = point;
	return Vector2(float(double(p[0]) + fw * 0.5), float(double(p[1]) + fh)) / 512.0;
}

// WorldRunState.move: the room the link leads to; the asking room's cursor
// (each retail room's WorldRunState has its own: retail_room.gd
// full_run_cache shares the rooms, flags and progress, not the cursor) moves
Dictionary RetailRun::move(const Dictionary &link, const String &from_role, String &current, String &entry) {
	if (!allows(link, from_role, current)) return Dictionary();
	const String role = link.get("destination", "");
	const String at = link.get("entry", "default");
	if (!D(run_plan.get("rooms", Dictionary())).has(role) || !destination_spawn(role, at).is_finite()) return Dictionary();
	current = role;
	entry = at;
	return object({ { "role", role }, { "entry", at } });
}

String RetailRun::address(const String &role, const String &at) const {
	return map + "@" + role + "@" + at;
}

bool RetailRun::completed() const {
	return bool(progress.get("completed", false));
}

// WorldRunState._unlock_script
bool RetailRun::unlock(const String &key, const String &role) {
	std::string error;
	Dictionary instance = room(role, &error);
	if (instance.is_empty()) return false;
	Dictionary flags = instance["flags"];
	if (bool(flags.get(key, false))) return false;
	flags[key] = true;
	return true;
}

// WorldRunState.mark_defeated
// WorldRunState.activate: a switch's colour, once (yellow once the mid is beaten)
bool RetailRun::activate(const String &colour) {
	if (!activated.has(colour) || bool(activated[colour])) return false;
	if (colour == "yellow" && !bool(progress.get("mid_defeated", false))) return false;
	activated[colour] = true;
	return true;
}

// WorldRunState._boss_open_script
bool RetailRun::boss_open() const {
	return bool(activated.get("green", false)) && bool(activated.get("purple", false)) && bool(activated.get("yellow", false));
}

bool RetailRun::mark_defeated(const String &role) {
	if (defeated.has(role)) return false;
	defeated[role] = true;
	if (role == "boss") progress["completed"] = true;
	return true;
}

// the AI kernel (WorldRunCache.reference_bridge: the first room to ask
// launches it with its own role; NativeRunBridge.send, answered at once)
void RetailRun::send(const Dictionary &command, const String &role) {
	const auto restarted = restarted_kernels.find(role.bs_utf8());
	Ref<FullRunKernel> &room_kernel = restarted != restarted_kernels.end() ? restarted->second : kernel;
	if (room_kernel.is_null()) {
		room_kernel.instantiate();
		const Dictionary launched = kernel_request(room_kernel.ptr(), object({ { "op", "init" }, { "map", map }, { "seed", run_seed }, { "role", role },
																			{ "retail_floors", true } }));
		route(launched, role);
	}
	route(kernel_request(room_kernel.ptr(), command), role);
}

void RetailRun::restart_room(const String &role) {
	// The worker has no reset operation. Give this role a clean worker
	// while keeping the run's layout and the other rooms' state.
	restarted_kernels.erase(role.bs_utf8());
	restarted_kernels.try_emplace(role.bs_utf8());
	pending.erase(role);
	defeated.erase(role);
	if (rooms.has(role)) {
		Dictionary room = rooms[role];
		room["flags"] = Dictionary();
	}
	if (role == "boss") progress["completed"] = false;
}

// WorldRunCache.poll_reference (ServerGlue.route_run_replies): a reply goes to
// the room its role names, else to the room that asked
void RetailRun::route(const Dictionary &reply, const String &role) {
	const Variant named = reply.get("role", role);
	const String key = named.get_type() == Variant::STRING || named.get_type() == Variant::STRING_NAME ? String(named) : role;
	if (!pending.has(key)) pending[key] = Array();
	Array queued = pending[key];
	queued.append(reply);
}

Array RetailRun::poll(const String &role) {
	const Array out = A(pending.get(role, Array()));
	pending.erase(role);
	return out;
}

// ---------------------------------------------------------------- the room

void RetailRunRoom::send(const Dictionary &command) {
	run->send(command, room_role);
}

bool RetailRunRoom::open(const String &map_id, int64_t seed, const String &role, std::string *r_error) {
	const std::shared_ptr<RetailRun> made = RetailRun::open(map_id, seed, r_error);
	return made && open_in(made, role, r_error);
}

bool RetailRunRoom::open_in(const std::shared_ptr<RetailRun> &owner, const String &role, std::string *r_error) {
	run = owner;
	map = run->map;
	room_role = role;
	run_seed = run->run_seed;
	if (!hosts(map, role)) {
		*r_error = std::string("not a kernel run room: ") + map.utf8().get_data() + "@" + role.utf8().get_data();
		return false;
	}
	cathedral = run->cathedral;
	forest = run->forest;
	cursor_role = role;
	cursor_entry = "default";
	const Dictionary instance = run->room(role, r_error);
	if (instance.is_empty()) return false;
	room_recipe = instance["recipe"];
	// FullRun.configure
	if (cathedral) run_route_fixtures(room_recipe, route_fixtures);
	// Room._build_world_room: FullRun.world_document, objects, dynamic_ids,
	// spawn_id; WorldRoom.setup
	world = D(room_recipe.get("world", Dictionary()));
	const Variant rows = WorldRoomData::object_rows(world.get("objects", Array()));
	if (rows.get_type() != Variant::ARRAY) {
		*r_error = "the room's objects are malformed";
		return false;
	}
	room_objects = rows;
	// FullRun.objects: a Graveyard room's enemies are Godot's (_local_split)
	graveyard = data().graveyard.has(base_of(map));
	if (graveyard) {
		const ::egymob::Consts &k = ::egymob::consts();
		Array kept;
		for (int64_t i = 0; i < room_objects.size(); ++i) {
			const Dictionary row = room_objects[i];
			const String vid = D(row.get("props", Dictionary())).get("vid", "");
			if (k.variants.has(vid) || vid == "hulk.sdrone" || vid == "hulk.bdrone") local_ids[I(row["id"])] = true;
			else kept.append(row);
		}
		room_objects = kept;
	}
	const Array extra = run_dynamic_ids(room_recipe, run->run_descriptor);
	const Variant spawn_marker = D(room_recipe.get("metadata", Dictionary())).get("spawn_marker_id", Variant());
	const Dictionary tiles = data().tile_vids;
	const Callable is_tiles([tiles](const Variant **args, int count) -> Variant { return count > 0 && tiles.has(*args[0]); });
	const Variant built = WorldRoomData::partition(room_objects, I(spawn_marker), Dictionary(), Dictionary(), extra, is_tiles);
	if (built.get_type() != Variant::DICTIONARY) {
		*r_error = "the room's partition failed";
		return false;
	}
	const Dictionary parts = built;
	dynamic_ids = parts["dynamic"];
	fight_objects = parts["fight_objects"];
	// FullRun._static_id: a room object that is no fight object
	{
		Dictionary fighting;
		for (int64_t i = 0; i < fight_objects.size(); ++i) fighting[I(Dictionary(fight_objects[i])["id"])] = true;
		for (int64_t i = 0; i < room_objects.size(); ++i) {
			const int64_t id = I(Dictionary(room_objects[i])["id"]);
			if (!fighting.has(id)) static_ids[id] = true;
		}
	}
	// Room.map_bounds: WorldRoom.player_bounds, its fallback the decor's
	// world bounds (half: client px to px)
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
	// WorldHost.begin (keep_removed_reasons: retail_game.gd _kernel_events)
	objects_store = RunObjects::make_store(true);
	RunObjects::begin(objects_store, fight_objects);
	RunObjects::set_terrain(objects_store, parts["solid_rects"], parts["ledge_rects"], parts["solid_polygons"], parts["ledge_polygons"]);
	if (graveyard) egy_begin(parts);
	// retail_game.gd ensure_room: the record's data is the world room's world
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
	// a server's Cathedral rooms other than their encounters step once a live
	// world frame (server_step_s 0.05, retail_game.gd), spread over the ticks
	if (cathedral && !bool(D(room_recipe.get("metadata", Dictionary())).get("encounter_kind", Variant()))) {
		step_interval = 0.05;
		waiting_time = phase_wait(step_interval, ticks_per_second, step_phase);
		++step_phase;
	}
	Dictionary visited = run->rooms[role];
	visited["visits"] = I(visited.get("visits", int64_t(0))) + 1;
	// the run's AI kernel (launched by its first room), then this room's activate
	send(object({ { "op", "activate" }, { "role", role } }));
	refresh_links();
	secret_pile();
	return true;
}

// FullRun.begin: a secret room's pile (recipe metadata.loot), once a run
// (WorldRunState.unlock), as SecretPile.place rolls it: its spot and its
// chest's contents (SecretPile.contents: the gear rolled by ChestRolls as
// MissionChests.roll_gear does, the boosts, MissionDrops.spec_for's pickups),
// on the room's RNG (source seed ^ run seed ^ 0x5EC). The chest itself is
// the retail server's (MissionChest, _offer_chest: one multi-item CreateLoot
// per player once it lands): a note for the hub.
void RetailRunRoom::secret_pile() {
	const Variant loot = D(room_recipe.get("metadata", Dictionary())).get("loot", Variant());
	if (loot.get_type() != Variant::DICTIONARY || !run->unlock("secret_pile", room_role)) return;
	const Dictionary pile = loot;
	Ref<RandomNumberGenerator> rng;
	rng.instantiate();
	rng->set_seed(uint64_t(I(room_recipe.get("source_seed", int64_t(0))) ^ run_seed ^ int64_t(0x5EC)));
	Array contents;
	const Variant gear = pile.get("gear", Variant());
	if (gear.get_type() == Variant::DICTIONARY && !String(Dictionary(gear).get("id", "")).is_empty()) {
		const Variant item = ChestRolls::roll_gear(Dictionary(gear)["id"], rng, I(Dictionary(gear).get("modifiers", int64_t(0))), data().upper_roll_4);
		if (item.get_type() == Variant::DICTIONARY) contents.append(object({ { "gear", item } }));
	}
	const Array items = A(pile.get("items", Array()));
	for (int64_t i = 0; i < items.size(); ++i) {
		const String key = items[i];
		if (key.begins_with("boost:") && key.get_slice_count(":") == 3)
			contents.append(object({ { "kind", data().boost_kind }, { "key", key.get_slice(":", 1) }, { "tier", key.get_slice(":", 2).to_int() } }));
		else
			contents.append(KillDrops::pickup_spec(key, 2, data().roll_tables));
	}
	// SecretPile.spot: the room's own px
	Vector2 at;
	if (pile.has("at_mp")) {
		const Array mp = pile["at_mp"];
		at = Vector2(float(double(mp[0])), float(double(mp[1]))) / 512.0f;
	} else {
		const Array px = A(pile.get("at", Array()));
		if (px.size() >= 2) at = Vector2(float(double(px[0])), float(double(px[1])));
	}
	notes.append(object({ { "kind", "secret_pile" }, { "at", at }, { "contents", contents } }));
}

// FullRun.resumed: a room players come back to (WorldRunCache.restore)
void RetailRunRoom::resumed() {
	armed.clear();
	send(object({ { "op", "activate" }, { "role", room_role } }));
	refresh_links();
}

Vector2 RetailRunRoom::spawn_feet(const String &entry) const {
	return run->destination_spawn(room_role, entry);
}

String RetailRunRoom::art_pvid() const {
	String pvid = data().pvid.get(map, "");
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

Dictionary RetailRunRoom::create_world(int64_t world_id, const Vector2 &spawn, bool quick, int64_t population) {
	// whoever arrives makes every object anew, from the true hit points
	retail_record.erase("own_credit");
	// the arriving player stands at `spawn` (retail_game.gd _travel places
	// them before the room's objects are taken: record.hurt_feet)
	egy_arrival = spawn;
	egy_arriving = true;
	Dictionary objects = objects_rows(true, population, clock());
	egy_arriving = false;
	retail_record["objects"] = objects;
	objects[SPAWN_ID] = object({ { "xmp", int64_t(UtilityFunctions::roundi(double(spawn.x) * 512)) }, { "ymp", int64_t(UtilityFunctions::roundi(double(spawn.y) * 512)) },
			{ "wmp", int64_t(0) }, { "hmp", int64_t(0) }, { "draw", false }, { "spawn", true }, { "invulnerable", true }, { "removetype", int64_t(0) } });
	retail_record["spawn"] = Dictionary(objects[SPAWN_ID]).duplicate(true);
	Array rows;
	const Array ids = objects.keys();
	for (int64_t i = 0; i < ids.size(); ++i) rows.append(object({ { "objid", I(ids[i]) }, { "props", objects[ids[i]] } }));
	// _world_props
	const Dictionary room_data = retail_record["data"];
	Dictionary props = object({ { "zoneid", int64_t(1) }, { "gameid", int64_t(1) }, { "zone", retail_record["key"] }, { "floor", int64_t(0) }, { "gdv", int64_t(0) },
			{ "seed", run_seed }, { "safe", false } });
	props.merge(D(room_data.get("props", Dictionary())), true);
	const Dictionary decoration = D(room_data.get("decoration", Dictionary()));
	if (decoration.has("name")) props["decoration"] = decoration;
	else props.erase("decoration");
	const Dictionary invul = D(data().invultime.get(map, Dictionary()));
	props["invultime"] = I(invul.get(room_role, invul.get("default", int64_t(5000))));
	if (quick) props["invultime"] = int64_t(0);
	return object({ { "worldid", world_id }, { "worldprops", props }, { "spawnobj", object({ { "worldid", int64_t(1) }, { "objid", SPAWN_ID } }) },
			{ "worldstate", object({ { "serverworld", object({ { "ownerid", int64_t(1) }, { "obj", rows } }) }, { "clientworld", Array() } }) } });
}

Dictionary RetailRunRoom::publish(int64_t population, int64_t now_ms) {
	Dictionary objects = objects_rows(false, population, now_ms < 0 ? clock() : now_ms);
	retail_record["objects"] = objects;
	return objects;
}

// retail_game.gd _objects for a run room, then _cap_hp_objects
Dictionary RetailRunRoom::objects_rows(bool fresh, int64_t population, int64_t now_ms) {
	const RunRoomData &d = data();
	Dictionary out;
	retail_record["pub_seq"] = I(retail_record.get("pub_seq", int64_t(0))) + 1;
	// (record.scene: a run room's Godot children; none on a kernel room yet)
	if (retail_record.has("spawn")) out[SPAWN_ID] = Dictionary(retail_record["spawn"]).duplicate(true);
	// _keep_target_boxes, then the targets made anew (object_rows adds the
	// room's interactable objects), on the hub's clock (Time.get_ticks_msec,
	// the play loop's "now"). Before, a run room kept no press targets, so
	// no press reached it: its Eschaton portal, switches and interact links
	// did nothing (USER-REPORTED 2026-11-29: "I also couldn't go back to
	// eschaton when I went in ub"; MEASURED tools/ub_wire_check.py portal:)
	RunRows::press_targets_begin(retail_record, int64_t(Time::get_singleton()->get_ticks_msec()));
	// PublishRows.static_rows (_static_row): the world's rows that are no
	// live object, nothing the fight owns and terrain; one copy each, kept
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
	// (_coop_wanted: two or more players share hit points, not yet here)
	const bool solo = population == 1;
	if (!solo && retail_record.has("own_credit")) retail_record.erase("own_credit");
	// _hidden_begin: hidden HP for the room while every player in it keeps
	// rows below 0 (the hub's set_hidden_mode); a change of mode starts each
	// hidden boss over
	{
		const Variant changed = CreditRules::hidden_begin(retail_record, hidden_wanted);
		if (changed.get_type() != Variant::BOOL) {
			retail_record["hidden_mode"] = false;
			retail_record["hidden"] = Dictionary();
		} else if (bool(changed)) {
			UtilityFunctions::print("RETAIL_HIDDEN_HP ", retail_record.get("key", ""), " ", hidden_wanted);
		}
	}
	object_rows(out, pools, solo, now_ms);
	// _capture_children: the Graveyard fight's nodes (lane W G5), then the
	// hit receivers older than the last frame forgotten
	if (egy) egy_rows(out);
	// the publication number on the beacon (GATE_BEACON_ID), the first
	// publication of each object with hit points, and the one that last
	// changed each one's published HP (PublishRows.hp_sequences)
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
		// _gate_beacon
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
	// _boss_telepad_reactions: the Underground Base boss rooms' anchors
	if ((map == "eub_run" || map == "ub_run") && room_role == "boss") {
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
	// _telepad_presentation: the Underground Base's telepads as the live
	// server shows them (TelepadFx): flashes due to go, pads lit, a use's
	// teleportfx creates -- sent to the room before the publication
	if (map == "eub_run" || map == "ub_run") telepads(out, now_ms);
	// _hit_sounds (PublishRows.hit_sounds)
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
	// _cap_hp_objects
	HpObjectCap::cap(out, d.hp_budget);
	(void)fresh;
	if (room_books_every() > 0 && I(retail_record["pub_seq"]) % room_books_every() == 0) {
		std::string line = "ROOM_BOOKS run " + std::string(String(retail_record.get("key", "")).utf8().get_data()) + " pub=" + std::to_string(I(retail_record["pub_seq"])) +
				" out=" + std::to_string(out.size());
		if (egy)
			line += " egy_small=" + std::to_string(egy_small.size()) + " egy_next=" + std::to_string(egy_next) + " egy_hurtbox_vid=" + std::to_string(egy_hurtbox_vid.size()) +
					" egy_rotates=" + std::to_string(egy_rotates.size()) + " actors=" + std::to_string(egy->actors.size()) + " shots=" + std::to_string(egy->shots.size()) +
					" mob_store=" + std::to_string(egy->mob_store.size());
		line += " store=" + std::to_string(Dictionary(objects_store.get("objects", Dictionary())).size()) + " meta=" +
				std::to_string(Dictionary(objects_store.get("meta", Dictionary())).size()) + " |" + record_sizes(retail_record);
		UtilityFunctions::print(String::utf8(line.c_str()));
	}
	return out;
}

// retail_game.gd's telepad flashes (one list and counter for the server)
static Array telepad_fx_ends;
static int64_t telepad_fx_next = 0; // retail_game.gd _telepad_fx_next (TelepadFx adds FX_IDS)

int64_t RetailRunRoom::clock() const {
	return int64_t(clock_ms);
}

// retail_game.gd _end_telepad_fx + _telepad_presentation (TelepadFx: the
// players' feet, as retail_player.gd keeps them, by their objids)
void RetailRunRoom::telepads(Dictionary out, int64_t now) {
	const String key = retail_record["key"];
	auto general = [](const Array &updates) {
		return object({ { "worldupdate", object({ { "worldid", int64_t(1) }, { "generalupdates", updates } }) } });
	};
	if (!telepad_fx_ends.is_empty()) {
		const Variant split = TelepadFx::fx_due(telepad_fx_ends, key, now);
		if (split.get_type() == Variant::ARRAY && Array(split).size() >= 2) {
			telepad_fx_ends = Array(split)[1];
			const Array due = Array(split)[0];
			if (!due.is_empty()) messages.append(object({ { "scope", "room" }, { "delta", general(due) } }));
		}
	}
	Dictionary locations, feet;
	for (int64_t i = 0; i < last_players.size(); ++i) {
		const Dictionary row = last_players[i];
		const int64_t id = I(row.get("objid", int64_t(0)));
		locations[id] = key;
		const Vector2 size = Vector2(float(I(row.get("wmp", int64_t(0)))), float(I(row.get("hmp", int64_t(0))))) / 512.0f;
		feet[id] = Vector2(float(I(row.get("xmp", int64_t(0)))), float(I(row.get("ymp", int64_t(0))))) / 512.0f + Vector2(size.x * 0.5f, size.y);
	}
	const Variant shown = TelepadFx::present(retail_record, out, key, locations, feet, now, telepad_fx_next);
	if (shown.get_type() != Variant::DICTIONARY || Dictionary(shown).is_empty()) return;
	const Dictionary result = shown;
	telepad_fx_next = I(result["fx_next"]);
	telepad_fx_ends.append_array(A(result.get("ends", Array())));
	const Array uses = A(result.get("uses", Array()));
	const Array creates = A(result.get("creates", Array()));
	for (int64_t i = 0; i < uses.size() && i < creates.size(); ++i) {
		UtilityFunctions::print("RETAIL_TELEPAD_USE ", key, " client=", Array(uses[i])[2], " ", Array(uses[i])[0], " -> ", Array(uses[i])[1]);
		messages.append(object({ { "scope", "room" }, { "delta", general(creates[i]) } }));
	}
}

namespace {

constexpr int64_t GATE_HP = 1;
constexpr int64_t REFUSED_MS = 500; // retail_game.gd REFUSED_MS

// retail_game.gd HIDDEN_HP_VIDS: the bosses shown at the live placeholder.
// USER-DECIDED 2026-11-11: the Star Cathedral head, the Elite Underground Base
// boss and the Elite Temple of the Lost boss show no HP, as live (MEASURED:
// created at hitpoints 1, no MAXHITPOINTS, never another value but the
// Underground Base boss's 0 at its death); the original client takes its own
// hits off 1 and its number runs below 0, blue.
bool hidden_hp_vid(const String &vid) {
	static const char *const vids[] = { "scboss.bosshead", "dumb.boss", "dumb.bossshield", "dumb.bossback", "dumb.bossshieldback",
		"dumb.bossbackdest", "lab.zomputer", "lab.zomputerc" };
	for (const char *v : vids)
		if (vid == v) return true;
	// USER-REQUESTED 2026-11-29 (relayed): "the shields shouldn't report their
	// health": the Temple of the Lost mid's eight shield blocks (Elite and
	// normal), hidden the same way. Live shows theirs (MEASURED: lab.zshield
	// created at 9000 hp, ETL_RETAIL_MECHANICS_2026-11-21.md) and so does the
	// GDScript; their damage still reaches the mid's encounter
	// (fullrun_lab_mid.cpp), credited from the client's number below 0.
	if (vid == "lab.zshield") return true;
	// USER-REPORTED 2026-11-30 (relayed): "est boss dont report its health".
	// The Strands boss's parts, as retail sends them: MEASURED in the
	// reference's recorded templates (game/runtime/reference.zip
	// maps/jungle_boss/templates.json, the Elite boss room): the head, its 14
	// segments and the tail all at hitpoints 1, no MAXHITPOINTS, removetype
	// 0. The kernel publishes its real pool (41,300 and its max); hidden, the
	// client runs its own number below 0 and its hits are credited from it.
	// (st_run's normal boss is the same room and vids: INFERRED the same.)
	if (vid == "jungle.bosshead" || vid == "jungle.bosssegment" || vid == "jungle.bosstail") return true;
	return false;
}
// retail_game.gd BARRICADE_TURRET_VIDS: the Temple of the Lost barricades'
// turrets, hidden the same way at removetype 0 only (USER-REPORTED 2026-11-21:
// "ETL and TL barricades shouldn't show their actual health, should just be
// blue"; MEASURED: created at 1, removetype 0, no MAXHITPOINTS); the rooms'
// wall turrets of the same vids (removetype 1) keep theirs
bool barricade_turret_vid(const String &vid) {
	static const char *const vids[] = { "lab.turretv", "lab.turretvp", "lab.turreth", "lab.turrethp", "lab.turrethceiling", "lab.turrethceilingp" };
	for (const char *v : vids)
		if (vid == v) return true;
	return false;
}
// retail_game.gd HIDDEN_HP_DEATH_ZERO: the Underground Base boss's one live
// update, 0 at its death (MEASURED, eub-boss-live.md)
bool hidden_death_zero_vid(const String &vid) {
	return vid == "dumb.boss" || vid == "dumb.bossshield" || vid == "dumb.bossback" || vid == "dumb.bossshieldback" || vid == "dumb.bossbackdest";
}

// _hide_hp, alone or solo (no co-op here): the placeholder GATE_HP, no max,
// never invulnerable; the play loop credits it from the client's number
// below 0 (record.hidden: PlayRules' hidden_now)
void hide_hp(Dictionary retail_record, const Variant &oid, Dictionary row, bool dead) {
	held(retail_record, "hidden")[oid] = true;
	for (const char *book : { "refusing", "refusal_end", "floors", "ungated" }) sub(retail_record, book).erase(oid);
	row["hitpoints"] = GATE_HP;
	row.erase("maxhitpoints");
	row["invulnerable"] = false;
	if (dead && hidden_death_zero_vid(String(row.get("vid", "")))) row["hitpoints"] = int64_t(0);
}

void rearm(Dictionary retail_record, const Variant &oid) {
	held(retail_record, "rearm")[oid] = true;
}

// _ungated_max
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

// _floor_max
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

// _gate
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

// _pool_gated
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

// _refusing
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

// _unechoed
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

// _client_law / _live_law (StarBreakServer.flies_client_laws, _kernel_events)
void client_law(Dictionary retail_record, const Variant &oid, const Dictionary &meta, const Dictionary &props, Dictionary row) {
	Dictionary laws = held(retail_record, "client_laws");
	if (RunObjects::publish_steered(props, meta, row)) {
		laws[oid] = true;
		return;
	}
	const Variant law = props.get("move", Variant());
	const bool law_dict = law.get_type() == Variant::DICTIONARY;
	const bool flown = law_dict && !Dictionary(law).is_empty() && (!Dictionary(law).has("to") || marker_flight(law, props.get("vid", Variant()))) &&
			!bool(meta.get("placed", false));
	if (!laws.has(oid)) laws[oid] = flown && !sub(retail_record, "objects").has(oid);
	if (flown && bool(laws[oid])) {
		row["move"] = law;
		return;
	}
	laws[oid] = false;
	row.erase("move");
}

} // namespace

// retail_game.gd _object_rows_script (ServerGlue.object_rows) over the
// store's live objects, solo or alone in the room: no co-op; hidden HP
// (_hide_hp) in a room whose players all keep rows below 0
void RetailRunRoom::object_rows(Dictionary &out, const Dictionary &pools, bool solo, int64_t now_ms) {
	const bool hidden_mode = bool(retail_record.get("hidden_mode", false));
	const Dictionary objects = objects_store["objects"];
	const Dictionary metas = objects_store["meta"];
	{
		Dictionary laws = sub(retail_record, "client_laws");
		const Array keys = laws.keys();
		for (int64_t i = 0; i < keys.size(); ++i)
			if (!objects.has(keys[i])) laws.erase(keys[i]);
	}
	// the objects a hit-point rule touches this publication (a reused row
	// must not be one of them), looked up once
	Dictionary hp_rules;
	for (const char *table : { "own_credit", "rearm", "refusing", "floors", "ungated" }) hp_rules.merge(sub(retail_record, table), true);
	const Array oids = objects.keys();
	for (int64_t i = 0; i < oids.size(); ++i) {
		const Variant oid = I(oids[i]);
		const Dictionary props = objects[oids[i]];
		Dictionary meta = D(metas.get(oids[i], Dictionary()));
		// _hide_hp: a boss shown at the live placeholder, credited throughout
		const String vid = props.get("vid", "");
		const bool hide = hidden_mode && props.has("hitpoints") &&
				(hidden_hp_vid(vid) || (barricade_turret_vid(vid) && I(props.get("removetype", int64_t(1))) == 0));
		const bool refusing = !hide && bool(meta.get("refusing", false));
		// A steered zombie (zombie_interest.h) whose props and queued laws are
		// as for its last row (RunObjects' revision, bumped by every change
		// of its props), and that no hit-point rule of this room touches now:
		// that same row again, which Steering, the crowd and the diff then
		// pass by. Its place is the client's to run (its law), not the row's.
		// MEASURED 2026-11-30 (Temple mid, 1,300 zombies, 3 clients): rows
		// rebuilt each publication were 43 % of its 8.5 ms publication.
		const bool reusable = !hide && !refusing && meta.has("law_queue") && !meta.has("credited_at") && !pools.has(oid) && !hp_rules.has(oid);
		const int64_t revision = I(meta.get("rev", int64_t(0)));
		if (reusable) {
			const Array cached = A(meta.get("row_cache", Variant()));
			if (cached.size() == 2 && I(cached[0]) == revision) {
				out[oid] = cached[1];
				continue;
			}
		}
		// _refused: the server's own credit (credited_at, store meta, on the
		// clock publish() is given) that the encounter has not taken within
		// REFUSED_MS: the object's hit points go back to the encounter's
		if (!hide && !refusing && meta.has("credited_at") && meta.has("encounter_hp")) {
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
		if (hide) {
			hide_hp(retail_record, oid, row, meta.has("encounter_hp") && I(meta["encounter_hp"]) == 0);
			client_law(retail_record, oid, meta, props, row);
			row.erase("interactlabel");
			continue;
		}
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
		// Godot-only prompt text (WorldObject._interact)
		row.erase("interactlabel");
		// _object_rows_script: an interactable object is a press target
		RunRows::press_target(retail_record, I(oid), props);
		if (reusable && row.has("steered") && !sub(retail_record, "damage_pools").has(oid)) {
			Array cached;
			cached.push_back(revision);
			cached.push_back(row);
			meta["row_cache"] = cached;
		} else if (meta.has("row_cache")) {
			meta.erase("row_cache");
		}
	}
}

// RunRules.allows (WorldRunState.allows) for this room's links
bool RetailRunRoom::allows(const Dictionary &link) {
	return run->allows(link, room_role, cursor_role);
}

// FullRun._refresh_links (not the Graveyard's)
void RetailRunRoom::refresh_links() {
	Dictionary objects = objects_store["objects"];
	const Array fixtures = route_fixtures.keys();
	for (int64_t i = 0; i < fixtures.size(); ++i) {
		const Dictionary props = route_fixtures[fixtures[i]];
		const int64_t id = I(fixtures[i]);
		if (!objects.has(id)) RunObjects::create(objects_store, id, WorldRoomData::with_defaults(props.duplicate(true)));
		else if (bool(props.get("draw", true)) && !bool(Dictionary(objects[id]).get("draw", true))) {
			Dictionary values;
			values["draw"] = true;
			RunObjects::set_props(objects_store, id, values); // (object.set_props: no walk-in prompt to drop)
		}
	}
	const Dictionary links = D(room_recipe.get("links", Dictionary()));
	const Array keys = links.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const Dictionary link = links[keys[i]];
		const int64_t id = String(keys[i]).to_int();
		Dictionary values;
		values["interact"] = int64_t(allows(link) ? 1 : 0);
		if (walk_in(link)) values["interact"] = int64_t(0);
		// set_props re-dirties the object: only a change, or a recreated one
		const Variant current = objects.get(id, Variant());
		if (current.get_type() == Variant::DICTIONARY && link_values.get(id, Variant()) == Variant(values) &&
				UtilityFunctions::is_same(link_objects.get(id, Variant()), current))
			continue;
		link_values[id] = values;
		link_objects[id] = current;
		RunObjects::set_props(objects_store, id, values);
	}
}

// FullRun._mark_telepads_script
void RetailRunRoom::mark_telepads() {
	const Array pairs = A(D(room_recipe.get("mechanics", Dictionary())).get("telepad_pairs", Array()));
	const Dictionary objects = objects_store["objects"];
	for (int64_t i = 0; i < pairs.size(); ++i) {
		const int64_t anchor = I(D(pairs[i]).get("source", int64_t(0))) - 1;
		if (!objects.has(anchor)) continue;
		const Dictionary props = objects[anchor];
		if (I(props.get("interact", int64_t(0))) == 0) continue;
		const Variant description = props.get("interactdescription", Dictionary());
		if (description.get_type() == Variant::DICTIONARY && I(Dictionary(description).get("type", int64_t(0))) == 6) continue;
		Dictionary values;
		values["interactdescription"] = object({ { "type", int64_t(6) } });
		RunObjects::set_props(objects_store, anchor, values);
	}
}

// FullRun._reply_done_script (RunReply): the reply's bookkeeping
void RetailRunRoom::reply_done(const Dictionary &reply) {
	Dictionary instance = run->rooms[room_role];
	Dictionary flags = instance["flags"];
	flags.merge(D(reply.get("flags", Dictionary())), true);
	if (reply.has("sc_progress")) run->progress["sc"] = WorldRoomData::ints(reply["sc_progress"]);
	const Array beaten = A(reply.get("defeated", Array()));
	for (int64_t i = 0; i < beaten.size(); ++i) run->mark_defeated(beaten[i]);
	status = D(reply.get("status", Dictionary()));
	// _apply_refusing: server-only meta on the objects
	Dictionary now;
	const Array refusing = A(status.get("refusing", Array()));
	for (int64_t i = 0; i < refusing.size(); ++i) now[I(refusing[i])] = true;
	const Dictionary objects = objects_store["objects"];
	const Dictionary metas = objects_store["meta"];
	const Array was = refusing_ids.keys();
	for (int64_t i = 0; i < was.size(); ++i)
		if (objects.has(was[i]) && !now.has(was[i]) && metas.has(was[i])) {
			Dictionary meta = metas[was[i]];
			meta["refusing"] = false;
		}
	const Array held_now = now.keys();
	for (int64_t i = 0; i < held_now.size(); ++i)
		if (objects.has(held_now[i]) && metas.has(held_now[i])) {
			Dictionary meta = metas[held_now[i]];
			meta["refusing"] = true;
		}
	refusing_ids = now;
	room_phase = String(status.get("phase", "exploring"));
	if ((map == "eub_run" || map == "ub_run") && room_role == "boss" && room_phase == "death") early_win = true;
}

// FullRun._poll
void RetailRunRoom::poll() {
	const Array incoming = run->poll(room_role);
	for (int64_t i = 0; i < incoming.size(); ++i) {
		const Dictionary reply = incoming[i];
		if (!bool(reply.get("ok", false))) {
			has_failed = true;
			if (failure.empty()) failure = String(reply.get("error", "Native full run failed")).utf8().get_data();
			UtilityFunctions::print("STANDALONE_RUN_ROOM_ERROR ", retail_record.get("key", ""), " ", reply.get("error", ""));
			effects.append(object({ { "kind", "worldtitle" }, { "text", "Map runtime stopped. See the game log." } }));
			continue;
		}
		if (reply.has("objects") && (!is_initialized || cathedral)) {
			Dictionary replaced;
			if (forest && room_role == "mid") {
				const Array links = D(room_recipe.get("links", Dictionary())).keys();
				for (int64_t j = 0; j < links.size(); ++j) replaced[String(links[j]).to_int()] = true;
			}
			// RunDriver's plan of the reconcile, carried out as FullRun._apply_ops
			// does; a reply it leaves to the script, as ServerGlue's reconcile
			const Variant rows = reply["objects"];
			const Variant ops = rows.get_type() == Variant::ARRAY
					? RunDriver::snapshot_ops(rows, existing(), local_ids, replaced, objects_store["walk_in_doors"], static_ids, cathedral)
					: Variant();
			if (ops.get_type() == Variant::ARRAY) {
				apply_ops(ops, false);
			} else {
				++script_replies;
				RunObjects::apply_snapshot(objects_store, rows, local_ids, cathedral, replaced, static_ids);
			}
			is_initialized = true;
			mark_telepads();
		}
		// FullRun._native_event over the events, as RunDriver's ops; a list it
		// leaves to the script, as ServerGlue.dispatch_run_events. (Over the
		// store's objects as they are: event_ops_live gives event_ops' ops for
		// existing(), without copying every object for every reply.)
		const Variant ops = run_driver::event_ops_live(reply.get("events", Array()), local_ids, D(objects_store.get("objects", Dictionary())));
		if (ops.get_type() == Variant::ARRAY) {
			apply_ops(ops, true);
		} else {
			++script_replies;
			const Dictionary applied = RunObjects::apply_events(objects_store, reply.get("events", Array()), local_ids);
			const Array raw = A(applied.get("effects", Array()));
			effects.append_array(raw);
			// (FullRun._native_event's reading of each)
			for (int64_t j = 0; j < raw.size(); ++j) {
				const Dictionary e = raw[j];
				const String kind = e.get("kind", "");
				const int64_t id = I(e.get("id", e.get("objid", int64_t(0))));
				Array op;
				if (kind == "playsound") op = Array::make("sound", id, String(e.get("soundname", "")));
				else if (kind == "screenshake") op = Array::make("shake", I(e.get("magnitude", int64_t(0))), I(e.get("duration", int64_t(0))));
				else if (kind == "screenflash")
					op = Array::make("flash", I(e.get("start", int64_t(0))), I(e.get("hold", int64_t(0))), I(e.get("end", int64_t(0))),
							I(e.get("color", int64_t(0xffffffff))));
				else if (kind == "worldtitle")
					op = Array::make("title", String(e.get("text", e.get("title", ""))), double(e.get("x", 50.0)), double(e.get("y", 20.0)));
				else if (kind == "announcement") op = Array::make("announce", String(e.get("text", "")));
				else if (kind == "npc_say") op = Array::make("say", String(e.get("speaker", "")), String(e.get("text", "")));
				if (!op.is_empty()) message(op);
			}
			const Array fallen = A(applied.get("destroyed", Array()));
			for (int64_t j = 0; j < fallen.size(); ++j) {
				const Array entry = fallen[j];
				if (entry.size() < 2 || entry[1].get_type() != Variant::DICTIONARY) continue;
				// a vine the kernel itself took to 0 (its own kill, /kill)
				if (entry.size() > 2 && I(entry[2]) == 2 && String(Dictionary(entry[1]).get("vid", "")) == "lab.vcritspot") vine_chest(I(entry[0]), entry[1]);
				notes.append(object({ { "kind", "boss_fall" }, { "id", entry[0] }, { "props", entry[1] } }));
			}
		}
		const Array asked = A(reply.get("commands", Array()));
		commands.append_array(asked);
		for (int64_t j = 0; j < asked.size(); ++j)
			if (asked[j].get_type() == Variant::DICTIONARY) command(asked[j]);
		reply_done(reply);
		refresh_links();
		if ((run->completed() || early_win) && room_role == "boss" && !victory_announced) {
			victory_announced = true;
			room_phase = "done";
			// WorldHost.declare_victory -> Room._on_world_victory: a room with no
			// way home of its own gets an Eschaton portal where players arrive
			// (WorldRoom.spawn_point: the arrival's feet, set_arrival)
			Dictionary won = object({ { "kind", "victory" }, { "exit_id", exit_id() } });
			if (exit_id() < 0) {
				const Vector2 feet = run->destination_spawn(cursor_role, cursor_entry);
				won["portal_feet"] = Vector2(float(UtilityFunctions::roundi(double(feet.x) * 512)) / 512.0f, float(UtilityFunctions::roundi(double(feet.y) * 512)) / 512.0f);
			}
			notes.append(won);
		}
	}
}

// RunDriver's `existing`: the room's objects as the host holds them, in its
// order (each its own top-level copy: event_ops keeps it current as its ops
// would, and the ops themselves change the store)
Dictionary RetailRunRoom::existing() const {
	Dictionary out;
	const Dictionary objects = objects_store.get("objects", Dictionary());
	const Array ids = objects.keys();
	for (int64_t i = 0; i < ids.size(); ++i) out[ids[i]] = Dictionary(objects[ids[i]]).duplicate();
	return out;
}

// FullRun._apply_ops on the store: a snapshot's "set" on the object itself
// (WorldObject.set_props), an event's through the host (WorldHost.set_props);
// the ops that change no object are the room's effects
void RetailRunRoom::apply_ops(const Array &ops, bool through_host) {
	for (int64_t i = 0; i < ops.size(); ++i) {
		const Array op = ops[i];
		const String kind = op[0];
		if (kind == "clear") {
			RunObjects::clear_props(objects_store, I(op[1]), op[2]);
		} else if (kind == "set") {
			const Dictionary objects = objects_store["objects"];
			if (!through_host && objects.has(I(op[1]))) RunObjects::set_object_props(objects_store, I(op[1]), op[2]);
			else RunObjects::set_props(objects_store, I(op[1]), op[2]);
		} else if (kind == "create") {
			RunObjects::create(objects_store, I(op[1]), op[2]);
		} else if (kind == "destroy") {
			// a vine the kernel itself took to 0 (its own kill, /kill's strike)
			const int64_t reason = op.size() > 2 ? I(op[2]) : int64_t(1);
			const Dictionary objects = objects_store["objects"];
			if (reason == 2 && objects.has(I(op[1])) && String(Dictionary(objects[I(op[1])]).get("vid", "")) == "lab.vcritspot") vine_chest(I(op[1]), objects[I(op[1])]);
			RunObjects::destroy(objects_store, I(op[1]), reason); // WorldObject.REASON_INTERNAL by default
		} else if (kind == "friendly") {
			// (FullRun._friendly_environment: the Graveyard's only)
		} else if (kind == "boss_fall") {
			// _note_boss_fall: the fallen object, for the room's chest spot
			const Dictionary objects = objects_store["objects"];
			if (objects.has(I(op[1])))
				notes.append(object({ { "kind", "boss_fall" }, { "id", I(op[1]) }, { "props", Dictionary(objects[I(op[1])]).duplicate(true) } }));
		} else if (kind == "move") {
			RunObjects::move_to_mp(objects_store, I(op[1]), double(op[2]), double(op[3]), I(op[4]));
		} else {
			effects.append(op);
			message(op);
		}
	}
}

// What the retail server sends for an effect (retail_game.gd's WorldHost and
// FullRun sinks): a shake, flash or title at once to the room's players
// (_host_shake, _host_flash, _host_title), a notice to the run's
// (_run_announcement, _announce_to), an NPC line to the room's
// (_mission_speech); a sound waits for the next publication (_host_sound,
// flushed by sound_update). A damage number is Godot's own drawing.
void RetailRunRoom::message(const Array &op) {
	const String kind = op[0];
	auto general = [](const char *name, const Dictionary &value) {
		Dictionary update;
		update[name] = value;
		Array updates;
		updates.append(update);
		return object({ { "worldupdate", object({ { "worldid", int64_t(1) }, { "generalupdates", updates } }) } });
	};
	if (kind == "sound") {
		const String name = op[2];
		if (name.is_empty()) return;
		const Dictionary objects = objects_store["objects"];
		const int64_t id = I(op[1]);
		const bool known = id > 0 && objects.has(id);
		Vector2 at;
		if (known) {
			const Dictionary p = objects[id];
			const Vector2 position = Vector2(float(I(p.get("xmp", int64_t(0)))) / 512.0f, float(I(p.get("ymp", int64_t(0)))) / 512.0f);
			const Vector2 size = Vector2(float(I(p.get("wmp", int64_t(0)))) / 512.0f, float(I(p.get("hmp", int64_t(0)))) / 512.0f);
			at = position + size * 0.5f;
		}
		Array queued;
		queued.append(id);
		queued.append(name);
		queued.append(at);
		queued.append(known);
		if (retail_record.get("host_sounds", Variant()).get_type() != Variant::ARRAY) retail_record["host_sounds"] = Array();
		Array list = retail_record["host_sounds"];
		list.append(queued);
	} else if (kind == "shake") {
		Dictionary shake = object({ { "magnitude", I(op[1]) } });
		if (I(op[2]) > 0) shake["duration"] = I(op[2]);
		messages.append(object({ { "scope", "room" }, { "delta", general("screenshake", shake) } }));
	} else if (kind == "flash") {
		messages.append(object({ { "scope", "room" },
				{ "delta", general("screenflash", object({ { "start", I(op[1]) }, { "hold", I(op[2]) }, { "end", I(op[3]) }, { "color", I(op[4]) } })) } }));
	} else if (kind == "title") {
		const String text = op[1];
		if (text.is_empty()) return;
		messages.append(object({ { "scope", "room" }, { "delta", general("worldtitle", object({ { "title", text },
																						{ "x", int64_t(UtilityFunctions::roundi(double(op[2]))) },
																						{ "y", int64_t(UtilityFunctions::roundi(double(op[3]))) } })) } }));
	} else if (kind == "announce") {
		// FullRun._announce: the live words (live_announcement), then the run's players
		String text = op[1];
		if (text.begins_with("Gen") && text.ends_with(" Offline")) {
			const String number = text.substr(3, text.length() - 3 - 8);
			bool digits = !number.is_empty();
			for (int64_t i = 0; i < number.length(); ++i) digits = digits && number[i] >= '0' && number[i] <= '9';
			if (digits) text = "Generator #" + number + " Offline: Firing Sequence Delayed 2 Minutes";
		}
		if (text.is_empty()) return;
		messages.append(object({ { "scope", "run" }, { "chat", object({ { "message", text }, { "chattype", int64_t(5) } }) } })); // CHAT_ZONEANNOUNCE
		if (text == "Firing Sequence Cancelled")
			messages.append(object({ { "scope", "run" }, { "chat", object({ { "username", "<Unknown>" },
																 { "message", "You have made a mistake interfering here. Now you will face me." },
																 { "chattype", int64_t(2) } }) } })); // CHAT_ENEMY, SC_COLLAPSE_*
	} else if (kind == "say") {
		const String text = op[2];
		if (text.is_empty()) return;
		messages.append(object({ { "scope", "room" }, { "chat", object({ { "username", op[1] }, { "message", text }, { "chattype", int64_t(2) } }) } }));
	}
}

// retail_game.gd _flush_host_sounds, after a publication: each sound once,
// on its object when that is published, else where its object was, else
// unplaced; {} for none
Dictionary RetailRunRoom::sound_update(const Dictionary &objects) {
	const Array queued = A(retail_record.get("host_sounds", Array()));
	if (queued.is_empty()) return Dictionary();
	retail_record["host_sounds"] = Array();
	Dictionary seen;
	Array on_objects, placed;
	for (int64_t i = 0; i < queued.size(); ++i) {
		const Array row = queued[i];
		const String sound = row[1];
		// (the 100 ms rule reads sounds_sent, which only the Godot-driven
		// rooms' _room_sound writes)
		if (seen.has(sound)) continue;
		seen[sound] = true;
		if (I(row[0]) > 0 && objects.has(I(row[0]))) {
			on_objects.append(object({ { "objid", I(row[0]) }, { "playsound", object({ { "soundname", sound } }) } }));
		} else if (bool(row[3])) {
			const Vector2 at = row[2];
			placed.append(object({ { "playsound", object({ { "soundname", sound }, { "wx", int64_t(UtilityFunctions::roundi(double(at.x * 2.0f))) },
															 { "wy", int64_t(UtilityFunctions::roundi(double(at.y * 2.0f))) } }) } }));
		} else {
			placed.append(object({ { "playsound", object({ { "soundname", sound } }) } }));
		}
	}
	if (on_objects.is_empty() && placed.is_empty()) return Dictionary();
	Dictionary update = object({ { "worldid", int64_t(1) } });
	if (!on_objects.is_empty()) update["objectupdates"] = on_objects;
	if (!placed.is_empty()) update["generalupdates"] = placed;
	return object({ { "worldupdate", update } });
}

Array RetailRunRoom::take_messages() {
	Array out = messages;
	messages = Array();
	return out;
}

Dictionary RetailRunRoom::player_row(int64_t objid, const String &name, const Dictionary &state) {
	// retail_player.gd update_native: its box from the client's report
	const Vector2 size = Vector2(float(double(state.get("wmp_", int64_t(7680)))), float(double(state.get("hmp_", int64_t(17920))))) / 512.0;
	const Vector2 feet = Vector2(float(double(state.get("xmp_", int64_t(0)))), float(double(state.get("ymp_", int64_t(0))))) / 512.0 +
			Vector2(size.x * 0.5f, size.y);
	const int64_t facing_in = I(state.get("facing_", int64_t(0)));
	// full_run.gd _players
	return object({ { "objid", objid }, { "worldid", int64_t(2) }, { "name", name },
			{ "xmp", int64_t(UtilityFunctions::roundi(double((feet.x - size.x * 0.5f) * 512.0f))) },
			{ "ymp", int64_t(UtilityFunctions::roundi(double((feet.y - size.y) * 512.0f))) },
			{ "wmp", int64_t(UtilityFunctions::roundi(double(size.x * 512.0f))) }, { "hmp", int64_t(UtilityFunctions::roundi(double(size.y * 512.0f))) },
			{ "facing", int64_t(facing_in > 90 && facing_in < 270 ? 180 : 0) }, { "hp", I(state.get("hitpoints_", int64_t(150))) },
			{ "maxhp", I(state.get("maxhitpoints_", int64_t(150))) }, { "alive", true } });
}

// FullRun.step (the kernel's rooms), then the objects' own step
void RetailRunRoom::frame(const Array &players, double dt) {
	RunObjects::begin_frame(objects_store);
	last_players = players;
	clock_ms += dt * 1000.0;
	poll();
	if (!has_failed && is_initialized) {
		waiting_time += dt;
		// RunDriver: the send rule (one kernel per room, answered at once:
		// never a step in flight) and the step command
		const Array rule = RunDriver::step_send(waiting_time, step_interval, 0);
		if (bool(rule[0])) {
			// FullRun._step_command: a Graveyard run's progress
			Variant progress;
			if (graveyard)
				progress = object({ { "activated", run->activated.duplicate() }, { "mid_defeated", bool(run->progress.get("mid_defeated", false)) } });
			// (players_for_controller: only the players enemies may target,
			// never a Spark; room_targets.hpp)
			send(RunDriver::step_command(room_role, waiting_time, targetable_rows(players), feedback, interactions, progress));
			waiting_time = double(rule[1]);
			feedback.clear();
			interactions.clear();
		}
	}
	// the step a room is won its doors re-arm: whoever stands in one steps
	// out and back in to go (after the room's chest is offered)
	if (!won_rearmed && run->defeated.has(room_role)) {
		won_rearmed = true;
		armed.clear();
	}
	check_boundaries(players);
	RunObjects::step(objects_store, dt * 1000.0);
	// the Graveyard's fight, a child of the room (after its objects)
	if (egy) egy_frame(players, dt);
}

// FullRun._check_boundaries: a walk-in door's trigger, once a player who was
// out of it comes into it (PlayerHurt.box: the player's own box)
void RetailRunRoom::check_boundaries(const Array &players) {
	if (boss_warp_pending) return;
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

// FullRun._travel (RunHandlers.travel_plan): a link's trip, for the hub to
// make -- into another room of the run (WorldRunState.move moved the run's
// cursor), out of the run, or into another mission's room
void RetailRunRoom::travel(const Dictionary &link, int64_t player_objid) {
	if (!allows(link)) return;
	const String target = link.get("destination", "");
	if (D(run->run_plan.get("rooms", Dictionary())).has(target)) {
		const Dictionary to = run->move(link, room_role, cursor_role, cursor_entry);
		if (to.is_empty()) return;
		notes.append(object({ { "kind", "travel" }, { "player", player_objid }, { "destination", run->address(to["role"], to["entry"]) },
				{ "role", to["role"] }, { "entry", to["entry"] }, { "link", link } }));
	} else if (target == "home" || target == "lobby" || target == "eschaton") {
		notes.append(object({ { "kind", "leave" }, { "player", player_objid }, { "link", link } }));
	} else if (String(link.get("mission", "")) == target && !target.is_empty()) {
		// (a way out of the run into another mission's room: eub_run's wave
		// telepad; the server keeps the run's instance)
		notes.append(object({ { "kind", "travel" }, { "player", player_objid }, { "destination", target }, { "mission", true }, { "link", link } }));
	}
}

// FullRun._exit_id_script (the kernel's rooms): the room's own way out of the
// run -- its external link, a boss room's recorded lobbyportal -- or -2
int64_t RetailRunRoom::exit_id() const {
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

ChestRoomView RetailRunRoom::chest_view() const {
	ChestRoomView view;
	view.status = status;
	view.defeated = run && run->defeated_roles().has(room_role);
	view.early_win = early_win;
	view.bounds = map_rect;
	// the room's own way home (exit_id: a boss room's lobbyportal), its feet
	const int64_t exit = exit_id();
	const Dictionary objects = objects_store.get("objects", Dictionary());
	if (exit >= 0 && objects.has(exit)) {
		const Dictionary p = objects[exit];
		const double x = double(I(p.get("xmp", int64_t(0)))) / 512.0, y = double(I(p.get("ymp", int64_t(0)))) / 512.0;
		const double w = double(I(p.get("wmp", int64_t(0)))) / 512.0, h = double(I(p.get("hmp", int64_t(0)))) / 512.0;
		view.portal_feet = Vector2(real_t(x + w * 0.5), real_t(y + h));
	}
	return view;
}

Array RetailRunRoom::trip_of(int64_t link_id, int64_t player_objid) {
	const Dictionary link = D(D(room_recipe.get("links", Dictionary())).get(String::num_int64(link_id), Dictionary()));
	if (link.is_empty()) return Array();
	const String role_before = cursor_role, entry_before = cursor_entry;
	const int64_t before = notes.size();
	travel(link, player_objid);
	Array out = notes.slice(before);
	while (notes.size() > before) notes.remove_at(notes.size() - 1);
	cursor_role = role_before;
	cursor_entry = entry_before;
	return out;
}

// FullRun._command / ServerGlue.dispatch_run_command: what the kernel asks
// of the room's host and players
void RetailRunRoom::command(const Dictionary &asked) {
	const String kind = asked.get("kind", "");
	// FullRun._command: a Graveyard room's mini-Seeker (full_run_egy.gd
	// native_actor), to the fight's minis where a host has them
	if (kind == "egy_actor") {
		if (egy && egy->minis != nullptr) egy->minis->native_actor(asked, egy->clock);
		return;
	}
	if (kind == "sc_boss_warp") {
		// FullRun._warp_to_boss: every player in the room takes the server's
		// own trip to the boss room; the doors wait until they arrive
		if (room_role == "boss" || boss_warp_pending || last_players.is_empty()) return;
		boss_warp_pending = true;
		for (int64_t i = 0; i < last_players.size(); ++i) {
			const Dictionary row = last_players[i];
			notes.append(object({ { "kind", "travel" }, { "player", row.get("objid", int64_t(0)) }, { "destination", run->address("boss", "default") },
					{ "role", "boss" }, { "entry", "default" }, { "warp", true } }));
		}
	} else if (kind == "patriarch_platform") {
		const int64_t id = I(asked.get("id", int64_t(0)));
		const Dictionary objects = objects_store["objects"];
		if (!objects.has(id)) return;
		Dictionary values;
		values["terraintype"] = int64_t(bool(asked.get("open", false)) ? 0 : 1);
		RunObjects::set_object_props(objects_store, id, values);
		// pass_for: the player it calls falls through (retail_game.gd
		// _personal_pass: that client alone is sent terraintype 0)
		Array listed;
		if (asked.get("player", Variant()).get_type() != Variant::NIL) {
			const int64_t called = I(asked["player"]);
			for (int64_t i = 0; i < last_players.size(); ++i)
				if (I(Dictionary(last_players[i]).get("objid", int64_t(0))) == called) listed.append(called);
		}
		personal_pass(id, listed);
	} else if (kind == "teleport") {
		// the player moved by the encounter: the retail server moves its
		// stand-in and sends nothing (MissionAdapter.teleport_sink is
		// retail_game.gd _teleport_native only with BARSTEAK_NATIVE_TELEPORT=1:
		// a CreatePlayer at the point)
		notes.append(object({ { "kind", "teleport" }, { "player", asked.get("player", int64_t(0)) }, { "point", asked.get("point", Array()) } }));
	}
	// (egy_actor: the Graveyard's AI, a room this class does not host)
}

// retail_game.gd _personal_pass_script: each player of the room whose
// terraintype for object `oid` is not the room's (the listed: 0) is sent its own
constexpr int64_t PROP_TERRAINTYPE = 24;
void RetailRunRoom::personal_pass(int64_t oid, const Array &listed) {
	const Dictionary objects = objects_store["objects"];
	const int64_t shared = I(Dictionary(objects[oid]).get("terraintype", int64_t(0)));
	Dictionary all_sent = sub(retail_record, "personal_pass");
	Dictionary sent = D(all_sent.get(oid, Dictionary()));
	Dictionary next;
	for (int64_t i = 0; i < last_players.size(); ++i) {
		const int64_t id = I(Dictionary(last_players[i]).get("objid", int64_t(0)));
		const int64_t want = listed.has(id) ? 0 : shared;
		const int64_t had = I(sent.get(id, shared));
		if (want != had) {
			Array updates;
			updates.append(object({ { "objid", oid }, { "modifyprops", object({ { "property", PROP_TERRAINTYPE }, { "intval", want } }) } }));
			messages.append(object({ { "scope", "player" }, { "player", id },
					{ "delta", object({ { "worldupdate", object({ { "worldid", int64_t(1) }, { "objectupdates", updates } }) } }) } }));
		}
		if (want != shared) next[id] = want;
	}
	if (next.is_empty()) all_sent.erase(oid);
	else all_sent[oid] = next;
	retail_record["personal_pass"] = all_sent;
}

// FullRun.player_arrived: a returning player must leave the doors it was in first
void RetailRunRoom::arrived(int64_t player_objid) {
	boss_warp_pending = false;
	const String suffix = ":" + String::num_int64(player_objid);
	const Array keys = armed.keys();
	for (int64_t i = 0; i < keys.size(); ++i)
		if (String(keys[i]).ends_with(suffix)) armed.erase(keys[i]);
}

bool RetailRunRoom::sc_boss_fight() const {
	return (map == "sc_run" || map == "esc_run") && room_role == "boss" && initialized() && !failed();
}

void RetailRunRoom::admin_skip(const String &target) {
	feedback.append(object({ { "kind", "admin_skip" }, { "ownerid", int64_t(1) }, { "target", target } }));
}

void RetailRunRoom::damage(int64_t id, int64_t dealt, int64_t player_objid) {
	// a hit on the Graveyard fight's hurtbox (retail_game.gd _credit_hit's
	// Godot receiver: take_damage(fresh, false, 100), its kill latency, the
	// frame it was hit for its art's flash)
	if (egy && id >= 3500000 && id < 4000000) {
		auto latency = egy_kill_latency.find(player_objid);
		egy_hit(id, dealt, latency != egy_kill_latency.end() ? latency->second : -1.0);
		return;
	}
	// FullRun.on_damage: a mini-Seeker's own, then the kernel's row as ever
	if (egy && egy->minis != nullptr) egy->minis->on_damage(id, dealt);
	feedback.append(object({ { "kind", "damage" }, { "ownerid", int64_t(1) }, { "victim", id }, { "objid", id }, { "value", dealt },
			{ "player_id", [&] {
				Array pair;
				pair.append(int64_t(2));
				pair.append(player_objid);
				return pair;
			}() } }));
}

void RetailRunRoom::destroyed(int64_t id, int64_t reason) {
	// the fight's own hurtboxes are no kernel objects: a Godot receiver
	// takes its hits (take_damage) and dies by them, so the play loop's
	// destroyed for one (a world object's removal) is nothing more
	if (egy && id >= 3500000 && id < 4000000) return;
	// FullRun.on_native_destroy: a mini-Seeker's own first
	if (egy && egy->minis != nullptr) egy->minis->on_destroy(id, reason);
	if (reason == 2) {
		const Dictionary objects = objects_store["objects"];
		if (objects.has(id) && String(Dictionary(objects[id]).get("vid", "")) == "lab.vcritspot") vine_chest(id, objects[id]);
	}
	RunObjects::destroy(objects_store, id, reason);
	feedback.append(object({ { "kind", "destroy" }, { "ownerid", int64_t(1) }, { "victim", id }, { "objid", id }, { "reason", reason } }));
}

// The Temple's vine leaves a chest of trash loot where it dies.
// MEASURED (the one recorded vine death, ~/Downloads/SBPE-Mac-Windows-Parity/
// etl_captures 20261104-155256 visit 3, vine 23): one 3-item CreateLoot (a
// client Chest) at the crit spot's centre 0.26 s before it went: a T4 Blast
// with one modifier, a Reinforced Hyrst with one modifier, a Health Boost 1.
// USER-REPORTED 2026-11-30 (via the main session): "it also drops a chest with
// some trash loot when it dies. Like a stock regular item in tl and a regular
// item with one modifier in etl, or some ec." So (INFERRED from one death and
// the user's words): ETL two standard pieces of the map's mid-chest pool with
// one modifier each, TL one stock piece (no modifiers), and a health pack, an
// ammo pack or an EC piece; each player is offered it as every mini chest.
void RetailRunRoom::vine_chest(int64_t id, const Dictionary &props) {
	const String base = map.get_slice("@", 0);
	if ((base != "etl_run" && base != "tl_run") || vine_chests.count(id)) return;
	vine_chests.insert(id);
	Dictionary rules = standalone::RunChests::chest_rules(base, false).duplicate();
	if (!Array(rules.get("standard_pool", Array())).size()) return;
	const bool elite = base == "etl_run";
	rules["modifier_cap"] = int64_t(elite ? 1 : 0);
	rules["prototype"] = false;
	rules["extra_shell_gear"] = false;
	Ref<RandomNumberGenerator> rng;
	rng.instantiate();
	rng->set_seed(uint64_t(run_seed ^ id ^ int64_t(0x71E)));
	Array contents;
	for (int64_t i = 0; i < (elite ? 2 : 1); ++i) ChestRolls::add_standard(contents, rng, rules);
	const Dictionary tables = standalone::RunChests::shared("roll_tables");
	const Array ec = Dictionary(tables.get("ec", Dictionary())).keys();
	const int64_t pick = rng->randi_range(0, ec.is_empty() ? 1 : 2);
	const String supply = pick == 0 ? String("health") : pick == 1 ? String("ammo") : String(ec[rng->randi_range(0, ec.size() - 1)]);
	contents.append(KillDrops::pickup_spec(supply, int64_t(rules.get("loot_tier", int64_t(1))), tables));
	const double x = double(props.get("xmp", 0)) / 512.0, y = double(props.get("ymp", 0)) / 512.0;
	const double w = double(props.get("wmp", 0)) / 512.0, h = double(props.get("hmp", 0)) / 512.0;
	notes.append(object({ { "kind", "mini_chest" }, { "feet", Vector2(real_t(x + w * 0.5), real_t(y + h)) }, { "contents", contents } }));
	UtilityFunctions::print("RETAIL_VINE_CHEST ", map, " vine=", id, " items=", contents.size());
}

// FullRun._on_interact_script (the kernel's rooms)
void RetailRunRoom::interact(int64_t id, int64_t player_objid) {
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
	// a Graveyard switch (recipe.switches): its colour activated, the links
	// refreshed (FullRun._on_interact_script, WorldRunState.activate)
	if (graveyard) {
		const String colour = D(room_recipe.get("switches", Dictionary())).get(String::num_int64(id), "");
		if (!colour.is_empty() && run->activate(colour)) {
			refresh_links();
			return;
		}
	}
	interactions.append(object({ { "id", id }, { "player", player_objid } }));
}

Array RetailRunRoom::take_effects() {
	Array out = effects;
	effects = Array();
	return out;
}

Array RetailRunRoom::take_commands() {
	Array out = commands;
	commands = Array();
	return out;
}

Array RetailRunRoom::take_notes() {
	Array out = notes;
	notes = Array();
	return out;
}

Dictionary RetailRunRoom::take_removed_reasons() {
	Dictionary reasons = objects_store.get("removed_reasons", Dictionary());
	Dictionary out = reasons.duplicate();
	reasons.clear();
	return out;
}

} // namespace standalone

// ---------------------------------------------------------------- the Graveyard's fight
namespace standalone {

// Lane W module G4: a Graveyard room's fight (FullRun.begin's FullRunEgy,
// full_run_egy.gd's _physics_process each frame after the room's objects).
// See native/src/egy_room.h.

namespace {

// What full_run_egy.gd asks of its WorldHost, over the room's object store
class EgyHost : public ::egymob::RoomHost {
public:
	Dictionary store;
	explicit EgyHost(const Dictionary &p_store) :
			store(p_store) {}
	bool object_exists(int64_t id) override { return Dictionary(store["objects"]).has(id); }
	bool terrain_overlaps(const Rect2 &rect, bool solid_only) override {
		return !RunObjects::terrain_overlaps(store, rect, solid_only).is_empty();
	}
	void create_object(int64_t id, const Dictionary &props) override { RunObjects::create(store, id, props); }
	// WorldHost.anim: the live object's play_anim (its animprops)
	void anim_object(int64_t id, int64_t anim, int64_t ms) override {
		if (!object_exists(id)) return;
		Dictionary clip;
		clip["animid"] = anim;
		clip["time"] = ms > 1 ? ms : int64_t(1);
		clip["pos"] = int64_t(0);
		clip["loop"] = false;
		Dictionary values;
		values["animprops"] = clip;
		RunObjects::set_props(store, id, values);
	}
	int64_t wall_count() override {
		const Dictionary objects = store["objects"];
		const Array keys = objects.keys();
		int64_t count = 0;
		for (int64_t i = 0; i < keys.size(); ++i)
			if (String(Dictionary(objects[keys[i]]).get("vid", "")) == "hulk.wallsegment") ++count;
		return count;
	}
};

} // namespace

bool RetailRunRoom::graveyard_ready() { return ::egymob::loaded(); }

int64_t RetailRunRoom::egy_seed = -1;
int64_t RetailRunRoom::ticks_per_second = 60;

// FullRun.begin (FullRunEgy: normal for gy_run, world_bounds the room's
// player bounds) and FullRunEgy._ready / populate
void RetailRunRoom::egy_begin(const Dictionary &parts) {
	egy = std::make_unique<::egymob::Room>();
	egy_host = std::make_unique<EgyHost>(objects_store);
	egy->host = egy_host.get();
	const String base = map.get_slice("@", 0);
	egy->setup(I(room_recipe.get("source_seed", int64_t(0))), base == "gy_run", map_rect);
	egy->seed_initial = egy_seed;
	egy->set_static(parts.get("solid_rects", Array()), parts.get("ledge_rects", Array()));
	const Dictionary manifest = run->descriptor();
	egy->egy_policy = Dictionary(manifest.get("egy_policy", Dictionary()));
	egy->wall_template = Dictionary(Dictionary(manifest.get("dynamic_templates", Dictionary())).get("hulk.wallsegment", Dictionary()));
	// the room's terrain objects as they stand (their bodies made at once)
	egy_terrain.clear();
	const Dictionary objects = objects_store["objects"];
	const Array keys = objects.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const int64_t id = I(keys[i]);
		const Dictionary props = objects[keys[i]];
		const int64_t terrain = I(props.get("terraintype", int64_t(0)));
		if (terrain != 1 && terrain != 2) continue;
		egy->sync_terrain(id, props, true);
		egy_terrain.push_back(id);
	}
	egy->populate(Dictionary(room_recipe.get("world", Dictionary())).get("objects", Array()));
	// full_run_egy.gd _ready's mini_ai (lane MB's egymini, on lane MA's HulkController)
#ifdef BARSTEAK_EGY_MINIS
	{
		std::string minis_error;
		auto minis = egymini::make_egy_minis(I(room_recipe.get("source_seed", int64_t(0))), map_rect,
				Dictionary(room_recipe.get("world", Dictionary())).get("objects", Array()), objects_store, &minis_error);
		if (minis) {
			egy->minis = minis.get();
			egy_minis = std::move(minis);
		} else {
			UtilityFunctions::print("STANDALONE_RUN_ROOM egy minis unavailable: ", String::bs_from_utf8(minis_error));
		}
	}
#endif
}

// full_run_egy.gd _physics_process (minis aside), then the space's step
void RetailRunRoom::egy_frame(const Array &players, double dt) {
	// the last frame's process half: every BpbSprite's clock (BpbSpriteClock)
	// ticks after retail_game.gd's _process has published the room
	if (egy_ticks) {
		for (const ::egymob::Room::Actor &a : egy->actors) {
			if (a.mob != nullptr && !a.mob->freed) a.mob->art.process(egy_tick_dt);
			if (a.drone != nullptr && !a.drone->freed) a.drone->art.process(egy_tick_dt);
		}
		for (const auto &s : egy->shots) {
			if (!s->freed && s->has_art) s->art.process(egy_tick_dt);
			if (!s->freed) s->after_process();
		}
	}
	egy_ticks = true;
	egy_tick_dt = dt;
	// Engine.get_process_frames (60 fps) for the hit receivers, whatever the
	// world tick (EgyBossRoom::frame: one flash a hit)
	egy_frames += fullrun::step60::count(dt);
	// the terrain objects' bodies where the store has them now (taken at
	// the space's step, as an AnimatableBody2D's new place)
	const Dictionary objects = objects_store["objects"];
	std::vector<int64_t> now;
	const Array keys = objects.keys();
	for (int64_t i = 0; i < keys.size(); ++i) {
		const int64_t id = I(keys[i]);
		const Dictionary props = objects[keys[i]];
		const int64_t terrain = I(props.get("terraintype", int64_t(0)));
		if (terrain != 1 && terrain != 2) continue;
		egy->sync_terrain(id, props, true);
		now.push_back(id);
	}
	for (int64_t id : egy_terrain)
		if (std::find(now.begin(), now.end(), id) == now.end()) egy->sync_terrain(id, Dictionary(), false);
	egy_terrain = now;
	// the room's players as EgyFight sees them (retail players)
	std::vector<::egymob::PlayerView> views;
	for (int64_t i = 0; i < players.size(); ++i) {
		const Dictionary row = players[i];
		::egymob::PlayerView v;
		v.id = I(row.get("objid", int64_t(0)));
		v.size = Vector2(float(double(row.get("wmp", 7680))), float(double(row.get("hmp", 17920)))) / 512.0f;
		if (row.has("feet")) v.feet = row["feet"];
		else v.feet = Vector2(float(double(row.get("xmp", 0))), float(double(row.get("ymp", 0)))) / 512.0f + Vector2(v.size.x * 0.5f, v.size.y);
		v.targetable = bool(row.get("alive", true)) && I(row.get("hp", int64_t(1))) > 0 && bool(row.get("targetable", true));
		// MEASURED (remote_player.gd, retail_player.gd): a retail player never
		// sets `flags`, so RemotePlayer.is_airborne (no F_GROUNDED) is always
		// true for an original client
		v.airborne = bool(row.get("airborne", true));
		v.view_s = double(row.get("view_s", -1.0));
		views.push_back(v);
	}
	egy->step(dt, views);
	// the physics server's step: kinematic bodies take their places, the
	// mobs' bodies theirs
	egy->space.step(real_t(dt));
	for (const auto &m : egy->mob_store) m->body.synced();
	egy->end_frame();
#ifdef BARSTEAK_EGY_MINIS
	// the minis' sounds (as the kernel's) and drop-supply notes
	if (egy_minis) {
		auto *minis = static_cast<egymini::EgyMinisHost *>(egy_minis.get());
		apply_ops(minis->take_effects(), true);
		notes.append_array(minis->take_notes());
	}
#endif
	// full_run_egy.gd enemy_died's kernel feedback
	for (int64_t i = 0; i < egy->feedback.size(); ++i) feedback.append(egy->feedback[i]);
	egy->feedback.clear();
	// EgyFight._maybe_drop's pickups: the retail server's loot (a note for
	// the play loop: spec, feet, killer)
	for (int64_t i = 0; i < egy->drops.size(); ++i) {
		Dictionary note = Dictionary(egy->drops[i]).duplicate();
		note["kind"] = "egy_drop";
		notes.append(note);
	}
	egy->drops.clear();
}

// ---- G5: the fight's rows (retail_game.gd _capture_children over FullRunEgy)

namespace {

const int64_t HURTBOX_BASE = 3500000;
const double HURT_BOX_REACH = 480.0;

// Transform2D.xform(Rect2) for a translation: position, then expand_to the
// far corners (float), as the engine does
Rect2 xform_rect(const Vector2 &origin, const Rect2 &r) {
	const Vector2 pos = r.position + origin;
	Rect2 out(pos, Vector2());
	const Vector2 x(r.size.x, 0.0f), y(0.0f, r.size.y);
	out.expand_to(pos + x);
	out.expand_to(pos + y);
	out.expand_to(pos + x + y);
	return out;
}

// server_glue_rows.cpp unechoed / receiver_max_hp (retail_game.gd _unechoed,
// _receiver_max_hp)
Dictionary sub_of(Dictionary record, const char *name) {
	if (!record.has(name)) record[name] = Dictionary();
	return record[name];
}

int64_t egy_unechoed(Dictionary record, const Variant &oid, int64_t hp) {
	Dictionary own = sub_of(record, "own_credit");
	int64_t value = hp;
	if (own.has(oid)) {
		const Array entry = own[oid];
		if (hp != int64_t(entry[1])) {
			own.erase(oid);
			if (hp > int64_t(entry[1])) sub_of(record, "rearm")[oid] = true;
		} else {
			value = hp + int64_t(entry[0]);
		}
	}
	Dictionary r = sub_of(record, "rearm");
	if (r.has(oid)) {
		r.erase(oid);
		const Dictionary objects = sub_of(record, "objects");
		const Dictionary last = objects.get(oid, Dictionary());
		if (value == int64_t(last.get("hitpoints", value - 1))) value += 1;
	}
	return value;
}

int64_t egy_max_hp(Dictionary record, const Variant &oid, int64_t hp) {
	Dictionary revisions = sub_of(record, "receiver_revisions");
	Dictionary entry = revisions.get(oid, Dictionary());
	if (!revisions.has(oid)) {
		entry["max"] = hp;
		entry["last"] = hp;
		entry["revision"] = int64_t(0);
	}
	if (hp > int64_t(entry["last"])) {
		entry["revision"] = int64_t(entry["revision"]) + 1;
		entry["max"] = hp;
	}
	entry["max"] = MAX(int64_t(entry["max"]), hp);
	entry["last"] = hp;
	revisions[oid] = entry;
	return int64_t(entry["max"]) + int64_t(entry["revision"]);
}

} // namespace

// NetCapture.Ids.of
int64_t RetailRunRoom::egy_of(const std::string &key) {
	auto it = egy_small.find(key);
	int64_t small;
	if (it == egy_small.end()) {
		small = egy_next++;
		egy_small[key] = small;
	} else {
		small = it->second;
	}
	egy_seen.insert(key);
	return small;
}

void RetailRunRoom::egy_rows(Dictionary &out) {
	::egymob::Room &room = *egy;
	egy_views = Dictionary();
	Dictionary bodies = sub_of(retail_record, "bodies");
	Dictionary receivers = sub_of(retail_record, "receivers");
	Dictionary slow = sub_of(retail_record, "slow_deaths");
	// retail_game.gd _objects: record.hurt_feet, the room's players' feet
	Array feet;
	for (int64_t i = 0; i < last_players.size(); ++i) {
		const Dictionary row = last_players[i];
		if (row.has("feet")) {
			feet.append(row["feet"]);
		} else {
			const Vector2 size = Vector2(float(double(row.get("wmp", 7680))), float(double(row.get("hmp", 17920)))) / 512.0f;
			feet.append(Vector2(float(double(row.get("xmp", 0))), float(double(row.get("ymp", 0)))) / 512.0f + Vector2(size.x * 0.5f, size.y));
		}
	}
	if (egy_arriving) {
		bool known = false;
		for (int64_t i = 0; i < feet.size(); ++i) known = known || Vector2(feet[i]) == egy_arrival;
		if (feet.is_empty() || !known) feet.append(egy_arrival);
	}
	retail_record["hurt_feet"] = feet;
	Dictionary ctx;
	ctx["attack"] = false;
	ctx["old_form"] = false;
	ctx["shot_z"] = int64_t(-29); // SHOT_ART_Z
	ctx["hat_z"] = int64_t(-1); // HAT_STOCK_Z
	Dictionary attack_ctx = ctx.duplicate();
	attack_ctx["attack"] = true;
	auto receiver_row = [&](const std::string &key, int64_t small, int64_t hp, const Rect2 &box, bool mortal, int64_t armor,
								const String &prefix, int64_t death_delay) {
		if (hp < 0) return;
		if (hp == 0) return; // (no readout_text: no overflow)
		if (!box.has_area()) return;
		const int64_t oid = HURTBOX_BASE + small;
		Dictionary row;
		row["xmp"] = int64_t(UtilityFunctions::roundi(double(box.position.x) * 512));
		row["ymp"] = int64_t(UtilityFunctions::roundi(double(box.position.y) * 512));
		row["wmp"] = int64_t(UtilityFunctions::roundi(double(box.size.x) * 512));
		row["hmp"] = int64_t(UtilityFunctions::roundi(double(box.size.y) * 512));
		row["draw"] = false;
		row["ownertype"] = int64_t(2);
		const int64_t maximum = egy_max_hp(retail_record, oid, hp);
		if (retail_record.has("own_credit") && !sub_of(retail_record, "objects").has(oid)) sub_of(retail_record, "own_credit").erase(oid);
		if (!mortal && small <= 0xffff && death_delay > 0 && !slow.has(small)) slow[small] = death_delay;
		const int64_t value = egy_unechoed(retail_record, oid, hp);
		row["hitpoints"] = MIN(value, maximum);
		row["maxhitpoints"] = maximum;
		row["removetype"] = int64_t(mortal);
		row["boundsworld"] = false;
		row["invulnerable"] = false;
		out[oid] = row;
		auto vid = egy_hurtbox_vid.find(small);
		if (vid != egy_hurtbox_vid.end()) row["vid"] = vid->second;
		if (armor > 0) row["armor"] = armor;
		if (!prefix.is_empty()) row["soundprefix"] = String("hulk.") + prefix;
		// the play loop's view of this receiver (lane R's PlayRules credits it
		// as a world object: its credit, absent kill and own-credit books;
		// its "damage" action is RetailRunRoom::damage, the Godot receiver's
		// take_damage(fresh + extra, false, 100))
		Dictionary view;
		view["kind"] = "godot";
		view["key"] = String(key.c_str());
		Dictionary vprops;
		vprops["hitpoints"] = hp;
		vprops["removetype"] = int64_t(mortal);
		view["props"] = vprops;
		view["meta"] = Dictionary();
		view["alive"] = true;
		view["host"] = true;
		receivers[oid] = view;
		egy_views[oid] = view;
	};
	auto sprite_row = [&](const std::string &art_key, const ::egymob::Art &art, const Vector2 &at, int64_t z, double rotation,
							  const Dictionary &use_ctx, int64_t receiver_small, int64_t iid, double level) {
		const ::egymob::State *st = art.current_state();
		if (st == nullptr || st->frames.empty()) return;
		const int64_t small = egy_of(art_key);
		Dictionary entry;
		entry["id"] = small;
		entry["at"] = at;
		entry["anim"] = art.animation_name;
		entry["set"] = "hulk";
		entry["duration"] = st->duration_ms;
		entry["position"] = art.time_ms;
		entry["loop"] = art.loop;
		entry["playing"] = art.playing;
		entry["state"] = int64_t(art.state);
		entry["z"] = z;
		const float c = std::cos(float(rotation)), s = std::sin(float(rotation));
		entry["x_axis"] = rotation != 0.0 ? Vector2(c, s) : Vector2(1, 0);
		entry["y_axis"] = rotation != 0.0 ? Vector2(-s, c) : Vector2(0, 1);
		entry["facing"] = art.facing;
		entry["turns"] = egy_rotates.count(small) > 0;
		entry["hat"] = false;
		entry["variants"] = Array();
		if (receiver_small > 0) {
			Dictionary drawn;
			drawn["iid"] = iid;
			drawn["link"] = receiver_small;
			drawn["level"] = level;
			auto vid = egy_hurtbox_vid.find(receiver_small);
			if (vid != egy_hurtbox_vid.end()) drawn["vid"] = vid->second;
			entry["receiver"] = drawn;
		}
		const Variant made = CaptureRows::sprite_row(entry, use_ctx, retail_record, out);
		if (made.get_type() != Variant::ARRAY) return;
		const Array m = made;
		if (bool(m[2])) egy_rotates[small] = true;
		if (receiver_small > 0 && m[3].get_type() != Variant::NIL) egy_hurtbox_vid[receiver_small] = m[3];
	};
	// _mobs' children
	for (const ::egymob::Room::Actor &a : room.actors) {
		if (a.mob != nullptr) {
			const ::egymob::Mob &m = *a.mob;
			if (m.freed) continue;
			const std::string key = "m" + std::to_string(m.id);
			const int64_t small = egy_of(key);
			bodies[small] = String(key.c_str());
			if (m.hurtbox && m.hurtbox_on && m.is_alive()) {
				const Vector2 size = m._size;
				const Rect2 box = xform_rect(m.body.position + Vector2(0.0f, real_t(-double(size.y) * 0.5)),
						Rect2(-size * 0.5f, size));
				receiver_row(key, small, m.hitpoints, box, m.dies_at_zero_hp(), m.readout_armor(), m.sound_prefix(), m.native_death_delay_ms());
			}
			// the touch (net_hurt_boxes near a player)
			{
				Array hits;
				for (const auto &h : m.net_hurt_boxes()) {
					Array hit;
					hit.append(h.box);
					hit.append(h.damage);
					hits.append(hit);
				}
				const Variant touches = ShotRows::touch_boxes(hits, feet, HURT_BOX_REACH);
				if (touches.get_type() == Variant::ARRAY && !Array(touches).is_empty()) ShotRows::box_rows(small, touches, out);
			}
			sprite_row("a" + std::to_string(m.id), m.art, m.body.position, m.berserker ? -5 : 0, 0.0, ctx, small,
					int64_t(0x40000000) + m.id, m.flash);
		} else if (a.drone != nullptr) {
			const ::egymob::Drone &d = *a.drone;
			if (d.freed) continue;
			const std::string key = "d" + std::to_string(d.id);
			const int64_t small = egy_of(key);
			bodies[small] = String(key.c_str());
			const Vector2 size = ::egymob::Drone::size();
			// its art first among its children, then the hurtbox
			if (d.hurtbox && d.is_alive())
				receiver_row(key, small, d.hitpoints, xform_rect(d.position + size * 0.5f, Rect2(-size * 0.5f, size)), true, 50, String(), 0);
			sprite_row("da" + std::to_string(d.id), d.art, d.position + Vector2(size.x * 0.5f, size.y), 0, 0.0, ctx, small,
					int64_t(0x40000000) + d.id, d.flash);
		}
	}
	// _projectiles' children
	for (const auto &sp : room.shots) {
		const ::egymob::Shot &s = *sp;
		if (s.freed) continue;
		const std::string key = "s" + std::to_string(s.id);
		const Dictionary info = egy_bullet_info(s);
		// held by an original client's shield (SHIELD_META): its boxes held,
		// its art hidden
		const Variant shot_boxes = ShotRows::shot_boxes(info, s.shield_meta);
		const int64_t small = egy_of(key);
		if (shot_boxes.get_type() == Variant::ARRAY && !Array(shot_boxes).is_empty()) ShotRows::box_rows(small, shot_boxes, out);
		if (s.has_art && !s.shield_meta) {
			const bool rotating = s.art_rotation != 0.0 || s.kind == ::egymob::consts().kind("CSBULLET") || s.kind == ::egymob::consts().kind("FLAME");
			const Vector2 at = rotating ? s.position + s._size * 0.5f : s.position + Vector2(s._size.x * 0.5f, s._size.y);
			sprite_row("sa" + std::to_string(s.id), s.art, at, s.kind == ::egymob::consts().kind("BOSSX") ? -40 : 0, s.art_rotation, attack_ctx, 0, 0, 0.0);
		}
	}
	// NetCapture.Ids.end_pass: forget what this picture did not name, and
	// the books of each id it retires (a key seen again gets a new id, so
	// they are never read again; kept, they grew with every mech, drone and
	// shot of the room's life)
	for (auto it = egy_small.begin(); it != egy_small.end();) {
		if (!egy_seen.count(it->first)) {
			const int64_t id = it->second;
			egy_hurtbox_vid.erase(id);
			egy_rotates.erase(id);
			if (bodies.has(id)) bodies.erase(id);
			if (slow.has(id)) slow.erase(id);
			for (const char *name : { "receiver_revisions", "own_credit", "rearm" }) {
				if (!retail_record.has(name)) continue;
				Dictionary book = retail_record[name];
				if (book.has(HURTBOX_BASE + id)) book.erase(HURTBOX_BASE + id);
			}
			if (retail_record.has("sprite_flash")) {
				Dictionary flashes = retail_record["sprite_flash"];
				if (flashes.has(CaptureRows::ART_BASE + id)) flashes.erase(CaptureRows::ART_BASE + id);
			}
			it = egy_small.erase(it);
		} else ++it;
	}
	egy_seen.clear();
	// the hit receivers older than the last frame forgotten (after the walk)
	Dictionary hits = sub_of(retail_record, "hit_receivers");
	const Array hit_keys = hits.keys();
	for (int64_t i = 0; i < hit_keys.size(); ++i)
		if (int64_t(hits[hit_keys[i]]) < egy_frames - 1) hits.erase(hit_keys[i]);
}

// retail_game.gd _credit_hit for a Godot receiver (an EgyEnemy, an EgyDrone)
bool RetailRunRoom::egy_hit(int64_t oid, int64_t fresh, double kill_latency) {
	if (!egy_views.has(oid)) return false;
	const String key = Dictionary(egy_views[oid]).get("key", "");
	const int64_t local = key.substr(1).to_int();
	Dictionary hit_receivers = sub_of(retail_record, "hit_receivers");
	if (key.begins_with("m")) {
		::egymob::Mob *m = egy->mob(local);
		if (m == nullptr || m->freed) return false;
		hit_receivers[int64_t(0x40000000) + m->id] = egy_frames;
		if (kill_latency >= 0.0) m->kill_latency = kill_latency;
		m->take_damage(double(fresh), false, 100);
		return true;
	}
	::egymob::Drone *d = egy->drone(local);
	if (d == nullptr || d->freed) return false;
	hit_receivers[int64_t(0x40000000) + d->id] = egy_frames;
	d->take_damage(double(fresh), false, 100);
	return true;
}

// EgyProjectile.net_bullet as a Dictionary (boxes [Rect2, amount, false])
Dictionary egy_bullet_info(const ::egymob::Shot &s) {
	const ::egymob::Shot::Net net = s.net_bullet();
	Dictionary info;
	Array boxes;
	for (const auto &b : net.boxes) {
		Array row;
		row.append(b.first);
		row.append(b.second);
		row.append(false);
		boxes.append(row);
	}
	info["boxes"] = boxes;
	info["stop"] = net.stop;
	info["shield"] = net.shield;
	if (net.has_velocity) info["velocity"] = net.velocity;
	return info;
}

Array egy_shield_shots(const ::egymob::Room &fight) {
	Array out;
	for (const auto &sp : fight.shots) {
		const ::egymob::Shot &s = *sp;
		// every shot still there, a held one too until its shield_end
		// (ShieldPlay keeps its own list of what it holds, as RetailPlayer's
		// _held; a freed node drops out)
		if (s.freed) continue;
		const Dictionary info = egy_bullet_info(s);
		Dictionary bullet;
		bullet["shield"] = info["shield"];
		Array boxes;
		const Array rows = info["boxes"];
		for (int64_t i = 0; i < rows.size(); ++i) {
			const Array r = rows[i];
			Array b;
			b.append(r[0]);
			b.append(r[1]);
			boxes.append(b);
		}
		bullet["boxes"] = boxes;
		Array row;
		row.append(EGY_SHOT_IDS + s.id);
		row.append(Dictionary());
		row.append(!s.freed); // is_instance_valid
		row.append(bullet);
		out.append(row);
	}
	return out;
}

void egy_shield(::egymob::Room &fight, const Array &actions) {
	for (int64_t i = 0; i < actions.size(); ++i) {
		if (actions[i].get_type() != Variant::ARRAY) continue;
		const Array a = actions[i];
		if (a.size() < 2) continue;
		const String what = a[0];
		const int64_t local = int64_t(a[1]) - EGY_SHOT_IDS;
		for (const auto &sp : fight.shots) {
			if (sp->id != local || sp->freed) continue;
			if (what == "shield_take") {
				// retail_player.gd _take: SHIELD_META, shield_hold, the art hidden
				sp->shield_meta = true;
				sp->shield_hold();
			} else if (what == "shield_end") {
				sp->net_bullet_end(2); // NetBullets.END_SHIELD
			}
			break;
		}
	}
}

// the fight's hurtboxes into the play loop's receivers (after
// RetailPlay::store_receivers rebuilt them from the store)
void RetailRunRoom::egy_receivers() {
	if (!egy) return;
	Dictionary receivers = sub_of(retail_record, "receivers");
	const Array keys = egy_views.keys();
	for (int64_t i = 0; i < keys.size(); ++i) receivers[keys[i]] = egy_views[keys[i]];
}

void RetailRunRoom::set_kill_latency(int64_t player_objid, double seconds) { egy_kill_latency[player_objid] = seconds; }

} // namespace standalone
