// The Elite Graveyard's rooms in C++ (research/docs/EGY_RUN_CPP_PORT.md):
// egy_run/scene.py EgyRunPack, generator.py EgyModuleGenerator and
// EgyConnectionComposer, arrivals.py choose_safe_arrival, and hulk_mid/
// scene.py HulkMidPack.rolled_objects for the mid room. The worker reads EGY
// from sc_reference.zip; its egy_run sources there are what this follows.
//
// One difference in how, not what: EgyRunPack parses every native-library
// room up front to learn which are eligible. Here only each room's top-level
// "variant" is scanned to choose the eligible list, and a room is parsed when
// the run asks for it -- the same rooms, chosen in the same order.

#include "fullrun_egy_gen.h"

#include "fullrun_actors.h"
#include "fullrun_gen.h"
#include "fullrun_py_random.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

using namespace godot;

namespace fullrun {
namespace egy {

namespace {

const std::string ROOT = "maps/egy_run/";

Variant pget(const Dictionary &d, const char *k, const Variant &f = (int64_t)0) { return d.has(k) ? d[k] : f; }
double n(const Variant &v) { return gen::num(v); }
bool is_terrain(const Variant &t) { return py::eq(t, (int64_t)1) || py::eq(t, (int64_t)2); }

Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}

Array list2(const Variant &a, const Variant &b) {
	Array out;
	out.push_back(a);
	out.push_back(b);
	return out;
}

// a + b of a Python number and an int (an int stays an int)
Variant vadd(const Variant &a, int64_t b) {
	if (a.get_type() == Variant::FLOAT) {
		return (double)a + (double)b;
	}
	return py::to_int(a) + b;
}

std::string hex(const uint8_t *d, size_t size) {
	static const char *digits = "0123456789abcdef";
	std::string out;
	for (size_t i = 0; i < size; i++) {
		out += digits[d[i] >> 4];
		out += digits[d[i] & 15];
	}
	return out;
}

// generator.geometry_signature
Array geometry_signature(const Dictionary &objects) {
	Array rows;
	Array ids = objects.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		Dictionary p = objects[ids[i]];
		if (!is_terrain(pget(p, "terraintype", Variant()))) {
			continue;
		}
		Array row;
		row.push_back(pget(p, "vid", ""));
		for (const char *k : { "xmp", "ymp", "wmp", "hmp", "shapetype", "terraintype" }) {
			row.push_back(pget(p, k));
		}
		rows.push_back(row);
	}
	return py::sorted(rows);
}

Array signature_of(const Dictionary &props) {
	Dictionary one;
	one[(int64_t)0] = props;
	return geometry_signature(one);
}

// generator.geometry_sha
String geometry_sha(const Dictionary &objects) {
	return py::str(py::sha256_hex(py::json_dumps(geometry_signature(objects), false, true)));
}

// 'hulk.wall' module and connector walls: internal, bounding, drawn, z 60
void mark_wall(Dictionary &p) {
	p["isinternal"] = true;
	p["boundsworld"] = true;
	if (!p.has("draw")) {
		p["draw"] = true;
	}
	if (!p.has("z")) {
		p["z"] = (int64_t)60;
	}
}

// --- a JSON object's top-level string, without parsing the rest ---------------------

struct Scan {
	const uint8_t *p;
	size_t n, i = 0;
	bool ok = true;
	void ws() {
		while (i < n && (p[i] == ' ' || p[i] == '\t' || p[i] == '\n' || p[i] == '\r')) {
			i++;
		}
	}
	// a string at p[i] == '"'; its decoded UTF-8 when `out`
	void string(std::string *out) {
		if (i >= n || p[i] != '"') {
			ok = false;
			return;
		}
		i++;
		while (i < n && p[i] != '"') {
			if (p[i] == '\\') {
				if (i + 1 >= n) {
					ok = false;
					return;
				}
				uint8_t c = p[i + 1];
				i += 2;
				if (out == nullptr) {
					if (c == 'u') {
						i += 4;
					}
					continue;
				}
				switch (c) {
					case 'n': *out += '\n'; break;
					case 't': *out += '\t'; break;
					case 'r': *out += '\r'; break;
					case 'b': *out += '\b'; break;
					case 'f': *out += '\f'; break;
					case 'u': {
						// only ASCII names are compared; anything else fails over
						if (i + 4 > n) {
							ok = false;
							return;
						}
						unsigned v = 0;
						for (int k = 0; k < 4; k++) {
							uint8_t h = p[i + k];
							v = v * 16 + (h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : 0);
						}
						i += 4;
						if (v >= 0x80) {
							ok = false;
							return;
						}
						*out += (char)v;
						break;
					}
					default: *out += (char)c; break;
				}
				continue;
			}
			if (out != nullptr) {
				*out += (char)p[i];
			}
			i++;
		}
		if (i >= n) {
			ok = false;
			return;
		}
		i++;
	}
	void value() {
		ws();
		if (i >= n) {
			ok = false;
			return;
		}
		if (p[i] == '"') {
			string(nullptr);
			return;
		}
		if (p[i] == '{' || p[i] == '[') {
			int depth = 0;
			while (i < n) {
				uint8_t c = p[i];
				if (c == '"') {
					string(nullptr);
					if (!ok) {
						return;
					}
					continue;
				}
				if (c == '{' || c == '[') {
					depth++;
				} else if (c == '}' || c == ']') {
					depth--;
					if (depth == 0) {
						i++;
						return;
					}
				}
				i++;
			}
			ok = false;
			return;
		}
		while (i < n && p[i] != ',' && p[i] != '}' && p[i] != ']') {
			i++;
		}
	}
};

// json.loads(text)[key] for a top-level str value; false when it cannot tell
bool top_level_string(const PackedByteArray &bytes, const std::string &key, std::string *out) {
	Scan s{ bytes.ptr(), (size_t)bytes.size() };
	s.ws();
	if (s.i >= s.n || s.p[s.i] != '{') {
		return false;
	}
	s.i++;
	while (s.ok) {
		s.ws();
		if (s.i < s.n && s.p[s.i] == '}') {
			return false;
		}
		std::string name;
		s.string(&name);
		s.ws();
		if (!s.ok || s.i >= s.n || s.p[s.i] != ':') {
			return false;
		}
		s.i++;
		s.ws();
		if (name == key) {
			if (s.i >= s.n || s.p[s.i] != '"') {
				return false;
			}
			out->clear();
			s.string(out);
			return s.ok;
		}
		s.value();
		s.ws();
		if (!s.ok || s.i >= s.n) {
			return false;
		}
		if (s.p[s.i] == ',') {
			s.i++;
		} else {
			return false;
		}
	}
	return false;
}

// --- arrivals.py ----------------------------------------------------------------------

struct Body {
	int64_t oid;
	bool terrain, solid;
	double x, y, w, h;
};

const double FOOTPRINTS[2][2] = { { 10240, 20480 }, { 15360, 21504 } };

// arrival_safe: the nominal top-left defines one center/feet for every shell
bool arrival_safe(const std::vector<Body> &bodies, double px, double py, double nw, double nh) {
	double feet = py + nh, center = px + nw / 2;
	for (const auto &fp : FOOTPRINTS) {
		double w = fp[0], h = fp[1];
		double bx = center - w / 2, by = feet - h;
		bool complete = false;
		for (const Body &p : bodies) {
			if (p.terrain && p.y == feet && p.x <= bx && bx + w <= p.x + p.w) {
				complete = true;
				break;
			}
		}
		if (!complete) {
			return false;
		}
		for (const Body &p : bodies) {
			if (p.solid && bx < p.x + p.w && bx + w > p.x && by < p.y + p.h && by + h > p.y) {
				return false;
			}
		}
	}
	return true;
}

// choose_safe_arrival: the smallest 1 px shift on the same floor, or none
bool choose_safe_arrival(const Dictionary &objects, const Array &point, const Array &nominal, Dictionary *safe) {
	std::vector<Body> bodies;
	Array ids = objects.keys();
	bodies.reserve((size_t)ids.size());
	for (int64_t i = 0; i < ids.size(); i++) {
		Dictionary p = objects[ids[i]];
		Variant t = pget(p, "terraintype", Variant());
		bodies.push_back({ py::to_int(ids[i]), is_terrain(t), py::eq(t, (int64_t)1), n(pget(p, "xmp")), n(pget(p, "ymp")), n(pget(p, "wmp")), n(pget(p, "hmp")) });
	}
	double nw = n(nominal[0]), nh = n(nominal[1]);
	std::vector<int64_t> candidates = { 0 };
	for (int64_t pixels = 1; pixels <= 256; pixels++) {
		candidates.push_back(pixels);
		candidates.push_back(-pixels);
	}
	for (int64_t pixels : candidates) {
		Variant fx = vadd(point[0], pixels * 256), fy = point[1];
		if (!arrival_safe(bodies, n(fx), n(fy), nw, nh)) {
			continue;
		}
		double center = n(fx) + nw / 2;
		Variant feet = fy.get_type() == Variant::FLOAT || nominal[1].get_type() == Variant::FLOAT ? Variant(n(fy) + nh) : Variant(py::to_int(fy) + py::to_int(nominal[1]));
		double width = 15360;
		int64_t witness = -1;
		for (const Body &p : bodies) {
			if (p.terrain && p.y == n(feet) && p.x <= center - width / 2 && center + width / 2 <= p.x + p.w) {
				witness = p.oid;
				break;
			}
		}
		Array checked;
		for (const auto &fp : FOOTPRINTS) {
			checked.push_back(list2((int64_t)fp[0], (int64_t)fp[1]));
		}
		*safe = dict({ { "point", list2(fx, fy) }, { "support_objid", witness }, { "feet_y", feet }, { "shift_mp", list2(pixels * 256, (int64_t)0) },
				{ "checked_arrival_footprints_mp", checked } });
		return true;
	}
	return false;
}

// --- hulk_mid/scene.py ----------------------------------------------------------------

struct Geometry {
	int w, h, ox, oy, rx, ry, angle;
	bool flip_y;
};

bool body_geometry(const String &vid, Geometry *g) {
	if (vid == "hulk.vconduit") {
		*g = { 96, 62, -49, 5, 0, -17, 270, false };
	} else if (vid == "hulk.lconduit") {
		*g = { 96, 96, 70, 11, 0, 0, 270, true };
	} else if (vid == "hulk.vtconduitleft") {
		*g = { 96, 96, -56, 10, 0, 0, 270, false };
	} else if (vid == "hulk.vtconduitright") {
		*g = { 96, 96, 57, -85, 0, 0, 90, false };
	} else {
		return false;
	}
	return true;
}

void quarter_turn(int64_t &x, int64_t &y, int64_t angle) {
	int64_t a = x, b = y;
	switch (py::floordiv(py::mod(angle, (int64_t)360), (int64_t)90)) {
		case 1: x = -b; y = a; break;
		case 2: x = -a; y = -b; break;
		case 3: x = b; y = -a; break;
		default: break;
	}
}

// body_bounds: the visible pipe rectangle in px relative to xmp/ymp
void body_bounds(const Dictionary &props, double out[4]) {
	Geometry g;
	body_geometry(props["vid"], &g);
	int64_t ry = g.flip_y ? g.h - g.ry : g.ry, rx = g.rx;
	bool rotate = py::truthy(pget(props, "rotate", Variant()));
	int64_t corners[4][2] = { { -rx, -ry }, { g.w - rx, -ry }, { g.w - rx, g.h - ry }, { -rx, g.h - ry } };
	double xs[4], ys[4];
	for (int k = 0; k < 4; k++) {
		int64_t x = corners[k][0], y = corners[k][1];
		quarter_turn(x, y, g.angle);
		x += g.ox;
		y += g.oy;
		if (rotate) {
			quarter_turn(x, y, py::to_int(pget(props, "facing")));
		}
		xs[k] = (double)x + n(props["wmp"]) / 512;
		ys[k] = (double)y + n(props["hmp"]) / (rotate ? 512 : 256);
	}
	out[0] = std::min({ xs[0], xs[1], xs[2], xs[3] });
	out[1] = std::min({ ys[0], ys[1], ys[2], ys[3] });
	out[2] = std::max({ xs[0], xs[1], xs[2], xs[3] });
	out[3] = std::max({ ys[0], ys[1], ys[2], ys[3] });
}

Array seat_side(Dictionary &props, const Dictionary &slot, double overlap_px) {
	double b[4];
	body_bounds(props, b);
	double bx = b[0], by = b[1], ex = b[2], ey = b[3];
	double width = ex - bx, height = ey - by;
	double x = n(slot["x"]) / 256, y = n(slot["y"]) / 256;
	double px = String(slot["side"]) == "left" ? x - overlap_px - bx : x + 96 + overlap_px - ex;
	double py_ = y + (96 - height) / 2 - by;
	props["xmp"] = py::round(px * 256);
	props["ymp"] = py::round(py_ * 256);
	Array out;
	out.push_back(py::round((px + bx) * 256));
	out.push_back(py::round((py_ + by) * 256));
	out.push_back(py::round(width * 256));
	out.push_back(py::round(height * 256));
	return out;
}

class HulkMidPack {
public:
	Dictionary scene, templates, entities, dynamic_templates;

