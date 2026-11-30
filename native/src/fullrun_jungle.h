#pragma once

// The Jungle fauna shared by the Elite Jungle's rooms and its encounters
// (localserver/maps/jungle_common/session.py JungleRoomActors, with
// JungleMidLiveSession._cocoon_tick/_spawn_egg and
// JungleBossLiveSession._snake_tick), for the full-run port
// (research/docs/FULL_RUN_NATIVE_PORT.md). A host (est_run/enemies.py
// ExplorationEnemies, the mid and boss sessions) supplies its own creation,
// wire sync, retirement, templates, target and transform.

#include <algorithm>
#include "fullrun_actors.h"
#include "fullrun_gen.h"
#include "fullrun_step60.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <optional>
#include <map>
#include <set>

namespace fullrun {
namespace jungle {

using namespace godot;
using Rect = std::array<double, 4>;
using gen::num;

constexpr double PI = 3.141592653589793;
// round(x, n) as CPython formats it
inline double round_to(double x, int digits) {
	char buffer[64];
	std::snprintf(buffer, sizeof buffer, "%.*f", digits, x);
	return std::strtod(buffer, nullptr);
}
using gen::num;
using Rect = std::array<double, 4>;

inline Variant pget(const Dictionary &d, const char *k, const Variant &f = (int64_t)0) { return d.has(k) ? d[k] : f; }
inline double pnum(const Dictionary &d, const char *k, double f = 0) { return d.has(k) ? num(d[k]) : f; }
inline Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}
inline double pmax(double a, double b) { return b > a ? b : a; }
inline double pmin(double a, double b) { return b < a ? b : a; }
inline std::string repr_double(double v) {
	char b[40];
	std::snprintf(b, sizeof b, "%.17g", v);
	return b;
}
// Python ==, for MOVE dictionaries
inline bool py_equal(const Variant &a, const Variant &b) {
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
	return ta == tb && a == b;
}
// `move or {}` / `.get(k) or {}`
inline Dictionary dict_or_empty(const Variant &v) { return py::truthy(v) && v.get_type() == Variant::DICTIONARY ? (Dictionary)v : Dictionary(); }


// --------------------------------------------------------------- surfaces

// a surface's key: an actor's objid, or ('surface', rect)
struct SurfKey {
	bool anonymous = false;
	int64_t oid = 0;
	Rect rect{ 0, 0, 0, 0 };
	bool operator<(const SurfKey &o) const {
		if (anonymous != o.anonymous) return anonymous < o.anonymous;
		if (!anonymous) return oid < o.oid;
		return rect < o.rect;
	}
	bool operator==(const SurfKey &o) const { return anonymous == o.anonymous && (anonymous ? rect == o.rect : oid == o.oid); }
};
struct Surf {
	SurfKey key;
	Rect rect;
	int64_t kind;
};

// est_run/enemies.py _Room over the host's actors
class EstRoom {
public:
	std::vector<Surf> rows;
	std::map<SurfKey, size_t> index;
	const Surf *get(const SurfKey &k) const {
		auto f = index.find(k);
		return f == index.end() ? nullptr : &rows[f->second];
	}
	void refresh(ActorSession *host) {
		rows.clear();
		index.clear();
		std::set<std::array<double, 5>> known;
		for (int64_t oid : host->actors.order) {
			Actor *row = host->actor(oid);
			Variant k = row->props.get("terraintype", (int64_t)0);
			int64_t kind = py::to_int(k);
			if (!(py::eq(k, (int64_t)1) || py::eq(k, (int64_t)2))) {
				continue;
			}
			Rect rect{ row->pos[0], row->pos[1], pnum(row->props, "wmp"), pnum(row->props, "hmp") };
			if (std::min(rect[2], rect[3]) > 0) {
				SurfKey key;
				key.oid = oid;
				index[key] = rows.size();
				rows.push_back({ key, rect, kind });
				known.insert({ rect[0], rect[1], rect[2], rect[3], (double)kind });
			}
		}
		// host.surfaces(): every live terrain row
		for (int64_t oid : host->actors.order) {
			Actor *row = host->actor(oid);
			Variant k = row->props.get("terraintype", Variant());
			if (!(py::eq(k, (int64_t)1) || py::eq(k, (int64_t)2))) {
				continue;
			}
			std::array<double, 5> r{ row->pos[0], row->pos[1], pnum(row->props, "wmp"), pnum(row->props, "hmp"), (double)py::to_int(k) };
			if (known.count(r)) {
				continue;
			}
			SurfKey key;
			key.anonymous = true;
			key.rect = { r[0], r[1], r[2], r[3] };
			auto f = index.find(key);
			if (f != index.end()) {
				rows[f->second] = { key, key.rect, (int64_t)r[4] };
			} else {
				index[key] = rows.size();
				rows.push_back({ key, key.rect, (int64_t)r[4] });
			}
		}
	}
};

// host.surfaces(): (x, y, w, h, terraintype) of each live terrain row
inline std::vector<std::array<double, 5>> host_surfaces(ActorSession *host) {
	std::vector<std::array<double, 5>> out;
	for (int64_t oid : host->actors.order) {
		Actor *row = host->actor(oid);
		Variant k = row->props.get("terraintype", Variant());
		if (py::eq(k, (int64_t)1) || py::eq(k, (int64_t)2)) {
			out.push_back({ row->pos[0], row->pos[1], pnum(row->props, "wmp"), pnum(row->props, "hmp"), (double)py::to_int(k) });
		}
	}
	return out;
}

struct Body {
	double x = 0, y = 0, w = 0, h = 0;
};

// live/terrain.py GroundMotion (avoid_edges unused: frogs never pass it)
class GroundMotion {
public:
	explicit GroundMotion(EstRoom *p_room) : room(p_room) {
		for (auto &s : room->rows) {
			previous[s.key] = { s.rect, s.kind };
		}
	}
	EstRoom *room;
	double gravity = 340000.0, vy = 0.0;
	std::optional<SurfKey> support;
	std::optional<Rect> support_rect;
	bool grounded = false, blocked = false, edge_blocked = false, jumping = false, passive = false, walked_off = false;
	double drop_until = 0.0, requested_vx = 0.0, vx = 0.0;
	double carry[2] = { 0.0, 0.0 };
	double terminal_speed = 160000.0;
	std::map<SurfKey, std::pair<Rect, int64_t>> previous;

	double fall_displacement(double dt) {
		double speed = pmin(vy, terminal_speed);
		double accelerated = pmin(dt, pmax(0.0, (terminal_speed - speed) / gravity));
		double distance = speed * accelerated + .5 * gravity * accelerated * accelerated;
		vy = pmin(terminal_speed, speed + gravity * dt);
		return distance + terminal_speed * (dt - accelerated);
	}

