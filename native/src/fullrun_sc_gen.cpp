// The Star Cathedral's level generation in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// localserver/maps/sc_run catalogue.py ScContent, generator.py ScRoomGenerator,
// monks.py MonkPopulation, directed.py (door-graph growth), layout.py (ports,
// guardians, embed, the planarity count validate() records) and scene.py
// ScRunPack. Checks that only re-verify the compiled content (fingerprints,
// seam/partition proofs, validate()'s raises) are not repeated: the archive is
// fixed, and Python raises on none of it for any seed.

#include "fullrun_sc_gen.h"
#include <mutex>

#include "fullrun_actors.h"
#include "fullrun_efb_live.h"
#include "fullrun_gen.h"
#include "fullrun_py_random.h"
#include "fullrun_snapshot.h"

#include <godot_cpp/classes/file_access.hpp>

#include <algorithm>
#include <cmath>
#include <deque>
#include <functional>
#include <map>
#include <set>

using namespace godot;

namespace fullrun {
namespace sc {

namespace {

using gen::num;

const char *ROOT = "maps/sc_run/";
const char *SCHEMA = "sc-native-corridor-assembly-v1";
const std::vector<std::string> MIDS = { "sctask01", "sctask02", "sctask03", "sctask04" };
const std::map<std::string, std::string> ENCOUNTERS = { { "sctask01", "patriarch" }, { "sctask02", "jump" }, { "sctask03", "bonesaw" },
	{ "sctask04", "hive" } };
const std::vector<std::string> FIXED = { "scmid01", "scmid02", "scmid03", "scmid04", "scmid05", "scmid11", "scmid17", "scmid18" };
const std::vector<std::string> THREE_PORT = { "scmid13", "scmid14", "scmid15", "scmid16" };
const std::vector<std::string> ORDINARY = { "scmid06", "scmid07", "scmid08", "scmid09", "scmid10", "scmid12" };
const std::vector<std::string> CHESTS = { "scend01", "scend02", "scend03", "scend04", "scend05", "scend06" };


Variant pget(const Dictionary &p, const char *k, const Variant &f = (int64_t)0) { return p.has(k) ? p[k] : f; }
Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}
Array arr(std::initializer_list<Variant> v) {
	Array a;
	for (auto &x : v) {
		a.push_back(x);
	}
	return a;
}
// Python ints stay ints: a + b over two Variants
Variant add(const Variant &a, const Variant &b) {
	if (a.get_type() == Variant::INT && b.get_type() == Variant::INT) {
		return (int64_t)a + (int64_t)b;
	}
	return num(a) + num(b);
}
Dictionary int_keyed(const Variant &v) {
	Dictionary out;
	if (v.get_type() != Variant::DICTIONARY) {
		return out;
	}
	Dictionary d = v;
	Array keys = d.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		out[py::to_int(keys[i].get_type() == Variant::STRING ? Variant(((String)keys[i]).to_int()) : keys[i])] = d[keys[i]];
	}
	return out;
}
int64_t max_key(const Dictionary &d) { return gen::max_key(d); }

// --------------------------------------------------------------- layout

// layout.ports
std::vector<Dictionary> ports(const Dictionary &recipe) {
	std::vector<Dictionary> out;
	Dictionary meta = recipe["metadata"], objects = recipe["objects"];
	Array source = pget(meta, "ports", Array());
	for (int64_t i = 0; i < source.size(); i++) {
		Dictionary p = ((Dictionary)source[i]).duplicate(false);
		int64_t id = py::to_int(p.has("id") ? p["id"] : pget(p, "objid"));
		p["id"] = id;
		Dictionary props = objects[id];
		if (!p.has("at")) {
			p["at"] = arr({ num(pget(props, "xmp")) + num(pget(props, "wmp")) / 2, num(pget(props, "ymp")) + num(pget(props, "hmp")) / 2 });
		}
		if (!p.has("entry")) {
			p["entry"] = "door:" + String::num_int64(id);
		}
		out.push_back(p);
	}
	return out;
}
bool is_core(const Dictionary &recipe, int64_t oid) {
	return String(pget((Dictionary)((Dictionary)recipe["objects"])[oid], "vid", "")).contains("coredoor");
}
double at_y(const Dictionary &p) { return num(((Array)p["at"])[1]); }
void sort_by_y(std::vector<Dictionary> &v) {
	std::stable_sort(v.begin(), v.end(), [](const Dictionary &a, const Dictionary &b) { return at_y(a) < at_y(b); });
}
// layout.four_way_sides: whether it has two ordinary doors on each side
bool four_way(const Dictionary &recipe) {
	std::vector<Dictionary> ordinary;
	for (auto &p : ports(recipe)) {
		if (p["kind"] != Variant("core")) {
			ordinary.push_back(p);
		}
	}
	if (ordinary.size() != 4) {
		return false;
	}
	for (const char *side : { "left", "right" }) {
		int n = 0;
		for (auto &p : ordinary) {
			n += p.get("side", Variant()) == Variant(side);
		}
		if (n != 2) {
			return false;
		}
	}
	return true;
}
// layout.bounds
std::array<Variant, 4> bounds(const Dictionary &recipe) {
	Dictionary meta = recipe["metadata"], objects = recipe["objects"];
	Variant value = pget(meta, "bounds", Variant());
	bool authored = false;
	std::array<Variant, 4> a;
	if (value.get_type() == Variant::DICTIONARY) {
		Dictionary b = value;
		a = { b["x"], b["y"], add(b["x"], b["w"]), add(b["y"], b["h"]) };
		authored = true;
	} else if (value.get_type() == Variant::ARRAY && ((Array)value).size() == 4) {
		Array b = value;
		a = { b[0], b[1], b[2], b[3] };
		authored = true;
	}
	Array keys = objects.keys();
	std::vector<Dictionary> rows;
	for (int64_t i = 0; i < keys.size(); i++) {
		Dictionary p = objects[keys[i]];
		Variant t = pget(p, "terraintype", Variant());
		if (t.get_type() == Variant::INT && ((int64_t)t == 1 || (int64_t)t == 2)) {
			rows.push_back(p);
		}
	}
	if (rows.empty()) {
		for (int64_t i = 0; i < keys.size(); i++) {
			rows.push_back(objects[keys[i]]);
		}
	}
	// min()/max(): the first extreme
	std::array<Variant, 4> actual;
	for (size_t i = 0; i < rows.size(); i++) {
		Variant v[4] = { pget(rows[i], "xmp"), pget(rows[i], "ymp"), add(pget(rows[i], "xmp"), pget(rows[i], "wmp")),
			add(pget(rows[i], "ymp"), pget(rows[i], "hmp")) };
		for (int k = 0; k < 4; k++) {
			if (i == 0 || (k < 2 ? num(v[k]) < num(actual[k]) : num(v[k]) > num(actual[k]))) {
				actual[k] = v[k];
			}
		}
	}
	if (!authored) {
		return actual;
	}
	std::array<Variant, 4> out;
	for (int k = 0; k < 4; k++) {
		bool take_actual = k < 2 ? num(actual[k]) < num(a[k]) : num(actual[k]) > num(a[k]);
		out[k] = take_actual ? actual[k] : a[k];
	}
	return out;
}

// layout._guardian
void guardian(Dictionary &recipe) {
	Dictionary meta = recipe["metadata"], objects = recipe["objects"];
	String tmpl = meta["template"];
	meta.erase("chest_guardian");
	Array keys = objects.keys();
	auto with_vid = [&](const char *vid) {
		std::vector<int64_t> out;
		for (int64_t i = 0; i < keys.size(); i++) {
			if (pget((Dictionary)objects[keys[i]], "vid", "") == Variant(vid)) {
				out.push_back(py::to_int(keys[i]));
			}
		}
		return out;
	};
	if (tmpl == "scend02") {
		std::vector<int64_t> tanks = with_vid("sc.tank");
		double highest = 0;
		for (size_t i = 0; i < tanks.size(); i++) {
			double y = num(pget((Dictionary)objects[tanks[i]], "ymp"));
			highest = i == 0 ? y : std::min(highest, y);
		}
		std::vector<int64_t> guards;
		for (int64_t t : tanks) {
			if (num(pget((Dictionary)objects[t], "ymp")) == highest) {
				guards.push_back(t);
			}
		}
		meta.erase("chest_reward_unresolved");
		meta.erase("guardian_candidates");
		meta["chest_guardian"] = guards.empty() ? Variant() : Variant(guards[0]);
		meta["chest_guardian_evidence"] = "USER highest authored tank triggers Chest";
		return;
	}
	std::vector<int64_t> guards = with_vid("sc.egolem");
	if (tmpl == "scend06") {
		guards = with_vid("sc.tank");
		meta["chest_guardian_evidence"] = "FIT unique captured tank; dedicated guardian rule not established";
	} else {
		meta["chest_guardian_evidence"] = "Observed unique authored sc.egolem";
	}
	meta["chest_guardian"] = guards.empty() ? Variant() : Variant(guards[0]);
}

// layout._port_rotation
std::vector<int64_t> port_rotation(const Dictionary &recipe) {
	auto b = bounds(recipe);
	double x0 = num(b[0]), y0 = num(b[1]), x1 = num(b[2]), y1 = num(b[3]);
	std::vector<std::pair<std::pair<int, double>, int64_t>> rows;
	for (auto &p : ports(recipe)) {
		Array at = p["at"];
		double x = num(at[0]), y = num(at[1]);
		String side = pget(p, "side", Variant()).get_type() == Variant::STRING ? (String)p["side"] : String();
		if (side != "top" && side != "right" && side != "bottom" && side != "left") {
			std::pair<double, const char *> d[4] = { { std::fabs(y - y0), "top" }, { std::fabs(x - x1), "right" }, { std::fabs(y - y1), "bottom" },
				{ std::fabs(x - x0), "left" } };
			auto best = d[0];
			for (auto &e : d) {
				if (e.first < best.first) {
					best = e;
				}
			}
			side = best.second;
		}
		std::pair<int, double> key = side == "top" ? std::make_pair(0, x) : side == "right" ? std::make_pair(1, y) : side == "bottom" ? std::make_pair(2, -x) : std::make_pair(3, -y);
		rows.push_back({ key, py::to_int(p["id"]) });
	}
	std::stable_sort(rows.begin(), rows.end(), [](auto &a, auto &b) { return a.first < b.first; });
	std::vector<int64_t> out;
	for (auto &r : rows) {
		out.push_back(r.second);
	}
	return out;
}

// --------------------------------------------------------------- doors

bool box_overlaps(double x, double y, double w, double h, const Dictionary &t) {
	double tx = num(pget(t, "xmp")), ty = num(pget(t, "ymp")), tw = num(pget(t, "wmp")), th = num(pget(t, "hmp"));
	return x < tx + tw && x + w > tx && y < ty + th && y + h > ty;
}

// doors.bind_triggers
void bind_triggers(Dictionary &recipe) {
	Dictionary objects = recipe["objects"], meta = recipe["metadata"];
	if (!meta.has("door_trigger_ids")) {
		meta["door_trigger_ids"] = Array();
	}
	Array ids = meta["door_trigger_ids"];
	Array source = pget(meta, "ports", Array());
	for (int64_t i = 0; i < source.size(); i++) {
		Dictionary port = source[i];
		if (port["kind"] == Variant("core")) {
			continue;
		}
		Dictionary door = objects[py::to_int(port["id"])];
		Variant x = pget(door, "xmp"), y = pget(door, "ymp"), w = pget(door, "wmp"), h = pget(door, "hmp");
		std::vector<int64_t> matches;
		for (int64_t j = 0; j < ids.size(); j++) {
			int64_t oid = py::to_int(ids[j]);
			if (!objects.has(oid)) {
				continue;
			}
			Dictionary o = objects[oid];
			if (num(pget(o, "xmp")) >= num(x) && num(pget(o, "xmp")) + num(pget(o, "wmp")) <= num(x) + num(w) &&
					py::eq(o.get("ymp", Variant()), y) && py::eq(o.get("hmp", Variant()), h)) {
				matches.push_back(oid);
			}
		}
		int64_t oid;
		if (!matches.empty()) {
			oid = matches[0];
		} else {
			oid = max_key(objects) + 1;
			int64_t half = py::floordiv(py::to_int(w), (int64_t)2);
			objects[oid] = dict({ { "xmp", port["side"] == Variant("left") ? x : Variant(py::to_int(x) + half) }, { "ymp", y }, { "wmp", half },
					{ "hmp", h }, { "draw", false } });
			ids.push_back(oid);
		}
		Dictionary t = objects[oid];
		t["trigger"] = (int64_t)255;
		t["draw"] = false;
		t.erase("treaction");
		port["trigger_id"] = oid;
	}
}

// --------------------------------------------------------------- generator

String tag_key(const Array &tag) {
	String out;
	for (int64_t i = 0; i < tag.size(); i++) {
		out += String(tag[i]) + "\x1f";
	}
	return out;
}

// eub_run.generator.face's top row, via sc_run.generator.collar: the first
// y of a merged band with any span, plus y0
std::optional<double> collar_top(const Dictionary &objects, double plane, bool left_side) {
	struct Row {
		double x0, y0, x1, y1;
		Array tag;
	};
	std::vector<Dictionary> terrain;
	Array keys = objects.keys();
	std::vector<Dictionary> probe;
	for (int64_t i = 0; i < keys.size(); i++) {
		Dictionary p = objects[keys[i]];
		Variant t = pget(p, "terraintype", Variant());
		bool solid = t.get_type() == Variant::INT && ((int64_t)t == 1 || (int64_t)t == 2);
		if (pget(p, "vid", Variant()) == Variant("sc.wall") && !solid) {
			Dictionary q = p.duplicate(false);
			q["vid"] = "@render/" + String(p["vid"]);
			q["terraintype"] = (int64_t)2;
			p = q;
			solid = true;
		}
		probe.push_back(p);
		if (solid) {
			terrain.push_back(p);
		}
	}
	if (terrain.empty()) {
		return std::nullopt;
	}
	double y0 = 0, y1 = 0;
	for (size_t i = 0; i < terrain.size(); i++) {
		double a = num(pget(terrain[i], "ymp")), b = num(pget(terrain[i], "ymp")) + num(pget(terrain[i], "hmp"));
		y0 = i == 0 ? a : std::min(y0, a);
		y1 = i == 0 ? b : std::max(y1, b);
	}
	const double TILE = 64 * 256;
	double left = left_side ? plane - TILE : plane, right = left_side ? plane : plane + TILE;
	std::vector<Row> rows;
	for (auto &p : probe) {
		Variant t = pget(p, "terraintype", Variant());
		if (!(t.get_type() == Variant::INT && ((int64_t)t == 1 || (int64_t)t == 2))) {
			continue;
		}
		double x = num(pget(p, "xmp")), y = num(pget(p, "ymp")), w = num(pget(p, "wmp")), h = num(pget(p, "hmp"));
		if (x < right && x + w > left && y < y1 && y + h > y0) {
			Array tag = arr({ pget(p, "vid", ""), p["terraintype"], pget(p, "shapetype"), pget(p, "z"), py::truthy(pget(p, "isinternal", false)) });
			rows.push_back({ std::max(x, left) - left, std::max(y, y0) - y0, std::min(x + w, right) - left, std::min(y + h, y1) - y0, tag });
		}
	}
	if (rows.empty()) {
		return std::nullopt;
	}
	std::optional<double> top;
	std::vector<String> seen;
	for (auto &r : rows) {
		String key = tag_key(r.tag);
		if (std::find(seen.begin(), seen.end(), key) != seen.end()) {
			continue;
		}
		seen.push_back(key);
		std::set<double> ys;
		for (auto &q : rows) {
			if (tag_key(q.tag) == key) {
				ys.insert(q.y0);
				ys.insert(q.y1);
			}
		}
		std::vector<double> v(ys.begin(), ys.end());
		for (size_t i = 0; i + 1 < v.size(); i++) {
			bool any = false;
			for (auto &q : rows) {
				any = any || (tag_key(q.tag) == key && q.y0 <= v[i] && q.y1 >= v[i + 1]);
			}
			if (any && (!top || v[i] < *top)) {
				top = v[i];
			}
		}
	}
	return top ? std::optional<double>(*top + y0) : std::nullopt;
}

// generator.cloud_points / translate_cloud
void cloud_points(const Variant &value, std::vector<double> &xs) {
	if (value.get_type() == Variant::ARRAY) {
		Array a = value;
		for (int64_t i = 0; i < a.size(); i++) {
			cloud_points(a[i], xs);
		}
		return;
	}
	if (value.get_type() != Variant::DICTIONARY) {
		return;
	}
	Dictionary d = value;
	Array keys = d.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Variant item = d[keys[i]];
		String k = py::to_str(keys[i]);
		if ((k == "pos_mp" || k == "point_mp") && item.get_type() == Variant::ARRAY && ((Array)item).size() == 2) {
			xs.push_back(num(((Array)item)[0]));
		} else if (k == "bounds_mp" && item.get_type() == Variant::ARRAY && ((Array)item).size() == 4) {
			xs.push_back(num(((Array)item)[0]));
			xs.push_back(num(((Array)item)[2]));
		} else {
			cloud_points(item, xs);
		}
	}
}
void translate_walk(Variant value, const Variant &dx, const Variant &dy) {
	if (value.get_type() == Variant::ARRAY) {
		Array a = value;
		for (int64_t i = 0; i < a.size(); i++) {
			translate_walk(a[i], dx, dy);
		}
	} else if (value.get_type() == Variant::DICTIONARY) {
		Dictionary d = value;
		Array keys = d.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Variant item = d[keys[i]];
			String k = py::to_str(keys[i]);
			if ((k == "pos_mp" || k == "point_mp") && item.get_type() == Variant::ARRAY && ((Array)item).size() == 2) {
				Array a = item;
				a[0] = add(a[0], dx);
				a[1] = add(a[1], dy);
			} else if (k == "bounds_mp" && item.get_type() == Variant::ARRAY && ((Array)item).size() == 4) {
				Array a = item;
				a[0] = add(a[0], dx);
				a[2] = add(a[2], dx);
				a[1] = add(a[1], dy);
				a[3] = add(a[3], dy);
			} else {
				translate_walk(item, dx, dy);
			}
		}
	}
}
Variant translate_cloud(const Variant &value, const Variant &dx, const Variant &dy) {
	Variant result = py::deepcopy(value);
	translate_walk(result, dx, dy);
	return result;
}