	void load(Archive &archive, const std::string &root) {
		scene = archive.json(root + "scene.json");
		templates = archive.json(root + "templates.json");
		entities = archive.json(root + "entities.json");
		dynamic_templates = archive.json(root + "dynamic-templates.json");
	}

	// rolled_objects(seed) -> (objects, traps)
	void rolled_objects(int64_t seed, Dictionary &objects, Dictionary &traps) {
		PyRandom rng(seed);
		std::set<int64_t> omit;
		Array trap_ids = scene["trap_ids"];
		for (int64_t i = 0; i < trap_ids.size(); i++) {
			omit.insert(py::to_int(trap_ids[i]));
		}
		Array keys = templates.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			int64_t id = py::to_int(keys[i]);
			if (!omit.count(id)) {
				objects[id] = py::deepcopy(templates[keys[i]]);
			}
		}
		Dictionary trap_rules = entities["traps"];
		int64_t oid = 200;
		Array slots = scene["slots"];
		for (int64_t s = 0; s < slots.size(); s++) {
			Dictionary slot = slots[s];
			String side = slot["side"];
			Variant x = slot["x"], y = slot["y"];
			int64_t inward = side == "left" ? 0 : 180;
			Array directions;
			int64_t terrain;
			if (side == "top" || side == "bottom") {
				directions.push_back((int64_t)(side == "top" ? 90 : 270));
				terrain = 2;
			} else {
				if (rng.random() < n(trap_rules["inward_weight"])) {
					int64_t k = rng.choice_index(3);
					if (k == 0) {
						directions = list2((int64_t)270, inward);
					} else if (k == 1) {
						directions = list2((int64_t)90, inward);
					} else {
						directions.push_back((int64_t)270);
						directions.push_back((int64_t)90);
						directions.push_back(inward);
					}
				} else {
					directions.push_back((int64_t)(rng.choice_index(2) == 0 ? 270 : 90));
				}
				terrain = 1;
			}
			// trap_visual(directions, side)
			std::set<int64_t> ports;
			for (int64_t i = 0; i < directions.size(); i++) {
				ports.insert((int64_t)directions[i]);
			}
			String vid;
			int64_t facing = 0;
			bool rotate = false;
			if (ports.size() == 3) {
				vid = ports.count(0) ? "hulk.vtconduitleft" : "hulk.vtconduitright";
			} else if (ports.size() == 1) {
				vid = (side == "left" || side == "right") ? "hulk.vconduit" : (ports.count(270) ? "hulk.terminalup" : "hulk.terminaldown");
			} else {
				int64_t a = *ports.begin(), b = *ports.rbegin();
				facing = (a == 0 && b == 270) ? 0 : (a == 0 && b == 90) ? 90 : (a == 180 && b == 270) ? 270 : 180;
				vid = "hulk.lconduit";
				rotate = true;
			}
			Dictionary props = dict({ { "xmp", x }, { "ymp", y }, { "wmp", (int64_t)24576 }, { "hmp", (int64_t)24576 }, { "hitpoints", (int64_t)800 },
					{ "terraintype", terrain }, { "vid", vid }, { "soundprefix", "hulk.energyconduit" }, { "facing", facing }, { "rotate", rotate } });
			Array visible;
			visible.push_back(x);
			visible.push_back(y);
			visible.push_back((int64_t)24576);
			visible.push_back((int64_t)24576);
			if (side == "left" || side == "right") {
				visible = seat_side(props, slot, n(pget(trap_rules, "mount_overlap_px", (int64_t)2)));
			}
			objects[oid] = props;
			traps[oid] = dict({ { "directions", directions }, { "side", side }, { "mount", list2(x, y) }, { "body_bounds_mp", visible } });
			oid += 1;
		}
	}
};

