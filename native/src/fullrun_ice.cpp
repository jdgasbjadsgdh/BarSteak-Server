// The Frozen Blight's encounters (ice_boss, ice_mid, efb_run/encounters.py)
// in C++. Positions are pixels, as the controllers keep them; arithmetic in
// the Python's order (research/docs/FULL_RUN_NATIVE_PORT.md).

#include "fullrun_ice.h"

#include "fullrun_boss_guard.h"
#include "fullrun_gen.h"
#include "fullrun_snapshot.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <limits>
#include <optional>

using namespace godot;

namespace fullrun {
namespace ice {

namespace {

constexpr double INF = std::numeric_limits<double>::infinity();
constexpr double PI = 3.141592653589793;

double num(const Variant &v) { return gen::num(v); }
double pmax(double a, double b) { return b > a ? b : a; }
double pmin(double a, double b) { return b < a ? b : a; }

// round(x, ndigits): the correctly rounded decimal, as CPython's dtoa gives it
double round_digits(double x, int digits) {
	if (!std::isfinite(x)) {
		return x;
	}
	char buffer[64];
	std::snprintf(buffer, sizeof buffer, "%.*f", digits, x);
	return std::strtod(buffer, nullptr);
}

struct B {
	double x, y, w, h;
};

B rect(const Dictionary &p) {
	return { num(p.get("xmp", (int64_t)0)) / 256, num(p.get("ymp", (int64_t)0)) / 256, num(p.get("wmp", (int64_t)0)) / 256,
		num(p.get("hmp", (int64_t)0)) / 256 };
}

bool overlap(const B &a, const B &b) {
	return a.x < b.x + b.w - .001 && a.x + a.w > b.x + .001 && a.y < b.y + b.h - .001 && a.y + a.h > b.y + .001;
}

double dist(double ax, double ay, double bx, double by) { return py::hypot(ax - bx, ay - by); }

Array pair_array(double a, double b) {
	Array out;
	out.push_back(a);
	out.push_back(b);
	return out;
}

// the bound pack (encounters.bound_pack)
struct IcePack {
	// the game's own run (Pack::game): gated stages publish their real
	// remaining hp
	bool live_hp = false;
	Dictionary templates; // str(oid) -> props
	Dictionary dynamic_templates;
	Dictionary entities;
	Dictionary scene;
	std::vector<B> solids, ledges, surfaces;
	OrderedMap<int64_t, B> spikes;
	// the ceiling's segments (game runs, BossController::debris_wave): each
	// hidden ceiling row object and the front (z 11) spikes on its row
	struct Segment {
		int64_t id = 0;
		std::vector<int64_t> spikes;
	};
	std::vector<Segment> segments;
	std::map<double, std::vector<std::pair<double, double>>> runs;
	double left = 0, right = 0, floor = 0;
	int64_t next_id = 0;

	Dictionary props(const String &vid) const { return py::deepcopy(dynamic_templates[vid]); }
};

// a controller's player centres, by (worldid, objid)
struct Players {
	std::vector<std::pair<std::pair<int64_t, int64_t>, std::array<double, 2>>> rows;
	bool empty() const { return rows.empty(); }
	const std::array<double, 2> *get(const std::pair<int64_t, int64_t> &key) const {
		for (auto &r : rows) {
			if (r.first == key) {
				return &r.second;
			}
		}
		return nullptr;
	}
};

// a created/removed actor as the event carries it
struct Snap {
	int64_t id = 0;
	String vid;
	std::string kind;
	double pos[2] = { 0, 0 }, size[2] = { 0, 0 };
	int64_t facing = 0, pose = 0;
	Variant hp;
	bool has_owner = false;
	int64_t owner = 0;
};

struct Ev {
	std::string kind;
	double at = 0;
	bool has_id = false;
	int64_t id = 0;
	Dictionary values;
	int64_t anim = 0;
	double duration = 0;
	String name;
	int64_t magnitude = 0;
	Variant shake_duration;
	double pos[2] = { 0, 0 };
	Snap actor;
	String reason;
};

// one controller actor (ice_boss dicts: npc, egg, fx, disc, fire, axe,
// rang, debris; the small / large bodies)
struct A {
	int64_t id = 0;
	std::string kind;
	String vid;
	double pos[2] = { 0, 0 }, size[2] = { 0, 0 }, vel[2] = { 0, 0 };
	Variant hp;
	int64_t facing = 0, pose = 1;
	bool grounded = false;
	double born = 0, expiry = INF;
	bool has_owner = false;
	int64_t owner = 0;
	int64_t sign = 1;
	bool warning = false, egg_spawned = false;
	double egg_pos[2] = { 0, 0 };
	String species;
	double landing = 0, spawn_at = 0;
	bool stuck = false, released = false;
	double fall_at = 0;
	double gravity = 0; // px/s^2; 0: the entities' debris_gravity_px_s2
	bool has_source = false;
	int64_t source = 0;
	bool has_target_key = false; // 'target_key' set (maybe to None)
	bool target_key_none = true;
	std::pair<int64_t, int64_t> target_key{ 0, 0 };
	std::string action;
	double until = 0, next_attack = 0;
	bool aggro = false;
	bool has_landed = false;
	double landed_at = 0;
	// small / large
	double attack_at = 0, throw_at = 0, jump_at = 0;
	int64_t side = -1;
	bool on_platform = false;
	int64_t shots_left = 0;
	double next_shot = 0;
	double jump_start[2] = { 0, 0 }, jump_end[2] = { 0, 0 };
	double jump_began = 0, spike_at = 0;
	// ice_mid
	double velocity[2] = { 0, 0 };
	bool has_anchor = false;
	double anchor_y = 0;

	Snap snap() const {
		Snap s;
		s.id = id;
		s.vid = vid;
		s.kind = kind;
		s.pos[0] = pos[0];
		s.pos[1] = pos[1];
		s.size[0] = size[0];
		s.size[1] = size[1];
		s.facing = facing;
		s.pose = pose;
		s.hp = hp;
		s.has_owner = has_owner;
		s.owner = owner;
		return s;
	}
	double cx() const { return pos[0] + size[0] / 2; }
	double cy() const { return pos[1] + size[1] / 2; }
};

class Controller {
public:
	virtual ~Controller() = default;
	IcePack *pack = nullptr;
	PyRandom rng;
	double time = 0., remainder = 0.;
	std::string state = "waiting";
	std::vector<Ev> events;
	int64_t next_id = 20000;
	virtual void set_players(const Players &players) = 0;
	virtual void start() = 0;
	virtual void tick_all(double dt) = 0;
	virtual void add_damage(int64_t value, int64_t objid) = 0;
	virtual void native_destroy(int64_t oid, int64_t reason) = 0;
	virtual Dictionary status() = 0;
	virtual void terrain_ids(const std::function<void(int64_t)> &add) const = 0;
	std::vector<Ev> drain() {
		std::vector<Ev> out;
		out.swap(events);
		return out;
	}
	Ev &emit(const std::string &kind) {
		Ev e;
		e.kind = kind;
		e.at = time;
		events.push_back(e);
		return events.back();
	}
	Ev &emit_id(const std::string &kind, int64_t id) {
		Ev &e = emit(kind);
		e.has_id = true;
		e.id = id;
		return e;
	}
	void emit_props(int64_t id, const Dictionary &values) { emit_id("props", id).values = values; }
};

Dictionary one(const char *key, const Variant &value) {
	Dictionary d;
	d[key] = value;
	return d;
}

// ---------------------------------------------------------------- ice_boss

class BossController : public Controller {
public:
	BossController(IcePack *p, int64_t seed) {
		pack = p;
		rng = PyRandom(seed);
		prepare();
	}
	Dictionary E_small, E_large, E_npc, E_projectile;
	Players players;
	OrderedMap<int64_t, A> actors;
	std::set<int64_t> retired;
	double engaged = 0;
	int64_t wave = 0, volley = 0;
	std::string combat_phase = "approach";
	bool has_phase_started = false;
	double phase_started = 0;
	int64_t phase_damage = 0;
	Array phase_history;
	double large_next_horn = INF, next_horn = INF;
	struct Pending {
		double when;
		std::string kind;
		bool has_oid;
		int64_t oid;
	};
	std::vector<Pending> pending;
	std::set<int64_t> fallen;
	int64_t spike_wave = 0;
	int64_t rise_waves = 0;
	double next_rise_wave = INF;
	double next_sync = 0., deadline = 0;
	A small, large;
	int64_t damage_received = 0, shots = 0, npc_kills = 0;

	A make_static(int64_t oid) {
		Dictionary p = pack->templates[String::num_int64(oid)];
		B r = rect(p);
		A a;
		a.id = oid;
		a.vid = p["vid"];
		a.pos[0] = r.x;
		a.pos[1] = r.y;
		a.size[0] = r.w;
		a.size[1] = r.h;
		a.facing = py::to_int(p.get("facing", (int64_t)180));
		a.pose = py::to_int(p.get("pose", (int64_t)4));
		a.hp = p.get("hitpoints", Variant());
		a.grounded = true;
		return a;
	}

	void prepare() {
		E_small = pack->entities["small"];
		E_large = pack->entities["large"];
		E_npc = pack->entities["npc"];
		E_projectile = pack->entities["projectile"];
		small = make_static(py::to_int(pack->scene["small_id"]));
		large = make_static(py::to_int(pack->scene["large_id"]));
		small.action = "idle";
		large.action = "hidden";
		large.side = -1;
	}

	void set_players(const Players &p) override { players = p; }

	void start() override {
		if (state == "waiting") {
			state = "small";
			emit("start");
		}
	}

	double phase_elapsed() const { return has_phase_started ? time - phase_started : 0.; }

	std::pair<Variant, Variant> phase_requirements() const {
		if (combat_phase == "body") {
			return { E_small["body_damage"], E_small["body_min_s"] };
		}
		if (combat_phase == "horn") {
			return { E_small["horn_damage"], E_small["horn_min_s"] };
		}
		if (combat_phase == "large") {
			return { E_large["required_damage"], E_large["min_s"] };
		}
		return { (int64_t)0, (int64_t)0 };
	}

	bool phase_ready() const {
		auto [damage, duration] = phase_requirements();
		return (combat_phase == "body" || combat_phase == "horn" || combat_phase == "large") && (double)phase_damage >= num(damage) &&
				phase_elapsed() + 1e-8 >= num(duration);
	}