	bool step(Body &body, double dt, double p_vx, double now) {
		const std::vector<Surf> &surfaces = room->rows;
		std::map<SurfKey, std::pair<Rect, int64_t>> by_id;
		for (auto &s : surfaces) {
			if (!by_id.count(s.key)) {
				by_id[s.key] = { s.rect, s.kind };
			}
		}
		double start_x = body.x, start_y = body.y;
		bool was_grounded = grounded;
		requested_vx = p_vx;
		std::optional<std::pair<Rect, int64_t>> old_support;
		if (support) {
			auto f = by_id.find(*support);
			if (f != by_id.end()) {
				old_support = f->second;
			}
		}
		double carry_x = carry[0], carry_y = carry[1];
		const Surf *item = support ? room->get(*support) : nullptr;
		if (item != nullptr && support_rect && dt > 0) {
			carry_x = (item->rect[0] - (*support_rect)[0]) / dt;
			carry_y = (item->rect[1] - (*support_rect)[1]) / dt;
		}
		if (old_support && support_rect && now >= drop_until) {
			Rect rect = old_support->first;
			body.x += rect[0] - (*support_rect)[0];
			body.y += rect[1] - (*support_rect)[1];
		} else {
			if (was_grounded) {
				p_vx += carry_x;
				vy = carry_y;
				passive = true;
			}
			support.reset();
			grounded = false;
		}
		double old_x = body.x, old_y = body.y;
		body.x += p_vx * dt;
		vx = p_vx;
		blocked = false;
		edge_blocked = false;
		for (auto &s : surfaces) {
			double x = s.rect[0], y = s.rect[1], w = s.rect[2], h = s.rect[3];
			if (s.kind != 1 || !(body.y < y + h && body.y + body.h > y)) {
				continue;
			}
			if (p_vx > 0 && old_x + body.w <= x && body.x + body.w > x) {
				body.x = x - body.w;
				blocked = true;
			} else if (p_vx < 0 && old_x >= x + w && body.x < x + w) {
				body.x = x + w;
				blocked = true;
			}
		}
		if (blocked) {
			vx = 0.0;
		}
		double air_dt = dt;
		if (old_support && was_grounded && now >= drop_until) {
			double top = old_support->first[1];
			std::vector<const Surf *> supported;
			for (auto &s : surfaces) {
				if (std::fabs(s.rect[1] - top) <= 1 && body.x < s.rect[0] + s.rect[2] && body.x + body.w > s.rect[0]) {
					supported.push_back(&s);
				}
			}
			if (!supported.empty()) {
				// min(supported, key=lambda p: p[0] != self.support)
				const Surf *pick = supported[0];
				for (const Surf *s : supported) {
					if (support && s->key == *support) {
						pick = s;
						break;
					}
				}
				if (!(support && pick->key == *support)) {
					pick = supported[0];
				}
				support = pick->key;
				support_rect = pick->rect;
				body.y = pick->rect[1] - body.h;
				vy = 0.0;
				grounded = true;
				passive = jumping = false;
				walked_off = false;
				carry[0] = carry_x;
				carry[1] = carry_y;
				previous = by_id;
				return true;
			}
			double own_vx = requested_vx;
			if (own_vx) {
				double x = old_support->first[0], w = old_support->first[2];
				double edge = own_vx > 0 ? x + w : x - body.w;
				double crossing = pmax(0.0, pmin(dt, (edge - old_x) / own_vx));
				air_dt = dt - crossing;
			}
			vx = own_vx + carry_x;
			vy = carry_y;
			passive = true;
			walked_off = own_vx != 0;
		}
		double new_y = old_y + fall_displacement(air_dt);
		const Surf *landing = nullptr, *ceiling = nullptr;
		double landing_f = 0, ceiling_f = 0;
		for (auto &s : surfaces) {
			double x = s.rect[0], y = s.rect[1], w = s.rect[2], h = s.rect[3];
			if (s.kind == 2 && now < drop_until) {
				continue;
			}
			Rect prev = s.rect;
			auto pf = previous.find(s.key);
			if (pf != previous.end() && pf->second.second == s.kind) {
				prev = pf->second.first;
			}
			double px = prev[0], py_ = prev[1], ph = prev[3];
			double a = start_y + body.h - py_, b = new_y + body.h - y;
			bool skip = false;
			if (a <= 1 && b >= 0 && b >= a) {
				if (was_grounded && std::fabs(a) <= 1 && !(body.x < x + w && body.x + body.w > x)) {
					skip = true;
				} else {
					double fraction = b > a ? pmax(0, pmin(1, -a / (b - a))) : 0;
					double bx = start_x + (body.x - start_x) * fraction;
					double lx = px + (x - px) * fraction;
					if (bx < lx + w && bx + body.w > lx && (landing == nullptr || fraction < landing_f)) {
						landing = &s;
						landing_f = fraction;
					}
				}
			}
			if (skip) {
				continue;
			}
			a = start_y - (py_ + ph);
			b = new_y - (y + h);
			if (s.kind == 1 && a >= 0 && b < 0) {
				double fraction = pmax(0, pmin(1, -a / (b - a)));
				double bx = start_x + (body.x - start_x) * fraction;
				double lx = px + (x - px) * fraction;
				if (bx < lx + w && bx + body.w > lx && (ceiling == nullptr || fraction < ceiling_f)) {
					ceiling = &s;
					ceiling_f = fraction;
				}
			}
		}
		grounded = landing != nullptr;
		if (landing) {
			support = landing->key;
			support_rect = landing->rect;
			body.y = landing->rect[1] - body.h;
			vy = 0.0;
			jumping = false;
			passive = false;
			carry[0] = carry[1] = 0.0;
		} else {
			support.reset();
			support_rect.reset();
			body.y = ceiling ? ceiling->rect[1] + ceiling->rect[3] : new_y;
			if (ceiling) {
				vy = 0.0;
				jumping = false;
			}
		}
		previous = by_id;
		return grounded;
	}

	void jump(double velocity, Body *body) {
		if (body != nullptr && support && support_rect) {
			const Surf *item = room->get(*support);
			if (item != nullptr && (item->kind == 1 || item->kind == 2)) {
				body->x += item->rect[0] - (*support_rect)[0];
				body->y += item->rect[1] - (*support_rect)[1];
				previous.clear();
				for (auto &s : room->rows) {
					previous[s.key] = { s.rect, s.kind };
				}
			}
		}
		vy = -std::fabs(velocity);
		jumping = true;
		passive = false;
		grounded = false;
		support.reset();
		support_rect.reset();
	}
};


// jungle_mid/orbits.py Orbit: one ring orbiter's native ellipse
struct Orbit {
	int64_t sign = 1;
	double radius = 0.;
	int64_t completed = 0, target = 1;
	int64_t period = 0;
	double phase = 0, hold_until = 0, step_mp = 0, speed_mp_s = 0, period_factor = 0;

