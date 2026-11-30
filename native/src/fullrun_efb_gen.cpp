// The Elite Frozen Blight's room generators (localserver/maps/efb_run:
// generator.py EfbModuleGenerator, sloped_generator.py EfbSlopedGenerator,
// tower_generator.py EfbTowerGenerator, and their validators), in C++ for the
// full-run port (research/docs/FULL_RUN_NATIVE_PORT.md). Same draws from the
// same PyRandom seeds, same dict key order, same digests.

#include "fullrun_efb_gen.h"
#include <mutex>

#include "fullrun_py_random.h"

#include <algorithm>
#include <cmath>
#include <set>

using namespace godot;

namespace fullrun {
namespace efb {

using gen::digest;
using gen::num;
using gen::rect;
using gen::refs;
using gen::relocate;

namespace {

const int64_t FOOTPRINTS[2][2] = { { 10240, 20480 }, { 15360, 21504 } };

inline Variant pget(const Dictionary &p, const char *key, const Variant &fallback = (int64_t)0) {
	return p.has(key) ? p[key] : fallback;
}

inline bool terrain_in(const Dictionary &p, std::initializer_list<int64_t> values) {
	Variant t = pget(p, "terraintype", Variant());
	if (t.get_type() != Variant::INT) {
		return false;
	}
	for (int64_t v : values) {
		if ((int64_t)t == v) {
			return true;
		}
	}
	return false;
}

String str_of(const std::string &s) { return py::str(s); }

Array ints_array(const std::vector<int64_t> &v) {
	Array out;
	for (int64_t x : v) {
		out.push_back(x);
	}
	return out;
}

std::set<int64_t> key_set(const Dictionary &d) {
	std::set<int64_t> out;
	Array keys = d.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		out.insert((int64_t)keys[i]);
	}
	return out;
}

bool fail(std::string *error, const std::string &message) {
	if (error != nullptr && error->empty()) {
		*error = message;
	}
	return false;
}

// Python's ==: 1 == 1.0, dicts and lists by content
bool py_equal(const Variant &a, const Variant &b) {
	Variant::Type ta = a.get_type(), tb = b.get_type();
	bool na = ta == Variant::INT || ta == Variant::FLOAT || ta == Variant::BOOL;
	bool nb = tb == Variant::INT || tb == Variant::FLOAT || tb == Variant::BOOL;
	if (na && nb) {
		return num(a) == num(b);
	}
	if (ta == Variant::DICTIONARY && tb == Variant::DICTIONARY) {
		Dictionary x = a, y = b;
		if (x.size() != y.size()) {
			return false;
		}
		Array keys = x.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			if (!y.has(keys[i]) || !py_equal(x[keys[i]], y[keys[i]])) {
				return false;
			}
		}
		return true;
	}
	if (ta == Variant::ARRAY && tb == Variant::ARRAY) {
		Array x = a, y = b;
		if (x.size() != y.size()) {
			return false;
		}
		for (int64_t i = 0; i < x.size(); i++) {
			if (!py_equal(x[i], y[i])) {
				return false;
			}
		}
		return true;
	}
	if (ta != tb) {
		return false;
	}
	return a == b;
}

// --- exact rationals for the polygon clip (fractions.Fraction) ---------------------------

struct Frac {
	__int128 n = 0, d = 1;
	static __int128 gcd(__int128 a, __int128 b) {
		if (a < 0) a = -a;
		if (b < 0) b = -b;
		while (b) {
			__int128 t = a % b;
			a = b;
			b = t;
		}
		return a;
	}
	Frac() {}
	Frac(int64_t v) : n(v), d(1) {}
	Frac(__int128 nn, __int128 dd) : n(nn), d(dd) { reduce(); }
	void reduce() {
		if (d < 0) {
			n = -n;
			d = -d;
		}
		__int128 g = gcd(n, d);
		if (g > 1) {
			n /= g;
			d /= g;
		}
	}
	Frac operator+(const Frac &o) const { return Frac(n * o.d + o.n * d, d * o.d); }
	Frac operator-(const Frac &o) const { return Frac(n * o.d - o.n * d, d * o.d); }
	Frac operator*(const Frac &o) const { return Frac(n * o.n, d * o.d); }
	Frac operator/(const Frac &o) const { return Frac(n * o.d, d * o.n); }
	bool operator<=(const Frac &o) const { return n * o.d <= o.n * d; }
	bool operator>=(const Frac &o) const { return n * o.d >= o.n * d; }
	bool operator!=(const Frac &o) const { return n != o.n || d != o.d; }
};

struct FPoint {
	Frac x, y;
	const Frac &at(int axis) const { return axis == 0 ? x : y; }
};

std::vector<FPoint> polygon(const Dictionary &p, std::string *error) {
	Array r = rect(p);
	Frac x((int64_t)num(r[0])), y((int64_t)num(r[1])), w((int64_t)num(r[2])), h((int64_t)num(r[3]));
	int64_t shape = (int64_t)num(pget(p, "shapetype"));
	switch (shape) {
		case 0: return { { x, y }, { x + w, y }, { x + w, y + h }, { x, y + h } };
		case 1: return { { x, y + h }, { x + w, y }, { x + w, y + h } };
		case 2: return { { x, y }, { x + w, y + h }, { x, y + h } };
		case 3: return { { x, y }, { x + w, y }, { x, y + h } };
		case 4: return { { x, y }, { x + w, y }, { x + w, y + h } };
		default: fail(error, "Unknown EFB native shape"); return {};
	}
}

} // namespace

// sloped_generator.polygon_overlap
bool polygon_overlap(const Dictionary &p, double bx, double by, double bw, double bh, std::string *error) {
	std::vector<FPoint> poly = polygon(p, error);
	struct Clip {
		int axis;
		Frac bound;
		bool greater;
	};
	Clip clips[4] = { { 0, Frac((int64_t)bx), true }, { 0, Frac((int64_t)(bx + bw)), false }, { 1, Frac((int64_t)by), true },
		{ 1, Frac((int64_t)(by + bh)), false } };
	for (const Clip &c : clips) {
		if (poly.empty()) {
			return false;
		}
		std::vector<FPoint> out;
		FPoint previous = poly.back();
		for (const FPoint &point : poly) {
			bool a = c.greater ? previous.at(c.axis) >= c.bound : previous.at(c.axis) <= c.bound;
			bool b = c.greater ? point.at(c.axis) >= c.bound : point.at(c.axis) <= c.bound;
			if (a != b) {
				Frac t = (c.bound - previous.at(c.axis)) / (point.at(c.axis) - previous.at(c.axis));
				out.push_back({ previous.x + t * (point.x - previous.x), previous.y + t * (point.y - previous.y) });
			}
			if (b) {
				out.push_back(point);
			}
			previous = point;
		}
		poly = out;
	}
	Frac total(0);
	for (size_t i = 0; i < poly.size(); i++) {
		const FPoint &a = poly[i];
		const FPoint &b = poly[(i + 1) % poly.size()];
		total = total + (a.x * b.y - b.x * a.y);
	}
	return total.n != 0;
}