	void enter_phase(const std::string &name) {
		if (has_phase_started) {
			Dictionary row;
			row["phase"] = py::str(combat_phase);
			row["start"] = phase_started;
			row["end"] = time;
			row["damage"] = phase_damage;
			row["elapsed"] = phase_elapsed();
			phase_history.push_back(row);
		}
		combat_phase = name;
		has_phase_started = true;
		phase_started = time;
		phase_damage = 0;
		if (pack->live_hp && (name == "body" || name == "horn")) {
			// the game's run: the small form shows this phase's damage to go
			// (the reference shows 1 throughout; see add_damage)
			emit_props(small.id, one("HITPOINTS", std::max((int64_t)1, py::to_int(phase_requirements().first))));
		}
		if (name == "horn") {
			next_horn = time + num(E_small["first_horn_s"]);
		} else if (name == "large") {
			large_next_horn = time + num(E_large["summon_first_s"]);
		}
		emit("combat_phase");
	}

	void set_facing(A &a, int64_t sign) {
		int64_t value = sign >= 0 ? 0 : 180;
		if (a.facing != value) {
			a.facing = value;
			emit_props(a.id, one("FACING", value));
		}
	}
	void set_pose(A &a, int64_t value) {
		if (a.pose != value) {
			a.pose = value;
			emit_props(a.id, one("POSE", value));
		}
	}
	void anim(int64_t id, int64_t anim, double duration) {
		Ev &e = emit_id("anim", id);
		e.anim = anim;
		e.duration = duration;
	}
	void sound(int64_t id, const String &name) { emit_id("sound", id).name = name; }
	void shake(int64_t magnitude, int64_t duration) {
		Ev &e = emit("shake");
		e.magnitude = magnitude;
		e.shake_duration = duration;
	}

	void horn(A &actor, bool summon = true, bool animate = true) {
		actor.vel[0] = 0;
		if (animate) {
			anim(actor.id, 9, num(E_small["horn_s"]));
		}
		sound(actor.id, "ice.horn");
		if (summon) {
			pending.push_back({ time + num(E_small["summon_delay_s"]), "wave", false, 0 });
		}
		emit("horn");
	}

	void small_phase_tick() {
		if (combat_phase == "body" && phase_ready()) {
			enter_phase("horn");
		}
		if (combat_phase == "horn" && phase_ready()) {
			enter_phase("transition");
			state = "final_horn";
			small.aggro = false;
			deadline = time + num(E_small["horn_s"]);
			horn(small, false);
			return;
		}
		if (combat_phase == "horn" && time + 1e-8 >= next_horn) {
			next_horn += num(E_small["horn_interval_s"]);
			wave += 1;
			small.action = "horn";
			small.until = time + num(E_small["horn_s"]);
			horn(small);
		}
	}

	std::optional<std::array<double, 2>> target(const A &a, double distance = INF, int side = 0) const {
		double cx = a.cx(), cy = a.cy();
		bool any = false;
		double best_d = 0;
		std::array<double, 2> best{};
		for (auto &[key, p] : players.rows) {
			if (side && !((p[0] - cx) * side >= 0)) {
				continue;
			}
			double d = dist(cx, cy, p[0], p[1]);
			if (!any || d < best_d) {
				any = true;
				best_d = d;
				best = p;
			}
		}
		if (!any || best_d > distance) {
			return std::nullopt;
		}
		return best;
	}

	A &create_actor(A a) {
		next_id += 1;
		a.id = next_id;
		A &stored = actors.set(a.id, a);
		emit("create").actor = stored.snap();
		return stored;
	}
	A base(const std::string &kind, const String &vid, double x, double y) {
		Dictionary p = pack->props(vid);
		B r = rect(p);
		A a;
		a.kind = kind;
		a.vid = vid;
		a.pos[0] = x;
		a.pos[1] = y;
		a.size[0] = r.w;
		a.size[1] = r.h;
		a.hp = p.get("hitpoints", Variant());
		a.facing = 0;
		a.pose = 1;
		a.born = time;
		return a;
	}

	void remove(int64_t id, const String &reason = "INTERNAL") {
		if (retired.count(id)) {
			return;
		}
		retired.insert(id);
		A a;
		actors.pop(id, &a);
		Ev &e = emit("remove");
		e.actor = a.snap();
		e.reason = reason;
		if (a.kind == "npc" && reason == "HITPOINTS") {
			npc_kills += 1;
		}
	}

	void ground(A &a, double dt, double gravity = 1400., bool platforms = true) {
		double x = a.pos[0], y = a.pos[1], w = a.size[0], h = a.size[1], vx = a.vel[0], vy = a.vel[1];
		double nx = pmax(pack->left, pmin(pack->right - w, x + vx * dt));
		if (pack->live_hp && !(x >= pack->left && x + w <= pack->right)) {
			// (game runs) only what starts inside the arena is held in it:
			// an axe from a thrower outside the arena's wall jumped inside
			// on its first step (MEASURED: our replay of the recorded FB boss
			// room, 8 of 12 axes; live 0)
			nx = x + vx * dt;
		}
		for (const B &s : pack->solids) {
			if (y + h > s.y + .05 && y < s.y + s.h - .05) {
				if (vx > 0 && x + w <= s.x + .05 && nx + w > s.x) {
					nx = s.x - w;
				}
				if (vx < 0 && x >= s.x + s.w - .05 && nx < s.x + s.w) {
					nx = s.x + s.w;
				}
			}
		}
		vy += gravity * dt;
		double ny = y + vy * dt;
		a.grounded = false;
		const std::vector<B> &surfaces = platforms ? pack->surfaces : pack->solids;
		if (vy >= 0) {
			bool any = false;
			double top = 0;
			for (const B &s : surfaces) {
				if (nx + w > s.x + .05 && nx < s.x + s.w - .05 && y + h <= s.y + .1 && ny + h >= s.y) {
					if (!any || s.y < top) {
						top = s.y;
					}
					any = true;
				}
			}
			if (any) {
				ny = top - h;
				vy = 0.;
				a.grounded = true;
			}
		} else {
			bool any = false;
			double bottom = 0;
			for (const B &s : pack->solids) {
				if (nx + w > s.x && nx < s.x + s.w && y >= s.y + s.h - .05 && ny < s.y + s.h) {
					if (!any || s.y + s.h > bottom) {
						bottom = s.y + s.h;
					}
					any = true;
				}
			}
			if (any) {
				ny = bottom;
				vy = 0.;
			}
		}
		a.pos[0] = nx;
		a.pos[1] = ny;
		a.vel[1] = vy;
	}

	void small_tick(double dt) {
		A &a = small;
		auto goal = target(a, a.aggro ? num(E_small["release_px"]) : num(E_small["acquire_px"]));
		if (combat_phase == "approach" && goal) {
			enter_phase("body");
		}
		small_phase_tick();
		if (state != "small") {
			return;
		}
		bool busy = (a.action == "windup" || a.action == "charge" || a.action == "jump" || a.action == "horn") && time < a.until;
		if (!busy) {
			a.aggro = goal.has_value();
		}
		if (a.aggro) {
			engaged += dt;
		}
		if (a.action == "horn") {
			a.vel[0] = 0;
			if (time >= a.until) {
				a.action = "idle";
			}
		} else if (a.action == "windup") {
			a.vel[0] = 0;
			if (time >= a.until) {
				a.action = "charge";
				a.until = time + num(E_small["melee_s"]);
				a.vel[0] = (double)a.sign * num(E_small["run_px_s"]);
				set_pose(a, 6);
				emit("charge");
			}
		} else if ((a.action == "charge" || a.action == "jump") && time >= a.until) {
			a.action = "idle";
			a.vel[0] = 0;
		}
		if (!busy && a.action == "idle") {
			if (goal) {
				int64_t sign = (*goal)[0] >= a.cx() ? 1 : -1;
				set_facing(a, sign);
				a.sign = sign;
				if (a.grounded && time >= a.jump_at &&
						(a.pos[1] + a.size[1] < pack->floor - 10 || (*goal)[1] < a.cy() - 90)) {
					a.action = "jump";
					a.until = time + 1.25;
					a.jump_at = time + 6.;
					a.vel[0] = (double)sign * num(E_small["run_px_s"]);
					a.vel[1] = -num(E_small["jump_px_s"]);
					set_pose(a, 3);
				} else if (time >= a.attack_at) {
					a.action = "windup";
					a.until = time + num(E_small["melee_windup_s"]);
					a.attack_at = time + num(E_small["melee_cd_s"]);
					anim(a.id, 2, num(E_small["melee_windup_s"]));
				} else {
					set_pose(a, 4);
					a.vel[0] = 0;
				}
			} else {
				set_pose(a, 4);
				a.vel[0] = 0;
			}
		}
		if (goal && a.action != "horn" && time >= a.throw_at) {
			bool axe = rng.random() < .3;
			int64_t used = 0;
			for (int64_t oid : actors.order) {
				used += actors.find(oid)->kind == "disc" ? 1 : 0;
			}
			for (auto &p : pending) {
				used += p.kind == "disc" ? 1 : 0;
			}
			if (axe || (double)used < num(E_projectile["disc_cap"])) {
				anim(a.id, axe ? 6 : 5, .99);
				pending.push_back({ time + (axe ? .462 : num(E_small["throw_windup_s"])), axe ? "axe" : "disc", true, a.id });
			}
			a.throw_at = time + num(E_small["throw_cd_s"]);
		}
		ground(a, dt, num(E_small["gravity_px_s2"]));
		if (a.grounded && a.action == "jump" && time + 1. < a.until) {
			a.until = time;
		}
	}

