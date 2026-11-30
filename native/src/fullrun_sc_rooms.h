#pragma once

// The Star Cathedral's exploration rooms, shared by fullrun_sc_mech.cpp and
// fullrun_sc_enemies.cpp (research/docs/FULL_RUN_NATIVE_PORT.md):
// localserver/maps/sc_run physics.py, mechanic_helpers.py, abilities.py,
// presentation.py, with efb_run/abilities.py's prop/move/Ownership/NativeTrack
// that mechanics.py borrows. Controller state is kept in Python-shaped
// Dictionaries, as the controllers keep it: run_generation's terrain-id walk
// visits them as it visits the Python objects' attributes.

#include "fullrun_actors.h"
#include "fullrun_efb_live.h"
#include "fullrun_gen.h"
#include "fullrun_py_random.h"
#include "fullrun_snapshot.h"
#include "names.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace fullrun {
namespace sc {
namespace rooms {

using namespace godot;
using gen::num;

constexpr double PI = 3.141592653589793;
constexpr double INF = std::numeric_limits<double>::infinity();

// ---------------------------------------------------------------- values

// One key String and one lookup per read (has + [] built and hashed the key
// twice; MEASURED hot in the Cathedral's per-step enemy loop, 2026-11-10).
inline Variant pget(const Dictionary &d, const char *k, const Variant &f = Variant()) { return d.get(String(k), f); }
inline double pnum(const Dictionary &d, const char *k, double f = 0) {
	const String key(k);
	if (!d.has(key)) {
		return f;
	}
	Variant v = d[key];
	return v.get_type() == Variant::NIL ? f : num(v);
}
inline Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}
inline Array arr(std::initializer_list<Variant> v) {
	Array a;
	for (auto &x : v) {
		a.push_back(x);
	}
	return a;
}
inline Array pt(double x, double y) { return arr({ x, y }); }
inline bool is_nil(const Variant &v) { return v.get_type() == Variant::NIL; }
// Python ==, None included
inline bool same(const Variant &a, const Variant &b) {
	if (is_nil(a) || is_nil(b)) {
		return is_nil(a) && is_nil(b);
	}
	if (a.get_type() == Variant::STRING || b.get_type() == Variant::STRING) {
		return a.get_type() == b.get_type() && (String)a == (String)b;
	}
	if (a.get_type() == Variant::ARRAY && b.get_type() == Variant::ARRAY) {
		Array x = a, y = b;
		if (x.size() != y.size()) {
			return false;
		}
		for (int64_t i = 0; i < x.size(); i++) {
			if (!same(x[i], y[i])) {
				return false;
			}
		}
		return true;
	}
	return py::eq(a, b);
}
inline double dist(double ax, double ay, double bx, double by) { return py::hypot(ax - bx, ay - by); }
inline std::string repr(const Variant &v) {
	switch (v.get_type()) {
		case Variant::NIL: return "None";
		case Variant::BOOL: return (bool)v ? "True" : "False";
		case Variant::INT: return std::to_string((int64_t)v);
		case Variant::FLOAT: return py::float_repr((double)v);
		case Variant::STRING: return "'" + py::utf8(v) + "'";
		case Variant::ARRAY: {
			Array a = v;
			std::string s = "(";
			for (int64_t i = 0; i < a.size(); i++) {
				s += (i ? ", " : "") + repr(a[i]);
			}
			return s + (a.size() == 1 ? ",)" : ")");
		}
		default: return py::utf8(String(v));
	}
}
// a row's position as Python keeps it (ints until it first moves)
inline Variant pos_value(const Actor &row, int axis) {
	return row.pos_int[axis] ? Variant((int64_t)row.pos[axis]) : Variant(row.pos[axis]);
}
inline Array pos_of(const Actor &row) { return arr({ pos_value(row, 0), pos_value(row, 1) }); }
inline bool is_terrain(const Actor &row) {
	Variant k = row.props.get(N().terraintype, Variant());
	return py::eq(k, (int64_t)1) || py::eq(k, (int64_t)2);
}

struct Box {
	double x, y, w, h;
};
inline Box rect(const Actor &row) { return { row.pos[0], row.pos[1], row.w(), row.h() }; }
inline std::array<double, 2> center(const Actor &row) { return { row.pos[0] + row.w() / 2, row.pos[1] + row.h() / 2 }; }
inline std::array<double, 2> center(const PlayerState *p) { return { (double)p->cx(), (double)p->cy() }; }

// ---------------------------------------------------------------- players

// sc_run/abilities.players: {objid: player}, alive ones
inline std::vector<const PlayerState *> players(ActorSession *host) {
	std::vector<const PlayerState *> values = host->players;
	if (values.empty() && host->player != nullptr) {
		values.push_back(host->player);
	}
	std::vector<const PlayerState *> out;
	for (const PlayerState *p : values) {
		if (p != nullptr && p->alive) {
			out.push_back(p);
		}
	}
	return out;
}
inline const PlayerState *player_by_key(ActorSession *host, const Variant &key) {
	if (is_nil(key)) {
		return nullptr;
	}
	for (const PlayerState *p : players(host)) {
		if (py::eq(p->objid, key)) {
			return p;
		}
	}
	return nullptr;
}
// efb_run/abilities.nearest: the first closest
inline const PlayerState *nearest(ActorSession *host, double px, double py_) {
	const PlayerState *best = nullptr;
	double bd = 0;
	for (const PlayerState *p : players(host)) {
		auto c = center(p);
		double d = dist(c[0], c[1], px, py_);
		if (best == nullptr || d < bd) {
			best = p;
			bd = d;
		}
	}
	return best;
}

// ---------------------------------------------------------------- physics

struct TRow {
	int64_t oid;
	double x, y, w, h;
	int64_t kind, shape;
};
using Terrain = std::vector<TRow>;

// physics.geometry. Built for every sweep (a Cathedral turret shot each, every
// step): the terrain test comes before the tag and vid tests (most actors
// are not terrain; all three only read) and the keys are the library's own
// (names.h). MEASURED 2026-11-10 (SC lag session): over half of a turret
// room's kernel step. Same rows, same order.
inline Terrain geometry(ActorSession *host) {
	Terrain out;
	for (int64_t oid : host->actors.order) {
		const Actor &row = *host->actors.find(oid);
		if (row.dead) {
			continue;
		}
		// is_terrain(row), its terraintype read once for the row too
		Variant kind = row.props.get(N().terraintype, Variant());
		if (!(py::eq(kind, (int64_t)1) || py::eq(kind, (int64_t)2)) || (row.tagged("_sc_projectile") && row.vid != "sc.golemb")) {
			continue;
		}
		out.push_back({ oid, row.pos[0], row.pos[1], row.w(), row.h(), py::to_int(kind),
				py::to_int(row.props.get(N().shapetype, (int64_t)0)) });
	}
	return out;
}
inline std::optional<double> shape_hit(const TRow &t, double sx, double sy, double ex, double ey, double w, double h) {
	return efb::swept_shape(t.x, t.y, t.w, t.h, t.shape, sx, sy, ex, ey, w, h, true, 1.);
}
inline std::optional<double> top_of(const TRow &t, double x, double width, bool upper = true) {
	return efb::surface(t.x, t.y, t.w, t.h, t.shape, x, width, upper);
}
inline bool contains(const std::vector<int64_t> &v, int64_t x) { return std::find(v.begin(), v.end(), x) != v.end(); }
// physics.clear
inline bool clear(ActorSession *host, Box b, const std::vector<int64_t> &ignore = {}) {
	for (const TRow &t : geometry(host)) {
		if (contains(ignore, t.oid) || t.kind != 1) {
			continue;
		}
		if (shape_hit(t, b.x, b.y, b.x, b.y, b.w, b.h)) {
			return false;
		}
	}
	return true;
}
// physics.sweep: (t, oid) of the first solid hit
inline std::optional<std::pair<double, int64_t>> sweep(const Terrain &terrain, double sx, double sy, double ex, double ey, double w, double h,
		const std::vector<int64_t> &ignore = {}) {
	std::optional<std::pair<double, int64_t>> best;
	for (const TRow &t : terrain) {
		if (t.kind != 1 || contains(ignore, t.oid)) {
			continue;
		}
		auto at = shape_hit(t, sx, sy, ex, ey, w, h);
		if (at) {
			std::pair<double, int64_t> c{ *at, t.oid };
			if (!best || c < *best) {
				best = c;
			}
		}
	}
	return best;
}
inline const TRow *find_row(const Terrain &terrain, int64_t oid) {
	for (const TRow &t : terrain) {
		if (t.oid == oid) {
			return &t;
		}
	}
	return nullptr;
}

// physics.ground over a body (x, y, w, h, id) and its state dict
inline std::array<double, 2> ground(const Terrain &terrain, int64_t id, Box b, Dictionary &state, double dt, double vx, double gravity,
		bool drop = false, double terminal = 220000.) {
	double x = b.x, y = b.y, w = b.w, h = b.h;
	double vy = pnum(state, "vy", 0.);
	Variant support = pget(state, "support");
	double nx = x + vx * dt;
	auto hit = sweep(terrain, x, y, nx, y, w, h, { id });
	if (hit) {
		nx = x + (nx - x) * std::max(0., hit->first - 1e-7);
	}
	double ny = y + vy * dt + .5 * gravity * dt * dt;
	state["vy"] = std::min(vy + gravity * dt, terminal);
	state["grounded"] = false;
	state["support"] = Variant();
	state["blocked"] = hit.has_value();
	if (drop && !state.has("drop_support")) {
		state["drop_support"] = support;
	}
	if (!is_nil(pget(state, "drop_support"))) {
		const TRow *old = find_row(terrain, py::to_int(state["drop_support"]));
		if (old == nullptr || y > old->y + old->h + 1) {
			state.erase("drop_support");
		}
	}
	std::optional<std::pair<double, int64_t>> floor;
	std::vector<double> ceilings;
	double newvy = num(state["vy"]);
	Variant ds = pget(state, "drop_support");
	for (const TRow &t : terrain) {
		if (t.oid == id) {
			continue;
		}
		auto top = top_of(t, nx, w);
		if (!top) {
			continue;
		}
		auto oldtop = top_of(t, x, w);
		if (newvy >= 0 && !(t.kind == 2 && py::eq(t.oid, ds) && !is_nil(ds))) {
			double before = oldtop ? *oldtop : *top;
			if (y + h <= before + 1 && ny + h >= *top - 1) {
				std::pair<double, int64_t> c{ *top, t.oid };
				if (!floor || c < *floor) {
					floor = c;
				}
			}
		}
		if (t.kind == 1 && vy < 0) {
			auto bottom = top_of(t, nx, w, false);
			if (bottom && y >= *bottom - 1 && ny <= *bottom) {
				ceilings.push_back(*bottom);
			}
		}
	}
	if (floor) {
		ny = floor->first - h;
		state["vy"] = 0.;
		state["grounded"] = true;
		state["support"] = floor->second;
	} else if (!ceilings.empty()) {
		double m = ceilings[0];
		for (double c : ceilings) {
			if (c > m) {
				m = c;
			}
		}
		ny = m;
		state["vy"] = 0.;
	}
	return { nx, ny };
}

// physics.edge_ahead
inline bool edge_ahead(const Terrain &terrain, int64_t id, Box b, double direction, double distance) {
	double foot = b.x + b.w / 2 + direction * (b.w / 2 + distance);
	for (const TRow &t : terrain) {
		if (t.oid == id || !(t.x <= foot && foot <= t.x + t.w)) {
			continue;
		}
		auto top = top_of(t, foot, 1.);
		if (top && std::fabs(*top - b.y - b.h) < 24 * 256) {
			return false;
		}
	}
	return true;
}

// physics.flight
inline std::pair<std::array<double, 2>, std::optional<std::pair<double, int64_t>>> flight(const Terrain &terrain, int64_t id, Box b, double vx, double vy,
		double dt, std::vector<int64_t> ignore = {}) {
	std::array<double, 2> end{ b.x + vx * dt, b.y + vy * dt };
	ignore.insert(ignore.begin(), id);
	auto hit = sweep(terrain, b.x, b.y, end[0], end[1], b.w, b.h, ignore);
	if (hit) {
		double f = std::max(0., hit->first - 1e-7);
		end = { b.x + (end[0] - b.x) * f, b.y + (end[1] - b.y) * f };
	}
	return { end, hit };
}

// physics.ground_wave
inline std::pair<std::array<double, 2>, bool> ground_wave(const Terrain &terrain, int64_t id, Box b, double vx, double dt) {
	double target = b.x + vx * dt;
	int64_t steps = std::max((int64_t)1, (int64_t)std::ceil(std::fabs(target - b.x) / (8 * 256)));
	std::array<double, 2> last{ b.x, b.y };
	for (int64_t index = 0; index < steps + 1; index++) {
		double nx = b.x + (target - b.x) * (double)index / (double)steps;
		std::optional<double> best;
		double bestd = 0;
		for (const TRow &t : terrain) {
			if (t.oid == id) {
				continue;
			}
			auto top = top_of(t, nx + b.w / 2, 1);
			if (!top || std::fabs(*top - (last[1] + b.h)) > 8 * 256) {
				continue;
			}
			double d = std::fabs(*top - last[1] - b.h);
			if (!best || d < bestd) {
				best = *top;
				bestd = d;
			}
		}
		if (!best) {
			return { last, false };
		}
		double ny = *best - b.h;
		if (sweep(terrain, last[0], last[1], nx, ny, b.w, b.h, { id })) {
			return { last, false };
		}
		last = { nx, ny };
	}
	return { last, true };
}

// physics.sinusoid / MechanismTrack's sine lane
inline std::array<double, 2> sine_position(const Dictionary &s, std::array<double, 2> origin, double ms) {
	double theta = radians(pnum(s, "angle", 0));
	int64_t velocity = py::to_int(pget(s, "vel", (int64_t)0));
	double travel = (double)(velocity >> 8) * ms;
	double period = std::max(1., pnum(s, "period", 1000));
	double phase = pnum(s, "offset", 0) + std::trunc((velocity ? travel / (period * 256) : ms / period) * 360);
	double wave = pnum(s, "amp", 0) * std::sin(radians(phase));
	return { pnum(s, "xmp", origin[0]) + travel * std::cos(theta) - wave * std::sin(theta),
		pnum(s, "ymp", origin[1]) + travel * std::sin(theta) + wave * std::cos(theta) };
}
inline std::array<double, 2> sinusoid(const Dictionary &movement, std::array<double, 2> origin, double elapsed) {
	Dictionary s = movement["sin"];
	return sine_position(s, origin, elapsed * 1000 + pnum(s, "pos", 0));
}

// ---------------------------------------------------------------- wire helpers

inline void geometry_changed(ActorSession *host) { host->geometry_epoch += 1; }

inline void send_value(ActorSession *host, int64_t oid, const String &upper, const Variant &value) {
	if (is_nil(value)) {
		host->batch.modify(oid, upper);
	} else if (value.get_type() == Variant::BOOL) {
		host->batch.modify(oid, upper, Variant(), value);
	} else if (value.get_type() == Variant::STRING) {
		host->batch.modify(oid, upper, Variant(), Variant(), value);
	} else {
		host->batch.modify(oid, upper, py::round(num(value)));
	}
}
// sc_run/abilities.prop
inline void prop(ActorSession *host, int64_t oid, const String &name, const Variant &value) {
	Actor *row = host->actor(oid);
	if (row == nullptr || (row->props.has(name) && same(row->props[name], value))) {
		return;
	}
	row->props[name] = value;
	if (name == "vid") {
		row->vid = value;
	}
	send_value(host, oid, name.to_upper(), value);
}
// efb_run/abilities.prop (mechanics.py's)
inline void eprop(ActorSession *host, int64_t oid, const String &name, const Variant &value) {
	Actor *row = host->actor(oid);
	String lower = name.to_lower();
	if (row == nullptr || same(row->props.get(lower, Variant()), value)) {
		return;
	}
	row->props[lower] = value;
	if (lower == "vid") {
		row->vid = value;
	}
	if (lower == "terraintype" || lower == "wmp" || lower == "hmp" || lower == "shapetype") {
		geometry_changed(host);
	}
	send_value(host, oid, name.to_upper(), value);
}
// sc_run/abilities.move (efb's also marks moved terrain changed)
inline void move(ActorSession *host, int64_t oid, double x, double y, double dt, const Variant &pose = Variant(), const Variant &facing = Variant(),
		bool efb = false) {
	Actor *row = host->actor(oid);
	if (row == nullptr) {
		return;
	}
	double old[2] = { row->pos[0], row->pos[1] };
	row->pos[0] = x;
	row->pos[1] = y;
	row->pos_int[0] = row->pos_int[1] = false;
	row->vel[0] = dt ? (x - old[0]) / dt : 0.;
	row->vel[1] = dt ? (y - old[1]) / dt : 0.;
	if (old[0] != x || old[1] != y) {
		if (efb && is_terrain(*row)) {
			geometry_changed(host);
		}
		int64_t interval = host->in_step ? host->slice_ms : py::round(dt * 1000);
		host->batch.move_to(oid, py::round(x), py::round(y), std::max((int64_t)1, interval), 0);
	}
	if (!is_nil(pose)) {
		(efb ? eprop : prop)(host, oid, "pose", pose);
	}
	if (!is_nil(facing)) {
		(efb ? eprop : prop)(host, oid, "facing", facing);
	}
}
inline Dictionary zero_move() { return dict({ { "vel", dict({ { "xvel", (int64_t)0 }, { "yvel", (int64_t)0 } }) } }); }
// abilities.stop_motion
inline void stop_motion(ActorSession *host, int64_t oid) {
	Actor *row = host->actor(oid);
	row->props["move"] = zero_move();
	host->batch.modify(oid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move",
			dict({ { "vel_", dict({ { "xvel_", (int64_t)0 }, { "yvel_", (int64_t)0 } }) } }), 0);
}
// mechanic_helpers.clear
inline void clear_prop(ActorSession *host, int64_t oid, const String &name) {
	Actor *row = host->actor(oid);
	if (row == nullptr || !row->props.has(name)) {
		return;
	}
	row->props.erase(name);
	host->batch.modify(oid, name.to_upper());
	if (name == "terraintype" || name == "wmp" || name == "hmp" || name == "shapetype") {
		geometry_changed(host);
	}
}
// mechanic_helpers.set_motion
inline void set_motion(ActorSession *host, int64_t oid, const Dictionary &movement) {
	Actor *row = host->actor(oid);
	row->props["move"] = py::deepcopy(movement);
	host->batch.modify(oid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", host->normalize("Properties_Move", movement), 0);
}
// mechanic_helpers.stop
inline void stop(ActorSession *host, int64_t oid) {
	clear_prop(host, oid, "move");
	Actor *row = host->actor(oid);
	if (row != nullptr) {
		row->vel[0] = row->vel[1] = 0.;
	}
}
// mechanic_helpers.place
inline void place(ActorSession *host, int64_t oid, double x, double y) {
	Actor *row = host->actor(oid);
	if (row == nullptr) {
		return;
	}
	stop(host, oid);
	int64_t p[2] = { py::round(x), py::round(y) };
	const char *fields[2] = { "xmp", "ymp" };
	for (int i = 0; i < 2; i++) {
		row->pos[i] = (double)p[i];
		row->pos_int[i] = true;
		row->props[fields[i]] = p[i];
		host->batch.modify(oid, String(fields[i]).to_upper(), p[i]);
	}
	if (is_terrain(*row)) {
		geometry_changed(host);
	}
}
// mechanic_helpers.animate
inline void animate(ActorSession *host, int64_t oid, int64_t anim, int64_t duration, const String &sound = String()) {
	Actor *row = host->actor(oid);
	if (row == nullptr) {
		return;
	}
	row->props["animprops"] = dict({ { "animid", anim }, { "time", duration } });
	host->batch.animprops(oid, anim, duration);
	if (!sound.is_empty()) {
		host->batch.sound(oid, sound);
	}
}
// mechanic_helpers.distance_to_rect
inline double distance_to_rect(std::array<double, 2> p, Box b) {
	return py::hypot(std::max({ b.x - p[0], 0., p[0] - b.x - b.w }), std::max({ b.y - p[1], 0., p[1] - b.y - b.h }));
}

// efb_run/abilities.NativeTrack with mechanic_helpers.MechanismTrack's sine lane
struct Track {
	std::array<double, 2> origin;
	Dictionary movement;
	int64_t started_ms = 0;
	std::array<double, 2> position(ActorSession *host, int64_t clock_ms) const {
		if (movement.has("sin") && py::truthy(movement["sin"])) {
			Dictionary s = movement["sin"];
			double progress = (double)std::max((int64_t)0, clock_ms - started_ms) + pnum(s, "pos", 0);
			return sine_position(s, origin, progress);
		}
		int64_t elapsed = std::max((int64_t)0, clock_ms - started_ms);
		if (py::truthy(movement.get("waypoint", Variant()))) {
			std::string err;
			Dictionary waypoint = gen::normalize(*host->layouts, "Properties_Move_Waypoint", movement["waypoint"], &err);
			auto w = host->instance->snapshot->waypoint_state(waypoint, { origin[0], origin[1] }, (double)elapsed, &err);
			return { w.position.x, w.position.y };
		}
		NativeMotion motion(origin[0], origin[1]);
		motion.move = movement;
		Vec2d p = motion.position((double)elapsed / 1000.);
		return { p.x, p.y };
	}
};

// ---------------------------------------------------------------- presentation

class ScPresentation : public Presentation {
public:
	explicit ScPresentation(ActorSession *p_host) : host(p_host) {}
	ActorSession *host;

	bool once(int64_t oid, const std::string &key, const std::string &token) {
		Actor *row = host->actor(oid);
		if (row == nullptr) {
			return false;
		}
		auto f = row->once.find(key);
		if (f != row->once.end() && f->second == token) {
			return false;
		}
		row->once[key] = token;
		return true;
	}
	void sound(int64_t oid, const String &name, const std::string &token = "None") {
		if (once(oid, "sound:" + py::utf8(name), token)) {
			host->batch.sound(oid, name);
		}
	}
	void body_created(int64_t oid) override {
		Actor *row = host->actor(oid);
		if (row != nullptr && row->vid == "sc.aim" && host->pending_creates.count(oid)) {
			laser_segment_created(oid);
		}
	}
	void laser_segment_created(int64_t oid) {
		Actor *row = host->actor(oid);
		if (row != nullptr && row->vid == "sc.aim") {
			attack(oid, "sc.aim", 1, 264, "'birth'");
		}
	}
	void attack(int64_t oid, const String &vid, int64_t anim, int64_t time_ms, const std::string &token = "None") {
		std::string t = "(" + std::to_string(anim) + ", " + token + ")";
		if (!once(oid, "attack", t)) {
			return;
		}
		host->batch.animprops(oid, anim, time_ms);
		Actor *row = host->actor(oid);
		if (row != nullptr) {
			row->props["animprops"] = dict({ { "animid", anim }, { "time", time_ms } });
		}
		String sv = vid == "sc.egolem" ? String("sc.golem") : vid;
		const char *name = nullptr;
		if (sv == "sc.skeleton" && anim == 6) {
			name = "sc.skeletonswing";
		} else if (sv == "sc.golem" && anim == 4) {
			name = "sc.golemjump";
		} else if (sv == "sc.golem" && (anim == 9 || anim == 11)) {
			name = "sc.golemthrow";
		} else if ((sv == "sc.tank" || sv == "sc.flytank") && anim == 1) {
			name = "sc.laser";
		} else if (sv == "sc.assassin" && anim == 2) {
			name = "sc.burst";
		} else if (sv == "sc.eassassin" && anim == 1) {
			name = "sc.ghost";
		}
		if (name) {
			sound(oid, name, t);
		}
	}
	void projectile_created(int64_t oid, const String &vid) {
		const char *name = vid == "sc.shard" ? "sc.bombdrop" : vid == "sc.sliver" ? "sc.sliver" : vid == "sc.sliverx" ? "sc.sliverx" : nullptr;
		if (name) {
			sound(oid, name, "'birth'");
		}
		std::vector<int64_t> variants;
		int64_t duration = 0;
		if (vid == "sc.shard") {
			variants = { 1, 2 };
			duration = 198;
		} else if (vid == "sc.sliver") {
			variants = { 1 };
			duration = 198;
		} else if (vid == "sc.sliverx" || vid == "sc.monkb") {
			variants = { 1 };
			duration = 264;
		}
		if (variants.empty()) {
			return;
		}
		Actor *row = host->actor(oid);
		Dictionary current = row != nullptr && py::truthy(row->props.get("animprops", Variant())) ? (Dictionary)row->props["animprops"] : Dictionary();
		int64_t anim = py::to_int(pget(current, "animid", variants[0]));
		if (std::find(variants.begin(), variants.end(), anim) == variants.end()) {
			anim = variants[0];
		}
		attack(oid, vid, anim, duration, "'birth'");
	}
};
inline ScPresentation *presentation_of(ActorSession *host) { return static_cast<ScPresentation *>(host->presentation.get()); }

// esc_run (Pack::elite): the rooms' own health and hit constants x1.5 and
// x1.25, rounded up, as fullrun_sc.cpp elite_stats scales the archive's
// (INFERRED from r4's Elite Star Cathedral rule); the Star Cathedral's as they are.
inline bool elite_run(ActorSession *host) { return host != nullptr && host->pack != nullptr && host->pack->elite; }
inline int64_t elite_scaled(ActorSession *host, int64_t value, double factor) {
	return elite_run(host) && value > 0 ? (int64_t)std::ceil((double)value * factor) : value;
}
// USER-REQUESTED (2026-11-10, esc_run): "Things shoud move faster". The
// rooms' enemies move, and their shots and the mechanics' fly, 1.2x as fast:
// INFERRED from r4's Elite Star Cathedral squid_speed / projectile_speed 1.2
// (sc_arena.gd ELITE). Jumps, gravity, platforms and walls are the Star
// Cathedral's own.
constexpr double ELITE_SPEED = 1.2;
inline double elite_speed(ActorSession *host, double value) { return elite_run(host) ? value * ELITE_SPEED : value; }
inline int64_t elite_health(ActorSession *host, int64_t value) { return elite_scaled(host, value, 1.5); }
inline int64_t elite_hit(ActorSession *host, int64_t value) { return elite_scaled(host, value, 1.25); }

// a Python value walk for run_generation.runtime_terrain_ids
inline void visit_ids(const Variant &v, const std::set<int64_t> &terrain, std::set<int64_t> &out) { terrain_visit(v, terrain, out); }

class ScMechanics;
class ScEnemies;

std::unique_ptr<Controller> make_mechanics(ActorSession *host);
std::unique_ptr<Controller> make_enemies(ActorSession *host);
// mechanics.platform_deltas: oid -> (old, new, (w, h))
Dictionary platform_deltas(ActorSession *host);
// mechanics.pre_physics, mechanics.guardian_defeated, mechanics.tracks
void mechanics_pre_physics(ActorSession *host, double dt);
void mechanics_guardian_defeated(ActorSession *host, const Variant &oid);
bool mechanics_tracks(ActorSession *host, int64_t oid);
// ScMechanics.resume / ScEnemies.resume
void mechanics_resume(ActorSession *host, double elapsed);
// row['_sc_killed'] = True (mechanics keeps its guardian row's fate)
void mechanics_mark_killed(ActorSession *host, int64_t oid);
bool mechanics_retire_transient(ActorSession *host, int64_t oid);
void enemies_resume(ActorSession *host, double elapsed);
// ScProjectiles.shots / enemies.effects / owned sets, for _clear_transients
std::vector<int64_t> enemy_effects(ActorSession *host);
std::vector<int64_t> released_monk_orbs(ActorSession *host);
bool retire_transient(ActorSession *host, int64_t oid);

} // namespace rooms
} // namespace sc
} // namespace fullrun