	Orbit(int64_t member, int64_t wave, double born, const Dictionary &config) {
		sign = py::mod(wave, (int64_t)2) ? -1 : 1;
		period = (int64_t)num(config["initial_period_ms"]);
		phase = py::mod((double)(member + 1) / 5, 1.0);
		hold_until = born + num(config["birth_hold_s"]);
		step_mp = num(config["step_mp"]);
		speed_mp_s = num(config["radial_speed_mp_s"]);
		period_factor = num(config["period_factor"]);
	}
	void expand() { target += 1; }
	// whether a native MOVE change is required at this boundary
	bool advance(double start, double end) {
		bool changed = start < hold_until && hold_until <= end;
		double cursor = start;
		while (cursor < end - 1e-10) {
			if (cursor < hold_until) {
				double seconds = std::min(end, hold_until) - cursor;
				phase = py::mod(phase + seconds * 1000 / (double)period, 1.0);
				cursor += seconds;
				continue;
			}
			double distance = (double)(completed + 1) * step_mp - radius;
			bool growth = completed < target;
			double seconds = growth ? std::min(end - cursor, distance / speed_mp_s) : end - cursor;
			phase = py::mod(phase + seconds * 1000 / (double)period, 1.0);
			if (growth) {
				radius += speed_mp_s * seconds;
			}
			cursor += seconds;
			if (growth && distance <= speed_mp_s * seconds + 1e-6) {
				completed += 1;
				radius = (double)completed * step_mp;
				period = (int64_t)((double)period * period_factor);
				changed = true;
			}
		}
		return changed;
	}
	bool growing(double at) const { return at >= hold_until && completed < target; }
	Dictionary wire(int64_t parent, double at) const {
		Dictionary ellipse;
		ellipse["xmp"] = (int64_t)4096;
		ellipse["ymp"] = (int64_t)4096;
		ellipse["radiusamp"] = py::round(radius) * sign;
		ellipse["radiusbmp"] = py::round(radius);
		ellipse["period"] = period;
		ellipse["pos"] = py::mod(py::round(phase * (double)period), period);
		if (growing(at)) {
			ellipse["ravel"] = sign * py::round(speed_mp_s / 1000);
			ellipse["rbvel"] = py::round(speed_mp_s / 1000);
		}
		Dictionary relative;
		relative["objid"] = parent;
		Dictionary out;
		out["relativeto"] = relative;
		out["elliptical"] = ellipse;
		return out;
	}
	std::array<double, 2> position(const std::array<double, 2> &mouth) const {
		double angle = phase * (2 * PI);
		return { mouth[0] + 4096 + (double)sign * radius * std::cos(angle), mouth[1] + 4096 + radius * std::sin(angle) };
	}
};

struct Ai {
	std::string species;
	bool active = false;
	double home[2] = { 0, 0 };
	double next_action = 0;
	int64_t direction = 1;
	bool has_pending = false;
	double pending_at = 0;
	std::string pending_emit, pending_action;
	double next_nav = 0;
	// skitter
	int64_t dir = 1;
	std::optional<Rect> platform;
	int64_t corner = 1;
	double next_pod = 0;
	// hive / spitter
	double next_toss = 0;
	std::optional<double> release_at;
	// pod
	double expire = 0;
	// hopper / snake / gnats
	double vel[2] = { 0, 0 };
	bool grounded = false, birth_arc = false, armed = false;
	double next_decision = 0, birth_delay = 0, takeoff_at = 0;
	double next_lock = 0, next_pose = 0;
	int64_t pose = 0;
	// cocoons
	double born = 0, vx = 0, vy = 0, next_shot = 0;
	std::optional<double> transform;
	bool acquired = false;
	// frog
	std::shared_ptr<GroundMotion> motion;
	Body body;
	double next_hop = 0, air_vx = 0;
	// spider
	std::string mode;
	double goal_y = 0, wait_until = 0;
	// wasp
	double native_start[2] = { 0, 0 };
	double native_epoch = 0;
	Dictionary native_move;
	// fly
	double nav_goal[2] = { 0, 0 };
	// jungle_mid orbiter
	int64_t ring = 0;
	// slinky
	std::optional<int64_t> slinky_group;
	int64_t leader = 0;
	bool follow_started = false;
};

struct Row {
	int64_t objid = 0;
	Dictionary props;
	String vid;
	std::array<double, 2> pos{ 0, 0 };
	Variant hp;
	std::string kind = "npc";
	bool npc = true;
	Ai ai;
	double facing = 0;
	std::optional<double> expire;
	double vel[2] = { 0, 0 }, accel[2] = { 0, 0 };
	std::optional<int64_t> parent;
	bool native_motion = false;
	double send_at = -1, sent_at = 0;
	std::array<double, 2> sent{ 0, 0 };
	std::vector<int64_t> chain;
	std::optional<double> terminal_y;
	double next_growth = 0;
	String shot;
	bool fired = false;
	// jungle_mid: a ring orbiter's ellipse
	std::shared_ptr<Orbit> orbit;
	// jungle_boss: shots split along this heading; boss parts' sweeps
	double split_facing = 0;
	int64_t dir = 0;
	bool has_pass = false;
	double pass_at = 0, pass_dur = 0;
	std::array<double, 2> pass_start{ 0, 0 }, pos_end{ 0, 0 };
	struct PartMotion {
		std::array<double, 2> start, end;
		double at, duration;
	};
	std::optional<PartMotion> part_motion;
	int64_t link_index = 0;
	// a boss hopper's last sent (grounded, birth_arc, dir)
	bool has_motion_state = false;
	bool ms_grounded = false, ms_birth_arc = false;
	int64_t ms_dir = 0;
};

class Counts {
public:
	OrderedMap<std::string, int64_t> values;
	void add(const std::string &k, int64_t n = 1) {
		int64_t *c = values.find(k);
		values.set(k, (c ? *c : 0) + n);
	}
	Dictionary dict() const {
		Dictionary d;
		for (auto &k : values.order) {
			d[py::str(k)] = *values.find(k);
		}
		return d;
	}
};

inline int64_t reason_code(const Variant &reason) {
	if (reason.get_type() == Variant::INT) {
		return reason;
	}
	static const std::map<std::string, int64_t> names = { { "INTERNAL", 1 }, { "HITPOINTS", 2 }, { "SHIELD", 3 }, { "DAMAGES", 4 }, { "BLOCKED", 5 },
		{ "LIFETIME", 6 }, { "CANCEL", 7 } };
	auto f = names.find(py::utf8(py::to_str(reason).to_upper()));
	return f == names.end() ? 1 : f->second;
}

// event dedupe key: (str(token), kind, victim, value, reason), or none
inline std::optional<std::string> event_token(const Dictionary &event, std::initializer_list<const char *> keys) {
	for (const char *k : keys) {
		if (event.has(k)) {
			return std::string(k) + "=" + py::utf8(py::to_str(event[k])) + "|" + py::utf8(py::to_str(event.get("kind", Variant()))) + "|" +
					py::utf8(py::to_str(event.get("victim", event.get("objid", Variant())))) + "|" + py::utf8(py::to_str(event.get("value", Variant()))) +
					"|" + py::utf8(py::to_str(event.get("reason", Variant())));
		}
	}
	return std::nullopt;
}

class Dedupe {
public:
	std::set<std::string> seen;
	std::deque<std::string> order;
	// True when seen before
	bool check(const std::optional<std::string> &key) {
		if (!key) {
			return false; // ('object', id(event)): every event its own
		}
		if (seen.count(*key)) {
			return true;
		}
		seen.insert(*key);
		order.push_back(*key);
		if (order.size() > 4096) {
			seen.erase(order.front());
			order.pop_front();
		}
		return false;
	}
};

// participants.from_bridge(bridge).active_players
inline std::vector<const PlayerState *> active_players(const Bridge *bridge) {
	std::vector<const PlayerState *> out;
	for (int64_t key : bridge->players.order) {
		const PlayerState *p = bridge->players.find(key);
		if (!p->alive || py::truthy(p->raw.get("spectator", false))) {
			continue;
		}
		Variant loaded = p->raw.get("loaded", true);
		if (loaded.get_type() == Variant::BOOL && !(bool)loaded) {
			continue;
		}
		if (p->maxhp > 0 && p->hp <= 0) {
			continue;
		}
		out.push_back(p);
	}
	return out;
}

class JungleActors {
public:
	virtual ~JungleActors() = default;