	void spawn_wave() {
		int64_t limit = py::to_int(E_npc["cap"]);
		int64_t taken = 0;
		for (int64_t oid : actors.order) {
			const A &a = *actors.find(oid);
			taken += (a.kind == "npc" || a.kind == "egg" || (a.warning && !a.egg_spawned)) ? 1 : 0;
		}
		int64_t available = limit - taken;
		std::vector<B> platforms;
		for (const B &s : pack->surfaces) {
			if (s.w >= 64 && 64 <= s.y && s.y <= pack->floor) {
				platforms.push_back(s);
			}
		}
		static const char *species[] = { "ice.maxethrower", "ice.mrangthrower", "ice.msworder", "ice.mcharger" };
		int64_t count = std::min(py::to_int(E_small["wave_size"]), available);
		for (int64_t i = 0; i < count; i++) {
			bool found = false;
			double x = 0, sy = 0;
			for (int attempt = 0; attempt < 100; attempt++) {
				const B &s = platforms[(size_t)rng.choice_index((int64_t)platforms.size())];
				sy = s.y;
				x = rng.uniform(pmax(s.x, pack->left), pmin(s.x + s.w - 64, pack->right - 64));
				bool blocked = false;
				for (const B &solid : pack->solids) {
					if (overlap({ x, sy - 230, 64, 230 }, solid)) {
						blocked = true;
						break;
					}
				}
				if (!blocked) {
					found = true;
					break;
				}
			}
			if (!found) {
				continue;
			}
			A fx = base("fx", "ice.sambush", x - 32, sy - 128);
			fx.warning = true;
			fx.egg_spawned = false;
			fx.egg_pos[0] = x;
			fx.egg_pos[1] = sy - 64;
			fx.species = species[i % 4];
			fx.landing = sy;
			fx.spawn_at = time + num(E_npc["spawn_warning_s"]);
			A &made = create_actor(fx);
			made.expiry = time + num(E_npc["spawn_fx_s"]);
			anim(made.id, 1, num(E_npc["spawn_fx_s"]));
			emit("spawn_warning");
		}
		emit("wave");
	}

	void spawn_egg(A &warning) {
		warning.egg_spawned = true;
		sound(warning.id, "ice.smalla");
		A egg = base("egg", "ice.miteball", warning.egg_pos[0], warning.egg_pos[1]);
		egg.species = warning.species;
		egg.landing = warning.landing;
		egg.hp = (int64_t)45;
		egg.vel[0] = 0;
		egg.vel[1] = -460;
		egg.pose = 3;
		create_actor(egg);
		emit("egg_emerge");
	}

	std::optional<std::pair<int64_t, int64_t>> select_fire_target() {
		double ox = large.cx(), oy = large.cy();
		std::vector<std::pair<int64_t, int64_t>> sides;
		for (int sign : { -1, 1 }) {
			bool any = false;
			double best_d = 0;
			std::pair<int64_t, int64_t> best{};
			for (auto &[key, pos] : players.rows) {
				if ((pos[0] < ox) != (sign == -1)) {
					continue;
				}
				double d = dist(ox, oy, pos[0], pos[1]);
				if (!any || d < best_d) {
					any = true;
					best_d = d;
					best = key;
				}
			}
			if (any) {
				sides.push_back(best);
			}
		}
		if (sides.empty()) {
			return std::nullopt;
		}
		if (sides.size() == 1) {
			return sides[0];
		}
		return sides[rng.random() < .5 ? 0 : 1];
	}

	const std::array<double, 2> *fire_target(A &actor) {
		const std::array<double, 2> *found = nullptr;
		if (actor.has_target_key && !actor.target_key_none) {
			found = players.get(actor.target_key);
		}
		if (found == nullptr) {
			auto key = select_fire_target();
			actor.has_target_key = true;
			actor.target_key_none = !key.has_value();
			if (key) {
				actor.target_key = *key;
				found = players.get(*key);
			}
		}
		return found;
	}

	void home_fire(A &actor) {
		const std::array<double, 2> *goal = fire_target(actor);
		if (goal != nullptr) {
			double dx = (*goal)[0] - actor.cx(), dy = (*goal)[1] - actor.cy();
			double distance = py::hypot(dx, dy);
			if (distance > 1e-8) {
				double speed = num(E_projectile["fire_px_s"]);
				actor.vel[0] = speed * dx / distance;
				actor.vel[1] = speed * dy / distance;
			}
		}
	}

	void projectile(A &owner_in, const std::string &kind) {
		A owner = owner_in;
		int64_t sign = owner.facing == 0 ? 1 : -1;
		if (kind == "disc") {
			int64_t discs = 0;
			for (int64_t oid : actors.order) {
				discs += actors.find(oid)->kind == "disc" ? 1 : 0;
			}
			if ((double)discs >= num(E_projectile["disc_cap"])) {
				return;
			}
		}
		String vid = kind == "disc" ? "ice.trang" : kind == "fire" ? "ice.tfireball" : kind == "axe" ? "ice.maxe" : "ice.mrang";
		B r = rect(pack->dynamic_templates[vid]);
		Dictionary anchors = pack->entities.get("emit", Dictionary());
		String key = owner.vid + ":" + py::str(kind);
		double dx, dy;
		if (anchors.has(key)) {
			Array anchor = anchors[key];
			dx = num(anchor[0]);
			dy = num(anchor[1]);
		} else {
			dx = owner.size[0] / 2 + 12;
			dy = -owner.size[1] * .62;
		}
		double x = owner.pos[0] + owner.size[0] / 2 + (double)sign * dx - r.w / 2;
		double y = owner.pos[1] + owner.size[1] + dy - r.h / 2;
		A a = base(kind, vid, x, y);
		a.has_owner = true;
		a.owner = owner.id;
		a.sign = sign;
		A &made = create_actor(a);
		const char *life = kind == "disc" ? "disc_life_s" : kind == "fire" ? "fire_life_s" : "axe_life_s";
		const char *speed = kind == "disc" ? "disc_px_s" : kind == "fire" ? "fire_px_s" : kind == "axe" ? "axe_px_s" : "rang_px_s";
		made.expiry = time + num(E_projectile[life]);
		made.vel[0] = (double)sign * num(E_projectile[speed]);
		made.vel[1] = kind == "axe" ? -num(E_projectile["axe_up_px_s"]) : 0;
		if (kind == "fire") {
			auto key2 = select_fire_target();
			made.has_target_key = true;
			made.target_key_none = !key2.has_value();
			if (key2) {
				made.target_key = *key2;
			}
			home_fire(made);
		}
		set_facing(made, sign);
		shots += 1;
		if (kind == "axe" || kind == "rang") {
			sound(made.id, kind == "axe" ? "ice.genaxe" : "ice.genrang");
		}
		emit("shot");
	}

	void npc_tick(A &a, double dt) {
		auto goal = target(a, a.aggro ? num(E_npc["release_px"]) : num(E_npc["acquire_px"]));
		bool busy = time < a.until;
		if (busy) {
			if (a.action != "charge") {
				a.vel[0] = 0;
			}
		} else {
			a.aggro = goal.has_value();
			a.vel[0] = 0;
			a.action = "idle";
			set_pose(a, 4);
			if (goal) {
				int64_t sign = (*goal)[0] >= a.cx() ? 1 : -1;
				set_facing(a, sign);
				if (time >= a.next_attack) {
					a.next_attack = time + num(E_npc["attack_cd_s"]);
					if (a.vid == "ice.maxethrower" || a.vid == "ice.mrangthrower") {
						anim(a.id, 3, 2.64);
						a.until = time + 2.64;
						a.action = "throw";
						pending.push_back({ time + 1.782, a.vid == "ice.maxethrower" ? "axe" : "rang", true, a.id });
					} else if (a.vid == "ice.msworder") {
						double dx = std::fabs((*goal)[0] - a.cx()), dy = (*goal)[1] - a.cy();
						double angle = std::fabs(dy) <= num(E_npc["spear_level_tolerance_px"]) ? 0 : degrees(std::atan2(dy, dx));
						int64_t which = angle < -30 ? 5 : angle > 30 ? 6 : 4;
						anim(a.id, which, .99);
						sound(a.id, "ice.msswing");
						a.until = time + .99;
						a.action = "spear";
						emit("spear");
					} else if (a.vid == "ice.mcharger") {
						a.until = time + num(E_npc["charge_s"]);
						a.action = "charge";
						a.vel[0] = (double)sign * num(E_npc["charge_px_s"]);
						set_pose(a, 5);
					}
				}
			}
		}
		ground(a, dt);
		if (!a.grounded) {
			set_pose(a, 1);
		}
	}

	int64_t choose_side() {
		double c = large.cx();
		bool left = false, right = false;
		for (auto &[k, p] : players.rows) {
			left = left || p[0] < c;
			right = right || p[0] >= c;
		}
		if (left && right) {
			return -large.side;
		}
		return left ? -1 : right ? 1 : large.side;
	}

	std::optional<double> full_platform() {
		A &a = large;
		double x = a.pos[0], y = a.pos[1], w = a.size[0], h = a.size[1];
		std::set<double> candidates;
		for (const B &l : pack->ledges) {
			if (0 < y + h - l.y && y + h - l.y <= 360) {
				candidates.insert(l.y);
			}
		}
		for (auto it = candidates.rbegin(); it != candidates.rend(); ++it) {
			double py_ = *it;
			std::vector<std::pair<double, double>> spans;
			for (const B &l : pack->ledges) {
				if (std::fabs(l.y - py_) < .01) {
					spans.push_back({ l.x, l.x + l.w });
				}
			}
			std::sort(spans.begin(), spans.end());
			double end = x;
			for (auto &[lo, hi] : spans) {
				if (lo > end + .01) {
					break;
				}
				if (hi >= end) {
					end = hi;
				}
				if (end >= x + w) {
					B landing{ x, py_ - h, w, h };
					bool blocked = false;
					for (const B &s : pack->solids) {
						blocked = blocked || overlap(landing, s);
					}
					if (!blocked) {
						return py_;
					}
				}
			}
		}
		return std::nullopt;
	}

	void big_state(const std::string &action, double duration) {
		large.action = action;
		large.until = time + duration;
		emit("large_state");
	}

	void begin_volley() {
		big_state("fire", num(E_large["shots"]) * num(E_large["shot_period_s"]));
		large.shots_left = py::to_int(E_large["shots"]);
		large.next_shot = time;
		set_pose(large, 4);
	}

	void jump(bool up, double height = 0) {
		A &a = large;
		a.jump_start[0] = a.pos[0];
		a.jump_start[1] = a.pos[1];
		a.jump_end[0] = a.pos[0];
		a.jump_end[1] = (up ? height : pack->floor) - a.size[1];
		a.jump_began = time;
		big_state(up ? "jump_up" : "jump_down", num(E_large["jump_s"]));
		set_pose(a, 1);
		if (!pack->live_hp) {
			shake(8, 500);
			fall_spikes();
		}
	}

	void begin_move(bool allow_platform = true, bool choose = true) {
		A &a = large;
		int64_t side = choose ? choose_side() : a.side;
		if (side != a.side) {
			a.side = side;
			anim(a.id, 5, num(E_large["turn_s"]));
			big_state("turn", num(E_large["turn_s"]));
			return;
		}
		std::optional<double> platform = allow_platform ? full_platform() : std::nullopt;
		if (platform && !a.on_platform) {
			jump(true, *platform);
			return;
		}
		set_facing(a, side);
		set_pose(a, 5);
		big_state("walk", num(E_large["walk_s"]));
		a.spike_at = time;
	}