// sloped_generator.support_measure: (total, center)
std::pair<double, bool> support_measure(const Dictionary &objects, double x, double y, double w, double h) {
	double feet = y + h;
	std::vector<std::pair<double, double>> spans;
	Array keys = objects.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Dictionary p = objects[keys[i]];
		if (!terrain_in(p, { 1, 2 }) || py::truthy(pget(p, "shapetype", Variant())) || py::truthy(pget(p, "move", Variant()))) {
			continue;
		}
		Array r = rect(p);
		double px = num(r[0]), py_ = num(r[1]), pw = num(r[2]);
		if (std::abs(py_ - feet) <= 1 && px < x + w && px + pw > x) {
			spans.emplace_back(std::max(x, px), std::min(x + w, px + pw));
		}
	}
	std::sort(spans.begin(), spans.end());
	double end = x, total = 0;
	bool center = false;
	for (const auto &s : spans) {
		total += std::max(0.0, s.second - std::max(s.first, end));
		end = std::max(end, s.second);
		center = center || (s.first <= x + w / 2 && x + w / 2 <= s.second);
	}
	return { total, center };
}

// generator.geometry_sha
std::string geometry_sha(const Dictionary &objects) {
	Array rows;
	Array keys = objects.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Dictionary p = objects[keys[i]];
		if (!terrain_in(p, { 1, 2 })) {
			continue;
		}
		Array row;
		row.push_back(pget(p, "vid", String()));
		Array r = rect(p);
		for (int64_t j = 0; j < 4; j++) {
			row.push_back(r[j]);
		}
		row.push_back(pget(p, "shapetype"));
		row.push_back(pget(p, "terraintype"));
		rows.push_back(row);
	}
	return digest(py::sorted(rows));
}

// scene.EfbRunPack._set_objects
void set_objects(Dictionary &room, std::string *error) {
	static std::shared_ptr<Layouts> layouts;
	// made once, on the first request, for every kernel: std::call_once, so
	// rooms' kernels on several threads never see it half made (main session,
	// 2026-11-22: rooms in parallel in the standalone)
	static std::once_flag layouts_once;
	std::call_once(layouts_once, [] {
		layouts = Layouts::load(*Archive::open("reference.zip"));
	});
	Dictionary objects = room["objects"];
	Array ids = py::sorted(objects.keys());
	Array rows;
	for (int64_t i = 0; i < ids.size(); i++) {
		Dictionary row;
		row["objid_"] = (int64_t)ids[i];
		row["props_"] = gen::normalize(*layouts, "Properties", objects[ids[i]], error);
		rows.push_back(row);
	}
	Dictionary world = room["world"];
	Dictionary state = world["worldstate_"];
	Dictionary server = state["serverworld_"];
	server["obj_"] = rows;
	state.erase("clientworld_");
	world["worldid_"] = (int64_t)2;
}

// generator.base_version
std::string base_version(Archive &archive) {
	const std::string root = "maps/efb_run/";
	Dictionary scene = archive.json(root + "scene.json");
	Dictionary rooms;
	Dictionary scene_rooms = scene["rooms"];
	Array roles = scene_rooms.keys();
	for (int64_t i = 0; i < roles.size(); i++) {
		Array paths = scene_rooms[roles[i]];
		for (int64_t j = 0; j < paths.size(); j++) {
			rooms[paths[j]] = archive.json(root + py::utf8(paths[j]));
		}
	}
	Dictionary value;
	value["scene"] = scene;
	value["rooms"] = rooms;
	return digest(value);
}

// generator.arrival_groups
std::vector<std::set<int64_t>> arrival_groups(const Dictionary &room) {
	std::vector<std::set<int64_t>> groups;
	Dictionary metadata = room["metadata"];
	Dictionary support = metadata["entry_support"];
	Dictionary entries = room["entries"];
	Array names = support.keys();
	for (int64_t i = 0; i < names.size(); i++) {
		Dictionary proof = support[names[i]];
		int64_t anchor = (int64_t)num(proof["anchor_objid"]);
		Array point = entries[names[i]];
		Dictionary body;
		body["xmp"] = point[0];
		body["ymp"] = point[1];
		body["wmp"] = FOOTPRINTS[0][0];
		body["hmp"] = FOOTPRINTS[0][1];
		std::set<int64_t> group{ anchor };
		for (int64_t s : gen::supports(room["objects"], body)) {
			group.insert(s);
		}
		groups.push_back(group);
	}
	return groups;
}

