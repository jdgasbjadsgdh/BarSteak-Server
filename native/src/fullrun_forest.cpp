// The Fire Forest encounters in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// fireforest/controller.py ForestController as eff_capture_policy's
// MeasuredForestController changes it, fireforest/session.py
// ForestLiveSession with the worker's EFF drop policy, and
// eff_run/encounters.py's binding. Pixels, as the controller keeps them;
// arithmetic in the Python's order.

#include "fullrun_forest.h"

#include "fullrun_boss_guard.h"
#include "fullrun_eff_gen.h"
#include "fullrun_gen.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <optional>

using namespace godot;

namespace fullrun {
namespace forest {

namespace {

constexpr double INF = std::numeric_limits<double>::infinity();
constexpr double PI = 3.141592653589793;
constexpr double TAU = 6.283185307179586;

double num(const Variant &v) { return gen::num(v); }
Variant pget(const Dictionary &d, const char *k, const Variant &f = (int64_t)0) { return d.has(k) ? d[k] : f; }
double pmax(double a, double b) { return b > a ? b : a; }
double pmin(double a, double b) { return b < a ? b : a; }
double dist(double ax, double ay, double bx, double by) { return py::hypot(ax - bx, ay - by); }

Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}

struct Box {
	double x, y, w, h;
};
Box rect(const Dictionary &p) {
	return { num(pget(p, "xmp")) / 256, num(pget(p, "ymp")) / 256, num(pget(p, "wmp")) / 256, num(pget(p, "hmp")) / 256 };
}

// controller.swept_box
std::optional<double> swept_box(const double start[2], const double end[2], const double size[2], const Box &r) {
	double lo = 0., hi = 1.;
	double rect_xy[2] = { r.x, r.y }, rect_wh[2] = { r.w, r.h };
	for (int i = 0; i < 2; i++) {
		double p = start[i], q = end[i], w = size[i];
		double a = rect_xy[i] - w, b = rect_xy[i] + rect_wh[i], delta = q - p;
		if (std::fabs(delta) < 1e-9) {
			if (p <= a || p >= b) {
				return std::nullopt;
			}
		} else {
			double u = (a - p) / delta, v = (b - p) / delta;
			lo = pmax(lo, pmin(u, v));
			hi = pmin(hi, pmax(u, v));
			if (hi < lo) {
				return std::nullopt;
			}
		}
	}
	if (hi >= 0 && lo <= 1) {
		return lo;
	}
	return std::nullopt;
}

struct A {
	int64_t id = 0;
	std::string kind;
	String vid;
	double pos[2] = { 0, 0 }, size[2] = { 0, 0 }, vel[2] = { 0, 0 };
	Variant hp;
	double born = 0, expiry = INF;
	bool grounded = false;
	int64_t facing = 0, pose = 1;
	double next_jump = 0.;
	int64_t owner = 0;
	double gravity = 0.;
	std::vector<int64_t> children;
	int64_t patrol_sign = 1;
	// extras
	bool has_max_fall = false;
	double max_fall = 0;
	bool has_flame_next = false;
	double flame_next = 0;
	bool has_launched = false, launched = false;
	bool has_riding = false;
	int64_t riding = 0;
	bool has_follow = false;
	int64_t follow = 0;
	int64_t region = 0;
	double rise_speed = 0, origin_y = 0, previous_y = 0, ceiling = 0;
	bool accelerated = false;
	Dictionary properties;
	double cx() const { return pos[0] + size[0] / 2; }
	double cy() const { return pos[1] + size[1] / 2; }
};

struct Point {
	double pos[2];
	int64_t dt_ms;
	double until;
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
	int64_t shake_duration = 0;
	double pos[2] = { 0, 0 };
	A actor;
	String reason;
	std::vector<Point> points;
	double speed = 0;
};

struct FEv {
	double at;
	std::string kind;
	std::string mode;
	int64_t index = 0;
	bool air = false;
	int64_t slot = 2;
};

struct FPack {
	std::string kind;
	// the game's own run (Pack::game): stages publish their real remaining hp
	bool live_hp = false;
	Dictionary entities, dynamic_templates, templates, scene;
	std::vector<Box> solids;
	Dictionary props(const String &vid) const { return py::deepcopy(dynamic_templates[vid]); }
};

// ForestController with MeasuredForestController's overrides
class Controller {
public:
	// retail_game.gd KILL_DAMAGE: an admin's /kill on a boss its hits do not
	// remove (add_damage)
	static constexpr int64_t ADMIN_KILL_DAMAGE = 1000000;

	Controller(FPack *p, int64_t seed) : pack(p), kind(p->kind), rng(seed) {
		Dictionary scene = pack->scene;
		boss_pillar = py::to_int(pget(scene, "boss_pillar", (int64_t)0));
		spawn_regions = scene.has("spawn_regions") ? (Array)scene["spawn_regions"] : (Array)pget(scene, "flats", Array());
		for (int64_t i = 0; i < spawn_regions.size(); i++) {
			platform_next.push_back(rng.uniform(.1, .6));
		}
		tick_boxes = pack->solids;
		int64_t oid = py::to_int(scene["boss_id"]);
		Dictionary p0 = pack->templates[String::num_int64(oid)];
		Box r = rect(p0);
		boss.id = oid;
		boss.vid = p0["vid"];
		boss.pos[0] = r.x;
		boss.pos[1] = r.y;
		boss.size[0] = r.w;
		boss.size[1] = r.h;
		boss.facing = py::to_int(pget(p0, "facing", (int64_t)0));
		boss.pose = py::to_int(pget(p0, "pose", (int64_t)1));
		E_boss = pack->entities["boss"];
		E_npc = pack->entities["npc"];
		E_projectile = pack->entities["projectile"];
		E_platforms = pack->entities.get("platforms", Dictionary());
	}

	FPack *pack;
	std::string kind;
	PyRandom rng;
	double time = 0.;
	std::string state = "waiting";
	int64_t phase = 0;
	std::vector<std::pair<std::pair<int64_t, int64_t>, std::array<double, 2>>> players;
	std::vector<Ev> events;
	OrderedMap<int64_t, A> actors;
	int64_t next_id = 2000;
	double next_wire = 0.;
	std::set<int64_t> retired;
	std::vector<FEv> pending;
	Variant damage = 0.;
	bool has_timer = false;
	double timer_start = 0;
	double phase_start = 0., next_attack = 0.;
	std::string action = "idle";
	struct Motion {
		double start;
		double origin[2], destination[2];
		double duration;
		std::string mode;
		double arc = 0;
		bool has_points = false;
		std::vector<Point> points;
	};
	std::optional<Motion> motion;
	double next_slam = INF, next_turn = 0.;
	int64_t direction = -1;
	double next_bug = 0., next_fire = 0.;
	bool has_death_at = false;
	double death_at = 0;
	int64_t kills = 0;
	int64_t boss_pillar = 0;
	Array spawn_regions;
	std::vector<double> platform_next;
	struct PlatformBox {
		int64_t oid;
		double x, y, w, h, old;
	};
	std::vector<PlatformBox> platform_boxes;
	std::vector<Box> tick_boxes;
	A boss;
	double until = 0;
	int64_t slam_pillar = 0;
	double death_landing[2] = { 0, 0 };
	bool in_mid_emit = false;
	int64_t capture_mid_phase = 0;
	Dictionary E_boss, E_npc, E_projectile, E_platforms;

