// Elite Fire Forest floors from recorded parts (fullrun_eff_parts.h;
// research/docs/MAPWORK_COMPARISON.md). The reference implementation is
// research/tools/eff_parts/build_floor.py with reach.py; this follows them.

#include "fullrun_eff_parts.h"

#include "fullrun_gen.h"
#include "fullrun_py.h"
#include "fullrun_py_random.h"

#include <godot_cpp/classes/file_access.hpp>

#include <algorithm>
#include <cmath>
#include <deque>
#include <map>
#include <set>
#include <vector>

using namespace godot;

namespace fullrun {
namespace eff {

namespace {

constexpr int64_t P = 256;            // mp per px
constexpr int64_t CELL = 32;          // px
constexpr int64_t CELL_MP = CELL * P;
// MEASURED (research/docs/MOVEMENT_CAPTURE.md): a full jump at Jump 52 peaks
// 119 px (3.7 cells) up; run speed about 214 px/s, the same in the air.
// MODEL (reach.py, calibrated: every recorded room of floors 0/1/3/5 passes
// for all four shells): 3 cells up per launch, one air jump, 2 extra cells
// sideways at each apex, one cell sideways per cell risen or fallen, walking
// up one-cell steps, ledges passed from below and dropped through, rock
// spawners lifting a body to the first solid above.
constexpr int JUMP = 3, AIR_JUMPS = 1, APEX = 2, STEP = 1;
// game catalogue bodies (data/catalogue/characters.json) in cells
struct Shell {
	const char *name;
	int w, h;
};
const Shell SHELLS[4] = { { "wildfire", 1, 3 }, { "assassin", 1, 2 }, { "heavy", 2, 3 }, { "fabricator", 1, 3 } };
// splices per floor: 0 (a recorded room as it was) to 3
const int64_t LENGTHS[4] = { 0, 1, 2, 3 };
const double LENGTH_WEIGHTS[4] = { 1, 3, 3, 2 };
constexpr int64_t MIN_SEGMENT = 8; // cells a middle room keeps between its cuts
constexpr int ATTEMPTS = 60;

const std::set<std::string> PREV = { "forest.prevdoor", "forest.closeddoor", "forest.ucloseddoor", "lobbyportal" };
const std::set<std::string> NEXT = { "forest.nextdoor", "forest.unextdoor" };
// rooms.py DYNAMIC: not terrain for the check
const std::set<std::string> DYNAMIC = { "forest.rockspawner", "forest.vgate288", "forest.rock64x48", "forest.rock64x64" };

Variant pv(const Dictionary &d, const char *k, const Variant &f = (int64_t)0) { return d.has(k) ? d[k] : f; }
int64_t iv(const Variant &v) { return v.get_type() == Variant::FLOAT ? (int64_t)(double)v : (int64_t)v; }
double fv(const Variant &v) { return gen::num(v); }
std::string sv(const Variant &v) { return v.get_type() == Variant::STRING ? py::utf8((String)v) : std::string(); }

Dictionary kv(std::initializer_list<std::pair<const char *, Variant>> items) {
	Dictionary d;
	for (const auto &item : items) {
		d[item.first] = item.second;
	}
	return d;
}

// rooms.raster on px floats: Python int() truncation, then // 32
int64_t cell_of(double px) { return py::floordiv(py::trunc(px), CELL); }

struct Rect {
	int64_t x0, y0, x1, y1;
};

// the cells an object covers (rooms.raster)
Rect cells_of(const Dictionary &p) {
	double x = fv(pv(p, "xmp")) / P, y = fv(pv(p, "ymp")) / P, w = fv(pv(p, "wmp")) / P, h = fv(pv(p, "hmp")) / P;
	return { cell_of(x), cell_of(y), py::floordiv(py::trunc(x + w) - 1, CELL), py::floordiv(py::trunc(y + h) - 1, CELL) };
}

// ---------------------------------------------------------------- reach

struct Grid {
	int64_t x0 = 0, y0 = 0, x1 = -1, y1 = -1, W = 0, H = 0;
	std::vector<uint8_t> cell, lift;

