// The Elite Lab's rooms in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// localserver/maps/etl_run/scene.py EtlRunPack, generator.py
// EtlModuleGenerator (one closed native module per exploration room, then
// rebuild_backing over wall_backing.with_wall_backing), and route.py
// EtlRoutePlanner / EtlPlannedPack. Same draws, same dict orders, same digests.

#include "fullrun_etl_gen.h"

#include "fullrun_actors.h"
#include "fullrun_gen.h"
#include "fullrun_py_random.h"

#include <godot_cpp/classes/file_access.hpp>

#include <algorithm>
#include <cmath>
#include <deque>
#include <functional>
#include <set>

using namespace godot;

namespace fullrun {
namespace etl {

namespace {

const std::string ROOT = "maps/etl_run/";
using gen::num;

Variant pget(const Dictionary &d, const char *k, const Variant &f = (int64_t)0) { return d.has(k) ? d[k] : f; }
Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}
bool fail(std::string *error, const std::string &message) {
	if (error != nullptr && error->empty()) {
		*error = message;
	}
	return false;
}
int64_t to_i(const Variant &v) { return v.get_type() == Variant::INT ? (int64_t)v : (int64_t)num(v); }

using Cell = std::pair<int64_t, int64_t>;

// wall_backing._rectangles
std::vector<std::array<int64_t, 4>> rectangles(const std::set<Cell> &cells, int64_t tile) {
	std::map<int64_t, std::vector<int64_t>> rows;
	for (auto &c : cells) {
		rows[c.second].push_back(c.first);
	}
	using Key = std::pair<int64_t, int64_t>;
	std::vector<std::pair<Key, std::array<int64_t, 4>>> active;
	std::vector<std::array<int64_t, 4>> done;
	bool has_last = false;
	int64_t last = 0;
	for (auto &[y, xs_in] : rows) {
		std::vector<int64_t> xs = xs_in;
		std::sort(xs.begin(), xs.end());
		if (has_last && y != last + 1) {
			for (auto &a : active) {
				done.push_back(a.second);
			}
			active.clear();
		}
		std::vector<std::pair<int64_t, int64_t>> runs;
		for (int64_t x : xs) {
			if (!runs.empty() && x == runs.back().second + 1) {
				runs.back().second = x;
			} else {
				runs.push_back({ x, x });
			}
		}
		std::vector<std::pair<Key, std::array<int64_t, 4>>> following;
		for (auto &[l, r] : runs) {
			Key key{ l, r };
			std::array<int64_t, 4> rect{ l, y, r - l + 1, 0 };
			for (size_t i = 0; i < active.size(); i++) {
				if (active[i].first == key) {
					rect = active[i].second;
					active.erase(active.begin() + (std::ptrdiff_t)i);
					break;
				}
			}
			rect[3] += 1;
			following.push_back({ key, rect });
		}
		for (auto &a : active) {
			done.push_back(a.second);
		}
		active = following;
		last = y;
		has_last = true;
	}
	for (auto &a : active) {
		done.push_back(a.second);
	}
	std::vector<std::array<int64_t, 4>> out;
	for (auto &r : done) {
		out.push_back({ r[0] * tile, r[1] * tile, r[2] * tile, r[3] * tile });
	}
	return out;
}

// wall_backing.with_wall_backing for the Lab (lab.wall -> lab.transition /
// lab.external, no trim, every static structure)
bool with_wall_backing(const Dictionary &objects, const std::vector<std::array<double, 4>> &protected_rects, int64_t start_id, Dictionary &result,
		Dictionary &audit, std::string *error) {
	const int64_t tile = 8192, padding = 262144, layer = 60, transition_tiles = 2;
	const String wall_vid = "lab.wall", backing_vid = "lab.external", transition_vid = "lab.transition";
	result = Dictionary();
	Array keys = objects.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		result[to_i(keys[i])] = py::deepcopy(objects[keys[i]]);
	}
	std::vector<int64_t> structures;
	Array rk = result.keys();
	for (int64_t i = 0; i < rk.size(); i++) {
		Dictionary p = result[rk[i]];
		if (p.get("vid", Variant()) == Variant(wall_vid) && py::eq(p.get("terraintype", Variant()), (int64_t)1) && !py::truthy(p.get("move", Variant())) &&
				num(pget(p, "hitpoints")) <= 0) {
			structures.push_back(rk[i]);
		}
	}
	if (structures.empty()) {
		return fail(error, "No static structural walls for backing");
	}
	std::set<Cell> solid;
	Dictionary source_rects;
	for (int64_t oid : structures) {
		Dictionary p = result[oid];
		int64_t x = to_i(pget(p, "xmp")), y = to_i(pget(p, "ymp")), w = to_i(pget(p, "wmp")), h = to_i(pget(p, "hmp"));
		if (w <= 0 || h <= 0 || py::mod(x, tile) || py::mod(y, tile) || py::mod(w, tile) || py::mod(h, tile)) {
			return fail(error, "Structural wall " + std::to_string(oid) + " is not aligned to tile_size 8192");
		}
		Array r;
		r.push_back(x);
		r.push_back(y);
		r.push_back(w);
		r.push_back(h);
		source_rects[oid] = r;
		for (int64_t i = py::floordiv(x, tile); i < py::floordiv(x + w, tile); i++) {
			for (int64_t j = py::floordiv(y, tile); j < py::floordiv(y + h, tile); j++) {
				solid.insert({ i, j });
			}
		}
	}
	int64_t margin = (padding + tile - 1) / tile;
	int64_t xmin = INT64_MAX, xmax = INT64_MIN, ymin = INT64_MAX, ymax = INT64_MIN;
	for (auto &c : solid) {
		xmin = std::min(xmin, c.first);
		xmax = std::max(xmax, c.first);
		ymin = std::min(ymin, c.second);
		ymax = std::max(ymax, c.second);
	}
	xmin -= margin;
	xmax += margin;
	ymin -= margin;
	ymax += margin;
	std::set<Cell> outside{ { xmin, ymin } };
	std::deque<Cell> queue{ { xmin, ymin } };
	while (!queue.empty()) {
		Cell c = queue.front();
		queue.pop_front();
		const Cell around[4] = { { c.first - 1, c.second }, { c.first + 1, c.second }, { c.first, c.second - 1 }, { c.first, c.second + 1 } };
		for (const Cell &p : around) {
			if (xmin <= p.first && p.first <= xmax && ymin <= p.second && p.second <= ymax && !solid.count(p) && !outside.count(p)) {
				outside.insert(p);
				queue.push_back(p);
			}
		}
	}
	std::set<Cell> protected_cells;
	for (auto &r : protected_rects) {
		double x = r[0], y = r[1], w = r[2], h = r[3];
		Cell center{ (int64_t)std::floor((x + w / 2) / tile), (int64_t)std::floor((y + h / 2) / tile) };
		if (outside.count(center)) {
			return fail(error, "Structural exterior reaches protected playable center");
		}
		for (int64_t i = (int64_t)std::floor(x / tile); i < (int64_t)std::ceil((x + w) / tile); i++) {
			for (int64_t j = (int64_t)std::floor(y / tile); j < (int64_t)std::ceil((y + h) / tile); j++) {
				protected_cells.insert({ i, j });
			}
		}
	}
	int64_t skipped = 0;
	for (auto &c : protected_cells) {
		if (outside.erase(c)) {
			skipped += 1;
		}
	}
	auto touches = [](const Cell &p, const std::set<Cell> &set) {
		return set.count({ p.first - 1, p.second }) || set.count({ p.first + 1, p.second }) || set.count({ p.first, p.second - 1 }) ||
				set.count({ p.first, p.second + 1 });
	};
	std::set<Cell> transition;
	for (auto &p : outside) {
		if (touches(p, solid)) {
			transition.insert(p);
		}
	}
	for (int64_t t = 0; t < std::max((int64_t)0, transition_tiles - 1); t++) {
		std::set<Cell> previous = transition;
		for (auto &p : outside) {
			if (!previous.count(p) && touches(p, previous)) {
				transition.insert(p);
			}
		}
	}
	std::set<Cell> deep;
	for (auto &p : outside) {
		if (!transition.count(p)) {
			deep.insert(p);
		}
	}
	int64_t oid = std::max(gen::max_key(result) + 1, std::max(start_id, (int64_t)1));
	Array added;
	std::pair<String, const std::set<Cell> *> groups[2] = { { transition_vid, &transition }, { backing_vid, &deep } };
	for (auto &g : groups) {
		for (auto &r : rectangles(*g.second, tile)) {
			result[oid] = dict({ { "vid", g.first }, { "xmp", r[0] }, { "ymp", r[1] }, { "wmp", r[2] }, { "hmp", r[3] }, { "terraintype", (int64_t)1 },
					{ "isinternal", true }, { "boundsworld", false }, { "draw", true }, { "z", layer } });
			added.push_back(oid);
			oid += 1;
		}
	}
	Array structural, excluded;
	std::vector<int64_t> sorted_structures = structures;
	std::sort(sorted_structures.begin(), sorted_structures.end());
	for (int64_t s : sorted_structures) {
		structural.push_back(s);
	}
	std::vector<int64_t> dynamic;
	rk = result.keys();
	for (int64_t i = 0; i < rk.size(); i++) {
		Dictionary p = result[rk[i]];
		if (p.get("vid", Variant()) == Variant(wall_vid) && (py::truthy(p.get("move", Variant())) || num(pget(p, "hitpoints")) > 0)) {
			dynamic.push_back(rk[i]);
		}
	}
	std::sort(dynamic.begin(), dynamic.end());
	for (int64_t d : dynamic) {
		excluded.push_back(d);
	}
	Array wall_vids;
	wall_vids.push_back(wall_vid);
	audit = dict({ { "policy", "USER wall depth; SIM sealed-exterior fill on captured static geometry" }, { "tile_size_mp", tile }, { "padding_mp", margin * tile },
			{ "wall_vids", wall_vids }, { "backing_vid", backing_vid }, { "transition_vid", transition_vid }, { "trim_vid", Variant() }, { "layer", layer },
			{ "source_wall_rects", source_rects }, { "structural_ids", structural }, { "excluded_dynamic_wall_ids", excluded },
			{ "transition_cells", (int64_t)transition.size() }, { "deep_cells", (int64_t)deep.size() }, { "protected_cells_skipped", skipped },
			{ "added_ids", added }, { "innerFacesPreserved", true }, { "boundsworld", false } });
	return true;
}

// generator.rebuild_backing
bool rebuild_backing(Dictionary &room, std::string *error) {
	Dictionary objects = room["objects"];
	Dictionary creators = room["creators"];
	Dictionary metadata = room["metadata"];
	Dictionary old = metadata["wallBacking"];
	Array old_added = old["added_ids"];
	for (int64_t i = 0; i < old_added.size(); i++) {
		objects.erase(to_i(old_added[i]));
		creators.erase(to_i(old_added[i]));
	}
	Array footprint = metadata["spawn_footprint_mp"];
	double fw = num(footprint[0]), fh = num(footprint[1]);
	std::vector<std::array<double, 4>> protected_rects;
	Array keys = objects.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Dictionary p = objects[keys[i]];
		String vid = p.get("vid", "");
		if (py::truthy(p.get("spawn", Variant())) || vid.contains("door") || vid.contains("gate") || vid == "lobbyportal") {
			double x = num(pget(p, "xmp")), y = num(pget(p, "ymp")), w = num(pget(p, "wmp")), h = num(pget(p, "hmp"));
			if (w && h) {
				protected_rects.push_back({ x, y, w, h });
			} else {
				protected_rects.push_back({ x - fw / 2, y - fh, fw, fh });
			}
		}
	}
	Dictionary filled, audit;
	if (!with_wall_backing(objects, protected_rects, gen::max_key(objects) + 1, filled, audit, error)) {
		return false;
	}
	Array added = audit["added_ids"];
	for (int64_t i = 0; i < added.size(); i++) {
		((Dictionary)filled[added[i]])["isinternal"] = false;
	}
	Array structural = audit["structural_ids"];
	for (int64_t i = 0; i < structural.size(); i++) {
		Dictionary p = filled[structural[i]];
		p["isinternal"] = false;
		p["draw"] = true;
		p["z"] = (int64_t)60;
	}
	audit["trim_vid"] = Variant();
	audit["externalFloodSeed"] = false;
	audit["role"] = room["role"];
	audit["materialRule"] = "D native lab5-to4-to1; exterior geometry SIM; no outertrim/internal exterior seed";
	room["objects"] = filled;
	metadata["wallBacking"] = audit;
	return true;
}