// generator.geometry_sha
std::string geometry_sha(const Dictionary &objects) {
	Array rows;
	Array keys = objects.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Dictionary p = objects[keys[i]];
		Variant t = pget(p, "terraintype", Variant());
		if (!(t.get_type() == Variant::INT && ((int64_t)t == 1 || (int64_t)t == 2)) || py::eq(pget(p, "ownertype", Variant()), (int64_t)2)) {
			continue;
		}
		Array r = gen::rect(p);
		rows.push_back(arr({ pget(p, "vid", ""), r[0], r[1], r[2], r[3], pget(p, "shapetype"), pget(p, "terraintype"), pget(p, "z"),
				pget(p, "isinternal", false) }));
	}
	return gen::digest(py::sorted(rows));
}

class Generator {
public:
	Dictionary data;
	std::shared_ptr<Layouts> layouts;
	// The game's own run (the init command's retail_floors, held while the
	// run is made, which is when every SC room is generated): the maze and
	// three-door rooms grow by a tight bell of door-to-door travel. Every
	// other room is drawn exactly as the reference draws it, and the worker
	// transcripts (which never send the flag) replay unchanged.
	// USER-REPORTED (2026-11-10): "the rooms are way too long sometimes";
	// USER-REQUESTED: "Perhaps we could make it a tighter normal distribution?
	// Do the same for map length"; USER-STATED: length is "the length from
	// door to door as in how long it should take a player to reach a door",
	// and "the only rooms that really are too long are mazes, and the rooms
	// that have 3 doors".
	// MEASURED (research/tools/sc_layout/door_travel.py over the recorded
	// retail rooms, sc_reference.zip maps/sc_run/rooms; free-space path between
	// door ports): two-door rooms 3,900-9,400 px; the winding ones (travel over
	// straight door distance >= 1.4: scmid03 1.54, scmid05 3.22, scmid08 1.55,
	// scmid11 1.43) of which only scmid08 is ever lengthened; the three-door
	// rooms scmid13-16 19,572 / 21,837 / 21,816 / 22,608 px. The reference
	// inserts 1-3 pieces of up to 4,000 px across their door-to-door path: over
	// 40 seeds scmid08 reached 14,778 px and the three-door rooms 26,925-30,552.
	// INFERRED (USER-REQUESTED design): those rooms' travel grows by a
	// fraction drawn from N(+5%, 3%) of their recorded travel, clipped to
	// 0-15%; the count of drawn pieces whose width (added to the path, which
	// crosses the seam) lands nearest is used, never past +15%.
	bool cap_lengths = retail_floors;
	static constexpr double GROWTH_MEAN = .05, GROWTH_SD = .03, MAX_GROWTH = .15;
	// recorded door-to-door travel, mp (door_travel.py, the recipes the pack holds)
	static double limited_travel_mp(const String &descriptor) {
		static const std::map<std::string, double> travel = { { "scmid08", 7962 }, { "scmid13", 19572 }, { "scmid14", 21837 },
			{ "scmid15", 21816 }, { "scmid16", 22608 } };
		auto f = travel.find(py::utf8(descriptor));
		return f == travel.end() ? 0. : f->second * 256;
	}

	// USER-REQUESTED (2026-11-12, via the main session): "Make the 3 door
	// split rooms in sc 25% shorter please", then "actually maybe 1/3 shorter
	// on avg plz". The three-door rooms (scmid13-16, the only SC rooms with
	// three doors) lose vertical bands: research/tools/sc_layout/
	// three_door_cuts.py finds the clean ones in each recorded room (nothing
	// but plain walls crosses either line; the solid spans either side of both
	// lines match, so the walls close wall for wall; no door, arrival or spawn
	// inside, nothing linked out of it), applies sets of them and measures
	// every door pair's travel, and keeps the enclosed sets whose mean
	// door-pair travel lands near .70 of the recorded room's (a third less
	// than the game drew before, recorded x a +5% mean growth):
	// game/data/world/sc_run/three_door_cuts.json. Here a set is drawn per
	// seed and applied: what starts in a band goes with it (enemies, ledges,
	// decor: the rest keeps its own spacing), a plain wall crossing a line is
	// clipped, what lies past a band is drawn back.
	static bool three_door(const String &descriptor) {
		return descriptor == "scmid13" || descriptor == "scmid14" || descriptor == "scmid15" || descriptor == "scmid16";
	}
	static const Dictionary &three_door_cuts() {
		static Dictionary data;
		// made once, on the first request, for every kernel: std::call_once, so
		// rooms' kernels on several threads never see it half made (main session,
		// 2026-11-22: rooms in parallel in the standalone)
		static std::once_flag data_once;
		std::call_once(data_once, [] {
			const String path = "res://data/world/sc_run/three_door_cuts.json";
			if (FileAccess::file_exists(path)) {
				std::string err;
				Variant v = py::json_loads(FileAccess::get_file_as_bytes(path), &err);
				if (err.empty() && v.get_type() == Variant::DICTIONARY) {
					data = v;
				}
			}
		});
		return data;
	}
	static bool plain_wall(const Dictionary &p) {
		Variant t = pget(p, "terraintype", Variant());
		bool kind = t.get_type() == Variant::NIL || py::eq(t, (int64_t)1);
		return pget(p, "vid", Variant()) == Variant("sc.wall") && kind && !py::truthy(pget(p, "shapetype", Variant()));
	}

