// The Elite Undercity's rooms in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// eub_run/scene.py EubRunPack with generator.py EubModuleGenerator, and
// route.py's typed route (EubRoutePlanner, EubPlannedPack, EubLevelRun).
// generator.validate / route validate only ever raise on a broken compiled
// pool, so they are not run.

#include "fullrun_eub_gen.h"

#include "fullrun_actors.h"
#include "fullrun_eub_procgen.h"
#include "fullrun_gen.h"
#include "fullrun_kernel.h"
#include "fullrun_py_random.h"

#include <godot_cpp/classes/file_access.hpp>

#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <vector>

using namespace godot;

namespace fullrun {
namespace eub {

namespace {

const std::string ROOT = "maps/eub_run/";

Variant pget(const Dictionary &d, const char *k, const Variant &f = (int64_t)0) { return d.has(k) ? d[k] : f; }
double n(const Variant &v) { return gen::num(v); }

Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}

std::string sha_file(Archive &archive, const std::string &path) { return gen::sha256_file(archive, path); }

// generator.geometry_sha
std::string geometry_sha(const Dictionary &objects) {
	Array rows;
	Array ids = objects.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		Dictionary p = objects[ids[i]];
		Variant t = pget(p, "terraintype", Variant());
		if (!(py::eq(t, (int64_t)1) || py::eq(t, (int64_t)2)) || py::eq(pget(p, "ownertype", Variant()), (int64_t)2)) {
			continue;
		}
		Array row;
		row.push_back(pget(p, "vid", ""));
		Array r = gen::rect(p);
		for (int64_t j = 0; j < 4; j++) {
			row.push_back(r[j]);
		}
		row.push_back(pget(p, "shapetype", (int64_t)0));
		row.push_back(pget(p, "terraintype", (int64_t)0));
		rows.push_back(row);
	}
	return gen::digest(py::sorted(rows));
}

// EubRunPack._set_objects (the document's shape; initial_snapshot rebuilds
// the object rows)
void set_objects(Dictionary &room) {
	Dictionary world = room["world"];
	Dictionary state = world["worldstate_"];
	state.erase("clientworld_");
	Dictionary server = state["serverworld_"];
	server["ownerid_"] = (int64_t)1;
	server["obj_"] = Array();
	world["worldid_"] = (int64_t)2;
	world["spawnobj_"] = dict({ { "worldid_", (int64_t)1 }, { "objid_", ((Dictionary)room["metadata"])["spawn_marker_id"] } });
}

class ModuleGenerator {
public:
	Dictionary data;
	String adapter;

	bool load(Archive &archive, std::string *error) {
		data = py::deepcopy(archive.json(ROOT + "modules/pool.json"));
		Dictionary semantic = data.duplicate(false);
		semantic.erase("content_version");
		if (py::str(gen::digest(semantic)) != (String)data["content_version"]) {
			*error = "EUB native module pool semantic fingerprint mismatch";
			return false;
		}
		Dictionary base = archive.json(ROOT + "scene.json");
		if (!py::eq(base["content_version"], data["base_content_version"])) {
			*error = "EUB native module pool/base version mismatch";
			return false;
		}
		Dictionary templates = data["templates"];
		Array keys = templates.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary t = templates[keys[i]];
			for (const char *key : { "objects", "creators" }) {
				t[key] = gen::int_keys(pget(t, key, Dictionary()));
			}
		}
		Dictionary files;
		files["generator.py"] = py::str(sha_file(archive, "localserver/maps/eub_run/generator.py"));
		files["scene.py"] = py::str(sha_file(archive, "localserver/maps/eub_run/scene.py"));
		adapter = py::str(gen::digest(files));
		return true;
	}