// generator.EtlModuleGenerator
class ModuleGenerator {
public:
	Dictionary data;

	bool load(Archive &archive, std::string *error) {
		data = py::deepcopy(archive.json(ROOT + "modules/pool.json"));
		Dictionary semantic = data.duplicate(false);
		semantic.erase("content_version");
		if (py::str(gen::digest(semantic)) != (String)data["content_version"]) {
			return fail(error, "ETL native module pool fingerprint mismatch");
		}
		return true;
	}

	Dictionary generate(Dictionary room, int64_t seed, std::string *error) {
		String role = room.has("source_role") ? (String)room["source_role"] : (String)room["role"];
		Dictionary recipes = data["recipes"];
		if (!recipes.has(role)) {
			if (role == "mid" || role == "boss" || role == "bulkhead_1" || role == "bulkhead_2") {
				((Dictionary)room["metadata"])["generation"] =
						dict({ { "mode", "protected-native-fixed-room" }, { "geometry_changed", false }, { "content_version", data["content_version"] } });
				return room;
			}
			fail(error, "ETL exploration source has no verified native module recipe: " + py::utf8(role));
			return Dictionary();
		}
		Variant expected = ((Dictionary)data["source_recipe_sha"])[role];
		if (py::str(gen::digest(room)) != (String)expected) {
			fail(error, "ETL native module base source fingerprint mismatch: " + py::utf8(role));
			return Dictionary();
		}
		PyRandom rng;
		rng.seed_bytes("etl-native-modules-v1:" + std::to_string(seed) + ":" + py::utf8(role));
		Array slots = recipes[role];
		if (slots.is_empty()) {
			fail(error, "ETL native module recipe is empty: " + py::utf8(role));
			return Dictionary();
		}
		Dictionary slot = slots[rng.choice_index(slots.size())];
		Array choices = slot["choices"];
		Dictionary module = ((Dictionary)data["modules"])[choices[rng.choice_index(choices.size())]];
		std::set<int64_t> removed;
		Array rids = slot["remove_ids"];
		for (int64_t i = 0; i < rids.size(); i++) {
			removed.insert(to_i(rids[i]));
		}
		Dictionary objects = room["objects"], creators = room["creators"];
		int64_t start = gen::max_key(objects) + 1000;
		Dictionary module_objects = module["objects"];
		Array mk = module_objects.keys();
		Dictionary mapping;
		for (int64_t j = 0; j < mk.size(); j++) {
			mapping[(int64_t)String(mk[j]).to_int()] = start + j + 1;
		}
		for (int64_t r : removed) {
			objects.erase(r);
			creators.erase(r);
		}
		Array bbox = slot["bbox"];
		int64_t dx = to_i(bbox[0]), dy = to_i(bbox[1]);
		for (int64_t j = 0; j < mk.size(); j++) {
			objects[mapping[(int64_t)String(mk[j]).to_int()]] = gen::relocate(module_objects[mk[j]], dx, dy, mapping, error);
		}
		Dictionary module_creators = pget(module, "creators", Dictionary());
		Array ck = module_creators.keys();
		for (int64_t j = 0; j < ck.size(); j++) {
			creators[mapping[(int64_t)String(ck[j]).to_int()]] = mapping[to_i(module_creators[ck[j]])];
		}
		if (!error->empty() || !rebuild_backing(room, error)) {
			return Dictionary();
		}
		Dictionary filled = room["objects"];
		Dictionary metadata = room["metadata"];
		int64_t top = gen::max_key(filled);
		metadata["max_objid"] = top;
		metadata["dynamic_id_start"] = top + 1000;
		std::vector<int64_t> rs(removed.begin(), removed.end());
		Array removed_ids;
		for (int64_t r : rs) {
			removed_ids.push_back(r);
		}
		Array replacements;
		replacements.push_back(dict({ { "slot", slot["id"] }, { "donor", module["id"] }, { "source", module["source"] }, { "mapping", mapping },
				{ "removed_ids", removed_ids }, { "bbox", bbox } }));
		metadata["generation"] = dict({ { "mode", "native-closed-module-replacement" }, { "seed", seed }, { "content_version", data["content_version"] },
				{ "geometry_changed", !py::eq(slot["geometry_sha"], module["geometry_sha"]) }, { "replacements", replacements },
				{ "evidence", "D complete native Props/creator/MOVE closure; FIT exact collar/IC+WF occupancy and foot interfaces; SIM slot/donor choice" },
				{ "limits", "One internal native module per room; no recovered Lua probabilities/branching policy; native traversal/TileMap acceptance pending" } });
		return room;
	}
};