// generator.validate (the flat sequence)
bool validate_flat(const Dictionary &room, const Dictionary *original, std::string *error) {
	Dictionary objects = room["objects"];
	Array keys = objects.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		for (int64_t r : refs(objects[keys[i]])) {
			if (!objects.has(r)) {
				return fail(error, "Ice module lost object reference: " + std::to_string((int64_t)keys[i]));
			}
		}
	}
	Dictionary creators = room["creators"];
	Array cids = creators.keys();
	for (int64_t i = 0; i < cids.size(); i++) {
		if (!objects.has(cids[i]) || !objects.has(creators[cids[i]])) {
			return fail(error, "Ice module lost creator relationship");
		}
	}
	Array links = ((Dictionary)room["links"]).keys();
	for (int64_t i = 0; i < links.size(); i++) {
		if (!objects.has(links[i])) {
			return fail(error, "Ice module lost navigation body");
		}
	}
	Dictionary entries = room["entries"];
	Array names = entries.keys();
	for (int64_t i = 0; i < names.size(); i++) {
		Array point = entries[names[i]];
		for (const auto &fp : FOOTPRINTS) {
			double width = (double)fp[0], height = (double)fp[1];
			Array body;
			body.push_back(num(point[0]) + ((double)FOOTPRINTS[0][0] - width) / 2);
			body.push_back(num(point[1]) + (double)FOOTPRINTS[0][1] - height);
			body.push_back(width);
			body.push_back(height);
			for (int64_t k = 0; k < keys.size(); k++) {
				Dictionary p = objects[keys[k]];
				if (terrain_in(p, { 1 }) && gen::overlaps(body, rect(p))) {
					return fail(error, "Ice arrival blocked: " + py::utf8(names[i]));
				}
			}
		}
	}
	Dictionary metadata = room["metadata"];
	Dictionary marker = objects[metadata["spawn_marker_id"]];
	Array spawn = room["spawn"];
	if (num(marker["xmp"]) != num(spawn[0]) + (double)FOOTPRINTS[0][0] / 2 || num(marker["ymp"]) != num(spawn[1]) + (double)FOOTPRINTS[0][1]) {
		return fail(error, "Ice spawn marker/arrival disagree");
	}
	if (original != nullptr) {
		Dictionary before_objects = (*original)["objects"];
		Dictionary generation = metadata.get("generation", Dictionary());
		Dictionary source = generation.get("added_source", Dictionary());
		for (int64_t i = 0; i < keys.size(); i++) {
			Variant oid = keys[i];
			Dictionary p = objects[oid];
			if (num(pget(p, "ownertype", Variant())) != 2 || num(pget(p, "hitpoints")) <= 0 || pget(p, "ownertype", Variant()).get_type() == Variant::NIL) {
				continue;
			}
			Variant before = before_objects.get(oid, Variant());
			if (py::truthy(before) && !gen::supports(before_objects, before, oid).empty() && gen::supports(objects, p, oid).empty()) {
				return fail(error, "Ice creature lost source feet support: " + std::to_string((int64_t)oid));
			}
			for (int64_t k = 0; k < keys.size(); k++) {
				Dictionary q = objects[keys[k]];
				if (!terrain_in(q, { 1 }) || !gen::overlaps(rect(p), rect(q))) {
					continue;
				}
				Variant old_wall = before_objects.get(keys[k], Variant());
				if (!py::truthy(before) || !py::truthy(old_wall) || !gen::overlaps(rect(before), rect(old_wall))) {
					Variant a = source.get(py::to_str(oid), Variant());
					Variant b = source.get(py::to_str(keys[k]), Variant());
					if (!(py::truthy(a) && py::truthy(b) && py_equal(((Dictionary)a)["module"], ((Dictionary)b)["module"])
								&& gen::overlaps(((Dictionary)a)["rect"], ((Dictionary)b)["rect"]))) {
						return fail(error, "New Ice wall intersects creature: (" + std::to_string((int64_t)oid) + ", "
										+ std::to_string((int64_t)keys[k]) + ")");
					}
				}
			}
		}
	}
	return true;
}

// sloped_generator.validate
bool validate_sloped(const Dictionary &room, const Dictionary *original, std::string *error) {
	Dictionary objects = room["objects"];
	std::set<int64_t> ids = key_set(objects);
	Array keys = objects.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		for (int64_t r : refs(objects[keys[i]])) {
			if (r && !ids.count(r)) {
				return fail(error, "XY module lost native object reference " + std::to_string((int64_t)keys[i]));
			}
		}
	}
	Dictionary creators = room["creators"];
	Array cids = creators.keys();
	for (int64_t i = 0; i < cids.size(); i++) {
		if (!ids.count((int64_t)cids[i]) || !ids.count((int64_t)num(creators[cids[i]]))) {
			return fail(error, "XY module creator closure lost");
		}
	}
	Array links = ((Dictionary)room["links"]).keys();
	for (int64_t i = 0; i < links.size(); i++) {
		if (!ids.count((int64_t)links[i])) {
			return fail(error, "XY module lost native navigation body");
		}
	}
	Dictionary entries = room["entries"];
	Array names = entries.keys();
	for (int64_t i = 0; i < names.size(); i++) {
		Array point = entries[names[i]];
		for (const auto &fp : FOOTPRINTS) {
			int64_t w = fp[0], h = fp[1];
			double bx = (double)((int64_t)num(point[0]) + py::floordiv(FOOTPRINTS[0][0] - w, (int64_t)2));
			double by = (double)((int64_t)num(point[1]) + FOOTPRINTS[0][1] - h);
			for (int64_t k = 0; k < keys.size(); k++) {
				Dictionary p = objects[keys[k]];
				if (terrain_in(p, { 1 }) && polygon_overlap(p, bx, by, (double)w, (double)h, error)) {
					return fail(error, "XY arrival blocked by exact native polygon: " + py::utf8(names[i]));
				}
			}
			auto measure = support_measure(objects, bx, by, (double)w, (double)h);
			if (!measure.second) {
				return fail(error, "XY arrival lost native feet-center support: " + py::utf8(names[i]));
			}
			if (original != nullptr) {
				Array p0 = ((Dictionary)(*original)["entries"])[names[i]];
				double ox = (double)((int64_t)num(p0[0]) + py::floordiv(FOOTPRINTS[0][0] - w, (int64_t)2));
				double oy = (double)((int64_t)num(p0[1]) + FOOTPRINTS[0][1] - h);
				if (measure.first < support_measure((*original)["objects"], ox, oy, (double)w, (double)h).first) {
					return fail(error, "XY arrival lost original support extent: " + py::utf8(names[i]));
				}
			}
		}
	}
	Dictionary metadata = room["metadata"];
	Dictionary marker = objects[metadata["spawn_marker_id"]];
	Array spawn = room["spawn"];
	if (num(marker["xmp"]) != num(spawn[0]) + (double)FOOTPRINTS[0][0] / 2 || num(marker["ymp"]) != num(spawn[1]) + (double)FOOTPRINTS[0][1]) {
		return fail(error, "XY marker/spawn disagrees");
	}
	return true;
}

// sloped_generator.source_signature
std::string source_signature(const Dictionary &room) {
	Dictionary world = room["world"];
	Dictionary wp = py::deepcopy(world["worldprops_"]);
	wp.erase("seed_");
	Dictionary value;
	value["worldprops"] = wp;
	for (const char *k : { "role", "variant", "objects", "creators", "links", "switches", "entries", "spawn" }) {
		value[k] = room[k];
	}
	Dictionary metadata = room["metadata"];
	value["entry_support"] = metadata["entry_support"];
	value["spawn_marker"] = metadata["spawn_marker_id"];
	return digest(value);
}

// --- EfbModuleGenerator ------------------------------------------------------------