	void shorten(Dictionary &room, const Array &rules, PyRandom &rng, int64_t seed, std::string *error) {
		Dictionary meta = room["metadata"];
		String descriptor = meta["template"];
		Dictionary rooms = ((Dictionary)three_door_cuts()).get("rooms", Dictionary());
		Array sets = ((Dictionary)rooms.get(descriptor, Dictionary())).get("sets", Array());
		if (sets.is_empty()) {
			meta["generation"] = dict({ { "schema", SCHEMA }, { "mode", "unchanged-native" }, { "seed", seed },
					{ "reason", "Game: no measured cut set for this three-door room (three_door_cuts.json)" }, { "content_version", data["content_version"] } });
			return;
		}
		Dictionary set = sets[rng.randrange((int64_t)sets.size())];
		Array cut_rows = set["cuts"];
		std::vector<std::pair<double, double>> cut;
		for (int64_t i = 0; i < cut_rows.size(); i++) {
			Array c = cut_rows[i];
			cut.push_back({ num(c[0]), num(c[1]) });
		}
		// from the right, so each cut's own coordinates still hold
		std::sort(cut.begin(), cut.end(), [](const auto &l, const auto &r) { return l.first > r.first; });
		Dictionary objects = room["objects"];
		Dictionary creators = pget(room, "creators", Dictionary());
		Array ports = pget(meta, "ports", Array());
		Dictionary entries = room["entries"];
		Array removed_ids, cuts;
		double removed = 0;
		for (const auto &[a, b] : cut) {
			int64_t width = (int64_t)(b - a);
			Array keys = objects.keys();
			for (int64_t i = 0; i < keys.size(); i++) {
				Dictionary p = objects[keys[i]];
				double x = num(pget(p, "xmp")), x1 = x + num(pget(p, "wmp"));
				if (plain_wall(p) && x < a && a < x1) {
					// crosses a: its left part stays, its part past b closes up to it
					p["wmp"] = (int64_t)((a - x) + std::max(0.0, x1 - b));
				} else if (plain_wall(p) && a <= x && x < b && b < x1) {
					p["xmp"] = (int64_t)a;
					p["wmp"] = (int64_t)(x1 - b);
				} else if (a <= x && x < b) {
					objects.erase(keys[i]);
					removed_ids.push_back(keys[i]);
				} else if (x >= b) {
					Dictionary identity;
					identity[keys[i]] = keys[i];
					objects[keys[i]] = gen::relocate(p, -width, 0, identity, error);
				}
			}
			for (int64_t i = 0; i < ports.size(); i++) {
				Dictionary port = ports[i];
				Array at = port["at"], bounds = port["bounds"];
				if (num(at[0]) >= b) {
					at[0] = add(at[0], -width);
					bounds[0] = add(bounds[0], -width);
					bounds[2] = add(bounds[2], -width);
				}
			}
			Array ek = entries.keys();
			for (int64_t i = 0; i < ek.size(); i++) {
				Array e = entries[ek[i]];
				if (num(e[0]) >= b) {
					e[0] = add(e[0], -width);
				}
			}
			Array spawn = room["spawn"];
			if (num(spawn[0]) >= b) {
				spawn[0] = add(spawn[0], -width);
			}
			Array emitters = pget(meta, "sc_wraith_emitters", Array()), moved;
			for (int64_t i = 0; i < emitters.size(); i++) {
				std::vector<double> xs;
				cloud_points(emitters[i], xs);
				if (xs.empty()) {
					moved.push_back(emitters[i]);
					continue;
				}
				double lo = *std::min_element(xs.begin(), xs.end()), hi = *std::max_element(xs.begin(), xs.end());
				if (lo >= b) {
					moved.push_back(translate_cloud(emitters[i], -width, (int64_t)0));
				} else if (!(lo >= a && hi < b)) {
					moved.push_back(emitters[i]);
				}
			}
			meta["sc_wraith_emitters"] = moved;
			removed += width;
			cuts.push_back(arr({ (int64_t)a, (int64_t)b }));
		}
		// what pointed at a removed object goes with it
		std::set<int64_t> gone;
		for (int64_t i = 0; i < removed_ids.size(); i++) {
			gone.insert(py::to_int(removed_ids[i]));
		}
		Array ck = creators.keys();
		for (int64_t i = 0; i < ck.size(); i++) {
			if (gone.count(py::to_int(ck[i])) || gone.count(py::to_int(creators[ck[i]]))) {
				creators.erase(ck[i]);
			}
		}
		for (const char *field : { "sc_surn_counts", "sc_mledge_velocity", "sc_skeleton_source_ids" }) {
			Dictionary values = pget(meta, field, Dictionary());
			Array vk = values.keys();
			for (int64_t i = 0; i < vk.size(); i++) {
				if (gone.count(py::to_int(String(py::to_str(vk[i])).to_int()))) {
					values.erase(vk[i]);
				}
			}
		}
		finish(room, objects, seed, dict({ { "schema", SCHEMA }, { "mode", "three-door-shortened" }, { "seed", seed },
				{ "content_version", data["content_version"] }, { "geometry_sha", py::str(geometry_sha(objects)) },
				{ "cuts_mp", cuts }, { "removed_mp", (int64_t)removed }, { "measured_travel_ratio", set.get("ratio", Variant()) },
				{ "removed_ids", removed_ids },
				{ "reason", "USER-REQUESTED 2026-11-12: the three-door rooms a third shorter (measured cut sets, three_door_cuts.json)" } }));
	}

	// the room's bounds, ids, seed, generation and world objects after a change
	void finish(Dictionary &room, Dictionary &objects, int64_t seed, const Dictionary &generation) {
		Dictionary meta = room["metadata"];
		std::string err;
		Array ok = objects.keys();
		std::array<Variant, 4> b;
		bool first = true;
		for (int64_t i = 0; i < ok.size(); i++) {
			Dictionary p = objects[ok[i]];
			Variant t = pget(p, "terraintype", Variant());
			if (!(t.get_type() == Variant::INT && ((int64_t)t == 1 || (int64_t)t == 2))) {
				continue;
			}
			Array r = gen::rect(p);
			Variant v[4] = { r[0], r[1], add(r[0], r[2]), add(r[1], r[3]) };
			for (int k = 0; k < 4; k++) {
				if (first || (k < 2 ? num(v[k]) < num(b[k]) : num(v[k]) > num(b[k]))) {
					b[k] = v[k];
				}
			}
			first = false;
		}
		int64_t maxid = max_key(objects);
		meta["bounds"] = arr({ b[0], b[1], b[2], b[3] });
		meta["object_count"] = (int64_t)objects.size();
		meta["max_objid"] = maxid;
		meta["dynamic_id_start"] = maxid + 1000;
		meta["generation"] = generation;
		Dictionary world = room["world"];
		((Dictionary)world["worldprops_"])["seed_"] = seed & 0x7fffffff;
		Dictionary state = world["worldstate_"];
		state.erase("clientworld_");
		Array obj;
		Array ids = py::sorted(objects.keys());
		for (int64_t i = 0; i < ids.size(); i++) {
			obj.push_back(dict({ { "objid_", py::to_int(ids[i]) }, { "props_", gen::normalize(*layouts, "Properties", objects[ids[i]], &err) } }));
		}
		((Dictionary)state["serverworld_"])["obj_"] = obj;
		world["spawnobj_"] = dict({ { "worldid_", (int64_t)1 }, { "objid_", py::to_int(meta["spawn_marker_id"]) } });
	}

	Generator(Archive &archive, std::shared_ptr<Layouts> p_layouts) : layouts(std::move(p_layouts)) {
		data = py::deepcopy(archive.json(std::string(ROOT) + "modules/pool.json"));
		Dictionary templates = data["templates"];
		Array names = templates.keys();
		for (int64_t i = 0; i < names.size(); i++) {
			Dictionary t = templates[names[i]];
			for (const char *field : { "objects", "creators" }) {
				t[field] = int_keyed(pget(t, field, Dictionary()));
			}
		}
	}