// scene.EtlRunPack
class BasePack {
public:
	Dictionary manifest;
	Variant templates, variants;
	std::map<std::string, Array> rooms;
	bool generate = false;
	ModuleGenerator generator;

	bool load(Archive &archive, std::string *error) {
		manifest = archive.json(ROOT + "scene.json");
		templates = archive.json(ROOT + "dynamic-templates.json");
		variants = archive.json(ROOT + "dynamic-template-variants.json");
		Dictionary r = manifest["rooms"];
		Array roles = r.keys();
		for (int64_t i = 0; i < roles.size(); i++) {
			Array paths = r[roles[i]], list;
			for (int64_t j = 0; j < paths.size(); j++) {
				list.push_back(archive.json(ROOT + py::utf8(paths[j])));
			}
			rooms[py::utf8(roles[i])] = list;
		}
		if (retail_floors && !add_retail_floors(error)) {
			return false;
		}
		if (retail_floors) {
			add_retail_templates();
		}
		Dictionary config = archive.has(ROOT + "modules/enabled.json") ? (Dictionary)archive.json(ROOT + "modules/enabled.json") : Dictionary();
		generate = py::truthy(pget(config, "enabled", false));
		if (generate) {
			if (!generator.load(archive, error)) {
				return false;
			}
			if (!py::eq(pget(config, "content_version", Variant()), generator.data["content_version"])) {
				return fail(error, "ETL module enabled/pool version mismatch");
			}
		}
		return true;
	}