// --- generator.py ---------------------------------------------------------------------

class ConnectionComposer {
public:
	Dictionary data;

	// compose(room, seed): native connector modules along the graph cuts
	bool compose(Dictionary &room, int64_t seed, std::map<int64_t, std::pair<int64_t, int64_t>> &offsets, std::string *error) {
		PyRandom rng;
		rng.seed_bytes("egy-connections-v1:" + py::utf8(room["variant"]) + ":" + std::to_string(seed));
		Array rules = ((Dictionary)data["recipes"]).get(room["variant"], Array());
		if (rules.is_empty()) {
			*error = "No verified native connection recipe for " + py::utf8(room["variant"]);
			return false;
		}
		Dictionary objects = room["objects"];
		Dictionary creators = room["creators"];
		Dictionary metadata = room["metadata"];
		int64_t original_count = objects.size();
		Array records;
		int64_t next_id = gen::max_key(objects) + 1000;

		auto translate = [&](const std::set<int64_t> &ids, int64_t dx) {
			Dictionary identity;
			Array keys = objects.keys();
			for (int64_t i = 0; i < keys.size(); i++) {
				identity[keys[i]] = keys[i];
			}
			for (int64_t oid : ids) {
				objects[oid] = gen::relocate(objects[oid], dx, 0, identity, error);
				auto old = offsets.count(oid) ? offsets[oid] : std::make_pair((int64_t)0, (int64_t)0);
				offsets[oid] = { old.first + dx, old.second };
			}
			Dictionary support = metadata["entry_support"];
			Array names = support.keys();
			for (int64_t i = 0; i < names.size(); i++) {
				Dictionary detail = support[names[i]];
				if (ids.count(py::to_int(detail["anchor_objid"]))) {
					Array entry = ((Dictionary)room["entries"])[names[i]];
					entry[0] = vadd(entry[0], dx);
					Array anchor = ((Dictionary)room["anchors"])[names[i]];
					anchor[0] = vadd(anchor[0], dx);
				}
			}
			if (ids.count(py::to_int(metadata["spawn_marker_id"]))) {
				Array spawn = room["spawn"];
				spawn[0] = vadd(spawn[0], dx);
			}
		};

		auto add_template = [&](const Dictionary &tpl, const Array &origin) {
			Dictionary tobjects = tpl["objects"];
			Array tkeys = tobjects.keys();
			std::vector<int64_t> sorted_ids;
			for (int64_t i = 0; i < tkeys.size(); i++) {
				sorted_ids.push_back(py::to_int(tkeys[i]));
			}
			std::stable_sort(sorted_ids.begin(), sorted_ids.end());
			Dictionary mapping;
			for (size_t i = 0; i < sorted_ids.size(); i++) {
				mapping[sorted_ids[i]] = next_id + (int64_t)i;
			}
			next_id += (int64_t)sorted_ids.size();
			Array torigin = tpl["origin"];
			int64_t dx = py::to_int(origin[0]) - py::to_int(torigin[0]), dy = py::to_int(origin[1]) - py::to_int(torigin[1]);
			Dictionary added;
			for (int64_t i = 0; i < tkeys.size(); i++) {
				Dictionary p = gen::relocate(tobjects[tkeys[i]], dx, dy, mapping, error);
				if (pget(p, "vid", Variant()) == Variant("hulk.wall")) {
					mark_wall(p);
				}
				added[mapping[py::to_int(tkeys[i])]] = p;
			}
			Array akeys = added.keys();
			for (int64_t i = 0; i < akeys.size(); i++) {
				objects[akeys[i]] = added[akeys[i]];
			}
			Dictionary tcreators = pget(tpl, "creators", Dictionary());
			Array ckeys = tcreators.keys();
			for (int64_t i = 0; i < ckeys.size(); i++) {
				creators[mapping[py::to_int(ckeys[i])]] = mapping[py::to_int(tcreators[ckeys[i]])];
			}
			return mapping;
		};

		Array chosen;
		Dictionary first = rules[0];
		if (first["kind"] == Variant("terminal-cap") && py::truthy(pget(first, "apply_together", true))) {
			chosen = rules;
		} else {
			chosen.push_back(rules[rng.randrange(rules.size())]);
		}
		Dictionary fixed_all = pget(data, "fixed_terminal_ids", Dictionary());
		Array fixed_list = fixed_all.get(room["variant"], Array());
		std::set<int64_t> fixed;
		for (int64_t i = 0; i < fixed_list.size(); i++) {
			fixed.insert(py::to_int(fixed_list[i]));
		}
		for (int64_t r = 0; r < chosen.size(); r++) {
			Dictionary rule = chosen[r];
			Array allowed = pget(rule, "allowed_counts", Array());
			if (!rule.has("allowed_counts")) {
				allowed.push_back((int64_t)1);
				allowed.push_back((int64_t)2);
				allowed.push_back((int64_t)3);
			}
			int64_t repeats = py::to_int(allowed[rng.choice_index(allowed.size())]);
			if (repeats < 1) {
				*error = "Native connection repeat count must be positive";
				return false;
			}
			int64_t width = py::to_int(rule["stride_mp"]);
			int64_t direction = py::to_int(rule["direction"]);
			int64_t dx = direction * width * repeats;
			std::set<int64_t> moving;
			Array moving_ids = rule["moving_ids"];
			for (int64_t i = 0; i < moving_ids.size(); i++) {
				moving.insert(py::to_int(moving_ids[i]));
			}
			bool fixed_moves = false, fixed_all_move = true;
			for (int64_t f : fixed) {
				fixed_moves = fixed_moves || moving.count(f);
				fixed_all_move = fixed_all_move && moving.count(f);
			}
			if (String(room["role"]) == "hall" && fixed_moves) {
				*error = "Native connection would move the fixed hall core";
				return false;
			}
			if (fixed_moves && !fixed_all_move) {
				*error = "Native connection would split a fixed terminal fragment";
				return false;
			}
			for (int64_t oid : moving) {
				if (!objects.has(oid)) {
					*error = "Native graph-cut source objects missing";
					return false;
				}
			}
			Array ckeys = creators.keys();
			for (int64_t i = 0; i < ckeys.size(); i++) {
				if ((moving.count(py::to_int(ckeys[i])) > 0) != (moving.count(py::to_int(creators[ckeys[i]])) > 0)) {
					*error = "Native graph cut crosses a creator edge";
					return false;
				}
			}
			Array okeys = objects.keys();
			for (int64_t i = 0; i < okeys.size(); i++) {
				bool in = moving.count(py::to_int(okeys[i])) > 0;
				for (int64_t ref : gen::refs(objects[okeys[i]])) {
					if (in != (moving.count(ref) > 0)) {
						*error = "Native graph cut crosses an object-reference edge";
						return false;
					}
				}
			}
			translate(moving, dx);
			Array bridges;
			Array ports = rule["ports"];
			int64_t plane = py::to_int(rule["plane_mp"]);
			for (int64_t p = 0; p < ports.size(); p++) {
				Dictionary port = ports[p];
				Dictionary tpl = ((Dictionary)data["templates"])[port["template"]];
				int64_t step = py::to_int(tpl["width_mp"]);
				int64_t total = py::floordiv(width * repeats, step);
				for (int64_t index = 0; index < total; index++) {
					int64_t x = direction > 0 ? plane + index * step : plane - (index + 1) * step;
					Array origin = list2(x, py::to_int(port["top_mp"]) - py::to_int(tpl["port_top_mp"]));
					Dictionary mapping = add_template(tpl, origin);
					bridges.push_back(dict({ { "template", port["template"] }, { "origin_mp", origin }, { "source", py::deepcopy(tpl["source"]) }, { "object_id_map", mapping } }));
				}
			}
			Array moving_sorted;
			for (int64_t oid : moving) {
				moving_sorted.push_back(oid);
			}
			records.push_back(dict({ { "rule", rule["id"] }, { "kind", rule["kind"] }, { "plane_mp", rule["plane_mp"] }, { "direction", rule["direction"] },
					{ "distance_mp", dx < 0 ? -dx : dx }, { "repeats", repeats }, { "moving_source_ids", moving_sorted }, { "ports", py::deepcopy(rule["ports"]) },
					{ "bridges", bridges }, { "evidence", "D native modules and interface collars; FIT graph cut; SIM repeat count and composition" } }));
		}
		metadata["connections"] = dict({ { "mode", "native-interface-assembly" }, { "content_version", data["content_version"] }, { "assemblies", records },
				{ "objects_before", original_count }, { "objects_after", (int64_t)objects.size() },
				{ "limits", "Original room connectivity is retained while native connector nodes and lengths change; original server expanding RNG remains unknown." } });
		return error->empty();
	}
};