	void build(const std::map<std::pair<int64_t, int64_t>, uint8_t> &cells, const std::set<std::pair<int64_t, int64_t>> &lifts) {
		bool first = true;
		for (const auto &[c, v] : cells) {
			if (first) {
				x0 = x1 = c.first;
				y0 = y1 = c.second;
				first = false;
			}
			x0 = std::min(x0, c.first);
			x1 = std::max(x1, c.first);
			y0 = std::min(y0, c.second);
			y1 = std::max(y1, c.second);
		}
		x0 -= 2;
		y0 -= 2;
		x1 += 2;
		y1 += 2;
		W = x1 - x0 + 1;
		H = y1 - y0 + 1;
		cell.assign((size_t)(W * H), 0);
		lift.assign((size_t)(W * H), 0);
		for (const auto &[c, v] : cells) {
			cell[(size_t)((c.second - y0) * W + c.first - x0)] = v;
		}
		for (const auto &c : lifts) {
			if (inside(c.first, c.second)) {
				lift[(size_t)((c.second - y0) * W + c.first - x0)] = 1;
			}
		}
	}
	bool inside(int64_t x, int64_t y) const { return x0 <= x && x <= x1 && y0 <= y && y <= y1; }
	uint8_t at(int64_t x, int64_t y) const { return inside(x, y) ? cell[(size_t)((y - y0) * W + x - x0)] : 0; }
	bool is_lift(int64_t x, int64_t y) const { return inside(x, y) && lift[(size_t)((y - y0) * W + x - x0)]; }
	bool fits(int64_t x, int64_t y, int w, int h) const {
		if (!inside(x, y)) {
			return false;
		}
		for (int i = 0; i < w; i++) {
			for (int j = 0; j < h; j++) {
				if (at(x + i, y - j) == 1) {
					return false;
				}
			}
		}
		return true;
	}
	int support(int64_t x, int64_t y, int w) const {
		int best = 0;
		for (int i = 0; i < w; i++) {
			uint8_t s = at(x + i, y + 1);
			if (s == 1 || is_lift(x + i, y + 1)) {
				return 1;
			}
			if (s == 2) {
				best = 2;
			}
		}
		return best;
	}
	bool on_lift(int64_t x, int64_t y, int w) const {
		for (int i = 0; i < w; i++) {
			if (is_lift(x + i, y + 1)) {
				return true;
			}
		}
		return false;
	}
};

// reach.reachable + reach.touches: does the shell reach a standing position
// overlapping `target` from `start`?
bool reaches(const Grid &g, const Shell &shell, std::pair<int64_t, int64_t> start, const Rect &target) {
	const int w = shell.w, h = shell.h;
	const size_t cells = (size_t)(g.W * g.H);
	std::vector<uint8_t> stands(cells, 0);
	const int R = JUMP + 1, J = AIR_JUMPS + 1, A = APEX + 1;
	std::vector<uint8_t> seen(cells * (size_t)(R * J * A), 0);
	struct Item {
		bool air;
		int64_t x, y;
		int rise, jumps, apex;
	};
	std::deque<Item> queue;
	bool found = false;
	auto index = [&](int64_t x, int64_t y) { return (size_t)((y - g.y0) * g.W + x - g.x0); };
	auto land = [&](int64_t x, int64_t y) {
		if (!g.fits(x, y, w, h) || !g.support(x, y, w)) {
			return;
		}
		size_t k = index(x, y);
		if (stands[k]) {
			return;
		}
		stands[k] = 1;
		if (x <= target.x1 && x + w - 1 >= target.x0 && y >= target.y0 && y - h + 1 <= target.y1) {
			found = true;
		}
		queue.push_back({ false, x, y, 0, 0, 0 });
	};
	auto air = [&](int64_t x, int64_t y, int rise, int jumps, int apex) {
		if (!g.fits(x, y, w, h)) {
			return;
		}
		size_t k = ((index(x, y) * R + (size_t)rise) * J + (size_t)jumps) * A + (size_t)apex;
		if (seen[k]) {
			return;
		}
		seen[k] = 1;
		queue.push_back({ true, x, y, rise, jumps, apex });
	};
	int64_t sx = start.first, sy = start.second;
	while (g.inside(sx, sy) && g.fits(sx, sy, w, h) && !g.support(sx, sy, w)) {
		sy += 1;
	}
	land(sx, sy);
	while (!queue.empty() && !found) {
		Item it = queue.front();
		queue.pop_front();
		int64_t x = it.x, y = it.y;
		if (!it.air) {
			for (int dx : { -1, 1 }) {
				if (g.fits(x + dx, y, w, h)) {
					if (g.support(x + dx, y, w)) {
						land(x + dx, y);
					} else {
						air(x + dx, y, 0, AIR_JUMPS, 0);
					}
				}
				for (int up = 1; up <= STEP; up++) {
					if (g.fits(x + dx, y - up, w, h) && g.support(x + dx, y - up, w)) {
						land(x + dx, y - up);
					}
				}
			}
			if (g.support(x, y, w) == 2 && g.fits(x, y + 1, w, h)) {
				air(x, y + 1, 0, AIR_JUMPS, 0);
			}
			air(x, y, JUMP, AIR_JUMPS, APEX);
			if (g.on_lift(x, y, w)) {
				int64_t yy = y;
				while (g.fits(x, yy - 1, w, h) && g.inside(x, yy - 1)) {
					yy -= 1;
					air(x, yy, 0, AIR_JUMPS, APEX);
				}
			}
		} else if (it.rise > 0) {
			for (int dx : { -1, 0, 1 }) {
				air(x + dx, y - 1, it.rise - 1, it.jumps, it.apex);
			}
		} else {
			if (it.apex > 0) {
				for (int dx : { -1, 1 }) {
					air(x + dx, y, 0, it.jumps, it.apex - 1);
				}
			}
			if (it.jumps > 0) {
				air(x, y, JUMP, it.jumps - 1, APEX);
			}
			for (int dx : { -1, 0, 1 }) {
				if (g.fits(x + dx, y + 1, w, h)) {
					if (g.support(x + dx, y + 1, w) && g.at(x + dx, y + 1) != 2) {
						land(x + dx, y + 1);
					} else {
						air(x + dx, y + 1, 0, it.jumps, 0);
					}
				}
			}
			if (g.support(x, y, w)) {
				land(x, y);
			}
		}
	}
	return found;
}

// ---------------------------------------------------------------- floors

struct Segment {
	int64_t room;
	bool has_xl = false, has_xr = false;
	int64_t xl = 0, xr = 0;
	int64_t ox = 0, oy = 0;
};

std::vector<int64_t> int_list(const Variant &v) {
	std::vector<int64_t> out;
	if (v.get_type() == Variant::ARRAY) {
		Array a = v;
		for (int64_t i = 0; i < a.size(); i++) {
			out.push_back(iv(a[i]));
		}
	}
	return out;
}

// build_floor.plan
bool plan(const Dictionary &floor, PyRandom &rng, std::vector<Segment> &segs) {
	Array rooms = floor["rooms"], cuts = floor["cuts"];
	std::map<int64_t, std::vector<Dictionary>> out;
	for (int64_t i = 0; i < cuts.size(); i++) {
		Dictionary c = cuts[i];
		out[iv(c["a"])].push_back(c);
	}
	std::vector<double> weights(std::begin(LENGTH_WEIGHTS), std::end(LENGTH_WEIGHTS));
	int64_t k = LENGTHS[rng.choices_weighted(weights, 1)[0]];
	std::vector<int64_t> starts;
	for (int64_t i = 0; i < rooms.size(); i++) {
		Dictionary r = rooms[i];
		bool has_prev = !int_list(r["prev"]).empty(), has_next = !int_list(r["next"]).empty();
		if (has_prev && (k == 0 ? has_next : !out[i].empty())) {
			starts.push_back(i);
		}
	}
	if (starts.empty()) {
		return false;
	}
	int64_t room = starts[(size_t)rng.choice_index((int64_t)starts.size())];
	segs.clear();
	segs.push_back({ room });
	bool has_xl = false;
	int64_t xl = 0;
	for (int64_t step = 0; step < k; step++) {
		std::vector<Dictionary> options;
		for (const Dictionary &c : out[room]) {
			if (!has_xl || iv(c["x"]) >= xl + MIN_SEGMENT) {
				options.push_back(c);
			}
		}
		if (options.empty()) {
			break;
		}
		Dictionary c = options[(size_t)rng.choice_index((int64_t)options.size())];
		segs.back().has_xr = true;
		segs.back().xr = iv(c["x"]);
		int64_t ox = segs.back().ox, oy = segs.back().oy;
		room = iv(c["b"]);
		xl = iv(c["x"]) + iv(c["dx"]);
		has_xl = true;
		Segment s{ room };
		s.has_xl = true;
		s.xl = xl;
		s.ox = ox - iv(c["dx"]);
		s.oy = oy - iv(c["dy"]);
		segs.push_back(s);
	}
	return !int_list(((Dictionary)rooms[segs.back().room])["next"]).empty();
}

std::vector<int64_t> sorted_ids(const Dictionary &objects) {
	std::vector<int64_t> ids;
	Array keys = objects.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		ids.push_back(iv(keys[i].get_type() == Variant::STRING ? Variant(((String)keys[i]).to_int()) : keys[i]));
	}
	std::sort(ids.begin(), ids.end());
	return ids;
}

Dictionary object_at(const Dictionary &objects, int64_t id) {
	Variant v = objects.get(String::num_int64(id), Variant());
	return v.get_type() == Variant::DICTIONARY ? (Dictionary)v : Dictionary();
}

// an object of room `room`, moved by the segment's offset (cells)
Dictionary moved(const Dictionary &p, const Segment &s) {
	Dictionary q = p.duplicate(true);
	q["xmp"] = iv(pv(p, "xmp")) + s.ox * CELL_MP;
	q["ymp"] = iv(pv(p, "ymp")) + s.oy * CELL_MP;
	return q;
}

} // namespace

bool PartsLibrary::load(std::string *error) {
	const String path = "res://data/world/eff_run/parts-library.json.gz";
	if (!FileAccess::file_exists(path)) {
		return true;
	}
	PackedByteArray raw = FileAccess::get_file_as_bytes(path).decompress_dynamic(-1, FileAccess::COMPRESSION_GZIP);
	std::string parse_error;
	Variant parsed = py::json_loads(raw, &parse_error);
	if (!parse_error.empty() || parsed.get_type() != Variant::DICTIONARY ||
			((Dictionary)parsed).get("schema", Variant()) != Variant("eff-parts-library-v1")) {
		*error = "eff_run parts library: " + (parse_error.empty() ? std::string("not an eff-parts-library-v1 object") : parse_error);
		return false;
	}
	data = parsed;
	return true;
}

bool PartsLibrary::has(const std::string &role) const {
	if (data.is_empty()) {
		return false;
	}
	Dictionary floors = data["floors"];
	Array keys = floors.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		if (sv(((Dictionary)floors[keys[i]])["role"]) == role) {
			return true;
		}
	}
	return false;
}