	// In game only (retail_floors; the worker transcripts never send it, and
	// the kernel holds the flag only while the run is constructed, which is
	// when this pack loads). USER-STATED (2026-11-04/09): "use the data I've
	// collected ... to make improvements"; the floors the user recorded on the
	// live Elite Toxic Lab (native elite capture SBETL001;
	// research/tools/efb_retail/export_etl_floors.py writes them, cleaned of
	// what other players had done to them, research/docs/
	// FULL_RUN_IMPROVEMENTS_2026-11-09.md) join the source rooms whose part of
	// the typed route they play. Index 0 stays the reference's room (the typed
	// pool's fingerprint is of it).
	// In game only: the risers the zombiespawners make there
	// (with_retail_templates below).
	void add_retail_templates() { templates = with_retail_templates(templates); }

	std::set<std::string> retail_variants;
	bool add_retail_floors(std::string *error) {
		const String path = "res://data/world/etl_run/retail-floors.json.gz";
		if (!FileAccess::file_exists(path)) {
			return true;
		}
		PackedByteArray raw = FileAccess::get_file_as_bytes(path).decompress_dynamic(-1, FileAccess::COMPRESSION_GZIP);
		std::string parse_error;
		Variant data = py::json_loads(raw, &parse_error);
		if (!parse_error.empty() || data.get_type() != Variant::DICTIONARY) {
			return fail(error, "etl_run retail floors: " + (parse_error.empty() ? std::string("not an object") : parse_error));
		}
		Dictionary by_role = ((Dictionary)data).get("rooms", Dictionary());
		Array roles = by_role.keys();
		for (int64_t i = 0; i < roles.size(); i++) {
			std::string role = py::utf8(roles[i]);
			if (role == "mid" || role == "boss" || rooms.find(role) == rooms.end()) {
				continue;
			}
			Array list = by_role[roles[i]];
			for (int64_t j = 0; j < list.size(); j++) {
				Dictionary row = list[j];
				retail_variants.insert(py::utf8(row["variant"]));
				rooms[role].push_back(row);
			}
		}
		return true;
	}