	Ev &emit(const std::string &k) {
		Ev e;
		e.kind = k;
		e.at = time;
		events.push_back(e);
		return events.back();
	}
	Ev &emit_id(const std::string &k, int64_t id) {
		Ev &e = emit(k);
		e.has_id = true;
		e.id = id;
		return e;
	}
	std::vector<Ev> drain() {
		std::vector<Ev> out;
		out.swap(events);
		return out;
	}
	void start() {
		if (state == "waiting") {
			state = "dormant";
		}
	}
	std::optional<std::array<double, 2>> target(const A &a, double distance = INF) {
		if (a.kind == "frog") {
			distance = INF; // MeasuredForestController.target
		}
		bool any = false;
		double best_d = 0;
		std::array<double, 2> best{};
		for (auto &[k, p] : players) {
			double d = dist(a.cx(), a.cy(), p[0], p[1]);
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
	void face(A &a, double sign) {
		int64_t facing = sign >= 0 ? 0 : 180;
		if (a.facing != facing) {
			a.facing = facing;
			emit_id("props", a.id).values = dict({ { "FACING", facing } });
		}
	}
	void set_pose(A &a, int64_t value) {
		if (a.pose != value) {
			a.pose = value;
			emit_id("props", a.id).values = dict({ { "POSE", value } });
		}
	}
	void anim(int64_t id, int64_t slot, double duration) {
		Ev &e = emit_id("anim", id);
		e.anim = slot;
		e.duration = duration;
	}
	void sound(int64_t id, const std::string &name) { emit_id("sound", id).name = py::str("forest." + name); }

	// MeasuredForestController.new over ForestController.new
	A &create(const std::string &k, const String &vid, double px, double py_, double vx = 0., double vy = 0., double life = INF,
			const std::function<void(A &)> &extra = nullptr) {
		if (in_mid_emit && (k == "frog" || k == "seed" || k == "groundseed")) {
			static const double frog[3][2] = { { 2048, 10240 }, { 2816, 5632 }, { 4864, 12032 } };
			static const double other[3][2] = { { 4352, 9984 }, { 5120, 5376 }, { 7168, 11776 } };
			const double *o = k == "frog" ? frog[capture_mid_phase] : other[capture_mid_phase];
			double dx = o[0] / 256, dy = o[1] / 256;
			if (boss.facing == 0) {
				dx = boss.size[0] - dx - num(pack->props(vid)["wmp"]) / 256;
			}
			px = boss.pos[0] + dx;
			py_ = boss.pos[1] + dy;
		}
		double speed = vid == "forest.gmseed" ? 30000 : vid == "forest.gmseedpart" ? 12000 : vid == "forest.fireball" ? 35840 : 0;
		if (speed && (k == "seed" || k == "part" || k == "fireball")) {
			double angle = radians((double)py::round(degrees(std::atan2(vy, vx))));
			vx = (double)(int64_t)(speed * std::cos(angle)) * 1000 / 65536;
			vy = (double)(int64_t)(speed * std::sin(angle)) * 1000 / 65536;
		}
		if (k == "flame") {
			vx = vx >= 0 ? 54000. / 256 : -55000. / 256;
			vy = -48000. / 256;
			life = 1.;
		}
		Dictionary p = pack->props(vid);
		int64_t oid = next_id;
		next_id += 1;
		Box r = rect(p);
		A a;
		a.id = oid;
		a.kind = k;
		a.vid = vid;
		a.pos[0] = px;
		a.pos[1] = py_;
		a.size[0] = r.w;
		a.size[1] = r.h;
		a.vel[0] = vx;
		a.vel[1] = vy;
		a.hp = p.get("hitpoints", Variant());
		a.born = time;
		a.expiry = time + life;
		a.owner = boss.id;
		a.patrol_sign = k == "bug" ? (rng.choice_index(2) == 0 ? -1 : 1) : 1;
		if (k == "seed" || k == "groundseed" || k == "fireball") {
			a.facing = vx < 0 ? 180 : 0;
		}
		if (k == "firebomb") {
			a.facing = py::mod((int64_t)(degrees(std::atan2(vy, vx)) + 180), (int64_t)360);
		}
		if (extra) {
			extra(a);
		}
		if (k == "fireball") {
			a.has_max_fall = true;
			a.max_fall = 20000. * 1000 / 65536;
		}
		if (k == "frog") {
			a.gravity = 340000. / 256;
		}
		if (k == "flame") {
			a.gravity = 340000. / 256;
			a.has_flame_next = true;
			a.flame_next = time + .05;
		}
		A &stored = actors.set(oid, a);
		emit("create").actor = stored;
		return stored;
	}

	void remove(int64_t id, const String &reason = "INTERNAL") {
		if (retired.count(id)) {
			return;
		}
		retired.insert(id);
		A a;
		actors.pop(id, &a);
		Ev &e = emit("remove");
		e.actor = a;
		e.reason = reason;
		for (int64_t c : a.children) {
			if (actors.has(c)) {
				remove(c, "INTERNAL");
			}
		}
		if ((a.kind == "frog" || a.kind == "bug") && reason == "HITPOINTS") {
			kills += 1;
		}
	}

	std::vector<Ev> add_damage(int64_t value, int64_t objid) {
		if (value <= 0) {
			return {};
		}
		if (objid == boss.id) {
			// An admin's /kill wakes a dormant boss. The boss wakes only when a
			// player comes within acquire_px (fireforest/controller.py), and
			// only an awake boss moves on (ready()). /kill from the room's door
			// dealt the stage's damage to a boss that never began its fight:
			// EFF's mid and boss were never won (elite-hub-20hz,
			// WORLD_HZ_20.md, 2026-11-18). /kill's hit is retail_game.gd
			// KILL_DAMAGE (1,000,000) to a boss its hits do not remove; a
			// player's credited hit is at most the HP the boss shows (its
			// stage's required damage), so players still wake it by coming near.
			if (state == "dormant" && value >= ADMIN_KILL_DAMAGE) {
				activate();
			}
			if ((state != "dormant" && state != "fighting") || action == "cocoon" || action == "death_seek" || action == "death_burst" ||
					action == "death_fall") {
				return {};
			}
			Variant required = E_boss["required_damage"];
			double sum = num(damage) + (double)value;
			damage = num(required) < sum ? required : Variant(damage.get_type() == Variant::INT ? Variant((int64_t)sum) : Variant(sum));
			if (!has_timer) {
				has_timer = true;
				timer_start = time;
				emit("timer_started");
			}
			if (pack->live_hp) {
				// USER-REPORTED (2026-11-09): "some bosses have wayyyy to much
				// health like eff's second stage has 1 million health". A stage
				// counts damage to required_damage but published a flat 1000
				// the client could hit to 0; the game's run publishes what is
				// left, never below 1 while the stage waits for its minimum
				// time (as the EFB boss, fullrun_ice.cpp add_damage).
				emit_id("props", boss.id).values = dict({ { "HITPOINTS", std::max((int64_t)1, (int64_t)std::ceil(num(required) - num(damage))) } });
			}
			sync_boss_guard();
		} else if (A *a = actors.find(objid)) {
			if (a->kind == "frog" || a->kind == "bug") {
				a->hp = py::to_int(a->hp) - value;
				if (py::to_int(a->hp) <= 0) {
					remove(objid, "HITPOINTS");
				}
			}
		}
		return drain();
	}

	std::vector<Ev> native_destroy(int64_t objid, int64_t reason) {
		A *a = actors.find(objid);
		if (a != nullptr) {
			const std::string &k = a->kind;
			if ((k == "frog" || k == "bug") && reason == 2) {
				remove(objid, "HITPOINTS");
			} else if ((k == "seed" || k == "groundseed" || k == "part" || k == "flame" || k == "fireball" || k == "firebomb") && reason >= 1 &&
					reason <= 7) {
				if (reason == 5) {
					impact(objid);
				} else {
					static const char *names[8] = { "", "INTERNAL", "HITPOINTS", "SHIELD", "DAMAGES", "", "LIFETIME", "CANCEL" };
					remove(objid, names[reason]);
				}
			}
		}
		return drain();
	}

	void schedule(double delay, FEv e) {
		e.at = time + delay;
		pending.push_back(e);
	}

	bool ready() {
		if (num(damage) < num(E_boss["required_damage"]) || !has_timer) {
			return false;
		}
		double minimum = kind == "mid" ? num(E_boss["min_s"]) : num(((Array)E_boss["phase_min_s"])[phase]);
		return time - timer_start >= minimum - 1e-8;
	}

	void activate() {
		state = "fighting";
		next_attack = time + .25;
		emit("activated");
	}

	void mid_attack() {
		auto p = target(boss);
		double c[2] = { boss.cx(), boss.cy() };
		double distance = p ? dist(c[0], c[1], (*p)[0], (*p)[1]) : INF;
		std::string mode = distance > num(E_boss["mid_medium_px"]) ? "frog" : (distance <= num(E_boss["mid_near_px"]) ? "groundseed" : "seed");
		if (p) {
			face(boss, (*p)[0] - c[0]);
		}
		anim(boss.id, mode == "frog" ? 2 : 3, 2.178);
		emit("mid_attack");
		for (int64_t i = 0; i < 3; i++) {
			FEv e;
			e.kind = "mid_emit";
			e.mode = mode;
			e.index = i;
			schedule(.660 + (double)i * .330, e);
		}
		next_attack = time + num(E_boss["mid_attack_period_s"]);
	}

	void mid_emit(const FEv &e) {
		in_mid_emit = true;
		capture_mid_phase = e.index;
		int64_t sign = boss.facing == 0 ? 1 : -1;
		static const double offsets[3][2] = { { 17, 39 }, { 20, 57 }, { 28, 32 } };
		double dx = offsets[e.index][0], dy = offsets[e.index][1];
		double px = boss.pos[0] + (sign > 0 ? boss.size[0] - dx - 32 : dx), py_ = boss.pos[1] + dy;
		if (e.mode == "frog") {
			int64_t frogs = 0;
			for (int64_t oid : actors.order) {
				frogs += actors.find(oid)->kind == "frog" ? 1 : 0;
			}
			if ((double)frogs < num(E_npc["frog_cap"])) {
				create("frog", "forest.yjball", px, py_, (double)sign * 200, -190, INF, [](A &a) { a.gravity = 700.; });
			}
		} else if (e.mode == "seed") {
			double up = rng.uniform(320, 410);
			double vx = (double)sign * rng.uniform(190, 270);
			double g = num(E_projectile["seed_gravity_px_s2"]);
			double life = up / g + rng.uniform(.12, .35);
			A &a = create("seed", "forest.gmseed", px, py_, vx, -up, life, [g](A &a) { a.gravity = g; });
			sound(a.id, "gthrow");
		} else {
			double vx = (double)sign * rng.uniform(65, 110);
			A &a = create("groundseed", "forest.mbseed", px, py_, vx, -175, 8, [](A &a) { a.gravity = 228.8818359375; });
			sound(a.id, "gthrow");
		}
		in_mid_emit = false;
	}

	int64_t count_bugs() {
		int64_t n = 0;
		for (int64_t oid : actors.order) {
			n += actors.find(oid)->kind == "bug" ? 1 : 0;
		}
		return n;
	}

	void spawn_platform(int64_t region) {
		Array reg = spawn_regions[region];
		double x = num(reg[0]), y = num(reg[1]), w = num(reg[2]);
		static const int sizes[8][2] = { { 8, 8 }, { 8, 8 }, { 12, 12 }, { 12, 12 }, { 48, 48 }, { 48, 64 }, { 64, 48 }, { 64, 64 } };
		const int *size = sizes[rng.choice_index(8)];
		String vid = "forest.rock" + String::num_int64(size[0]) + "x" + String::num_int64(size[1]);
		double speed = rng.uniform(num(E_platforms["speed_min_px_s"]), num(E_platforms["speed_max_px_s"]));
		double px = rng.uniform(x + 8, x + w - size[0] - 8);
		A &a = create("platform", vid, px, y + 6, 0., 0., num(E_platforms["life_s"]), [&](A &a) {
			a.region = region;
			a.rise_speed = speed;
			a.origin_y = y + 6;
			a.accelerated = false;
			a.previous_y = y + 6;
			a.owner = 0;
			a.properties = dict({ { "move", dict({ { "vel", dict({ { "yvel", (int64_t)0 }, { "yaccel", (int64_t)-5 }, { "minyvel", -py::round(speed * 65536 / 1000) } }) } }) } });
		});
		bool any = false;
		double ceiling = -1600;
		for (const Box &s : pack->solids) {
			if (a.pos[0] + size[0] > s.x && a.pos[0] < s.x + s.w && s.y + s.h < y - 128) {
				ceiling = any ? pmax(ceiling, s.y + s.h) : s.y + s.h;
				any = true;
			}
		}
		a.ceiling = ceiling;
		emit("platform_spawn");
	}

	void platforms_step() {
		if (kind != "boss") {
			return;
		}
		if (state != "waiting") {
			for (size_t i = 0; i < platform_next.size(); i++) {
				if (time >= platform_next[i]) {
					int64_t live = 0;
					for (int64_t oid : actors.order) {
						const A &a = *actors.find(oid);
						live += a.kind == "platform" && a.region == (int64_t)i ? 1 : 0;
					}
					if ((double)live < num(E_platforms["cap_per_region"])) {
						spawn_platform((int64_t)i);
					}
					platform_next[i] = time + num(E_platforms["interval_s"]) * rng.uniform(.75, 1.25);
				}
			}
		}
		platform_boxes.clear();
		double initial = num(E_platforms["initial_accel_px_s2"]), accel = num(E_platforms["accel_px_s2"]);
		for (int64_t oid : std::vector<int64_t>(actors.order)) {
			A *a = actors.find(oid);
			if (a == nullptr || a->kind != "platform") {
				continue;
			}
			double age = time - a->born;
			a->previous_y = a->pos[1];
			double first = pmin(age, 2);
			double y = a->origin_y + initial * first * first / 2;
			double v = initial * first;
			if (age >= 2) {
				double t = age - 2;
				double reach = pmax(0, (-a->rise_speed - v) / accel);
				double t1 = pmin(t, reach);
				y += v * t1 + accel * t1 * t1 / 2 - a->rise_speed * pmax(0, t - reach);
				if (!a->accelerated) {
					a->accelerated = true;
					Ev &e = emit_id("platform_accelerate", a->id);
					e.speed = a->rise_speed;
				}
				if (y <= a->ceiling) {
					remove(oid, "BLOCKED");
					continue;
				}
			}
			a->pos[1] = y;
			if (a->size[0] >= 48) {
				platform_boxes.push_back({ a->id, a->pos[0], y, a->size[0], a->size[1], a->previous_y });
			}
		}
		tick_boxes = pack->solids;
	}

	void bugs(bool air) {
		double cap = num(E_npc["bug_cap"]);
		for (double dx : { 72., 152. }) {
			if ((double)count_bugs() >= cap) {
				break;
			}
			double g = num(E_npc["gravity_px_s2"]);
			create("bug", "forest.gobling", boss.pos[0] + dx, boss.pos[1] + boss.size[1] - 35, 0, 0, INF, [g](A &a) { a.gravity = g; });
		}
		emit("bug_drop");
	}

	void fire(bool air, int64_t slot) {
		if (air) {
			// MeasuredForestController.fire(air=True)
			double point[2] = { boss.pos[0] + (boss.facing == 0 ? 240 : 48), boss.pos[1] + 180 };
			auto t = target(boss);
			double tx = t ? (*t)[0] : point[0], ty = t ? (*t)[1] : point[1] + 500;
			double dx = tx - point[0], dy = ty - point[1];
			double distance = py::hypot(dx, dy);
			if (!distance) {
				distance = 1.;
			}
			double speed = 17920. * 1000 / 65536;
			create("firebomb", "forest.firebomb", point[0], point[1], dx / distance * speed, dy / distance * speed, 12);
			emit("boss_fire");
			return;
		}
		auto t = target(boss);
		double pos[2] = { boss.pos[0] + (boss.facing == 0 ? 240 : 48), boss.pos[1] + 128 };
		double dx = t ? (*t)[0] - pos[0] : (boss.facing == 180 ? -500 : 500);
		double speed = num(E_projectile["fireball_speed_px_s"]);
		double vx = pmax(-380, pmin(380, dx / 2 + rng.uniform(-80, 80)));
		double vy = -std::sqrt(pmax(0, speed * speed - vx * vx));
		double g = num(E_projectile["fireball_gravity_px_s2"]);
		A &a = create("fireball", "forest.fireball", pos[0], pos[1], vx, vy, 12, [g](A &a) { a.gravity = g; });
		int64_t fireball = a.id;
		sound(fireball, "gmlaunch");
		int64_t owner = fireball;
		for (int64_t size : { 28, 24, 20, 16, 12 }) {
			int64_t o = owner;
			A &child = create("tail", "forest.fbtail" + String::num_int64(size), pos[0], pos[1], 0., 0., 12, [o](A &c) {
				c.has_follow = true;
				c.follow = o;
			});
			int64_t cid = child.id;
			actors.find(fireball)->children.push_back(cid);
			owner = cid;
		}
		emit("boss_fire");
	}

	int64_t choose_pillar(bool adjacent = false) {
		Array pillars = pack->scene["pillars"];
		auto p = target(boss);
		std::vector<int64_t> candidates;
		for (int64_t i = 0; i < pillars.size(); i++) {
			if (!adjacent || std::llabs(i - boss_pillar) == 1) {
				candidates.push_back(i);
			}
		}
		if (candidates.empty()) {
			return boss_pillar;
		}
		if (p) {
			double px = (*p)[0];
			std::stable_sort(candidates.begin(), candidates.end(), [&](int64_t a, int64_t b) {
				Array pa = pillars[a], pb = pillars[b];
				return std::fabs(num(pa[0]) + num(pa[2]) / 2 - px) < std::fabs(num(pb[0]) + num(pb[2]) / 2 - px);
			});
			return rng.random() < num(E_boss["jump_near_weight"]) ? candidates.front() : candidates.back();
		}
		return candidates[(size_t)rng.choice_index((int64_t)candidates.size())];
	}

	void begin_motion(double dx_, double dy_, double duration, const std::string &mode, double arc = 0) {
		double destination[2] = { dx_, dy_ };
		if (mode == "slam_down" || mode == "slam_up") {
			bool down = mode == "slam_down";
			double start = num(E_boss[down ? "slam_start_px_s" : "slam_up_start_px_s"]);
			double increment = num(E_boss[down ? "slam_step_px_s" : "slam_up_step_px_s"]);
			double distance = dist(boss.pos[0], boss.pos[1], destination[0], destination[1]);
			double origin[2] = { boss.pos[0], boss.pos[1] };
			Motion m;
			m.start = time;
			m.origin[0] = origin[0];
			m.origin[1] = origin[1];
			m.destination[0] = destination[0];
			m.destination[1] = destination[1];
			m.mode = mode;
			m.has_points = true;
			double cumulative = 0;
			for (int64_t i = 0; i < 10; i++) {
				int64_t ms = std::max((int64_t)1, py::round(1000 * distance / 10 / (start + increment * (double)i)));
				cumulative += (double)ms / 1000;
				Point pt;
				for (int j = 0; j < 2; j++) {
					pt.pos[j] = origin[j] + (destination[j] - origin[j]) * (double)(i + 1) / 10;
				}
				pt.dt_ms = ms;
				pt.until = cumulative;
				m.points.push_back(pt);
			}
			m.duration = cumulative;
			motion = m;
			action = mode;
			set_pose(boss, 1);
			Ev &e = emit_id("motion_path", boss.id);
			e.points = m.points;
			return;
		}
		Motion m;
		m.start = time;
		m.origin[0] = boss.pos[0];
		m.origin[1] = boss.pos[1];
		m.destination[0] = destination[0];
		m.destination[1] = destination[1];
		m.duration = duration;
		m.mode = mode;
		m.arc = arc;
		motion = m;
		action = mode;
		set_pose(boss, 1);
	}

	void ground_attack() {
		auto p = target(boss);
		if (p) {
			face(boss, (*p)[0] - boss.cx());
		}
		std::vector<std::string> choices = { "lob", "jump" };
		if ((double)count_bugs() < num(E_npc["bug_cap"])) {
			choices.push_back("bugs");
		}
		std::string mode = choices[(size_t)rng.choice_index((int64_t)choices.size())];
		if (mode == "jump") {
			int64_t index = choose_pillar(true);
			Array pillar = ((Array)pack->scene["pillars"])[index];
			face(boss, num(pillar[0]) - 64 - boss.pos[0]);
			anim(boss.id, 8, num(E_boss["jump_windup_s"]));
			FEv e;
			e.kind = "jump";
			e.index = index;
			schedule(num(E_boss["jump_windup_s"]), e);
			next_attack = time + num(E_boss["jump_windup_s"]) + num(E_boss["jump_s"]) + num(E_boss["ground_recovery_s"]);
		} else if (mode == "bugs") {
			anim(boss.id, 1, 1.518);
			FEv e;
			e.kind = "bugs";
			schedule(.528, e);
			next_attack = time + 1.518;
		} else {
			std::vector<int64_t> slots = { 2, 3, 4, 5 };
			rng.shuffle(slots);
			for (size_t i = 0; i < slots.size(); i++) {
				FEv e;
				e.kind = "lob";
				e.slot = slots[i];
				schedule((double)i * .69, e);
			}
			next_attack = time + 4 * .69 + num(E_boss["ground_recovery_s"]);
		}
		emit("ground_attack");
	}

	double flight_height(int64_t ph) {
		Array pillars = pack->scene["pillars"];
		double lowest = INF;
		for (int64_t i = 0; i < pillars.size(); i++) {
			lowest = pmin(lowest, num(((Array)pillars[i])[1]));
		}
		return lowest - 320 - (ph == 1 ? 96 : 416);
	}

	// a stage's starting hp: the reference's flat 1000; the game's run the
	// stage's own required damage (1000 in both arenas' entities today)
	Variant stage_hp() const {
		return pack->live_hp ? Variant((int64_t)std::ceil(num(E_boss["required_damage"]))) : Variant((int64_t)1000);
	}

	void phase_transition() {
		pending.clear();
		if (phase == 0) {
			action = "cocoon";
			until = time + num(E_boss["cocoon_s"]);
			motion.reset();
			boss.vid = "forest.goblinmotherf";
			damage = 0;
			has_timer = false;
			emit_id("props", boss.id).values = dict({ { "VID", boss.vid }, { "INVULNERABLE", true }, { "HITPOINTS", stage_hp() }, { "POSE", (int64_t)1 } });
			anim(boss.id, 1, num(E_boss["cocoon_s"]));
			emit("cocoon");
		} else if (phase == 1) {
			phase = 2;
			phase_start = time;
			has_timer = true;
			timer_start = time;
			damage = 0;
			emit_id("props", boss.id).values = dict({ { "HITPOINTS", stage_hp() } });
			begin_motion(boss.pos[0], flight_height(2), 2.2, "rise_high");
			emit("phase");
			next_slam = time + 7;
		} else {
			begin_death();
		}
	}

	void begin_flight() {
		phase = 1;
		phase_start = time;
		has_timer = true;
		timer_start = time;
		damage = 0;
		emit_id("props", boss.id).values = dict({ { "INVULNERABLE", false }, { "HITPOINTS", stage_hp() }, { "POSE", (int64_t)1 } });
		double duration = pmax(.4, std::fabs(flight_height(1) - boss.pos[1]) / 91.552734375);
		begin_motion(boss.pos[0], flight_height(1), duration, "rise_low");
		next_bug = time + .99;
		next_fire = time + 2.0;
		next_turn = time + duration;
		emit("phase");
	}

	void move_boss(double dt) {
		if (!motion) {
			return;
		}
		Motion m = *motion;
		double u = pmin(1, (time - m.start) / m.duration);
		if (m.has_points) {
			double elapsed = time - m.start;
			double last[2] = { m.origin[0], m.origin[1] };
			double at = 0.;
			for (const Point &pt : m.points) {
				if (elapsed <= pt.until) {
					double f = pmin(1, pmax(0, (elapsed - at) / (pt.until - at)));
					for (int j = 0; j < 2; j++) {
						boss.pos[j] = last[j] + (pt.pos[j] - last[j]) * f;
					}
					break;
				}
				last[0] = pt.pos[0];
				last[1] = pt.pos[1];
				at = pt.until;
			}
		} else {
			for (int i = 0; i < 2; i++) {
				boss.pos[i] = m.origin[i] + (m.destination[i] - m.origin[i]) * u;
			}
			boss.pos[1] -= m.arc * 4 * u * (1 - u);
		}
		if (u < 1 - 1e-8) {
			return;
		}
		boss.pos[0] = m.destination[0];
		boss.pos[1] = m.destination[1];
		motion.reset();
		const std::string &mode = m.mode;
		if (m.has_points) {
			emit_id("motion_path_end", boss.id);
		}
		if (mode == "jump") {
			action = "idle";
			set_pose(boss, 4);
			sound(boss.id, "gmland");
		} else if (mode == "rise_low" || mode == "rise_high" || mode == "slam_up") {
			action = "flying";
			next_turn = time;
			set_pose(boss, 1);
		} else if (mode == "slam_down") {
			sound(boss.id, "gmland");
			Ev &e = emit("shake");
			e.magnitude = 3;
			e.shake_duration = 300;
			emit("slam_land");
			begin_motion(boss.pos[0], flight_height(2), 2.4, "slam_up");
		} else if (mode == "death_seek") {
			action = "death_burst";
			until = time + .594;
			anim(boss.id, 4, .594);
			emit("death_burst");
		} else if (mode == "death_fall") {
			finish_death();
		}
	}

	void air_step(double dt) {
		if (time >= next_fire) {
			anim(boss.id, 2, 1.188);
			FEv e;
			e.kind = "fire";
			e.air = true;
			schedule(.792, e);
			next_fire = time + num(E_boss["air_attack_s"]);
		}
		if (time >= next_bug) {
			if ((double)count_bugs() < num(E_npc["bug_cap"])) {
				anim(boss.id, 3, 1.188);
				FEv e;
				e.kind = "bugs";
				e.air = true;
				schedule(.990, e);
			}
			next_bug = time + num(E_boss["air_attack_s"]);
		}
		if (action != "flying") {
			return;
		}
		if (time >= next_turn) {
			auto p = target(boss);
			int64_t sign = p && (*p)[0] > boss.cx() ? 1 : -1;
			direction = -direction;
			double duration = num(E_boss["flight_leg_s"]) * rng.uniform(.75, 1.15);
			if (direction == sign) {
				duration *= 1.15;
			}
			next_turn = time + duration;
			face(boss, (double)direction);
		}
		double speed = num(E_boss[phase == 1 ? "low_speed_px_s" : "high_speed_px_s"]);
		boss.pos[0] += (double)direction * speed * dt;
		double lo = num(pack->scene["left"]), hi = num(pack->scene["right"]) - 320;
		if (boss.pos[0] < lo || boss.pos[0] > hi) {
			boss.pos[0] = pmax(lo, pmin(hi, boss.pos[0]));
			next_turn = time;
		}
		if (phase == 2 && time >= next_slam) {
			slam_pillar = choose_pillar();
			Array pillar = ((Array)pack->scene["pillars"])[slam_pillar];
			begin_motion(num(pillar[0]) - 64, num(pillar[1]) - 320, 1.45, "slam_down");
			next_slam = time + num(E_boss["slam_period_s"]);
			emit("slam_begin");
		}
	}

	void begin_death() {
		pending.clear();
		state = "dying";
		emit_id("props", boss.id).values = dict({ { "INVULNERABLE", true }, { "DAMAGE", (int64_t)0 }, { "HITBOXDAMAGE", (int64_t)0 } });
		for (int64_t oid : std::vector<int64_t>(actors.order)) {
			A *a = actors.find(oid);
			if (a != nullptr && a->kind != "platform") {
				remove(oid);
			}
		}
		emit("death_begin");
		if (kind == "mid") {
			emit_id("boss_destroy", boss.id).reason = "INTERNAL";
			has_death_at = true;
			death_at = time + .924;
			action = "mid_death";
		} else {
			int64_t index = choose_pillar();
			Array pillar = ((Array)pack->scene["pillars"])[index];
			death_landing[0] = num(pillar[0]) - 64;
			death_landing[1] = num(pillar[1]) - 320;
			begin_motion(num(pillar[0]) - 64, num(pillar[1]) - 416, 1.2, "death_seek");
		}
	}

	// USER-REQUESTED 2026-11-12 ("the completion screen should come right
	// after the boss dies"). MEASURED (the 5 live Elite Fire Forest kills,
	// eff_captures 10-20/10-21): STAT_DEED and the boss chest reach the client
	// 1-74 ms before the boss's removal (BLOCKED, with its corpse and the
	// shake 16), and the gate (forest.vgate288) goes in that same tick. The
	// reference waits 0.858 s more; the game's run wins (victory: the gate,
	// the portal, the room won) in the tick the boss is removed.
	void finish_death() {
		emit_id("boss_destroy", boss.id).reason = "BLOCKED";
		create("corpse", "forest.bosscorpse", death_landing[0], death_landing[1], 0., 0., INF, [](A &a) { a.owner = 0; });
		has_death_at = true;
		death_at = time + (pack->live_hp ? 0. : .858);
		action = "death_wait";
	}

	void dispatch(const FEv &e) {
		if (e.kind == "mid_emit") {
			mid_emit(e);
		} else if (e.kind == "bugs") {
			bugs(e.air);
		} else if (e.kind == "lob") {
			anim(boss.id, e.slot, .660);
			FEv f;
			f.kind = "fire";
			f.air = false;
			f.slot = e.slot;
			schedule(.132, f);
		} else if (e.kind == "fire") {
			fire(e.air, e.slot);
		} else if (e.kind == "jump") {
			boss_pillar = e.index;
			Array pillar = ((Array)pack->scene["pillars"])[boss_pillar];
			begin_motion(num(pillar[0]) - 64, num(pillar[1]) - 320, num(E_boss["jump_s"]), "jump", 192);
			sound(boss.id, "gmjump");
			emit("jump");
		}
	}

	void impact(int64_t id) {
		A *found = actors.find(id);
		if (found == nullptr) {
			return;
		}
		A a = *found;
		double c[2] = { a.cx(), a.cy() };
		remove(id, "BLOCKED");
		if (a.kind == "seed") {
			create("fx", "forest.gmseedx", c[0] - 32, c[1] - 32, 0., 0., .25);
			double base = rng.random() * TAU;
			double speed = num(E_projectile["part_speed_px_s"]);
			// (ff_run, the normal Fire Forest: 4 parts, MEASURED; its entities'
			// projectile.part_count. The Elite's 5 when absent.)
			int64_t parts = E_projectile.has("part_count") ? py::to_int(E_projectile["part_count"]) : 5;
			for (int64_t i = 0; i < parts; i++) {
				double angle = base + (double)i * TAU / (double)parts;
				create("part", "forest.gmseedpart", c[0] - 10, c[1] - 10, std::cos(angle) * speed, std::sin(angle) * speed, num(E_projectile["part_life_s"]));
			}
			emit("seed_split");
		} else if (a.kind == "groundseed") {
			int64_t last = 0;
			double speed = num(E_projectile["ground_fire_speed_px_s"]);
			for (int64_t sign : { (int64_t)-1, (int64_t)1 }) {
				A &f = create("flame", "forest.lpflame", c[0] - 16, c[1] - 32, (double)sign * speed, -60, num(E_projectile["ground_fire_life_s"]),
						[](A &a) { a.gravity = 350.; });
				face(f, (double)sign);
				last = f.id;
			}
			sound(last, "lpseedsplit");
			emit("ground_split");
		} else if (a.kind == "fireball" || a.kind == "firebomb") {
			A &fx = create("fx", "forest.firebombx", c[0] - 48, c[1] - 48, 0., 0., num(E_projectile["explosion_s"]));
			sound(fx.id, "firex");
			emit("fire_explosion");
		}
	}

	// ForestController.ground (the base, under the measured one)
	void base_ground(A &a, double dt) {
		double x = a.pos[0], y = a.pos[1], w = a.size[0], h = a.size[1], vx = a.vel[0], vy = a.vel[1];
		double nx = x + vx * dt;
		if (a.has_riding) {
			A *support = actors.find(a.riding);
			if (support != nullptr && x + w > support->pos[0] && x < support->pos[0] + support->size[0]) {
				y += support->pos[1] - support->previous_y;
			} else {
				a.has_riding = false;
			}
		}
		for (const Box &s : pack->solids) {
			if (y + h > s.y + .01 && y < s.y + s.h - .01) {
				if (vx > 0 && x + w <= s.x + .01 && nx + w > s.x) {
					nx = s.x - w;
				}
				if (vx < 0 && x >= s.x + s.w - .01 && nx < s.x + s.w) {
					nx = s.x + s.w;
				}
			}
		}
		vy += a.gravity * dt;
		double ny = y + vy * dt;
		bool was_grounded = a.grounded;
		a.grounded = false;
		if (vy >= 0) {
			bool any_floor = false;
			double floor = 0;
			for (const Box &s : pack->solids) {
				if (nx + w > s.x + .01 && nx < s.x + s.w - .01 && y + h <= s.y + .1 && ny + h >= s.y) {
					floor = any_floor ? pmin(floor, s.y) : s.y;
					any_floor = true;
				}
			}
			bool any_platform = false;
			std::pair<double, int64_t> best;
			for (const PlatformBox &b : platform_boxes) {
				if (nx + w > b.x + .01 && nx < b.x + b.w - .01 && y + h <= b.old + .5 && ny + h >= b.y) {
					std::pair<double, int64_t> c{ b.y, b.oid };
					if (!any_platform || c < best) {
						best = c;
					}
					any_platform = true;
				}
			}
			if (any_platform && (!any_floor || best.first <= floor)) {
				floor = best.first;
				any_floor = true;
				a.has_riding = true;
				a.riding = best.second;
			}
			if (any_floor) {
				ny = floor - h;
				vy = 0.;
				a.grounded = true;
			}
		} else {
			bool any = false;
			double ceil = 0;
			for (const Box &s : pack->solids) {
				if (nx + w > s.x + .01 && nx < s.x + s.w - .01 && y >= s.y + s.h - .1 && ny <= s.y + s.h) {
					ceil = any ? pmax(ceil, s.y + s.h) : s.y + s.h;
					any = true;
				}
			}
			if (any) {
				ny = ceil;
				vy = 0.;
			}
		}
		a.pos[0] = nx;
		a.pos[1] = ny;
		a.vel[1] = vy;
		resolve_embedded(a);
		if (a.kind == "frog" && a.grounded && !was_grounded) {
			a.next_jump = time + num(E_npc["frog_rest_s"]);
			set_pose(a, 1);
		}
	}

	void resolve_embedded(A &a) {
		double x = a.pos[0], y = a.pos[1], w = a.size[0], h = a.size[1];
		auto overlaps = [&](double px, double py_, const Box &s) {
			return px + w > s.x + .05 && px < s.x + s.w - .05 && py_ + h > s.y + .05 && py_ < s.y + s.h - .05;
		};
		bool contact = false;
		for (const Box &s : pack->solids) {
			contact = contact || overlaps(a.pos[0], a.pos[1], s);
		}
		if (!contact) {
			return;
		}
		std::vector<std::array<double, 2>> candidates;
		for (const Box &s : pack->solids) {
			if (x + w > s.x && x < s.x + s.w) {
				candidates.push_back({ x, s.y - h });
				candidates.push_back({ x, s.y + s.h });
			}
			if (y + h > s.y && y < s.y + s.h) {
				candidates.push_back({ s.x - w, y });
				candidates.push_back({ s.x + s.w, y });
			}
		}
		double left = num(pack->scene["left"]), right = num(pack->scene["right"]);
		bool any = false;
		std::array<double, 2> best{};
		double best_d = 0;
		for (auto &p : candidates) {
			if (!(left <= p[0] && p[0] <= right - w)) {
				continue;
			}
			bool blocked = false;
			for (const Box &s : pack->solids) {
				blocked = blocked || overlaps(p[0], p[1], s);
			}
			if (blocked) {
				continue;
			}
			double d = dist(p[0], p[1], x, y);
			if (!any || d < best_d) {
				any = true;
				best_d = d;
				best = p;
			}
		}
		if (!any) {
			return;
		}
		a.pos[0] = best[0];
		a.pos[1] = best[1];
		if (best[1] != y) {
			a.vel[1] = 0;
			a.grounded = best[1] < y;
		}
		if (best[0] != x) {
			a.vel[0] = 0;
		}
		emit_id("terrain_recovery", a.id);
	}

	// MeasuredForestController.ground
	void ground(A &a, double dt) {
		if (a.kind == "flame") {
			while (time + 1e-9 >= a.flame_next) {
				double gravity = a.gravity;
				a.vel[1] = pmin(160000. / 256, a.vel[1] + gravity * .05);
				a.gravity = 0.;
				base_ground(a, .05);
				a.gravity = gravity;
				set_pose(a, a.grounded ? 5 : a.vel[1] < 0 ? 3 : 1);
				a.flame_next += .05;
			}
			return;
		}
		if (a.kind == "frog") {
			a.gravity = 340000. / 256;
			if (a.grounded && a.vel[1] < 0) {
				double speed = 135000. / 256;
				int64_t dir = a.vel[0] >= 0 ? 1 : -1;
				double x = a.pos[0], y = a.pos[1], w = a.size[0], h = a.size[1], feet = y + h;
				double ahead = dir > 0 ? x + w + 64 : x - 64;
				for (const Box &s : pack->solids) {
					if (s.x <= ahead && ahead <= s.x + s.w && 0 < feet - s.y && feet - s.y <= 200) {
						speed = pmax(speed, std::sqrt(2 * a.gravity * (feet - s.y + 12)));
					}
				}
				a.vel[1] = -pmin(200000. / 256, speed);
				a.has_launched = true;
				a.launched = false;
			}
			if (a.vel[0] && !(a.has_launched ? a.launched : true)) {
				a.vel[0] = (a.vel[0] > 0 ? 58000. : -59000.) / 256;
			}
			if (a.grounded) {
				a.has_launched = true;
				a.launched = false;
			}
		}
		base_ground(a, dt);
	}

	void actors_step(double dt) {
		for (int64_t oid : std::vector<int64_t>(actors.order)) {
			A *a = actors.find(oid);
			if (a == nullptr) {
				continue;
			}
			std::string k = a->kind;
			if (time >= a->expiry) {
				if (k == "seed") {
					impact(oid);
				} else {
					remove(oid, "LIFETIME");
				}
				continue;
			}
			if (k == "frog" || k == "bug") {
				double speed = num(E_npc["speed_px_s"]);
				auto p = target(*a, num(E_npc["acquire_px"]));
				if (a->grounded) {
					a->vel[0] = 0;
					if (p) {
						int64_t sign = (*p)[0] > a->cx() ? 1 : -1;
						face(*a, (double)sign);
						if (k == "frog" && time >= a->next_jump) {
							a->vel[0] = (double)sign * speed;
							a->vel[1] = -num(E_npc["frog_jump_px_s"]);
							set_pose(*a, 3);
							sound(a->id, "jumperjump");
						} else if (k == "bug") {
							a->vel[0] = (double)sign * speed;
						}
					} else if (k == "bug") {
						a->vel[0] = (double)a->patrol_sign * speed;
						face(*a, (double)a->patrol_sign);
					}
				} else if (k == "bug" || !p) {
					a->vel[0] = 0;
				}
				double old_x = a->pos[0], intended = a->vel[0];
				ground(*a, dt);
				if (k == "bug" && a->grounded && !p && std::fabs(intended) > 0 && std::fabs(a->pos[0] - old_x) < std::fabs(intended * dt) * .1) {
					a->patrol_sign *= -1;
				}
			} else if (k == "flame") {
				ground(*a, dt);
			} else if (k == "tail") {
				A *owner = actors.find(a->follow);
				if (owner == nullptr) {
					remove(oid);
					continue;
				}
				double target_c[2] = { owner->cx(), owner->cy() }, c[2] = { a->cx(), a->cy() };
				double d = dist(c[0], c[1], target_c[0], target_c[1]);
				if (d > 20) {
					for (int i = 0; i < 2; i++) {
						a->pos[i] = a->pos[i] + (target_c[i] - c[i]) * (d - 20) / d;
					}
				}
			} else if (k == "seed" || k == "groundseed" || k == "part" || k == "fireball" || k == "firebomb") {
				a->vel[1] += a->gravity * dt;
				if (a->has_max_fall) {
					a->vel[1] = pmin(a->max_fall, a->vel[1]);
				}
				double end[2] = { a->pos[0] + a->vel[0] * dt, a->pos[1] + a->vel[1] * dt };
				bool any = false;
				double u = 0;
				for (const Box &box : tick_boxes) {
					auto hit = swept_box(a->pos, end, a->size, box);
					if (hit) {
						u = any ? pmin(u, *hit) : *hit;
						any = true;
					}
				}
				if (any) {
					for (int i = 0; i < 2; i++) {
						a->pos[i] = a->pos[i] + (end[i] - a->pos[i]) * pmax(0, u - .001);
					}
					impact(oid);
				} else {
					a->pos[0] = end[0];
					a->pos[1] = end[1];
				}
			}
			a = actors.find(oid);
			if (a != nullptr && a->pos[1] > num(pack->scene["floor"]) + 512) {
				remove(oid, "LIFETIME");
			}
		}
	}

	void tick(double dt) {
		time += dt;
		platforms_step();
		if (kind == "mid") {
			tick_boxes = pack->solids;
		}
		if (state == "dormant" && target(boss, num(E_boss["acquire_px"]))) {
			activate();
		}
		move_boss(dt);
		if (state == "fighting") {
			if (kind == "mid") {
				if (ready()) {
					begin_death();
				} else if (time >= next_attack) {
					mid_attack();
				}
			} else if (action == "cocoon") {
				if (time >= until) {
					begin_flight();
				}
			} else if (ready() && action != "jump" && action != "slam_down" && action != "slam_up") {
				phase_transition();
			} else if (phase == 0) {
				if (time >= next_attack && !motion) {
					ground_attack();
				}
			} else {
				air_step(dt);
			}
		}
		if (state == "dying") {
			if (action == "death_burst" && time >= until) {
				begin_motion(death_landing[0], death_landing[1], .55, "death_fall");
			}
			if (has_death_at && time >= death_at) {
				state = "done";
				emit("victory");
			}
		}
		std::vector<FEv> ready_events, later;
		for (auto &e : pending) {
			(e.at <= time + 1e-9 ? ready_events : later).push_back(e);
		}
		pending = later;
		std::stable_sort(ready_events.begin(), ready_events.end(), [](const FEv &a, const FEv &b) { return a.at < b.at; });
		for (auto &e : ready_events) {
			if (state == "fighting" && action != "cocoon") {
				dispatch(e);
			}
		}
		actors_step(dt);
		if (time >= next_wire) {
			next_wire = time + .05;
			bool dying = state == "dying" || state == "done";
			if ((!dying || action == "death_seek" || action == "death_fall") && !(motion && motion->has_points)) {
				Ev &e = emit_id("move", boss.id);
				e.pos[0] = boss.pos[0];
				e.pos[1] = boss.pos[1];
			}
			for (int64_t oid : actors.order) {
				const A &a = *actors.find(oid);
				if (a.kind != "fx" && a.kind != "corpse" && a.kind != "platform") {
					Ev &e = emit_id("move", a.id);
					e.pos[0] = a.pos[0];
					e.pos[1] = a.pos[1];
				}
			}
		}
	}

	// The boss's hits do nothing once a stage's required damage is dealt (the
	// stage waits for its minimum time, ready()), while it is cocooned or dying,
	// and outside dormant/fighting; a dormant hit starts the stage timer. The
	// rule and what a refusal does: fullrun_boss_guard.h.
	BossGuard guard;
	void sync_boss_guard() {
		bool active = pack->live_hp && state != "waiting" && state != "done";
		guard.sync(active, (state == "dormant" || state == "fighting") && action != "cocoon" && action.rfind("death_", 0) != 0,
				active && BossGuard::spent(num(damage), num(E_boss["required_damage"])));
	}

	std::vector<Ev> step(double dt) {
		if (state == "waiting") {
			return drain();
		}
		while (dt > 1e-9) {
			double chunk = pmin(dt, 1.0 / 120);
			tick(chunk);
			dt -= chunk;
		}
		sync_boss_guard();
		return drain();
	}

	Dictionary status() {
		Dictionary out;
		out["refusing"] = guard.list({ boss.id });
		out["state"] = py::str(state);
		out["phase"] = phase;
		out["action"] = py::str(action);
		out["time"] = time;
		out["damage"] = damage;
		out["timer_start"] = has_timer ? Variant(timer_start) : Variant();
		Dictionary b;
		b["id"] = boss.id;
		b["vid"] = boss.vid;
		Array pos, size;
		pos.push_back(boss.pos[0]);
		pos.push_back(boss.pos[1]);
		size.push_back(boss.size[0]);
		size.push_back(boss.size[1]);
		b["pos"] = pos;
		b["size"] = size;
		b["facing"] = boss.facing;
		b["pose"] = boss.pose;
		out["boss"] = b;
		out["bugs"] = count_bugs();
		out["actors"] = (int64_t)actors.size();
		out["kills"] = kills;
		out["boss_pillar"] = boss_pillar;
		out["capture_policy"] = "MEASURED muzzle/vector/flame families; FIT frog jumps/terrain; SIM frog acquisition, boss phases/target age/fireball gravity; no recovered Lua";
		return out;
	}
};

// ForestLiveSession, with the drop policy's _action
class Session : public Runtime {
public:
	Transport *server;
	Bridge *bridge;
	std::shared_ptr<Layouts> layouts;
	std::unique_ptr<FPack> pack;
	std::unique_ptr<Controller> controller;
	std::string kind;
	int64_t seed;
	int64_t worldid = 1;
	DeltaBatch batch;
	std::unique_ptr<SupplyDrops> supplies;
	std::string drop_class;
	std::string phase = "waiting";
	double room_time = 0.;
	bool bootstrapped = false;
	std::set<int64_t> retired, created;
	int64_t native_damage = 0, native_destroy = 0, frames = 0;
	double max_tick_ms = 0., max_tick_cpu_ms = 0.;
	double wire_ms = 0.;
	int64_t sent_ms = 0;
	double frame_start = 0., event_time = 0.;
	std::string error;

	Session(Transport *p_server, Bridge *p_bridge, std::unique_ptr<FPack> p_pack, int64_t p_seed, int64_t next_id) :
			server(p_server), bridge(p_bridge), layouts(p_server->layouts), pack(std::move(p_pack)), seed(p_seed), batch(p_server->layouts, 1) {
		kind = pack->kind;
		controller = std::make_unique<Controller>(pack.get(), seed);
		controller->next_id = std::max(controller->next_id, next_id);
		supplies = std::make_unique<SupplyDrops>(server, &error, "forest_" + kind, SupplyDrops::os_random());
		supplies->rates_hook = [this]() {
			static const std::map<std::string, double> chance = { { "regular", .2448 }, { "bug", .1676 }, { "frog", .0114 }, { "large", .6132 }, { "hive", 1. } };
			std::vector<std::pair<int64_t, double>> mix = { { 18, .2881 }, { 21, .3254 }, { 49, .2678 }, { 96, .0678 }, { 50, .0508 } };
			return std::make_pair(chance.at(drop_class.empty() ? "bug" : drop_class), mix);
		};
	}

	DeltaBatch *delta_batch() override { return &batch; }
	void set_bridge(Bridge *p_bridge) override { bridge = p_bridge; }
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
			// visit(value): ints inside lists (spawner_ids, solid_ids ...)
			std::function<void(const Variant &)> visit = [&](const Variant &value) {
				if (value.get_type() == Variant::ARRAY) {
					Array a = value;
					for (int64_t j = 0; j < a.size(); j++) {
						if (a[j].get_type() == Variant::INT) {
							add((int64_t)a[j]);
						}
						visit(a[j]);
					}
				} else if (value.get_type() == Variant::DICTIONARY) {
					Dictionary d = value;
					Array dk = d.keys();
					for (int64_t j = 0; j < dk.size(); j++) {
						String key = py::to_str(dk[j]);
						if (key.is_valid_int() && dk[j].get_type() != Variant::FLOAT) {
							add(py::to_int(dk[j]));
						}
						Variant child = d[dk[j]];
						if ((key.ends_with("_id") || key == "objid" || key == "id") && child.get_type() == Variant::INT) {
							add((int64_t)child);
						}
						visit(child);
					}
				}
			};
			if (keys[i] != Variant("inventory")) {
				visit(v);
			}
		}
		const Controller &c = *controller;
		add(c.boss.id);
		for (int64_t oid : c.actors.order) {
			add(oid);
		}
		for (int64_t oid : c.retired) {
			add(oid);
		}
	}