	void large_tick(double dt) {
		A &a = large;
		std::string action = a.action;
		if (combat_phase == "large") {
			if (phase_ready() && action != "jump_up" && action != "jump_down") {
				start_death();
				return;
			}
			if (!phase_ready() && time + 1e-8 >= large_next_horn) {
				large_next_horn += num(E_large["summon_interval_s"]);
				horn(a, true, false);
			}
		}
		if (action == "rise") {
			if (time >= a.until) {
				a.vid = "ice.cgdino";
				a.hp = (int64_t)1;
				Dictionary values;
				values["VID"] = a.vid;
				values["DRAW"] = true;
				values["HITPOINTS"] = pack->live_hp ? std::max((int64_t)1, py::to_int(E_large["required_damage"])) : (int64_t)1;
				// (the normal Frozen Blight's own, fb_run: its entities' large.hitboxdamage)
				values["HITBOXDAMAGE"] = E_large.get("hitboxdamage", (int64_t)30);
				values["BLOCKTYPE"] = (int64_t)1;
				emit_props(a.id, values);
				enter_phase("large");
				a.side = choose_side();
				set_facing(a, a.side);
				begin_move();
			}
		} else if (action == "turn") {
			if (time >= a.until) {
				set_facing(a, a.side);
				begin_move(true, false);
			}
		} else if (action == "walk") {
			double margin = num(E_large["edge_clearance_px"]);
			double lo = pack->left + margin, hi = pack->right - a.size[0] - margin;
			a.pos[0] = pmax(lo, pmin(hi, a.pos[0] + (double)a.side * num(E_large["speed_px_s"]) * dt));
			if (!pack->live_hp && time >= a.spike_at) {
				fall_spikes();
				shake(5, 250);
				a.spike_at = time + .55;
			}
			if (time >= a.until) {
				begin_volley();
			}
		} else if (action == "jump_up" || action == "jump_down") {
			double t = pmin(1., (time - a.jump_began) / num(E_large["jump_s"]));
			a.pos[1] = a.jump_start[1] + (a.jump_end[1] - a.jump_start[1]) * t - 100 * std::sin(PI * t);
			if (time >= a.until) {
				a.pos[0] = a.jump_end[0];
				a.pos[1] = a.jump_end[1];
				a.on_platform = action == "jump_up";
				if (pack->live_hp) {
					shake(8, 500);
					debris_wave();
				} else {
					shake(9, 500);
				}
				if (a.on_platform) {
					begin_volley();
				} else {
					begin_move(false);
				}
			}
		} else if (action == "fire") {
			if (a.shots_left && time >= a.next_shot) {
				anim(a.id, 7, .99);
				pending.push_back({ time + num(E_large["windup_s"]), "fire", true, a.id });
				a.shots_left -= 1;
				a.next_shot += num(E_large["shot_period_s"]);
			}
			if (time >= a.until) {
				volley += 1;
				anim(a.id, 6, num(E_large["recover_s"]));
				big_state("recover", num(E_large["recover_s"]));
			}
		} else if (action == "recover" && time >= a.until) {
			if (pack->live_hp) {
				shake(8, 500);
				debris_wave();
			}
			if (a.on_platform) {
				jump(false);
			} else {
				begin_move();
			}
		}
	}

	void start_death() {
		if (state == "death" || state == "done") {
			return;
		}
		enter_phase("complete");
		state = "death";
		big_state("death", num(E_large["death_s"]));
		Dictionary values;
		values["HITBOXDAMAGE"] = (int64_t)0;
		values["DAMAGE"] = (int64_t)0;
		values["INVULNERABLE"] = true;
		emit_props(large.id, values);
		emit_id("death_begin", large.id);
		pending.clear();
		for (int64_t oid : std::vector<int64_t>(actors.order)) {
			remove(oid);
		}
		emit("ceiling_safe");
		if (pack->live_hp) {
			state = "done";
			emit("victory");
		}
	}

	void debris_wave() {
		for (const IcePack::Segment &segment : pack->segments) {
			if (rng.random() >= .5) {
				continue;
			}
			sound(segment.id, "ice.debrisshake");
			shake(6, 500);
			int64_t n = (int64_t)segment.spikes.size();
			for (int64_t index : rng.sample_indices(n, std::min({ n, (int64_t)3, 1 + n / 4 }))) {
				int64_t oid = segment.spikes[(size_t)index];
				fallen.insert(oid);
				anim(oid, 2, .528);
				pending.push_back({ time + .47, "drop", true, oid });
			}
		}
		spike_wave += 1;
	}

	void drop_spike(int64_t oid) {
		const B *s = pack->spikes.find(oid);
		if (s == nullptr) {
			return;
		}
		A d = base("debris", "ice.ddebris", s->x, s->y);
		d.has_source = true;
		d.source = oid;
		d.has_owner = true;
		d.owner = oid;
		d.released = true;
		d.fall_at = time;
		d.gravity = (60000. + 20000. * (double)rng.randrange(0, 8)) / 256;
		A &made = create_actor(d);
		made.expiry = time + 8.;
	}

	void fall_spikes() {
		int64_t cap = py::to_int(E_projectile["debris_cap"]);
		int64_t debris = 0;
		std::set<int64_t> active_sources;
		for (int64_t oid : actors.order) {
			const A &a = *actors.find(oid);
			if (a.kind == "debris") {
				debris += 1;
				active_sources.insert(a.source);
			}
		}
		if (debris >= cap) {
			return;
		}
		std::vector<int64_t> candidates;
		for (int64_t oid : pack->spikes.order) {
			if (!active_sources.count(oid)) {
				candidates.push_back(oid);
			}
		}
		int64_t free = cap - debris;
		int64_t k = std::min({ (int64_t)8, (int64_t)candidates.size(), free });
		for (int64_t index : rng.sample_indices((int64_t)candidates.size(), k)) {
			int64_t oid = candidates[(size_t)index];
			fallen.insert(oid);
			B s = *pack->spikes.find(oid);
			A d = base("debris", "ice.ddebris", s.x, s.y);
			d.has_source = true;
			d.source = oid;
			A &made = create_actor(d);
			made.expiry = time + 8.;
			made.fall_at = time + .528;
			anim(oid, 2, .528);
			Dictionary values;
			values["DRAW"] = false;
			values["DAMAGE"] = (int64_t)0;
			emit_props(made.id, values);
		}
		spike_wave += 1;
	}

	void flying_tick(int64_t id, double dt) {
		A &a = *actors.find(id);
		std::string kind = a.kind;
		double x = a.pos[0], y = a.pos[1], w = a.size[0], h = a.size[1];
		if (time >= a.expiry) {
			remove(id, "LIFETIME");
			return;
		}
		if (kind == "fire" || kind == "disc") {
			if (kind == "fire") {
				home_fire(a);
			} else {
				auto goal = target(a);
				double speed = num(E_projectile["disc_px_s"]);
				double angle = std::atan2(a.vel[1], a.vel[0]);
				if (goal) {
					double wanted = std::atan2((*goal)[1] - a.cy(), (*goal)[0] - a.cx());
					double delta = py::mod(wanted - angle + PI, 2 * PI) - PI;
					double turn = radians(num(E_projectile["disc_turn_deg_s"])) * dt;
					angle += pmax(-turn, pmin(turn, delta));
				}
				a.vel[0] = std::cos(angle) * speed;
				a.vel[1] = std::sin(angle) * speed;
			}
		} else if (kind == "rang") {
			a.vel[0] -= (double)a.sign * num(E_projectile["rang_accel_px_s2"]) * dt;
			if (time - a.born > 2 * num(E_projectile["rang_px_s"]) / num(E_projectile["rang_accel_px_s2"])) {
				remove(id);
				return;
			}
		} else if (kind == "axe") {
			if (a.stuck) {
				return;
			}
			ground(a, dt, num(E_projectile["axe_gravity_px_s2"]));
			if (a.grounded) {
				a.stuck = true;
				a.vel[0] = a.vel[1] = 0;
				set_pose(a, 4);
				emit("axe_stuck");
			}
			return;
		} else if (kind == "debris") {
			if (time < a.fall_at) {
				return;
			}
			if (!a.released) {
				a.released = true;
				Dictionary values;
				values["DRAW"] = true;
				// (the normal Frozen Blight's own, fb_run: projectile.debris_damage)
				values["DAMAGE"] = E_projectile.get("debris_damage", (int64_t)10);
				emit_props(a.id, values);
			}
			a.vel[1] += (a.gravity > 0 ? a.gravity : num(E_projectile["debris_gravity_px_s2"])) * dt;
			if (a.gravity > 0) {
				a.vel[1] = pmin(a.vel[1], 625.); // 8000 mp a 50 ms tick
			}
		}
		double nx = x + a.vel[0] * dt, ny = y + a.vel[1] * dt;
		B sweep{ pmin(x, nx), pmin(y, ny), w + std::fabs(nx - x), h + std::fabs(ny - y) };
		if (kind == "fire" || kind == "disc" || kind == "rang" || kind == "debris") {
			for (const B &s : pack->solids) {
				if (overlap(sweep, s)) {
					remove(id, "BLOCKED");
					return;
				}
			}
		}
		a.pos[0] = nx;
		a.pos[1] = ny;
	}