ModuleGenerator::ModuleGenerator(Archive &archive, std::string *error) {
	data = py::deepcopy(archive.json("maps/efb_run/modules/pool.json"));
	Dictionary rest = data.duplicate(false);
	rest.erase("content_version");
	if (py::str(digest(rest)) != (String)data["content_version"]) {
		fail(error, "Ice module pool fingerprint mismatch");
		return;
	}
	if (py::str(base_version(archive)) != (String)data["base_content_version"]) {
		fail(error, "Ice module pool/base content differs");
		return;
	}
	Dictionary adapter;
	for (const char *name : { "generator.py", "scene.py" }) {
		adapter[name] = str_of(gen::sha256_file(archive, std::string("localserver/maps/efb_run/") + name));
	}
	versions["pool"] = data["content_version"];
	versions["base"] = data["base_content_version"];
	versions["adapter"] = str_of(digest(adapter));
	Dictionary templates = data["templates"];
	Array keys = templates.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Dictionary module = templates[keys[i]];
		for (const char *field : { "objects", "creators" }) {
			module[field] = gen::int_keys(module[field]);
		}
	}
}

Dictionary ModuleGenerator::generate(const Dictionary &room_in, int64_t seed, std::string *error) {
	Dictionary original = py::deepcopy(room_in);
	Dictionary room = py::deepcopy(room_in);
	Dictionary recipes = data["recipes"];
	Array rules = recipes.get(room["variant"], Array());
	String role = room["role"];
	Dictionary metadata = room["metadata"];
	if (role == "mid" || role == "boss" || rules.is_empty()) {
		Dictionary g;
		g["mode"] = "retained-native-skeleton";
		g["reason"] = "Fixed encounter or no complete native interface recovered";
		g["geometry_changed"] = false;
		g["content_version"] = data["content_version"];
		metadata["generation"] = g;
		return room;
	}
	seed = seed & 0x7fffffff;
	PyRandom rng;
	rng.seed_bytes("efb-native-sequence-v1:" + py::utf8(room["variant"]) + ":" + std::to_string(seed));
	Dictionary rule = rules[rng.randrange(0, rules.size(), 1)];
	Dictionary templates = data["templates"];
	Array rule_templates = rule["templates"];
	int64_t counts[3] = { 1, 2, 3 };
	int64_t count = counts[rng.choice_index(3)];
	Array lengths_set;
	{
		std::set<int64_t> seen;
		for (int64_t i = 0; i < rule_templates.size(); i++) {
			seen.insert((int64_t)num(((Dictionary)templates[rule_templates[i]])["width_mp"]));
		}
		for (int64_t v : seen) {
			lengths_set.push_back(v);
		}
	}
	Array module_ids;
	for (int64_t c = 0; c < count; c++) {
		int64_t length = lengths_set[rng.choice_index(lengths_set.size())];
		Array choices;
		for (int64_t i = 0; i < rule_templates.size(); i++) {
			if ((int64_t)num(((Dictionary)templates[rule_templates[i]])["width_mp"]) == length) {
				choices.push_back(rule_templates[i]);
			}
		}
		module_ids.push_back(choices[rng.choice_index(choices.size())]);
	}
	if (!rng.error.empty()) {
		fail(error, rng.error);
		return Dictionary();
	}
	Array modules;
	int64_t width = 0;
	for (int64_t i = 0; i < module_ids.size(); i++) {
		Dictionary m = templates[module_ids[i]];
		modules.push_back(m);
		width += (int64_t)num(m["width_mp"]);
	}
	int64_t direction = (int64_t)num(rule["direction"]);
	int64_t shift = direction * width;
	std::set<int64_t> moving;
	Array moving_ids = rule["moving_ids"];
	for (int64_t i = 0; i < moving_ids.size(); i++) {
		moving.insert((int64_t)num(moving_ids[i]));
	}
	Dictionary objects = room["objects"];
	Dictionary creators = room["creators"];
	Dictionary identity;
	Array object_keys = objects.keys();
	for (int64_t i = 0; i < object_keys.size(); i++) {
		identity[object_keys[i]] = object_keys[i];
	}
	int64_t marker_id = (int64_t)num(metadata["spawn_marker_id"]);
	bool bad = moving.count(marker_id) > 0;
	for (int64_t id : moving) {
		bad = bad || !objects.has(id);
	}
	for (int64_t i = 0; i < object_keys.size() && !bad; i++) {
		bool in = moving.count((int64_t)object_keys[i]) > 0;
		for (int64_t r : refs(objects[object_keys[i]])) {
			if (in != (moving.count(r) > 0)) {
				bad = true;
			}
		}
	}
	Array creator_keys = creators.keys();
	for (int64_t i = 0; i < creator_keys.size() && !bad; i++) {
		if ((moving.count((int64_t)creator_keys[i]) > 0) != (moving.count((int64_t)num(creators[creator_keys[i]])) > 0)) {
			bad = true;
		}
	}
	for (const auto &group : arrival_groups(room)) {
		bool touches = false, all = true;
		for (int64_t id : group) {
			touches = touches || moving.count(id);
			all = all && moving.count(id);
		}
		if (touches && !all) {
			bad = true;
		}
	}
	if (bad) {
		fail(error, "Ice graph cut splits source relationships/navigation");
		return Dictionary();
	}
	// `for oid in moving`: a set of ints iterates in hash order, which for
	// small ints is their order modulo the table size; the moves commute
	for (int64_t id : moving) {
		objects[id] = relocate(objects[id], shift, 0, identity, error);
	}
	Dictionary support = metadata["entry_support"];
	Dictionary entries = room["entries"];
	Array names = support.keys();
	for (int64_t i = 0; i < names.size(); i++) {
		Dictionary proof = support[names[i]];
		if (moving.count((int64_t)num(proof["anchor_objid"]))) {
			Array entry = entries[names[i]];
			entry[0] = (int64_t)num(entry[0]) + shift;
			Array feet = proof["nativeFeet"];
			feet[0] = feet[0].get_type() == Variant::FLOAT ? Variant(num(feet[0]) + (double)shift) : Variant((int64_t)num(feet[0]) + shift);
		}
	}
	int64_t next_id = gen::max_key(objects) + 1000;
	int64_t offset = 0;
	Array inserted;
	Dictionary added_source;
	for (int64_t index = 0; index < module_ids.size(); index++) {
		Dictionary module = modules[index];
		int64_t mw = (int64_t)num(module["width_mp"]);
		int64_t x = direction > 0 ? (int64_t)num(rule["plane_mp"]) + offset : (int64_t)num(rule["plane_mp"]) - offset - mw;
		Array origin = module["origin"];
		int64_t dx = x - (int64_t)num(origin[0]);
		int64_t dy = (int64_t)num(rule["y0_mp"]) - (int64_t)num(origin[1]);
		Dictionary mobjects = module["objects"];
		Array sorted_ids = py::sorted(mobjects.keys());
		Dictionary mapping;
		for (int64_t n = 0; n < sorted_ids.size(); n++) {
			mapping[sorted_ids[n]] = next_id + n;
		}
		next_id += sorted_ids.size();
		Array mkeys = mobjects.keys();
		for (int64_t n = 0; n < mkeys.size(); n++) {
			Dictionary p = mobjects[mkeys[n]];
			objects[mapping[mkeys[n]]] = relocate(p, dx, dy, mapping, error);
			Dictionary src;
			src["module"] = index;
			src["source_id"] = mkeys[n];
			src["rect"] = rect(p);
			added_source[py::to_str(mapping[mkeys[n]])] = src;
		}
		Dictionary mcreators = module["creators"];
		Array ckeys = mcreators.keys();
		for (int64_t n = 0; n < ckeys.size(); n++) {
			creators[mapping[ckeys[n]]] = mapping[mcreators[ckeys[n]]];
		}
		Dictionary row;
		row["template"] = module_ids[index];
		row["source"] = module["source"];
		row["object_id_map"] = mapping;
		Array translation;
		translation.push_back(dx);
		translation.push_back(dy);
		row["translation_mp"] = translation;
		inserted.push_back(row);
		offset += mw;
	}
	Dictionary g;
	g["mode"] = "native-ice-module-sequence";
	g["seed"] = seed;
	g["base_variant"] = original["variant"];
	g["rule"] = rule["id"];
	std::vector<int64_t> moving_sorted(moving.begin(), moving.end());
	g["moving_source_ids"] = ints_array(moving_sorted);
	Array translation;
	translation.push_back(shift);
	translation.push_back((int64_t)0);
	g["translation_mp"] = translation;
	g["modules"] = inserted;
	g["added_source"] = added_source;
	g["geometry_sha"] = str_of(geometry_sha(objects));
	g["content_version"] = str_of(digest(versions));
	g["component_versions"] = py::deepcopy(versions);
	g["evidence"] = "D full Ice objects/creatures/devices; FIT native boundary; SIM sequence count/weights";
	g["limits"] = "Horizontal connectors only; complete original tower grammar and branching remain incomplete";
	metadata["generation"] = g;
	int64_t max_id = gen::max_key(objects);
	metadata["max_objid"] = max_id;
	metadata["dynamic_id_start"] = max_id + 1000;
	Array walls;
	object_keys = objects.keys();
	for (int64_t i = 0; i < object_keys.size(); i++) {
		Dictionary p = objects[object_keys[i]];
		if (p.has("vid") && (String)p["vid"] == "ice.wall") {
			walls.push_back(object_keys[i]);
		}
	}
	metadata["structural_wall_ids"] = walls;
	room["variant"] = (String)room["variant"] + "-assembled-" + ((String)g["geometry_sha"]).substr(0, 12);
	Dictionary world = room["world"];
	Dictionary wp = world["worldprops_"];
	wp["seed_"] = seed;
	if (!validate_flat(room, &original, error)) {
		return Dictionary();
	}
	set_objects(room, error);
	return room;
}