	Dictionary generate(const Dictionary &source, int64_t seed_in, std::string *error) {
		Dictionary original = py::deepcopy(source);
		Dictionary room = py::deepcopy(source);
		String role = room["role"];
		static const std::set<std::string> protected_roles = { "wave_chamber", "laser_2", "laser_8", "mid", "boss" };
		Dictionary metadata = room["metadata"];
		if (protected_roles.count(py::utf8(role))) {
			metadata["generation"] = dict({ { "mode", "protected-native" }, { "reason", "Fixed encounter/laser/elevator role" }, { "content_version", data["content_version"] } });
			return room;
		}
		Array rules = ((Dictionary)data["recipes"]).get(room["variant"], Array());
		if (rules.is_empty()) {
			*error = "EUB room has no verified native connection recipe: " + py::utf8(room["variant"]);
			return room;
		}
		int64_t seed = seed_in & 0xffffffffLL;
		PyRandom rng;
		rng.seed_bytes("eub-native-connections-v1:" + py::utf8(room["variant"]) + ":" + std::to_string(seed));
		Dictionary rule = rules[(int64_t)rng.randbelow((uint64_t)rules.size())];
		Array allowed = rule["allowed_counts"];
		int64_t repeats = py::to_int(allowed[rng.choice_index(allowed.size())]);
		Dictionary templates = data["templates"];
		Array rule_templates = rule["templates"];
		std::set<int64_t> width_set;
		for (int64_t i = 0; i < rule_templates.size(); i++) {
			width_set.insert(py::to_int(((Dictionary)templates[rule_templates[i]])["width_mp"]));
		}
		std::vector<int64_t> lengths(width_set.begin(), width_set.end());
		int64_t length = lengths[(size_t)rng.choice_index((int64_t)lengths.size())];
		Array same;
		for (int64_t i = 0; i < rule_templates.size(); i++) {
			if (py::to_int(((Dictionary)templates[rule_templates[i]])["width_mp"]) == length) {
				same.push_back(rule_templates[i]);
			}
		}
		Variant chosen = same[rng.choice_index(same.size())];
		Dictionary tmpl = templates[chosen];
		int64_t width = py::to_int(tmpl["width_mp"]);
		int64_t direction = py::to_int(rule["direction"]);
		int64_t dx = direction * width * repeats;
		Dictionary objects = room["objects"];
		Dictionary creators = room["creators"];
		Array moving_list = rule["moving_ids"];
		std::set<int64_t> moving;
		for (int64_t i = 0; i < moving_list.size(); i++) {
			moving.insert(py::to_int(moving_list[i]));
		}
		Dictionary identity;
		Array oids = objects.keys();
		for (int64_t i = 0; i < oids.size(); i++) {
			identity[oids[i]] = oids[i];
		}
		for (int64_t oid : moving) {
			objects[oid] = gen::relocate(objects[oid], dx, 0, identity, error);
		}
		Dictionary entry_support = metadata["entry_support"];
		Array names = entry_support.keys();
		for (int64_t i = 0; i < names.size(); i++) {
			Dictionary info = entry_support[names[i]];
			if (moving.count(py::to_int(info["anchor_objid"]))) {
				for (const char *field : { "entries", "anchors" }) {
					Array point = ((Dictionary)room[field])[names[i]];
					point[0] = py::to_int(point[0]) + dx;
				}
				Array anchor = info["native_anchor_point_mp"];
				anchor[0] = py::to_int(anchor[0]) + dx;
			}
		}
		Dictionary switches = pget(room, "switches", Dictionary());
		Array sk = switches.keys();
		for (int64_t i = 0; i < sk.size(); i++) {
			if (!moving.count(py::to_int(sk[i]))) {
				continue;
			}
			Array proofs = ((Dictionary)switches[sk[i]]).get("proofs", Array());
			for (int64_t j = 0; j < proofs.size(); j++) {
				Dictionary proof = proofs[j];
				if (!proof.has("source_door_moves")) {
					proof["source_door_moves"] = py::deepcopy(pget(proof, "door_moves", Dictionary()));
				}
				Dictionary moves = pget(proof, "door_moves", Dictionary());
				Dictionary moved;
				Array mk = moves.keys();
				for (int64_t k = 0; k < mk.size(); k++) {
					moved[mk[k]] = gen::relocate(dict({ { "move", moves[mk[k]] } }), dx, 0, identity, error)["move"];
				}
				proof["door_moves"] = moved;
				Array t;
				t.push_back(dx);
				t.push_back((int64_t)0);
				proof["assembly_translation_mp"] = t;
			}
		}
		Dictionary mechanics = room["mechanics"];
		Dictionary specs = pget(mechanics, "spawner_specs", Dictionary());
		Array spk = specs.keys();
		for (int64_t i = 0; i < spk.size(); i++) {
			Dictionary spec = specs[spk[i]];
			if (moving.count(py::to_int(spk[i])) && py::truthy(pget(spec, "spawn_left_range_mp", Variant()))) {
				if (!spec.has("source_spawn_left_range_mp")) {
					spec["source_spawn_left_range_mp"] = ((Array)spec["spawn_left_range_mp"]).duplicate(false);
				}
				Array range = spec["spawn_left_range_mp"], moved;
				for (int64_t k = 0; k < range.size(); k++) {
					moved.push_back(py::to_int(range[k]) + dx);
				}
				spec["spawn_left_range_mp"] = moved;
			}
		}
		int64_t next_id = gen::max_key(objects) + 1000;
		Array bridges;
		Dictionary tobjects = tmpl["objects"], tcreators = tmpl["creators"];
		Array origin = tmpl["origin"];
		for (int64_t index = 0; index < repeats; index++) {
			int64_t x = direction > 0 ? py::to_int(rule["plane_mp"]) + index * width : py::to_int(rule["plane_mp"]) - (index + 1) * width;
			int64_t y = py::to_int(rule["port_top_mp"]) - py::to_int(tmpl["port_top_mp"]);
			Array tk = py::sorted(tobjects.keys());
			Dictionary mapping;
			for (int64_t i = 0; i < tk.size(); i++) {
				mapping[tk[i]] = next_id + i;
			}
			next_id += tk.size();
			int64_t tx = x - py::to_int(origin[0]), ty = y - py::to_int(origin[1]);
			Array tok = tobjects.keys();
			for (int64_t i = 0; i < tok.size(); i++) {
				objects[mapping[tok[i]]] = gen::relocate(tobjects[tok[i]], tx, ty, mapping, error);
			}
			Array tck = tcreators.keys();
			for (int64_t i = 0; i < tck.size(); i++) {
				creators[mapping[tck[i]]] = mapping[py::to_int(tcreators[tck[i]])];
			}
			Dictionary device_specs = pget(tmpl, "device_specs", Dictionary());
			Array dn = device_specs.keys();
			for (int64_t i = 0; i < dn.size(); i++) {
				Dictionary byid = device_specs[dn[i]];
				Array ids = byid.keys();
				for (int64_t j = 0; j < ids.size(); j++) {
					Dictionary spec = py::deepcopy(byid[ids[j]]);
					if (py::truthy(pget(spec, "spawn_left_range_mp", Variant()))) {
						Array range = spec["spawn_left_range_mp"], moved;
						for (int64_t k = 0; k < range.size(); k++) {
							moved.push_back(py::to_int(range[k]) + tx);
						}
						spec["spawn_left_range_mp"] = moved;
					}
					if (pget(spec, "spawn_feet_mp", Variant()).get_type() != Variant::NIL) {
						spec["spawn_feet_mp"] = py::to_int(spec["spawn_feet_mp"]) + ty;
					}
					if (!mechanics.has(dn[i])) {
						mechanics[dn[i]] = Dictionary();
					}
					((Dictionary)mechanics[dn[i]])[String::num_int64(py::to_int(mapping[py::to_int(ids[j])]))] = spec;
				}
			}
			Array t;
			t.push_back(tx);
			t.push_back(ty);
			bridges.push_back(dict({ { "template", chosen }, { "source", tmpl["source"] }, { "object_id_map", mapping }, { "translation_mp", t } }));
		}
		bool any = false;
		double b[4] = { 0, 0, 0, 0 };
		Variant bv[4];
		Array all = objects.keys();
		for (int64_t i = 0; i < all.size(); i++) {
			Dictionary p = objects[all[i]];
			Variant t = pget(p, "terraintype", Variant());
			if (!(py::eq(t, (int64_t)1) || py::eq(t, (int64_t)2))) {
				continue;
			}
			Array r = gen::rect(p);
			double x0 = n(r[0]), y0 = n(r[1]), x1 = n(r[0]) + n(r[2]), y1 = n(r[1]) + n(r[3]);
			Variant v1 = py::to_int(r[0]) + py::to_int(r[2]), v3 = py::to_int(r[1]) + py::to_int(r[3]);
			if (!any || x0 < b[0]) {
				b[0] = x0;
				bv[0] = r[0];
			}
			if (!any || y0 < b[1]) {
				b[1] = y0;
				bv[1] = r[1];
			}
			if (!any || x1 > b[2]) {
				b[2] = x1;
				bv[2] = v1;
			}
			if (!any || y1 > b[3]) {
				b[3] = y1;
				bv[3] = v3;
			}
			any = true;
		}
		metadata["object_count"] = (int64_t)objects.size();
		metadata["max_objid"] = gen::max_key(objects);
		metadata["dynamic_id_start"] = gen::max_key(objects) + 1000;
		Array bounds;
		for (int i = 0; i < 4; i++) {
			bounds.push_back(bv[i]);
		}
		metadata["bounds_mp"] = bounds;
		std::string geometry = geometry_sha(objects);
		Dictionary versions = dict({ { "pool", data["content_version"] }, { "base", data["base_content_version"] }, { "adapter", adapter } });
		Array moving_sorted;
		for (int64_t m : moving) {
			moving_sorted.push_back(m);
		}
		Array translation;
		translation.push_back(dx);
		translation.push_back((int64_t)0);
		metadata["generation"] = dict({ { "mode", "native-interface-assembly" }, { "seed", seed }, { "base_variant", original["variant"] },
				{ "content_version", py::str(gen::digest(versions)) }, { "component_versions", versions }, { "geometry_sha", py::str(geometry) },
				{ "rule", rule["id"] }, { "moving_source_ids", moving_sorted }, { "translation_mp", translation }, { "repeats", repeats },
				{ "bridges", bridges },
				{ "evidence", "D full native objects and observed collars; USER-confirmed full-run source; FIT interface/cut; SIM equal-length-class selection/repetition" },
				{ "limits", "Native room skeleton retained with new native connector nodes and lengths; original module grammar, branching distribution and RNG weights unknown." } });
		room["variant"] = (String)room["variant"] + "-assembled-" + py::str(geometry.substr(0, 12));
		((Dictionary)((Dictionary)room["world"])["worldprops_"])["seed_"] = seed;
		set_objects(room);
		return room;
	}
};