class ModuleGenerator {
public:
	Dictionary data, modules, connection_config;
	bool has_connections = false;
	ConnectionComposer connections;
	String adapter;

	bool load(Archive &archive, const String &pool_file, std::string *error) {
		data = archive.json(ROOT + "modules/" + py::utf8(pool_file.is_empty() ? String("pool.json") : pool_file));
		modules = data["modules"];
		if (archive.has(ROOT + "modules/connections-enabled.json")) {
			connection_config = archive.json(ROOT + "modules/connections-enabled.json");
		}
		if (py::truthy(pget(connection_config, "enabled", false))) {
			has_connections = true;
			Variant file = pget(connection_config, "connections_file", Variant());
			connections.data = archive.json(ROOT + "modules/" + (file.get_type() == Variant::NIL ? std::string("connections.json") : py::utf8(file)));
			if (!py::eq(pget(connection_config, "content_version", Variant()), connections.data["content_version"])) {
				*error = "EGY published connection manifest and data versions differ";
				return false;
			}
		}
		// ADAPTER_VERSION: sha256 of generator.py + scene.py + arrivals.py
		PackedByteArray all;
		for (const char *name : { "generator.py", "scene.py", "arrivals.py" }) {
			all.append_array(archive.read("localserver/maps/egy_run/" + std::string(name)));
		}
		auto d = sha256(all.ptr(), (size_t)all.size());
		adapter = py::str(hex(d.data(), d.size()));
		return true;
	}