	void generate(Dictionary &room, int64_t seed, std::string *error) {
		Dictionary meta = room["metadata"];
		String descriptor = meta["template"];
		Dictionary previous = pget(meta, "generation", Dictionary());
		if (previous.get("schema", Variant()) == Variant(SCHEMA)) {
			if (!py::eq(previous.get("seed", Variant()), seed)) {
				*error = "SC generation requires the original room recipe";
			}
			return;
		}
		Array rules = ((Dictionary)data["recipes"]).get(descriptor, Array());
		if (rules.is_empty()) {
			meta["generation"] = dict({ { "schema", SCHEMA }, { "mode", "unchanged-native" }, { "seed", seed },
					{ "reason", "Fixed/special room or no verified compatible native corridor partition" }, { "content_version", data["content_version"] } });
			return;
		}
		PyRandom rng;
		rng.seed_bytes(std::string(SCHEMA) + ":" + py::utf8(descriptor) + ":" + std::to_string(seed));
		if (cap_lengths && three_door(descriptor)) {
			shorten(room, rules, rng, seed, error);
			return;
		}
		Dictionary rule = rules[rng.randrange((int64_t)rules.size())];
		Array counts = rule["allowed_counts"];
		Array tnames = rule["templates"];
		std::vector<String> chosen;
		int64_t repeats = 0;
		double growth = 0;
		double travel = cap_lengths ? limited_travel_mp(descriptor) : 0.;
		if (travel > 0) {
			// the growth (Box-Muller from this room's own stream), then as
			// many pieces as the rule allows; the count is picked below
			double u1 = rng.random(), u2 = rng.random();
			double z = std::sqrt(-2 * std::log(1 - u1)) * std::cos(2 * 3.141592653589793 * u2);
			growth = std::clamp(GROWTH_MEAN + GROWTH_SD * z, 0.0, MAX_GROWTH);
			int64_t most = 0;
			for (int64_t i = 0; i < counts.size(); i++) {
				most = std::max(most, py::to_int(counts[i]));
			}
			for (int64_t i = 0; i < most; i++) {
				chosen.push_back(tnames[rng.choice_index(tnames.size())]);
			}
			repeats = most;
		} else {
			repeats = py::to_int(counts[rng.choice_index(counts.size())]);
			for (int64_t i = 0; i < repeats; i++) {
				chosen.push_back(tnames[rng.choice_index(tnames.size())]);
			}
		}
		Dictionary objects = room["objects"];
		Variant plane = rule["plane_mp"];
		std::set<int64_t> moving;
		Array keys = objects.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			if (num(pget((Dictionary)objects[keys[i]], "xmp")) >= num(plane)) {
				moving.insert(py::to_int(keys[i]));
			}
		}
		auto top_value = collar_top(objects, num(plane), true);
		if (!top_value) {
			*error = "SC live recipe no longer matches compiled native collar";
			return;
		}
		int64_t top = (int64_t)*top_value;
		Dictionary templates = data["templates"];
		int64_t width = 0;
		for (auto &name : chosen) {
			width += py::to_int(((Dictionary)templates[name])["width_mp"]);
		}
		if (travel > 0) {
			double target = travel * growth, most_growth = travel * MAX_GROWTH;
			// the allowed count (or none) whose length lands nearest the
			// target without passing the cap; ties to fewer pieces
			size_t best = 0;
			double best_miss = std::fabs(target);
			int64_t running = 0;
			for (size_t k = 1; k <= chosen.size(); k++) {
				running += py::to_int(((Dictionary)templates[chosen[k - 1]])["width_mp"]);
				if (!counts.has((int64_t)k) || (double)running > most_growth) {
					continue;
				}
				double miss = std::fabs(target - (double)running);
				if (miss < best_miss) {
					best_miss = miss;
					best = k;
				}
			}
			chosen.resize(best);
			width = 0;
			for (auto &name : chosen) {
				width += py::to_int(((Dictionary)templates[name])["width_mp"]);
			}
			repeats = (int64_t)chosen.size();
			if (chosen.empty()) {
				meta["generation"] = dict({ { "schema", SCHEMA }, { "mode", "unchanged-native" }, { "seed", seed },
						{ "reason", "Game: no drawn native piece keeps the room's door-to-door travel within +15% of its recorded travel" },
						{ "content_version", data["content_version"] } });
				return;
			}
		}
		Dictionary identity;
		for (int64_t i = 0; i < keys.size(); i++) {
			identity[keys[i]] = keys[i];
		}
		for (int64_t oid : moving) {
			objects[oid] = gen::relocate(objects[oid], width, 0, identity, error);
		}
		Dictionary entries = room["entries"];
		Array mports = pget(meta, "ports", Array());
		for (int64_t i = 0; i < mports.size(); i++) {
			Dictionary port = mports[i];
			if (moving.count(py::to_int(port["id"]))) {
				Array at = port["at"], b = port["bounds"];
				at[0] = add(at[0], width);
				b[0] = add(b[0], width);
				b[2] = add(b[2], width);
				Array e = entries[port["entry"]];
				e[0] = add(e[0], width);
			}
		}
		if (moving.count(py::to_int(meta["spawn_marker_id"]))) {
			Array spawn = room["spawn"];
			spawn[0] = add(spawn[0], width);
			if (entries.has("default")) {
				Array d = entries["default"];
				d[0] = add(d[0], width);
			}
		}
		Array emitters = pget(meta, "sc_wraith_emitters", Array()), moved_emitters;
		for (int64_t i = 0; i < emitters.size(); i++) {
			std::vector<double> xs;
			cloud_points(emitters[i], xs);
			bool shift = !xs.empty() && *std::min_element(xs.begin(), xs.end()) >= num(plane);
			moved_emitters.push_back(shift ? translate_cloud(emitters[i], width, (int64_t)0) : emitters[i]);
		}
		meta["sc_wraith_emitters"] = moved_emitters;
		int64_t next_id = max_key(objects) + 1000;
		Variant cursor = plane;
		Array bridges;
		for (auto &name : chosen) {
			Dictionary tmpl = templates[name];
			Dictionary tobjects = tmpl["objects"];
			Array sorted_ids = py::sorted(tobjects.keys());
			Dictionary mapping;
			for (int64_t n = 0; n < sorted_ids.size(); n++) {
				mapping[sorted_ids[n]] = next_id + n;
			}
			next_id += sorted_ids.size();
			Array origin = tmpl["origin"];
			int64_t dx = py::to_int(cursor) - py::to_int(origin[0]), dy = top - py::to_int(origin[1]);
			Array tk = tobjects.keys();
			for (int64_t i = 0; i < tk.size(); i++) {
				Dictionary p = tobjects[tk[i]];
				objects[mapping[tk[i]]] = gen::relocate(p, dx, dy, mapping, error);
				if (pget(p, "vid", Variant()) == Variant("sc.skeleton")) {
					if (!meta.has("sc_skeleton_source_ids")) {
						meta["sc_skeleton_source_ids"] = Dictionary();
					}
					((Dictionary)meta["sc_skeleton_source_ids"])[mapping[tk[i]]] = tk[i];
				}
			}
			Dictionary tcreators = tmpl["creators"];
			Array ck = tcreators.keys();
			if (!ck.is_empty() && !room.has("creators")) {
				room["creators"] = Dictionary();
			}
			for (int64_t i = 0; i < ck.size(); i++) {
				((Dictionary)room["creators"])[mapping[ck[i]]] = mapping[py::to_int(tcreators[ck[i]])];
			}
			Dictionary tmeta = pget(tmpl, "metadata", Dictionary());
			for (const char *field : { "sc_surn_counts", "sc_mledge_velocity", "sc_skeleton_source_ids" }) {
				Dictionary values = pget(tmeta, field, Dictionary());
				Array vk = values.keys();
				for (int64_t i = 0; i < vk.size(); i++) {
					if (!meta.has(field)) {
						meta[field] = Dictionary();
					}
					((Dictionary)meta[field])[mapping[py::to_int(String(py::to_str(vk[i])).to_int())]] = py::deepcopy(values[vk[i]]);
				}
			}
			Array temitters = pget(tmeta, "sc_wraith_emitters", Array());
			for (int64_t i = 0; i < temitters.size(); i++) {
				((Array)meta["sc_wraith_emitters"]).push_back(translate_cloud(temitters[i], dx, dy));
			}
			bridges.push_back(dict({ { "template", name }, { "object_id_map", mapping }, { "translation_mp", arr({ dx, dy }) } }));
			cursor = add(cursor, ((Dictionary)tmpl)["width_mp"]);
		}
		Array ok = objects.keys();
		std::array<Variant, 4> b;
		bool first = true;
		for (int64_t i = 0; i < ok.size(); i++) {
			Dictionary p = objects[ok[i]];
			Variant t = pget(p, "terraintype", Variant());
			if (!(t.get_type() == Variant::INT && ((int64_t)t == 1 || (int64_t)t == 2))) {
				continue;
			}
			Array r = gen::rect(p);
			Variant v[4] = { r[0], r[1], add(r[0], r[2]), add(r[1], r[3]) };
			for (int k = 0; k < 4; k++) {
				if (first || (k < 2 ? num(v[k]) < num(b[k]) : num(v[k]) > num(b[k]))) {
					b[k] = v[k];
				}
			}
			first = false;
		}
		int64_t maxid = max_key(objects);
		meta["bounds"] = arr({ b[0], b[1], b[2], b[3] });
		meta["object_count"] = (int64_t)objects.size();
		meta["max_objid"] = maxid;
		meta["dynamic_id_start"] = maxid + 1000;
		Dictionary world = room["world"];
		((Dictionary)world["worldprops_"])["seed_"] = seed & 0x7fffffff;
		Array moving_ids;
		for (int64_t oid : moving) {
			moving_ids.push_back(oid);
		}
		meta["generation"] = dict({ { "schema", SCHEMA }, { "mode", "native-interface-assembly" }, { "seed", seed },
				{ "content_version", data["content_version"] }, { "geometry_sha", py::str(geometry_sha(objects)) }, { "rule", rule["id"] },
				{ "plane_mp", plane }, { "moving_source_ids", moving_ids }, { "translation_mp", arr({ width, (int64_t)0 }) }, { "repeats", repeats },
				{ "bridges", bridges },
				{ "evidence", "Complete native SC pieces and equal 64px collision/material collars; local seeded selection/repetition" },
				{ "limits", "Retained native branches; source grammar, probabilities and retail RNG are unknown." } });
		Dictionary state = world["worldstate_"];
		state.erase("clientworld_");
		Array obj;
		Array ids = py::sorted(objects.keys());
		for (int64_t i = 0; i < ids.size(); i++) {
			obj.push_back(dict({ { "objid_", py::to_int(ids[i]) }, { "props_", gen::normalize(*layouts, "Properties", objects[ids[i]], error) } }));
		}
		((Dictionary)state["serverworld_"])["obj_"] = obj;
		world["spawnobj_"] = dict({ { "worldid_", (int64_t)1 }, { "objid_", py::to_int(meta["spawn_marker_id"]) } });
	}
};

// --------------------------------------------------------------- monks

class MonkPopulation {
public:
	std::shared_ptr<Layouts> layouts;
	std::map<std::pair<double, double>, Dictionary> slots; // (x, y) -> props, first seen
	std::map<std::pair<double, double>, Variant> slot_xy;

	MonkPopulation(const std::vector<Dictionary> &templates, std::shared_ptr<Layouts> p_layouts) : layouts(std::move(p_layouts)) {
		for (auto &recipe : templates) {
			Dictionary objects = recipe["objects"];
			Array keys = objects.keys();
			for (int64_t i = 0; i < keys.size(); i++) {
				Dictionary props = objects[keys[i]];
				if (pget(props, "vid", Variant()) == Variant("sc.monk")) {
					auto key = std::make_pair(num(pget(props, "xmp")), num(pget(props, "ymp")));
					if (!slots.count(key)) {
						slots[key] = py::deepcopy(props);
					}
				}
			}
		}
	}

	// legal_slots: column x -> its slots, columns in ascending x
	std::map<double, std::vector<std::pair<double, double>>> legal_slots(const Dictionary &recipe) {
		Dictionary objects = recipe["objects"];
		struct T {
			double x, y, w, h;
			int64_t shape;
		};
		std::vector<T> terrain;
		Array keys = objects.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary p = objects[keys[i]];
			if (py::eq(pget(p, "terraintype", Variant()), (int64_t)1)) {
				terrain.push_back({ num(pget(p, "xmp")), num(pget(p, "ymp")), num(pget(p, "wmp")), num(pget(p, "hmp")), py::to_int(pget(p, "shapetype")) });
			}
		}
		Array bounds = ((Dictionary)recipe["metadata"])["bounds"];
		std::map<double, std::vector<std::pair<double, double>>> columns;
		double margin = 210 * 256;
		for (auto &[xy, props] : slots) {
			double sx = xy.first - margin, sy = xy.second - margin;
			double w = num(pget(props, "wmp")) + 2 * margin, h = num(pget(props, "hmp")) + 2 * margin;
			if (sx < num(bounds[0]) || sy < num(bounds[1]) || sx + w > num(bounds[2]) || sy + h > num(bounds[3])) {
				continue;
			}
			bool blocked = false;
			for (auto &t : terrain) {
				if (efb::swept_shape(t.x, t.y, t.w, t.h, t.shape, sx, sy, sx, sy, w, h, true, 1.)) {
					blocked = true;
					break;
				}
			}
			if (!blocked) {
				columns[xy.first].push_back(xy);
			}
		}
		return columns;
	}

	void populate(Dictionary &recipe, int64_t seed, std::string *error) {
		Dictionary meta = recipe["metadata"];
		if (pget(meta, "template", Variant()) != Variant("scmid04")) {
			return;
		}
		auto columns = legal_slots(recipe);
		Array choices;
		for (int64_t count : { 5, 6, 7, 8 }) {
			if (count < (int64_t)columns.size()) {
				choices.push_back(count);
			}
		}
		if (choices.is_empty()) {
			return;
		}
		PyRandom rng;
		rng.seed_bytes("sc-monk-population-v1:" + std::to_string(seed));
		int64_t count = py::to_int(choices[rng.choice_index(choices.size())]);
		std::vector<double> xs;
		for (auto &[x, v] : columns) {
			xs.push_back(x);
		}
		std::vector<int64_t> picked = rng.sample_indices((int64_t)xs.size(), count);
		std::vector<double> chosen_x;
		for (int64_t i : picked) {
			chosen_x.push_back(xs[i]);
		}
		std::sort(chosen_x.begin(), chosen_x.end());
		std::vector<std::pair<double, double>> points;
		for (double x : chosen_x) {
			auto &column = columns[x];
			points.push_back(column[rng.choice_index((int64_t)column.size())]);
		}
		Dictionary objects = recipe["objects"], creators = recipe["creators"];
		std::set<int64_t> old;
		Array keys = objects.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			if (pget((Dictionary)objects[keys[i]], "vid", Variant()) == Variant("sc.monk")) {
				old.insert(py::to_int(keys[i]));
			}
		}
		int64_t next_id = (objects.is_empty() ? 0 : max_key(objects)) + 1;
		for (int64_t oid : old) {
			objects.erase(oid);
			creators.erase(oid);
		}
		Array selected;
		for (size_t offset = 0; offset < points.size(); offset++) {
			int64_t oid = next_id + (int64_t)offset;
			Dictionary props = py::deepcopy(slots[points[offset]]);
			objects[oid] = props;
			selected.push_back(dict({ { "id", oid }, { "at", arr({ pget(props, "xmp"), pget(props, "ymp") }) } }));
		}
		meta["sc_monk_population"] = dict({ { "policy", "fit-native-slots-v1" }, { "count", count }, { "count_pool", choices },
				{ "legal_columns", (int64_t)columns.size() }, { "selected", selected } });
		Dictionary server = ((Dictionary)((Dictionary)recipe["world"])["worldstate_"])["serverworld_"];
		Array rows = pget(server, "obj_", Array()), kept;
		for (int64_t i = 0; i < rows.size(); i++) {
			if (!old.count(py::to_int(((Dictionary)rows[i])["objid_"]))) {
				kept.push_back(rows[i]);
			}
		}
		for (int64_t i = 0; i < selected.size(); i++) {
			int64_t oid = ((Dictionary)selected[i])["id"];
			kept.push_back(dict({ { "objid_", oid }, { "props_", gen::normalize(*layouts, "Properties", objects[oid], error) } }));
		}
		server["obj_"] = kept;
	}
};