// --- EfbSlopedGenerator ------------------------------------------------------------

SlopedGenerator::SlopedGenerator(Archive &archive, std::string *error) {
	data = py::deepcopy(archive.json("maps/efb_run/modules/sloped-pool.json"));
	Dictionary rest = data.duplicate(false);
	rest.erase("content_version");
	if (py::str(digest(rest)) != (String)data["content_version"]) {
		fail(error, "XY native pool fingerprint mismatch");
		return;
	}
	if (py::str(base_version(archive)) != (String)data["base_content_version"]) {
		fail(error, "XY source native content version changed");
		return;
	}
	Dictionary templates = data["templates"];
	Array keys = templates.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Dictionary module = templates[keys[i]];
		for (const char *field : { "objects", "creators" }) {
			module[field] = gen::int_keys(module[field]);
		}
	}
	Dictionary adapter;
	for (const char *path : { "efb_run/sloped_generator.py", "efb_run/scene.py", "efb_run/generator.py", "eub_run/generator.py" }) {
		adapter[path] = str_of(gen::sha256_file(archive, std::string("localserver/maps/") + path));
	}
	versions["pool"] = data["content_version"];
	versions["base"] = data["base_content_version"];
	versions["adapter"] = str_of(digest(adapter));
}

Array SlopedGenerator::contacts(const Variant &left, const Variant &right, const Variant &role) const {
	Dictionary all = data["contacts"];
	Array keys = py::sorted(all.keys());
	Array out;
	for (int64_t i = 0; i < keys.size(); i++) {
		Dictionary c = all[keys[i]];
		if (py_equal(c["role"], role) && py_equal(c["left_signature"], left) && py_equal(c["right_signature"], right)) {
			out.push_back(keys[i]);
		}
	}
	return out;
}

void SlopedGenerator::visit(const Dictionary &rule, int64_t count, const Variant &signature, Array modules, Array joints, Array &result) const {
	Variant role = rule["role"];
	Dictionary templates = data["templates"];
	if (modules.size() == count) {
		Array cs = contacts(signature, rule["right_signature"], role);
		for (int64_t i = 0; i < cs.size(); i++) {
			Array j = joints.duplicate(false);
			j.push_back(cs[i]);
			Array plan;
			plan.push_back(modules);
			plan.push_back(j);
			result.push_back(plan);
		}
		return;
	}
	Array choices = rule["templates"];
	for (int64_t i = 0; i < choices.size(); i++) {
		Dictionary module = templates[choices[i]];
		Dictionary left = module["left"];
		Array cs = contacts(signature, left["signature"], role);
		for (int64_t k = 0; k < cs.size(); k++) {
			Array m = modules.duplicate(false);
			m.push_back(choices[i]);
			Array j = joints.duplicate(false);
			j.push_back(cs[k]);
			visit(rule, count, ((Dictionary)module["right"])["signature"], m, j, result);
		}
	}
}