	Dictionary generate(Dictionary room, int64_t seed, std::string *error) {
		String role = room["role"];
		if (role == "mid" || role == "boss") {
			return room;
		}
		Dictionary disabled = pget(data, "disabled_roles", Dictionary());
		if (disabled.has(role) && !has_connections) {
			Dictionary metadata = room["metadata"];
			metadata["generation"] = dict({ { "mode", "capture-native" }, { "seed", seed }, { "geometry_sha", geometry_sha(room["objects"]) },
					{ "geometry_changed", false }, { "replacements", Array() }, { "base_variant", room["variant"] }, { "reason", disabled[role] },
					{ "content_version", data["content_version"] } });
			return room;
		}
		Variant slot_value = ((Dictionary)data["recipes"]).get(room["variant"], Variant());
		Array slots = py::truthy(slot_value) ? (Array)slot_value : Array();
		if (disabled.has(role) && has_connections) {
			slots = Array();
		}
		Dictionary protection = has_connections ? connections.data : data;
		Array fixed_list = ((Dictionary)pget(protection, "fixed_terminal_ids", Dictionary())).get(room["variant"], Array());
		std::set<int64_t> fixed;
		for (int64_t i = 0; i < fixed_list.size(); i++) {
			fixed.insert(py::to_int(fixed_list[i]));
		}
		Array kept_slots;
		for (int64_t i = 0; i < slots.size(); i++) {
			Dictionary slot = slots[i];
			bool touches = false;
			for (const char *k : { "remove_ids", "preserve_support_ids" }) {
				Array ids = pget(slot, k, Array());
				for (int64_t j = 0; j < ids.size(); j++) {
					touches = touches || fixed.count(py::to_int(ids[j]));
				}
			}
			if (!touches) {
				kept_slots.push_back(slot);
			}
		}
		slots = kept_slots;
		if (has_connections && !py::truthy(((Dictionary)connections.data["recipes"]).get(room["variant"], Variant()))) {
			*error = "EGY selected native skeleton has no verified connection recipe";
			return room;
		}
		if (slots.is_empty() && !has_connections) {
			*error = "no verified module recipe for EGY room " + py::utf8(room["variant"]);
			return room;
		}
		PyRandom rng;
		rng.seed_bytes("egy-modules-v1:" + py::utf8(room["variant"]) + ":" + std::to_string(seed));
		Variant base_variant = room["variant"];
		String original_sha = geometry_sha(room["objects"]);
		std::map<int64_t, std::pair<int64_t, int64_t>> offsets;
		if (has_connections && !connections.compose(room, seed, offsets, error)) {
			return room;
		}
		Dictionary objects = room["objects"];
		Dictionary creators = room["creators"];
		Dictionary metadata = room["metadata"];
		std::set<int64_t> protected_ids;
		for (const char *k : { "links", "switches" }) {
			Array ids = ((Dictionary)pget(room, k, Dictionary())).keys();
			for (int64_t i = 0; i < ids.size(); i++) {
				protected_ids.insert(py::to_int(ids[i]));
			}
		}
		protected_ids.insert(py::to_int(metadata["spawn_marker_id"]));
		Dictionary support = metadata["entry_support"];
		Array snames = support.keys();
		for (int64_t i = 0; i < snames.size(); i++) {
			Dictionary detail = support[snames[i]];
			protected_ids.insert(py::to_int(detail["anchor_objid"]));
			protected_ids.insert(py::to_int(detail["support_objid"]));
		}
		int64_t next_id = gen::max_key(objects) + 1000;
		Array replacements;
		for (int64_t s = 0; s < slots.size(); s++) {
			Dictionary slot = slots[s];
			Array choices = slot["choices"];
			Variant module_id = choices[rng.choice_index(choices.size())];
			Dictionary module = modules[module_id];
			std::set<int64_t> removed;
			Array remove_ids = slot["remove_ids"];
			for (int64_t i = 0; i < remove_ids.size(); i++) {
				removed.insert(py::to_int(remove_ids[i]));
			}
			for (int64_t oid : removed) {
				if (protected_ids.count(oid)) {
					*error = "EGY module recipe removes a protected navigation/spawn object";
					return room;
				}
				if (!objects.has(oid)) {
					*error = "EGY module recipe overlaps or references missing base objects";
					return room;
				}
			}
			Array okeys = objects.keys();
			for (int64_t i = 0; i < okeys.size(); i++) {
				if (removed.count(py::to_int(okeys[i]))) {
					continue;
				}
				for (int64_t ref : gen::refs(objects[okeys[i]])) {
					if (removed.count(ref)) {
						*error = "EGY module removal has an external object dependency";
						return room;
					}
				}
			}
			Array ckeys = creators.keys();
			for (int64_t i = 0; i < ckeys.size(); i++) {
				if (removed.count(py::to_int(creators[ckeys[i]])) && !removed.count(py::to_int(ckeys[i]))) {
					*error = "EGY module removal has an external creator dependency";
					return room;
				}
			}
			std::pair<int64_t, int64_t> shift = { 0, 0 };
			for (int64_t i = 0; i < remove_ids.size(); i++) {
				auto f = offsets.find(py::to_int(remove_ids[i]));
				if (f != offsets.end()) {
					shift = f->second;
					break;
				}
			}
			Array sorigin = slot["origin"], morigin = module["origin"];
			int64_t dx = py::to_int(sorigin[0]) + shift.first - py::to_int(morigin[0]);
			int64_t dy = py::to_int(sorigin[1]) + shift.second - py::to_int(morigin[1]);
			std::set<int64_t> kept;
			Array keep_ids = pget(slot, "preserve_support_ids", Array());
			for (int64_t i = 0; i < keep_ids.size(); i++) {
				kept.insert(py::to_int(keep_ids[i]));
			}
			Dictionary mod_objects = module["objects"];
			Array mkeys = mod_objects.keys();
			std::vector<std::pair<int64_t, Variant>> sorted_rows;
			for (int64_t i = 0; i < mkeys.size(); i++) {
				sorted_rows.push_back({ py::to_int(mkeys[i]), mkeys[i] });
			}
			std::stable_sort(sorted_rows.begin(), sorted_rows.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
			Dictionary mapping, reused;
			for (auto &row : sorted_rows) {
				Dictionary coordinate = py::deepcopy(mod_objects[row.second]);
				coordinate["xmp"] = vadd(pget(coordinate, "xmp"), dx);
				coordinate["ymp"] = vadd(pget(coordinate, "ymp"), dy);
				Variant equivalent;
				for (int64_t prior : kept) {
					if (!objects.has(prior)) {
						*error = "EGY module support reference missing: " + std::to_string(prior);
						return room;
					}
					if (py::eq(signature_of(objects[prior]), signature_of(coordinate))) {
						equivalent = prior;
						break;
					}
				}
				if (equivalent.get_type() != Variant::NIL) {
					mapping[row.first] = equivalent;
					reused[row.first] = equivalent;
				} else {
					mapping[row.first] = next_id;
					next_id += 1;
				}
			}
			Dictionary added;
			for (int64_t i = 0; i < mkeys.size(); i++) {
				int64_t id = py::to_int(mkeys[i]);
				if (reused.has(id)) {
					continue;
				}
				added[mapping[id]] = gen::relocate(mod_objects[mkeys[i]], dx, dy, mapping, error);
			}
			Array akeys = added.keys();
			for (int64_t i = 0; i < akeys.size(); i++) {
				Dictionary p = added[akeys[i]];
				if (pget(p, "vid", Variant()) == Variant("hulk.wall") && py::eq(pget(p, "terraintype", Variant()), (int64_t)1)) {
					mark_wall(p);
				}
			}
			for (int64_t oid : removed) {
				objects.erase(oid);
				creators.erase(oid);
			}
			for (int64_t i = 0; i < akeys.size(); i++) {
				objects[akeys[i]] = added[akeys[i]];
			}
			Dictionary mcreators = pget(module, "creators", Dictionary());
			Array mckeys = mcreators.keys();
			for (int64_t i = 0; i < mckeys.size(); i++) {
				creators[mapping[py::to_int(mckeys[i])]] = mapping[py::to_int(mcreators[mckeys[i]])];
			}
			Array kept_sorted;
			for (int64_t k : kept) {
				kept_sorted.push_back(k);
			}
			replacements.push_back(dict({ { "slot", slot["id"] }, { "module", module_id }, { "source", py::deepcopy(module["source"]) },
					{ "source_object_ids", py::sorted(mapping.keys()) }, { "object_id_map", mapping }, { "translation_mp", list2(dx, dy) },
					{ "geometry_sha", geometry_sha(added) }, { "evidence", py::deepcopy(slot["evidence"]) },
					{ "baseline_npc_count", pget(slot, "baseline_npc_count") }, { "native_variant_npc_count", pget(module, "npc_count") },
					{ "checked_footprints_mp", py::deepcopy(slot["checked_footprints_mp"]) }, { "retained_support_ids", kept_sorted },
					{ "reused_native_support_map", reused }, { "normalization", py::deepcopy(module["normalization"]) } }));
		}
		if (!error->empty()) {
			return room;
		}
		String final_sha = geometry_sha(objects);
		int64_t top = gen::max_key(objects);
		metadata["max_objid"] = top;
		metadata["dynamic_id_start"] = top + 1000;
		metadata["object_count"] = (int64_t)objects.size();
		Dictionary versions = dict({ { "pool", data["content_version"] }, { "adapter", adapter },
				{ "connections", has_connections ? connections.data["content_version"] : Variant() },
				{ "library", metadata.get("library_content_version", Variant()) } });
		String composite = py::str(py::sha256_hex(py::json_dumps(versions, true, true)));
		String mode = has_connections ? (slots.is_empty() ? "native-interface-assembly" : "native-interface-assembly+internal") : "native-module-replacement";
		metadata["generation"] = dict({ { "mode", mode }, { "seed", seed }, { "content_version", composite }, { "component_versions", versions },
				{ "base_variant", base_variant }, { "replacements", replacements }, { "geometry_sha", final_sha }, { "base_geometry_sha", original_sha },
				{ "geometry_changed", final_sha != original_sha }, { "evidence", "D native module objects; FIT boundaries; SIM seeded composition" },
				{ "limits", "Native room skeleton retained; whole connected components can move and complete native connectors vary length. Internal replacement applies only where compiled slots exist. Original server RNG and full expanding grammar unknown." } });
		room["variant"] = String(room["variant"]) + "-generated-" + final_sha.substr(0, 12);
		return room;
	}
};

// --- scene.py EgyRunPack --------------------------------------------------------------

class EgyRunPack : public Pack {
public:
	Dictionary manifest, templates;
	bool generate = false;
	ModuleGenerator generator;
	HulkMidPack mid_pack;
	struct Role {
		std::vector<std::string> paths;
		bool library = false;
	};
	OrderedMap<std::string, Role> roles;
	Variant library_version;
	std::shared_ptr<Layouts> layouts;