// --------------------------------------------------------------- content

class Content {
public:
	// the game's own run (retail_floors while the run is made; see Generator)
	bool game = retail_floors;
	Archive &archive;
	std::shared_ptr<Layouts> layouts;
	Dictionary manifest, dynamic_templates, dynamic_template_variants;
	std::map<std::string, std::vector<Dictionary>> templates;
	std::unique_ptr<MonkPopulation> monks;
	std::unique_ptr<Generator> generator;

	Content(Archive &p_archive, std::shared_ptr<Layouts> p_layouts, std::string *error) : archive(p_archive), layouts(std::move(p_layouts)) {
		manifest = read("content.json");
		dynamic_templates = read("dynamic-templates.json");
		if (archive.has(std::string(ROOT) + "dynamic-template-variants.json")) {
			dynamic_template_variants = read("dynamic-template-variants.json");
		}
		Dictionary tmap = manifest["templates"];
		Variant streams;
		if (tmap.has("scmid01")) {
			streams = read("mledge-stream.json");
		}
		Array names = tmap.keys();
		for (int64_t i = 0; i < names.size(); i++) {
			std::string descriptor = py::utf8(names[i]);
			Array files = tmap[names[i]];
			std::vector<Dictionary> list;
			for (int64_t j = 0; j < files.size(); j++) {
				list.push_back(recipe_of(read(py::utf8(files[j]))));
			}
			if (descriptor == "scmid01" && streams.get_type() != Variant::NIL) {
				for (auto &recipe : list) {
					Dictionary meta;
					if (!recipe.has("metadata")) {
						recipe["metadata"] = Dictionary();
					}
					meta = recipe["metadata"];
					meta["sc_mledge_stream"] = py::deepcopy(streams);
					Dictionary objects = recipe["objects"], creators = recipe["creators"];
					std::set<int64_t> resident;
					Array keys = objects.keys();
					for (int64_t k = 0; k < keys.size(); k++) {
						if (String(pget((Dictionary)objects[keys[k]], "vid", "")).begins_with("sc.mledge")) {
							resident.insert(py::to_int(keys[k]));
						}
					}
					for (int64_t oid : resident) {
						objects.erase(oid);
						creators.erase(oid);
					}
					Dictionary server = ((Dictionary)((Dictionary)recipe["world"])["worldstate_"])["serverworld_"];
					Array rows = pget(server, "obj_", Array()), kept;
					for (int64_t k = 0; k < rows.size(); k++) {
						if (!resident.count(py::to_int(((Dictionary)rows[k])["objid_"]))) {
							kept.push_back(rows[k]);
						}
					}
					server["obj_"] = kept;
				}
			}
			templates[descriptor] = list;
		}
		Dictionary aliases = pget(manifest, "aliases", Dictionary());
		Array ak = aliases.keys();
		for (int64_t i = 0; i < ak.size(); i++) {
			templates[py::utf8(ak[i])] = templates[py::utf8(aliases[ak[i]])];
		}
		if (templates.count("scmid04")) {
			monks = std::make_unique<MonkPopulation>(templates["scmid04"], layouts);
		}
		if (archive.has(std::string(ROOT) + "modules/pool.json")) {
			generator = std::make_unique<Generator>(archive, layouts);
		}
	}

	Dictionary read(const std::string &name) { return py::deepcopy(archive.json(std::string(ROOT) + name)); }

	// catalogue.ScContent._recipe
	static Dictionary recipe_of(Dictionary value) {
		for (const char *field : { "objects", "creators", "links", "switches" }) {
			value[field] = int_keyed(pget(value, field, Dictionary()));
		}
		Dictionary objects = value["objects"];
		Array keys = objects.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary props = objects[keys[i]];
			if (pget(props, "vid", Variant()) == Variant("sc.taskfull")) {
				props["vid"] = "sc.taskempty";
			}
		}
		Dictionary serverworld = ((Dictionary)((Dictionary)value["world"])["worldstate_"])["serverworld_"];
		Array rows = pget(serverworld, "obj_", Array());
		for (int64_t i = 0; i < rows.size(); i++) {
			Dictionary props = pget((Dictionary)rows[i], "props_", Dictionary());
			if (pget(props, "vid_", Variant()) == Variant("sc.taskfull")) {
				props["vid_"] = "sc.taskempty";
			}
		}
		Dictionary meta = pget(value, "metadata", Dictionary());
		for (const char *field : { "sc_surn_counts", "sc_mledge_velocity" }) {
			if (meta.has(field)) {
				meta[field] = int_keyed(meta[field]);
			}
		}
		bind_triggers(value);
		return value;
	}

	Dictionary recipe(const std::string &descriptor, int64_t seed, std::string *error) {
		auto &variants = templates[descriptor];
		Dictionary recipe = py::deepcopy(variants[(size_t)py::mod(seed, (int64_t)variants.size())]);
		if (generator) {
			generator->generate(recipe, seed, error);
		}
		if (monks) {
			monks->populate(recipe, seed, error);
		}
		return recipe;
	}
};

// --------------------------------------------------------------- directed

class Attempt {
public:
	// the weights' sd: .6 gives a realized sd of about .7 over 3-6 doors (the
	// ports on hand skew it outward; .7 gave .79 over 30 seeds)
	static constexpr double GEN_TARGET_DOORS = 4.5, GEN_SD_DOORS = .6;
	static constexpr int64_t GEN_MAX_DOORS = 6;
	Content &content;
	int64_t seed;
	PyRandom &rng;
	std::string *error;
	Dictionary rooms; // role -> recipe, in put order
	std::map<std::string, std::set<int64_t>> free;
	Array edges;
	std::map<std::string, int64_t> arm_of;
	std::map<std::string, std::string> parents;
	bool mismatch = false; // directed.DirectionMismatch

	Attempt(Content &c, int64_t s, PyRandom &r, std::string *e) : content(c), seed(s), rng(r), error(e) {}

	Dictionary room(const std::string &role) { return rooms[py::str(role)]; }