	Dictionary fauna; // the host's params (jungle_mid/params.py)
	Dictionary boss_params; // jungle_boss/params.py (the borrowed _snake_tick)
	OrderedMap<int64_t, Row> actors;
	std::set<int64_t> retired;
	Counts counts;
	double room_time = 0;
	std::vector<Rect> platforms, protected_platforms;
	double pit_y = 0;
	const PlayerState *player = nullptr;
	std::string error;
	// pack.entities['cocoons']
	double egg_gravity = 78125., spitter_radius = 600 * 256, spitter_windup = 1.4;

	virtual PyRandom &rng() = 0;
	virtual DeltaBatch &batch() = 0;
	virtual int64_t offset(double at) = 0;
	virtual int64_t create(const String &vid, Dictionary props, double at, const std::string &kind = "npc", const Variant &hp = Variant(),
			const Ai *ai = nullptr, const double *vel = nullptr, const double *accel = nullptr, std::optional<int64_t> parent = std::nullopt) = 0;
	virtual void sync_actor(Row &row, double at, std::optional<double> interval = std::nullopt) = 0;
	virtual void retire(int64_t oid, const Variant &reason, double at, bool native = false) = 0;
	virtual Dictionary spawn_props(const String &vid) = 0;
	virtual void transform(Row &row, const String &vid, const std::string &species, int64_t hp, double at) = 0;
	virtual const PlayerState *target_player(const std::array<double, 2> &origin) = 0;
	virtual void chain_tick(Row &row, double at) = 0;

	double F(const char *k) const { return num(fauna[k]); }
	bool is_protected(const Rect &p) const { return std::find(protected_platforms.begin(), protected_platforms.end(), p) != protected_platforms.end(); }
	static std::array<double, 2> center(const Row &row) {
		return { row.pos[0] + pnum(row.props, "wmp") / 2, row.pos[1] + pnum(row.props, "hmp") / 2 };
	}
	static std::array<double, 2> pcenter(const PlayerState *p) { return { (double)p->cx(), (double)p->cy() }; }
	static double dist(const std::array<double, 2> &a, const std::array<double, 2> &b) { return py::hypot(a[0] - b[0], a[1] - b[1]); }

	// JungleRoomActors._player_center
	std::array<double, 2> player_center(const std::array<double, 2> *origin) {
		const PlayerState *p = origin ? target_player(*origin) : player;
		if (p == nullptr || !p->alive) {
			return { 0., 0. };
		}
		return { (double)p->xmp + (double)p->wmp / 2, (double)p->ymp + (double)p->hmp / 2 };
	}

	// JungleRoomActors._activate_hive
	void activate_hive(int64_t oid, const Variant &hp) {
		Row *row = actors.find(oid);
		if (row == nullptr) {
			return;
		}
		row->kind = "npc";
		row->npc = true;
		row->hp = hp;
		Ai ai;
		ai.species = "hive";
		ai.next_toss = room_time + rng().uniform(1.0, 3.0);
		row->ai = ai;
	}

	// JungleRoomActors._activate_skitter
	void activate_skitter(int64_t oid) {
		Row *row = actors.find(oid);
		if (row == nullptr) {
			return;
		}
		row->kind = "npc";
		row->npc = true;
		Variant hp = row->props.get("hitpoints", Variant());
		row->hp = py::truthy(hp) ? py::to_int(hp) : py::to_int(fauna["SKITTER_HP"]);
		double w = pnum(row->props, "wmp", 15360), h = pnum(row->props, "hmp", 12288);
		Ai ai;
		ai.species = "skitter";
		ai.dir = 1;
		ai.active = false;
		auto platform = platform_of(row->pos[0] + w / 2, row->pos[1] + h / 2);
		if (platform) {
			ai.platform = platform;
			auto c = corners(*platform);
			row->pos = { pmax(c[1][0], pmin(c[0][0], row->pos[0])), c[0][1] };
			ai.corner = 1;
		}
		row->ai = ai;
	}

	std::array<std::array<double, 2>, 4> corners(const Rect &p) {
		double w = 15360;
		double left = p[0] - F("SKITTER_EDGE_X_MP");
		double right = p[0] + p[2] - w + F("SKITTER_EDGE_X_MP");
		double top = p[1] - 12288;
		double bottom = p[1] + F("SKITTER_BOTTOM_MP");
		return { { { right, top }, { left, top }, { left, bottom }, { right, bottom } } };
	}

	std::optional<Rect> platform_of(double x, double y, double pad = 80000) {
		std::optional<Rect> best;
		double best_score = 0;
		for (auto &p : platforms) {
			if (is_protected(p)) {
				continue;
			}
			if (p[0] - pad <= x && x <= p[0] + p[2] + pad && p[1] - 200000 <= y && y <= p[1] + 200000) {
				double score = std::fabs(p[1] - y) + std::fabs(p[0] + p[2] / 2 - x);
				if (!best || score < best_score) {
					best = p;
					best_score = score;
				}
			}
		}
		return best;
	}

	bool platform_index(const Rect &p) { return std::find(platforms.begin(), platforms.end(), p) != platforms.end(); }

	int nearest_corner(const Rect &platform, const std::array<double, 2> &pos) {
		auto c = corners(platform);
		int best = 0;
		double bd = 0;
		for (int i = 0; i < 4; i++) {
			double d = py::hypot(c[i][0] - pos[0], c[i][1] - pos[1]);
			if (i == 0 || d < bd) {
				best = i;
				bd = d;
			}
		}
		return best;
	}

	// ------------------------------------------------ JungleRoomActors fauna