// scene.EubRunPack
class BasePack {
public:
	Dictionary manifest, templates, variants, wave_rules;
	std::map<std::string, Array> rooms;
	bool generate = false;
	ModuleGenerator generator;
	// ub_run (fullrun_ub.cpp): the normal run's own floors and waves
	const NormalRun *normal = nullptr;

	bool load(Archive &archive, std::string *error) {
		manifest = archive.json(ROOT + "scene.json");
		templates = archive.json(ROOT + "dynamic-templates.json");
		variants = archive.json(ROOT + "dynamic-template-variants.json");
		wave_rules = archive.json(ROOT + "wave-chamber-rules.json");
		Dictionary r = manifest["rooms"];
		Array roles = r.keys();
		for (int64_t i = 0; i < roles.size(); i++) {
			Array paths = r[roles[i]], list;
			for (int64_t j = 0; j < paths.size(); j++) {
				list.push_back(archive.json(ROOT + py::utf8(paths[j])));
			}
			rooms[py::utf8(roles[i])] = list;
		}
		if (normal != nullptr) {
			// ub_run: its own recorded floors (required) and its own measured
			// waves, in game and in the tools alike
			if (!FileAccess::file_exists(normal->floors)) {
				*error = "ub_run retail floors missing: " + py::utf8(normal->floors);
				return false;
			}
			if (!add_retail_file(normal->floors, error)) {
				return false;
			}
			load_wave_spawn_scene();
			live_wave_rules(normal->waves);
		} else {
			if (retail_floors && !add_retail_floors(error)) {
				return false;
			}
			if (retail_floors) {
				load_wave_spawn_scene();
				live_wave_rules();
			}
		}
		// In game only, unless the run asks for the recorded floors as they
		// are (recorded_floors, as EFB does): the exploration, entrance and
		// approach floors are built from recorded chambers
		// (fullrun_eub_procgen.h). Never for ub_run (its own floors only).
		procedural = normal == nullptr && retail_floors && !fullrun::recorded_floors;
		if (procedural && !chamber_rooms.load(error)) {
			return false;
		}
		Dictionary config = archive.has(ROOT + "modules/enabled.json") ? (Dictionary)archive.json(ROOT + "modules/enabled.json") : Dictionary();
		generate = py::truthy(pget(config, "enabled", false));
		if (generate) {
			if (!generator.load(archive, error)) {
				return false;
			}
			if (!config.is_empty() && !py::eq(pget(config, "content_version", Variant()), generator.data["content_version"])) {
				*error = "EUB published module pool/enabled version mismatch";
				return false;
			}
		}
		return true;
	}

	// USER-STATED (2026-11-04/05): "use the data I've collected for eub, efb,
	// evq to make improvements", then "Continue to the other maps" after the
	// EFB retail floors: the floors the user recorded in retail (native elite
	// capture SBEUB001; research/tools/efb_retail/export_eub_floors.py writes
	// them, research/docs/EFB_RETAIL_FLOORS.md) join the source rooms whose
	// part of the typed route they play. Index 0 stays the reference's room
	// (the typed pool's fingerprint is of it).
	// USER-REPORTED (2026-11-06): "Enemies spawning in the air. the spawning
	// behaviour was just off" -- wave-chamber-rules' spawn lanes each span a
	// pair of ledges at one height (left ledge to right ledge), so a uniform x
	// put most spawns over the gap between them. The game's own EUB wave rooms
	// (dumb_normal_wave, r4's Python dumb_wave) spawn on per-ledge regions in
	// the same room and coordinates; the run's wave chamber uses those in game
	// (the recorded transcripts never ask, so they replay the reference).
	Dictionary wave_spawn_scene;
	void load_wave_spawn_scene() {
		const String path = "res://data/world/dumb_normal_wave/scene.json.gz";
		if (!FileAccess::file_exists(path)) {
			return;
		}
		PackedByteArray raw = FileAccess::get_file_as_bytes(path).decompress_dynamic(-1, FileAccess::COMPRESSION_GZIP);
		std::string parse_error;
		Variant data = py::json_loads(raw, &parse_error);
		if (parse_error.empty() && data.get_type() == Variant::DICTIONARY && ((Dictionary)data).has("regions")) {
			wave_spawn_scene = data;
		}
	}

	// The wave chamber as the live game runs it (retail_floors only).
	// MEASURED (7 wave-chamber visits in 68 live EUB sessions,
	// research/docs/MAPWORK_COMPARISON.md): one world title at (50, 20)
	// counting 7 -> 1, then "Wave N of 3"; the first teleport effect
	// 0.08-0.15 s after it; the waves' species mix (196 spawns: trooper 44%,
	// rocketeer 20%, erocketeer 10%, light 9%, elight 3%, sniper 8%, heavy 6%)
	// fits the game's own normal wave room's exact rosters (dumb_normal_wave
	// waves.json: 19/24/32 with erocketeer/elight, countdown 7, first flash
	// 0.1, "Wave {wave} of 3") and not eub_run's weights (no elites, rocketeer
	// 39%). The friend's MapWork eubr_run proposed the exact rosters.
	void live_wave_rules(const String &path = "res://data/world/dumb_normal_wave/waves.json.gz") {
		if (!FileAccess::file_exists(path)) {
			return;
		}
		PackedByteArray raw = FileAccess::get_file_as_bytes(path).decompress_dynamic(-1, FileAccess::COMPRESSION_GZIP);
		std::string parse_error;
		Variant data = py::json_loads(raw, &parse_error);
		if (!parse_error.empty() || data.get_type() != Variant::DICTIONARY) {
			return;
		}
		Dictionary normal = data;
		Array rows = normal.get("waves", Array());
		if (rows.size() != py::to_int(wave_rules["wave_count"])) {
			return;
		}
		Dictionary rules = py::deepcopy(wave_rules);
		Array waves;
		for (int64_t i = 0; i < rows.size(); i++) {
			Dictionary row = rows[i], out;
			for (const char *field : { "batch_count", "batch_interval_s", "batch_sizes", "countdown_s", "spawn_total", "species_counts" }) {
				out[field] = row[field];
			}
			out["species_weights"] = row["species_counts"];
			out["region_species"] = Dictionary();
			waves.push_back(out);
		}
		rules["waves"] = waves;
		rules["first_flash_delay_s"] = normal["first_flash_delay_s"];
		rules["wave_title"] = "Wave {wave} of {count}";
		rules["titles"] = true;
		rules["roster"] = "exact";
		rules["species_lane_alias"] = dict({ { "erocketeer", "rocketeer" }, { "elight", "light" } });
		wave_rules = rules;
	}