	Dictionary put(const std::string &role, const std::string &descriptor, const char *category) {
		Dictionary room = content.recipe(descriptor, stable_seed(seed, role), error);
		room["role"] = py::str(role);
		room["links"] = Dictionary();
		Dictionary meta = room["metadata"];
		meta["template"] = py::str(descriptor);
		meta["layout_category"] = category;
		Dictionary entries = pget(room, "entries", Dictionary()), renamed;
		Array keys = entries.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			String k = py::to_str(keys[i]);
			renamed[k.begins_with("door:") ? "door_" + k.get_slice(":", 1) : k] = entries[keys[i]];
		}
		if (!renamed.has("default")) {
			renamed["default"] = ((Array)room["spawn"]).duplicate(false);
		}
		room["entries"] = renamed;
		Array mports = meta["ports"];
		Dictionary objects = room["objects"];
		for (int64_t i = 0; i < mports.size(); i++) {
			Dictionary p = mports[i];
			int64_t oid = py::to_int(p.has("id") ? p["id"] : pget(p, "objid"));
			p["entry"] = "door_" + String::num_int64(oid);
			if (!renamed.has(p["entry"])) {
				*error = "SC authored port lacks an arrival: " + role + "/" + std::to_string(oid);
			}
			Dictionary o = objects[oid];
			o["interact"] = (int64_t)0;
			o["trigger"] = (int64_t)0;
		}
		rooms[py::str(role)] = room;
		std::set<int64_t> ids;
		for (auto &p : ports(room)) {
			ids.insert(py::to_int(p["id"]));
		}
		free[role] = ids;
		return room;
	}

	std::vector<Dictionary> normal(const std::string &role) {
		std::vector<Dictionary> out;
		for (auto &p : ports(room(role))) {
			if (free[role].count(py::to_int(p["id"])) && p["kind"] != Variant("core")) {
				out.push_back(p);
			}
		}
		return out;
	}
	static Variant opposite(const Variant &side) {
		if (side == Variant("left")) {
			return "right";
		}
		if (side == Variant("right")) {
			return "left";
		}
		return Variant();
	}
	static bool same_port(const Dictionary &a, const Dictionary &b) { return py::to_int(a["id"]) == py::to_int(b["id"]); }

	std::vector<std::pair<Dictionary, Dictionary>> connection(const std::string &a, const Dictionary &pa, const std::string &b, const Dictionary &pb) {
		if (opposite(pget(pa, "side", Variant())) != pget(pb, "side", Variant())) {
			return {};
		}
		if (!(four_way(room(a)) && four_way(room(b)))) {
			return { { pa, pb } };
		}
		std::vector<Dictionary> sides[2];
		std::pair<std::string, Variant> pick[2] = { { a, pa["side"] }, { b, pb["side"] } };
		for (int k = 0; k < 2; k++) {
			for (auto &p : normal(pick[k].first)) {
				if (p["side"] == pick[k].second) {
					sides[k].push_back(p);
				}
			}
			sort_by_y(sides[k]);
			if (sides[k].size() != 2) {
				return {};
			}
		}
		std::vector<std::pair<Dictionary, Dictionary>> pairs = { { sides[0][0], sides[1][0] }, { sides[0][1], sides[1][1] } };
		for (auto &[p, q] : pairs) {
			if (same_port(p, pa) && same_port(q, pb)) {
				return pairs;
			}
		}
		return {};
	}

	void wire(const std::string &a, const Dictionary &pa, const std::string &b, const Dictionary &pb, const Variant &gate = Variant()) {
		bool core = pa["kind"] == Variant("core") && pb["kind"] == Variant("core");
		if (!core && opposite(pget(pa, "side", Variant())) != pget(pb, "side", Variant())) {
			mismatch = true;
			return;
		}
		free[a].erase(py::to_int(pa["id"]));
		free[b].erase(py::to_int(pb["id"]));
		Array flags;
		struct Side {
			std::string src, dst;
			Dictionary p, q;
			Variant required;
		} sides[2] = { { a, b, pa, pb, gate }, { b, a, pb, pa, Variant() } };
		for (auto &s : sides) {
			Dictionary src = room(s.src);
			Dictionary objects = src["objects"];
			int64_t pid = py::to_int(s.p["id"]);
			Dictionary obj = objects[pid];
			Variant required = s.required;
			if (pget(obj, "vid", Variant()) == Variant("sc.cdoor")) {
				required = "mid_cleared";
			}
			bool is_core_port = s.p["kind"] == Variant("core");
			Dictionary link = dict({ { "destination", py::str(s.dst) }, { "entry", s.q["entry"] }, { "trigger", is_core_port ? "interact" : "boundary" } });
			if (!is_core_port) {
				link["trigger_id"] = s.p["trigger_id"];
			}
			if (py::truthy(required)) {
				link["requires"] = required;
			}
			((Dictionary)src["links"])[pid] = link;
			obj["interact"] = is_core_port ? (py::truthy(required) ? (int64_t)0 : (int64_t)1) : (int64_t)0;
			flags.push_back(required);
		}
		edges.push_back(dict({ { "a", py::str(a) }, { "b", py::str(b) }, { "a_port", pa["id"] }, { "b_port", pb["id"] }, { "requires", gate },
				{ "a_requires", flags[0] }, { "b_requires", flags[1] } }));
	}

	String category(const String &role) { return ((Dictionary)((Dictionary)rooms[role])["metadata"])["layout_category"]; }

	// directed(): role -> right-door destinations, ordinary rooms only
	OrderedMap<std::string, std::vector<std::string>> directed() {
		OrderedMap<std::string, std::vector<std::string>> result;
		Array names = rooms.keys();
		for (int64_t i = 0; i < names.size(); i++) {
			String c = category(names[i]);
			if (c != "gen" && c != "boss") {
				result.set(py::utf8(names[i]), {});
			}
		}
		for (int64_t i = 0; i < edges.size(); i++) {
			Dictionary e = edges[i];
			std::string a = py::utf8(e["a"]), b = py::utf8(e["b"]);
			if (!result.has(a) || !result.has(b)) {
				continue;
			}
			Variant side;
			for (auto &p : ports(room(a))) {
				if (py::eq(p["id"], e["a_port"])) {
					side = p["side"];
					break;
				}
			}
			if (side == Variant("right")) {
				result.find(a)->push_back(b);
			} else {
				result.find(b)->push_back(a);
			}
		}
		return result;
	}

	Dictionary run(const std::vector<std::string> &optional, const Dictionary &config) {
		put("entry", "scstart01", "hall");
		put("engine", "scmid17", "exploration");
		put("statue", "scmid18", "exploration");
		std::vector<std::string> descriptors;
		for (auto *list : { &FIXED, &THREE_PORT }) {
			for (auto &d : *list) {
				if (d != "scmid17" && d != "scmid18") {
					descriptors.push_back(d);
				}
			}
		}
		for (auto &d : optional) {
			descriptors.push_back(d);
		}
		rng.shuffle(descriptors);
		for (size_t index = 0; index < descriptors.size(); index++) {
			put("path_" + std::to_string(index / 4) + "_" + std::to_string(index % 4 + 1), descriptors[index], "exploration");
		}
		std::vector<std::string> remaining, connected = { "entry" };
		Array names = rooms.keys();
		for (int64_t i = 0; i < names.size(); i++) {
			if (names[i] != Variant("entry")) {
				remaining.push_back(py::utf8(names[i]));
			}
		}
		std::vector<Dictionary> hall_order = ports(room("entry"));
		std::stable_sort(hall_order.begin(), hall_order.end(), [](const Dictionary &x, const Dictionary &y) {
			std::string sx = py::utf8(x["side"]), sy = py::utf8(y["side"]);
			if (sx != sy) {
				return sx < sy;
			}
			return at_y(x) < at_y(y);
		});
		std::map<int64_t, int64_t> hall_arm;
		for (size_t i = 0; i < hall_order.size(); i++) {
			hall_arm[py::to_int(hall_order[i]["id"])] = (int64_t)i;
		}
		std::map<int64_t, std::string> arm_roots;
		struct Cand {
			std::string a;
			Dictionary pa;
			std::string b;
			Dictionary pb;
		};
		while (!remaining.empty()) {
			std::vector<std::pair<std::string, Dictionary>> frontier, hall;
			for (auto &n : connected) {
				for (auto &p : normal(n)) {
					frontier.push_back({ n, p });
					if (n == "entry") {
						hall.push_back({ n, p });
					}
				}
			}
			if (!hall.empty()) {
				frontier = hall;
			}
			std::vector<Cand> candidates;
			for (auto &[a, pa] : frontier) {
				for (auto &b : remaining) {
					for (auto &pb : normal(b)) {
						auto pairs = connection(a, pa, b, pb);
						if (!pairs.empty() && (int64_t)edges.size() + (int64_t)pairs.size() - (int64_t)connected.size() <= 1) {
							candidates.push_back({ a, pa, b, pb });
						}
					}
				}
			}
			if (candidates.empty()) {
				mismatch = true;
				return Dictionary();
			}
			Cand c = candidates[(size_t)rng.choice_index((int64_t)candidates.size())];
			auto pairs = connection(c.a, c.pa, c.b, c.pb);
			for (auto &[source, destination] : pairs) {
				wire(c.a, source, c.b, destination);
				if (mismatch) {
					return Dictionary();
				}
				if (c.a == "entry") {
					arm_roots[hall_arm[py::to_int(source["id"])]] = c.b;
				}
			}
			arm_of[c.b] = c.a == "entry" ? hall_arm[py::to_int(c.pa["id"])] : arm_of[c.a];
			parents[c.b] = c.a;
			connected.push_back(c.b);
			remaining.erase(std::find(remaining.begin(), remaining.end(), c.b));
		}
		auto adjacency = directed();
		auto reaches = [&](const std::string &start, const std::string &target) {
			std::set<std::string> seen = { start };
			std::vector<std::string> pending = { start };
			while (!pending.empty()) {
				std::string n = pending.back();
				pending.pop_back();
				for (auto &m : *adjacency.find(n)) {
					if (m == target) {
						return true;
					}
					if (!seen.count(m)) {
						seen.insert(m);
						pending.push_back(m);
					}
				}
			}
			return false;
		};
		std::set<std::pair<std::string, std::string>> existing;
		for (int64_t i = 0; i < edges.size(); i++) {
			Dictionary e = edges[i];
			std::string a = py::utf8(e["a"]), b = py::utf8(e["b"]);
			existing.insert({ std::min(a, b), std::max(a, b) });
		}
		std::vector<std::pair<std::string, Dictionary>> right, left;
		for (auto &n : connected) {
			for (auto &p : normal(n)) {
				if (p["side"] == Variant("right")) {
					right.push_back({ n, p });
				}
			}
		}
		for (auto &n : connected) {
			for (auto &p : normal(n)) {
				if (p["side"] == Variant("left")) {
					left.push_back({ n, p });
				}
			}
		}
		if ((int64_t)edges.size() == (int64_t)connected.size() - 1) {
			std::vector<Cand> pairs;
			for (auto &[a, pa] : right) {
				for (auto &[b, pb] : left) {
					if (a != b && !existing.count({ std::min(a, b), std::max(a, b) }) && !reaches(b, a) && connection(a, pa, b, pb).size() == 1) {
						pairs.push_back({ a, pa, b, pb });
					}
				}
			}
			if (pairs.empty()) {
				mismatch = true;
				return Dictionary();
			}
			Cand c = pairs[(size_t)rng.choice_index((int64_t)pairs.size())];
			wire(c.a, c.pa, c.b, c.pb);
			if (mismatch) {
				return Dictionary();
			}
		}
		struct Leaf {
			std::string role, descriptor, category;
		};
		std::vector<Leaf> leaves;
		for (auto &d : MIDS) {
			leaves.push_back({ "mid_" + ENCOUNTERS.at(d), d, "mid" });
		}
		for (size_t i = 0; i < CHESTS.size(); i++) {
			leaves.push_back({ "chest_" + std::to_string(i), CHESTS[i], "chest" });
		}
		rng.shuffle(leaves);
		// The game's run: Gens at a tight bell of door counts from the entry.
		// MEASURED (the reference generator, 300 layouts, 1,200 Gens, doors
		// from the entry to the Gen room): 3:140 4:350 5:403 6:187 7:93 8:24
		// 9:1 10:2. USER-REPORTED (2026-11-10): "the gens can be very very far
		// away"; USER-REQUESTED: "Perhaps we could make it a tighter normal
		// distribution?" No live layout data exists, so INFERRED (USER-
		// REQUESTED design): the Mids are placed first, each on a port weighted
		// by a normal about 4.5 doors to its Gen (realized sd ~0.7), never more than 6;
		// an attempt with no such port is redrawn (the next seeded attempt).
		std::map<std::string, int64_t> depth;
		if (content.game) {
			std::stable_partition(leaves.begin(), leaves.end(), [](const Leaf &l) { return l.category == "mid"; });
			std::map<std::string, std::vector<std::string>> adjacent;
			for (int64_t i = 0; i < edges.size(); i++) {
				Dictionary e = edges[i];
				std::string a = py::utf8(e["a"]), b = py::utf8(e["b"]);
				adjacent[a].push_back(b);
				adjacent[b].push_back(a);
			}
			std::deque<std::string> queue{ "entry" };
			depth["entry"] = 0;
			while (!queue.empty()) {
				std::string n = queue.front();
				queue.pop_front();
				for (auto &m : adjacent[n]) {
					if (!depth.count(m)) {
						depth[m] = depth[n] + 1;
						queue.push_back(m);
					}
				}
			}
		}
		for (auto &leaf : leaves) {
			Dictionary room_ = put(leaf.role, leaf.descriptor, leaf.category.c_str());
			auto entrance_list = normal(leaf.role);
			if (entrance_list.size() != 1) {
				*error = "SC Mid/Chest must have one ordinary entrance";
				return Dictionary();
			}
			Dictionary entrance = entrance_list[0];
			std::vector<std::pair<std::string, Dictionary>> slots;
			for (auto &n : connected) {
				for (auto &p : normal(n)) {
					if (p["side"] == opposite(entrance["side"])) {
						slots.push_back({ n, p });
					}
				}
			}
			if (slots.empty()) {
				mismatch = true;
				return Dictionary();
			}
			size_t pick = 0;
			if (content.game && leaf.category == "mid") {
				std::vector<double> weights;
				double total = 0;
				for (auto &slot : slots) {
					int64_t doors = (depth.count(slot.first) ? depth[slot.first] : 99) + 2;
					double w = doors <= GEN_MAX_DOORS ? std::exp(-std::pow((double)doors - GEN_TARGET_DOORS, 2) / (2 * GEN_SD_DOORS * GEN_SD_DOORS)) : 0.;
					weights.push_back(w);
					total += w;
				}
				if (total <= 0) {
					mismatch = true;
					return Dictionary();
				}
				pick = (size_t)rng.choices_weighted(weights, 1)[0];
			} else {
				pick = (size_t)rng.choice_index((int64_t)slots.size());
			}
			auto slot = slots[pick];
			wire(slot.first, slot.second, leaf.role, entrance);
			if (mismatch) {
				return Dictionary();
			}
			if (arm_of.count(slot.first)) {
				arm_of[leaf.role] = arm_of[slot.first];
			} else {
				int64_t door = py::to_int(slot.second["id"]);
				arm_of[leaf.role] = hall_arm.count(door) ? hall_arm[door] : 0;
			}
			parents[leaf.role] = slot.first;
			if (leaf.category == "mid") {
				int64_t index = std::find(MIDS.begin(), MIDS.end(), leaf.descriptor) - MIDS.begin();
				Dictionary meta = room_["metadata"];
				meta["encounter_kind"] = py::str(ENCOUNTERS.at(leaf.descriptor));
				meta["mid_index"] = index;
				std::string gen_role = "gen_" + std::to_string(index);
				Dictionary g = put(gen_role, "sccore", "gen");
				Dictionary gmeta = g["metadata"];
				gmeta["gen_index"] = index;
				gmeta["encounter_kind"] = "gen";
				Dictionary a, b;
				for (auto &p : ports(room_)) {
					if (p["kind"] == Variant("core")) {
						a = p;
						break;
					}
				}
				for (auto &p : ports(g)) {
					if (p["kind"] == Variant("core")) {
						b = p;
						break;
					}
				}
				wire(leaf.role, a, gen_role, b, "mid_cleared");
				if (mismatch) {
					return Dictionary();
				}
				arm_of[gen_role] = arm_of[leaf.role];
				parents[gen_role] = leaf.role;
			} else {
				guardian(room_);
			}
		}
		for (auto &[k, v] : free) {
			if (!v.empty()) {
				mismatch = true;
				return Dictionary();
			}
		}
		((Dictionary)put("boss", "scboss", "boss")["metadata"])["encounter_kind"] = "boss";

		// numbering: breadth first over ordinary rooms
		std::vector<std::string> numbered;
		std::set<std::string> seen = { "entry" };
		std::deque<std::string> queue = { "entry" };
		while (!queue.empty()) {
			std::string n = queue.front();
			queue.pop_front();
			numbered.push_back(n);
			Dictionary links = room(n)["links"];
			Array lk = py::sorted(links.keys());
			for (int64_t i = 0; i < lk.size(); i++) {
				std::string dst = py::utf8(((Dictionary)links[lk[i]])["destination"]);
				String c = category(py::str(dst));
				if (!seen.count(dst) && c != "gen" && c != "boss") {
					seen.insert(dst);
					queue.push_back(dst);
				}
			}
		}
		for (size_t index = 0; index < numbered.size(); index++) {
			Dictionary r = room(numbered[index]);
			((Dictionary)r["metadata"])["main_index"] = (int64_t)index;
			((Dictionary)((Dictionary)r["world"])["worldprops_"])["floor_"] = (int64_t)index;
		}
		names = rooms.keys();
		for (int64_t i = 0; i < names.size(); i++) {
			String c = category(names[i]);
			if (c == "gen" || c == "boss") {
				((Dictionary)((Dictionary)((Dictionary)rooms[names[i]])["world"])["worldprops_"])["floor_"] = (int64_t)0;
			}
		}

		// longest-path columns
		adjacency = directed();
		std::map<std::string, int64_t> indegree, levels;
		for (auto &n : adjacency.order) {
			indegree[n] = 0;
			levels[n] = 0;
		}
		for (auto &n : adjacency.order) {
			for (auto &m : *adjacency.find(n)) {
				indegree[m] += 1;
			}
		}
		std::deque<std::string> q2;
		for (auto &[n, d] : indegree) { // std::map: sorted
			if (d == 0) {
				q2.push_back(n);
			}
		}
		size_t visited = 0;
		while (!q2.empty()) {
			std::string n = q2.front();
			q2.pop_front();
			visited += 1;
			for (auto &dst : *adjacency.find(n)) {
				levels[dst] = std::max(levels[dst], levels[n] + 1);
				indegree[dst] -= 1;
				if (indegree[dst] == 0) {
					q2.push_back(dst);
				}
			}
		}
		if (visited != adjacency.size()) {
			mismatch = true;
				return Dictionary();
		}
		int64_t shift = levels["entry"];
		OrderedMap<std::string, std::pair<int64_t, int64_t>> cells;
		std::set<std::pair<int64_t, int64_t>> occupied;
		auto allocate = [&](const std::string &n, int64_t column, int64_t wanted) {
			int64_t row = wanted;
			while (occupied.count({ column, row })) {
				row += 1;
			}
			cells.set(n, { column, row });
			occupied.insert({ column, row });
			((Dictionary)room(n)["metadata"])["cell"] = arr({ column, row });
		};
		const int64_t arm_rows[4] = { -6, 6, -3, 3 };
		for (auto &n : numbered) {
			auto f = arm_of.find(n);
			allocate(n, levels[n] - shift, f == arm_of.end() ? 0 : arm_rows[f->second]);
		}
		names = rooms.keys();
		for (int64_t i = 0; i < names.size(); i++) {
			if (category(names[i]) == "gen") {
				std::string n = py::utf8(names[i]);
				auto cell = *cells.find(parents[n]);
				allocate(n, cell.first, cell.second + 1);
			}
		}
		int64_t max_row = 0;
		bool any = false;
		for (auto &n : cells.order) {
			int64_t y = cells.find(n)->second;
			max_row = any ? std::max(max_row, y) : y;
			any = true;
		}
		allocate("boss", 0, max_row + 3);

		Dictionary cells_doc;
		for (auto &n : cells.order) {
			auto c = *cells.find(n);
			cells_doc[py::str(n)] = arr({ c.first, c.second });
		}
		Array arms;
		for (int64_t i = 0; i < 4; i++) {
			std::string root = arm_roots[i];
			Array members;
			for (auto &n : connected) {
				if (n != "entry" && arm_of[n] == arm_of[root]) {
					members.push_back(py::str(n));
				}
			}
			arms.push_back(dict({ { "index", i }, { "entry_port", hall_order[i]["id"] }, { "root", py::str(root) }, { "rooms", members } }));
		}
		Dictionary plan = dict({ { "schema", "sc-level-layout-v4" }, { "seed", seed }, { "rooms", rooms }, { "cells", cells_doc }, { "edges", edges },
				{ "local_layout_fit", config },
				{ "generation_policy", "USER fixed room coverage and authored door directions; FIT room budget, growth, numbering and single-cycle choice" },
				{ "topology", dict({ { "main_room_count", (int64_t)numbered.size() }, { "independent_gen_count", (int64_t)4 },
									  { "independent_boss_count", (int64_t)1 },
									  { "direction_rule", "All ordinary doors connect right to left without mirroring rooms" },
									  { "four_way_rule", "Adjacent four-way rooms connect both upper and lower doors in matching order" }, { "arms", arms } }) } });
		embed(plan);
		record_topology(plan);
		return plan;
	}

	// layout.embed
	static void embed(Dictionary &plan) {
		Dictionary rooms = plan["rooms"], cells = plan["cells"];
		std::map<int64_t, double> widths, heights;
		Array names = rooms.keys();
		for (int64_t i = 0; i < names.size(); i++) {
			Array cell = cells[names[i]];
			auto b = bounds(rooms[names[i]]);
			int64_t col = cell[0], row = cell[1];
			widths[col] = std::max(widths.count(col) ? widths[col] : 0., num(b[2]) - num(b[0]));
			heights[row] = std::max(heights.count(row) ? heights[row] : 0., num(b[3]) - num(b[1]));
		}
		double gap = num(((Dictionary)plan["local_layout_fit"])["world_map_gap_px"]) * 256;
		auto centers = [&](const std::map<int64_t, double> &sizes) {
			std::map<int64_t, double> result;
			double at = 0;
			for (auto &[index, size] : sizes) {
				result[index] = at + size / 2;
				at += size + gap;
			}
			return result;
		};
		auto xs = centers(widths), ys = centers(heights);
		for (int64_t i = 0; i < names.size(); i++) {
			Dictionary r = rooms[names[i]];
			Array cell = cells[names[i]];
			auto b = bounds(r);
			double x0 = num(b[0]), y0 = num(b[1]), x1 = num(b[2]), y1 = num(b[3]);
			double ox = xs[(int64_t)cell[0]] - (x0 + x1) / 2, oy = ys[(int64_t)cell[1]] - (y0 + y1) / 2;
			Dictionary meta = r["metadata"];
			meta["world_map_offset_mp"] = arr({ ox, oy });
			meta["world_map_bounds_mp"] = arr({ x0 + ox, y0 + oy, x1 + ox, y1 + oy });
		}
	}

	// layout.validate's recorded topology (its checks raise for no seed)
	static void record_topology(Dictionary &plan) {
		Dictionary rooms = plan["rooms"];
		std::map<std::pair<std::string, int64_t>, std::pair<std::string, int64_t>> darts, rotation;
		std::vector<std::pair<std::string, int64_t>> dart_order;
		Array names = rooms.keys();
		for (int64_t i = 0; i < names.size(); i++) {
			std::string role = py::utf8(names[i]);
			auto order = port_rotation(rooms[names[i]]);
			for (size_t k = 0; k < order.size(); k++) {
				rotation[{ role, order[k] }] = { role, order[(k + 1) % order.size()] };
			}
		}
		Array edges = plan["edges"];
		for (int64_t i = 0; i < edges.size(); i++) {
			Dictionary e = edges[i];
			std::string a = py::utf8(e["a"]), b = py::utf8(e["b"]);
			int64_t ap = py::to_int(e["a_port"]), bp = py::to_int(e["b_port"]);
			darts[{ a, ap }] = { b, bp };
			dart_order.push_back({ a, ap });
			darts[{ b, bp }] = { a, ap };
			dart_order.push_back({ b, bp });
		}
		int64_t faces = 0;
		std::set<std::pair<std::string, int64_t>> visited;
		for (auto &start : dart_order) {
			if (visited.count(start)) {
				continue;
			}
			faces += 1;
			auto dart = start;
			while (!visited.count(dart)) {
				visited.insert(dart);
				dart = rotation[darts[dart]];
			}
		}
		Dictionary topology = plan["topology"];
		topology["cycle_rank"] = (int64_t)1;
		topology["port_rotation_faces"] = faces;
		topology["port_rotation_genus"] = (int64_t)0;
	}
};