Dictionary PartsLibrary::build(const std::string &role, const Dictionary &reference, int64_t seed, std::string *error) const {
	Dictionary floors = data["floors"];
	Dictionary floor;
	Array keys = floors.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		if (sv(((Dictionary)floors[keys[i]])["role"]) == role) {
			floor = floors[keys[i]];
		}
	}
	if (floor.is_empty()) {
		return Dictionary();
	}
	Array rooms = floor["rooms"];
	Array widths = floor["widths"];
	int64_t masked = seed & 0x7fffffffLL;
	PyRandom rng;
	rng.seed_bytes("eff-parts-v1:" + role + ":" + std::to_string(masked));

	// the reference's links by the kind of door they hang on
	Dictionary ref_objects = gen::int_keys(pv(reference, "objects", Dictionary()));
	Dictionary ref_links = gen::int_keys(pv(reference, "links", Dictionary()));
	Dictionary prev_link, lobby_link, next_link;
	Array lk = ref_links.keys();
	for (int64_t i = 0; i < lk.size(); i++) {
		std::string vid = sv(pv((Dictionary)ref_objects.get(lk[i], Dictionary()), "vid", ""));
		if (NEXT.count(vid)) {
			next_link = ref_links[lk[i]];
		} else if (vid == "forest.prevdoor") {
			prev_link = ref_links[lk[i]];
		} else if (vid == "lobbyportal") {
			lobby_link = ref_links[lk[i]];
		}
	}
	if (next_link.is_empty()) {
		return Dictionary();
	}

	for (int attempt = 0; attempt < ATTEMPTS; attempt++) {
		std::vector<Segment> segs;
		if (!plan(floor, rng, segs)) {
			continue;
		}
		Dictionary first = rooms[segs.front().room], last = rooms[segs.back().room];
		int64_t x0 = iv(first["x0"]) + segs.front().ox, x1 = iv(last["x1"]) + segs.back().ox;
		int64_t width = x1 - x0 + 1;
		if (width < iv(widths[0]) || (double)width > fv(widths[1]) * 1.1) {
			continue;
		}
		// objects: each segment's own, by centre column; doors only from the ends
		Dictionary objects;
		int64_t next_id = 0;
		std::vector<int64_t> prev_ids, next_ids;
		std::map<std::pair<int64_t, int64_t>, uint8_t> cells;
		std::set<std::pair<int64_t, int64_t>> lifts;
		Dictionary frame_template;
		for (size_t si = 0; si < segs.size(); si++) {
			const Segment &s = segs[si];
			Dictionary room = rooms[s.room];
			Dictionary robjects = room["objects"];
			std::vector<int64_t> frame = int_list(room["frame"]);
			std::set<int64_t> frame_set(frame.begin(), frame.end());
			if (frame_template.is_empty() && !frame.empty()) {
				frame_template = object_at(robjects, frame[0]);
			}
			std::vector<int64_t> prev = int_list(room["prev"]), next = int_list(room["next"]);
			for (int64_t id : sorted_ids(robjects)) {
				if (frame_set.count(id)) {
					continue;
				}
				Dictionary p = object_at(robjects, id);
				std::string vid = sv(pv(p, "vid", ""));
				bool is_prev = std::find(prev.begin(), prev.end(), id) != prev.end();
				bool is_next = std::find(next.begin(), next.end(), id) != next.end();
				if ((is_prev && si != 0) || (is_next && si + 1 != segs.size()) || py::truthy(pv(p, "spawn", false))) {
					continue;
				}
				int64_t centre = py::floordiv(iv(pv(p, "xmp")) + py::floordiv(iv(pv(p, "wmp")), (int64_t)2), CELL_MP);
				if ((s.has_xl && centre < s.xl) || (s.has_xr && centre >= s.xr)) {
					continue;
				}
				Dictionary q = moved(p, s);
				objects[++next_id] = q;
				if (is_prev) {
					prev_ids.push_back(next_id);
				}
				if (is_next) {
					next_ids.push_back(next_id);
				}
				int64_t tt = iv(pv(q, "terraintype", (int64_t)0));
				Rect r = cells_of(q);
				if (vid == "forest.rockspawner") {
					for (int64_t cx = r.x0; cx <= py::floordiv(py::trunc(fv(pv(q, "xmp")) / P + fv(pv(q, "wmp")) / P - 1), CELL); cx++) {
						lifts.insert({ cx, r.y0 });
					}
				} else if ((tt == 1 || tt == 2) && !DYNAMIC.count(vid)) {
					for (int64_t cx = r.x0; cx <= r.x1; cx++) {
						for (int64_t cy = r.y0; cy <= r.y1; cy++) {
							auto it = cells.find({ cx, cy });
							if (it == cells.end() || it->second != 1) {
								cells[{ cx, cy }] = (uint8_t)tt;
							}
						}
					}
				}
			}
		}
		if (prev_ids.empty() || next_ids.empty()) {
			continue;
		}
		// the frame: one ceiling over the floor, the end rooms' side walls
		int64_t top = INT64_MAX;
		for (const Segment &s : segs) {
			top = std::min(top, iv(((Dictionary)rooms[s.room])["y0"]) + s.oy);
		}
		int64_t left_bottom = iv(first["left_bottom"]) + segs.front().oy, right_bottom = iv(last["right_bottom"]) + segs.back().oy;
		Dictionary base = frame_template.is_empty() ? kv({ { "terraintype", (int64_t)1 }, { "vid", "forest.ground" } }) : frame_template;
		auto wall = [&](int64_t cx0, int64_t cy0, int64_t cx1, int64_t cy1) {
			Dictionary q = base.duplicate(true);
			q["xmp"] = cx0 * CELL_MP;
			q["ymp"] = cy0 * CELL_MP;
			q["wmp"] = (cx1 - cx0 + 1) * CELL_MP;
			q["hmp"] = (cy1 - cy0 + 1) * CELL_MP;
			q["terraintype"] = (int64_t)1;
			q["vid"] = "forest.ground";
			objects[++next_id] = q;
			for (int64_t cx = cx0; cx <= cx1; cx++) {
				for (int64_t cy = cy0; cy <= cy1; cy++) {
					cells[{ cx, cy }] = 1;
				}
			}
		};
		wall(x0, top, x1, top);
		if (left_bottom > top) {
			wall(x0, top + 1, x0, left_bottom);
		}
		if (right_bottom > top) {
			wall(x1, top + 1, x1, right_bottom);
		}
		// every shell must reach the way on from the spawn
		Array feet = first["feet"];
		int64_t fx = iv(feet[0]) + segs.front().ox * CELL_MP, fy = iv(feet[1]) + segs.front().oy * CELL_MP;
		std::pair<int64_t, int64_t> start = { cell_of(fv(feet[0]) / P) + segs.front().ox, cell_of(fv(feet[1]) / P) - 1 + segs.front().oy };
		Dictionary door = objects[next_ids.front()];
		Rect target = cells_of(door);
		Grid grid;
		grid.build(cells, lifts);
		bool ok = true;
		for (const Shell &shell : SHELLS) {
			if (!reaches(grid, shell, start, target)) {
				ok = false;
				break;
			}
		}
		if (!ok) {
			continue;
		}

		// the recipe, in the reference room's shape
		int64_t marker = next_id + 1;
		objects[marker] = kv({ { "draw", false }, { "hmp", (int64_t)0 }, { "spawn", true }, { "wmp", (int64_t)0 }, { "xmp", fx }, { "ymp", fy } });
		Array standing;
		standing.push_back(fx - 5120);
		standing.push_back(fy - 20480);
		Array next_entry;
		next_entry.push_back(iv(door["xmp"]) + py::floordiv(iv(door["wmp"]), (int64_t)2) - 5120);
		next_entry.push_back(iv(door["ymp"]) + iv(door["hmp"]) - 20480);
		Dictionary entries = kv({ { "arrival", standing.duplicate() }, { "default", standing.duplicate() }, { "next", next_entry } });
		Dictionary links;
		links[next_ids.front()] = py::deepcopy(next_link);
		for (int64_t id : prev_ids) {
			std::string vid = sv(pv((Dictionary)objects[id], "vid", ""));
			if (vid == "forest.prevdoor" && !prev_link.is_empty()) {
				links[id] = py::deepcopy(prev_link);
			} else if (vid == "lobbyportal" && !lobby_link.is_empty()) {
				links[id] = py::deepcopy(lobby_link);
			}
		}
		Dictionary ref_meta = pv(reference, "metadata", Dictionary());
		Array plan_rows;
		std::string fingerprint = role;
		for (const Segment &s : segs) {
			Dictionary room = rooms[s.room];
			plan_rows.push_back(kv({ { "room", room["key"] }, { "source", room["src"] }, { "material", room["material"] },
					{ "from_cell", s.has_xl ? Variant(s.xl) : Variant() }, { "to_cell", s.has_xr ? Variant(s.xr) : Variant() },
					{ "offset_cells", kv({ { "x", s.ox }, { "y", s.oy } }) } }));
			fingerprint += "|" + sv(room["key"]) + ":" + std::to_string(s.has_xl ? s.xl : -1) + ":" + std::to_string(s.has_xr ? s.xr : -1);
		}
		Dictionary metadata;
		for (const char *k : { "exploration_number", "layout_kind", "spawn_footprint_mp", "encounter_baseline" }) {
			if (ref_meta.has(k)) {
				metadata[k] = py::deepcopy(ref_meta[k]);
			}
		}
		metadata["future_module_mutable"] = false;
		metadata["spawn_marker_id"] = marker;
		metadata["max_objid"] = marker;
		metadata["dynamic_id_start"] = marker + 1000;
		metadata["runtime_seed"] = masked;
		metadata["generation"] = kv({ { "mode", "parts-library" }, { "attempt", (int64_t)attempt + 1 }, { "segments", plan_rows },
				{ "reach", "all four shells reach the way on (research/tools/eff_parts/reach.py model)" },
				{ "evidence", "USER-CHOSEN parts library; recorded rooms joined only at measured cuts (export_splice_parts.py)" } });
		metadata["layout_policy"] = "parts library: recorded EFF rooms (the user's and the friend's MapWork runs) continued at measured cuts; drawn only with retail_floors";
		Dictionary world = py::deepcopy(pv(reference, "world", Dictionary()));
		Dictionary props = world.get("worldprops_", Dictionary());
		props["seed_"] = masked;
		world["worldprops_"] = props;
		Dictionary state = world.get("worldstate_", Dictionary());
		state.erase("clientworld_");
		Dictionary server = state.get("serverworld_", Dictionary());
		server["obj_"] = Array();
		server["ownerid_"] = (int64_t)1;
		state["serverworld_"] = server;
		world["worldstate_"] = state;
		world["worldid_"] = (int64_t)2;
		world["spawnobj_"] = kv({ { "worldid_", (int64_t)1 }, { "objid_", marker } });
		Dictionary room;
		room["role"] = py::str(role);
		room["variant"] = py::str("parts-" + py::sha256_hex(fingerprint).substr(0, 16));
		room["objects"] = objects;
		room["creators"] = Dictionary();
		room["links"] = links;
		room["entries"] = entries;
		room["anchors"] = entries.duplicate(true);
		room["spawn"] = standing.duplicate();
		room["switches"] = Dictionary();
		room["gate_pairs"] = Dictionary();
		room["metadata"] = metadata;
		room["world"] = world;
		return room;
	}
	return Dictionary();
}

} // namespace eff
} // namespace fullrun