	int64_t spawn_pod(double at, double x, double y, int64_t parent) {
		Dictionary props = spawn_props("jungle.skitterp");
		props["xmp"] = (int64_t)x;
		props["ymp"] = (int64_t)y;
		props["lifetime"] = F("SKITTER_POD_LIFETIME_S") * 1000;
		Ai ai;
		ai.species = "pod";
		ai.expire = at + F("SKITTER_POD_LIFETIME_S");
		int64_t oid = create("jungle.skitterp", props, at, "npc", fauna["SKITTER_POD_HP"], &ai, nullptr, nullptr, parent);
		batch().animprops(oid, 1, py::to_int(fauna["POD_CREATE_ANIM_MS"]), false, offset(at));
		actors.find(oid)->expire = at + F("SKITTER_POD_LIFETIME_S");
		counts.add("pods");
		return oid;
	}

	void skitter_tick(Row &row, double dt, double at) {
		Ai &ai = row.ai;
		const PlayerState *p = target_player(row.pos);
		if (!ai.active) {
			if (p == nullptr || py::hypot((double)p->cx() - row.pos[0], (double)p->cy() - row.pos[1]) > F("SKITTER_RANGE_MP")) {
				return;
			}
			ai.active = true;
			ai.next_pod = at + F("SKITTER_POD_INTERVAL_S");
		}
		double w = pnum(row.props, "wmp", 15360), h = pnum(row.props, "hmp", 12288);
		if (!ai.platform || !platform_index(*ai.platform)) {
			ai.platform = platform_of(row.pos[0] + w / 2, row.pos[1] + h / 2);
			if (!ai.platform) {
				return;
			}
			int nearest = nearest_corner(*ai.platform, row.pos);
			auto c = corners(*ai.platform);
			row.pos = { c[nearest][0], c[nearest][1] };
			ai.corner = (nearest + 1) % 4;
		}
		auto c = corners(*ai.platform);
		double remaining = dt;
		while (remaining > 1e-9) {
			int64_t corner = ai.corner;
			double tx = c[corner][0], ty = c[corner][1];
			double x = row.pos[0], y = row.pos[1];
			double dx = tx - x, dy = ty - y;
			double distance = py::hypot(dx, dy);
			double speed;
			if (corner == 0 || corner == 2) {
				speed = std::fabs(c[2][1] - c[1][1]) / F("SKITTER_SIDE_S");
			} else if (corner == 3) {
				double span = c[0][0] - c[1][0];
				speed = span / pmax(.05, span / F("SKITTER_SPEED_MP_S") - F("SKITTER_BOTTOM_LEAD_S"));
			} else {
				speed = F("SKITTER_SPEED_MP_S");
			}
			double travel = speed > 0 ? distance / speed : 0;
			if (travel > remaining) {
				row.pos = { x + dx / distance * speed * remaining, y + dy / distance * speed * remaining };
				break;
			}
			row.pos = { tx, ty };
			remaining -= travel;
			corner = ai.corner = (corner + 1) % 4;
			String vid = (corner == 2 || corner == 3) ? "jungle.skitterdown" : "jungle.skitterup";
			if (vid != row.vid) {
				batch().modify(row.objid, "VID", Variant(), Variant(), vid, String(), Variant(), offset(at));
				row.vid = vid;
				batch().animprops(row.objid, 1, 1320, false, offset(at));
			}
		}
		if (at >= ai.next_pod) {
			ai.next_pod += F("SKITTER_POD_INTERVAL_S");
			spawn_pod(at, row.pos[0] + 2560, row.pos[1] + 1024, row.objid);
		}
	}

	int64_t spawn_shot(const String &key, int64_t creator, double at, const std::array<double, 2> &position, const double vel[2], double facing_deg) {
		Dictionary spec = ((Dictionary)fauna["SHOTS"])[key];
		Dictionary props = ((Dictionary)spec["props"]).duplicate(true);
		props["xmp"] = (int64_t)position[0];
		props["ymp"] = (int64_t)position[1];
		props["facing"] = py::round(facing_deg);
		double accel[2] = { 0., 0. };
		int64_t oid = create(spec["vid"], props, at, "projectile", Variant(), nullptr, vel, accel, creator);
		Row &row = *actors.find(oid);
		row.shot = key;
		row.expire = at + num(spec["lifetime_s"]);
		row.split_facing = num(props["facing"]);
		if (!py::truthy(spec.get("children", Variant()))) {
			batch().modify(oid, "LIFETIME", (int64_t)(num(spec["lifetime_s"]) * 1000), Variant(), Variant(), String(), Variant(), offset(at));
		}
		batch().sound(oid, key.begins_with("fireshot") ? "jungle.shotgen" : "jungle.swirlbshoot", offset(at));
		counts.add("shots");
		return oid;
	}

	void pod_fire(Row &row, double at) {
		if (row.fired) {
			return;
		}
		row.fired = true;
		int64_t shots = py::to_int(((Array)fauna["SKITTER_POD_SHOTS"])[0]);
		auto target = player_center(&row.pos);
		double base = std::atan2(target[1] - row.pos[1], target[0] - row.pos[0]);
		for (int64_t i = 0; i < shots; i++) {
			double jitter = F("SWIRL_AIM_JITTER_DEG");
			double angle = base + rng().uniform(-jitter, jitter) * (PI / 180.0);
			double speed = F("SWIRL_SPEED_MP_S");
			double vel[2] = { std::cos(angle) * speed, std::sin(angle) * speed };
			spawn_shot("swirlbb", row.objid, at, row.pos, vel, degrees(angle));
		}
		counts.add("lifetime");
		retire(row.objid, (int64_t)6, at);
	}

	std::optional<int64_t> spawn_hopper(double at, double x, double y, int64_t hp) {
		int64_t alive = 0;
		for (int64_t oid : actors.order) {
			alive += actors.find(oid)->ai.species == "hopper" ? 1 : 0;
		}
		if (alive >= py::to_int(fauna["HOPPER_CAP"])) {
			counts.add("cap_skips");
			return std::nullopt;
		}
		Dictionary props = spawn_props("jungle.hopper");
		props["xmp"] = (int64_t)x;
		props["ymp"] = (int64_t)y;
		props["hitpoints"] = hp;
		props["damage"] = (int64_t)0;
		Ai ai;
		ai.species = "hopper";
		ai.vel[0] = 0.;
		ai.vel[1] = F("HOPPER_BIRTH_VY_MP_S");
		Array delays = fauna["HOPPER_BIRTH_GRAVITY_DELAY_S"];
		ai.birth_delay = num(delays[rng().choice_index(delays.size())]);
		ai.birth_arc = true;
		ai.grounded = false;
		ai.next_decision = at;
		ai.dir = rng().choice_index(2) == 0 ? -1 : 1;
		int64_t oid = create("jungle.hopper", props, at, "npc", hp, &ai);
		batch().modify(oid, "POSE", (int64_t)3, Variant(), Variant(), String(), Variant(), offset(at));
		batch().sound(oid, "jungle.hopperspawn", offset(at));
		counts.add("hoppers");
		return oid;
	}