	bool load(std::string *error) {
		Archive &a = *archive;
		layouts = Layouts::load(a);
		manifest = py::deepcopy(a.json(ROOT + "scene.json"));
		templates = py::deepcopy(a.json(ROOT + "dynamic-templates.json"));
		mid_pack.load(a, ROOT + "encounters/mid/");
		Dictionary enable = a.has(ROOT + "modules/enabled.json") ? (Dictionary)a.json(ROOT + "modules/enabled.json") : Dictionary();
		generate = py::truthy(pget(enable, "enabled", false));
		if (generate) {
			if (!generator.load(a, pget(enable, "pool_file", String()), error)) {
				return false;
			}
			if (!py::eq(pget(enable, "content_version", Variant()), generator.data["content_version"])) {
				*error = "EGY enabled manifest and compiled pool versions differ; unpublished content is not loaded";
				return false;
			}
		}
		Dictionary rooms = manifest["rooms"];
		Array role_names = rooms.keys();
		for (int64_t i = 0; i < role_names.size(); i++) {
			Role role;
			Array paths = rooms[role_names[i]];
			for (int64_t j = 0; j < paths.size(); j++) {
				role.paths.push_back(ROOT + py::utf8(paths[j]));
			}
			roles.set(py::utf8(role_names[i]), role);
		}
		if (generate && py::truthy(pget(generator.connection_config, "use_native_library", Variant()))) {
			Dictionary cdata = generator.connections.data;
			Variant directory = pget(cdata, "library_directory", Variant());
			std::string root = ROOT + (py::truthy(directory) ? py::utf8(directory) : std::string("native-room-library")) + "/";
			Dictionary library = a.json(root + "manifest.json");
			library_version = pget(cdata, "library_version", Variant());
			if (!py::eq(library["content_version"], library_version)) {
				*error = "EGY native library and connection recipe versions differ";
				return false;
			}
			Dictionary eligible_all = cdata["library_eligible"];
			Dictionary lrooms = library["rooms"];
			Array lroles = lrooms.keys();
			for (int64_t i = 0; i < lroles.size(); i++) {
				std::set<std::string> eligible;
				Array names = eligible_all.get(lroles[i], Array());
				for (int64_t j = 0; j < names.size(); j++) {
					eligible.insert(py::utf8(names[j]));
				}
				Role role;
				role.library = true;
				Array paths = lrooms[lroles[i]];
				for (int64_t j = 0; j < paths.size(); j++) {
					std::string path = root + py::utf8(paths[j]);
					PackedByteArray bytes = a.read(path);
					std::string variant;
					if (!top_level_string(bytes, "variant", &variant)) {
						std::string parse_error;
						Variant room = py::json_loads(bytes, &parse_error);
						if (!parse_error.empty() || room.get_type() != Variant::DICTIONARY) {
							*error = "EGY native library room unreadable: " + path;
							return false;
						}
						variant = py::utf8(((Dictionary)room).get("variant", ""));
					}
					if (eligible.count(variant)) {
						role.paths.push_back(path);
					}
				}
				if (role.paths.empty()) {
					*error = "EGY role has no verified native library assembly base: " + py::utf8(lroles[i]);
					return false;
				}
				roles.set(py::utf8(lroles[i]), role);
			}
			Dictionary extra = a.json(root + py::utf8(library["dynamic_templates"]));
			Array vids = extra.keys();
			for (int64_t i = 0; i < vids.size(); i++) {
				if (!templates.has(vids[i])) {
					templates[vids[i]] = py::deepcopy(extra[vids[i]]);
				}
			}
		}
		return true;
	}