	void tick(double dt) {
		time += dt;
		if (state == "small") {
			small_tick(dt);
		} else if (state == "final_horn") {
			ground(small, dt, num(E_small["gravity_px_s2"]));
			if (time + 1e-8 >= deadline) {
				state = "center";
				small.action = "idle";
				emit("transition_to_center");
			}
		} else if (state == "center") {
			A &a = small;
			double goal = large.pos[0] + large.size[0] / 2 - a.size[0] / 2;
			double delta = goal - a.pos[0];
			int64_t sign = delta > 0 ? 1 : -1;
			set_facing(a, sign);
			set_pose(a, 5);
			a.vel[0] = std::fabs(delta) > 5 ? (double)sign * num(E_small["run_px_s"]) : 0;
			ground(a, dt, 1400., false);
			if (std::fabs(delta) <= 5) {
				state = "summon";
				deadline = time;
			}
		} else if (state == "summon" && time >= deadline) {
			state = "large";
			emit_id("retire_small", small.id);
			emit_props(large.id, one("DRAW", true));
			anim(large.id, 0, num(E_large["rise_s"]));
			big_state("rise", num(E_large["rise_s"]));
			if (pack->live_hp) {
				shake(8, 2640);
				debris_wave();
				rise_waves = 3;
				next_rise_wave = time + 1.05;
			} else {
				fall_spikes();
				shake(12, 2600);
			}
		} else if (state == "large") {
			large_tick(dt);
			if (state == "large" && rise_waves > 0 && time + 1e-8 >= next_rise_wave) {
				rise_waves -= 1;
				next_rise_wave += 1.05;
				debris_wave();
			}
		} else if (state == "death" && time >= large.until) {
			state = "done";
			emit("victory");
		}
		std::vector<Pending> ready;
		ready.swap(pending);
		for (auto &p : ready) {
			if (p.when > time + 1e-9) {
				pending.push_back(p);
				continue;
			}
			if (p.kind == "wave") {
				spawn_wave();
				continue;
			}
			if (p.kind == "drop") {
				drop_spike(p.oid);
				continue;
			}
			A *owner = nullptr;
			if (p.has_oid && p.oid == small.id && (state == "small" || state == "center")) {
				owner = &small;
			} else if (p.has_oid && p.oid == large.id && state == "large") {
				owner = &large;
			} else if (p.has_oid) {
				owner = actors.find(p.oid);
			}
			if (owner != nullptr && (owner->kind != "npc" || target(*owner, num(E_npc["release_px"])))) {
				projectile(*owner, p.kind);
			}
		}
		for (int64_t oid : std::vector<int64_t>(actors.order)) {
			A *a = actors.find(oid);
			if (a == nullptr) {
				continue;
			}
			if (a->kind == "npc") {
				npc_tick(*a, dt);
			} else if (a->kind == "egg") {
				ground(*a, dt, 700);
				if (a->grounded && !a->has_landed) {
					a->has_landed = true;
					a->landed_at = time;
				}
				if (a->grounded && time + 1e-8 >= a->landed_at + num(E_npc["landing_settle_s"])) {
					double duration = num(E_npc["emerge_s"]);
					A child = base("npc", a->species, a->pos[0] + 7, a->pos[1] + a->size[1] - 110);
					child.hp = a->hp;
					child.pose = 1;
					child.grounded = a->grounded;
					child.has_owner = true;
					child.owner = a->id;
					child.action = "emerge";
					child.until = time + duration;
					child.next_attack = time + duration;
					A &made = create_actor(child);
					anim(made.id, 1, duration);
					emit("hatch");
					remove(oid);
				}
			} else {
				if (a->warning && !a->egg_spawned && time + 1e-8 >= a->spawn_at) {
					spawn_egg(*a);
				}
				flying_tick(oid, dt);
			}
		}
		if (time >= next_sync) {
			next_sync += .05;
			std::vector<A *> visible;
			if (state == "small" || state == "final_horn" || state == "center" || state == "summon") {
				visible.push_back(&small);
			} else if (state == "large") {
				visible.push_back(&large);
			}
			for (int64_t oid : actors.order) {
				visible.push_back(actors.find(oid));
			}
			for (A *a : visible) {
				Ev &e = emit_id("move", a->id);
				e.pos[0] = a->pos[0];
				e.pos[1] = a->pos[1];
				if (a->kind == "disc" || a->kind == "fire") {
					int64_t facing = py::mod(py::round(degrees(std::atan2(a->vel[1], a->vel[0]))), (int64_t)360);
					emit_props(a->id, one("FACING", facing));
				}
			}
		}
	}

	void tick_all(double dt) override {
		if (state == "waiting") {
			return;
		}
		remainder += dt;
		while (remainder + 1e-10 >= 1.0 / 120) {
			remainder -= 1.0 / 120;
			tick(1.0 / 120);
		}
		sync_boss_guard();
	}

	// The small form's hits do nothing once its body or horn phase's damage is
	// spent (the phase waits for its minimum time, small_phase_tick) and outside
	// its state; the approach phase's first hit starts the body phase. The large
	// form's do nothing while it rises, once its damage is spent (start_death
	// waits for the minimum time) and outside its state. The rule and what a
	// refusal does: fullrun_boss_guard.h.
	BossGuard small_guard, large_guard;
	void sync_boss_guard() {
		bool active = pack->live_hp && state != "waiting" && state != "death" && state != "done";
		bool spent = active && BossGuard::spent((double)phase_damage, num(phase_requirements().first));
		small_guard.sync(active, state == "small", spent && (combat_phase == "body" || combat_phase == "horn"));
		large_guard.sync(active, state == "large" && large.action != "rise", spent && combat_phase == "large");
	}

	void add_damage(int64_t value, int64_t objid) override {
		if (value <= 0) {
			return;
		}
		if (objid == small.id || objid == large.id) {
			if ((objid == small.id && state == "small") || (objid == large.id && state == "large" && large.action != "rise")) {
				if (objid == small.id && combat_phase == "approach") {
					enter_phase("body");
				}
				int64_t required = py::to_int(phase_requirements().first);
				phase_damage += std::min(value, std::max((int64_t)0, required - phase_damage));
				damage_received += value;
				// USER-REPORTED (2026-11-09) bosses showing absurd health: the
				// reference publishes 1 on every hit and counts the phase's
				// damage itself; the game's run publishes what is left of the
				// phase, never below 1 (as the EFB boss does)
				emit_props(objid, one("HITPOINTS", pack->live_hp ? std::max((int64_t)1, required - phase_damage) : (int64_t)1));
				sync_boss_guard();
			}
			return;
		}
		A *a = actors.find(objid);
		if (a != nullptr && a->hp.get_type() != Variant::NIL && num(a->hp) > 0) {
			int64_t hp = std::max((int64_t)0, py::to_int(a->hp) - value);
			a->hp = hp;
			if (hp == 0) {
				remove(objid, "HITPOINTS");
			} else {
				emit_props(objid, one("HITPOINTS", hp));
			}
		}
	}

	void native_destroy(int64_t oid, int64_t reason) override {
		if (actors.has(oid)) {
			remove(oid, reason == 2 ? "HITPOINTS" : reason == 5 ? "BLOCKED" : "INTERNAL");
		}
	}

	void terrain_ids(const std::function<void(int64_t)> &add) const override {
		add(small.id);
		add(large.id);
		for (int64_t oid : actors.order) {
			add(oid);
		}
		for (int64_t oid : retired) {
			add(oid);
		}
		for (int64_t oid : fallen) {
			add(oid);
		}
		for (auto &p : pending) {
			if (p.has_oid) {
				add(p.oid);
			}
		}
	}

	Dictionary status() override {
		auto [required, duration] = phase_requirements();
		Dictionary out;
		Array refusing = small_guard.list({ small.id });
		refusing.append_array(large_guard.list({ large.id }));
		out["refusing"] = refusing;
		out["state"] = py::str(state);
		out["time"] = round_digits(time, 3);
		out["layout"] = pack->scene["layout"];
		out["wave"] = wave;
		out["volley"] = volley;
		out["large_action"] = py::str(large.action);
		out["small_action"] = py::str(small.action);
		out["small_pos"] = pair_array(small.pos[0], small.pos[1]);
		out["large_pos"] = pair_array(large.pos[0], large.pos[1]);
		out["actors"] = (int64_t)actors.size();
		out["damage"] = damage_received;
		out["shots"] = shots;
		out["kills"] = npc_kills;
		out["fallen_spikes"] = (int64_t)fallen.size();
		out["combat_phase"] = py::str(combat_phase);
		out["phase_elapsed"] = round_digits(phase_elapsed(), 3);
		out["phase_damage"] = phase_damage;
		out["required_damage"] = required;
		out["min_s"] = duration;
		out["damage_ready"] = (double)phase_damage >= num(required);
		out["time_ready"] = phase_elapsed() + 1e-8 >= num(duration);
		out["phase_history"] = phase_history.duplicate(true);
		return out;
	}
};

// ---------------------------------------------------------------- ice_mid

class MidController : public Controller {
public:
	// BoundMidController: the room's own crossbeast stands in for 39
	MidController(IcePack *p, int64_t seed, int64_t actual) : actual_id(actual) {
		pack = p;
		rng = PyRandom(seed);
		E_boss = pack->entities["boss"];
		E_fire = pack->entities["fire"];
		B r = rect(pack->templates[String::num_int64(actual_id)]);
		boss.id = actual_id;
		boss.pos[0] = r.x;
		boss.pos[1] = r.y;
		boss.facing = 180;
		boss.pose = 4;
		next_id = pack->next_id;
	}
	int64_t actual_id;
	Dictionary E_boss, E_fire;
	struct Boss {
		int64_t id;
		double pos[2];
		int64_t facing, pose;
	} boss;
	Players players;
	OrderedMap<int64_t, A> actors;
	struct Ray {
		double centre[2];
		double radius;
		double next, until;
		std::vector<int64_t> directions;
	};
	std::vector<Ray> rays;
	std::set<int64_t> retired;
	int64_t damage = 0;
	bool has_started = false;
	double started_at = 0;
	int64_t phase = 1;
	bool has_phase_started = false;
	double phase_started = 0;
	Array phase_history;
	int64_t shots = 0, volleys = 0, splits = 0;
	std::vector<double> pending;
	double next_sync = 0., until = INF;
	double landing_y = 0, vertical_v = 0;

	void set_players(const Players &p) override {
		players = Players();
		for (auto &row : p.rows) {
			if (std::isfinite(row.second[0]) && std::isfinite(row.second[1])) {
				players.rows.push_back(row);
			}
		}
	}

	void start() override {
		if (state == "waiting" && !players.empty()) {
			has_started = true;
			started_at = time;
			has_phase_started = true;
			phase_started = time;
			set_state("walk");
			emit("start");
		}
	}

	void set_pose(int64_t pose) {
		if (boss.pose != pose) {
			boss.pose = pose;
			emit_props(actual_id, one("POSE", pose));
		}
	}

	void set_state(const std::string &s) {
		state = s;
		set_pose(s == "walk" ? 5 : s == "attack" ? 4 : s == "up" ? 3 : s == "down" ? 1 : 4);
		emit("state");
	}

	std::optional<std::pair<double, double>> support(double y, std::optional<double> x_in = std::nullopt) const {
		double x = x_in ? *x_in : boss.pos[0];
		auto found = pack->runs.find((double)py::round(y));
		if (found == pack->runs.end()) {
			return std::nullopt;
		}
		for (auto &[a, b] : found->second) {
			if (a - .01 <= x && x + 224 <= b + .01) {
				return std::make_pair(a, b);
			}
		}
		return std::nullopt;
	}