	std::optional<int64_t> spawn_hive(double at, double x, double y) {
		int64_t alive = 0;
		for (int64_t oid : actors.order) {
			alive += actors.find(oid)->ai.species == "hive" ? 1 : 0;
		}
		if (alive >= py::to_int(fauna["HIVE_CAP"])) {
			counts.add("cap_skips");
			return std::nullopt;
		}
		Dictionary props = spawn_props("jungle.hopperhive");
		props["xmp"] = (int64_t)x;
		props["ymp"] = (int64_t)y;
		props["hitpoints"] = fauna["HIVE_SMALL_HP"];
		int64_t oid = create("jungle.hopperhive", props, at, "npc", fauna["HIVE_SMALL_HP"]);
		activate_hive(oid, fauna["HIVE_SMALL_HP"]);
		counts.add("hives");
		return oid;
	}

	void hive_tick(Row &row, double at) {
		if (!py::truthy(fauna["PREBOSS_HOPPER"])) {
			return;
		}
		Ai &ai = row.ai;
		bool big = num(row.hp) > F("HIVE_SMALL_HP");
		int64_t objid = row.objid;
		if (ai.release_at && at >= *ai.release_at) {
			ai.release_at.reset();
			double x = row.pos[0], y = row.pos[1];
			spawn_hopper(at, x + 6144, y, py::to_int(fauna[big ? "HOPPER_BIG_HP" : "HOPPER_HP"]));
		}
		Row *r = actors.find(objid);
		if (r == nullptr) {
			return;
		}
		const PlayerState *p = target_player(r->pos);
		double cx = p ? (double)p->cx() : 0., cy = p ? (double)p->cy() : 0.;
		if (p == nullptr || py::hypot(cx - r->pos[0], cy - r->pos[1]) > F("HIVE_RANGE_MP")) {
			return;
		}
		if (at >= r->ai.next_toss) {
			bool big2 = num(r->hp) > F("HIVE_SMALL_HP");
			r->ai.next_toss = at + F(big2 ? "HIVE_BIG_CYCLE_S" : "HIVE_SMALL_CYCLE_S");
			r->ai.release_at = at + F("HIVE_TOSS_ANIM_MS") / 1000.;
			batch().animprops(objid, 2, py::to_int(fauna["HIVE_TOSS_ANIM_MS"]), false, offset(at));
		}
	}

	bool maybe_found_hive(double x, double y, double at) {
		double w = 12288;
		double feet = y + w;
		for (auto &p : platforms) {
			if (is_protected(p)) {
				continue;
			}
			if (!(p[0] <= x + w / 2 && x + w / 2 <= p[0] + p[2])) {
				continue;
			}
			if (std::fabs(feet - p[1]) > 14000) {
				continue;
			}
			double hive_w = 24576;
			double hx = pmin(pmax(x + w / 2 - hive_w / 2, p[0]), p[0] + p[2] - hive_w);
			for (int64_t oid : actors.order) {
				Row &hive = *actors.find(oid);
				if (hive.ai.species == "hive") {
					if (hx < hive.pos[0] + hive_w && hx + hive_w > hive.pos[0] && std::fabs(hive.pos[1] - (p[1] + p[3])) < 512) {
						return false;
					}
				}
			}
			return spawn_hive(at, hx, p[1] + p[3]).has_value();
		}
		return false;
	}

	void hopper_takeoff(Row &row, double at) {
		Ai &ai = row.ai;
		bool first = ai.birth_arc;
		ai.birth_arc = false;
		if (first) {
			ai.vel[0] = ai.dir * F("HOPPER_SPEED_MP_S");
		}
		double vy = F(first ? "HOPPER_FIRST_VY_MP_S" : "HOPPER_BOUNCE_VY_MP_S");
		Variant large = fauna.get("HOPPER_LARGE_HOP_CHANCE", Variant());
		bool has_large = large.get_type() != Variant::NIL;
		Array chase_vy = fauna["HOPPER_CHASE_VY_MP_S"];
		if (!first && has_large && rng().random() < num(large)) {
			vy = rng().uniform(num(chase_vy[0]), num(chase_vy[1]));
		}
		if (at >= ai.next_decision) {
			Array span = fauna["HOPPER_DECISION_S"];
			ai.next_decision = at + rng().uniform(num(span[0]), num(span[1]));
			std::array<double, 2> c{ row.pos[0] + num(row.props["wmp"]) / 2, row.pos[1] + num(row.props["hmp"]) / 2 };
			const PlayerState *p = target_player(c);
			double tx = p ? (double)p->cx() : 0., ty = p ? (double)p->cy() : 0.;
			if (p != nullptr && py::hypot(tx - c[0], ty - c[1]) <= F("HOPPER_RANGE_MP")) {
				ai.dir = tx >= c[0] ? 1 : -1;
				Array chase = fauna["HOPPER_CHASE_SPEED_MP_S"];
				int64_t lo = py::floordiv(py::to_int(chase[0]), (int64_t)1000), hi = py::floordiv(py::to_int(chase[1]), (int64_t)1000);
				ai.vel[0] = (double)(ai.dir * rng().randint(lo, hi) * 1000);
				if (!has_large && !first) {
					vy = rng().uniform(num(chase_vy[0]), num(chase_vy[1]));
				}
			}
			batch().sound(row.objid, "jungle.hopperjump", offset(at));
		}
		ai.grounded = false;
		ai.vel[1] = vy;
		batch().modify(row.objid, "POSE", (int64_t)3, Variant(), Variant(), String(), Variant(), offset(at));
		if (!ai.armed) {
			ai.armed = true;
			row.props["damage"] = fauna["HOPPER_DAMAGE"];
			batch().modify(row.objid, "DAMAGE", fauna["HOPPER_DAMAGE"], Variant(), Variant(), String(), Variant(), offset(at));
		}
		int64_t facing = ai.vel[0] >= 0 ? 0 : 180;
		if ((double)facing != row.facing) {
			row.facing = facing;
			batch().modify(row.objid, "FACING", facing, Variant(), Variant(), String(), Variant(), offset(at));
		}
	}

	// A hopper's step in steps of at most 1/60 s (fullrun_step60.h): its landing
	// is tested at the step's end x and its ground pause (HOPPER_GROUND_S, 50
	// ms) starts at the step's end, so one 50 ms step overshot platform edges
	// three times as far (more fell into the pit) and skipped the pause. At
	// 60 Hz (dt <= 1/60) it is the one step as before.
	void hopper_tick(Row &row, double dt, double at) {
		int n = step60::count(dt);
		if (n == 1) {
			hopper_step(row, dt, at);
			return;
		}
		int64_t oid = row.objid;
		double sub = dt / n, start = at - dt;
		Row *r = &row;
		for (int i = 1; i <= n; i++) {
			hopper_step(*r, sub, i == n ? at : start + sub * i);
			r = actors.find(oid);
			if (r == nullptr || retired.count(oid)) {
				return;
			}
		}
	}

