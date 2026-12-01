// The Elite Lab's mid encounter in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// localserver/maps/lab_mid/session.py LabMidLiveSession and controller.py
// LabMidController (eight shield blocks on damage+time gates, then the
// vulnerable body), over lab_mid's measured pack with the run room's objects
// bound as its templates (etl_run/encounters.py _bind_templates).

#include "fullrun_lab_encounters.h"

#include "fullrun_gen.h"

#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <optional>

#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace fullrun {
// fullrun_kernel.h: held still only while full_run_native_verify replays a
// worker's recording
extern bool wall_clock_frozen;
namespace lab {

namespace {

constexpr double PI = 3.141592653589793;
using gen::num;

Variant pget(const Dictionary &d, const char *k, const Variant &f = (int64_t)0) { return d.has(k) ? d[k] : f; }
double pnum(const Dictionary &d, const char *k, double f = 0) { return d.has(k) && py::truthy(d[k]) ? num(d[k]) : f; }
Dictionary sub(const Dictionary &d, const char *k) { return d.has(k) && d[k].get_type() == Variant::DICTIONARY ? (Dictionary)d[k] : Dictionary(); }
Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}
double round_to(double x, int digits) {
	char buffer[64];
	std::snprintf(buffer, sizeof buffer, "%.*f", digits, x);
	return std::strtod(buffer, nullptr);
}

// lab_mid/scene.normalize_props
Variant normalize_props(const Layouts &layouts, const String &type_name, const Variant &value) {
	if (value.get_type() != Variant::DICTIONARY) {
		return value;
	}
	Dictionary fields;
	Dictionary type_doc = layouts.types.get(type_name, Dictionary());
	Array rows = type_doc.get("fields", Array());
	for (int64_t i = 0; i < rows.size(); i++) {
		Dictionary f = rows[i];
		fields[f["name"]] = f;
	}
	Dictionary in = value, out;
	Array keys = in.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		String name = py::to_str(keys[i]);
		if (!fields.has(name) && fields.has(name + "_")) {
			name = name + "_";
		}
		Variant item = in[keys[i]];
		if (fields.has(name)) {
			Dictionary spec = fields[name];
			String child = spec.get("item", String());
			if (!child.is_empty()) {
				if (item.get_type() == Variant::DICTIONARY) {
					item = normalize_props(layouts, child, item);
				} else if (item.get_type() == Variant::ARRAY) {
					Array a = item, b;
					for (int64_t j = 0; j < a.size(); j++) {
						b.push_back(a[j].get_type() == Variant::DICTIONARY ? normalize_props(layouts, child, a[j]) : a[j]);
					}
					item = b;
				}
			}
		}
		out[name] = item;
	}
	return out;
}

// etl_motion.Terrain over a templates dict
struct Body {
	double x = 0, y = 0, w = 0, h = 0, vy = 0;
	bool grounded = false, blocked = false;
};
class Terrain {
public:
	struct S {
		int64_t oid;
		double x, y, w, h;
		int64_t kind;
	};
	std::vector<S> surfaces;
	explicit Terrain(const Dictionary &templates) {
		Array keys = templates.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary p = templates[keys[i]];
			Variant k = p.get("terraintype", Variant());
			int64_t kind = py::truthy(k) ? py::to_int(k) : 0;
			if (kind == 1 || kind == 2) {
				surfaces.push_back({ String(keys[i]).to_int(), num(pget(p, "xmp")), num(pget(p, "ymp")), num(pget(p, "wmp")), num(pget(p, "hmp")), kind });
			}
		}
	}
	Terrain() {}

	// The room's playable area (tl-mid session, 2026-11-29; USER-REPORTED
	// 2026-11-29: "the zombie enemies can get spawned outside of the map"):
	// the cells of an ARENA_CELL grid connected to the hall around (fx, fy),
	// where a cell is open unless a solid (terraintype 1) covers any of it.
	// The run rooms seal their outside with solid fill (etl_run's rooms:
	// metadata.wallBacking, lab.external and lab.transition), and the closed
	// false wall keeps the way on out of it, so the area is the fight's hall.
	// Left empty (everything fits, as before) when the hall is not sealed.
	static constexpr int64_t ARENA_CELL = 4096;
	int64_t arena_x0 = 0, arena_y0 = 0, arena_w = 0, arena_h = 0;
	std::vector<uint8_t> arena; // 1: in the playable area
	static int64_t cell_floor(double v) { return (int64_t)std::floor(v / (double)ARENA_CELL); }
	static int64_t cell_ceil(double v) { return (int64_t)std::ceil(v / (double)ARENA_CELL); }
	void seal(double fx, double fy) {
		arena.clear();
		bool any = false;
		int64_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;
		for (auto &s : surfaces) {
			if (s.kind != 1 || s.w <= 0 || s.h <= 0) {
				continue;
			}
			int64_t a = cell_floor(s.x), b = cell_floor(s.y), c = cell_ceil(s.x + s.w), d = cell_ceil(s.y + s.h);
			x0 = any ? std::min(x0, a) : a;
			y0 = any ? std::min(y0, b) : b;
			x1 = any ? std::max(x1, c) : c;
			y1 = any ? std::max(y1, d) : d;
			any = true;
		}
		if (!any) {
			return;
		}
		// one free cell around the terrain: reaching it means the hall leaks
		x0 -= 1;
		y0 -= 1;
		x1 += 1;
		y1 += 1;
		const int64_t w = x1 - x0, h = y1 - y0;
		if (w <= 0 || h <= 0 || w * h > 16 * 1024 * 1024) {
			return;
		}
		std::vector<uint8_t> grid((size_t)(w * h), 0); // 0 open, 1 solid, 2 reached
		for (auto &s : surfaces) {
			if (s.kind != 1 || s.w <= 0 || s.h <= 0) {
				continue;
			}
			for (int64_t cy = cell_floor(s.y); cy < cell_ceil(s.y + s.h); cy++) {
				for (int64_t cx = cell_floor(s.x); cx < cell_ceil(s.x + s.w); cx++) {
					grid[(size_t)((cy - y0) * w + (cx - x0))] = 1;
				}
			}
		}
		int64_t sx = cell_floor(fx) - x0, sy = cell_floor(fy) - y0;
		if (sx <= 0 || sy <= 0 || sx >= w - 1 || sy >= h - 1 || grid[(size_t)(sy * w + sx)] != 0) {
			return;
		}
		std::vector<int64_t> todo{ sy * w + sx };
		grid[(size_t)(sy * w + sx)] = 2;
		while (!todo.empty()) {
			int64_t at = todo.back();
			todo.pop_back();
			int64_t cx = at % w, cy = at / w;
			if (cx == 0 || cy == 0 || cx == w - 1 || cy == h - 1) {
				return; // not sealed
			}
			for (int64_t n : { at - 1, at + 1, at - w, at + w }) {
				if (grid[(size_t)n] == 0) {
					grid[(size_t)n] = 2;
					todo.push_back(n);
				}
			}
		}
		arena.assign(grid.size(), 0);
		for (size_t i = 0; i < grid.size(); i++) {
			arena[i] = grid[i] == 2 ? 1 : 0;
		}
		arena_x0 = x0;
		arena_y0 = y0;
		arena_w = w;
		arena_h = h;
	}
	bool sealed() const { return !arena.empty(); }
	// The box [x, x + w) x [y, y + h) lies in the playable area (always, when
	// the hall is not sealed).
	bool fits(double x, double y, double w, double h) const {
		if (arena.empty()) {
			return true;
		}
		for (int64_t cy = cell_floor(y); cy < cell_ceil(y + h); cy++) {
			for (int64_t cx = cell_floor(x); cx < cell_ceil(x + w); cx++) {
				int64_t gx = cx - arena_x0, gy = cy - arena_y0;
				if (gx < 0 || gy < 0 || gx >= arena_w || gy >= arena_h || !arena[(size_t)(gy * arena_w + gx)]) {
					return false;
				}
			}
		}
		return true;
	}
	// The nearest place to (x, y) where a w x h box fits, moving it at most
	// `reach_x` / `reach_y`: the box's edges on the grid's lines (the solids
	// are on them), or where it is. A box on a floor keeps its y (reach_y 0)
	// and must stay over that floor (on: [left, right)).
	std::optional<std::array<double, 2>> place(double x, double y, double w, double h, double reach_x, double reach_y,
			std::optional<std::pair<double, double>> on = std::nullopt) const {
		if (fits(x, y, w, h)) {
			return std::array<double, 2>{ x, y };
		}
		if (arena.empty()) {
			return std::nullopt;
		}
		auto lines = [](double v, double size, double reach) {
			std::vector<double> out{ v };
			for (int64_t k = cell_floor(v - reach) - 1; k <= cell_ceil(v + size + reach) + 1; k++) {
				for (double c : { (double)(k * ARENA_CELL), (double)(k * ARENA_CELL) - size }) {
					if (std::fabs(c - v) <= reach) {
						out.push_back(c);
					}
				}
			}
			return out;
		};
		std::optional<std::array<double, 2>> best;
		double best_d = 0;
		for (double cy : lines(y, h, reach_y)) {
			for (double cx : lines(x, w, reach_x)) {
				if (on && !(cx < on->second && cx + w > on->first)) {
					continue;
				}
				double d = std::hypot(cx - x, cy - y);
				if ((!best || d < best_d) && fits(cx, cy, w, h)) {
					best = std::array<double, 2>{ cx, cy };
					best_d = d;
				}
			}
		}
		return best;
	}
	std::optional<int64_t> support(double x, double y, double w, double h) const {
		for (auto &s : surfaces) {
			if (std::fabs(y + h - s.y) < 2 && x < s.x + s.w && x + w > s.x) {
				return s.oid;
			}
		}
		return std::nullopt;
	}
	void step(Body &b, double dt, double vx, double gravity, double terminal = 160000.) const {
		double x = b.x, y = b.y, w = b.w, h = b.h, oldvy = b.vy;
		if (b.grounded && !support(x, y, w, h)) {
			b.grounded = false;
		}
		bool grounded = b.grounded;
		double tx = x + vx * dt;
		bool blocked = false;
		for (auto &s : surfaces) {
			if (s.kind != 1 || y >= s.y + s.h || y + h <= s.y) {
				continue;
			}
			if (vx > 0 && x + w <= s.x && tx + w > s.x) {
				tx = s.x - w;
				blocked = true;
			} else if (vx < 0 && x >= s.x + s.w && tx < s.x + s.w) {
				tx = s.x + s.w;
				blocked = true;
			}
		}
		if (grounded && support(tx, y, w, h)) {
			b.x = tx;
			b.vy = 0.;
			b.grounded = true;
			b.blocked = blocked;
			return;
		}
		double accelerated = std::min(dt, std::max(0., (terminal - oldvy) / gravity));
		double ty = y + oldvy * accelerated + .5 * gravity * accelerated * accelerated + terminal * (dt - accelerated);
		double vy = std::min(terminal, oldvy + gravity * dt);
		std::optional<std::pair<int64_t, double>> floor;
		std::optional<double> ceil;
		for (auto &s : surfaces) {
			if (ty + h >= s.y && y + h <= s.y + 1 && ty > y) {
				double f = std::max(0., std::min(1., (s.y - y - h) / (ty - y)));
				double cx = x + (tx - x) * f;
				if (cx < s.x + s.w && cx + w > s.x && (!floor || s.y < floor->second)) {
					floor = std::make_pair(s.oid, s.y);
				}
			}
			if (s.kind == 1 && ty < s.y + s.h && s.y + s.h <= y && ty < y) {
				double f = std::max(0., std::min(1., (s.y + s.h - y) / (ty - y)));
				double cx = x + (tx - x) * f;
				if (cx < s.x + s.w && cx + w > s.x && (!ceil || s.y + s.h > *ceil)) {
					ceil = s.y + s.h;
				}
			}
		}
		if (floor) {
			ty = floor->second - h;
			vy = 0.;
		} else if (ceil) {
			ty = *ceil;
			vy = 0.;
		}
		b.x = tx;
		b.y = ty;
		b.vy = vy;
		b.grounded = floor.has_value();
		b.blocked = blocked;
	}
};

// etl_motion.NativeMotion
struct NativeMotion {
	std::array<double, 2> origin{ 0, 0 };
	double started = 0.;
	Dictionary move;
	void set(const Dictionary &m, double now) {
		origin = position(now);
		started = now;
		move = m;
	}
	std::array<double, 2> position(double now) const {
		double age = std::max(0., now - started);
		Dictionary ellipse = sub(move, "elliptical");
		if (!ellipse.is_empty()) {
			double angle = pnum(ellipse, "angle") * (PI / 180.0) + 2 * PI * age / (num(ellipse["period"]) / 1000.);
			double radius = pnum(ellipse, "radiusamp");
			return { num(ellipse["xmp"]) + radius * std::cos(angle), num(ellipse["ymp"]) + radius * std::sin(angle) };
		}
		Array points;
		Variant pv = sub(move, "waypoint").get("points", Variant());
		if (pv.get_type() == Variant::ARRAY) {
			points = pv;
		} else if (py::truthy(move.get("to", Variant()))) {
			points.push_back(move["to"]);
		}
		std::array<double, 2> o = origin;
		for (int64_t i = 0; i < points.size(); i++) {
			Dictionary p = points[i];
			std::array<double, 2> target{ p.has("xmp") ? num(p["xmp"]) : o[0], p.has("ymp") ? num(p["ymp"]) : o[1] };
			double duration = num(pget(p, "dt")) / 1000.;
			if (duration > 0 && age < duration) {
				double f = age / duration;
				return { o[0] + (target[0] - o[0]) * f, o[1] + (target[1] - o[1]) * f };
			}
			o = target;
			age -= duration;
		}
		return o;
	}
};