	int64_t offset() const { return std::max((int64_t)0, py::round((event_time - frame_start) * 1000)); }

	void action(const Ev &e) {
		event_time = e.at;
		const std::string &k = e.kind;
		int64_t off = offset();
		if (k == "props") {
			batch.props(e.id, e.values, off);
		} else if (k == "anim") {
			batch.animprops(e.id, e.anim, py::round(e.duration * 1000), false, off);
		} else if (k == "sound") {
			batch.sound(e.id, e.name, off);
		} else if (k == "shake") {
			batch.shake(e.magnitude, e.shake_duration, off);
		} else if (k == "move") {
			batch.move_to(e.id, py::round(e.pos[0] * 256), py::round(e.pos[1] * 256), (int64_t)50, off);
		} else if (k == "motion_path") {
			Array points;
			for (const Point &p : e.points) {
				points.push_back(dict({ { "xmp_", py::round(p.pos[0] * 256) }, { "ymp_", py::round(p.pos[1] * 256) }, { "dt_", p.dt_ms } }));
			}
			batch.modify(e.id, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", dict({ { "waypoint_", dict({ { "points_", points }, { "loop_", false } }) } }), off);
		} else if (k == "motion_path_end") {
			batch.modify(e.id, "MOVE", Variant(), Variant(), Variant(), String(), Variant(), off);
		} else if (k == "create") {
			const A &a = e.actor;
			Dictionary p = pack->props(a.vid);
			Array pk = a.properties.keys();
			for (int64_t i = 0; i < pk.size(); i++) {
				p[pk[i]] = a.properties[pk[i]];
			}
			p["xmp"] = py::round(a.pos[0] * 256);
			p["ymp"] = py::round(a.pos[1] * 256);
			p["facing"] = a.facing;
			p["pose"] = a.pose;
			if (a.hp.get_type() != Variant::NIL) {
				p["hitpoints"] = a.hp;
			}
			static const std::set<std::string> timed = { "fx", "seed", "groundseed", "part", "flame", "fireball", "firebomb", "tail" };
			if (timed.count(a.kind)) {
				p["lifetime"] = std::isfinite(a.expiry) ? Variant(std::max((int64_t)1, py::round((a.expiry - a.born) * 1000))) : Variant((int64_t)-1);
			}
			created.insert(a.id);
			std::string err;
			Dictionary wire = gen::normalize(*layouts, "Properties", py::deepcopy(p), &err);
			if (!err.empty() && error.empty()) {
				error = err;
			}
			batch.create(a.id, wire, a.owner, off);
		} else if (k == "platform_accelerate") {
			batch.props(e.id, dict({ { "Z", (int64_t)55 }, { "BLOCKTYPE", (int64_t)4 } }), off);
			batch.modify(e.id, "MOVE", Variant(), Variant(), Variant(), "Properties_Move",
					dict({ { "vel_", dict({ { "yvel_", (int64_t)-10000 }, { "yaccel_", (int64_t)-20 }, { "minyvel_", -py::round(e.speed * 65536 / 1000) } }) } }), off);
		} else if (k == "remove") {
			const A &a = e.actor;
			if (retired.count(a.id)) {
				return;
			}
			retired.insert(a.id);
			if ((a.kind == "frog" || a.kind == "bug") && e.reason == "HITPOINTS") {
				std::string saved = drop_class;
				drop_class = a.kind;
				supplies->killed((a.pos[0] + a.size[0] / 2) * 256, (a.pos[1] + a.size[1]) * 256);
				drop_class = saved;
			}
			batch.destroy(a.id, worldid, e.reason, off);
		} else if (k == "boss_destroy") {
			bool dying = !retired.count(e.id);
			if (dying) {
				batch.world_sound(kind == "mid" ? "forest.goblinmasterdeath" : "forest.goblinmotherdeath", off);
				batch.destroy(e.id, worldid, e.reason, off);
				retired.insert(e.id);
				// the drop policy: one recorded bundle at the boss's feet
				static const std::vector<std::vector<int64_t>> mid_bundles = { { 21 }, { 49 }, { 50 }, { 21 }, { 49 }, { 18 }, { 21 }, { 18 } };
				static const std::vector<std::vector<int64_t>> boss_bundles = { { 18, 49, 50, 49, 49, 49 }, { 96, 49, 49, 49, 49, 49 },
					{ 21, 49, 50, 49, 50, 50 }, { 21, 49, 49, 50, 96 }, { 21, 49, 49, 49, 96, 49 } };
				const auto &bundles = kind == "mid" ? mid_bundles : boss_bundles;
				const auto &bundle = bundles[(size_t)supplies->rng.choice_index((int64_t)bundles.size())];
				const A &b = controller->boss;
				Array items;
				for (int64_t item : bundle) {
					items.push_back(dict({ { "type_", item } }));
				}
				supplies->pending.push_back(dict({ { "props_", dict({ { "xmp_", py::round((b.pos[0] + b.size[0] / 2) * 256) }, { "ymp_", py::round((b.pos[1] + b.size[1]) * 256) } }) },
						{ "itemprops_", items } }));
			}
		} else if (k == "victory") {
			phase = "done";
			batch.world_sound("forest.gatepowerdown", off);
			batch.destroy(py::to_int(pack->scene["gate_id"]), worldid, "INTERNAL", off);
			batch.props(py::to_int(pack->scene["portal_id"]), dict({ { "INTERACT", (int64_t)255 } }), off);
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
		String k = py::to_str(e.get("kind", Variant()));
		std::vector<Ev> actions;
		if (k == "damage") {
			Variant v = e.get("value", Variant());
			int64_t value = py::truthy(v) ? py::to_int(v) : 0;
			if (value <= 0) {
				return;
			}
			native_damage += 1;
			actions = controller->add_damage(value, oid);
		} else if (k == "destroy") {
			native_destroy += 1;
			Variant r = e.get("reason", Variant());
			actions = controller->native_destroy(oid, py::truthy(r) ? py::to_int(r) : 0);
		}
		for (const Ev &ev : actions) {
			action(ev);
		}
	}

	void step(double dt) override {
		auto began = std::chrono::steady_clock::now();
		frame_start = controller->time;
		event_time = frame_start;
		controller->players.clear();
		for (int64_t key : bridge->players.order) {
			const PlayerState &p = *bridge->players.find(key);
			if (p.alive) {
				controller->players.push_back({ { p.worldid, p.objid }, { (double)p.cx() / 256, (double)p.cy() / 256 } });
			}
		}
		if (!bootstrapped && !controller->players.empty()) {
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
		for (const Ev &e : controller->step(dt)) {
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
		max_tick_cpu_ms = pmax(max_tick_cpu_ms, took);
	}

	Dictionary status() override {
		Dictionary out;
		out["map"] = py::str("forest_" + kind);
		out["phase"] = py::str(phase);
		out["seed"] = seed;
		out["time"] = room_time;
		out["controller"] = controller->status();
		out["refusing"] = ((Dictionary)out["controller"]).get("refusing", Array()); // (full_run.gd reads it here)
		out["frames"] = frames;
		out["native_damage"] = native_damage;
		out["native_destroy"] = native_destroy;
		out["max_tick_ms"] = max_tick_ms;
		out["max_tick_cpu_ms"] = max_tick_cpu_ms;
		return out;
	}
};

} // namespace

std::unique_ptr<Runtime> encounter(Transport *server, RoomInstance *instance, Bridge *bridge, Pack *level_pack, std::string *error) {
	const std::string &role = instance->role;
	Dictionary recipe = instance->recipe;
	Archive &archive = *level_pack->archive;
	auto pack = std::make_unique<FPack>();
	pack->kind = role;
	std::string root = "maps/eff_run/encounters/" + role + "/";
	pack->entities = py::deepcopy(archive.json(root + "entities.json"));
	pack->dynamic_templates = py::deepcopy(archive.json(root + "dynamic-templates.json"));
	Dictionary objects = recipe["objects"];
	Array ids = objects.keys();
	int64_t top = 0;
	for (int64_t i = 0; i < ids.size(); i++) {
		Dictionary p = objects[ids[i]];
		pack->templates[String::num_int64(py::to_int(ids[i]))] = py::deepcopy(p);
		top = std::max(top, py::to_int(ids[i]));
		if (py::eq(pget(p, "terraintype", Variant()), (int64_t)1) && num(pget(p, "wmp")) > 0 && num(pget(p, "hmp")) > 0) {
			pack->solids.push_back(rect(p));
		}
	}
	Dictionary scene = py::deepcopy(((Dictionary)recipe["metadata"])["encounter_scene"]);
	String expected = role == "mid" ? "forest.egoblinmaster" : "forest.goblinmother";
	std::vector<int64_t> bosses, gates;
	for (int64_t i = 0; i < ids.size(); i++) {
		Dictionary p = objects[ids[i]];
		if (pget(p, "vid", Variant()) == Variant(expected)) {
			bosses.push_back(py::to_int(ids[i]));
		}
		if (pget(p, "vid", Variant()) == Variant("forest.vgate288")) {
			gates.push_back(py::to_int(ids[i]));
		}
	}
	if (bosses.size() != 1 || gates.size() != 1) {
		*error = "EFF encounter actual boss/gate identity ambiguous";
		return nullptr;
	}
	scene["boss_id"] = bosses[0];
	scene["gate_id"] = gates[0];
	scene["portal_id"] = ((Dictionary)recipe["links"]).keys()[0];
	scene["spawn_id"] = ((Dictionary)recipe["metadata"])["spawn_marker_id"];
	pack->scene = scene;
	pack->live_hp = level_pack->game;
	return std::make_unique<Session>(server, bridge, std::move(pack), instance->seed, top + 1000);
}

bool finished(Runtime *runtime) {
	Session *session = static_cast<Session *>(runtime);
	return session->phase == "done" && session->controller->state == "done";
}

} // namespace forest
} // namespace fullrun