	bool procedural = false;
	ChamberRooms chamber_rooms;

	std::set<std::string> retail_variants;
	bool add_retail_floors(std::string *error) {
		// retail-floors: the user's recorded rooms; mapwork-floors: the
		// friend's (research/tools/mapwork/export_eub_mapwork.py, through the
		// same converter)
		for (const char *path : { "res://data/world/eub_run/retail-floors.json.gz", "res://data/world/eub_run/mapwork-floors.json.gz" }) {
			if (!add_retail_file(path, error)) {
				return false;
			}
		}
		return true;
	}
	bool add_retail_file(const String &path, std::string *error) {
		if (!FileAccess::file_exists(path)) {
			return true;
		}
		PackedByteArray raw = FileAccess::get_file_as_bytes(path).decompress_dynamic(-1, FileAccess::COMPRESSION_GZIP);
		std::string parse_error;
		Variant data = py::json_loads(raw, &parse_error);
		if (!parse_error.empty() || data.get_type() != Variant::DICTIONARY) {
			*error = "eub_run retail floors (" + py::utf8(path) + "): " + (parse_error.empty() ? std::string("not an object") : parse_error);
			return false;
		}
		Dictionary by_role = ((Dictionary)data).get("rooms", Dictionary());
		Array roles = by_role.keys();
		for (int64_t i = 0; i < roles.size(); i++) {
			std::string role = py::utf8(roles[i]);
			if (role == "mid" || role == "boss" || role == "wave_chamber" || rooms.find(role) == rooms.end()) {
				continue;
			}
			Array list = by_role[roles[i]];
			for (int64_t j = 0; j < list.size(); j++) {
				Dictionary row = list[j];
				restore_telepad_pairs(row);
				retail_variants.insert(py::utf8(row["variant"]));
				rooms[role].push_back(row);
			}
		}
		return true;
	}

	// The telepad pairs a recorded floor lost. The original client carries a
	// pad's use out itself: the press on the pad's anchor (an undrawn interact
	// trigger, the pad the next id) places the player on top of the anchor its
	// Reaction.teleport names (DECOMPILED NativeObject::doReaction
	// 0x10004fab0; retail_game.gd _boss_telepad_reactions), and an undrawn
	// object is usable only with a teleport use mark, interactdescription
	// type 6 (full_run.gd _mark_telepads). A recorded floor whose anchors came
	// with neither has pads that do nothing. USER-REPORTED 2026-11-29:
	// "teleporters don't work in ub" (MEASURED, tools/ub_wire_check.py
	// telepads:ub_run: 18 of the entry room's 18 anchors unusable). MEASURED
	// in the exported floors: 9 of ub_run's 15 (every room of the 2026-11-17
	// run; the 2026-11-15 run's entry, sector_1, one sector_7 and approach)
	// and 3 of eub_run's 30 have no teleport reaction on any anchor; every
	// other floor has one on every anchor (none has some). INFERRED: they are
	// paired as every floor that kept them is. There, 348 of the 356 anchors'
	// targets are the anchor next in id order, the 1st with the 2nd, the 3rd
	// with the 4th ... (eub_run 314 of 318, ub_run 34 of 38; the other 8 cross
	// pairs in two rooms): a pair's pads were sent one after the other. So
	// such a floor is paired that way, both ways, with the recorded anchors'
	// use mark and reaction (sound dumb.teleport) and its mechanics' pairs in
	// export_eub_floors.py's shape (source pad, destination anchor and pad).
	// A floor with an odd count of such anchors is left as recorded.
	static void restore_telepad_pairs(Dictionary &room) {
		Dictionary objects = pget(room, "objects", Dictionary());
		std::map<int64_t, Variant> keys; // id -> the key as stored
		Array stored = objects.keys();
		for (int64_t i = 0; i < stored.size(); i++) {
			keys[py::to_int(stored[i])] = stored[i];
		}
		std::vector<int64_t> anchors;
		for (auto &kv : keys) {
			auto pad = keys.find(kv.first + 1);
			if (pad == keys.end() || String(pget((Dictionary)objects[pad->second], "vid", "")) != "dumb.telepad") {
				continue;
			}
			const Dictionary p = objects[kv.second];
			if (!py::truthy(pget(p, "interact")) || !py::truthy(pget(p, "trigger")) || py::truthy(pget(p, "draw", true))) {
				continue;
			}
			const Variant reaction = pget(p, "interactreaction", Variant());
			if (reaction.get_type() == Variant::DICTIONARY && ((Dictionary)reaction).has("teleport")) {
				return; // its recorded pairs
			}
			anchors.push_back(kv.first);
		}
		if (anchors.empty() || anchors.size() % 2 != 0) {
			return;
		}
		Dictionary mechanics = pget(room, "mechanics", Dictionary());
		Array pairs = pget(mechanics, "telepad_pairs", Array());
		Array pads = pget(mechanics, "telepads", Array());
		for (size_t k = 0; k + 1 < anchors.size(); k += 2) {
			for (size_t side = 0; side < 2; side++) {
				const int64_t from = anchors[k + side], to = anchors[k + 1 - side];
				Dictionary p = objects[keys[from]];
				p["interactdescription"] = dict({ { "type", (int64_t)6 } });
				p["interactreaction"] = dict({ { "sound", "dumb.teleport" }, { "teleport", dict({ { "worldid", (int64_t)1 }, { "objid", to } }) } });
				pairs.push_back(dict({ { "destination", to }, { "destination_pad", to + 1 }, { "source", from + 1 } }));
				pads.push_back(from + 1);
			}
		}
		mechanics["telepad_pairs"] = pairs;
		mechanics["telepads"] = pads;
		room["mechanics"] = mechanics;
	}