// lab_mid/scene.LabMidPack with the run room's objects bound
struct Pack {
	Dictionary scene, mechanics, templates, dynamic_templates, motion, timegates, zombie_motion;
	int64_t boss_objid() const { return py::to_int(((Dictionary)scene["boss"])["objid"]); }
	std::vector<int64_t> block_ids() const {
		std::vector<int64_t> out;
		Array blocks = scene["blocks"];
		for (int64_t i = 0; i < blocks.size(); i++) {
			out.push_back(py::to_int(((Dictionary)blocks[i])["objid"]));
		}
		return out;
	}
	Dictionary template_of(int64_t objid) const { return templates.has(String::num_int64(objid)) ? ((Dictionary)templates[String::num_int64(objid)]).duplicate(false) : Dictionary(); }
	Array object_ids(const String &vid) const {
		Dictionary inv = scene.get("inventory", Dictionary());
		return inv.has(vid) ? (Array)inv[vid] : Array();
	}
	Dictionary wire_props(const Layouts &layouts, const String &vid) const {
		Dictionary props = dynamic_templates.has(vid) ? ((Dictionary)dynamic_templates[vid]).duplicate(false) : Dictionary();
		if (props.is_empty()) {
			Array keys = templates.keys();
			for (int64_t i = 0; i < keys.size(); i++) {
				Dictionary p = templates[keys[i]];
				if (p.get("vid", Variant()) == Variant(vid)) {
					props = p.duplicate(false);
					break;
				}
			}
		}
		props.erase("move");
		props.erase("move_");
		return normalize_props(layouts, "Properties", props);
	}
};

// lab_mid/controller.py LabMidController
class Controller {
public:
	Controller(const Pack &p_pack, PyRandom *p_rng) : pack(p_pack), rng(p_rng) {
		Dictionary rule = pack.mechanics;
		Dictionary seed_rule = sub(rule, "seeds");
		Dictionary gates = sub(pack.timegates, "rules");
		Dictionary death_rule = sub(gates, "block_death"), cycle = sub(gates, "attack_cycle");
		check_period = pnum(death_rule, "time_gate_s", num(((Dictionary)rule["blocks"])["check_period_s"]));
		first_gate = pnum(death_rule, "first_gate_s", check_period);
		seed_damage = pnum(seed_rule, "damage_per_spawn", 200);
		death_seed_min = (int64_t)pnum(seed_rule, "death_seed_min", 5);
		death_seed_max = (int64_t)pnum(seed_rule, "death_seed_max", 10);
		Dictionary boss_rule = sub(rule, "boss");
		boss_body_hp = pnum(boss_rule, "body_hitpoints", pnum(boss_rule, "hitpoints", 1));
		boss_phase2_fraction = pnum(boss_rule, "phase2_damage_fraction", 0.75);
		Variant anim = boss_rule.get("phase2_anim", Variant());
		boss_phase2_anim = py::truthy(anim) ? (Array)anim : Array();
		if (boss_phase2_anim.is_empty()) {
			boss_phase2_anim.push_back((int64_t)2);
			boss_phase2_anim.push_back((int64_t)4224);
		}
		bullet_period = num(((Dictionary)rule["bullets"])["volley_period_s"]);
		segment_period = pnum(cycle, "period_s", 10.3);
		segment_pause = pnum(cycle, "pause_s", 1.63);
		segment_resume = pnum(cycle, "resume_delay_s", 1.39);
		next_death_at = first_gate;
		next_segment = bullet_first + segment_period - segment_pause;
		boss_hp = boss_body_hp;
		boss_max_hp = boss_hp;
		next_bullet = bullet_first;
		Array blocks = pack.scene["blocks"];
		for (int64_t i = 0; i < blocks.size(); i++) {
			Dictionary row = blocks[i];
			Block b;
			b.objid = py::to_int(row["objid"]);
			b.hp = pnum(row, "hitpoints", 9000);
			b.x = (int64_t)pnum(row, "xmp");
			b.y = (int64_t)pnum(row, "ymp");
			b.w = (int64_t)pnum(row, "wmp");
			b.h = (int64_t)pnum(row, "hmp");
			this->blocks.set(b.objid, b);
		}
	}
	struct Block {
		int64_t objid = 0;
		double hp = 0;
		bool pending = false, alive = true;
		double pending_at = 0;
		int64_t x = 0, y = 0, w = 0, h = 0;
		double seed_acc = 0.;
	};
	const Pack &pack;
	PyRandom *rng;
	double check_period, first_gate, seed_damage;
	int64_t death_seed_min, death_seed_max;
	double boss_body_hp, boss_phase2_fraction;
	Array boss_phase2_anim;
	double bullet_period, bullet_first = 3.0, segment_period, segment_pause, segment_resume;
	double time = 0.;
	Array events;
	std::string state = "blocks";
	OrderedMap<int64_t, Block> blocks;
	double next_death_at, next_segment;
	int64_t pattern_size = 2;
	bool vulnerable = false;
	double boss_hp, boss_max_hp, boss_damage = 0.;
	int64_t boss_phase = 1;
	bool death_emitted = false;
	double next_bullet;
	int64_t seq = 0, delivered = 0;

	int64_t alive_count() const {
		int64_t n = 0;
		for (int64_t oid : blocks.order) {
			n += blocks.find(oid)->alive ? 1 : 0;
		}
		return n;
	}
	std::vector<int64_t> pending_blocks() const {
		std::vector<int64_t> out;
		for (int64_t oid : blocks.order) {
			const Block &b = *blocks.find(oid);
			if (b.alive && b.pending) {
				out.push_back(oid);
			}
		}
		std::sort(out.begin(), out.end());
		return out;
	}
	void add_damage(double value, int64_t objid) {
		if (state == "done" || value <= 0) {
			return;
		}
		Block *block = blocks.find(objid);
		if (block != nullptr && block->alive) {
			block->hp -= value;
			if (block->hp <= 0 && !block->pending) {
				block->pending = true;
				block->pending_at = time;
			}
			block->seed_acc += value;
			int64_t spawn = (int64_t)std::floor(block->seed_acc / seed_damage);
			if (spawn > 0) {
				block->seed_acc -= (double)spawn * seed_damage;
				emit_seeds(*block, spawn, "damage");
			}
			return;
		}
		if (objid == pack.boss_objid() && state == "vulnerable") {
			boss_hp -= value;
			boss_damage += value;
			if (boss_hp <= 0 && !death_emitted) {
				death_emitted = true;
				state = "death";
				events.push_back(dict({ { "kind", "death" }, { "at", round_to(time, 3) } }));
			}
		}
	}
	void emit_seeds(const Block &block, int64_t count, const char *source) {
		if (count <= 0) {
			return;
		}
		seq += 1;
		events.push_back(dict({ { "kind", "seed_spawn" }, { "at", round_to(time, 3) }, { "objid", block.objid }, { "count", count },
				{ "x", block.x + py::floordiv(block.w, (int64_t)2) }, { "y", block.y + py::floordiv(block.h, (int64_t)2) }, { "source", source } }));
	}
	void kill_block(Block &block) {
		block.alive = false;
		block.pending = false;
		int64_t burst = rng->randint(death_seed_min, death_seed_max);
		events.push_back(dict({ { "kind", "block_destroy" }, { "at", round_to(time, 3) }, { "objid", block.objid }, { "hp", (int64_t)0 }, { "reason", "HITPOINTS" },
				{ "binding", "damage+time" }, { "death_seed_count", burst } }));
		emit_seeds(block, burst, "death");
	}
	int64_t pattern_for(int64_t alive) {
		Dictionary bullets = pack.mechanics["bullets"];
		if (state == "vulnerable") {
			return (int64_t)pnum(bullets, "volley_size_vulnerable", 2);
		}
		if (1 <= alive && alive <= 2) {
			return (int64_t)pnum(bullets, "volley_size_le_two_blocks", 5);
		}
		return (int64_t)pnum(bullets, "volley_size_many_blocks", 2);
	}
	void enter_segment() {
		pattern_size = pattern_for(alive_count());
		events.push_back(dict({ { "kind", "boss_segment" }, { "at", round_to(time, 3) }, { "alive", alive_count() }, { "pattern", pattern_size },
				{ "resume_s", round_to(segment_resume, 3) } }));
		if (state == "blocks" && alive_count() == 0) {
			vulnerable = true;
			state = "vulnerable";
			events.push_back(dict({ { "kind", "boss_vulnerable" }, { "at", round_to(time, 3) }, { "boss", pack.boss_objid() } }));
		} else if (state == "vulnerable" && boss_phase == 1 && boss_damage >= boss_max_hp * boss_phase2_fraction) {
			boss_phase = 2;
			events.push_back(dict({ { "kind", "boss_phase" }, { "at", round_to(time, 3) }, { "phase", (int64_t)2 }, { "anim", boss_phase2_anim.duplicate() },
					{ "damage", round_to(boss_damage, 1) } }));
		}
	}
	void fire_volley() {
		int64_t count = pattern_size;
		events.push_back(dict({ { "kind", "volley" }, { "at", round_to(time, 3) }, { "count", count }, { "pattern", count >= 5 ? "dense" : "pair" },
				{ "damage", py::to_int(((Dictionary)pack.mechanics["bullets"])["damage"]) } }));
	}
	Array step(double dt) {
		double end = time + dt;
		if (state == "done") {
			time = end;
			return Array();
		}
		while (state == "blocks" || state == "vulnerable") {
			std::vector<int64_t> pending = state == "blocks" ? pending_blocks() : std::vector<int64_t>();
			std::optional<double> kill_at;
			if (!pending.empty()) {
				kill_at = std::max(next_death_at, time);
			}
			std::optional<double> when;
			for (std::optional<double> c : { kill_at, std::optional<double>(next_segment), std::optional<double>(next_bullet) }) {
				if (c && (!when || *c < *when)) {
					when = c;
				}
			}
			if (!when || *when > end + 1e-9) {
				break;
			}
			time = *when;
			if (kill_at && *when + 1e-9 >= *kill_at && !pending_blocks().empty()) {
				kill_block(*blocks.find(pending_blocks()[0]));
				next_death_at = *when + check_period;
				continue;
			}
			if (*when + 1e-9 >= next_segment) {
				enter_segment();
				next_segment += segment_period;
				next_bullet = std::max(next_bullet, *when + segment_resume);
				continue;
			}
			if (*when + 1e-9 >= next_bullet) {
				fire_volley();
				next_bullet += bullet_period;
				continue;
			}
			break;
		}
		time = end;
		Array out;
		for (int64_t i = delivered; i < events.size(); i++) {
			out.push_back(events[i]);
		}
		delivered = events.size();
		return out;
	}
	Dictionary status() const {
		Dictionary b;
		for (int64_t oid : blocks.order) {
			const Block &r = *blocks.find(oid);
			b[String::num_int64(oid)] = dict({ { "hp", round_to(r.hp, 1) }, { "alive", r.alive }, { "pending", r.pending } });
		}
		return dict({ { "map", "lab_mid" }, { "time", round_to(time, 3) }, { "state", py::str(state) }, { "alive_blocks", alive_count() },
				{ "pending_blocks", (int64_t)pending_blocks().size() }, { "blocks", b }, { "boss_hp", round_to(boss_hp, 1) }, { "boss_damage", round_to(boss_damage, 1) },
				{ "boss_phase", boss_phase }, { "vulnerable", vulnerable }, { "next_death_s", round_to(std::max(0.0, next_death_at - time), 3) },
				{ "next_segment_s", round_to(std::max(0.0, next_segment - time), 3) }, { "pattern_size", pattern_size }, { "events", (int64_t)events.size() } });
	}
};

const double SEED_HMP = 8192, ZOMBIE_WMP = 16384, ZOMBIE_HMP = 24576, ZOMBIE_AGGRO_MP = 307200.0, ZOMBIE_AGGRO_VERTICAL_MP = 256000.0,
			 ZOMBIE_HOP_MIN_ABOVE_MP = 25600, ZOMBIE_HOP_MAX_DX_MP = 307200, ZOMBIE_HOP_BELOW_MIN_DX_MP = 204800.0, ZOMBIE_CONTACT_RANGE = 40 * 256,
			 ZOMBIE_RAM_VGAP_MP = 64 * 256, ZOMBIE_DROP_NUDGE_MP = 4.0, ZOMBIE_PACE_MP = 280 * 256, ZOMBIE_LIFETIME = 1800.0, ZOMBIE_STAND_S = 0.3,
			 ZOMBIE_FALL_STAND_S = 0.08, ZOMBIE_LAND_STEP_MP = 20 * 256, ZOMBIE_HOP_LAUNCH_MP_S = 198000.0, ZOMBIE_HOP_GRAVITY_MP_S2 = 352000.0,
			 SEED_DEATH_JITTER_MP = 8192, BULLET_MOVE_STEP = 0.05, DEATH_END_EXTRA = 2.0, GONE_AFTER_DONE_S = 0.15, ZOMBIE_REFERENCE_HZ = 20.0,
			 ZOMBIE_TERMINAL_MP_S = 160000.0, // etl_motion.Terrain.step's terminal speed
			 // INFERRED: how long a zombie turned back from a wall keeps going
			 // before it faces a player behind that wall again. Without it, a
			 // chaser at a wall turned back and forth every step (a MOVE and a
			 // FACING each time); MEASURED retail zombies change FACING 0.37
			 // times a second (research/docs/LAB_MID_ZOMBIE_LOAD_2026-11-22.md).
			 ZOMBIE_TURN_HOLD_S = 0.6;