	void hopper_step(Row &row, double dt, double at) {
		Ai &ai = row.ai;
		if (ai.grounded) {
			if (at < ai.takeoff_at) {
				return;
			}
			hopper_takeoff(row, at);
		}
		double vx = ai.vel[0], vy = ai.vel[1];
		double x = row.pos[0], y = row.pos[1];
		double w = pnum(row.props, "wmp", 12288), h = pnum(row.props, "hmp", 12288);
		double gravity = F("HOPPER_GRAVITY_MP_S2"), cap = F("HOPPER_FALL_CAP_MP_S");
		double pause_s = pmin(dt, ai.birth_delay);
		ai.birth_delay = pmax(0., ai.birth_delay - pause_s);
		double active_s = dt - pause_s;
		double accel_s = pmin(active_s, pmax(0., (cap - vy) / gravity));
		double nx = x + vx * dt;
		double ny = y + vy * (pause_s + accel_s) + .5 * gravity * accel_s * accel_s + cap * (active_s - accel_s);
		vy = pmin(cap, vy + gravity * active_s);
		std::optional<double> ground;
		if (vy > 0) {
			for (auto &p : platforms) {
				if (p[0] <= nx + w / 2 && nx + w / 2 <= p[0] + p[2] && y + h <= p[1] + 1 && ny + h >= p[1]) {
					ground = ground ? pmin(*ground, p[1]) : p[1];
				}
			}
		}
		if (ny + h >= pit_y) {
			row.pos = { nx, pit_y - h };
			sync_actor(row, at);
			retire(row.objid, (int64_t)1, at);
			return;
		}
		if (ground) {
			ny = *ground - h;
			vy = 0.;
			ai.grounded = true;
			ai.takeoff_at = at + F("HOPPER_GROUND_S");
			bool first = ai.birth_arc;
			batch().modify(row.objid, "POSE", (int64_t)(first ? 4 : 5), Variant(), Variant(), String(), Variant(), offset(at));
			if (!first && rng().random() < F("HOPPER_HIVE_CHANCE")) {
				if (maybe_found_hive(nx, ny, at)) {
					row.pos = { nx, ny };
					retire(row.objid, (int64_t)1, at);
					return;
				}
			}
		}
		row.pos = { nx, ny };
		ai.vel[0] = vx;
		ai.vel[1] = vy;
	}

	void hopper_burst(Row &row, double at) {
		String vid = fauna["HOPPER_EXPLODE"];
		Dictionary props = spawn_props(vid);
		props["xmp"] = (int64_t)row.pos[0];
		props["ymp"] = (int64_t)row.pos[1];
		props["damage"] = fauna["HOPPER_EXPLODE_DAMAGE"];
		int64_t oid = create(vid, props, at, "fx");
		actors.find(oid)->expire = at + 0.333;
		batch().sound(oid, "jungle.hopperxgen", offset(at));
	}

	// JungleBossLiveSession._snake_tick (jungle_boss params)
	void snake_tick(Row &row, double dt, double at) {
		Ai &ai = row.ai;
		double w = pnum(row.props, "wmp", 12288), h = pnum(row.props, "hmp", 12288);
		const PlayerState *p = target_player({ row.pos[0] + w / 2, row.pos[1] + h / 2 });
		double speed = num(boss_params["SNAKE_SPEED_MP_S"]);
		if (at >= ai.next_lock) {
			if (p != nullptr) {
				double dx = (double)p->cx() - row.pos[0] - w / 2;
				double dy = (double)p->cy() - row.pos[1] - h / 2;
				double distance = py::hypot(dx, dy);
				if (distance > 1) {
					ai.vel[0] = dx / distance * speed;
					ai.vel[1] = dy / distance * speed;
				}
			}
			if (py::hypot(ai.vel[0], ai.vel[1]) < 1) {
				double angle = row.facing * (PI / 180.0);
				ai.vel[0] = std::cos(angle) * speed;
				ai.vel[1] = std::sin(angle) * speed;
			}
			Array leg = boss_params["SNAKE_LEG_S"];
			ai.next_lock = at + rng().uniform(num(leg[0]), num(leg[1]));
			double heading = degrees(std::atan2(ai.vel[1], ai.vel[0]));
			row.facing = heading;
			batch().modify(row.objid, "FACING", py::round(heading), Variant(), Variant(), String(), Variant(), offset(at));
		}
		row.pos[0] += ai.vel[0] * dt;
		row.pos[1] += ai.vel[1] * dt;
		if (at >= ai.next_pose) {
			ai.next_pose = at + num(boss_params["SNAKE_POSE_S"]);
			ai.pose = ai.pose == 2 ? 3 : 2;
			batch().modify(row.objid, "POSE", ai.pose, Variant(), Variant(), String(), Variant(), offset(at));
		}
		chain_tick(row, at);
	}

	// JungleMidLiveSession._spawn_egg
	void spawn_egg(double at, int64_t creator) {
		int64_t n = 0;
		for (int64_t oid : actors.order) {
			const std::string &s = actors.find(oid)->ai.species;
			n += (s == "egg" || s == "larva" || s == "chrysalis" || s == "spitter") ? 1 : 0;
		}
		if (n >= 16) {
			counts.add("cap_skips");
			return;
		}
		Row *source = actors.find(creator);
		if (source == nullptr) {
			return;
		}
		Dictionary props = spawn_props("jungle.spitegg");
		double x = source->pos[0] + num(source->props["wmp"]) / 2 - num(props["wmp"]) / 2;
		double y = source->pos[1] + num(source->props["hmp"]);
		Dictionary changes = props.duplicate(false);
		changes["xmp"] = py::round(x);
		changes["ymp"] = py::round(y);
		changes["move"] = dict({ { "vel", dict({ { "xvel", (int64_t)0 }, { "yvel", (int64_t)0 }, { "xaccel", (int64_t)0 }, { "yaccel", (int64_t)0 } }) } });
		Ai ai;
		ai.species = "egg";
		ai.vx = ai.vy = 0.;
		create("jungle.spitegg", changes, at, "npc", (int64_t)750, &ai, nullptr, nullptr, source->objid);
		counts.add("eggs");
	}