	// layout: an index into the source's rooms the typed route assigned
	// (retail_floors only, PlannedPack::assign_layouts); -1: seed % n as the
	// reference does
	Dictionary room(const std::string &role, int64_t seed, std::string *error, int64_t layout = -1) {
		Array list = rooms[role];
		int64_t index = layout >= 0 ? layout % (int64_t)list.size() : py::mod(seed, (int64_t)list.size());
		Dictionary result = py::deepcopy(list[index]);
		for (const char *field : { "objects", "links", "switches", "creators" }) {
			result[field] = gen::int_keys(pget(result, field, Dictionary()));
		}
		// (get, not []: a reference room has no variant, and [] would add one
		// and change the module generator's fingerprint of it)
		if (!retail_variants.empty() && retail_variants.count(py::utf8(result.get("variant", "")))) {
			// a recorded retail room is used as recorded (its wall backing is
			// already the reference rule's; no module replacement)
			return result;
		}
		return generate ? generator.generate(result, seed, error) : result;
	}
};

// route.EtlRoutePlanner + EtlPlannedPack
class PlannedPack : public Pack {
public:
	BasePack base;
	Dictionary pool, policy, plan_doc;
	std::map<std::string, Dictionary> cache;

	PlannedPack(std::shared_ptr<Archive> a, int64_t seed, std::string *error) {
		archive = std::move(a);
		// the Elite run (the barricade code builds horizontal barricades only
		// here: normal TL, which shares the ETL rooms' code, never does)
		elite = true;
		if (!base.load(*archive, error)) {
			return;
		}
		pool = archive->json(ROOT + "route-pool.json");
		policy = archive->json(ROOT + "route-policy.json");
		Dictionary semantic = pool.duplicate(false);
		semantic.erase("content_version");
		if (py::str(gen::digest(semantic)) != (String)pool["content_version"]) {
			fail(error, "ETL typed route pool fingerprint mismatch");
			return;
		}
		if (!py::truthy(pget(policy, "enabled", false))) {
			fail(error, "ETL untyped routes are not ported");
			return;
		}
		make_plan(seed);
		if (base.generate) {
			plan_doc["content_version"] = py::str(gen::digest(dict({ { "route", plan_doc["content_version"] }, { "modules", base.generator.data["content_version"] } })));
		}
	}