const int64_t ZOMBIE_STAND_POSE = 4, POSE_WALK = 5, POSE_AIR = 3, POSE_FALL = 1;
// No cap on the zombies (USER-REQUESTED 2026-11-22: "make the ETL/TL mid
// zombie cap unlimited without crashing"). The 300 here from 2026-11-12 (a
// crash loop: "I went in etl and started spawning a bunch of mobs") is
// replaced by a per-client budget where the crash was, the original client's
// state reply: each client is published only the zombies nearest it that fit
// (StarBreakServer publish_world, native/src/zombie_interest.h). MEASURED
// (ETL recordings, research/docs/ETL_MID_POPULATION_2026-11-12.md): retail has
// no cap either (294 zombies alive with one player, 974 with 27), and its
// server never asks for the state reply, so its clients never wrote one.
// research/docs/LAB_MID_ZOMBIE_LOAD_2026-11-22.md has the measurements.

struct Seed {
	double x, y, vx, vy, age;
	bool death;
};
// The law a zombie's client runs (WorldObject::addTime, DECOMPILED; its port
// is game/scripts/world/world_object.gd _vel_move / _linear_move). The kernel
// moves the zombie by the same law, so the server sends one MOVE when the law
// changes instead of a move-to every step.
//   WALK  vel {xvel}: x += (xvel >> 8) * ms, so a whole number of mp/ms.
//   AIR   vel {xvel, yvel, yaccel, minyvel, maxyvel}: y follows the speed,
//         which steps by yaccel each ms up to maxyvel (a parabola, then the
//         terminal speed).
//   TO    to {xmp, ymp, dt}: a straight line that ends inside one step (a
//         landing, a wall), so the client never draws past a floor; the
//         client clears it at its end.
enum class ZLaw { NONE, WALK, AIR, TO };
struct Zombie {
	double hp = 400, x = 0, y = 0, w = ZOMBIE_WMP, h = ZOMBIE_HMP, vy = 0, vx = 0;
	bool grounded = true;
	std::optional<std::string> air_kind;
	double hop_from_y = 0, walk_time = 0;
	int64_t pose = ZOMBIE_STAND_POSE, facing = 1;
	double stand_left = ZOMBIE_STAND_S, born = 0, expire = 0, next_move = 0;
	bool has_hop_cool = false;
	double hop_cool = 0;
	// the running law: from (law_x, law_y) at room time law_at
	ZLaw law = ZLaw::NONE;
	double law_at = 0, law_x = 0, law_y = 0;
	int64_t law_q = 0, law_yvel = 0; // mp/ms; AIR's starting speed in law units (mp/ms * 256)
	// TO: a path of (x, y, room time) points, run straight from one to the
	// next (a `to`, or a `waypoint` list): a landing along the hop's own
	// curve, or a walk into a wall
	std::vector<std::array<double, 3>> path;
	double to_x = 0, to_y = 0, to_end = 0; // where and when the path ends
	// the path ends on a floor: the landing is booked as it ends
	bool landing_path = false;
	// stopped against a wall in the last step, on this side (-1, 1): the AI
	// hops it or turns if it still walks that way
	int64_t blocked = 0;
	// turned back from a wall: keeps that way until then (ZOMBIE_TURN_HOLD_S)
	double turn_hold = 0;
};
struct Bullet {
	double x, y, vx, vy, born, next_move;
};

// lab_mid/session.py LabMidLiveSession
class Session : public Encounter {
public:
	Transport *server;
	Bridge *bridge;
	std::shared_ptr<Layouts> layouts;
	DeltaBatch batch;
	Pack pack;
	PyRandom rng;
	std::unique_ptr<SupplyDrops> supplies;
	std::deque<Dictionary> pending_loot;
	std::string phase = "waiting";
	double phase_time = 0., room_time = 0.;
	const PlayerState *player = nullptr;
	std::unique_ptr<Controller> controller;
	std::array<double, 2> boss_pos{ 0, 0 };
	Dictionary boss_template;
	NativeMotion boss_motion;
	std::string boss_phase = "patrol";
	bool has_patrol_move = false;
	double patrol_ends = 0.;
	std::optional<double> patrol_next_at;
	double patrol_hover = 12.9;
	std::optional<std::string> dance_state;
	double dance_due = 0.;
	std::optional<std::pair<int64_t, int64_t>> dance_pending;
	std::optional<std::string> dance_mode;
	double dance_hold = 0.;
	bool boss_phase2 = false;
	int64_t pair_index = 0, dense_index = 0;
	Terrain terrain;
	OrderedMap<int64_t, Dictionary> blocks;
	OrderedMap<int64_t, Seed> seeds;
	OrderedMap<int64_t, Zombie> zombies;
	OrderedMap<int64_t, Bullet> bullets;
	double death_time = 0.;
	int64_t death_bursts = 0;
	// The game's own run (Pack::game). It once capped the seeds; kept for
	// mid_session's callers.
	bool live_population = false;
	bool loot_done = false, door_open = false;
	// The run's snapshot holds at most WorldSnapshot's 16,000 objects
	// (fullrun_snapshot.h max_objects); one more fails the room
	// (STANDALONE_RUN_ROOM_ERROR SnapshotObjectLimit) and it stops. MEASURED
	// 2026-11-30: the admin /kill in the mid reached it (every strike on the
	// blocks seeds zombies, and a zombie lives 30 minutes); the stress spawn
	// held 15,109. Asked (main session, 2026-11-30): a long fight must never
	// reach it. In the game's runs a new zombie or seed first retires the
	// oldest zombie (LIFETIME, as its own expiry does) while the room's objects
	// are at LIVE_OBJECT_BUDGET; the rest of the snapshot's room is left for
	// the boss's bursts, the bullets and the players. Retail never despawns a
	// zombie, but its rooms held at most 974 (LAB_MID_ZOMBIE_LOAD_2026-11-22).
	static constexpr int64_t LIVE_OBJECT_BUDGET = 14000;
	int64_t static_objects = 0; // the recipe's (terrain, doors, blocks, boss)
	int64_t retired_for_room = 0;
	bool make_room() {
		if (!live_population) {
			return true;
		}
		while (static_objects + (int64_t)(zombies.size() + seeds.size() + bullets.size()) >= LIVE_OBJECT_BUDGET) {
			if (zombies.order.empty()) {
				return false;
			}
			int64_t oldest = zombies.order.front();
			batch.destroy(oldest, 1, "LIFETIME");
			zombies.pop(oldest);
			retired_for_room += 1;
		}
		return true;
	}
	double total_block_damage = 0., total_boss_damage = 0.;
	int64_t next_objid = 9000;
	double wire_time_ms = 0.;
	int64_t sent_time_ms = 0, frames = 0;
	// death flight
	std::array<int64_t, 2> exit_from{ 0, 0 }, exit_to{ 0, 0 };
	double death_duration = 0, death_wave_period = 0.5, loot_delay = 0;
	int64_t death_wave_bursts = 4, death_waves = 1, death_wave_index = 0, death_total = 0;

	Session(Transport *p_server, Bridge *p_bridge, Archive &archive, const Dictionary &recipe, int64_t seed) :
			server(p_server), bridge(p_bridge), layouts(p_server->layouts), batch(p_server->layouts, 1), rng(seed) {
		const std::string root = "maps/lab_mid/";
		pack.scene = py::deepcopy(archive.json(root + "scene.json"));
		pack.mechanics = archive.json(root + "mechanics.json");
		pack.dynamic_templates = archive.json(root + "dynamic-templates.json");
		pack.motion = archive.json(root + "rules/motion.json");
		pack.timegates = archive.has(root + "rules/time-gates.json") ? (Dictionary)archive.json(root + "rules/time-gates.json") : Dictionary();
		pack.zombie_motion = archive.has(root + "rules/zombie-motion.json") ? (Dictionary)archive.json(root + "rules/zombie-motion.json") : Dictionary();
		// etl_run/encounters._bind_templates
		Dictionary objects = py::deepcopy(recipe["objects"]);
		Array keys = objects.keys();
		Dictionary inventory;
		for (int64_t i = 0; i < keys.size(); i++) {
			Dictionary props = objects[keys[i]];
			pack.templates[py::to_str(keys[i])] = props;
			Variant vid = props.get("vid", "");
			if (!inventory.has(vid)) {
				inventory[vid] = Array();
			}
			((Array)inventory[vid]).push_back(keys[i]);
		}
		pack.scene["inventory"] = inventory;
		supplies = std::make_unique<SupplyDrops>(server, &error, "lab_mid", PyRandom(seed ^ 0x4D4944));
		// prepare()
		boss_template = pack.template_of(pack.boss_objid());
		boss_pos = { pnum(boss_template, "xmp"), pnum(boss_template, "ymp") };
		boss_motion.origin = boss_pos;
		terrain = Terrain(pack.templates);
		// the hall: the boss starts in it
		terrain.seal(boss_pos[0] + pnum(boss_template, "wmp") / 2, boss_pos[1] + pnum(boss_template, "hmp") / 2);
		Array b = pack.scene["blocks"];
		for (int64_t i = 0; i < b.size(); i++) {
			Dictionary row = ((Dictionary)b[i]).duplicate(false);
			blocks.set(py::to_int(row["objid"]), row);
		}
	}
	std::string error;

	DeltaBatch *delta_batch() override { return &batch; }
	void set_bridge(Bridge *p) override { bridge = p; }
	bool done() const override { return phase == "done"; }

	String sound_name(const char *key, const char *fallback) {
		Dictionary table = sub(pack.mechanics, "sounds");
		Variant v = table.get(key, Variant());
		return py::truthy(v) ? py::to_str(v) : String(fallback);
	}

	int64_t alloc() {
		next_objid += 1;
		while (pack.templates.has(String::num_int64(next_objid))) {
			next_objid += 1;
		}
		return next_objid;
	}

	std::array<double, 2> boss_center() {
		return { boss_pos[0] + (double)(int64_t)(pnum(boss_template, "wmp") / 2), boss_pos[1] + (double)(int64_t)(pnum(boss_template, "hmp") / 2) };
	}
	Dictionary boss_rule() { return sub(pack.mechanics, "boss_motion"); }
	double boss_speed() {
		Dictionary rule = sub(boss_rule(), "patrol");
		int64_t dead = (int64_t)pack.block_ids().size();
		if (controller) {
			dead -= controller->alive_count();
		}
		int64_t level = std::max((int64_t)0, dead - 1);
		level = std::min(level, (int64_t)pnum(rule, "speed_level_max", 7));
		return pnum(rule, "speed_base_mp_s", 54690) + (double)level * pnum(rule, "speed_step_mp_s", 5860);
	}
	static int64_t leg_dt(double x0, double y0, double x1, double y1, double speed) {
		if (speed <= 0) {
			return 1;
		}
		return std::max((int64_t)1, py::round(py::hypot(x1 - x0, y1 - y0) / speed * 1000.0));
	}
	template <typename T>
	Variant choice(const Variant &list, const T &fallback) {
		Array a = py::truthy(list) ? (Array)list : Array();
		if (a.is_empty()) {
			a.push_back(fallback);
		}
		return a[rng.choice_index(a.size())];
	}

	void apply_boss_move(const Dictionary &move) {
		batch.modify(pack.boss_objid(), "MOVE", Variant(), Variant(), Variant(), "Properties_Move", move);
		boss_motion.set(move, room_time);
	}

	struct PatrolMove {
		Dictionary move;
		double duration, hover;
	};
	PatrolMove next_patrol_move() {
		Dictionary rule = sub(boss_rule(), "patrol");
		Array fallback_band;
		for (int64_t v : { -122880, 0, 122880 }) {
			fallback_band.push_back(v);
		}
		Array band = choice(rule.get("bands_mp", Variant()), fallback_band);
		int64_t ymin = py::to_int(band[0]), ymid = py::to_int(band[1]), ymax = py::to_int(band[2]);
		int64_t left = (int64_t)pnum(rule, "x_left_mp", 81920), mid = (int64_t)pnum(rule, "x_mid_mp", 311296), right = (int64_t)pnum(rule, "x_right_mp", 540672);
		double speed = boss_speed();
		int64_t x0 = (int64_t)boss_pos[0], y0 = (int64_t)boss_pos[1];
		Array points;
		points.push_back(dict({ { "dt", leg_dt(x0, y0, mid, ymin, speed) }, { "xmp", mid }, { "ymp", ymin } }));
		std::vector<std::pair<int64_t, int64_t>> tour;
		if (rng.random() < 0.5) {
			tour = { { right, ymin }, { right, ymid }, { right, ymax }, { mid, ymax }, { left, ymax }, { left, ymid }, { left, ymin }, { mid, ymin } };
		} else {
			tour = { { left, ymin }, { left, ymid }, { left, ymax }, { mid, ymax }, { right, ymax }, { right, ymid }, { right, ymin }, { mid, ymin } };
		}
		int64_t px = mid, py_ = ymin;
		for (auto &[tx, ty] : tour) {
			points.push_back(dict({ { "dt", leg_dt(px, py_, tx, ty, speed) }, { "xmp", tx }, { "ymp", ty } }));
			px = tx;
			py_ = ty;
		}
		Array rest_fallback;
		rest_fallback.push_back((int64_t)303104);
		rest_fallback.push_back((int64_t)-73728);
		Array rest = choice(rule.get("rest_points_mp", Variant()), rest_fallback);
		points.push_back(dict({ { "dt", leg_dt(px, py_, py::to_int(rest[0]), py::to_int(rest[1]), speed) }, { "xmp", py::to_int(rest[0]) }, { "ymp", py::to_int(rest[1]) } }));
		int64_t total = 0;
		for (int64_t i = 0; i < points.size(); i++) {
			total += py::to_int(((Dictionary)points[i])["dt"]);
		}
		double hover = num(choice(rule.get("hover_gaps_s", Variant()), 12.9));
		return { dict({ { "waypoint", dict({ { "points", points } }) } }), (double)total / 1000.0, hover };
	}