	void choose_move() {
		double x = boss.pos[0], y = boss.pos[1], feet = y + 144;
		std::vector<std::pair<std::string, double>> options = { { "walk", 0 } };
		for (auto &[mode, destination] : std::vector<std::pair<std::string, double>>{ { "up", feet - 160 }, { "down", feet + 160 } }) {
			if (!support(destination)) {
				continue;
			}
			B r{ x, pmin(y, destination - 144), 224, std::fabs(destination - feet) + 144 };
			bool blocked = false;
			for (const B &s : pack->solids) {
				blocked = blocked || overlap(r, s);
			}
			if (!blocked) {
				options.push_back({ mode, destination });
			} else if (mode == "down" && destination == pack->floor) {
				options.push_back({ mode, destination });
			}
		}
		auto choice = options[(size_t)rng.choice_index((int64_t)options.size())];
		emit("choice");
		if (choice.first == "walk") {
			set_state("walk");
		} else {
			landing_y = choice.second - 144;
			vertical_v = choice.first == "up" ? -num(E_boss["jump_v_px_s"]) : 0.;
			set_state(choice.first);
		}
	}

	void edge_attack() {
		boss.facing = boss.facing == 0 ? 180 : 0;
		emit_props(actual_id, one("FACING", boss.facing));
		set_state("attack");
		volleys += 1;
		until = time + num(E_boss["attack_s"]);
		pending.clear();
		for (int i = 0; i < 3; i++) {
			pending.push_back(time + num(E_boss["first_shot_s"]) + i * num(E_boss["shot_gap_s"]));
		}
		emit("volley");
	}

	A &create(const String &vid, double x, double y) {
		next_id += 1;
		Dictionary p = pack->props(vid);
		B r = rect(p);
		A a;
		a.id = next_id;
		a.vid = vid;
		a.pos[0] = x;
		a.pos[1] = y;
		a.size[0] = r.w;
		a.size[1] = r.h;
		a.facing = 0;
		a.pose = 1;
		a.born = time;
		a.expiry = time + num(p["lifetime"]) / 1000;
		a.kind = "fire";
		return actors.set(a.id, a);
	}
	void created(const A &a) { emit("create").actor = a.snap(); }

	void remove(int64_t id, const String &reason = "INTERNAL") {
		if (retired.count(id)) {
			return;
		}
		retired.insert(id);
		A a;
		actors.pop(id, &a);
		Ev &e = emit("remove");
		e.actor = a.snap();
		e.reason = reason;
	}

	void throw_seed() {
		double x = boss.pos[0], y = boss.pos[1];
		double start[2] = { x + 96, y - 16 };
		std::array<double, 2> goal = { x + 112, y + 72 };
		if (!players.empty()) {
			goal = players.rows[(size_t)rng.choice_index((int64_t)players.rows.size())].second;
		}
		double flight = rng.uniform(1.4, 2.5);
		double limit = num(E_fire["seed_vx_limit"]);
		double vx = pmax(-limit, pmin(limit, (goal[0] - start[0] - 16) / flight + rng.uniform(-80, 80)));
		double g = num(E_fire["gravity_px_s2"]);
		double vy = (goal[1] - start[1] - 16 - .5 * g * flight * flight) / flight + rng.uniform(-120, 40);
		vy = pmax(-num(E_fire["seed_up_max"]), pmin(-num(E_fire["seed_up_min"]), vy));
		bool has_layer = false;
		double layer = 0, best = 0;
		for (const B &s : pack->ledges) {
			if (s.x <= goal[0] && goal[0] <= s.x + s.w) {
				double d = std::fabs(s.y - goal[1]);
				if (!has_layer || d < best) {
					best = d;
					layer = s.y;
				}
				has_layer = true;
			}
		}
		if (rng.random() < .5) {
			has_layer = false;
		}
		A &a = create("ice.crossseed", start[0], start[1]);
		a.kind = "seed";
		a.velocity[0] = vx;
		a.velocity[1] = vy;
		a.has_anchor = has_layer;
		a.anchor_y = layer;
		a.has_owner = true;
		a.owner = actual_id;
		created(a);
		emit_id("sound", a.id).name = ((Dictionary)pack->entities["sounds"])["seed"];
		shots += 1;
		emit("shot");
	}

	void split(int64_t id, const String &reason) {
		if (retired.count(id)) {
			return;
		}
		A &actor = *actors.find(id);
		double centre[2] = { actor.pos[0] + 16, actor.pos[1] + 16 };
		remove(id, reason);
		A &fx = create("ice.crossx", centre[0] - 24, centre[1] - 24);
		created(fx);
		emit_id("sound", fx.id).name = ((Dictionary)pack->entities["sounds"])["split"];
		Ray ray;
		ray.centre[0] = centre[0];
		ray.centre[1] = centre[1];
		ray.radius = num(E_fire["first_distance_px"]);
		ray.next = time + num(E_fire["split_period_s"]);
		ray.until = time + num(E_fire["ray_life_s"]);
		ray.directions = { 0, 90, 180, 270 };
		rays.push_back(ray);
		splits += 1;
		emit("split");
	}

	void fire_tick(double dt) {
		double g = num(E_fire["gravity_px_s2"]);
		for (int64_t id : std::vector<int64_t>(actors.order)) {
			A *a = actors.find(id);
			if (a == nullptr) {
				continue;
			}
			if (a->kind != "seed") {
				if (time + 1e-8 >= a->expiry) {
					remove(id, "LIFETIME");
				}
				continue;
			}
			double old_y = a->pos[1];
			double vx = a->velocity[0], vy = a->velocity[1];
			a->pos[0] += vx * dt;
			a->pos[1] += vy * dt + .5 * g * dt * dt;
			a->velocity[1] += g * dt;
			double x = a->pos[0], y = a->pos[1];
			bool blocked = false;
			for (const B &box : pack->solids) {
				blocked = blocked || overlap({ x, y, 32, 32 }, box);
			}
			if (!blocked && a->has_anchor && a->velocity[1] >= 0) {
				for (const B &s : pack->ledges) {
					if (s.y == a->anchor_y && old_y + 32 <= s.y && s.y <= y + 32 && x + 32 > s.x && x < s.x + s.w) {
						a->pos[1] = s.y - 32;
						blocked = true;
						break;
					}
				}
			}
			if (blocked) {
				split(id, "BLOCKED");
			} else if (time + 1e-8 >= a->expiry) {
				split(id, "LIFETIME");
			}
		}
		std::vector<size_t> finished;
		for (size_t i = 0; i < rays.size(); i++) {
			Ray &ray = rays[i];
			if (time + 1e-8 < ray.next) {
				continue;
			}
			ray.next += num(E_fire["split_period_s"]);
			double cx = ray.centre[0], cy = ray.centre[1], radius = ray.radius;
			for (int64_t direction : std::vector<int64_t>(ray.directions)) {
				int dx = direction == 0 ? 1 : direction == 180 ? -1 : 0;
				int dy = direction == 90 ? 1 : direction == 270 ? -1 : 0;
				double px = cx + dx * radius - 24, py_ = cy + dy * radius - 24;
				bool blocked = false;
				for (const B &box : pack->solids) {
					blocked = blocked || overlap({ px, py_, 48, 48 }, box);
				}
				if (blocked) {
					ray.directions.erase(std::find(ray.directions.begin(), ray.directions.end(), direction));
				} else {
					A &part = create("ice.crosspart", px, py_);
					part.facing = direction;
					created(part);
				}
			}
			ray.radius += num(E_fire["step_px"]);
			if (ray.directions.empty() || time >= ray.until) {
				finished.push_back(i);
			}
		}
		for (size_t i = finished.size(); i-- > 0;) {
			rays.erase(rays.begin() + (std::ptrdiff_t)finished[i]);
		}
	}

	void boss_tick(double dt) {
		double x = boss.pos[0], y = boss.pos[1];
		if (state == "walk") {
			auto s = support(y + 144);
			if (!s) {
				edge_attack();
				return;
			}
			double lo = s->first, hi = s->second;
			int64_t sign = boss.facing == 0 ? 1 : -1;
			double nx = pmax(lo, pmin(hi - 224, x + (double)sign * num(E_boss["speed_px_s"]) * dt));
			boss.pos[0] = nx;
			if ((nx <= lo + .001 && sign < 0) || (nx >= hi - 224 - .001 && sign > 0)) {
				edge_attack();
			}
		} else if (state == "attack") {
			while (!pending.empty() && time + 1e-8 >= pending.front()) {
				pending.erase(pending.begin());
				throw_seed();
			}
			if (time + 1e-8 >= until) {
				choose_move();
			}
		} else if (state == "up" || state == "down") {
			double g = num(E_boss["gravity_px_s2"]);
			double old_v = vertical_v;
			boss.pos[1] += old_v * dt + .5 * g * dt * dt;
			vertical_v += g * dt;
			if (old_v < 0 && 0 <= vertical_v) {
				set_pose(1);
			}
			if (vertical_v > 0 && boss.pos[1] >= landing_y) {
				boss.pos[1] = landing_y;
				set_state("land");
				until = time + .05;
			}
		} else if (state == "land" && time + 1e-8 >= until) {
			set_state("walk");
		}
	}

	void add_damage(int64_t value, int64_t objid) override {
		if (objid != actual_id || state == "waiting" || state == "dying" || state == "done" || value <= 0) {
			return;
		}
		int64_t required = py::to_int(E_boss["required_damage"]);
		damage = std::min(required, damage + value);
		emit_props(actual_id, one("HITPOINTS", std::max((int64_t)1, required - damage)));
	}

	void phase_tick() {
		int64_t required = py::to_int(E_boss["required_damage"]);
		if (damage < required || time + 1e-8 < phase_started + num(E_boss["phase_min_s"])) {
			return;
		}
		Dictionary row;
		row["phase"] = phase;
		row["start"] = phase_started;
		row["end"] = time;
		row["elapsed"] = time - phase_started;
		row["damage"] = damage;
		phase_history.push_back(row);
		if (phase == py::to_int(E_boss["phases"])) {
			die();
		} else {
			phase += 1;
			phase_started = time;
			damage = 0;
			emit_props(actual_id, one("HITPOINTS", required));
			emit("refill");
		}
	}

	void native_destroy(int64_t oid, int64_t reason) override {
		if (actors.has(oid) && reason == 3) {
			remove(oid, "SHIELD");
		}
	}