	// layout: an index into the source's rooms the typed route assigned
	// (retail_floors only, PlannedPack::assign_layouts); -1: seed % n as the
	// reference does
	Dictionary room(const std::string &role, int64_t seed, std::string *error, int64_t layout = -1) {
		if (procedural && chamber_rooms.has(role)) {
			return chamber_rooms.build(role, seed, error);
		}
		Array list = rooms[role];
		int64_t index = layout >= 0 ? layout % (int64_t)list.size() : py::mod(seed, (int64_t)list.size());
		if (normal != nullptr && layout < 0 && list.size() > 1) {
			// ub_run: one of its own recordings (index 0 is the reference's
			// Elite room; only an encounter role, which has none of its own,
			// keeps it)
			index = 1 + py::mod(seed, (int64_t)list.size() - 1);
		}
		Dictionary result = py::deepcopy(list[index]);
		for (const char *field : { "objects", "creators", "links", "switches" }) {
			result[field] = gen::int_keys(pget(result, field, Dictionary()));
		}
		if (retail_variants.count(py::utf8(result["variant"]))) {
			// a recorded retail room is used as the server sent it
			return result;
		}
		if (generate) {
			Variant disabled = ((Dictionary)pget(generator.data, "disabled_roles", Dictionary())).get(py::str(role), Variant());
			if (py::truthy(disabled)) {
				((Dictionary)result["metadata"])["generation"] = dict({ { "mode", "capture-native-disabled" }, { "reason", disabled }, { "seed", seed },
						{ "base_variant", result["variant"] }, { "pool_version", generator.data["content_version"] }, { "content_version", manifest["content_version"] } });
			} else {
				result = generator.generate(result, seed, error);
			}
		}
		return result;
	}
};

// route.EubRoutePlanner + EubPlannedPack
class PlannedPack : public Pack {
public:
	BasePack base;
	Dictionary pool;
	Dictionary policy;
	Dictionary plan_doc;
	String route_source;
	std::map<std::string, Dictionary> cache;
	std::string load_error;

	// ub_run's options (copied: the pack outlives the caller's)
	std::unique_ptr<NormalRun> normal;

	PlannedPack(std::shared_ptr<Archive> a, int64_t seed, std::string *error, const NormalRun *p_normal = nullptr) {
		archive = std::move(a);
		if (p_normal != nullptr) {
			normal = std::make_unique<NormalRun>(*p_normal);
			base.normal = normal.get();
		}
		if (!base.load(*archive, error)) {
			return;
		}
		pool = archive->json(ROOT + "route-pool.json");
		Dictionary semantic = pool.duplicate(false);
		semantic.erase("content_version");
		if (py::str(gen::digest(semantic)) != (String)pool["content_version"]) {
			*error = "EUB typed room pool fingerprint mismatch";
			return;
		}
		if (!py::eq(base.manifest["content_version"], pool["base_content_version"])) {
			*error = "EUB typed room pool/base version mismatch";
			return;
		}
		Dictionary config = archive->has(ROOT + "route-enabled.json") ? (Dictionary)archive->json(ROOT + "route-enabled.json") : Dictionary();
		if (!py::truthy(pget(config, "enabled", false))) {
			*error = "EUB untyped routes are not ported";
			return;
		}
		if (!py::eq(pget(config, "min_each", (int64_t)1), (int64_t)1)) {
			*error = "USER EUB route requires min_each=1";
			return;
		}
		PackedByteArray text = archive->read("localserver/maps/eub_run/route.py");
		route_source = String::utf8((const char *)text.ptr(), text.size());
		Array lengths;
		for (int64_t v : { 8, 10, 12 }) {
			lengths.push_back(v);
		}
		auto weights = [](int64_t a, int64_t b, int64_t c, int64_t d) {
			Dictionary w;
			w[(int64_t)3] = a;
			w[(int64_t)5] = b;
			w[(int64_t)7] = c;
			w[(int64_t)9] = d;
			return w;
		};
		policy = dict({ { "lengths", lengths }, { "extra_event_probability", .1 }, { "wave_position_weights", weights(1, 8, 1, 1) },
				{ "mid_position_weights", weights(1, 1, 8, 1) }, { "extra_wave_probability", .5 } });
		if (normal) {
			// ub_run's own (fullrun_ub.cpp, its evidence there)
			policy["extra_event_probability"] = normal->extra_event_probability;
			policy["wave_position_weights"] = normal->wave_position_weights;
			policy["mid_position_weights"] = normal->mid_position_weights;
		}
		make_plan(seed);
		load_secret();
		if (!py::eq(pget(config, "content_version", Variant()), pool["content_version"])) {
			*error = "EUB typed route pool/enabled version mismatch";
		}
	}

	int64_t choose(PyRandom &rng, const std::vector<int64_t> &positions, const Dictionary &weights) {
		std::vector<double> w;
		for (int64_t p : positions) {
			w.push_back(n(weights[p]));
		}
		return positions[(size_t)rng.choices_weighted(w, 1)[0]];
	}