Dictionary SlopedGenerator::generate(const Dictionary &room_in, int64_t seed, std::string *error) {
	Dictionary original = py::deepcopy(room_in);
	Dictionary room = py::deepcopy(room_in);
	seed = seed & 0x7fffffff;
	Dictionary components = versions.duplicate(false);
	components["source_recipe"] = str_of(source_signature(room));
	String version = str_of(digest(components));
	Dictionary recipes = data["recipes"];
	Array rules = recipes.get(room["variant"], Array());
	String role = room["role"];
	bool in_roles = role == "sector_2" || role == "final_approach";
	Dictionary signatures = data["source_signatures"];
	if (in_roles && (!signatures.has(room["variant"]) || py::str(source_signature(room)) != (String)signatures[room["variant"]])) {
		fail(error, "XY requires an unchanged confirmed original source recipe");
		return Dictionary();
	}
	Dictionary metadata = room["metadata"];
	if (!in_roles || rules.is_empty()) {
		Dictionary g;
		g["mode"] = "retained-native-xy-skeleton";
		g["geometry_changed"] = false;
		g["reason"] = "Fixed encounter/tower or no whole native clean port; no fake crop";
		g["content_version"] = version;
		g["component_versions"] = components;
		metadata["generation"] = g;
		return room;
	}
	PyRandom rng;
	rng.seed_bytes("efb-native-xy-v1:" + py::utf8(room["variant"]) + ":" + std::to_string(seed));
	Dictionary rule = rules[rng.choice_index(rules.size())];
	Array allowed = rule["allowed_counts"];
	int64_t count = (int64_t)num(allowed[rng.choice_index(allowed.size())]);
	Array plans;
	visit(rule, count, rule["left_signature"], Array(), Array(), plans);
	if (plans.is_empty()) {
		fail(error, "No observed complete native joint sequence; refuse unknown XY interface");
		return Dictionary();
	}
	Array plan = plans[rng.choice_index(plans.size())];
	Array module_ids = plan[0];
	Array contact_ids = plan[1];
	Dictionary templates = data["templates"];
	Dictionary all_contacts = data["contacts"];
	Array modules, contacts_v;
	for (int64_t i = 0; i < module_ids.size(); i++) {
		modules.push_back(templates[module_ids[i]]);
	}
	for (int64_t i = 0; i < contact_ids.size(); i++) {
		contacts_v.push_back(all_contacts[contact_ids[i]]);
	}
	std::set<int64_t> moving;
	Array moving_ids = rule["moving_ids"];
	for (int64_t i = 0; i < moving_ids.size(); i++) {
		moving.insert((int64_t)num(moving_ids[i]));
	}
	Dictionary objects = room["objects"];
	Dictionary identity;
	Array object_keys = objects.keys();
	for (int64_t i = 0; i < object_keys.size(); i++) {
		identity[object_keys[i]] = object_keys[i];
	}
	int64_t marker_id = (int64_t)num(metadata["spawn_marker_id"]);
	bool subset = true;
	for (int64_t id : moving) {
		subset = subset && objects.has(id);
	}
	if (moving.count(marker_id) || !subset) {
		fail(error, "XY would move source initial spawn or lose suffix");
		return Dictionary();
	}
	Dictionary creators = room["creators"];
	bool split = false;
	for (int64_t i = 0; i < object_keys.size(); i++) {
		bool in = moving.count((int64_t)object_keys[i]) > 0;
		for (int64_t r : refs(objects[object_keys[i]])) {
			if (r && in != (moving.count(r) > 0)) {
				split = true;
			}
		}
	}
	Array ckeys = creators.keys();
	for (int64_t i = 0; i < ckeys.size(); i++) {
		if ((moving.count((int64_t)ckeys[i]) > 0) != (moving.count((int64_t)num(creators[ckeys[i]])) > 0)) {
			split = true;
		}
	}
	if (split) {
		fail(error, "XY suffix splits native reference/creator group");
		return Dictionary();
	}
	for (const auto &group : arrival_groups(room)) {
		bool touches = false, all = true;
		for (int64_t id : group) {
			touches = touches || moving.count(id);
			all = all && moving.count(id);
		}
		if (touches && !all) {
			fail(error, "XY suffix splits native arrival/support group");
			return Dictionary();
		}
	}
	int64_t total_width = 0;
	for (int64_t i = 0; i < modules.size(); i++) {
		total_width += (int64_t)num(((Dictionary)modules[i])["width_mp"]);
	}
	int64_t exit_y = (int64_t)num(rule["left_foot_y_mp"]);
	for (int64_t i = 0; i < modules.size(); i++) {
		exit_y += (int64_t)num(((Dictionary)contacts_v[i])["seam_dy_mp"]) + (int64_t)num(((Dictionary)modules[i])["dy_mp"]);
	}
	int64_t shift_y = exit_y + (int64_t)num(((Dictionary)contacts_v[contacts_v.size() - 1])["seam_dy_mp"]) - (int64_t)num(rule["right_foot_y_mp"]);
	for (int64_t id : moving) {
		objects[id] = relocate(objects[id], total_width, shift_y, identity, error);
	}
	Dictionary support = metadata["entry_support"];
	Dictionary entries = room["entries"];
	Array names = support.keys();
	for (int64_t i = 0; i < names.size(); i++) {
		Dictionary proof = support[names[i]];
		if (moving.count((int64_t)num(proof["anchor_objid"]))) {
			Array entry = entries[names[i]];
			entry[0] = (int64_t)num(entry[0]) + total_width;
			entry[1] = (int64_t)num(entry[1]) + shift_y;
			Array feet = proof["nativeFeet"];
			for (int k = 0; k < 2; k++) {
				int64_t delta = k == 0 ? total_width : shift_y;
				feet[k] = feet[k].get_type() == Variant::FLOAT ? Variant(num(feet[k]) + (double)delta) : Variant((int64_t)num(feet[k]) + delta);
			}
		}
	}
	int64_t next_id = gen::max_key(objects) + 1000;
	Array inserted;
	int64_t cursor = (int64_t)num(rule["plane_mp"]);
	int64_t foot = (int64_t)num(rule["left_foot_y_mp"]);
	for (int64_t index = 0; index < module_ids.size(); index++) {
		Dictionary module = modules[index];
		foot += (int64_t)num(((Dictionary)contacts_v[index])["seam_dy_mp"]);
		int64_t dx = cursor - (int64_t)num(module["left_plane_mp"]);
		int64_t dy = foot - (int64_t)num(module["left_port_y_mp"]);
		Dictionary mobjects = module["objects"];
		Array sorted_ids = py::sorted(mobjects.keys());
		Dictionary mapping;
		for (int64_t n = 0; n < sorted_ids.size(); n++) {
			mapping[sorted_ids[n]] = next_id + n;
		}
		next_id += sorted_ids.size();
		Array mkeys = mobjects.keys();
		for (int64_t n = 0; n < mkeys.size(); n++) {
			objects[mapping[mkeys[n]]] = relocate(mobjects[mkeys[n]], dx, dy, mapping, error);
		}
		Dictionary mcreators = module["creators"];
		Array mck = mcreators.keys();
		for (int64_t n = 0; n < mck.size(); n++) {
			creators[mapping[mck[n]]] = mapping[mcreators[mck[n]]];
		}
		Dictionary row;
		row["template"] = module_ids[index];
		row["source"] = module["source"];
		row["object_id_map"] = mapping;
		Array translation;
		translation.push_back(dx);
		translation.push_back(dy);
		row["translation_mp"] = translation;
		row["native_dy_mp"] = module["dy_mp"];
		inserted.push_back(row);
		cursor += (int64_t)num(module["width_mp"]);
		foot += (int64_t)num(module["dy_mp"]);
	}
	std::string sha_after = geometry_sha(objects);
	Dictionary g;
	g["mode"] = "native-ice-xy-sequence";
	g["seed"] = seed;
	g["base_variant"] = original["variant"];
	g["rule"] = rule["id"];
	g["modules"] = inserted;
	g["contact_ids"] = contact_ids;
	std::vector<int64_t> moving_sorted(moving.begin(), moving.end());
	g["moving_source_ids"] = ints_array(moving_sorted);
	Array translation;
	translation.push_back(total_width);
	translation.push_back(shift_y);
	g["translation_mp"] = translation;
	g["geometry_changed"] = sha_after != geometry_sha(original["objects"]);
	g["geometry_sha"] = str_of(sha_after);
	g["content_version"] = version;
	g["component_versions"] = components;
	g["pool_version"] = data["content_version"];
	g["static_interfaces"] = "D exact shape0..4/material64px ordered contact pairs; native module/seam dy preserved";
	g["internal_route_proven"] = false;
	g["cnest_spawning"] = "UNRESOLVED; original terrain only, no invented creatures";
	g["limits"] = "Whole native slope/stair/nest nodes; full-pool normal routes await user playtest. Tower clean cuts unresolved; original complete tower prefabs retained. Count/weights SIM";
	metadata["generation"] = g;
	int64_t max_id = gen::max_key(objects);
	metadata["max_objid"] = max_id;
	metadata["dynamic_id_start"] = max_id + 1000;
	Array walls;
	object_keys = objects.keys();
	for (int64_t i = 0; i < object_keys.size(); i++) {
		Dictionary p = objects[object_keys[i]];
		if (p.has("vid") && (String)p["vid"] == "ice.wall") {
			walls.push_back(object_keys[i]);
		}
	}
	metadata["structural_wall_ids"] = walls;
	room["variant"] = (String)room["variant"] + "-xy-" + ((String)g["geometry_sha"]).substr(0, 12);
	Dictionary wp = ((Dictionary)room["world"])["worldprops_"];
	wp["seed_"] = seed;
	if (!validate_sloped(room, &original, error)) {
		return Dictionary();
	}
	set_objects(room, error);
	return room;
}