	double body_damage_fraction() { return controller ? std::max(0.0, controller->boss_damage / std::max(1.0, controller->boss_body_hp)) : 0.0; }
	std::string body_movement_mode() {
		Dictionary rule = sub(boss_rule(), "dance");
		double f = body_damage_fraction();
		if (f >= num(rule.get("orbit_damage_fraction", 0.7))) {
			return "orbit";
		}
		if (f >= num(rule.get("rapid_damage_fraction", 0.5))) {
			return "rush";
		}
		return "wander";
	}
	std::pair<int64_t, int64_t> next_dance_radius() {
		Dictionary rule = sub(boss_rule(), "dance");
		Dictionary sample = choice(rule.get("orbit_samples", Variant()), dict({ { "radiusamp", (int64_t)103168 }, { "period", (int64_t)5251 } }));
		return { py::to_int(sample["radiusamp"]), py::to_int(sample["period"]) };
	}
	void dance_begin_move() {
		std::string mode = body_movement_mode();
		if (!dance_mode || *dance_mode != mode) {
			dance_mode = mode;
		}
		if (mode == "orbit") {
			dance_dash();
		} else {
			dance_wander(mode);
		}
	}
	void dance_wander(const std::string &mode) {
		Dictionary rule = sub(boss_rule(), "dance");
		Variant wb = rule.get("wander_bounds_mp", Variant());
		Array bounds = py::truthy(wb) ? (Array)wb : Array();
		int64_t left = bounds.size() ? py::to_int(bounds[0]) : 81920, top = bounds.size() ? py::to_int(bounds[1]) : -122880,
				right = bounds.size() ? py::to_int(bounds[2]) : 540672, bottom = bounds.size() ? py::to_int(bounds[3]) : 122880;
		int64_t grid = std::max((int64_t)1, py::to_int(rule.get("wander_grid_mp", (int64_t)256)));
		int64_t tx = rng.randrange(py::floordiv(left, grid), py::floordiv(right, grid) + 1) * grid;
		int64_t ty = rng.randrange(py::floordiv(top, grid), py::floordiv(bottom, grid) + 1) * grid;
		double speed = pnum(rule, "dash_speed_mp_s", 105470);
		if (body_damage_fraction() < num(rule.get("speed_damage_fraction", 0.25))) {
			speed = pnum(rule, "first_dash_speed_mp_s", 95730);
		}
		auto p = boss_motion.position(room_time);
		int64_t duration = leg_dt(p[0], p[1], (double)tx, (double)ty, speed);
		const char *hold_key = mode == "rush" ? "short_hold_s" : "long_hold_s";
		dance_hold = num(choice(rule.get(hold_key, Variant()), mode == "rush" ? 1.4 : 4.6));
		dance_pending.reset();
		apply_boss_move(dict({ { "to", dict({ { "xmp", tx }, { "ymp", ty }, { "dt", duration } }) } }));
		dance_state = "wander_dash";
		dance_due = room_time + (double)duration / 1000.0;
	}
	void enter_dance() {
		boss_phase = "post";
		dance_state = "idle";
		dance_due = room_time + num(sub(boss_rule(), "dance").get("entry_delay_s", 1.08));
		dance_pending.reset();
		dance_mode.reset();
		dance_hold = 0.0;
	}
	void dance_dash() {
		Dictionary rule = sub(boss_rule(), "dance");
		Variant cv = rule.get("center_mp", Variant());
		Array center = py::truthy(cv) ? (Array)cv : Array();
		int64_t cx = center.size() ? py::to_int(center[0]) : 319488, cy = center.size() ? py::to_int(center[1]) : 73728;
		auto rp = next_dance_radius();
		int64_t tx = cx, ty = cy - rp.first;
		double speed = pnum(rule, "dash_speed_mp_s", 105470);
		auto p = boss_motion.position(room_time);
		int64_t dt = leg_dt(p[0], p[1], (double)tx, (double)ty, speed);
		apply_boss_move(dict({ { "to", dict({ { "xmp", tx }, { "ymp", ty }, { "dt", dt } }) } }));
		dance_state = "dash";
		dance_due = room_time + (double)dt / 1000.0;
		dance_pending = rp;
	}
	void dance_ellipse() {
		Dictionary rule = sub(boss_rule(), "dance");
		Variant cv = rule.get("center_mp", Variant());
		Array center = py::truthy(cv) ? (Array)cv : Array();
		int64_t cx = center.size() ? py::to_int(center[0]) : 319488, cy = center.size() ? py::to_int(center[1]) : 73728;
		auto rp = dance_pending ? *dance_pending : next_dance_radius();
		apply_boss_move(dict({ { "elliptical", dict({ { "xmp", cx }, { "ymp", cy }, { "radiusamp", rp.first }, { "angle", pnum(rule, "angle_deg", 270) },
															   { "period", rp.second } }) } }));
		dance_state = "ellipse";
		dance_due = room_time + std::max(0.05, (double)rp.second / 1000.0);
		dance_pending.reset();
	}

	void step_boss_script(double dt) {
		double now = room_time;
		if (boss_phase == "patrol") {
			if (!patrol_next_at) {
				patrol_next_at = now;
			}
			if (has_patrol_move) {
				if (now + 1e-9 >= patrol_ends) {
					has_patrol_move = false;
					patrol_next_at = now + (patrol_hover ? patrol_hover : 12.9);
				}
			} else if (controller && controller->vulnerable) {
				enter_dance();
			} else if (now + 1e-9 >= *patrol_next_at) {
				PatrolMove m = next_patrol_move();
				apply_boss_move(m.move);
				has_patrol_move = true;
				patrol_ends = now + m.duration;
				patrol_hover = m.hover;
			}
		}
		if (boss_phase == "post") {
			for (int guard = 0; guard < 4; guard++) {
				if (now + 1e-9 < dance_due) {
					break;
				}
				std::string s = dance_state ? *dance_state : "idle";
				Dictionary rule = sub(boss_rule(), "dance");
				if (s == "idle") {
					dance_begin_move();
				} else if (s == "wander_dash") {
					dance_state = "wander_hold";
					dance_due += dance_hold;
				} else if (s == "wander_hold") {
					dance_begin_move();
				} else if (s == "dash") {
					dance_state = "orbit_start";
					dance_due += num(choice(rule.get("orbit_start_gaps_s", Variant()), 0.1));
				} else if (s == "orbit_start") {
					dance_ellipse();
				} else if (s == "ellipse") {
					dance_state = "orbit_end";
					dance_due += num(choice(rule.get("orbit_end_gaps_s", Variant()), 0.05));
				} else if (s == "orbit_end") {
					dance_begin_move();
				} else {
					break;
				}
			}
		}
		auto p = boss_motion.position(now);
		boss_pos = { (double)(int64_t)p[0], (double)(int64_t)p[1] };
	}

	void destroy_block(const Dictionary &event) {
		int64_t objid = py::to_int(event.get("objid", (int64_t)0));
		Dictionary *b = blocks.find(objid);
		if (b == nullptr) {
			return;
		}
		batch.destroy(objid, 1, "HITPOINTS");
		(*b)["alive"] = false;
	}

	// At most this many seeds from one block's event in the game's runs.
	// MEASURED 2026-11-30: the admin /kill's strike made one event of
	// thousands of seeds, and the step's Delta passed the client's 16-bit
	// frame ("Delta not encodable: Encoded message exceeds frame limit"; the
	// player was dropped). A player's hits seed a few a step.
	static constexpr int64_t SEEDS_PER_EVENT_MAX = 40;
	void emit_seeds(const Dictionary &event) {
		int64_t count = py::to_int(event.get("count", (int64_t)0));
		if (live_population) {
			count = std::min(count, SEEDS_PER_EVENT_MAX);
		}
		Dictionary *bp = blocks.find(py::to_int(event.get("objid", (int64_t)0)));
		Dictionary block = bp ? *bp : Dictionary();
		int64_t bx = (int64_t)pnum(block, "xmp"), by = (int64_t)pnum(block, "ymp");
		if (block.get("relative_to", Variant()).get_type() != Variant::NIL && block.has("relative_to")) {
			bx = (int64_t)(boss_pos[0] + (double)(int64_t)pnum(block, "offset_x"));
			by = (int64_t)(boss_pos[1] + (double)(int64_t)pnum(block, "offset_y"));
		}
		int64_t half_w = (int64_t)(pnum(block, "wmp", 65536) / 2), half_h = (int64_t)(pnum(block, "hmp", 65536) / 2);
		int64_t jitter = (int64_t)pnum(sub(pack.mechanics, "seeds"), "spawn_jitter_mp", SEED_DEATH_JITTER_MP);
		int64_t cx = bx + half_w, cy = by + half_h;
		Dictionary physics = sub(sub(pack.motion, "seeds"), "mirror_physics");
		double kx = pnum(physics, "kx", 3.93), ky = pnum(physics, "ky", 4.66);
		bool death = event.get("source", Variant()) == Variant("death");
		for (int64_t i = 0; i < count; i++) {
			if (!make_room()) {
				break;
			}
			int64_t x = cx, y = cy;
			if (!death) {
				x = cx + rng.randint(-jitter, jitter);
				y = cy + rng.randint(-jitter, jitter);
			}
			int64_t xvel = rng.randint(-7500, 7500), yvel = rng.randint(-25000, -20000);
			int64_t objid = alloc();
			Dictionary props = pack.wire_props(*layouts, "lab.zombieseed");
			props["xmp_"] = x;
			props["ymp_"] = y;
			props["move_"] = dict({ { "vel_", dict({ { "xvel_", xvel }, { "yvel_", yvel }, { "yaccel_", (int64_t)20 } }) } });
			batch.create(objid, props);
			seeds.set(objid, { (double)x, (double)y, kx * (double)xvel, ky * (double)yvel, 0.0, death });
		}
	}

	std::optional<double> seed_hit(const Seed &seed, double old_y, double new_y, const Terrain::S **on = nullptr) {
		double w = 16384, h = 8192;
		double old_feet = old_y + h, new_feet = new_y + h;
		for (auto &s : terrain.surfaces) {
			if (seed.x + w <= s.x || seed.x >= s.x + s.w) {
				continue;
			}
			if (std::min(old_feet, new_feet) <= s.y && s.y <= std::max(old_feet, new_feet)) {
				if (on != nullptr) {
					*on = &s;
				}
				return s.y - h;
			}
		}
		return std::nullopt;
	}

	// A seed is BLOCK_REMOVE_ALL (blocktype 3, lab_mid's dynamic template):
	// the client, and the run room (RunObjects::step _check_blocked), remove
	// it at its first terrain contact: a floor from above, or a solid from any
	// side. The kernel mirrored only the floors (lab_mid.gd _step_seeds, the
	// reference worker's session.py, as ported), so a seed that ran into a
	// wall or the ceiling flew on through it here and made its zombie where
	// it came down: on top of the ceiling, in the walls or in the sealed fill
	// beside the hall (USER-REPORTED 2026-11-29: "the zombie enemies can get
	// spawned outside of the map"; MEASURED, lab_mid_spawn_check.py, base
	// cb64af6c, etl_run@mid 40 s: 117 of 16,510 zombies outside). In the
	// game's runs (zombie_laws()) a seed now also ends where it runs into a
	// solid, from the side or from below, or where it is made inside one (a
	// shield riding the boss above the ceiling), and its zombie appears at
	// the nearest place in the playable area there and falls; one landing
	// past a wall's face is moved off it along its floor.
	static constexpr double SEED_WMP = 16384;
	bool seed_in_solid(double x, double y) const {
		for (auto &s : terrain.surfaces) {
			if (s.kind == 1 && x < s.x + s.w && x + SEED_WMP > s.x && y < s.y + s.h && y + SEED_HMP > s.y) {
				return true;
			}
		}
		return false;
	}
	// The first solid the seed runs into on its way from (ox, oy) to (nx, ny),
	// from the side or from below, before the fraction `before`: where it is
	// then.
	std::optional<std::array<double, 2>> seed_blocked(double ox, double oy, double nx, double ny, double before) const {
		const double w = SEED_WMP, h = SEED_HMP;
		std::optional<std::array<double, 2>> at;
		double first = before;
		for (auto &s : terrain.surfaces) {
			if (s.kind != 1) {
				continue;
			}
			if (nx > ox && ox + w <= s.x && nx + w > s.x) {
				double f = (s.x - (ox + w)) / (nx - ox), y = oy + (ny - oy) * f;
				if (f < first && y < s.y + s.h && y + h > s.y) {
					first = f;
					at = std::array<double, 2>{ s.x - w, y };
				}
			} else if (nx < ox && ox >= s.x + s.w && nx < s.x + s.w) {
				double f = (ox - (s.x + s.w)) / (ox - nx), y = oy + (ny - oy) * f;
				if (f < first && y < s.y + s.h && y + h > s.y) {
					first = f;
					at = std::array<double, 2>{ s.x + s.w, y };
				}
			}
			if (ny < oy && oy >= s.y + s.h && ny < s.y + s.h) {
				double f = (oy - (s.y + s.h)) / (oy - ny), x = ox + (nx - ox) * f;
				if (f < first && x < s.x + s.w && x + w > s.x) {
					first = f;
					at = std::array<double, 2>{ x, s.y + s.h };
				}
			}
		}
		return at;
	}