	Array room_names() const override {
		Array out;
		for (const std::string &role : roles.order) {
			out.push_back(py::str(role));
		}
		return out;
	}

	Variant dynamic_templates() const override { return templates; }

	// _wire_objects: the CreateWorld object rows, by id
	Array wire_objects(const Dictionary &objects, std::string *error) {
		Array ids = py::sorted(objects.keys());
		Array rows;
		for (int64_t i = 0; i < ids.size(); i++) {
			std::string err;
			Variant props = gen::normalize(*layouts, "Properties", objects[ids[i]], &err);
			if (!err.empty() && error->empty()) {
				*error = err;
			}
			rows.push_back(dict({ { "objid_", py::to_int(ids[i]) }, { "props_", props } }));
		}
		return rows;
	}

	Dictionary room(const std::string &role_name, int64_t seed, std::string *error) override {
		Role *role = roles.find(role_name);
		if (role == nullptr) {
			*error = "KeyError: " + role_name;
			return Dictionary();
		}
		const std::string &path = role->paths[(size_t)py::mod(seed, (int64_t)role->paths.size())];
		std::string parse_error;
		Variant parsed = py::json_loads(archive->read(path), &parse_error);
		if (!parse_error.empty() || parsed.get_type() != Variant::DICTIONARY) {
			*error = "EGY room unreadable: " + path;
			return Dictionary();
		}
		Dictionary result = parsed;
		if (role->library) {
			((Dictionary)result["metadata"])["library_content_version"] = library_version;
		}
		for (const char *field : { "objects", "links", "switches", "creators" }) {
			result[field] = gen::int_keys(pget(result, field, Dictionary()));
		}
		Dictionary metadata = result["metadata"];
		Dictionary world_state = ((Dictionary)result["world"])["worldstate_"];
		Dictionary server_world = world_state["serverworld_"];
		if (role_name == "mid") {
			Dictionary objects, traps;
			mid_pack.rolled_objects(seed, objects, traps);
			Array ids = objects.keys();
			for (int64_t i = 0; i < ids.size(); i++) {
				Dictionary p = objects[ids[i]];
				if (pget(p, "vid", Variant()) == Variant("hulk.wall") && py::eq(pget(p, "terraintype", Variant()), (int64_t)1)) {
					mark_wall(p);
				}
			}
			Variant marker = metadata["spawn_marker_id"];
			objects[marker] = ((Dictionary)result["objects"])[marker];
			result["objects"] = objects;
			result["traps"] = traps;
			int64_t top = gen::max_key(objects);
			metadata["dynamic_id_start"] = top + 1000;
			metadata["max_objid"] = top;
			server_world["obj_"] = wire_objects(objects, error);
		}
		if (generate && role_name != "mid" && role_name != "boss") {
			result = generator.generate(result, seed, error);
			if (!error->empty()) {
				return Dictionary();
			}
			metadata = result["metadata"];
			Dictionary entries = result["entries"];
			Dictionary anchors = result["anchors"];
			Dictionary support = metadata["entry_support"];
			Array nominal = metadata["spawn_footprint_mp"];
			Array names = entries.keys();
			for (int64_t i = 0; i < names.size(); i++) {
				Dictionary safe;
				if (!choose_safe_arrival(result["objects"], entries[names[i]], nominal, &safe)) {
					*error = "EGY generated room has no IC-safe arrival " + role_name + "/" + py::utf8(names[i]);
					return Dictionary();
				}
				Array point = safe["point"];
				entries[names[i]] = point;
				anchors[names[i]] = point.duplicate(false);
				Dictionary detail = support[names[i]];
				detail["support_objid"] = safe["support_objid"];
				detail["feet_y"] = safe["feet_y"];
				detail["checked_arrival_footprints_mp"] = safe["checked_arrival_footprints_mp"];
			}
			Array spawn = ((Array)entries["default"]).duplicate(false);
			result["spawn"] = spawn;
			Dictionary marker = ((Dictionary)result["objects"])[metadata["spawn_marker_id"]];
			Array footprint = metadata["spawn_footprint_mp"];
			marker["xmp"] = vadd(spawn[0], py::floordiv(py::to_int(footprint[0]), (int64_t)2));
			marker["ymp"] = vadd(spawn[1], py::to_int(footprint[1]));
			Dictionary state = ((Dictionary)result["world"])["worldstate_"];
			((Dictionary)state["serverworld_"])["obj_"] = wire_objects(result["objects"], error);
		}
		return result;
	}
};

} // namespace

std::unique_ptr<Pack> make_pack(std::shared_ptr<Archive> archive, std::string *error) {
	auto pack = std::make_unique<EgyRunPack>();
	pack->archive = archive;
	if (!archive->error.empty()) {
		*error = archive->error;
		return pack;
	}
	pack->load(error);
	return pack;
}

} // namespace egy
} // namespace fullrun