// --- EfbTowerGenerator -------------------------------------------------------------

TowerGenerator::TowerGenerator(Archive &archive, std::string *error) {
	data = py::deepcopy(archive.json("maps/efb_run/modules/tower-pool.json"));
	Dictionary rest = data.duplicate(false);
	rest.erase("content_version");
	if (py::str(digest(rest)) != (String)data["content_version"]) {
		fail(error, "Tower pool fingerprint mismatch");
		return;
	}
	if (py::str(base_version(archive)) != (String)data["base_content_version"]) {
		fail(error, "Tower pool source content changed");
		return;
	}
	Dictionary layers = data["layers"];
	Array keys = layers.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Dictionary layer = layers[keys[i]];
		for (const char *field : { "objects", "creators" }) {
			layer[field] = gen::int_keys(layer[field]);
		}
	}
	Dictionary adapter;
	for (const char *name : { "tower_generator.py", "scene.py", "generator.py", "sloped_generator.py" }) {
		adapter[name] = str_of(gen::sha256_file(archive, std::string("localserver/maps/efb_run/") + name));
	}
	versions["pool"] = data["content_version"];
	versions["base"] = data["base_content_version"];
	versions["pure_relocation"] = str_of(gen::sha256_file(archive, "localserver/maps/eub_run/generator.py"));
	versions["adapter"] = str_of(digest(adapter));
}

// tower_generator.validate
static bool validate_tower(const Dictionary &room, const Dictionary &original, const Dictionary &translations, std::string *error) {
	Dictionary objects = room["objects"];
	Dictionary before_objects = original["objects"];
	if (key_set(objects) != key_set(before_objects)) {
		return fail(error, "Tower must preserve every original object exactly once");
	}
	for (const char *field : { "creators", "links", "switches", "entries", "spawn" }) {
		if (!py_equal(room[field], original[field])) {
			return fail(error, std::string("Tower changed fixed navigation/creator metadata: ") + field);
		}
	}
	if (!py_equal(((Dictionary)room["metadata"])["entry_support"], ((Dictionary)original["metadata"])["entry_support"])) {
		return fail(error, "Tower changed arrival support metadata");
	}
	Dictionary identity;
	Array keys = objects.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		identity[keys[i]] = keys[i];
	}
	Array bkeys = before_objects.keys();
	for (int64_t i = 0; i < bkeys.size(); i++) {
		Dictionary before = before_objects[bkeys[i]];
		int64_t dy = (int64_t)num(translations.get(bkeys[i], (int64_t)0));
		if (!py_equal(objects[bkeys[i]], relocate(before, 0, dy, identity, error))) {
			return fail(error, "Tower changed full source Properties beyond translation: " + std::to_string((int64_t)bkeys[i]));
		}
		if (num(pget(before, "ownertype", Variant())) == 2 && pget(before, "ownertype", Variant()).get_type() != Variant::NIL && num(pget(before, "hitpoints")) > 0) {
			Dictionary after = objects[bkeys[i]];
			Array ra = rect(after), rb = rect(before);
			auto ma = support_measure(objects, num(ra[0]), num(ra[1]), num(ra[2]), num(ra[3]));
			auto mb = support_measure(before_objects, num(rb[0]), num(rb[1]), num(rb[2]), num(rb[3]));
			if (ma != mb) {
				return fail(error, "Tower creature lost its original feet support: " + std::to_string((int64_t)bkeys[i]));
			}
			for (int64_t k = 0; k < keys.size(); k++) {
				Dictionary wall = objects[keys[k]];
				if (!terrain_in(wall, { 1 })) {
					continue;
				}
				Array rw = rect(wall);
				double x = num(ra[0]), y = num(ra[1]), w = num(ra[2]), h = num(ra[3]);
				double sx = num(rw[0]), sy = num(rw[1]), sw = num(rw[2]), sh = num(rw[3]);
				if (!(x < sx + sw && x + w > sx && y < sy + sh && y + h > sy)) {
					continue;
				}
				if (polygon_overlap(wall, x, y, w, h, error)
						&& !polygon_overlap(before_objects[keys[k]], num(rb[0]), num(rb[1]), num(rb[2]), num(rb[3]), error)) {
					return fail(error, "Tower created a foreign wall/body intersection");
				}
			}
		}
	}
	return validate_sloped(room, &original, error);
}