	void die() {
		set_state("dying");
		pending.clear();
		rays.clear();
		for (int64_t id : std::vector<int64_t>(actors.order)) {
			remove(id);
		}
		until = time + num(E_boss["death_s"]);
		emit_id("death_begin", actual_id);
	}

	void tick_all(double dt) override {
		if (state == "waiting") {
			return;
		}
		const double step = 1.0 / 120;
		remainder += dt;
		while (remainder + 1e-10 >= step) {
			remainder -= step;
			time += step;
			if (state == "waiting" || state == "done") {
				continue;
			}
			if (state == "dying") {
				if (time + 1e-8 >= until) {
					set_state("done");
					emit("victory");
				}
				continue;
			}
			phase_tick();
			if (state == "dying") {
				continue;
			}
			boss_tick(step);
			fire_tick(step);
			if (time + 1e-8 >= next_sync) {
				next_sync = time + .05;
				Ev &e = emit_id("move", actual_id);
				e.pos[0] = boss.pos[0];
				e.pos[1] = boss.pos[1];
				for (int64_t id : actors.order) {
					const A &a = *actors.find(id);
					if (a.kind == "seed") {
						Ev &m = emit_id("move", id);
						m.pos[0] = a.pos[0];
						m.pos[1] = a.pos[1];
					}
				}
			}
		}
	}

	void terrain_ids(const std::function<void(int64_t)> &add) const override {
		add(boss.id);
		for (int64_t oid : actors.order) {
			add(oid);
		}
		for (int64_t oid : retired) {
			add(oid);
		}
	}

	Dictionary status() override {
		Dictionary out;
		out["state"] = py::str(state);
		out["time"] = time;
		Dictionary b;
		b["id"] = boss.id;
		b["pos"] = pair_array(boss.pos[0], boss.pos[1]);
		Array size;
		size.push_back((int64_t)224);
		size.push_back((int64_t)144);
		b["size"] = size;
		b["facing"] = boss.facing;
		b["pose"] = boss.pose;
		out["boss"] = b;
		out["damage"] = damage;
		out["phase"] = phase;
		out["phase_started"] = has_phase_started ? Variant(phase_started) : Variant();
		out["phase_history"] = phase_history.duplicate(true);
		out["shots"] = shots;
		out["volleys"] = volleys;
		out["splits"] = splits;
		out["actors"] = (int64_t)actors.size();
		out["rays"] = (int64_t)rays.size();
		return out;
	}
};

// ---------------------------------------------------------------- session

// IceBossLiveSession / BoundMidSession
class Session : public Runtime {
public:
	Transport *server;
	Bridge *bridge;
	std::shared_ptr<Layouts> layouts;
	std::unique_ptr<IcePack> pack;
	std::unique_ptr<Controller> controller;
	bool mid;
	int64_t seed;
	int64_t worldid = 1;
	DeltaBatch batch;
	std::unique_ptr<SupplyDrops> supplies;
	std::string phase = "waiting";
	double room_time = 0.;
	bool bootstrapped = false;
	std::set<int64_t> retired, created;
	int64_t native_damage = 0, native_destroy = 0, frames = 0;
	double max_tick_ms = 0.;
	double wire_ms = 0.;
	int64_t sent_ms = 0;
	double frame_start = 0., event_time = 0.;
	std::string error;

	Session(Transport *p_server, Bridge *p_bridge, std::unique_ptr<IcePack> p_pack, bool p_mid, int64_t p_seed) :
			server(p_server), bridge(p_bridge), layouts(p_server->layouts), pack(std::move(p_pack)), mid(p_mid), seed(p_seed),
			batch(p_server->layouts, 1) {
		if (mid) {
			controller = std::make_unique<MidController>(pack.get(), seed, py::to_int(pack->scene["boss_id"]));
		} else {
			controller = std::make_unique<BossController>(pack.get(), seed);
		}
		controller->next_id = pack->next_id;
		supplies = std::make_unique<SupplyDrops>(server, &error, "efb_run", SupplyDrops::os_random());
	}

	DeltaBatch *delta_batch() override { return &batch; }
	void set_bridge(Bridge *p_bridge) override { bridge = p_bridge; }

	// run_generation.runtime_terrain_ids: the controller's ids, and the
	// pack scene's *_id values
	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override {
		auto add = [&](int64_t v) {
			if (terrain.count(v)) {
				out.insert(v);
			}
		};
		Array keys = pack->scene.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			Variant v = pack->scene[keys[i]];
			if (String(keys[i]).ends_with("_id") && v.get_type() == Variant::INT) {
				add((int64_t)v);
			}
		}
		controller->terrain_ids(add);
	}

	int64_t offset() const { return std::max((int64_t)0, py::round((event_time - frame_start) * 1000)); }

	void action(const Ev &e) {
		event_time = e.at;
		const std::string &kind = e.kind;
		int64_t off = offset();
		if (mid && kind == "victory") {
			phase = "done";
			Dictionary values;
			values["VID"] = "ice.nextDoor";
			values["INTERACT"] = (int64_t)255;
			batch.props(py::to_int(pack->scene["exit_id"]), values, off);
			return;
		}
		if (mid && kind == "death_begin") {
			int64_t oid = py::to_int(pack->scene["boss_id"]);
			if (!retired.count(oid)) {
				batch.world_sound(((Dictionary)pack->entities["sounds"])["death"], off);
				batch.destroy(oid, worldid, "INTERNAL", off);
				retired.insert(oid);
			}
			return;
		}
		if (kind == "props") {
			batch.props(e.id, e.values, off);
		} else if (kind == "anim") {
			batch.animprops(e.id, e.anim, py::round(e.duration * 1000), false, off);
		} else if (kind == "sound") {
			batch.sound(e.id, e.name, off);
		} else if (kind == "shake") {
			batch.shake(e.magnitude, e.shake_duration, off);
		} else if (kind == "move") {
			batch.move_to(e.id, py::round(e.pos[0] * 256), py::round(e.pos[1] * 256), (int64_t)50, off);
		} else if (kind == "create") {
			const Snap &a = e.actor;
			Dictionary p = pack->props(a.vid);
			p["xmp"] = py::round(a.pos[0] * 256);
			p["ymp"] = py::round(a.pos[1] * 256);
			p["facing"] = a.facing;
			p["pose"] = a.pose;
			if (a.hp.get_type() != Variant::NIL) {
				p["hitpoints"] = a.hp;
			}
			if (a.kind == "fx") {
				p["draw"] = true;
				p["facing"] = (int64_t)270;
			}
			created.insert(a.id);
			std::string err;
			Dictionary wire = gen::normalize(*layouts, "Properties", py::deepcopy(p), &err);
			if (!err.empty() && error.empty()) {
				error = err;
			}
			batch.create(a.id, wire, a.has_owner ? a.owner : 0, off);
		} else if (kind == "remove") {
			const Snap &a = e.actor;
			if (retired.count(a.id)) {
				return;
			}
			retired.insert(a.id);
			if (a.kind == "npc" && e.reason == "HITPOINTS") {
				supplies->killed((a.pos[0] + a.size[0] / 2) * 256, (a.pos[1] + a.size[1]) * 256);
			}
			batch.destroy(a.id, worldid, e.reason, off);
		} else if (kind == "retire_small") {
			batch.destroy(e.id, worldid, "INTERNAL", off);
			retired.insert(e.id);
		} else if (kind == "death_begin") {
			if (!retired.count(e.id)) {
				batch.world_sound(((Dictionary)pack->entities["sounds"])["boss_death"], off);
				batch.destroy(e.id, worldid, "INTERNAL", off);
				retired.insert(e.id);
			}
		} else if (kind == "ceiling_safe") {
			for (int64_t oid : pack->spikes.order) {
				batch.props(oid, one("DAMAGE", (int64_t)0), off);
			}
		} else if (kind == "victory") {
			phase = "done";
			for (const char *key : { "large_id", "cover_id", "gate_id" }) {
				int64_t oid = py::to_int(pack->scene[key]);
				if (!retired.count(oid)) {
					batch.destroy(oid, worldid, "INTERNAL", off);
					retired.insert(oid);
				}
			}
			batch.props(py::to_int(pack->scene["portal_id"]), one("INTERACT", (int64_t)255), off);
		}
	}

	void feedback(const Dictionary &e) {
		if (e.has("ownerid") && (py::truthy(e["ownerid"]) ? py::to_int(e["ownerid"]) : 0) != worldid) {
			return;
		}
		Variant victim = e.get("victim", Variant());
		int64_t oid = py::truthy(victim) ? py::to_int(victim) : 0;
		if (retired.count(oid)) {
			return;
		}
		String kind = py::to_str(e.get("kind", Variant()));
		if (kind == "damage") {
			Variant v = e.get("value", Variant());
			int64_t value = py::truthy(v) ? py::to_int(v) : 0;
			if (value <= 0) {
				return;
			}
			native_damage += 1;
			controller->add_damage(value, oid);
		} else if (kind == "destroy") {
			native_destroy += 1;
			Variant r = e.get("reason", Variant());
			controller->native_destroy(oid, py::truthy(r) ? py::to_int(r) : 0);
		} else {
			return;
		}
		for (const Ev &ev : controller->drain()) {
			action(ev);
		}
	}

	void step(double dt) override {
		auto began = std::chrono::steady_clock::now();
		frame_start = controller->time;
		event_time = frame_start;
		// the worker's players_provider: alive players' centres
		Players players;
		for (int64_t key : bridge->players.order) {
			const PlayerState &p = *bridge->players.find(key);
			if (p.alive) {
				players.rows.push_back({ { p.worldid, p.objid }, { (double)p.cx() / 256, (double)p.cy() / 256 } });
			}
		}
		controller->set_players(players);
		if (!bootstrapped && !players.empty()) {
			bootstrapped = true;
			controller->start();
			phase = "fighting";
		}
		Array events = bridge->poll_events();
		for (int64_t i = 0; i < events.size(); i++) {
			if (events[i].get_type() == Variant::DICTIONARY) {
				feedback(events[i]);
			}
		}
		controller->tick_all(dt);
		for (const Ev &e : controller->drain()) {
			action(e);
		}
		room_time = controller->time;
		wire_ms += dt * 1000;
		int64_t ms = py::round(wire_ms);
		batch.dt = ms - sent_ms;
		sent_ms = ms;
		std::string err;
		PackedByteArray payload = batch.encode(&err);
		if (!err.empty() && error.empty()) {
			error = err;
		}
		server->send_delta(payload);
		batch.clear();
		supplies->flush();
		frames += 1;
		double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
		max_tick_ms = pmax(max_tick_ms, took);
	}