	// JungleMidLiveSession._cocoon_tick with this room's _transform
	void cocoon_tick(Row &row, double dt, double at) {
		Ai &ai = row.ai;
		const std::string species = ai.species;
		double pw = pnum(row.props, "wmp"), ph = pnum(row.props, "hmp");
		if (species == "egg") {
			if (!ai.transform) {
				double old_x = row.pos[0], old_y = row.pos[1];
				double nx = old_x + ai.vx * dt;
				double ny = old_y + ai.vy * dt + egg_gravity * dt * dt / 2;
				ai.vy = pmin(160000., ai.vy + egg_gravity * dt);
				row.pos = { nx, ny };
				if (ai.vy > 0) {
					std::optional<Rect> platform;
					for (auto &p : platforms) {
						if (p[0] <= nx + pw / 2 && nx + pw / 2 <= p[0] + p[2] && old_y + ph <= p[1] + 1 && ny + ph >= p[1]) {
							if (!platform || p[1] < (*platform)[1]) {
								platform = p;
							}
						}
					}
					if (platform) {
						if (is_protected(*platform)) {
							retire(row.objid, (int64_t)1, at);
							return;
						}
						row.pos[1] = (*platform)[1] - ph;
						ai.platform = platform;
						ai.transform = at + .3;
					}
				}
				if (ny >= pit_y) {
					retire(row.objid, (int64_t)1, at);
				}
			} else if (at >= *ai.transform) {
				transform(row, "jungle.larva", "larva", 180, at);
			}
		} else if (species == "larva") {
			double lo = (*ai.platform)[0], width = (*ai.platform)[2];
			double x = row.pos[0] + ai.direction * 32768 * dt;
			if (!(lo <= x && x <= lo + width - pw)) {
				ai.direction *= -1;
			}
			row.pos[0] = pmin(pmax(x, lo), lo + width - pw);
			if (at >= *ai.transform) {
				transform(row, "jungle.chrysalis", "chrysalis", 1125, at);
			}
		} else if (species == "chrysalis") {
			if (at >= *ai.transform) {
				transform(row, "jungle.spitter", "spitter", 600, at);
			}
		} else {
			auto target = player_center(nullptr);
			std::array<double, 2> c{ row.pos[0] + pw / 2, row.pos[1] + ph / 2 };
			bool acquired = player != nullptr && player->alive && dist(target, c) <= spitter_radius;
			ai.acquired = acquired;
			if (acquired) {
				std::array<double, 2> desired{ target[0] - pw / 2 + std::cos(at) * 24576, target[1] - ph / 2 - 32768 };
				double distance = dist(desired, row.pos);
				double blend = pmin(1., 64000 * dt / pmax(1., distance));
				double old_x = row.pos[0];
				row.pos = { row.pos[0] + (desired[0] - row.pos[0]) * blend, row.pos[1] + (desired[1] - row.pos[1]) * blend };
				double dx = row.pos[0] - old_x;
				if (std::fabs(dx) > 1) {
					int64_t facing = dx > 0 ? 0 : 180;
					if ((double)facing != row.facing) {
						row.facing = facing;
						row.props["facing"] = facing;
						batch().modify(row.objid, "FACING", facing, Variant(), Variant(), String(), Variant(), offset(at));
					}
				}
			}
			int64_t objid = row.objid;
			if (ai.release_at && at >= *ai.release_at) {
				spawn_egg(at, objid);
				Row *r = actors.find(objid);
				if (r != nullptr) {
					r->ai.release_at.reset();
				}
			}
			Row *r = actors.find(objid);
			if (r != nullptr && at >= r->ai.next_shot) {
				batch().animprops(objid, 1, 1716, false, offset(at));
				r->ai.release_at = at + spitter_windup;
				r->ai.next_shot = at + rng().uniform(3.5, 6.);
			}
		}
	}

	// JungleRoomActors pincers (the encounter rooms' synchronized pairs)
	struct PincerTimer {
		double remain = 0;
		std::optional<double> pending, restore_at;
		bool armed = false;
	};
	Array pincer_pairs;
	std::map<int64_t, PincerTimer> pincer_timers;
	double pincer_at = 0., pincer_last = 0.;
	// participants.from_bridge(bridge, player): the active players
	virtual std::vector<const PlayerState *> combat_players() { return {}; }

	bool player_over_platform(const Dictionary &pair) {
		Variant pv = pair.get("platform", Variant());
		if (!py::truthy(pv)) {
			return false;
		}
		Array p = pv;
		double px = num(p[0]), py_ = num(p[1]), pw = num(p[2]);
		for (const PlayerState *player : combat_players()) {
			double cx = (double)player->xmp + (double)player->wmp / 2.;
			double feet = (double)(player->ymp + player->hmp);
			if (px - F("PINCER_PASS_X_PAD_MP") <= cx && cx <= px + pw + F("PINCER_PASS_X_PAD_MP") && py_ - F("PINCER_PASS_ABOVE_MP") <= feet &&
					feet <= py_ + F("PINCER_PASS_TOUCH_MP")) {
				return true;
			}
		}
		return false;
	}

	void step_pincers(double start, double end) {
		if (end < pincer_at) {
			return;
		}
		double elapsed = std::max(0., end - pincer_last);
		pincer_last = end;
		pincer_at = end + 0.05;
		Variant reset = fauna.get("PINCER_RESET_ANIM_ID", Variant());
		for (int64_t i = 0; i < pincer_pairs.size(); i++) {
			Dictionary pair = pincer_pairs[i];
			int64_t left = py::to_int(pair["left"]), right = py::to_int(pair["right"]);
			auto f = pincer_timers.find(left);
			if (f == pincer_timers.end()) {
				continue;
			}
			PincerTimer &state = f->second;
			if (reset.get_type() != Variant::NIL && state.restore_at && end >= *state.restore_at) {
				for (int64_t oid : { left, right }) {
					batch().animprops(oid, py::to_int(reset), py::to_int(fauna["PINCER_RESET_ANIM_MS"]), false, offset(end));
				}
				state.restore_at.reset();
			}
			state.remain -= elapsed;
			bool fire = false;
			if (state.pending) {
				*state.pending -= elapsed;
				if (*state.pending <= 0) {
					fire = true;
				}
			}
			if (!fire && state.remain <= 0) {
				fire = true;
			}
			if (!fire && !state.pending && player_over_platform(pair)) {
				if (state.remain <= F("PINCER_CD_S") - F("PINCER_PASS_MIN_S")) {
					state.pending = F("PINCER_PASS_DELAY_S");
					state.armed = true;
				}
			}
			if (!fire) {
				continue;
			}
			state.remain = F("PINCER_CD_S");
			state.pending.reset();
			state.armed = false;
			if (reset.get_type() != Variant::NIL) {
				state.restore_at = end + F("PINCER_ANIM_MS") / 1000;
			}
			int64_t off = offset(end);
			for (int64_t oid : { left, right }) {
				batch().sound(oid, fauna["PINCER_SOUND"], off);
				batch().animprops(oid, py::to_int(fauna["PINCER_ANIM_ID"]), py::to_int(fauna["PINCER_ANIM_MS"]), false, off);
			}
			counts.add("pincer_slashes");
		}
	}

	// JungleRoomActors._pod_tick
	void pod_tick(Row &row, double at) {
		if (!row.expire || at < *row.expire) {
			return;
		}
		pod_fire(row, at);
	}
};

} // namespace jungle
} // namespace fullrun