	void make_plan(int64_t seed) {
		PyRandom rng;
		rng.seed_bytes("eub-typed-route-v1:" + std::to_string(seed));
		Array lengths = policy["lengths"];
		int64_t length;
		if (normal) {
			// ub_run: its own length weights (fullrun_ub.cpp)
			Array recorded;
			for (double w : normal->length_weights) {
				recorded.push_back(w);
			}
			policy["length_weights"] = recorded;
			length = py::to_int(lengths[(int64_t)rng.choices_weighted(normal->length_weights, 1)[0]]);
		} else if (retail_floors) {
			// In game only (the worker transcripts never send retail_floors).
			// MEASURED (the user's EUB captures, the boss-gate floor of each
			// recorded run, research/docs/FULL_RUN_IMPROVEMENTS_2026-11-09.md):
			// 8 rooms before the boss in 3 runs, 10 in 5, 12 in none (one more
			// run had >= 10). USER-STATED lengths 8/10/12 are kept; INFERRED
			// weights 4:6:1, the recorded counts with one added to each.
			std::vector<double> weights = { 4, 6, 1 };
			Array recorded;
			for (double w : weights) {
				recorded.push_back((int64_t)w);
			}
			policy["length_weights"] = recorded;
			length = py::to_int(lengths[(int64_t)rng.choices_weighted(weights, 1)[0]]);
		} else {
			length = py::to_int(lengths[rng.choice_index(lengths.size())]);
		}
		std::vector<int64_t> slots;
		for (int64_t p : { 3, 5, 7, 9 }) {
			if (p <= length) {
				slots.push_back(p);
			}
		}
		std::map<int64_t, std::string> events;
		int64_t count = rng.random() < n(policy["extra_event_probability"]) ? 3 : 2;
		int64_t wave = choose(rng, slots, policy["wave_position_weights"]);
		events[wave] = "wave";
		std::vector<int64_t> rest;
		for (int64_t p : slots) {
			if (p != wave) {
				rest.push_back(p);
			}
		}
		int64_t mid = choose(rng, rest, policy["mid_position_weights"]);
		events[mid] = "mid";
		if (count == 3) {
			std::string kind = rng.random() < n(policy["extra_wave_probability"]) ? "wave" : "mid";
			std::vector<int64_t> remaining;
			for (int64_t p : slots) {
				if (!events.count(p)) {
					remaining.push_back(p);
				}
			}
			if (!remaining.empty()) {
				events[choose(rng, remaining, policy[py::str(kind + "_position_weights")])] = kind;
			}
		}
		Array nodes;
		Dictionary types = pool["types"];
		for (int64_t number = 1; number <= length; number++) {
			std::string kind = number == 1 ? "entrance" : number == length ? "approach" : events.count(number) ? events[number]
					: (number >= 3 && number % 2) ? "fixed-pattern" : "exploration";
			std::string under = kind;
			std::replace(under.begin(), under.end(), '-', '_');
			char buffer[64];
			std::snprintf(buffer, sizeof buffer, "room_%02lld_%s", (long long)number, under.c_str());
			std::string role = number == 1 ? "entry" : std::string(buffer);
			Array choices = ((Dictionary)types[py::str(kind)])["sources"];
			Variant source = choices[rng.choice_index(choices.size())];
			bool event = kind == "wave" || kind == "mid";
			Dictionary node = dict({ { "role", py::str(role) }, { "number", number }, { "native_floor", number - 1 }, { "kind", py::str(kind) },
					{ "source_role", source }, { "seed", room_seed(seed, role) },
					{ "encounter_kind", kind == "wave" ? Variant("wave_chamber") : kind == "mid" ? Variant("mid") : Variant() },
					{ "encounter_key", event ? Variant(py::str("encounter:" + role)) : Variant() },
					{ "evidence", "USER type/slot/count constraints; D compiled source room; SIM exact probability/template choice" } });
			nodes.push_back(node);
		}
		if (retail_floors || normal) {
			assign_layouts(seed, nodes);
		}
		nodes.push_back(dict({ { "role", "boss" }, { "number", length + 1 }, { "native_floor", length }, { "kind", "boss" }, { "source_role", "boss" },
				{ "seed", room_seed(seed, "boss") }, { "encounter_kind", "boss" }, { "encounter_key", "encounter:boss" },
				{ "evidence", "D existing native Boss; SIM per-run instance" } }));
		for (int64_t i = 0; i < nodes.size(); i++) {
			Dictionary node = nodes[i];
			node["previous"] = i ? ((Dictionary)nodes[i - 1])["role"] : Variant();
			node["following"] = i + 1 < nodes.size() ? ((Dictionary)nodes[i + 1])["role"] : Variant();
		}
		Array route;
		Dictionary by_role;
		for (int64_t i = 0; i < nodes.size(); i++) {
			Dictionary node = nodes[i];
			route.push_back(node["role"]);
			by_role[node["role"]] = node;
		}
		Dictionary full_policy = policy.duplicate(false);
		full_policy["min_each"] = (int64_t)1;
		plan_doc = dict({ { "schema", "eub-typed-route-v1" }, { "seed", seed }, { "preboss_count", length }, { "event_count", (int64_t)events.size() },
				{ "route", route }, { "nodes", by_role }, { "pool_version", pool["content_version"] }, { "policy", full_policy },
				{ "policy_evidence", dict({ { "USER", "One-based3/5/7/9 event slots;5Wave preference/7Mid preference;usually2/rare3;at least one of each confirmed;preboss8/10/12;other odd>=3 fixed patterns" },
											 { "SIM", "Uniform length selection, weighted slot/type choice,10percent third event, equal third-event kind; min_each=1 is USER-confirmed rather than an inferred restriction" } }) },
				{ "limits", "Typed route recombines existing native source rooms. Only exploration sources with verified corridor recipes get module assembly; fixed pattern source coverage currently two laser-room variants, not recovered full original pattern set." } });
		plan_doc["content_version"] = py::str(gen::digest(dict({ { "pool", pool["content_version"] }, { "policy", full_policy }, { "adapter", route_source } })));
	}

	// In game only (retail_floors): no room layout twice in one run where the
	// pools allow. The reference draws each exploration and fixed-pattern
	// node's source independently and its room by seed % n, so a run could
	// repeat one (fullrun_eub_gen materialize). INFERRED: retail builds each
	// floor anew. Each node of a kind takes a source among the least used ones
	// that still have an unused room, then one of that source's unused rooms;
	// a pure function of the run seed, so every kernel of the run (the host's
	// generator and each AI bridge) builds the same rooms.
	void assign_layouts(int64_t seed, Array &nodes) {
		PyRandom rng;
		rng.seed_bytes("eub-route-layouts-v1:" + std::to_string(seed));
		Dictionary types = pool["types"];
		for (const char *kind : { "exploration", "fixed-pattern" }) {
			Array sources = ((Dictionary)types[kind])["sources"];
			if (normal) {
				// ub_run: only the sources it recorded rooms for (beyond the
				// reference's own, index 0)
				Array own;
				for (int64_t i = 0; i < sources.size(); i++) {
					if (base.rooms[py::utf8(sources[i])].size() > 1) {
						own.push_back(sources[i]);
					}
				}
				if (!own.is_empty()) {
					sources = own;
				}
			}
			const int64_t first = normal ? 1 : 0;
			std::map<std::string, std::vector<int64_t>> unused;
			std::map<std::string, int64_t> uses;
			for (int64_t i = 0; i < sources.size(); i++) {
				std::string s = py::utf8(sources[i]);
				for (int64_t j = std::min(first, base.rooms[s].size() - 1); j < base.rooms[s].size(); j++) {
					unused[s].push_back(j);
				}
				uses[s] = 0;
			}
			for (int64_t i = 0; i < nodes.size(); i++) {
				Dictionary node = nodes[i];
				if (py::utf8(node["kind"]) != kind) {
					continue;
				}
				std::vector<std::string> candidates;
				for (bool need_unused : { true, false }) {
					int64_t best = INT64_MAX;
					for (int64_t j = 0; j < sources.size(); j++) {
						std::string s = py::utf8(sources[j]);
						if (need_unused && unused[s].empty()) {
							continue;
						}
						if (uses[s] < best) {
							best = uses[s];
							candidates.clear();
						}
						if (uses[s] == best) {
							candidates.push_back(s);
						}
					}
					if (!candidates.empty()) {
						break;
					}
				}
				std::string s = candidates[(size_t)rng.choice_index((int64_t)candidates.size())];
				int64_t layout;
				if (!unused[s].empty()) {
					size_t k = (size_t)rng.choice_index((int64_t)unused[s].size());
					layout = unused[s][k];
					unused[s].erase(unused[s].begin() + (int64_t)k);
				} else {
					int64_t from = std::min(first, base.rooms[s].size() - 1);
					layout = from + rng.choice_index(base.rooms[s].size() - from);
				}
				uses[s] += 1;
				node["source_role"] = py::str(s);
				node["layout_index"] = layout;
			}
		}
	}

	// The secret room (research/docs/SECRETS_2026-11-21.md; data
	// eub_run/secret.json.gz from research/tools/secrets/export_eub_secret.py).
	// MEASURED, the user's EUB recordings: a `dumb.fw` fake wall (a z -40
	// drawable, no terrain) hides a corridor whose end holds a trigger box and
	// a 0x0 marker; the trigger sends the player to the secret room (zone "",
	// music dumb, decoration dumb-s1: a shaft of ledges and the pile), whose
	// trigger-255 box sends them back onto the marker. The two recorded
	// fake-wall rooms are recorded chambers (chambers.json.gz 57 and 80), so
	// a built room has the entrance whenever it holds one of them; the
	// entrance is found by its geometry (procgen renumbers ids). Elite in game
	// only (retail_floors; ub_run recorded no fake wall).
	Dictionary secret_doc;
	Array names;