// directed.generate
Dictionary plan_level(Content &content, int64_t seed, std::string *error) {
	Dictionary config = dict({ { "exploration_rooms", (int64_t)14 }, { "world_map_gap_px", (int64_t)1024 } });
	Dictionary fit = pget(content.manifest, "local_layout_fit", Dictionary());
	Array fk = fit.keys();
	for (int64_t i = 0; i < fk.size(); i++) {
		config[fk[i]] = fit[fk[i]];
	}
	int64_t n = py::to_int(config["exploration_rooms"]);
	std::vector<std::string> available;
	for (auto &d : ORDINARY) {
		if (content.templates.count(d)) {
			available.push_back(d);
		}
	}
	// sides from each room's first authored variant: generation never moves a port's side
	std::map<std::string, int64_t> signatures;
	std::vector<std::string> all = FIXED;
	all.insert(all.end(), THREE_PORT.begin(), THREE_PORT.end());
	all.insert(all.end(), available.begin(), available.end());
	for (auto &d : all) {
		int64_t s = 0;
		for (auto &p : ports(content.templates[d][0])) {
			if (p["kind"] != Variant("core")) {
				s += p.get("side", Variant()) == Variant("left") ? 1 : -1;
			}
		}
		signatures[d] = s;
	}
	int64_t extra = n - (int64_t)FIXED.size() - (int64_t)THREE_PORT.size();
	int64_t fixed_delta = 0;
	for (auto *list : { &FIXED, &THREE_PORT }) {
		for (auto &d : *list) {
			fixed_delta += signatures[d];
		}
	}
	// itertools.combinations(available, extra)
	std::vector<std::vector<std::string>> choices;
	std::vector<int64_t> idx;
	std::function<void(int64_t)> combos = [&](int64_t start) {
		if ((int64_t)idx.size() == extra) {
			int64_t sum = fixed_delta;
			std::vector<std::string> row;
			for (int64_t i : idx) {
				sum += signatures[available[i]];
				row.push_back(available[i]);
			}
			if (sum == 0) {
				choices.push_back(row);
			}
			return;
		}
		for (int64_t i = start; i < (int64_t)available.size(); i++) {
			idx.push_back(i);
			combos(i + 1);
			idx.pop_back();
		}
	};
	if (extra >= 0) {
		combos(0);
	}
	if (choices.empty()) {
		*error = "SC exploration budget has no balanced authored left/right ports";
		return Dictionary();
	}
	for (int64_t attempt = 0; attempt < 64; attempt++) {
		PyRandom rng(stable_seed(seed, "directed-doors:" + std::to_string(attempt)));
		auto &optional = choices[(size_t)rng.choice_index((int64_t)choices.size())];
		Attempt a(content, seed, rng, error);
		Dictionary plan = a.run(optional, config);
		if (!a.mismatch) {
			return plan;
		}
	}
	*error = "SC could not connect fixed door directions for this seed";
	return Dictionary();
}

} // namespace