	void make_plan(int64_t seed) {
		PyRandom rng;
		rng.seed_bytes("etl-typed-route-v1:" + std::to_string(seed));
		Array counts = policy["post_mid_counts"];
		int64_t post = to_i(counts[rng.choice_index(counts.size())]);
		Array fixed = policy["fixed_pattern_sources"];
		struct Spec {
			std::string role, kind;
			Variant source;
			bool post_mid = false;
			int64_t layout = -1;
		};
		std::vector<Spec> specs;
		specs.push_back({ "entry", "entrance", "entry" });
		specs.push_back({ "room_02_fixed_pattern", "fixed-pattern", fixed[rng.choice_index(fixed.size())] });
		specs.push_back({ "room_03_exploration", "exploration", "sector_2" });
		specs.push_back({ "room_04_fixed_pattern", "fixed-pattern", fixed[rng.choice_index(fixed.size())] });
		specs.push_back({ "room_05_exploration", "exploration", "sector_3" });
		specs.push_back({ "mid", "mid", "mid" });
		Array post_sources = policy["post_mid_sources"];
		for (int64_t i = 0; i < post; i++) {
			int64_t number = 7 + i;
			bool last = i == post - 1;
			std::string kind = last ? "approach" : "exploration";
			char buffer[64];
			std::snprintf(buffer, sizeof buffer, "room_%02lld_%s", (long long)number, kind.c_str());
			specs.push_back({ buffer, kind, last ? Variant("final_approach") : post_sources[rng.choice_index(post_sources.size())], !last });
		}
		specs.push_back({ "boss", "boss", "boss" });
		if (retail_floors) {
			// In game only (the worker transcripts never send retail_floors):
			// no room twice in one run where the pools allow. Every ETL source
			// has one room, and the reference draws rooms 2 and 4 from
			// {bulkhead_1, bulkhead_2} and each post-mid room from {sector_4,
			// sector_5} independently, so half the runs played one bulkhead
			// room twice (fullrun_etl_gen make_plan). INFERRED: retail builds
			// each floor anew. Each list is dealt as shuffled rounds (every
			// source once before any repeats), from its own seeded stream so
			// the route's other draws are unchanged.
			PyRandom layouts;
			layouts.seed_bytes("etl-route-layouts-v1:" + std::to_string(seed));
			auto deal = [&](const Array &sources, const std::function<bool(const Spec &)> &takes) {
				std::vector<int64_t> bag;
				for (Spec &spec : specs) {
					if (!takes(spec)) {
						continue;
					}
					if (bag.empty()) {
						for (int64_t i = 0; i < sources.size(); i++) {
							bag.push_back(i);
						}
						layouts.shuffle_indices(bag);
					}
					spec.source = sources[bag.back()];
					bag.pop_back();
				}
			};
			deal(fixed, [](const Spec &spec) { return spec.kind == "fixed-pattern"; });
			deal(post_sources, [](const Spec &spec) { return spec.post_mid; });
			// MEASURED (2026-11-15 captures: 4 runs, all 8 bulkhead rooms
			// entered fresh): retail's room 2 is always the lab.display1
			// bulkhead room (bulkhead_1) and room 4 the lab.display2 one
			// (bulkhead_2); the deal above stays so the post-mid draws keep
			// their stream.
			for (Spec &spec : specs) {
				if (spec.role == "room_02_fixed_pattern" || spec.role == "room_04_fixed_pattern") {
					spec.source = spec.role == "room_02_fixed_pattern" ? "bulkhead_1" : "bulkhead_2";
				}
			}
			// The recorded retail rooms (BasePack::add_retail_floors) give a
			// source several rooms; the reference picks one by the node seed,
			// so two post-mid nodes on one source could play one room twice.
			// Each node of a source with several rooms takes one it has not
			// had yet in this run (uniformly; any once all are used), from
			// its own stream so the draws above are unchanged. A pure
			// function of the run seed: every kernel of the run (the host's
			// generator and each AI bridge) builds the same rooms.
			PyRandom rooms_rng;
			rooms_rng.seed_bytes("etl-route-rooms-v1:" + std::to_string(seed));
			std::map<std::string, std::vector<int64_t>> unused;
			for (Spec &spec : specs) {
				std::string source = py::utf8(spec.source);
				int64_t count = base.rooms.count(source) ? (int64_t)base.rooms[source].size() : 0;
				if (count < 2) {
					continue;
				}
				std::vector<int64_t> &left = unused[source];
				if (left.empty()) {
					for (int64_t i = 0; i < count; i++) {
						left.push_back(i);
					}
				}
				size_t k = (size_t)rooms_rng.choice_index((int64_t)left.size());
				spec.layout = left[k];
				left.erase(left.begin() + (std::ptrdiff_t)k);
			}
		}
		Array nodes;
		for (size_t i = 0; i < specs.size(); i++) {
			const Spec &s = specs[i];
			int64_t number = (int64_t)i + 1;
			Variant encounter = s.kind == "fixed-pattern" ? Variant("bulkhead_switch") : (s.kind == "mid" || s.kind == "boss") ? Variant(py::str(s.kind)) : Variant();
			nodes.push_back(dict({ { "role", py::str(s.role) }, { "number", number }, { "native_floor", number - 1 }, { "kind", py::str(s.kind) }, { "source_role", s.source },
					{ "seed", room_seed(seed, s.role) }, { "encounter_kind", encounter },
					{ "encounter_key", encounter.get_type() != Variant::NIL ? Variant(py::str("encounter:" + s.role)) : Variant() },
					{ "evidence", "USER2/4 fixed patterns and2..4 maps afterMid; D current compiled native source; SIM exact length/template choices" } }));
			if (s.layout >= 0) {
				((Dictionary)nodes[nodes.size() - 1])["layout_index"] = s.layout;
			}
		}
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
		plan_doc = dict({ { "schema", "etl-typed-route-v1" }, { "seed", seed }, { "post_mid_count", post }, { "route", route }, { "nodes", by_role },
				{ "pool_version", pool["content_version"] },
				{ "evidence", dict({ { "USER", "One-based rooms2/4 fixed-pattern pool; Mid then2..4 maps beforeBoss" },
									  { "D", "Current recorded prefix1..5 andMid6 retained; all room geometry/Props from this confirmed run" },
									  { "SIM", "Uniform2/3/4 post-Mid count; equal fixed-pattern pool choice; seeded independent sector4/5 reuse; final native approach retained" } }) },
				{ "limits", "Existing native whole-room sources are recombined. This typed route does not claim recovered original weights or complete modular generation." } });
		plan_doc["content_version"] = py::str(gen::digest(
				dict({ { "pool", pool["content_version"] }, { "policy", policy }, { "adapter", py::str(gen::sha256_file(*archive, "localserver/maps/etl_run/route.py")) } })));
	}