Dictionary TowerGenerator::generate(const Dictionary &room_in, int64_t seed, std::string *error) {
	if ((String)room_in["role"] != "sector_3" || py::str(source_signature(room_in)) != (String)data["source_signature"]) {
		fail(error, "Tower requires the unchanged original sector_3 recipe");
		return Dictionary();
	}
	Dictionary original = py::deepcopy(room_in);
	Dictionary room = py::deepcopy(room_in);
	seed = seed & 0x7fffffff;
	PyRandom rng;
	rng.seed_bytes("efb-native-tower-v1:" + py::utf8(original["variant"]) + ":" + std::to_string(seed));
	Array allowed = data["allowed_orders"];
	Array order = ((Array)allowed[rng.choice_index(allowed.size())]).duplicate(false);
	Dictionary layers = data["layers"];
	std::map<int64_t, String> affiliation;
	Array layer_keys = layers.keys();
	for (int64_t i = 0; i < layer_keys.size(); i++) {
		Dictionary layer = layers[layer_keys[i]];
		Array ids = ((Dictionary)layer["objects"]).keys();
		for (int64_t k = 0; k < ids.size(); k++) {
			affiliation[(int64_t)ids[k]] = layer_keys[i];
		}
	}
	Dictionary metadata = room["metadata"];
	std::set<int64_t> protected_ids;
	for (int64_t id : key_set(room["links"])) protected_ids.insert(id);
	for (int64_t id : key_set(room["switches"])) protected_ids.insert(id);
	protected_ids.insert((int64_t)num(metadata["spawn_marker_id"]));
	Dictionary support = metadata["entry_support"];
	Array names = support.keys();
	for (int64_t i = 0; i < names.size(); i++) {
		Dictionary proof = support[names[i]];
		for (const char *k : { "anchor_objid", "support_objid" }) {
			if (proof.has(k) && proof[k].get_type() != Variant::NIL) {
				protected_ids.insert((int64_t)num(proof[k]));
			}
		}
	}
	for (int64_t id : protected_ids) {
		if (affiliation.count(id)) {
			fail(error, "Tower layer contains a fixed navigation/arrival object");
			return Dictionary();
		}
	}
	Dictionary objects = room["objects"];
	auto affiliation_of = [&](int64_t id) -> String { auto f = affiliation.find(id); return f == affiliation.end() ? String("\\u0000none") : f->second; };
	Array object_keys = objects.keys();
	for (int64_t i = 0; i < object_keys.size(); i++) {
		for (int64_t target : refs(objects[object_keys[i]])) {
			if (target && affiliation_of((int64_t)object_keys[i]) != affiliation_of(target)) {
				fail(error, "Tower cut splits an object reference");
				return Dictionary();
			}
		}
	}
	Dictionary creators = room["creators"];
	Array ckeys = creators.keys();
	for (int64_t i = 0; i < ckeys.size(); i++) {
		if (affiliation_of((int64_t)ckeys[i]) != affiliation_of((int64_t)num(creators[ckeys[i]]))) {
			fail(error, "Tower cut splits creator family");
			return Dictionary();
		}
	}
	for (const auto &group : arrival_groups(room)) {
		for (int64_t id : group) {
			if (affiliation.count(id)) {
				fail(error, "Tower layer moves original arrival/support group");
				return Dictionary();
			}
		}
	}
	Dictionary identity;
	for (int64_t i = 0; i < object_keys.size(); i++) {
		identity[object_keys[i]] = object_keys[i];
	}
	int64_t cursor = (int64_t)num(data["bottom_mp"]);
	Dictionary translations;
	Array placed;
	Dictionary original_objects = original["objects"];
	for (int64_t i = 0; i < order.size(); i++) {
		Dictionary layer = layers[order[i]];
		int64_t dy = cursor - (int64_t)num(layer["bottom_mp"]);
		Dictionary lobjects = layer["objects"];
		Array lk = lobjects.keys();
		for (int64_t k = 0; k < lk.size(); k++) {
			if (!py_equal(original_objects.get(lk[k], Variant()), lobjects[lk[k]])) {
				fail(error, "Tower layer full source Properties changed");
				return Dictionary();
			}
			objects[lk[k]] = relocate(lobjects[lk[k]], 0, dy, identity, error);
			translations[lk[k]] = dy;
		}
		Dictionary row;
		row["layer"] = order[i];
		row["source_ids"] = py::sorted(lk);
		Array translation;
		translation.push_back((int64_t)0);
		translation.push_back(dy);
		row["translation_mp"] = translation;
		row["source"] = py::deepcopy(layer["source"]);
		row["top_collar"] = ((Dictionary)layer["top_collar"])["signature"];
		row["bottom_contact_evidence"] = py::deepcopy(layer["bottom_contact_evidence"]);
		placed.push_back(row);
		cursor -= (int64_t)num(layer["height_mp"]);
	}
	if (cursor != (int64_t)num(data["top_mp"])) {
		fail(error, "Tower changes the original fixed total height");
		return Dictionary();
	}
	Dictionary components = versions.duplicate(false);
	components["source_recipe"] = str_of(source_signature(original));
	Dictionary g;
	g["mode"] = "native-ice-tower-layer-reorder";
	g["seed"] = seed;
	g["base_variant"] = original["variant"];
	g["modules"] = placed;
	g["order"] = order;
	g["observed_order"] = data["observed_order"];
	g["geometry_sha"] = str_of(geometry_sha(objects));
	g["geometry_changed"] = !py_equal(order, data["observed_order"]);
	g["content_version"] = str_of(digest(components));
	g["component_versions"] = components;
	g["evidence"] = "D two complete original layers/Props/observed64px contact collars; FIT compatible interface substitution; SIM equal ordering";
	g["native_verified"] = false;
	g["manual_verification_pending"] = true;
	g["limits"] = "Two layers once each in one640px region; whole tower grammar/length/weights and normal combat traversal remain unverified";
	metadata["generation"] = g;
	metadata["source_object_count"] = ((Dictionary)original["objects"]).size();
	metadata["object_count"] = objects.size();
	room["variant"] = (String)room["variant"] + "-tower-" + ((String)g["geometry_sha"]).substr(0, 12);
	Dictionary wp = ((Dictionary)room["world"])["worldprops_"];
	wp["seed_"] = seed;
	if (!validate_tower(room, original, translations, error)) {
		return Dictionary();
	}
	set_objects(room, error);
	return room;
}

} // namespace efb
} // namespace fullrun
