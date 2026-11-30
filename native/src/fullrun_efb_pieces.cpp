// Procedural Elite Frozen Blight floors from recorded pieces
// (fullrun_efb_pieces.h). Follows research/tools/efb_parts/assemble.py,
// floors.py (the client's flood) and research/tools/eff_parts/reach.py.

#include "fullrun_efb_pieces.h"

#include "fullrun_gen.h"
#include "fullrun_py.h"
#include "fullrun_py_random.h"

#include <godot_cpp/classes/file_access.hpp>

#include <algorithm>
#include <climits>
#include <deque>
#include <map>
#include <set>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

using namespace godot;

namespace fullrun {
namespace efb {

namespace {

constexpr int64_t CELL = 8192;   // mp: the client's 32 px tile cell
constexpr int64_t MARGIN = 2;    // cells round the walls the flood may reach

Variant pv(const Dictionary &d, const char *k, const Variant &f = (int64_t)0) { return d.has(k) ? d[k] : f; }
int64_t iv(const Variant &v) { return v.get_type() == Variant::FLOAT ? (int64_t)(double)v : (int64_t)v; }
std::string sv(const Variant &v) { return v.get_type() == Variant::STRING ? py::utf8((String)v) : std::string(); }
int64_t fd(int64_t a, int64_t b) { return py::floordiv(a, b); }

int64_t key(int64_t x, int64_t y) { return ((x + (1 << 20)) << 21) | (y + (1 << 20)); }
int64_t key_x(int64_t k) { return (k >> 21) - (1 << 20); }
int64_t key_y(int64_t k) { return (k & ((1 << 21) - 1)) - (1 << 20); }

bool is_slope(const std::string &vid) {
	return vid == "ice.tslope" || vid == "ice.mslope" || vid == "ice.sslope" || vid == "ice.lslope";
}

FloorPieces::Neck neck(const Variant &v, bool *has) {
	FloorPieces::Neck n;
	*has = v.get_type() == Variant::DICTIONARY;
	if (*has) {
		Dictionary d = v;
		n.row = sv(d["axis"]) == "row";
		n.line = iv(d["line"]);
		n.lo = iv(d["lo"]);
		n.hi = iv(d["hi"]);
		n.dir = iv(d["dir"]);
	}
	return n;
}

bool same_kind(const FloorPieces::Neck &a, const FloorPieces::Neck &b) {
	return a.row == b.row && a.hi - a.lo == b.hi - b.lo && a.dir == b.dir;
}

// the client's wall cells of a rect (floors.py client_cells; enclosure.py)
template <typename F>
void client_cells(int64_t x, int64_t y, int64_t w, int64_t h, F f) {
	for (int64_t cx = fd(x, CELL); cx < fd(x + w, CELL); cx++) {
		for (int64_t cy = fd(y, CELL); cy < fd(y + h, CELL); cy++) {
			f(cx, cy);
		}
	}
}

// the cells whose centre a rect (a slope: its solid half) covers (floors.py cells_of)
template <typename F>
void centre_cells(int64_t x, int64_t y, int64_t w, int64_t h, int64_t shape, F f) {
	if (w <= 0 || h <= 0) {
		return;
	}
	for (int64_t cx = fd(x, CELL) - 1; cx < fd(x + w, CELL) + 1; cx++) {
		for (int64_t cy = fd(y, CELL) - 1; cy < fd(y + h, CELL) + 1; cy++) {
			int64_t px = cx * CELL + CELL / 2, py_ = cy * CELL + CELL / 2;
			if (px < x || px >= x + w || py_ < y || py_ >= y + h) {
				continue;
			}
			double u = (double)(px - x) / (double)w, v = (double)(py_ - y) / (double)h;
			bool in = shape == 1 ? u + v >= 1 : shape == 2 ? v >= u : shape == 3 ? u + v <= 1 : shape == 4 ? v <= u : true;
			if (in) {
				f(cx, cy);
			}
		}
	}
}

// research/tools/eff_parts/reach.py, cell for cell
struct Grid {
	std::unordered_map<int64_t, int> cells;   // 1 solid, 2 ledge
	int64_t x0 = 0, x1 = 0, y0 = 0, y1 = 0;
	int get(int64_t x, int64_t y) const {
		auto it = cells.find(key(x, y));
		return it == cells.end() ? 0 : it->second;
	}
	bool inside(int64_t x, int64_t y) const { return x0 <= x && x <= x1 && y0 <= y && y <= y1; }
	bool fits(int64_t x, int64_t y, int w, int h) const {
		if (!inside(x, y)) {
			return false;
		}
		for (int i = 0; i < w; i++) {
			for (int j = 0; j < h; j++) {
				if (get(x + i, y - j) == 1) {
					return false;
				}
			}
		}
		return true;
	}
	int support(int64_t x, int64_t y, int w) const {
		int best = 0;
		for (int i = 0; i < w; i++) {
			int s = get(x + i, y + 1);
			if (s == 1) {
				return 1;
			}
			if (s == 2) {
				best = 2;
			}
		}
		return best;
	}
};

constexpr int JUMP = 3, AIR_JUMPS = 1, APEX = 2, STEP = 1;

std::unordered_set<int64_t> reachable(const Grid &g, int64_t sx, int64_t sy, int w, int h) {
	std::unordered_set<int64_t> stands;
	std::set<std::tuple<int64_t, int64_t, int, int, int>> air_seen;
	struct Item {
		bool stand;
		int64_t x, y;
		int rise, jumps, apex;
	};
	std::deque<Item> queue;
	auto land = [&](int64_t x, int64_t y) {
		if (!stands.count(key(x, y)) && g.fits(x, y, w, h) && g.support(x, y, w)) {
			stands.insert(key(x, y));
			queue.push_back({ true, x, y, 0, 0, 0 });
		}
	};
	auto air = [&](int64_t x, int64_t y, int rise, int jumps, int apex) {
		auto k = std::make_tuple(x, y, rise, jumps, apex);
		if (air_seen.count(k) || !g.fits(x, y, w, h)) {
			return;
		}
		air_seen.insert(k);
		queue.push_back({ false, x, y, rise, jumps, apex });
	};
	while (g.inside(sx, sy) && g.fits(sx, sy, w, h) && !g.support(sx, sy, w)) {
		sy++;
	}
	land(sx, sy);
	while (!queue.empty()) {
		Item it = queue.front();
		queue.pop_front();
		int64_t x = it.x, y = it.y;
		if (it.stand) {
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
					if (g.support(x + dx, y + 1, w) && g.get(x + dx, y + 1) != 2) {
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
	return stands;
}

// A moving ledge's law names its waypoints in the room's own coordinates
// (ice.wledge: move.waypoint.points[].xmp/ymp and its start): they move with
// its piece, or it flies back to where its recording had it.
Variant moved_law(const Variant &law, int64_t dx, int64_t dy) {
	if (law.get_type() == Variant::DICTIONARY) {
		Dictionary d = ((Dictionary)law).duplicate(false);
		Array keys = d.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			String k = keys[i];
			if (k == "xmp" && d[k].get_type() != Variant::DICTIONARY) {
				d[k] = iv(d[k]) + dx;
			} else if (k == "ymp" && d[k].get_type() != Variant::DICTIONARY) {
				d[k] = iv(d[k]) + dy;
			} else {
				d[k] = moved_law(d[k], dx, dy);
			}
		}
		return d;
	}
	if (law.get_type() == Variant::ARRAY) {
		Array a = law;
		Array out;
		for (int64_t i = 0; i < a.size(); i++) {
			out.push_back(moved_law(a[i], dx, dy));
		}
		return out;
	}
	return law;
}

struct Placed {
	const FloorPieces::Piece *piece;
	int64_t ax, ay;   // cells
};

} // namespace

bool FloorPieces::load(const String &path, std::string *error) {
	roles.clear();
	if (!FileAccess::file_exists(path)) {
		return true;
	}
	PackedByteArray raw = FileAccess::get_file_as_bytes(path).decompress_dynamic(-1, FileAccess::COMPRESSION_GZIP);
	std::string parse_error;
	Variant data = py::json_loads(raw, &parse_error);
	if (!parse_error.empty() || data.get_type() != Variant::DICTIONARY) {
		*error = py::utf8(path) + ": " + (parse_error.empty() ? std::string("not an object") : parse_error);
		return false;
	}
	Dictionary d = data;
	if (sv(pv(d, "schema", "")) != "efb-pieces-v1" || iv(pv(d, "cell_mp")) != CELL) {
		*error = py::utf8(path) + ": not an efb-pieces-v1 library";
		return false;
	}
	switch_chance = (double)pv(d, "switch", 0.5);
	slack = (double)pv(d, "slack", 0.15);
	tries = iv(pv(d, "tries", (int64_t)400));
	Dictionary next = pv(d, "next", Dictionary());
	Dictionary rs = pv(d, "roles", Dictionary());
	Array names = rs.keys();
	for (int64_t r = 0; r < names.size(); r++) {
		Dictionary rd = rs[names[r]];
		Role role;
		role.next = sv(next.get(names[r], ""));
		Array size = rd["size"];
		for (int i = 0; i < 4; i++) {
			role.size[i] = iv(size[i]);
		}
		Array floors = rd["floors"];
		for (int64_t f = 0; f < floors.size(); f++) {
			Dictionary fdict = floors[f];
			Floor fl;
			fl.session = sv(fdict["session"]);
			fl.spawn_id = iv(fdict["spawn_id"]);
			fl.entries = fdict["entries"];
			fl.support = fdict["entry_support"];
			fl.links = fdict["links"];
			fl.world = fdict["world"];
			fl.room = fdict["room"];
			Array ps = fdict["pieces"];
			for (int64_t i = 0; i < ps.size(); i++) {
				Dictionary pd = ps[i];
				Piece p;
				p.entry = neck(pd["entry"], &p.has_entry);
				p.exit = neck(pd["exit"], &p.has_exit);
				p.last = i == ps.size() - 1;
				p.floor = (int)f;
				p.index = (int)i;
				Array objs = pd["objects"];
				for (int64_t j = 0; j < objs.size(); j++) {
					Array row = objs[j];
					Obj o;
					o.id = iv(row[0]);
					o.props = row[1];
					o.x = iv(pv(o.props, "xmp"));
					o.y = iv(pv(o.props, "ymp"));
					o.w = iv(pv(o.props, "wmp"));
					o.h = iv(pv(o.props, "hmp"));
					o.terrain = iv(pv(o.props, "terraintype"));
					std::string vid = sv(pv(o.props, "vid", ""));
					o.vid = !vid.empty();
					o.dynamic = vid == "ice.dwall" || vid == "ice.fwall";
					o.shape = is_slope(vid) ? iv(pv(o.props, "shapetype")) : 0;
					p.objects.push_back(o);
				}
				Array cells = pd["interior"];
				for (int64_t j = 0; j < cells.size(); j++) {
					Array c = cells[j];
					p.interior.push_back({ iv(c[0]), iv(c[1]), iv(c[2]) });
				}
				fl.pieces.push_back(std::move(p));
			}
			role.floors.push_back(std::move(fl));
		}
		roles[sv(names[r])] = std::move(role);
	}
	return true;
}

bool FloorPieces::builds(const std::string &role) const {
	auto it = roles.find(role);
	return it != roles.end() && it->second.floors.size() >= 2;
}

Dictionary FloorPieces::build(const std::string &role_name, int64_t seed, std::string *why) const {
	auto found = roles.find(role_name);
	if (found == roles.end()) {
		*why = "no pieces for " + role_name;
		return Dictionary();
	}
	const Role &role = found->second;
	PyRandom rng;
	rng.seed_bytes("efb-pieces-v1:" + role_name + ":" + std::to_string(seed));
	size_t longest = 0;
	for (const Floor &f : role.floors) {
		longest = std::max(longest, f.pieces.size());
	}
	std::map<std::string, int64_t> rejected;
	for (int64_t attempt = 0; attempt < tries; attempt++) {
		// ---- the walk
		std::vector<Placed> placed;
		std::unordered_set<int64_t> interior, walls;
		const Piece *piece = &role.floors[rng.choice_index((int64_t)role.floors.size())].pieces[0];
		int64_t ax = 0, ay = 0;
		bool ok = true;
		while (true) {
			std::vector<int64_t> cells, wcells;
			for (const auto &run : piece->interior) {
				for (int64_t x = run[1]; x < run[2]; x++) {
					cells.push_back(key(x + ax, run[0] + ay));
				}
			}
			for (const Obj &o : piece->objects) {
				if (o.terrain == 1 && o.vid) {
					client_cells(o.x, o.y, o.w, o.h, [&](int64_t cx, int64_t cy) { wcells.push_back(key(cx + ax, cy + ay)); });
				}
			}
			for (int64_t c : cells) {
				if (interior.count(c) || walls.count(c)) {
					ok = false;
				}
			}
			for (int64_t c : wcells) {
				if (interior.count(c)) {
					ok = false;
				}
			}
			if (!ok) {
				break;
			}
			placed.push_back({ piece, ax, ay });
			interior.insert(cells.begin(), cells.end());
			walls.insert(wcells.begin(), wcells.end());
			if (piece->last) {
				break;
			}
			if (placed.size() > 3 * longest) {
				ok = false;
				break;
			}
			const Neck &n = piece->exit;
			std::vector<const Piece *> options;
			if (rng.random() < switch_chance) {
				for (size_t f = 0; f < role.floors.size(); f++) {
					if ((int)f == piece->floor) {
						continue;
					}
					for (const Piece &q : role.floors[f].pieces) {
						if (q.has_entry && same_kind(q.entry, n)) {
							options.push_back(&q);
						}
					}
				}
			}
			if (!options.empty()) {
				const Piece *q = options[rng.choice_index((int64_t)options.size())];
				if (n.row) {
					ax = ax + n.lo - q->entry.lo;
					ay = ay + n.line - q->entry.line;
				} else {
					ax = ax + n.line - q->entry.line;
					ay = ay + n.lo - q->entry.lo;
				}
				piece = q;
			} else {
				piece = &role.floors[piece->floor].pieces[piece->index + 1];
			}
		}
		if (!ok) {
			rejected["overlap"]++;
			continue;
		}
		std::set<int> sources;
		for (const Placed &p : placed) {
			sources.insert(p.piece->floor);
		}
		if (sources.size() < 2) {
			rejected["one recording"]++;
			continue;
		}
		// ---- the recipe (export_floors.convert's form)
		const Floor &start = role.floors[placed.front().piece->floor];
		Dictionary objects, links, entries, support;
		int64_t next_id = 1;
		std::vector<std::map<int64_t, int64_t>> idmap;
		Array plan;
		std::string fingerprint = role_name;
		for (const Placed &p : placed) {
			const Floor &f = role.floors[p.piece->floor];
			std::map<int64_t, int64_t> m;
			for (const Obj &o : p.piece->objects) {
				if (o.id == f.spawn_id) {
					continue;
				}
				Dictionary q = o.props.duplicate(true);
				int64_t x = o.x + p.ax * CELL, y = o.y + p.ay * CELL;
				if (x) {
					q["xmp"] = x;
				} else {
					q.erase("xmp");
				}
				if (y) {
					q["ymp"] = y;
				} else {
					q.erase("ymp");
				}
				if (q.has("move")) {
					q["move"] = moved_law(q["move"], p.ax * CELL, p.ay * CELL);
				}
				objects[next_id] = q;
				m[o.id] = next_id;
				String sid = String::num_int64(o.id);
				if (f.links.has(sid)) {
					Dictionary link = ((Dictionary)f.links[sid]).duplicate(true);
					links[next_id] = link;
					String dest = link["destination"];
					if (f.entries.has(dest)) {
						Array e = f.entries[dest];
						Array at;
						at.push_back(iv(e[0]) + p.ax * CELL);
						at.push_back(iv(e[1]) + p.ay * CELL);
						entries[dest] = at;
						if (f.support.has(dest)) {
							Dictionary s = ((Dictionary)f.support[dest]).duplicate(true);
							s["anchor_objid"] = next_id;
							Array feet = s["nativeFeet"];
							Array moved;
							moved.push_back(iv(feet[0]) + p.ax * CELL);
							moved.push_back(iv(feet[1]) + p.ay * CELL);
							s["nativeFeet"] = moved;
							support[dest] = s;
						}
					}
				}
				next_id++;
			}
			idmap.push_back(m);
			Array at;
			at.push_back(p.ax);
			at.push_back(p.ay);
			plan.push_back(Array::make(py::str(f.session), (int64_t)p.piece->index, at));
			fingerprint += "|" + f.session + ":" + std::to_string(p.piece->index) + ":" + std::to_string(p.ax) + "," + std::to_string(p.ay);
		}
		// the spawn: the start recording's marker, moved with its piece
		const Placed &first = placed.front();
		int64_t sx = 0, sy = 0;
		for (const Obj &o : first.piece->objects) {
			if (o.id == start.spawn_id) {
				sx = o.x + first.ax * CELL;
				sy = o.y + first.ay * CELL;
			}
		}
		int64_t marker = next_id - 1 + 1000;
		Dictionary mark;
		mark["draw"] = false;
		mark["spawn"] = true;
		mark["xmp"] = sx;
		mark["ymp"] = sy;
		objects[marker] = mark;
		Array d = start.entries["default"];
		Array standing;
		standing.push_back(iv(d[0]) + first.ax * CELL);
		standing.push_back(iv(d[1]) + first.ay * CELL);
		entries["default"] = standing;
		if (start.support.has("default")) {
			Dictionary s = ((Dictionary)start.support["default"]).duplicate(true);
			int64_t anchor = iv(s["anchor_objid"]);
			s["anchor_objid"] = idmap.front().count(anchor) ? idmap.front()[anchor] : marker;
			Array feet = s["nativeFeet"];
			Array moved;
			moved.push_back(iv(feet[0]) + first.ax * CELL);
			moved.push_back(iv(feet[1]) + first.ay * CELL);
			s["nativeFeet"] = moved;
			support["default"] = s;
		}
		// ---- the checks: size, enclosure (the client's flood), reach
		std::unordered_set<int64_t> fwalls;
		Grid grid;
		int64_t wx0 = INT64_MAX, wx1 = INT64_MIN, wy0 = INT64_MAX, wy1 = INT64_MIN;
		bool any_cell = false;
		Array keys = objects.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary o = objects[keys[i]];
			int64_t t = iv(pv(o, "terraintype"));
			if (t != 1 && t != 2) {
				continue;
			}
			std::string vid = sv(pv(o, "vid", ""));
			int64_t x = iv(pv(o, "xmp")), y = iv(pv(o, "ymp")), w = iv(pv(o, "wmp")), h = iv(pv(o, "hmp"));
			bool dynamic = vid == "ice.dwall" || vid == "ice.fwall";
			if (t == 1 && !vid.empty()) {
				client_cells(x, y, w, h, [&](int64_t cx, int64_t cy) {
					fwalls.insert(key(cx, cy));
					wx0 = std::min(wx0, cx);
					wx1 = std::max(wx1, cx);
					wy0 = std::min(wy0, cy);
					wy1 = std::max(wy1, cy);
				});
			}
			if (t == 1 && (vid.empty() || dynamic)) {
				continue;
			}
			centre_cells(x, y, w, h, is_slope(vid) ? iv(pv(o, "shapetype")) : 0, [&](int64_t cx, int64_t cy) {
				auto it = grid.cells.find(key(cx, cy));
				if (it == grid.cells.end() || it->second != 1) {
					grid.cells[key(cx, cy)] = (int)t;
				}
				if (!any_cell) {
					grid.x0 = grid.x1 = cx;
					grid.y0 = grid.y1 = cy;
					any_cell = true;
				}
				grid.x0 = std::min(grid.x0, cx);
				grid.x1 = std::max(grid.x1, cx);
				grid.y0 = std::min(grid.y0, cy);
				grid.y1 = std::max(grid.y1, cy);
			});
		}
		grid.x0 -= 2;
		grid.x1 += 2;
		grid.y0 -= 2;
		grid.y1 += 2;
		std::unordered_set<int64_t> flood;
		bool leaks = fwalls.empty();
		{
			int64_t lx = wx0 - MARGIN, hx = wx1 + MARGIN, ly = wy0 - MARGIN, hy = wy1 + MARGIN;
			std::deque<int64_t> todo;
			int64_t s = key(fd(sx, CELL), fd(sy - 512, CELL));
			flood.insert(s);
			todo.push_back(s);
			while (!todo.empty() && !leaks) {
				int64_t c = todo.front();
				todo.pop_front();
				int64_t x = key_x(c), y = key_y(c);
				if (x == lx || x == hx || y == ly || y == hy) {
					leaks = true;
				}
				const int64_t nx[4] = { x + 1, x - 1, x, x }, ny[4] = { y, y, y + 1, y - 1 };
				for (int k = 0; k < 4; k++) {
					int64_t n = key(nx[k], ny[k]);
					if (nx[k] < lx || nx[k] > hx || ny[k] < ly || ny[k] > hy || flood.count(n) || fwalls.count(n)) {
						continue;
					}
					flood.insert(n);
					todo.push_back(n);
				}
			}
		}
		if (leaks) {
			rejected["leaks"]++;
			continue;
		}
		int64_t ix0 = INT64_MAX, ix1 = INT64_MIN, iy0 = INT64_MAX, iy1 = INT64_MIN;
		for (int64_t c : flood) {
			ix0 = std::min(ix0, key_x(c));
			ix1 = std::max(ix1, key_x(c));
			iy0 = std::min(iy0, key_y(c));
			iy1 = std::max(iy1, key_y(c));
		}
		int64_t width = ix1 - ix0 + 1, height = iy1 - iy0 + 1;
		if (width < role.size[0] * (1 - slack) || width > role.size[1] * (1 + slack) || height < role.size[2] * (1 - slack) ||
				height > role.size[3] * (1 + slack)) {
			rejected["size"]++;
			continue;
		}
		std::vector<std::array<int64_t, 4>> doors;
		Array lkeys = links.keys();
		for (int64_t i = 0; i < lkeys.size(); i++) {
			Dictionary link = links[lkeys[i]];
			if (sv(link["destination"]) != role.next || sv(pv(link, "trigger", "")) == "disabled") {
				continue;
			}
			Dictionary o = objects[lkeys[i]];
			int64_t x = iv(pv(o, "xmp")), y = iv(pv(o, "ymp")), w = iv(pv(o, "wmp")), h = iv(pv(o, "hmp"));
			doors.push_back({ fd(x, CELL), fd(y, CELL), fd(x + w - 1, CELL), fd(y + h - 1, CELL) });
		}
		bool climbs = !doors.empty();
		// the four shells' bodies (cells): Wildfire and Fabricator (1, 3), Assassin (1, 2), Heavy (2, 3)
		const int bodies[3][2] = { { 1, 3 }, { 1, 2 }, { 2, 3 } };
		for (const auto &b : bodies) {
			if (!climbs) {
				break;
			}
			auto stands = reachable(grid, fd(sx, CELL), fd(sy - 1, CELL), b[0], b[1]);
			bool touched = false;
			for (int64_t s : stands) {
				int64_t x = key_x(s), y = key_y(s);
				for (const auto &r : doors) {
					if (x <= r[2] && x + b[0] - 1 >= r[0] && y >= r[1] && y - b[1] + 1 <= r[3]) {
						touched = true;
					}
				}
			}
			climbs = touched;
		}
		if (!climbs) {
			rejected["reach"]++;
			continue;
		}
		// ---- kept
		Array structural;
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary o = objects[keys[i]];
			if (sv(pv(o, "vid", "")) == "ice.wall" && iv(pv(o, "terraintype")) == 1) {
				structural.push_back(keys[i]);
			}
		}
		int64_t room_seed = (int64_t)(rng.getrandbits(31));
		Dictionary world = start.world.duplicate(true);
		Dictionary props = world.get("worldprops_", Dictionary());
		props["seed_"] = room_seed;
		world["worldprops_"] = props;
		Dictionary spawnobj;
		spawnobj["objid_"] = marker;
		spawnobj["worldid_"] = (int64_t)1;
		world["spawnobj_"] = spawnobj;
		Dictionary generation;
		generation["mode"] = "efb-pieces";
		generation["attempt"] = attempt + 1;
		generation["pieces"] = plan;
		generation["size_cells"] = Array::make(width, height);
		generation["enclosed"] = true;
		generation["reach"] = "all four shells reach the way on (research/tools/eff_parts/reach.py model)";
		generation["reason"] = "USER-REQUESTED procedural EFB: recorded floors joined at same-kind necks (research/tools/efb_parts)";
		Dictionary metadata;
		metadata["entry_support"] = support;
		metadata["generation"] = generation;
		metadata["max_objid"] = marker;
		metadata["dynamic_id_start"] = marker + 1000;
		metadata["spawn_footprint_mp"] = Array::make((int64_t)10240, (int64_t)20480);
		metadata["spawn_marker_id"] = marker;
		metadata["structural_wall_ids"] = structural;
		Dictionary source;
		source["role"] = py::str(role_name);
		source["room"] = start.room.duplicate(true);
		metadata["source"] = source;
		Dictionary room;
		room["creators"] = Dictionary();
		room["entries"] = entries;
		room["links"] = links;
		room["metadata"] = metadata;
		room["objects"] = objects;
		room["role"] = py::str(role_name);
		room["schema"] = "efb-native-room-v1";
		room["spawn"] = standing.duplicate();
		room["switches"] = Dictionary();
		room["variant"] = py::str("pieces-" + py::sha256_hex(fingerprint).substr(0, 16));
		room["world"] = world;
		return room;
	}
	std::string most;
	int64_t n = -1;
	for (const auto &kv : rejected) {
		if (kv.second > n) {
			most = kv.first;
			n = kv.second;
		}
	}
	*why = "no " + role_name + " floor in " + std::to_string(tries) + " walks (most: " + most + ")";
	return Dictionary();
}

} // namespace efb
} // namespace fullrun