	void step_seeds(double dt) {
		double gravity = pnum(sub(sub(pack.motion, "seeds"), "mirror_physics"), "gravity_mp_s2", 78664.0);
		const bool contained = zombie_laws() && terrain.sealed();
		for (int64_t objid : std::vector<int64_t>(seeds.order)) {
			Seed &seed = *seeds.find(objid);
			double old_x = seed.x, old_y = seed.y;
			std::optional<std::array<double, 2>> blocked;
			// how far its zombie may be moved into the hall: from a contact, a
			// wall's face or a ceiling's underside is next to it
			double reach = 2.0;
			if (contained && seed.age == 0.0 && seed_in_solid(seed.x, seed.y)) {
				blocked = std::array<double, 2>{ seed.x, seed.y };
				reach = 4.0;
			}
			seed.age += dt;
			seed.vy += gravity * dt;
			seed.x += seed.vx * dt;
			seed.y += seed.vy * dt;
			std::optional<double> landing;
			const Terrain::S *floor = nullptr;
			if (seed.vy > 0 && !blocked) {
				landing = seed_hit(seed, old_y, seed.y, &floor);
			}
			// where its zombie is made (the landing's: as before)
			std::optional<std::array<double, 2>> made;
			if (contained && !blocked) {
				double before = 1.0;
				if (landing && seed.y != old_y) {
					before = std::max(0.0, std::min(1.0, (*landing - old_y) / (seed.y - old_y)));
				}
				blocked = seed_blocked(old_x, old_y, seed.x, seed.y, before);
			}
			if (blocked) {
				landing.reset();
				made = terrain.place((*blocked)[0], (*blocked)[1] + SEED_HMP - ZOMBIE_HMP, ZOMBIE_WMP, ZOMBIE_HMP, reach * ZOMBIE_WMP, reach * ZOMBIE_HMP);
			} else if (landing && contained) {
				made = terrain.place(seed.x, *landing + SEED_HMP - ZOMBIE_HMP, ZOMBIE_WMP, ZOMBIE_HMP, ZOMBIE_WMP, 0,
						std::make_pair(floor->x, floor->x + floor->w));
				if (!made) {
					landing.reset(); // nowhere on that floor: it falls on
				}
			} else if (landing) {
				made = std::array<double, 2>{ seed.x, *landing + SEED_HMP - ZOMBIE_HMP };
			}
			if (seed.age >= 6.0 || landing || blocked) {
				if (made) {
					double chance = pnum(sub(pack.mechanics, "sounds"), "zspawn_chance", 0.0);
					if (rng.random() < chance) {
						batch.sound(objid, sound_name("zombie_spawn", "lab.zspawn"));
					}
				}
				batch.destroy(objid, 1, "BLOCKED");
				seeds.pop(objid);
				if (made) {
					spawn_zombie((*made)[0], (*made)[1]);
				}
			}
		}
	}

	Dictionary zombie_rules() { return sub(pack.zombie_motion, "rules"); }

	// The zombies' rules and their laws' numbers, read once per room. (They
	// were read from the pack's Dictionaries, with a std::map rebuilt, for
	// every zombie every step: most of the 14-18 ms step MEASURED with 300
	// zombies, research/docs/LAB_MID_ZOMBIE_LOAD_2026-11-22.md.)
	struct Ai {
		double aggro, aggro_y, hop_above, hop_dx, hop_below_dx;
		double land_climb, land_flat, land_drop, land_fall, walk_duration;
		// whole numbers as the client's law takes them (WorldObject::addTime:
		// x += (xvel >> 8) * ms; the y speed steps by yaccel each ms)
		int64_t walk_q, hop_q, launch_yvel, yaccel, max_yvel;
		// the rules as given, for the reference motion (step_zombies_reference)
		double walk_ref, hop_v_ref, launch_ref, gravity_ref;
		String land_sound;
	};
	std::optional<Ai> ai_cache;
	const Ai &zombie_ai() {
		if (ai_cache) {
			return *ai_cache;
		}
		Dictionary rule = sub(pack.mechanics, "zombie");
		Dictionary rules = zombie_rules();
		Dictionary model = sub(pack.motion, "zombies");
		Ai ai;
		ai.aggro = pnum(rule, "aggro_range_mp", ZOMBIE_AGGRO_MP);
		ai.aggro_y = pnum(rule, "aggro_vertical_range_mp", ZOMBIE_AGGRO_VERTICAL_MP);
		ai.hop_above = pnum(rule, "hop_min_above_mp", ZOMBIE_HOP_MIN_ABOVE_MP);
		ai.hop_dx = pnum(rule, "hop_max_dx_mp", ZOMBIE_HOP_MAX_DX_MP);
		ai.hop_below_dx = pnum(rule, "hop_min_dx_below_mp", ZOMBIE_HOP_BELOW_MIN_DX_MP);
		std::map<std::string, double> land_walk{ { "climb", 1.749 }, { "flat", 2.948 }, { "drop", 2.181 }, { "fall", 3.082 } };
		Dictionary lw = sub(rule, "land_walk_s");
		Array k = lw.keys();
		for (int64_t i = 0; i < k.size(); i++) {
			land_walk[py::utf8(k[i])] = num(lw[k[i]]);
		}
		ai.land_climb = land_walk["climb"];
		ai.land_flat = land_walk["flat"];
		ai.land_drop = land_walk["drop"];
		ai.land_fall = land_walk["fall"];
		ai.walk_duration = pnum(rules, "walk_duration_s", 1.7);
		double walk = pnum(rules, "walk_speed_mp_s", pnum(model, "walk_speed_mp_s", 29411.0));
		double hop_h = pnum(rules, "hop_horizontal_mp_s", 0.0);
		double gravity = pnum(rules, "hop_gravity_mp_s2", pnum(model, "gravity_mp_s2", ZOMBIE_HOP_GRAVITY_MP_S2));
		double launch = pnum(rules, "hop_launch_mp_s", ZOMBIE_HOP_LAUNCH_MP_S);
		// INFERRED rounding: the walk 27,232 mp/s (lab_mid's measured rule)
		// is 27 mp/ms on the client's law, 0.9 % slower; the hop's 36,208 is
		// 36; gravity 351,780 mp/s^2 is yaccel 90 (351,562).
		ai.walk_ref = walk;
		ai.hop_v_ref = hop_h;
		ai.launch_ref = launch;
		ai.gravity_ref = gravity;
		ai.walk_q = std::max<int64_t>(1, std::llround(walk / 1000.0));
		ai.hop_q = hop_h > 0 ? std::max<int64_t>(1, std::llround(hop_h / 1000.0)) : 0;
		ai.launch_yvel = -std::llround(launch * 256.0 / 1000.0);
		ai.yaccel = std::max<int64_t>(1, std::llround(gravity * 256.0 / 1e6));
		ai.max_yvel = std::llround(ZOMBIE_TERMINAL_MP_S * 256.0 / 1000.0);
		ai.land_sound = sound_name("zombie_land", "lab.pogo");
		ai_cache = ai;
		return *ai_cache;
	}
	bool may_hop(const Zombie &z, const Ai &ai, double adx, double py_) {
		if (adx > ai.hop_dx) {
			return false;
		}
		if (z.y + z.h * .5 - py_ >= ai.hop_above) {
			return true;
		}
		return adx >= ai.hop_below_dx;
	}
	bool over_ledge(const Zombie &z) {
		auto oid = terrain.support(z.x, z.y, z.w, z.h);
		if (!oid) {
			return false;
		}
		for (auto &s : terrain.surfaces) {
			if (s.oid == *oid) {
				return s.kind == 2;
			}
		}
		return false;
	}
	void zombie_pose(int64_t objid, Zombie &z, int64_t pose) {
		if (z.pose == pose) {
			return;
		}
		z.pose = pose;
		batch.modify(objid, "POSE", pose);
	}
	void zombie_facing(int64_t objid, Zombie &z, int64_t facing) {
		if (z.facing == facing) {
			return;
		}
		z.facing = facing;
		batch.modify(objid, "FACING", (int64_t)(facing > 0 ? 0 : 180));
	}
	bool in_aggro(const Zombie &z, const Ai &ai, double px, double py_) {
		double dx = px - (z.x + z.w * .5), dy = py_ - (z.y + z.h * .5);
		return (dx / ai.aggro) * (dx / ai.aggro) + (dy / ai.aggro_y) * (dy / ai.aggro_y) <= 1.0;
	}
	// the walk's direction (-1, 1), facing the player past ZOMBIE_PACE_MP
	int64_t pace(int64_t objid, Zombie &z, double dx) {
		int64_t facing = std::fabs(dx) > ZOMBIE_PACE_MP ? (dx > 0 ? 1 : -1) : (z.facing ? z.facing : 1);
		zombie_facing(objid, z, facing);
		return facing;
	}
	int64_t patrol(int64_t objid, Zombie &z) {
		int64_t facing = z.facing ? z.facing : 1;
		double ahead = z.x + (facing >= 0 ? z.w : -z.w);
		if (!terrain.support(ahead, z.y, z.w, z.h)) {
			facing = -facing;
			zombie_facing(objid, z, facing);
		}
		return facing;
	}
	int64_t spawn_zombie(double x, double y) {
		make_room();
		int64_t objid = alloc();
		Dictionary props = pack.wire_props(*layouts, "lab.pogozombie");
		props["xmp_"] = (int64_t)x;
		props["ymp_"] = (int64_t)y;
		props["hitpoints_"] = (int64_t)pnum(sub(sub(pack.motion, "zombies"), "props"), "hitpoints", 400);
		batch.create(objid, props);
		Dictionary anim = sub(zombie_rules(), "animprops");
		batch.animprops(objid, (int64_t)pnum(anim, "animid", 0), (int64_t)pnum(anim, "time", 726));
		Zombie z;
		// the hit points it is published with, not the struct's Elite 400: the
		// normal Temple's are 200 (tl_run). USER-REPORTED 2026-11-21 "tl mid
		// stopped spawning enemies ... I could hear the zombies. But they
		// werent there": a client takes a 200-hp zombie to 0 and removes it,
		// and with 400 here it stayed alive (its sounds still sent), filling
		// the population cap so the blocks stopped seeding.
		z.hp = (double)py::to_int(props["hitpoints_"]);
		// (the game's: where its create puts it on the client; the worker's
		// keeps the seed's fraction)
		z.x = zombie_laws() ? (double)(int64_t)x : x;
		z.y = zombie_laws() ? (double)(int64_t)y : y;
		z.hop_from_y = z.y;
		z.born = room_time;
		z.expire = room_time + pnum(sub(pack.motion, "zombies"), "lifetime_s", ZOMBIE_LIFETIME);
		zombies.set(objid, z);
		batch.modify(objid, "POSE", ZOMBIE_STAND_POSE);
		return objid;
	}