int64_t stable_seed(int64_t seed, const std::string &name) {
	std::string text = std::to_string(seed) + ":" + name;
	auto d = sha256((const uint8_t *)text.data(), text.size());
	uint32_t v = (uint32_t)d[0] << 24 | (uint32_t)d[1] << 16 | (uint32_t)d[2] << 8 | (uint32_t)d[3];
	return (int64_t)(v & 0x7fffffffU);
}

// scene.ScRunPack.room
Dictionary ScPack::room(const std::string &role, int64_t seed, std::string *error) {
	Dictionary rooms = plan_doc["rooms"];
	if (!rooms.has(py::str(role))) {
		*error = "Unknown room: " + role;
		return Dictionary();
	}
	Dictionary recipe = py::deepcopy(rooms[py::str(role)]);
	Dictionary props = ((Dictionary)recipe["world"])["worldprops_"];
	int64_t plan_seed = py::to_int(plan_doc["seed"]);
	props["seed_"] = seed & 0x7fffffff;
	props["zoneid_"] = plan_seed & 0xffffffff;
	props["gameid_"] = stable_seed(plan_seed, role);
	if (role != "boss") {
		// USER-REQUESTED 2026-11-11: "esc rooms should be schard rooms, not
		// just sc rooms, so that sbpe picks them up as such"; USER-STATED
		// "Use lowercase schard" (SBPE matches the zone string exactly; the
		// recorded Elite zones are iceHard, labHard, ...). The music and the
		// art (pvid) stay the Star Cathedral's.
		props["zone_"] = elite ? "schard" : "sc";
		props["music_"] = "sc";
	} else {
		props["music_"] = "sc_boss";
		if (elite) {
			// esc_run's own boss room is Elite too (the user's "schard", above)
			props["zone_"] = "schard";
		} else if (game) {
			// MEASURED, the `seg` world record of every raid recording
			// (~/Desktop/untitled folder/scboss_*.jsonl): the real Star
			// Cathedral boss room's zone is "" with music sc_boss. SBPE's
			// squid prediction (reference-plugins/squid_prediction.py:
			// `zone or music == b'sc_boss'`) recognises the fight only so;
			// with the source room's zone "sc" it never ran. USER-REPORTED
			// 2026-11-21: "squid prediction doesn't work in barsteak". An empty
			// zone is still sent (WorldProperties requires the field).
			props["zone_"] = "";
		}
		Dictionary objects = recipe["objects"], links = recipe["links"];
		Array keys = objects.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			if (pget((Dictionary)objects[keys[i]], "vid", Variant()) == Variant("lobbyportal")) {
				links[keys[i]] = dict({ { "destination", "home" }, { "external", true }, { "trigger", "interact" }, { "requires", "encounter:boss" } });
			}
		}
		// The arena's edges as retail publishes them (game runs; the worker
		// transcripts keep the source's room). MEASURED, the `spawn` records
		// of every raid recording (~/Desktop/untitled folder/scboss_*.jsonl):
		// the four vid-less boundary walls (ids 1-4: left x -272, right x
		// 1808, ceiling, floor) are draw: false, decorate: true -- collision
		// only -- and four zero-size terraintype-4 markers (ids 22-25, draw,
		// boundsworld, z 200) at the interior's corners give the world and
		// camera bounds (-256..1808 x 16..1984, the recordings' `bounds`).
		// The source room drew the walls and had no markers, so its bounds
		// took in the walls and the original client drew each one as a grey
		// strip down the arena's edge. USER-REPORTED 2026-11-21: "there is a
		// weird grey wall on the edge of the map in sc/esc, the barrier
		// should be there, but should be invisible."
		if (game) {
			Array world_objects = ((Dictionary)((Dictionary)((Dictionary)recipe["world"])["worldstate_"])["serverworld_"])["obj_"];
			for (int64_t i = 0; i < keys.size(); i++) {
				Dictionary p = objects[keys[i]];
				if (String(pget(p, "vid", "x")).is_empty() && py::eq(pget(p, "terraintype", Variant()), (int64_t)1) && py::truthy(pget(p, "draw", false))) {
					p["draw"] = false;
					p["decorate"] = true;
					int64_t oid = py::to_int(keys[i]);
					for (int64_t j = 0; j < world_objects.size(); j++) {
						Dictionary w = world_objects[j];
						if (py::to_int(w["objid_"]) == oid) {
							Dictionary wp = w["props_"];
							wp["draw_"] = false;
							wp["decorate_"] = true;
						}
					}
				}
			}
			const int64_t corners[4][3] = { { 22, -131072, 8192 }, { 23, -131072, 1015808 }, { 24, 925696, 1015808 }, { 25, 925696, 8192 } };
			for (auto &c : corners) {
				if (objects.has(c[0])) {
					continue;
				}
				objects[c[0]] = dict({ { "xmp", c[1] }, { "ymp", c[2] }, { "wmp", (int64_t)0 }, { "hmp", (int64_t)0 }, { "terraintype", (int64_t)4 }, { "vid", "" },
						{ "pose", (int64_t)1 }, { "facing", (int64_t)0 }, { "z", (int64_t)200 }, { "draw", true }, { "decorate", true }, { "boundsworld", true } });
				world_objects.push_back(dict({ { "objid_", c[0] }, { "props_", dict({ { "xmp_", c[1] }, { "ymp_", c[2] }, { "wmp_", (int64_t)0 }, { "hmp_", (int64_t)0 },
																				 { "terraintype_", (int64_t)4 }, { "vid_", "" }, { "pose_", (int64_t)1 }, { "facing_", (int64_t)0 },
																				 { "z_", (int64_t)200 }, { "draw_", true }, { "decorate_", true }, { "boundsworld_", true } }) } }));
			}
		}
	}
	return recipe;
}

Variant ScPack::plan() const {
	Dictionary out;
	Array keys = plan_doc.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		if (keys[i] != Variant("rooms")) {
			out[keys[i]] = plan_doc[keys[i]];
		}
	}
	return out;
}

Dictionary ScPack::props(const String &vid) const {
	if (vid.is_empty()) {
		return Dictionary();
	}
	return py::deepcopy(dynamic_templates_doc.get(vid, Dictionary()));
}

std::unique_ptr<Pack> make_pack(std::shared_ptr<Archive> archive, int64_t seed, std::string *error) {
	auto pack = std::make_unique<ScPack>();
	pack->archive = archive;
	std::shared_ptr<Layouts> layouts = Layouts::load(*archive);
	Content content(*archive, layouts, error);
	pack->dynamic_templates_doc = content.dynamic_templates;
	pack->dynamic_template_variants = content.dynamic_template_variants;
	pack->plan_doc = plan_level(content, seed, error);
	if (pack->plan_doc.is_empty()) {
		pack->plan_doc["rooms"] = Dictionary();
	}
	return pack;
}

std::optional<std::array<int64_t, 2>> arrival(const Dictionary &recipe, const String &entry, double wmp, double hmp, std::string *error) {
	Dictionary meta = recipe["metadata"], objects = recipe["objects"];
	Array mports = pget(meta, "ports", Array());
	Dictionary port;
	for (int64_t i = 0; i < mports.size(); i++) {
		if (((Dictionary)mports[i]).get("entry", Variant()) == Variant(entry)) {
			port = mports[i];
			break;
		}
	}
	if (port.is_empty()) {
		return std::nullopt;
	}
	Array e = ((Dictionary)recipe["entries"])[entry];
	Array footprint = pget(meta, "spawn_footprint_mp", arr({ (int64_t)7680, (int64_t)17920 }));
	double fx = num(e[0]) + (num(footprint[0]) - wmp) / 2, fy = num(e[1]) + num(footprint[1]) - hmp;
	int64_t x = py::round(fx), y = py::round(fy);
	bool core = port["kind"] == Variant("core");
	bool left = port.get("side", Variant()) == Variant("left");
	if (!core) {
		Dictionary trigger = objects[py::to_int(port["trigger_id"])];
		if (box_overlaps((double)x, (double)y, wmp, hmp, trigger)) {
			x = left ? (int64_t)(num(pget(trigger, "xmp")) + num(pget(trigger, "wmp")) + 256) : (int64_t)(num(pget(trigger, "xmp")) - wmp - 256);
		}
	}
	struct T {
		double x, y, w, h;
		int64_t shape;
	};
	std::vector<T> terrain;
	Array keys = objects.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Dictionary row = objects[keys[i]];
		Variant t = pget(row, "terraintype", Variant());
		if (t.get_type() == Variant::INT && ((int64_t)t == 1 || (int64_t)t == 2) && num(pget(row, "wmp")) > 0 && num(pget(row, "hmp")) > 0) {
			terrain.push_back({ num(pget(row, "xmp")), num(pget(row, "ymp")), num(pget(row, "wmp")), num(pget(row, "hmp")), py::to_int(pget(row, "shapetype")) });
		}
	}
	std::vector<Dictionary> triggers;
	for (int64_t i = 0; i < mports.size(); i++) {
		Dictionary p = mports[i];
		if (p["kind"] != Variant("core") && p.has("trigger_id") && objects.has(p["trigger_id"])) {
			triggers.push_back(objects[p["trigger_id"]]);
		}
	}
	auto is_free = [&](double px, double py_) {
		for (auto &t : triggers) {
			if (box_overlaps(px, py_, wmp, hmp, t)) {
				return false;
			}
		}
		for (auto &t : terrain) {
			if (efb::swept_shape(t.x, t.y, t.w, t.h, t.shape, px, py_, px, py_, wmp, hmp, true, 1.)) {
				return false;
			}
		}
		return true;
	};
	if (is_free((double)x, (double)y)) {
		return std::array<int64_t, 2>{ x, y };
	}
	int64_t inward = left ? 1 : -1;
	bool found = false;
	std::tuple<bool, double, double, int64_t, int64_t> best;
	for (int64_t depth : { 0, 8, 16, 32, 48, 64, 96, 128, 192, 256 }) {
		int64_t px = x + inward * depth * 256;
		std::vector<double> tops;
		for (auto &t : terrain) {
			auto top = efb::surface(t.x, t.y, t.w, t.h, t.shape, (double)px, wmp);
			if (top) {
				tops.push_back(*top);
			}
		}
		std::set<int64_t> ys = { y };
		for (double top : tops) {
			if (std::fabs(top - (double)y - hmp) <= 192 * 256) {
				ys.insert(py::round(top - hmp));
			}
		}
		for (int64_t py_ : ys) {
			if (is_free((double)px, (double)py_)) {
				bool supported = false;
				for (double top : tops) {
					supported = supported || std::fabs((double)py_ + hmp - top) <= 1;
				}
				auto choice = std::make_tuple(!supported, (double)((px - x) * (px - x) + (py_ - y) * (py_ - y)), (double)std::llabs(py_ - y), px, py_);
				if (!found || choice < best) {
					best = choice;
					found = true;
				}
			}
		}
	}
	if (!found) {
		*error = "SC door has no clear arrival for shell: " + py::utf8(entry);
		return std::nullopt;
	}
	return std::array<int64_t, 2>{ std::get<3>(best), std::get<4>(best) };
}

} // namespace sc
} // namespace fullrun