	void load_secret() {
		names = ((Array)plan_doc["route"]).duplicate(false);
		const String path = "res://data/world/eub_run/secret.json.gz";
		if (normal || !retail_floors || !FileAccess::file_exists(path)) {
			return;
		}
		PackedByteArray raw = FileAccess::get_file_as_bytes(path).decompress_dynamic(-1, FileAccess::COMPRESSION_GZIP);
		std::string parse_error;
		Variant data = py::json_loads(raw, &parse_error);
		if (!parse_error.empty() || data.get_type() != Variant::DICTIONARY) {
			return;
		}
		secret_doc = data;
		names.push_back("secret");
	}

	static bool inside(const Dictionary &p, int64_t x, int64_t y, int64_t w, int64_t h) {
		int64_t px = py::to_int(pget(p, "xmp")), py_ = py::to_int(pget(p, "ymp"));
		return px >= x && py_ >= y && px <= x + w && py_ <= y + h;
	}

	// The fake wall's trigger and marker in a built room: links the trigger to
	// the secret room (armed again: a used one reads 255) and adds the
	// "secret" entry on the marker. False when the room has no entrance.
	bool add_secret_entrance(Dictionary &room) {
		Dictionary objects = room["objects"];
		Array ids = objects.keys();
		for (int64_t i = 0; i < ids.size(); i++) {
			Dictionary wall = objects[ids[i]];
			if (pget(wall, "vid", "") != Variant("dumb.fw")) {
				continue;
			}
			int64_t x = py::to_int(pget(wall, "xmp")), y = py::to_int(pget(wall, "ymp"));
			int64_t w = py::to_int(pget(wall, "wmp")), h = py::to_int(pget(wall, "hmp"));
			Variant trigger, marker;
			for (int64_t j = 0; j < ids.size(); j++) {
				Dictionary p = objects[ids[j]];
				if (py::truthy(pget(p, "vid", "")) || !inside(p, x, y, w, h) || p.has("interactreaction") || p.has("spawn")) {
					continue;
				}
				if (p.has("trigger")) {
					trigger = ids[j];
				} else if (py::to_int(pget(p, "wmp")) == 0 && py::to_int(pget(p, "hmp")) == 0) {
					marker = ids[j];
				}
			}
			if (trigger.get_type() == Variant::NIL || marker.get_type() == Variant::NIL) {
				continue;
			}
			((Dictionary)objects[trigger])["trigger"] = (int64_t)1;
			Dictionary links = room["links"];
			links[trigger] = dict({ { "destination", "secret" }, { "entry", "default" }, { "interaction", "boundary" }, { "requires", Variant() },
					{ "status", "MEASURED secret entrance: the trigger behind the dumb.fw fake wall" } });
			Dictionary m = objects[marker];
			Array foot = ((Dictionary)room["metadata"]).get("spawn_footprint_mp", Array());
			int64_t fw = foot.size() == 2 ? py::to_int(foot[0]) : 10240, fh = foot.size() == 2 ? py::to_int(foot[1]) : 20480;
			Array at;
			at.push_back(py::to_int(pget(m, "xmp")) - fw / 2);
			at.push_back(py::to_int(pget(m, "ymp")) - fh);
			((Dictionary)room["entries"])["secret"] = at;
			((Dictionary)room["anchors"])["secret"] = at.duplicate();
			((Dictionary)room["metadata"])["secret_entrance"] = dict({ { "fake_wall", ids[i] }, { "trigger", trigger }, { "marker", marker } });
			return true;
		}
		return false;
	}

	// The orange telepad. USER-STATED 2026-11-21 (relayed): players "entered
	// [the EUB infinite waves] through the orange teleporter that sometimes
	// appears in eub rush"; USER-REPORTED: "Players reported not being able
	// to enter eub infinite waves". The pad (dumb.stelepad / its lit
	// dumb.stelepadtrigger, under a dumb.steletop) comes with some recorded
	// chambers, so a built room holds it now and then; the Endless Wave
	// (dumb_wave) is where it lands (MEASURED: that room's recorded spawn
	// stands on the same pad, data/world/dumb_wave). Its anchor (the pad's id
	// - 1, interactdescription type 6) carries no teleport reaction in any
	// recording, and nothing here ever answered a press on it. It becomes an
	// interact link out of the run to dumb_wave (`mission`: full_run.gd
	// _travel; the server keeps the run's instance for the trip, retail_game.gd
	// RUN_SIDE_ROOMS). Not `external`: that names a room's way home
	// (MissionAdapter.exit_id). Elite in game only (the pack's `game`), as the
	// secret room; ub_run's recorded pad has no normal wave room to lead to.
	void add_wave_telepad(Dictionary &room) {
		Dictionary objects = room["objects"];
		Dictionary links = room["links"];
		Array ids = objects.keys();
		for (int64_t i = 0; i < ids.size(); i++) {
			Dictionary pad = objects[ids[i]];
			if (!String(pget(pad, "vid", "")).begins_with("dumb.stelepad")) {
				continue;
			}
			Variant anchor = py::to_int(ids[i]) - 1;
			if (!objects.has(anchor) || links.has(anchor)) {
				continue;
			}
			Dictionary a = objects[anchor];
			Variant described = pget(a, "interactdescription", Dictionary());
			if (described.get_type() != Variant::DICTIONARY || py::to_int(pget((Dictionary)described, "type")) != 6 || a.has("interactreaction")) {
				continue;
			}
			links[anchor] = dict({ { "destination", "dumb_wave" }, { "mission", "dumb_wave" }, { "entry", "default" }, { "interaction", "interact" },
					{ "requires", Variant() }, { "status", "USER-STATED orange telepad into the EUB infinite waves (dumb_wave)" } });
		}
	}

	// The secret room: the recorded room, its way back to the route room
	// that leads to it, and one recorded pile (by the run seed; each pile is
	// one recording's CreateLoot, its gear's modifiers rolled when placed).
	Dictionary secret_room(std::string *error) {
		Variant from = "entry";
		Array route = plan_doc["route"];
		for (int64_t i = 0; i < route.size(); i++) {
			if (route[i] == Variant("boss")) {
				continue;
			}
			Dictionary r = room(py::utf8(route[i]), 0, error);
			if (!error->empty()) {
				return Dictionary();
			}
			if (((Dictionary)r["metadata"]).has("secret_entrance")) {
				from = route[i];
				break;
			}
		}
		Dictionary result = py::deepcopy(secret_doc["room"]);
		for (const char *field : { "objects", "creators", "links", "switches" }) {
			result[field] = gen::int_keys(pget(result, field, Dictionary()));
		}
		Dictionary links;
		links[py::to_int(secret_doc["exit"])] = dict({ { "destination", from }, { "entry", "secret" }, { "interaction", "boundary" }, { "requires", Variant() },
				{ "status", "MEASURED secret room's way back (its trigger-255 box)" } });
		result["links"] = links;
		Array piles = secret_doc["piles"];
		Dictionary metadata = result["metadata"];
		int64_t seed = py::to_int(plan_doc["seed"]);
		if (!piles.is_empty()) {
			metadata["loot"] = py::deepcopy(piles[py::mod(room_seed(seed, "secret"), (int64_t)piles.size())]);
		}
		metadata["secret_from"] = from;
		metadata["secret_statboosts"] = py::deepcopy(secret_doc["statboosts"]);
		return result;
	}