	Array room_names() const override { return plan_doc["route"]; }
	Variant plan() const override { return plan_doc; }
	Variant dynamic_templates() const override { return base.templates; }

	// EtlRoutePlanner.materialize
	Dictionary materialize(const std::string &role, std::string *error) {
		Dictionary node = ((Dictionary)plan_doc["nodes"])[py::str(role)];
		String source = node["source_role"];
		Dictionary src = ((Dictionary)pool["sources"])[source];
		if (py::str(gen::digest(base.rooms[py::utf8(source)][0])) != (String)src["recipe_sha"]) {
			fail(error, "ETL typed route source changed: " + py::utf8(source));
			return Dictionary();
		}
		Dictionary room = base.room(py::utf8(source), py::to_int(node["seed"]), error,
				node.has("layout_index") ? py::to_int(node["layout_index"]) : (int64_t)-1);
		if (!error->empty()) {
			return Dictionary();
		}
		Variant retail_variant = !base.retail_variants.empty() && base.retail_variants.count(py::utf8(room.get("variant", ""))) ? room["variant"] : Variant();
		Array original = base.manifest["route"];
		int64_t index = original.find(source);
		Variant old_previous = index ? original[index - 1] : Variant();
		Variant old_following = index + 1 < original.size() ? original[index + 1] : Variant();
		auto alias = [&](const Variant &key, bool *found) -> Variant {
			*found = true;
			if (key.get_type() == old_previous.get_type() && key == old_previous) {
				return node["previous"];
			}
			if (key.get_type() == old_following.get_type() && key == old_following) {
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
				if (py::truthy(pget(link, "requires", Variant())) && py::truthy(node["encounter_key"])) {
					link["requires"] = node["encounter_key"];
				}
				continue;
			}
			bool found;
			Variant destination = alias(link["destination"], &found);
			if (!found || destination.get_type() == Variant::NIL) {
				fail(error, "ETL native door does not fit route node " + role);
				return Dictionary();
			}
			link["destination"] = destination;
			link["entry"] = py::str(role);
			Variant requires = pget(link, "requires", Variant());
			if (requires == Variant("bulkhead_switch")) {
				link["requires"] = node["encounter_key"];
			} else if (requires == Variant("mid_cleared")) {
				link["requires"] = "encounter:mid";
			}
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
		for (const char *field : { "entries", "anchors" }) {
			if (room.has(field)) {
				room[field] = rekey(room[field]);
			}
		}
		Dictionary metadata = room["metadata"];
		for (const char *field : { "entry_details", "entry_support" }) {
			if (metadata.has(field)) {
				metadata[field] = rekey(metadata[field]);
			}
		}
		Dictionary world = room["world"];
		Dictionary source_props = py::deepcopy(world["worldprops_"]);
		room["role"] = py::str(role);
		room["source_role"] = source;
		room["variant"] = ((String)src["recipe_sha"]).substr(0, 16) + "-" + py::str(role);
		if (retail_variant.get_type() != Variant::NIL) {
			// the recorded room this instance plays (efb_retail_floors_verify)
			room["variant"] = (String)retail_variant + "-instance-" + py::str(role);
			metadata["source_variant"] = retail_variant;
		}
		metadata["source_role"] = source;
		metadata["route_node"] = py::deepcopy(node);
		metadata["content_kind"] = node["kind"];
		metadata["encounter_kind"] = node["encounter_kind"];
		metadata["encounter_key"] = node["encounter_key"];
		metadata["route_version"] = plan_doc["content_version"];
		metadata["source_worldprops"] = source_props;
		metadata["source_native_seed"] = source_props.get("seed_", Variant());
		metadata["source_native_floor"] = source_props.get("floor_", Variant());
		metadata["local_seed"] = node["seed"];
		metadata["native_floor"] = node["native_floor"];
		metadata["user_room_number"] = node["number"];
		metadata["source_recipe_sha"] = src["recipe_sha"];
		if (!metadata.has("generation")) {
			metadata["generation"] = dict({ { "mode", "typed-native-room-route" }, { "geometry_changed", false },
					{ "evidence", "SIM room selection; all original native body/terrain/creator/MOVE fields retained" } });
		}
		((Dictionary)metadata["generation"])["typed_route_version"] = plan_doc["content_version"];
		Dictionary worldprops = world["worldprops_"];
		worldprops["seed_"] = node["seed"];
		worldprops["floor_"] = node["native_floor"];
		return room;
	}

	Dictionary room(const std::string &role, int64_t seed, std::string *error) override {
		auto f = cache.find(role);
		if (f == cache.end()) {
			Dictionary r = materialize(role, error);
			if (!error->empty()) {
				return Dictionary();
			}
			f = cache.emplace(role, r).first;
		}
		return py::deepcopy(f->second);
	}
};

} // namespace