	Dictionary status() override {
		Dictionary out;
		out["map"] = mid ? "ice_mid" : "ice_boss";
		out["phase"] = py::str(phase);
		out["seed"] = seed;
		out["time"] = room_time;
		out["controller"] = controller->status();
		out["refusing"] = ((Dictionary)out["controller"]).get("refusing", Array()); // (full_run.gd reads it here)
		out["frames"] = frames;
		out["native_damage"] = native_damage;
		out["native_destroy"] = native_destroy;
		out["max_tick_ms"] = max_tick_ms;
		return out;
	}
};

int64_t only(const Dictionary &objects, const char *vid, std::string *error) {
	Array ids = objects.keys();
	int64_t found = 0, count = 0;
	for (int64_t i = 0; i < ids.size(); i++) {
		if (((Dictionary)objects[ids[i]]).get("vid", Variant()) == Variant(vid)) {
			found = py::to_int(ids[i]);
			count++;
		}
	}
	if (count != 1 && error->empty()) {
		*error = std::string("EFB encounter requires one ") + vid;
	}
	return found;
}

// USER-REPORTED (2026-11-10): "the efb boss can go through the blue wall on
// the right". The boss arena ends at its gate, the blue ice.fwall that opens
// on the boss's death, not where the floor ends: efb_run's floor runs on
// under the gate into the portal's alcove (352 px), and bound_pack's right
// came from the floor, so the boss walked through the gate (its walk keeps
// only to [left + 64, right - 64 - width]). MEASURED (the EFB captures' four
// boss rooms, both layouts): the boss's right edge peaks one walk step short
// of the fwall less 64 px (1004330 mp, fwall at 1024000), the king mite
// stops at the fwall (1548288) and no spike falls right of it. The
// reference's own ice_boss scene has right = the fwall's x (5664 px). The
// game's run only: the transcripts replay the reference's floor-wide bound.
void gate_bound(IcePack &pack) {
	int64_t gate = py::to_int(pack.scene.get("gate_id", (int64_t)0));
	Variant row = pack.templates.get(String::num_int64(gate), Variant());
	if (gate == 0 || row.get_type() != Variant::DICTIONARY) {
		return;
	}
	B r = rect((Dictionary)row);
	if (pack.left < r.x && r.x < pack.right) {
		pack.right = r.x;
		pack.scene["right"] = r.x;
	}
}

// encounters.bound_pack
std::unique_ptr<IcePack> bound_pack(Pack *level_pack, RoomInstance *instance, std::string *error) {
	Archive &archive = *level_pack->archive;
	bool mid = instance->role == "mid";
	std::string root = mid ? "maps/ice_mid/" : "maps/ice_boss/";
	auto pack = std::make_unique<IcePack>();
	pack->entities = py::deepcopy(archive.json(root + "entities.json"));
	pack->dynamic_templates = py::deepcopy(archive.json(root + "dynamic-templates.json"));
	if (!mid) {
		pack->scene = py::deepcopy(archive.json(root + "scene.json"));
	}
	Dictionary level_templates = level_pack->dynamic_templates();
	Array vids = level_templates.keys();
	for (int64_t i = 0; i < vids.size(); i++) {
		pack->dynamic_templates[vids[i]] = py::deepcopy(level_templates[vids[i]]);
	}
	Dictionary objects = py::deepcopy(instance->recipe["objects"]);
	Array ids = objects.keys();
	int64_t top = 0;
	std::vector<B> structural;
	for (int64_t i = 0; i < ids.size(); i++) {
		Dictionary p = objects[ids[i]];
		pack->templates[String::num_int64(py::to_int(ids[i]))] = p;
		Variant kind = p.get("terraintype", Variant());
		if (py::eq(kind, (int64_t)1)) {
			pack->solids.push_back(rect(p));
			Variant bw = p.get("boundsworld", Variant());
			if (!(bw.get_type() == Variant::BOOL && !(bool)bw)) {
				structural.push_back(rect(p));
			}
		} else if (py::eq(kind, (int64_t)2)) {
			pack->ledges.push_back(rect(p));
		}
		top = std::max(top, py::to_int(ids[i]));
	}
	pack->surfaces = pack->solids;
	pack->surfaces.insert(pack->surfaces.end(), pack->ledges.begin(), pack->ledges.end());
	if (structural.empty()) {
		*error = "EFB encounter has no native structural walls";
		return nullptr;
	}
	B first = structural[0];
	double bounds[4] = { first.x, first.y, first.x + first.w, first.y + first.h };
	std::vector<std::pair<double, double>> layers;
	for (const B &s : structural) {
		bounds[0] = pmin(bounds[0], s.x);
		bounds[1] = pmin(bounds[1], s.y);
		bounds[2] = pmax(bounds[2], s.x + s.w);
		bounds[3] = pmax(bounds[3], s.y + s.h);
		if (s.w > s.h) {
			bool seen = false;
			for (auto &l : layers) {
				if (l.first == s.y) {
					l.second += s.w;
					seen = true;
				}
			}
			if (!seen) {
				layers.push_back({ s.y, s.w });
			}
		}
	}
	double floor = layers[0].first, weight = layers[0].second;
	for (auto &l : layers) {
		if (l.second > weight) {
			floor = l.first;
			weight = l.second;
		}
	}
	bool any = false;
	double left = 0, right = 0;
	for (const B &s : structural) {
		if (s.y == floor && s.w > s.h) {
			left = any ? pmin(left, s.x) : s.x;
			right = any ? pmax(right, s.x + s.w) : s.x + s.w;
			any = true;
		}
	}
	pack->left = left;
	pack->right = right;
	pack->floor = floor;
	pack->scene["left"] = left;
	pack->scene["right"] = right;
	pack->scene["floor"] = floor;
	Array b;
	for (double v : bounds) {
		b.push_back(v);
	}
	pack->scene["bounds"] = b;
	pack->scene["spawn_id"] = ((Dictionary)instance->recipe["metadata"])["spawn_marker_id"];
	pack->scene["source"] = py::str("efb_run:" + instance->role);
	Dictionary links = instance->recipe["links"];
	Array link_ids = links.keys();
	if (mid) {
		pack->scene["boss_id"] = only(objects, "ice.crossbeast", error);
		int64_t exits = 0, exit = 0;
		for (int64_t i = 0; i < link_ids.size(); i++) {
			if (((Dictionary)links[link_ids[i]]).get("destination", Variant()) == Variant("sector_3")) {
				exit = py::to_int(link_ids[i]);
				exits++;
			}
		}
		if (exits != 1 && error->empty()) {
			*error = "EFB Mid forward exit ambiguous";
		}
		pack->scene["exit_id"] = exit;
		std::set<double> rows;
		for (const B &l : pack->ledges) {
			rows.insert(l.y);
		}
		Array rows_out;
		for (double r : rows) {
			rows_out.push_back(r);
		}
		pack->scene["rows"] = rows_out;
		std::map<double, std::vector<std::pair<double, double>>> runs;
		for (const B &s : pack->surfaces) {
			if (rows.count(s.y) || s.y == floor) {
				runs[s.y].push_back({ s.x, s.x + s.w });
			}
		}
		for (auto &[y, spans] : runs) {
			std::sort(spans.begin(), spans.end());
			std::vector<std::pair<double, double>> merged;
			for (auto &[a, c] : spans) {
				if (!merged.empty() && a <= merged.back().second) {
					merged.back().second = pmax(c, merged.back().second);
				} else {
					merged.push_back({ a, c });
				}
			}
			pack->runs[y] = merged;
		}
	} else {
		pack->scene["small_id"] = only(objects, "ice.kmite", error);
		pack->scene["large_id"] = only(objects, "ice.dinoambush", error);
		pack->scene["cover_id"] = only(objects, "ice.dinocover", error);
		pack->scene["gate_id"] = only(objects, "ice.fwall", error);
		for (int64_t i = 0; i < link_ids.size(); i++) {
			if (py::truthy(((Dictionary)links[link_ids[i]]).get("external", Variant()))) {
				pack->scene["portal_id"] = py::to_int(link_ids[i]);
				break;
			}
		}
		std::map<int64_t, int64_t> spike_z;
		for (int64_t i = 0; i < ids.size(); i++) {
			Dictionary p = objects[ids[i]];
			if (p.get("vid", Variant()) == Variant("ice.ddebris")) {
				pack->spikes.set(py::to_int(ids[i]), rect(p));
				spike_z[py::to_int(ids[i])] = py::to_int(p.get("z", (int64_t)0));
			}
		}
		for (int64_t i = 0; i < ids.size(); i++) {
			Dictionary p = objects[ids[i]];
			Variant vid = p.get("vid", Variant()), draw = p.get("draw", Variant());
			if ((vid.get_type() == Variant::STRING && !((String)vid).is_empty()) || draw.get_type() != Variant::BOOL || (bool)draw ||
					py::to_int(p.get("hmp", (int64_t)0)) != 8192) {
				continue;
			}
			B r = rect(p);
			IcePack::Segment segment;
			segment.id = py::to_int(ids[i]);
			for (int64_t oid : pack->spikes.order) {
				const B &s = *pack->spikes.find(oid);
				if (spike_z[oid] == 11 && std::fabs(s.y - r.y) < .01 && s.x >= r.x - .01 && s.x < r.x + r.w - .01) {
					segment.spikes.push_back(oid);
				}
			}
			if (!segment.spikes.empty()) {
				pack->segments.push_back(segment);
			}
		}
	}
	pack->next_id = top + 1000;
	return pack;
}

} // namespace

std::unique_ptr<Runtime> encounter(Transport *server, RoomInstance *instance, Bridge *bridge, Pack *level_pack, std::string *error) {
	std::unique_ptr<IcePack> pack = bound_pack(level_pack, instance, error);
	if (!error->empty()) {
		return nullptr;
	}
	pack->live_hp = level_pack->game;
	if (level_pack->game && instance->role != "mid") {
		gate_bound(*pack);
	}
	auto session = std::make_unique<Session>(server, bridge, std::move(pack), instance->role == "mid", instance->seed);
	return session;
}

bool finished(Runtime *runtime) {
	Session *session = static_cast<Session *>(runtime);
	return session->phase == "done" && session->controller->state == "done";
}

} // namespace ice
} // namespace fullrun