	Array room_names() const override { return names; }
	Variant plan() const override { return plan_doc; }
	Variant dynamic_templates() const override { return base.templates; }

	// EubRoutePlanner.materialize
	Dictionary materialize(const std::string &role, std::string *error) {
		Dictionary node = ((Dictionary)plan_doc["nodes"])[py::str(role)];
		String source = node["source_role"];
		Dictionary src = ((Dictionary)pool["sources"])[source];
		// (ub_run's archive variant carries the normal stats in the
		// reference rooms, so their digest differs; the Elite run checks the
		// same pool unchanged)
		if (!normal && py::str(gen::digest(base.rooms[py::utf8(source)][0])) != (String)src["full_recipe_sha"]) {
			*error = "EUB typed source recipe fingerprint mismatch";
			return Dictionary();
		}
		Dictionary room = base.room(py::utf8(source), py::to_int(node["seed"]), error,
				node.has("layout_index") ? py::to_int(node["layout_index"]) : (int64_t)-1);
		if (!error->empty()) {
			return Dictionary();
		}
		Array original_route = base.manifest["route"];
		int64_t index = original_route.find(source);
		Variant old_previous = index ? original_route[index - 1] : Variant();
		Variant old_following = index + 1 < original_route.size() ? original_route[index + 1] : Variant();
		auto alias = [&](const Variant &key, bool *found) -> Variant {
			*found = true;
			if (py::eq(key, old_previous) && key.get_type() == old_previous.get_type()) {
				return node["previous"];
			}
			if (py::eq(key, old_following) && key.get_type() == old_following.get_type()) {
				return node["following"];
			}
			*found = false;
			return Variant();
		};
		Dictionary links = room["links"];
		Array lk = links.keys();
		for (int64_t i = 0; i < lk.size(); i++) {
			Dictionary link = links[lk[i]];
			if (py::truthy(pget(link, "external", Variant()))) {
				if (py::truthy(node["encounter_key"])) {
					link["requires"] = node["encounter_key"];
				}
				continue;
			}
			bool found;
			Variant destination = alias(link["destination"], &found);
			if (!found || destination.get_type() == Variant::NIL) {
				*error = "Native room navigation cannot fit typed route node " + role;
				return Dictionary();
			}
			link["destination"] = destination;
			link["entry"] = py::str(role);
			link["requires"] = node["encounter_key"];
		}
		auto rekey = [&](const Dictionary &d) {
			Dictionary out;
			Array keys = d.keys();
			for (int64_t i = 0; i < keys.size(); i++) {
				Variant key = keys[i];
				if (key == Variant("default")) {
					out[key] = d[key];
					continue;
				}
				bool found;
				Variant a = alias(key, &found);
				out[found ? a : key] = d[key];
			}
			return out;
		};
		room["entries"] = rekey(room["entries"]);
		room["anchors"] = rekey(room["anchors"]);
		Dictionary metadata = room["metadata"];
		metadata["entry_support"] = rekey(metadata["entry_support"]);
		Variant source_variant = room["variant"];
		room["role"] = py::str(role);
		room["source_role"] = source;
		room["variant"] = (String)source_variant + "-instance-" + py::str(role);
		metadata["route_node"] = py::deepcopy(node);
		metadata["content_kind"] = node["kind"];
		metadata["encounter_kind"] = node["encounter_kind"];
		metadata["encounter_key"] = node["encounter_key"];
		metadata["route_version"] = plan_doc["content_version"];
		metadata["source_geometry_sha"] = src["permanent_geometry_sha"];
		metadata["source_variant"] = source_variant;
		metadata["source_native_floor"] = metadata["floor"];
		metadata["floor"] = node["native_floor"];
		metadata["native_floor"] = node["native_floor"];
		metadata["user_room_number"] = node["number"];
		metadata["source_reuse"] = "D captured source " + source + "; SIM independent local instance, no event replay";
		Dictionary worldprops = ((Dictionary)room["world"])["worldprops_"];
		worldprops["floor_"] = node["native_floor"];
		worldprops["seed_"] = node["seed"];
		if (!metadata.has("generation")) {
			metadata["generation"] = dict({ { "mode", "capture-native-route-instance" }, { "limits", "Typed route source reuse; no geometric module assembly for this instance" } });
		}
		Dictionary generation = metadata["generation"];
		if (!generation.has("component_versions")) {
			generation["component_versions"] = dict({ { "base", pool["base_content_version"] } });
		}
		Dictionary components = generation["component_versions"];
		components["route"] = plan_doc["content_version"];
		generation["content_version"] = py::str(gen::digest(components));
		generation["seed"] = node["seed"];
		generation["geometry_sha"] = py::str(geometry_sha(room["objects"]));
		if (!secret_doc.is_empty()) {
			add_secret_entrance(room);
		}
		// (`game`: the flag as the pack was made; the kernel holds
		// retail_floors only during that command, and rooms are made later)
		if (game && !normal) {
			add_wave_telepad(room);
		}
		return room;
	}

	Dictionary room(const std::string &role, int64_t seed, std::string *error) override {
		auto f = cache.find(role);
		if (f == cache.end()) {
			Dictionary r = role == "secret" && !secret_doc.is_empty() ? secret_room(error) : materialize(role, error);
			if (!error->empty()) {
				return Dictionary();
			}
			f = cache.emplace(role, r).first;
		}
		return py::deepcopy(f->second);
	}
};

} // namespace

std::unique_ptr<Pack> make_pack(std::shared_ptr<Archive> archive, int64_t seed, std::string *error) {
	return std::make_unique<PlannedPack>(std::move(archive), seed, error);
}

std::unique_ptr<Pack> make_pack(std::shared_ptr<Archive> archive, int64_t seed, std::string *error, const NormalRun &normal) {
	return std::make_unique<PlannedPack>(std::move(archive), seed, error, &normal);
}

Dictionary wave_rules(Pack *pack) { return static_cast<PlannedPack *>(pack)->base.wave_rules; }

Dictionary wave_spawn_scene(Pack *pack) { return static_cast<PlannedPack *>(pack)->base.wave_spawn_scene; }

} // namespace eub
} // namespace fullrun