	// --- the laws -----------------------------------------------------------
	// How far an AIR law starting at speed v0 (law units) has carried y after
	// `ms`: the speed rises by yaccel a ms to max_yvel, then holds.
	static double air_dy(int64_t v0, const Ai &ai, double ms) {
		double a = (double)ai.yaccel, top = (double)ai.max_yvel, v = (double)v0;
		double tc = v >= top ? 0.0 : (top - v) / a;
		if (ms <= tc) {
			return (v * ms + .5 * a * ms * ms) / 256.0;
		}
		return (v * tc + .5 * a * tc * tc + top * (ms - tc)) / 256.0;
	}
	static double air_speed(int64_t v0, const Ai &ai, double ms) { return std::min((double)ai.max_yvel, (double)v0 + (double)ai.yaccel * ms); }
	std::array<double, 2> law_position(const Zombie &z, const Ai &ai, double when) const {
		double ms = std::max(0.0, (when - z.law_at) * 1000.0);
		switch (z.law) {
			case ZLaw::WALK:
				return { z.law_x + (double)z.law_q * ms, z.law_y };
			case ZLaw::AIR:
				return { z.law_x + (double)z.law_q * ms, z.law_y + air_dy(z.law_yvel, ai, ms) };
			case ZLaw::TO: {
				double px = z.law_x, py = z.law_y, pt = z.law_at;
				for (const auto &point : z.path) {
					if (when < point[2]) {
						double span = point[2] - pt;
						double f = span > 0 ? std::max(0.0, (when - pt) / span) : 1.0;
						return { px + (point[0] - px) * f, py + (point[1] - py) * f };
					}
					px = point[0];
					py = point[1];
					pt = point[2];
				}
				return { z.to_x, z.to_y };
			}
			default:
				return { z.x, z.y };
		}
	}
	void send_law(int64_t objid, const Dictionary &move) { batch.modify(objid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", move); }
	void begin_law(Zombie &z, ZLaw law, double at) {
		z.law = law;
		z.law_at = at;
		z.law_x = z.x;
		z.law_y = z.y;
	}
	void law_walk(int64_t objid, Zombie &z, int64_t q, double at) {
		if (z.law == ZLaw::WALK && z.law_q == q) {
			return;
		}
		begin_law(z, ZLaw::WALK, at);
		z.law_q = q;
		send_law(objid, dict({ { "vel", dict({ { "xvel", q * 256 } }) } }));
	}
	void law_air(int64_t objid, Zombie &z, int64_t q, int64_t yvel, const Ai &ai, double at) {
		begin_law(z, ZLaw::AIR, at);
		z.law_q = q;
		z.law_yvel = yvel;
		// minyvel: the client clamps the speed to -50000 unless told
		// (Properties_Move_Vel::SharedCtor), and the launch is -50806
		send_law(objid, dict({ { "vel", dict({ { "xvel", q * 256 }, { "yvel", yvel }, { "yaccel", ai.yaccel }, { "minyvel", std::min(yvel, (int64_t)-50000) }, { "maxyvel", ai.max_yvel } }) } }));
	}
	// A path from here: (x, y, room time) points; one point goes as a `to`,
	// more as a `waypoint` list (the client runs each point's Linear in turn
	// and drops it, and clears the law after the last).
	void law_path(int64_t objid, Zombie &z, const std::vector<std::array<double, 3>> &points, double at) {
		begin_law(z, ZLaw::TO, at);
		z.path.clear();
		Array wire;
		double prev = at;
		for (const auto &point : points) {
			int64_t ms = std::max<int64_t>(1, std::llround((point[2] - prev) * 1000.0));
			double t = prev + (double)ms / 1000.0; // the client's whole ms
			double x = (double)std::llround(point[0]), y = (double)std::llround(point[1]);
			z.path.push_back({ x, y, t });
			wire.push_back(dict({ { "xmp", (int64_t)x }, { "ymp", (int64_t)y }, { "dt", ms } }));
			prev = t;
		}
		z.to_x = z.path.back()[0];
		z.to_y = z.path.back()[1];
		z.to_end = z.path.back()[2];
		if (wire.size() == 1) {
			send_law(objid, dict({ { "to", wire[0] } }));
		} else {
			send_law(objid, dict({ { "waypoint", dict({ { "points", wire } }) } }));
		}
	}
	void law_to(int64_t objid, Zombie &z, double x, double y, double at, double seconds) {
		law_path(objid, z, { { x, y, at + seconds } }, at);
	}
	void zombie_hop(int64_t objid, Zombie &z, int64_t toward, const Ai &ai, double at) {
		int64_t q = toward == 0 ? 0 : toward * (ai.hop_q ? ai.hop_q : ai.walk_q);
		z.grounded = false;
		z.walk_time = 0.0;
		z.air_kind = "hop";
		z.hop_from_y = z.y;
		z.vx = (double)q * 1000.0;
		law_air(objid, z, q, ai.launch_yvel, ai, at);
		z.vy = (double)ai.launch_yvel * 1000.0 / 256.0;
		zombie_pose(objid, z, POSE_AIR);
	}
	void drop_through(int64_t objid, Zombie &z, const Ai &ai, double at) {
		z.grounded = false;
		z.vy = 0.0;
		z.vx = 0.0;
		z.air_kind = "fall";
		z.walk_time = 0.0;
		z.y += ZOMBIE_DROP_NUDGE_MP;
		law_air(objid, z, 0, 0, ai, at);
		zombie_pose(objid, z, POSE_FALL);
	}

	// How far ahead (s) a wall or a floor is looked for. The server's copy of
	// a zombie (WorldObject) takes up each law at the publication after it
	// arrives (server_glue_rows.cpp: the client and the copy then change law
	// at the same moment), up to ~200 ms after the kernel under load
	// (MEASURED 2026-11-22, research/docs/LAB_MID_ZOMBIE_LOAD_2026-11-22.md);
	// a contact found this far ahead is sent before either copy can reach it.
	static constexpr double LOOKAHEAD_S = 0.25, PATH_STEP_S = 0.05, COARSE_S = 0.05, FINE_S = 0.005;

	// One step of a zombie's law from t0 to t1, as etl_motion.Terrain.step
	// collides a body, decided at t0:
	// - a wall ahead within LOOKAHEAD_S is walked to by a TO, and the zombie
	//   stops there (blocked: the AI hops or turns after it);
	// - in the air, a wall in this step stops the sideways motion;
	// - a floor or a ceiling within LOOKAHEAD_S is reached by a path along the
	//   law's own curve (points PATH_STEP_S apart, the contact last), so
	//   neither copy ever runs past it; a floor's landing is booked as the
	//   path ends.
	// Walking off a ledge is found at the next step (no support) and falls
	// from there.
	void advance(int64_t objid, Zombie &z, const Ai &ai, double t0, double t1) {
		double dt = t1 - t0, horizon = t0 + std::max(dt, LOOKAHEAD_S);
		double x = z.x, y = z.y, w = z.w, h = z.h;
		if (z.law == ZLaw::WALK) {
			double tx = law_position(z, ai, horizon)[0];
			std::optional<double> stop;
			for (auto &s : terrain.surfaces) {
				if (s.kind != 1 || y >= s.y + s.h || y + h <= s.y) {
					continue;
				}
				if (tx > x && x + w <= s.x && tx + w > s.x && (!stop || s.x - w < *stop)) {
					stop = s.x - w;
				} else if (tx < x && x >= s.x + s.w && tx < s.x + s.w && (!stop || s.x + s.w > *stop)) {
					stop = s.x + s.w;
				}
			}
			if (stop) {
				double f = std::fabs(tx - x) > 0 ? std::max(0.0, std::min(1.0, (*stop - x) / (tx - x))) : 0.0;
				int64_t side = z.law_q > 0 ? 1 : -1;
				law_to(objid, z, *stop, y, t0, f * (horizon - t0));
				z.blocked = side;
			}
		} else if (z.law == ZLaw::AIR) {
			auto end = law_position(z, ai, t1);
			if (z.law_q != 0) {
				for (auto &s : terrain.surfaces) {
					if (s.kind != 1 || y >= s.y + s.h || y + h <= s.y) {
						continue;
					}
					if ((z.law_q > 0 && x + w <= s.x && end[0] + w > s.x) || (z.law_q < 0 && x >= s.x + s.w && end[0] < s.x + s.w)) {
						// sideways into a wall: straight up or down from here
						int64_t v = std::llround(air_speed(z.law_yvel, ai, (t0 - z.law_at) * 1000.0));
						law_air(objid, z, 0, v, ai, t0);
						z.vx = 0.0;
						break;
					}
				}
			}
			// The first floor or ceiling on the law's own curve within the
			// lookahead: segments COARSE_S long, and the one that crosses a
			// surface again FINE_S apart for the contact.
			bool floor_hit = false;
			auto contact = [&](double ta, double tb, double step, bool *is_floor) -> std::optional<std::array<double, 3>> {
				auto prev = law_position(z, ai, ta);
				double prev_t = ta;
				for (double t = std::min(tb, ta + step); prev_t < tb - 1e-9; t = std::min(tb, t + step)) {
					auto cur = law_position(z, ai, t);
					std::optional<std::pair<double, double>> floor, ceil; // (surface y, fraction)
					for (auto &s : terrain.surfaces) {
						if (cur[1] + h >= s.y && prev[1] + h <= s.y + 1 && cur[1] > prev[1]) {
							double f = std::max(0., std::min(1., (s.y - prev[1] - h) / (cur[1] - prev[1])));
							double cx = prev[0] + (cur[0] - prev[0]) * f;
							if (cx < s.x + s.w && cx + w > s.x && (!floor || s.y < floor->first)) {
								floor = std::make_pair(s.y, f);
							}
						}
						if (s.kind == 1 && cur[1] < s.y + s.h && s.y + s.h <= prev[1] && cur[1] < prev[1]) {
							double f = std::max(0., std::min(1., (s.y + s.h - prev[1]) / (cur[1] - prev[1])));
							double cx = prev[0] + (cur[0] - prev[0]) * f;
							if (cx < s.x + s.w && cx + w > s.x && (!ceil || s.y + s.h > ceil->first)) {
								ceil = std::make_pair(s.y + s.h, f);
							}
						}
					}
					if (floor) {
						*is_floor = true;
						return std::array<double, 3>{ prev[0] + (cur[0] - prev[0]) * floor->second, floor->first - h, prev_t + (t - prev_t) * floor->second };
					}
					if (ceil) {
						*is_floor = false;
						return std::array<double, 3>{ prev[0] + (cur[0] - prev[0]) * ceil->second, ceil->first, prev_t + (t - prev_t) * ceil->second };
					}
					prev = cur;
					prev_t = t;
				}
				return std::nullopt;
			};
			std::optional<std::array<double, 3>> hit = contact(t0, horizon, COARSE_S, &floor_hit);
			if (hit) {
				// refined within its coarse segment (the chord crossed there)
				double seg = t0 + std::floor(((*hit)[2] - t0) / COARSE_S) * COARSE_S;
				bool fine_floor = floor_hit;
				auto fine = contact(seg, std::min(horizon, seg + COARSE_S), FINE_S, &fine_floor);
				if (fine) {
					hit = fine;
					floor_hit = fine_floor;
				}
			}
			{
				if (hit) {
					std::vector<std::array<double, 3>> points;
					for (double t = t0 + PATH_STEP_S; t < (*hit)[2] - 1e-3; t += PATH_STEP_S) {
						auto at = law_position(z, ai, t);
						points.push_back({ at[0], at[1], t });
					}
					points.push_back(*hit);
					law_path(objid, z, points, t0);
					z.landing_path = floor_hit;
				}
			}
		}
		auto at = law_position(z, ai, t1);
		z.x = at[0];
		z.y = at[1];
		if (z.law == ZLaw::AIR) {
			z.vy = air_speed(z.law_yvel, ai, (t1 - z.law_at) * 1000.0) * 1000.0 / 256.0;
		} else if (z.law == ZLaw::TO) {
			z.vy = 0.0;
		}
	}

	// A landing: the measured walk delay after it, its pose and sound.
	void zombie_land(int64_t objid, Zombie &z, const Ai &ai) {
		std::optional<std::string> air_kind = z.air_kind;
		z.air_kind.reset();
		z.walk_time = 0.0;
		z.vx = 0.0;
		z.vy = 0.0;
		z.grounded = true;
		if (air_kind && *air_kind == "fall") {
			z.stand_left = ZOMBIE_FALL_STAND_S;
			z.has_hop_cool = true;
			z.hop_cool = room_time + ai.land_fall;
			zombie_pose(objid, z, ZOMBIE_STAND_POSE);
		} else {
			double dy = z.y - z.hop_from_y;
			z.has_hop_cool = true;
			z.hop_cool = room_time + (dy < -ZOMBIE_LAND_STEP_MP ? ai.land_climb : dy > ZOMBIE_LAND_STEP_MP ? ai.land_drop : ai.land_flat);
			zombie_pose(objid, z, POSE_WALK);
		}
		batch.sound(objid, ai.land_sound);
	}

	// The game's own runs move their zombies by laws, except while a
	// worker's recording is replayed (full_run_native_verify freezes the wall
	// clock for that; its ETL transcripts run with retail_floors): the
	// replay keeps the worker's streamed motion, so its parity holds.
	bool zombie_laws() const { return live_population && !wall_clock_frozen; }

	void step_zombies(double dt) {
		if (zombie_laws()) {
			step_zombies_live(dt);
		} else {
			step_zombies_reference(dt);
		}
	}

	// The game's own runs: each zombie runs one client law at a time
	// (ZLaw), changed as it walks, hops, lands or drops (advance). MEASURED
	// (research/docs/LAB_MID_ZOMBIE_LOAD_2026-11-22.md): retail streams a
	// move-to a step per moving zombie (~15-17 a second); a law per state
	// carries the same motion in a few MOVEs a hop, and the server's copy
	// (WorldObject) runs it exactly as the client does.
	void step_zombies_live(double dt) {
		const Ai &ai = zombie_ai();
		double t0 = room_time - dt, t1 = room_time;
		std::optional<double> px, py_;
		if (player != nullptr) {
			px = (double)player->cx();
			py_ = (double)player->cy();
		}
		for (int64_t objid : std::vector<int64_t>(zombies.order)) {
			Zombie &z = *zombies.find(objid);
			if (room_time >= z.expire) {
				batch.destroy(objid, 1, "LIFETIME");
				zombies.pop(objid);
				continue;
			}
			// a path ended in the last step: the client has cleared it; a
			// landing is booked now
			if (z.law == ZLaw::TO && z.to_end <= t0 + 1e-9) {
				z.law = ZLaw::NONE;
				z.x = z.to_x;
				z.y = z.to_y;
				z.path.clear();
				if (z.landing_path) {
					z.landing_path = false;
					zombie_land(objid, z, ai);
					continue;
				}
			}
			// on a path (a landing, a walk to a wall): it runs to its end first
			if (z.law == ZLaw::TO) {
				advance(objid, z, ai, t0, t1);
				continue;
			}
			// walked off a ledge (or stood on something gone): falls from here
			if (z.grounded && !terrain.support(z.x, z.y, z.w, z.h)) {
				z.grounded = false;
				z.vx = 0.0;
				z.vy = 0.0;
				law_air(objid, z, 0, 0, ai, t0);
			}
			// in the air with no law (a ceiling's TO ended): falls on from there
			if (!z.grounded && z.law == ZLaw::NONE) {
				int64_t q = std::llround(z.vx / 1000.0);
				law_air(objid, z, q, 0, ai, t0);
			}
			bool chasing = false;
			if (z.stand_left > 0) {
				z.stand_left -= dt;
				if (z.stand_left > 0) {
					if (z.law == ZLaw::WALK) {
						law_walk(objid, z, 0, t0);
					}
					z.blocked = 0;
					advance(objid, z, ai, t0, t1);
					continue;
				}
				zombie_pose(objid, z, POSE_WALK);
			}
			if (z.grounded) {
				z.walk_time += dt;
				int64_t dir = 0;
				bool hopped = false, dropped = false;
				if (!px) {
					dir = patrol(objid, z);
				} else {
					double dx = *px - (z.x + z.w * .5);
					double adx = std::fabs(dx);
					chasing = in_aggro(z, ai, *px, *py_);
					if (!chasing) {
						dir = patrol(objid, z);
					} else {
						double gap_y = (z.y + z.h * 0.5) - *py_;
						bool hop = may_hop(z, ai, adx, *py_);
						bool below = gap_y < -ZOMBIE_RAM_VGAP_MP;
						double cool = z.has_hop_cool ? z.hop_cool : 0.0;
						if (below && !hop && room_time >= cool && over_ledge(z)) {
							drop_through(objid, z, ai, t0);
							dropped = true;
						} else if (room_time < z.turn_hold) {
							dir = z.facing ? z.facing : 1;
						} else {
							dir = pace(objid, z, dx);
						}
						if (hop && room_time >= (z.has_hop_cool ? z.hop_cool : 0.0)) {
							int64_t toward = adx > ZOMBIE_CONTACT_RANGE ? (dx > 0 ? 1 : -1) : (z.facing ? z.facing : 1);
							zombie_hop(objid, z, toward, ai, t0);
							z.has_hop_cool = true;
							z.hop_cool = room_time + ai.walk_duration + 0.15;
							hopped = true;
						}
					}
				}
				// stopped by a wall last step, still walking into it: hop it
				// (chasing) or turn back
				if (!hopped && !dropped && z.blocked != 0 && dir == z.blocked) {
					if (chasing && px && may_hop(z, ai, std::fabs(*px - z.x - z.w * .5), *py_) && room_time >= (z.has_hop_cool ? z.hop_cool : 0.0)) {
						zombie_hop(objid, z, 0, ai, t0);
						z.has_hop_cool = true;
						z.hop_cool = room_time + ai.walk_duration + 0.15;
						hopped = true;
					} else {
						dir = -(z.facing ? z.facing : 1);
						zombie_facing(objid, z, dir);
						z.turn_hold = room_time + ZOMBIE_TURN_HOLD_S;
					}
				}
				if (!hopped && !dropped) {
					law_walk(objid, z, dir * ai.walk_q, t0);
				}
			}
			z.blocked = 0;
			advance(objid, z, ai, t0, t1);
			if (!z.grounded) {
				if (!z.air_kind) {
					z.air_kind = z.vy < 0 ? "hop" : "fall";
					if (*z.air_kind == "fall") {
						zombie_pose(objid, z, POSE_FALL);
					}
				}
			}
		}
	}

	void ref_drop_through(int64_t objid, Zombie &z) {
		z.grounded = false;
		z.vy = 0.0;
		z.vx = 0.0;
		z.air_kind = "fall";
		z.walk_time = 0.0;
		z.y += ZOMBIE_DROP_NUDGE_MP;
		zombie_pose(objid, z, POSE_FALL);
	}
	void ref_hop(int64_t objid, Zombie &z, double vx, const Ai &ai) {
		double launch = ai.launch_ref;
		double hop_v = ai.hop_v_ref;
		if (vx && hop_v) {
			vx = vx > 0 ? hop_v : -hop_v;
		}
		z.vy = -launch;
		z.vx = vx;
		z.grounded = false;
		z.walk_time = 0.0;
		z.air_kind = "hop";
		z.hop_from_y = z.y;
		zombie_pose(objid, z, POSE_AIR);
	}
	void body_step(Zombie &z, double dt, double vx, double gravity, bool *blocked = nullptr) {
		Body b;
		b.x = z.x;
		b.y = z.y;
		b.w = z.w;
		b.h = z.h;
		b.vy = z.vy;
		b.grounded = z.grounded;
		terrain.step(b, dt, vx, gravity);
		z.x = b.x;
		z.y = b.y;
		z.vy = b.vy;
		z.grounded = b.grounded;
		if (blocked) {
			*blocked = b.blocked;
		}
	}

	// The worker's own motion (lab_mid/session.py LabMidLiveSession), for
	// runs other than the game's (the transcripts full_run_native_verify
	// replays): a Terrain body stepped each step and streamed as a move-to,
	// ZOMBIE_REFERENCE_HZ a second. The rules come from zombie_ai(), read once.
	void step_zombies_reference(double dt) {
		const Ai &ai = zombie_ai();
		double gravity = ai.gravity_ref, walk = ai.walk_ref, walk_duration = ai.walk_duration;
		for (int64_t objid : std::vector<int64_t>(zombies.order)) {
			Zombie &z = *zombies.find(objid);
			if (room_time >= z.expire) {
				batch.destroy(objid, 1, "LIFETIME");
				zombies.pop(objid);
				continue;
			}
			bool was_airborne = !z.grounded;
			double vx = 0.0;
			bool chasing = false;
			std::optional<double> px, py_;
			if (z.stand_left > 0) {
				z.stand_left -= dt;
				if (z.stand_left > 0) {
					body_step(z, dt, 0.0, gravity);
					continue;
				}
				zombie_pose(objid, z, POSE_WALK);
			}
			if (z.grounded) {
				z.walk_time += dt;
				chasing = false;
				if (player != nullptr) {
					px = (double)player->cx();
					py_ = (double)player->cy();
				}
				if (!px) {
					vx = walk * (double)patrol(objid, z);
				} else {
					double dx = *px - (z.x + z.w * .5);
					double adx = std::fabs(dx);
					chasing = in_aggro(z, ai, *px, *py_);
					if (!chasing) {
						vx = walk * (double)patrol(objid, z);
					} else {
						double gap_y = (z.y + z.h * 0.5) - *py_;
						bool hop = may_hop(z, ai, adx, *py_);
						bool below = gap_y < -ZOMBIE_RAM_VGAP_MP;
						double cool = z.has_hop_cool ? z.hop_cool : 0.0;
						if (below && !hop && room_time >= cool && over_ledge(z)) {
							ref_drop_through(objid, z);
						} else {
							vx = walk * (double)pace(objid, z, dx);
						}
						if (hop && room_time >= (z.has_hop_cool ? z.hop_cool : 0.0)) {
							double toward = adx > ZOMBIE_CONTACT_RANGE ? (dx > 0 ? 1 : -1) : (double)z.facing;
							ref_hop(objid, z, walk * toward, ai);
							z.has_hop_cool = true;
							z.hop_cool = room_time + walk_duration + 0.15;
						}
					}
				}
			} else {
				vx = z.vx;
			}
			bool blocked = false;
			body_step(z, dt, vx, gravity, &blocked);
			if (blocked && z.grounded) {
				if (chasing && px && may_hop(z, ai, std::fabs(*px - z.x - z.w * .5), *py_) && room_time >= (z.has_hop_cool ? z.hop_cool : 0.0)) {
					ref_hop(objid, z, 0.0, ai);
					z.has_hop_cool = true;
					z.hop_cool = room_time + walk_duration + 0.15;
				} else {
					int64_t facing = -(z.facing ? z.facing : 1);
					zombie_facing(objid, z, facing);
					vx = walk * (double)facing;
					body_step(z, dt, vx, gravity);
				}
			}
			if (!z.grounded) {
				if (!z.air_kind) {
					z.air_kind = z.vy < 0 ? "hop" : "fall";
					if (*z.air_kind == "fall") {
						zombie_pose(objid, z, POSE_FALL);
					}
				}
			}
			if (z.grounded && was_airborne) {
				std::optional<std::string> air_kind = z.air_kind;
				z.air_kind.reset();
				z.walk_time = 0.0;
				z.vx = 0.0;
				if (air_kind && *air_kind == "fall") {
					z.stand_left = ZOMBIE_FALL_STAND_S;
					z.has_hop_cool = true;
					z.hop_cool = room_time + ai.land_fall;
					zombie_pose(objid, z, ZOMBIE_STAND_POSE);
				} else {
					double dy = z.y - z.hop_from_y;
					z.has_hop_cool = true;
					z.hop_cool = room_time + (dy < -ZOMBIE_LAND_STEP_MP ? ai.land_climb : dy > ZOMBIE_LAND_STEP_MP ? ai.land_drop : ai.land_flat);
					zombie_pose(objid, z, POSE_WALK);
				}
				batch.sound(objid, ai.land_sound);
			}
			if (room_time >= z.next_move) {
				batch.move_to(objid, (int64_t)z.x, (int64_t)z.y, py::round(1000.0 / ZOMBIE_REFERENCE_HZ));
				z.next_move = room_time + 1.0 / ZOMBIE_REFERENCE_HZ;
			}
		}
	}

	void damage_zombie(int64_t objid, int64_t value) {
		Zombie *z = zombies.find(objid);
		if (z == nullptr) {
			return;
		}
		z->hp -= (double)value;
		if (z->hp <= 0) {
			batch.destroy(objid, 1, "HITPOINTS");
			Zombie dead = *z;
			zombies.pop(objid);
			supplies->killed((double)(int64_t)(dead.x + dead.w * .5), (double)(int64_t)(dead.y + dead.h * .5));
			for (int64_t i = 0; i < supplies->pending.size(); i++) {
				pending_loot.push_back(supplies->pending[i]);
			}
			supplies->pending = Array();
		} else {
			batch.modify(objid, "HITPOINTS", (int64_t)z->hp);
		}
	}

	void emit_volley(const Dictionary &event) {
		Dictionary model = sub(pack.motion, "bullets");
		int64_t count = (int64_t)pnum(event, "count", 2);
		auto c = boss_center();
		std::vector<double> angles;
		std::vector<std::array<double, 2>> origins;
		if (count >= 5) {
			Variant pv = sub(model, "five_shot").get("angles", Variant());
			Array patterns = py::truthy(pv) ? (Array)pv : Array();
			if (!patterns.is_empty()) {
				Array a = patterns[py::mod(dense_index, (int64_t)patterns.size())];
				for (int64_t i = 0; i < a.size(); i++) {
					angles.push_back(num(a[i]));
				}
			} else {
				for (int i = 0; i < 5; i++) {
					angles.push_back(i * 72.0);
				}
			}
			dense_index += 1;
			for (size_t i = 0; i < angles.size(); i++) {
				origins.push_back(c);
			}
		} else {
			Variant pv = sub(model, "two_shot").get("angles", Variant());
			Array patterns = py::truthy(pv) ? (Array)pv : Array();
			if (!patterns.is_empty()) {
				Array a = patterns[py::mod(pair_index, (int64_t)patterns.size())];
				for (int64_t i = 0; i < a.size(); i++) {
					angles.push_back(num(a[i]));
				}
			} else {
				angles = { 0.0, 180.0 };
			}
			pair_index += 1;
			Dictionary mounts = sub(model, "mounts");
			Variant rv = mounts.get("right_mp", Variant()), lv = mounts.get("left_mp", Variant());
			Array right = py::truthy(rv) ? (Array)rv : Array(), left = py::truthy(lv) ? (Array)lv : Array();
			double r0 = right.size() ? num(right[0]) : 0, r1 = right.size() ? num(right[1]) : 0;
			double l0 = left.size() ? num(left[0]) : 0, l1 = left.size() ? num(left[1]) : 0;
			origins = { { c[0] + r0, c[1] + r1 }, { c[0] + l0, c[1] + l1 } };
			while (origins.size() < angles.size()) {
				origins.push_back(c);
			}
		}
		for (size_t i = 0; i < std::min(origins.size(), angles.size()); i++) {
			spawn_bullet(origins[i][0], origins[i][1], angles[i]);
		}
	}

	void spawn_bullet(double x, double y, double angle) {
		int64_t objid = alloc();
		Dictionary props = pack.wire_props(*layouts, "lab.sbullet");
		props["xmp_"] = (int64_t)x;
		props["ymp_"] = (int64_t)y;
		props["facing_"] = py::mod((int64_t)angle, (int64_t)360);
		batch.create(objid, props, pack.boss_objid());
		batch.sound(objid, sound_name("bullet_fire", "lab.bullet"));
		double r = angle * (PI / 180.0);
		Dictionary model = sub(pack.motion, "bullets");
		double speed = pnum(model, "speed_mp_s", num(((Dictionary)pack.mechanics["bullets"])["speed"]));
		bullets.set(objid, { x, y, std::cos(r) * speed, std::sin(r) * speed, room_time, room_time });
	}

	bool bullet_hit(const Bullet &b, double sx0, double sy0) {
		double w = 5120, h = 5120;
		double dx = b.x - sx0, dy = b.y - sy0;
		for (auto &s : terrain.surfaces) {
			if (s.kind != 1) {
				continue;
			}
			double enter = 0.0, leave = 1.0;
			double rows[2][4] = { { sx0, dx, s.x - w, s.x + s.w }, { sy0, dy, s.y - h, s.y + s.h } };
			for (auto &r : rows) {
				double origin = r[0], delta = r[1], lo = r[2], hi = r[3];
				if (std::fabs(delta) < 1e-12) {
					if (origin < lo || origin > hi) {
						enter = 1.0;
						leave = 0.0;
						break;
					}
				} else {
					double a = (lo - origin) / delta, bb = (hi - origin) / delta;
					enter = std::max(enter, std::min(a, bb));
					leave = std::min(leave, std::max(a, bb));
				}
			}
			if (enter <= leave) {
				return true;
			}
		}
		return false;
	}

	void step_bullets(double dt) {
		for (int64_t objid : std::vector<int64_t>(bullets.order)) {
			Bullet &b = *bullets.find(objid);
			double sx = b.x, sy = b.y;
			b.x += b.vx * dt;
			b.y += b.vy * dt;
			if (bullet_hit(b, sx, sy)) {
				batch.destroy(objid, 1, "BLOCKED");
				bullets.pop(objid);
				continue;
			}
			if (room_time >= b.next_move) {
				batch.move_to(objid, (int64_t)b.x, (int64_t)b.y, py::round(BULLET_MOVE_STEP * 1000));
				b.next_move = room_time + BULLET_MOVE_STEP;
			}
		}
	}

	void begin_death() {
		if (phase == "death" || phase == "done") {
			return;
		}
		phase = "death";
		phase_time = 0.0;
		death_time = 0.0;
		death_bursts = 0;
		loot_done = false;
		Dictionary rule = sub(sub(pack.timegates, "rules"), "death");
		Variant tv = rule.get("exit_target_mp", Variant());
		Array target = py::truthy(tv) ? (Array)tv : Array();
		double speed = pnum(rule, "exit_speed_mp_s", 74143.0);
		death_wave_bursts = (int64_t)pnum(rule, "bursts_per_wave", 4);
		death_wave_period = pnum(rule, "wave_period_s", 0.5);
		exit_from = { (int64_t)boss_pos[0], (int64_t)boss_pos[1] };
		exit_to = { target.size() ? py::to_int(target[0]) : 634880, target.size() ? py::to_int(target[1]) : 184320 };
		double distance = py::hypot((double)(exit_to[0] - exit_from[0]), (double)(exit_to[1] - exit_from[1]));
		death_duration = std::max(0.1, distance / speed);
		death_waves = std::max((int64_t)1, (int64_t)std::ceil(death_duration / death_wave_period));
		death_wave_index = 0;
		death_total = death_waves * death_wave_bursts;
		loot_delay = death_duration + 1.0;
		batch.modify(pack.boss_objid(), "MOVE", Variant(), Variant(), Variant(), "Properties_Move",
				dict({ { "to_", dict({ { "xmp_", exit_to[0] }, { "ymp_", exit_to[1] }, { "dt_", py::round(death_duration * 1000) } }) } }));
	}

	void spawn_burst() {
		int64_t objid = alloc();
		Dictionary props = pack.wire_props(*layouts, "lab.bossx");
		double angle = rng.random() * PI * 2;
		double distance = rng.random() * 96 * 256;
		props["xmp_"] = (int64_t)(boss_pos[0] + std::cos(angle) * distance);
		props["ymp_"] = (int64_t)(boss_pos[1] + std::sin(angle) * distance);
		batch.create(objid, props);
		batch.sound(objid, sound_name("death_burst", "lab.bossx"));
	}

	// The way on opens and the boss goes, together, as the room is won (its
	// chest: the run's chest_due on this encounter's done()). USER-REPORTED
	// 2026-11-30 (via the main session): "the midboss needs to disappear once
	// it spawns the chest, and the doors should only open at that time as
	// well". MEASURED, retail ETL captures (3 midboss kills, ~/Downloads/
	// SBPE-Mac-Windows-Parity/etl_captures 20261103-185404, 20261104-155256,
	// 20261105-222012): the chest's CreateLoot, then in the next Delta (+2 ms)
	// destroys of the false wall (obj 12) and the midboss (obj 3), both
	// DESTROYREASON_INTERNAL; frames last show them 0.07-0.18 s after the
	// chest (here GONE_AFTER_DONE_S after done(), the chest two publications
	// after it). The closed previous door (obj 49) stays lab.closedprevdoor until
	// the players leave. (This opened both doors 0.5 s into the death and
	// never removed the boss.)
	void open_door() {
		Array walls = pack.object_ids("lab.falsewall");
		for (int64_t i = 0; i < walls.size(); i++) {
			batch.destroy(py::to_int(walls[i]), 1, "INTERNAL");
		}
		batch.destroy(pack.boss_objid(), 1, "INTERNAL");
		door_open = true;
	}

	void step_death(double dt) {
		death_time += dt;
		double progress = std::min(1.0, death_time / death_duration);
		boss_pos = { (double)(int64_t)((double)exit_from[0] + (double)(exit_to[0] - exit_from[0]) * progress),
			(double)(int64_t)((double)exit_from[1] + (double)(exit_to[1] - exit_from[1]) * progress) };
		int64_t due = std::min(death_waves, (int64_t)(death_time / death_wave_period) + 1);
		while (death_wave_index < due) {
			for (int64_t i = 0; i < death_wave_bursts; i++) {
				spawn_burst();
				death_bursts += 1;
			}
			death_wave_index += 1;
		}
		// (not in the game's runs: retail midbosses drop no loose items of
		// their own, only the chest; research/docs/BOSS_DROPS.md, 22 midboss
		// chests. Asked by the main session 2026-11-30. MEASURED: the
		// standalone's run rooms never sent these to clients anyway, since an
		// encounter's own CreateLoot is not forwarded (Transport's wire_sink is
		// the --map practice room's only); this keeps it so if that changes.)
		if (!loot_done && death_time >= loot_delay && !live_population) {
			loot_done = true;
			int64_t placed = 0;
			for (int64_t item : { 206, 18, 21 }) {
				double x = boss_pos[0] + (double)((placed - 1) * 40 * 1024);
				double y = boss_pos[1] + 24 * 1024;
				Array items;
				items.push_back(dict({ { "type_", item } }));
				pending_loot.push_back(dict({ { "props_", dict({ { "xmp_", (int64_t)x }, { "ymp_", (int64_t)y } }) }, { "itemprops_", items } }));
				placed += 1;
			}
		}
		if (death_time >= death_duration + DEATH_END_EXTRA) {
			phase = "done";
		}
	}

	void handle_event(const Dictionary &event) {
		Variant kind = event.get("kind", Variant());
		if (kind == Variant("seed_spawn")) {
			emit_seeds(event);
		} else if (kind == Variant("block_destroy")) {
			destroy_block(event);
		} else if (kind == Variant("volley")) {
			emit_volley(event);
		} else if (kind == Variant("boss_segment")) {
			Array anim = boss_phase2 ? controller->boss_phase2_anim : Array();
			if (!boss_phase2) {
				anim.push_back((int64_t)1);
				anim.push_back((int64_t)2112);
			}
			batch.animprops(pack.boss_objid(), py::to_int(anim[0]), py::to_int(anim[1]));
		} else if (kind == Variant("boss_phase")) {
			boss_phase2 = true;
			Variant av = event.get("anim", Variant());
			Array anim = py::truthy(av) ? (Array)av : Array();
			if (anim.is_empty()) {
				anim.push_back((int64_t)2);
				anim.push_back((int64_t)4224);
			}
			batch.animprops(pack.boss_objid(), py::to_int(anim[0]), py::to_int(anim[1]));
		} else if (kind == Variant("boss_vulnerable")) {
			batch.modify(pack.boss_objid(), "INVULNERABLE", Variant(), false);
		} else if (kind == Variant("death")) {
			begin_death();
		}
	}

	void damage_boss(int64_t value) {
		if (!controller) {
			return;
		}
		controller->add_damage((double)value, pack.boss_objid());
		if (phase == "fighting") {
			total_boss_damage += (double)value;
			batch.modify(pack.boss_objid(), "HITPOINTS", py::round(controller->boss_hp));
		}
	}

	void sync_player() {
		const PlayerState *state = bridge->player();
		if (state != nullptr) {
			player = state;
		}
		Array events = bridge->poll_events();
		for (int64_t i = 0; i < events.size(); i++) {
			if (events[i].get_type() != Variant::DICTIONARY) {
				continue;
			}
			Dictionary event = events[i];
			if (event.get("kind", Variant()) != Variant("damage")) {
				continue;
			}
			Variant v = event.get("victim", Variant()), val = event.get("value", Variant());
			int64_t victim = py::truthy(v) ? py::to_int(v) : 0;
			int64_t value = py::truthy(val) ? py::to_int(val) : 0;
			if (value <= 0) {
				continue;
			}
			if (blocks.has(victim)) {
				if (phase == "fighting" && controller) {
					controller->add_damage((double)value, victim);
					total_block_damage += (double)value;
				}
			} else if (victim == pack.boss_objid()) {
				if (phase == "fighting") {
					damage_boss(value);
				}
			} else if (zombies.has(victim)) {
				damage_zombie(victim, value);
			}
		}
	}

	// Test only: BARSTEAK_LAB_MID_ZOMBIES=N puts N zombies on the room's
	// floors as the fight starts (the population stress check,
	// research/tools/wire/lab_mid_stress_wire_check.py). Its own random
	// stream, so the fight's draws are unchanged.
	void stress_spawn() {
		const char *env = std::getenv("BARSTEAK_LAB_MID_ZOMBIES");
		int64_t n = env != nullptr ? std::atoll(env) : 0;
		// the floors in the playable area (not the tops of the ceiling and the
		// sealed fill around the hall)
		std::vector<const Terrain::S *> floors;
		for (auto &s : terrain.surfaces) {
			if (s.w >= 2 * ZOMBIE_WMP && terrain.place(s.x + s.w / 2 - ZOMBIE_WMP / 2, s.y - ZOMBIE_HMP, ZOMBIE_WMP, ZOMBIE_HMP, s.w, 0, std::make_pair(s.x, s.x + s.w))) {
				floors.push_back(&s);
			}
		}
		if (n <= 0 || floors.empty()) {
			return;
		}
		PyRandom r(0x5A0B1E);
		for (int64_t i = 0; i < n; i++) {
			const Terrain::S &s = *floors[(size_t)i % floors.size()];
			auto at = terrain.place(s.x + (double)r.randint(0, (int64_t)(s.w - ZOMBIE_WMP)), s.y - ZOMBIE_HMP, ZOMBIE_WMP, ZOMBIE_HMP, s.w, 0,
					std::make_pair(s.x, s.x + s.w));
			if (at) {
				spawn_zombie((*at)[0], (*at)[1]);
			}
		}
	}

	// Test only (BARSTEAK_LAB_MID_PERF=1 or a stress run): every 5 s of room
	// time, the kernel step's mean and worst wall time and the encoded
	// Delta's mean size (LAB_MID_PERF, read by the stress check).
	bool perf_log = std::getenv("BARSTEAK_LAB_MID_PERF") != nullptr || std::getenv("BARSTEAK_LAB_MID_ZOMBIES") != nullptr;
	double perf_since = 0, perf_us = 0, perf_max_us = 0, perf_bytes = 0;
	int64_t perf_steps = 0;
	void perf_note(std::chrono::steady_clock::time_point started, int64_t bytes) {
		double us = (double)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - started).count();
		perf_us += us;
		perf_max_us = std::max(perf_max_us, us);
		perf_bytes += (double)bytes;
		perf_steps += 1;
		if (room_time - perf_since >= 5.0) {
			UtilityFunctions::print("LAB_MID_PERF zombies=", (int64_t)zombies.size(), " seeds=", (int64_t)seeds.size(), " steps=", perf_steps,
					" step_us_avg=", (int64_t)(perf_us / (double)perf_steps), " step_us_max=", (int64_t)perf_max_us,
					" delta_bytes_avg=", (int64_t)(perf_bytes / (double)perf_steps));
			perf_since = room_time;
			perf_us = perf_max_us = perf_bytes = 0;
			perf_steps = 0;
		}
	}

	// Test only: BARSTEAK_LAB_MID_DEATH_AT=<s> starts the boss's death that
	// many seconds into the fight, as its last hit would (the room's end:
	// native/standalone/tools/lab_mid_death_check.py). -1: off.
	double death_at = []() {
		const char *env = std::getenv("BARSTEAK_LAB_MID_DEATH_AT");
		return env != nullptr ? std::atof(env) : -1.0;
	}();

	void step(double dt) override {
		auto step_started = std::chrono::steady_clock::now();
		sync_player();
		room_time += dt;
		phase_time += dt;
		if (phase == "waiting" && player != nullptr) {
			phase = "fighting";
			phase_time = 0.0;
			controller = std::make_unique<Controller>(pack, &rng);
			boss_phase2 = false;
			patrol_next_at = room_time + pnum(sub(sub(pack.mechanics, "boss_motion"), "patrol"), "first_patrol_s", 20.5);
			stress_spawn();
		}
		if (phase == "fighting" && death_at >= 0 && phase_time >= death_at) {
			begin_death();
		}
		if (phase == "fighting") {
			Array events = controller->step(dt);
			for (int64_t i = 0; i < events.size(); i++) {
				handle_event(events[i]);
				if (phase != "fighting") {
					break;
				}
			}
			if (phase == "fighting") {
				step_boss_script(dt);
				step_seeds(dt);
				step_zombies(dt);
				step_bullets(dt);
			}
		} else if (phase == "death") {
			step_seeds(dt);
			step_zombies(dt);
			step_bullets(dt);
			step_death(dt);
		} else if (phase == "done") {
			step_seeds(dt);
			step_zombies(dt);
			step_bullets(dt);
			// the run drops the chest on done() (its chest_due), two
			// publications on; the boss and the false wall go just after it
			death_time += dt;
			if (!door_open && death_time >= death_duration + DEATH_END_EXTRA + GONE_AFTER_DONE_S) {
				open_door();
			}
		}
		std::string err;
		if (!pending_loot.empty()) {
			Dictionary delta;
			delta["createloot_"] = pending_loot.front();
			pending_loot.pop_front();
			server->send_delta(layouts->encode("Delta", delta, &err));
		}
		wire_time_ms += dt * 1000.0;
		int64_t target_ms = py::round(wire_time_ms);
		batch.dt = target_ms - sent_time_ms;
		sent_time_ms = target_ms;
		PackedByteArray encoded = batch.encode(&err);
		int64_t encoded_size = encoded.size();
		server->send_delta(encoded);
		if (perf_log) {
			perf_note(step_started, encoded_size);
		}
		frames += 1;
		batch.clear();
		batch.dt = 0;
	}

	Dictionary status() override {
		Dictionary info;
		info["map"] = "lab_mid";
		info["phase"] = py::str(phase);
		info["time"] = round_to(room_time, 3);
		info["seeds"] = (int64_t)seeds.size();
		info["zombies"] = (int64_t)zombies.size();
		info["bullets"] = (int64_t)bullets.size();
		info["block_damage"] = total_block_damage;
		info["boss_damage"] = total_boss_damage;
		info["frames"] = frames;
		if (controller) {
			info["mid"] = controller->status();
		}
		if (player != nullptr) {
			info["player"] = dict({ { "x", player->xmp }, { "y", player->ymp }, { "hp", player->hp } });
		}
		return info;
	}

	// run_generation.runtime_terrain_ids: pack.scene without its inventory
	void terrain_ids(const std::set<int64_t> &terrain_set, std::set<int64_t> &out) const override {
		Array keys = pack.scene.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			if (keys[i] == Variant("inventory")) {
				continue;
			}
			String key = keys[i];
			Variant value = pack.scene[keys[i]];
			if (key.ends_with("_id") && value.get_type() == Variant::INT && terrain_set.count((int64_t)value)) {
				out.insert((int64_t)value);
			}
			terrain_visit(value, terrain_set, out);
		}
	}
};

} // namespace

std::unique_ptr<Runtime> mid_session(Transport *server, Bridge *bridge, Archive &archive, const Dictionary &recipe, int64_t seed, std::string *error, bool live) {
	auto session = std::make_unique<Session>(server, bridge, archive, recipe, seed);
	session->live_population = live;
	session->static_objects = recipe.get("objects", Variant()).get_type() == Variant::DICTIONARY ? Dictionary(recipe["objects"]).size() : 0;
	if (session->pack.boss_objid() != 3 || session->pack.block_ids() != std::vector<int64_t>{ 4, 5, 6, 7, 8, 9, 10, 11 }) {
		*error = "ETL compiled Mid no longer matches the measured controller";
	}
	session->next_objid = std::max(session->next_objid, gen::max_key(recipe["objects"]) + 1000);
	return session;
}

} // namespace lab
} // namespace fullrun