// MEASURED: the risers' create props in the 2026-11-15 captures
// (20261115-143645; 157 + 19 creates, all alike)
Variant with_retail_templates(const Variant &templates) {
	Dictionary t = py::deepcopy(templates);
	t["lab.risingzombie"] = dict({ { "blocktype", (int64_t)1 }, { "hitboxdamage", (int64_t)25 }, { "hitpoints", (int64_t)400 }, { "hmp", (int64_t)24576 },
			{ "noleech", true }, { "ownertype", (int64_t)2 }, { "removetype", (int64_t)0 }, { "vid", "lab.risingzombie" }, { "wmp", (int64_t)16384 } });
	t["lab.bigrisingzombie"] = dict({ { "blocktype", (int64_t)1 }, { "hitboxdamage", (int64_t)35 }, { "hitpoints", (int64_t)400 }, { "hmp", (int64_t)40960 },
			{ "noleech", true }, { "ownertype", (int64_t)2 }, { "removetype", (int64_t)0 }, { "soundprefix", "lab.risingzombie" },
			{ "vid", "lab.bigrisingzombie" }, { "wmp", (int64_t)24576 } });
	return t;
}

std::unique_ptr<Pack> make_pack(std::shared_ptr<Archive> archive, int64_t seed, std::string *error) {
	return std::make_unique<PlannedPack>(std::move(archive), seed, error);
}

} // namespace etl
} // namespace fullrun
