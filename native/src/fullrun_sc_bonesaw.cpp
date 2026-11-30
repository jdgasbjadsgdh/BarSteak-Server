// The Star Cathedral's Bonesaw in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// localserver/maps/sc_bonesaw controller.py BonesawController and session.py
// BonesawLiveSession's wire adapter, bound to the run's room as
// sc_run/encounters.py binds it. game_settings.balance('sc_bonesaw') is all
// ones in the worker (no settings file), so the custom attack-rate schedule
// (_schedule_attack) never runs.

#include "fullrun_sc_encounters.h"

#include "fullrun_gen.h"
#include "fullrun_py_random.h"

#include <godot_cpp/classes/time.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace godot;

namespace fullrun {
namespace sc {

namespace {

constexpr double INF = std::numeric_limits<double>::infinity();
constexpr double PI = 3.141592653589793;
using gen::num;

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
double radians(double d) { return d * (PI / 180.0); }
double degrees(double r) { return r * (180.0 / PI); }

// controller.ray_box
std::optional<double> ray_box(const double origin[2], const double direction[2], const std::array<double, 4> &rect) {
	double lo = 0., hi = INF;
	for (int k = 0; k < 2; k++) {
		double p = origin[k], d = direction[k], a = rect[k], size = rect[k + 2];
		if (std::fabs(d) < 1e-10) {
			if (p < a || p > a + size) {
				return std::nullopt;
			}
		} else {
			double n = (a - p) / d, f = (a + size - p) / d;
			lo = std::max(lo, std::min(n, f));
			hi = std::min(hi, std::max(n, f));
			if (hi < lo) {
				return std::nullopt;
			}
		}
	}
	return hi >= 0 ? std::optional<double>(lo) : std::nullopt;
}

struct Boss {
	int64_t id;
	double x, y;
	Variant damage = (int64_t)0;
	Variant timer_start;
	String action = "rest";
	double until = 0., move_start = 0., move_from = 448., move_to = -32., travel = 0.;
	bool dead = false;
	double next_saw = 0.;
	std::optional<double> saw_release;
	int64_t saws = 0;
};
struct Attack {
	String kind;
	double release, end, angle, length = 0;
	bool active = false;
	std::vector<int64_t> ids;
};
struct Turret {
	int64_t id, owner;
	double offset[2];
	double normal, angle;
	double next = 0.;
	std::optional<Attack> attack;
	Variant target;
};
struct BActor {
	int64_t id;
	String vid, kind = "effect";
	double pos[2];
	int64_t owner;
	double born, until = INF;
	int64_t direction = 0;
	String edge;
	double velocity[2] = { 0, 0 };
};

class Controller {
public:
	Dictionary entities, scene, templates;
	std::vector<std::array<double, 4>> solids;
	PyRandom rng;
	double time = 0.;
	String state = "waiting";
	std::vector<std::pair<Variant, std::array<double, 2>>> players; // key, center
	Array events;
	OrderedMap<int64_t, BActor> actors;
	int64_t next_id = 2000;
	double next_wire = 0.;
	std::set<std::string> seen_damage;
	OrderedMap<int64_t, Boss> bosses;
	OrderedMap<int64_t, Turret> turrets;
	double saw_speed = 1.0; // game_settings.balance('sc_bonesaw')['saw_speed']

	Controller(Dictionary p_entities, Dictionary p_scene, Dictionary p_templates, std::vector<std::array<double, 4>> p_solids, int64_t seed) :
			entities(p_entities), scene(p_scene), templates(p_templates), solids(std::move(p_solids)), rng(seed) {
		Array boss_ids = scene["boss_ids"];
		for (int64_t i = 0; i < boss_ids.size(); i++) {
			int64_t oid = py::to_int(boss_ids[i]);
			Dictionary p = templates[String::num_int64(oid)];
			Boss b;
			b.id = oid;
			b.x = num(p["xmp"]) / 256;
			b.y = num(p["ymp"]) / 256;
			bosses.set(oid, b);
		}
		Array turret_ids = scene["turret_ids"];
		for (int64_t i = 0; i < turret_ids.size(); i++) {
			int64_t oid = py::to_int(turret_ids[i]);
			Dictionary p = templates[String::num_int64(oid)];
			Dictionary move = p["move"];
			Dictionary rel = move["to"];
			Turret t;
			t.id = oid;
			t.owner = py::to_int(((Dictionary)move["relativeto"])["objid"]);
			t.offset[0] = num(rel["xmp"]) / 256;
			t.offset[1] = num(rel["ymp"]) / 256;
			t.normal = num(p["facing"]);
			t.angle = num(p["facing"]);
			turrets.set(oid, t);
		}
	}

	double e(const char *group, const char *k) { return num(((Dictionary)entities[group])[k]); }
	void emit(const char *kind, Dictionary data = Dictionary()) {
		Dictionary ev = dict({ { "kind", kind }, { "at", time } });
		Array keys = data.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			ev[keys[i]] = data[keys[i]];
		}
		events.push_back(ev);
	}
	Array drain() {
		Array out = events;
		events = Array();
		return out;
	}

	void start() {
		if (state != "waiting") {
			return;
		}
		state = "fighting";
		for (int64_t id : bosses.order) {
			Boss &b = *bosses.find(id);
			b.until = time + rng.uniform(4, 6);
			b.next_saw = time + rng.uniform(.3, 2);
		}
		for (int64_t id : turrets.order) {
			turrets.find(id)->next = time + rng.uniform(.5, 4);
		}
	}

	void set_players(const std::vector<const PlayerState *> &live) {
		players.clear();
		for (auto *p : live) {
			players.push_back({ arr({ p->worldid, p->objid }), { (double)p->cx() / 256, (double)p->cy() / 256 } });
		}
	}

	Array add_damage(double value, int64_t objid, const Variant &event_id) {
		Boss *b = bosses.find(objid);
		if (b == nullptr || b->dead || b->action == "dying" || state != "fighting" || !std::isfinite(value) || value <= 0) {
			return Array();
		}
		if (event_id.get_type() != Variant::NIL) {
			std::string k = py::utf8(py::to_str(event_id)) + (event_id.get_type() == Variant::STRING ? "#s" : "#n");
			if (seen_damage.count(k)) {
				return Array();
			}
			seen_damage.insert(k);
		}
		double required = e("boss", "required_damage");
		double total = num(b->damage) + value;
		Variant req = ((Dictionary)entities["boss"])["required_damage"];
		if (b->damage.get_type() == Variant::INT && req.get_type() == Variant::INT) {
			b->damage = std::min(py::to_int(req), py::to_int(b->damage) + (int64_t)value);
		} else {
			b->damage = std::min(required, total);
		}
		if (b->timer_start.get_type() == Variant::NIL && num(b->damage) >= e("boss", "timer_damage")) {
			b->timer_start = time;
			emit("timer_started", dict({ { "id", objid }, { "damage", b->damage } }));
		}
		return drain();
	}

	std::array<double, 2> turret_center(const Turret &t) {
		Boss &b = *bosses.find(t.owner);
		return { b.x + t.offset[0] + 32, b.y + t.offset[1] + 32 };
	}

	std::optional<std::tuple<double, Variant, double>> target(const Turret &t) {
		auto origin = turret_center(t);
		std::optional<std::tuple<double, Variant, double>> best;
		for (auto &[key, c] : players) {
			double x = c[0], y = c[1];
			if (t.owner == 28 && x > bosses.find(29)->x + 256) {
				continue;
			}
			if (t.owner == 29 && x < bosses.find(28)->x) {
				continue;
			}
			double dx = x - origin[0], dy = y - origin[1];
			double distance = py::hypot(dx, dy);
			double angle = py::mod(degrees(std::atan2(dy, dx)), 360.);
			if (distance > e("turret", "range_px") || std::fabs(py::mod(angle - t.normal + 180, 360.) - 180) > e("turret", "arc_deg") / 2) {
				continue;
			}
			double direction[2] = { distance ? dx / distance : 1, distance ? dy / distance : 0 };
			double o[2] = { origin[0], origin[1] };
			bool blocked = false;
			for (int64_t id : bosses.order) {
				Boss &b = *bosses.find(id);
				if (b.dead) {
					continue;
				}
				auto hit = ray_box(o, direction, { b.x, b.y, 256, 256 });
				if (hit && *hit < distance) {
					blocked = true;
					break;
				}
			}
			if (blocked) {
				continue;
			}
			if (!best || distance < std::get<0>(*best)) {
				best = std::make_tuple(distance, key, angle);
			}
		}
		return best;
	}

	BActor &new_actor(const String &vid, double x, double y, int64_t owner, Dictionary fields = Dictionary()) {
		int64_t oid = next_id;
		next_id += 1;
		BActor a;
		a.id = oid;
		a.vid = vid;
		a.pos[0] = x;
		a.pos[1] = y;
		a.owner = owner;
		a.born = time;
		Dictionary actor = dict({ { "id", oid }, { "vid", vid }, { "pos", arr({ x, y }) }, { "owner", owner }, { "born", time }, { "kind", "effect" }, { "until", INF } });
		Array keys = fields.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			actor[keys[i]] = fields[keys[i]];
		}
		if (fields.has("direction")) {
			a.direction = py::to_int(fields["direction"]);
		}
		if (fields.has("edge")) {
			a.edge = fields["edge"];
		}
		if (fields.has("velocity")) {
			Array v = fields["velocity"];
			a.velocity[0] = num(v[0]);
			a.velocity[1] = num(v[1]);
		}
		BActor &stored = actors.set(oid, a);
		emit("create", dict({ { "actor", actor } }));
		return stored;
	}

	void remove(int64_t oid, const char *reason = "INTERNAL") {
		if (actors.pop(oid)) {
			emit("remove", dict({ { "id", oid }, { "reason", reason } }));
		}
	}

	Array native_destroy(int64_t objid, int64_t reason) {
		BActor *a = actors.find(objid);
		if (a != nullptr && a->kind == "spirit" && reason >= 3 && reason <= 6) {
			remove(objid, reason == 3 ? "SHIELD" : "BLOCKED");
		}
		return drain();
	}

	std::vector<std::array<double, 4>> boxes() {
		std::vector<std::array<double, 4>> out = solids;
		for (int64_t id : bosses.order) {
			Boss &b = *bosses.find(id);
			if (!b.dead) {
				out.push_back({ b.x, b.y, 256, 256 });
			}
		}
		return out;
	}

	double beam_end(const Turret &t, double angle, std::array<double, 2> &origin, double direction[2]) {
		origin = turret_center(t);
		direction[0] = std::cos(radians(angle));
		direction[1] = std::sin(radians(angle));
		double o[2] = { origin[0], origin[1] };
		std::optional<double> best;
		for (auto &box : boxes()) {
			auto d = ray_box(o, direction, box);
			if (d && *d > 1e-6 && (!best || *d < *best)) {
				best = d;
			}
		}
		return best ? *best : 2400.;
	}

	void begin_laser(Turret &t) {
		std::array<double, 2> origin;
		double direction[2];
		double length = beam_end(t, t.angle, origin, direction);
		Attack attack;
		attack.kind = "laser";
		attack.release = time + e("turret", "warning_s");
		attack.end = time + e("turret", "warning_s") + e("turret", "active_s");
		attack.angle = t.angle;
		attack.length = length;
		t.attack = attack;
		int64_t limit = std::max((int64_t)33, (int64_t)length);
		for (int64_t d = 32; d < limit; d += 32) {
			BActor &a = new_actor("sc.aim", origin[0] + direction[0] * (double)d - 32, origin[1] + direction[1] * (double)d - 32, t.owner,
					dict({ { "facing", py::round(t.angle) }, { "attach", t.id }, { "relative", arr({ direction[0] * (double)d, direction[1] * (double)d }) } }));
			a.until = t.attack->end;
			a.kind = "beam";
			t.attack->ids.push_back(a.id);
			emit("anim", dict({ { "id", a.id }, { "anim", (int64_t)1 }, { "duration", .264 } }));
		}
		BActor &a = new_actor("sc.aimend", origin[0] + direction[0] * length - 32, origin[1] + direction[1] * length - 32, t.owner,
				dict({ { "facing", py::round(t.angle) }, { "attach", t.id }, { "relative", arr({ direction[0] * length, direction[1] * length }) } }));
		a.until = t.attack->end;
		a.kind = "beam";
		t.attack->ids.push_back(a.id);
		emit("sound", dict({ { "id", t.id }, { "name", "sc.cturret2" } }));
		emit("laser_warning", dict({ { "id", t.id }, { "angle", t.angle }, { "length", length }, { "target", t.target } }));
	}

	void fire_laser(Turret &t) {
		Attack &attack = *t.attack;
		attack.active = true;
		std::array<double, 2> origin;
		double direction[2];
		double length = std::min(beam_end(t, attack.angle, origin, direction), attack.length);
		int64_t limit = std::max((int64_t)33, (int64_t)length);
		for (int64_t d = 32; d < limit; d += 32) {
			BActor &a = new_actor("", origin[0] + direction[0] * (double)d - 8, origin[1] + direction[1] * (double)d - 8, t.owner,
					dict({ { "attach", t.id }, { "relative", arr({ direction[0] * (double)d, direction[1] * (double)d }) },
							{ "properties", dict({ { "wmp", (int64_t)4096 }, { "hmp", (int64_t)4096 }, { "damage", (int64_t)35 }, { "draw", false },
													{ "lifetime", py::round((attack.end - time) * 1000) } }) } }));
			a.until = attack.end;
			a.kind = "beam";
			attack.ids.push_back(a.id);
		}
		emit("laser_active", dict({ { "id", t.id }, { "duration", attack.end - time } }));
	}

	void cancel_attack(Turret &t) {
		if (t.attack) {
			for (int64_t oid : t.attack->ids) {
				remove(oid);
			}
		}
		t.attack.reset();
	}

	void begin_death(Boss &b) {
		b.action = "dying";
		b.until = time + e("boss", "death_s");
		b.saw_release.reset();
		emit("boss_dying", dict({ { "id", b.id } }));
		emit("anim", dict({ { "id", b.id }, { "anim", (int64_t)1 }, { "duration", .528 } }));
		for (int64_t id : turrets.order) {
			Turret &t = *turrets.find(id);
			if (t.owner == b.id) {
				cancel_attack(t);
				emit("retire_turret", dict({ { "id", t.id } }));
			}
		}
		for (int i = 0; i < 12; i++) {
			double x = b.x + rng.uniform(-40, 200);
			double y = b.y + rng.uniform(-40, 200);
			BActor &a = new_actor("sc.xfx", x, y, b.id);
			a.until = time + 1.2;
		}
	}

	void boss_step(Boss &b, double dt) {
		Dictionary s = entities["saw"];
		if (b.dead) {
			return;
		}
		if (b.action == "dying") {
			if (time + 1e-8 >= b.until) {
				b.dead = true;
				emit("boss_dead", dict({ { "id", b.id } }));
			}
			return;
		}
		if (b.timer_start.get_type() != Variant::NIL && num(b.damage) >= e("boss", "required_damage") && time - num(b.timer_start) + 1e-8 >= e("boss", "min_s")) {
			begin_death(b);
			return;
		}
		if (b.action == "move") {
			double f = std::min(1., (time - b.move_start) / b.travel);
			b.y = b.move_from + (b.move_to - b.move_from) * f;
			if (f >= 1) {
				b.action = "rest";
				b.until = time + rng.uniform(e("boss", "dwell_min_s"), e("boss", "dwell_max_s"));
			}
		}
		if (b.saw_release && time + 1e-8 >= *b.saw_release) {
			b.saw_release.reset();
			b.saws += 1;
			int64_t direction = b.id == 28 ? -1 : 1;
			BActor &a = new_actor("sc.saw", b.x + (direction < 0 ? 131 : 29), b.y + 115, b.id,
					dict({ { "direction", direction }, { "edge", "launch" }, { "facing", (int64_t)0 }, { "pose", (int64_t)2 } }));
			a.kind = "saw";
			int64_t aid = a.id;
			emit("sound", dict({ { "id", aid }, { "name", "sc.saw" } }));
			emit("saw_release", dict({ { "id", b.id }, { "actor_id", aid }, { "count", b.saws } }));
		}
		if (b.action == "rest") {
			double cap = num(b.damage) >= e("boss", "fast_damage") ? num(s["cap"]) : num(s["early_cap"]);
			if (time >= b.next_saw && !b.saw_release && (double)b.saws < cap && b.until - time > num(s["windup_s"])) {
				b.next_saw = time + num(s["cooldown_s"]);
				if (rng.random() < num(s["stationary_chance"])) {
					b.saw_release = time + num(s["windup_s"]);
					emit("anim", dict({ { "id", b.id }, { "anim", (int64_t)3 }, { "duration", .594 } }));
				}
			}
			if (time + 1e-8 >= b.until && !b.saw_release) {
				b.action = "move";
				b.move_start = time;
				b.move_from = b.y;
				b.move_to = b.y > 200 ? e("boss", "top_y") : e("boss", "bottom_y");
				b.travel = num(b.damage) >= e("boss", "fast_damage") ? e("boss", "fast_travel_s") : e("boss", "travel_s");
				emit("body_move", dict({ { "id", b.id }, { "x", b.x }, { "y", b.move_to }, { "duration", b.travel } }));
			}
		}
	}

	void turret_step(Turret &t, double dt) {
		Boss &b = *bosses.find(t.owner);
		if (b.dead || b.action == "dying") {
			return;
		}
		if (t.attack) {
			Attack &attack = *t.attack;
			if (time + 1e-8 >= attack.release && !attack.active) {
				if (attack.kind == "laser") {
					fire_laser(t);
				} else {
					attack.active = true;
					double angle = attack.angle;
					auto origin = turret_center(t);
					double direction[2] = { std::cos(radians(angle)), std::sin(radians(angle)) };
					double speed = e("turret", "spirit_speed_px_s");
					BActor &a = new_actor("sc.spirit", origin[0] + direction[0] * 54 - 16, origin[1] + direction[1] * 54 - 16, t.owner,
							dict({ { "facing", py::round(angle) }, { "pose", (int64_t)3 }, { "velocity", arr({ direction[0] * speed, direction[1] * speed }) } }));
					a.kind = "spirit";
					a.until = time + e("turret", "spirit_life_s");
					emit("sound", dict({ { "id", a.id }, { "name", "sc.tbullet" } }));
				}
			}
			if (t.attack && time + 1e-8 >= t.attack->end) {
				cancel_attack(t);
			}
			return;
		}
		auto target_ = target(t);
		if (target_) {
			t.target = std::get<1>(*target_);
			double angle = std::get<2>(*target_);
			double delta = py::mod(angle - t.angle + 180, 360.) - 180;
			double turn = e("turret", "turn_deg_s") * dt;
			t.angle = py::mod(t.angle + std::max(-turn, std::min(turn, delta)), 360.);
			bool ready = time >= t.next;
			if (ready && std::fabs(delta) < 8) {
				t.next = time + rng.uniform(e("turret", "cooldown_min_s"), e("turret", "cooldown_max_s"));
				bool laser = rng.random() < e("turret", "laser_chance");
				if (laser) {
					begin_laser(t);
				} else {
					Attack attack;
					attack.kind = "spirit";
					attack.release = time + e("turret", "spirit_windup_s");
					attack.end = time + .66;
					attack.angle = t.angle;
					t.attack = attack;
					emit("sound", dict({ { "id", t.id }, { "name", "sc.cturret1" } }));
					emit("anim", dict({ { "id", t.id }, { "anim", (int64_t)0 }, { "duration", .66 } }));
				}
			}
		}
	}

	void saw_step(BActor &a, double dt) {
		double x = a.pos[0], y = a.pos[1];
		double speed = e("saw", "speed_px_s") * saw_speed;
		double left = num(scene["left"]), right = num(scene["right"]) - 96, top = num(scene["top"]), bottom = num(scene["bottom"]) - 96;
		double budget = speed * dt;
		while (budget > 1e-9) {
			String edge = a.edge, after;
			double target[2];
			if (edge == "launch") {
				target[0] = a.direction < 0 ? left : right;
				target[1] = y;
				after = a.direction < 0 ? "left" : "right";
			} else if (edge == "left") {
				target[0] = left;
				target[1] = top;
				after = "top";
			} else if (edge == "top") {
				target[0] = right;
				target[1] = top;
				after = "right";
			} else if (edge == "right") {
				target[0] = right;
				target[1] = bottom;
				after = "bottom";
			} else {
				target[0] = left;
				target[1] = bottom;
				after = "left";
			}
			double d = py::hypot(target[0] - x, target[1] - y);
			if (d <= budget + 1e-9) {
				x = target[0];
				y = target[1];
				budget -= d;
				a.edge = after;
				emit("props", dict({ { "id", a.id }, { "values", dict({ { "POSE", (after == "left" || after == "right") ? (int64_t)3 : (int64_t)2 } }) } }));
			} else {
				x += (target[0] - x) * budget / d;
				y += (target[1] - y) * budget / d;
				budget = 0;
			}
		}
		a.pos[0] = x;
		a.pos[1] = y;
	}

	void step_once(double dt) {
		time += dt;
		if (state == "waiting") {
			return;
		}
		for (int64_t id : bosses.order) {
			boss_step(*bosses.find(id), dt);
		}
		bool all_dead = true;
		for (int64_t id : bosses.order) {
			all_dead = all_dead && bosses.find(id)->dead;
		}
		if (state != "done" && all_dead) {
			state = "done";
			for (int64_t oid : std::vector<int64_t>(actors.order)) {
				remove(oid);
			}
			emit("victory");
			return;
		}
		for (int64_t id : turrets.order) {
			turret_step(*turrets.find(id), dt);
		}
		auto bx = boxes();
		for (int64_t id : std::vector<int64_t>(actors.order)) {
			BActor *a = actors.find(id);
			if (a == nullptr) {
				continue;
			}
			if (time >= a->until) {
				remove(id, "LIFETIME");
				continue;
			}
			if (a->kind == "saw") {
				saw_step(*a, dt);
			} else if (a->kind == "spirit") {
				double vx = a->velocity[0], vy = a->velocity[1];
				double distance = py::hypot(vx, vy) * dt;
				double direction[2] = { distance ? vx * dt / distance : 1, distance ? vy * dt / distance : 0 };
				double origin[2] = { a->pos[0] + 16, a->pos[1] + 16 };
				bool hit = false;
				for (auto &b : bx) {
					auto h = ray_box(origin, direction, { b[0] - 16, b[1] - 16, b[2] + 32, b[3] + 32 });
					if (h && *h <= distance) {
						hit = true;
						break;
					}
				}
				if (hit) {
					remove(id, "BLOCKED");
					continue;
				}
				a->pos[0] += vx * dt;
				a->pos[1] += vy * dt;
			}
		}
		if (time + 1e-8 >= next_wire) {
			next_wire = time + .05;
			for (int64_t id : turrets.order) {
				Turret &t = *turrets.find(id);
				Boss &b = *bosses.find(t.owner);
				if (!b.dead && b.action != "dying") {
					emit("props", dict({ { "id", t.id }, { "values", dict({ { "FACING", py::round(t.angle) } }) } }));
				}
			}
			for (int64_t id : actors.order) {
				BActor &a = *actors.find(id);
				if (a.kind == "saw" || a.kind == "spirit") {
					emit("move", dict({ { "id", a.id }, { "pos", arr({ a.pos[0], a.pos[1] }) } }));
				}
			}
		}
	}

	Array step(double dt) {
		while (dt > 1e-9) {
			double delta = std::min(dt, 1. / 120);
			step_once(delta);
			dt -= delta;
		}
		return drain();
	}

	Dictionary status() {
		Dictionary bs;
		for (int64_t id : bosses.order) {
			Boss &b = *bosses.find(id);
			bs[id] = dict({ { "damage", b.damage }, { "timer_start", b.timer_start }, { "action", b.action }, { "dead", b.dead }, { "saws", b.saws },
					{ "x", b.x }, { "y", b.y } });
		}
		int64_t saws = 0;
		for (int64_t id : actors.order) {
			saws += actors.find(id)->kind == "saw";
		}
		return dict({ { "time", time }, { "state", state }, { "bosses", bs }, { "actors", (int64_t)actors.size() }, { "saws", saws } });
	}
};

class Session : public Encounter {
public:
	Transport *server;
	Bridge *bridge;
	std::shared_ptr<Layouts> layouts;
	DeltaBatch batch;
	Dictionary dynamic_templates;
	int64_t seed;
	std::unique_ptr<Controller> controller;
	String phase = "waiting";
	double room_time = 0.;
	bool bootstrapped = false;
	// The game's own run (Pack::game, fullrun_sc.cpp): each platform's
	// HITPOINTS is its damage still required, at least 1 (it dies on that
	// damage and its timer). The reference keeps the template's 1, which the
	// original-client server showed as a 1,000,000 damage pool (retail_game.gd
	// GATE_HP). USER-REPORTED 2026-11-09: "some bosses have wayyyy to much
	// health". Transcripts (live_hp false) are unchanged.
	bool live_hp = false;
	std::set<int64_t> retired;
	int64_t frames = 0, native_damage = 0;
	double max_tick_ms = 0., wire_ms = 0., frame_start = 0.;
	int64_t sent_ms = 0;

	Session(Transport *p_server, Bridge *p_bridge, int64_t p_seed) : server(p_server), bridge(p_bridge), layouts(p_server->layouts), batch(p_server->layouts, 1), seed(p_seed) {}

	DeltaBatch *delta_batch() override { return &batch; }
	void set_bridge(Bridge *p) override { bridge = p; }
	bool done() const override { return phase == "done" && controller->state == "done"; }

	void publish_boss_hp(int64_t oid) {
		Boss *b = controller->bosses.find(oid);
		if (!live_hp || b == nullptr || b->dead || b->action == "dying") {
			return;
		}
		double left = controller->e("boss", "required_damage") - num(b->damage);
		batch.modify(oid, "HITPOINTS", std::max<int64_t>(1, (int64_t)std::ceil(left)));
	}

	void apply(const Dictionary &ev) {
		String kind = ev["kind"];
		Variant oidv = ev.get("id", Variant());
		int64_t oid = oidv.get_type() == Variant::NIL ? 0 : py::to_int(oidv);
		int64_t off = std::max((int64_t)0, py::round((num(ev["at"]) - frame_start) * 1000));
		if (kind == "props") {
			batch.props(oid, ev["values"], off);
		} else if (kind == "anim") {
			batch.animprops(oid, py::to_int(ev["anim"]), py::round(num(ev["duration"]) * 1000), false, off);
		} else if (kind == "sound") {
			batch.sound(oid, ev["name"], off);
		} else if (kind == "body_move") {
			batch.modify(oid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move",
					dict({ { "to_", dict({ { "xmp_", py::round(num(ev["x"]) * 256) }, { "ymp_", py::round(num(ev["y"]) * 256) },
											{ "dt_", py::round(num(ev["duration"]) * 1000) } }) } }),
					off);
		} else if (kind == "move") {
			Array pos = ev["pos"];
			batch.move_to(oid, py::round(num(pos[0]) * 256), py::round(num(pos[1]) * 256), (int64_t)50, off);
		} else if (kind == "create") {
			Dictionary a = ev["actor"];
			String vid = a["vid"];
			Dictionary p = vid.is_empty() ? Dictionary() : (Dictionary)py::deepcopy(dynamic_templates.get(vid, Dictionary()));
			Dictionary extra = a.get("properties", Dictionary());
			Array ek = extra.keys();
			for (int64_t i = 0; i < ek.size(); i++) {
				p[ek[i]] = extra[ek[i]];
			}
			Array pos = a["pos"];
			p["xmp"] = py::round(num(pos[0]) * 256);
			p["ymp"] = py::round(num(pos[1]) * 256);
			for (const char *key : { "facing", "pose" }) {
				if (a.has(key)) {
					p[key] = a[key];
				}
			}
			if (py::truthy(a.get("attach", Variant()))) {
				Array rel = a["relative"];
				p["move"] = dict({ { "relativeto", dict({ { "objid", a["attach"] } }) },
						{ "to", dict({ { "xmp", py::round((32 + num(rel[0]) - num(p["wmp"]) / 512) * 256) },
										{ "ymp", py::round((32 + num(rel[1]) - num(p["hmp"]) / 512) * 256) } }) } });
			}
			std::string err;
			batch.create(py::to_int(a["id"]), gen::normalize(*layouts, "Properties", p, &err), py::to_int(a["owner"]), off);
		} else if (kind == "remove" || kind == "retire_turret") {
			if (retired.count(oid)) {
				return;
			}
			retired.insert(oid);
			batch.destroy(oid, 1, ev.get("reason", "INTERNAL"), off);
		} else if (kind == "boss_dying") {
			Boss &b = *controller->bosses.find(oid);
			batch.modify(oid, "MOVE", Variant(), Variant(), Variant(), "Properties_Move",
					dict({ { "to_", dict({ { "xmp_", py::round(b.x * 256) }, { "ymp_", py::round(b.y * 256) }, { "dt_", (int64_t)1 } }) } }), off);
			batch.props(oid, dict({ { "INVULNERABLE", true }, { "DAMAGE", (int64_t)0 } }), off);
		} else if (kind == "boss_dead") {
			batch.props(oid, dict({ { "VID", "sc.wplatformdest" }, { "OWNERTYPE", (int64_t)0 }, { "TERRAINTYPE", (int64_t)0 }, { "DAMAGE", (int64_t)0 },
										{ "HITPOINTS", (int64_t)-1 } }),
					off);
		} else if (kind == "victory") {
			phase = "done";
			batch.props(py::to_int(controller->scene["exit_id"]), dict({ { "VID", "sc.coredoor" }, { "INTERACT", (int64_t)255 } }), off);
			batch.props(py::to_int(controller->scene["entry_id"]), dict({ { "VID", "sc.door" }, { "INTERACT", (int64_t)255 } }), off);
		}
	}
	void apply_all(const Array &events) {
		for (int64_t i = 0; i < events.size(); i++) {
			apply(events[i]);
		}
	}

	void feedback(const Dictionary &e) {
		if (e.has("ownerid") && (py::truthy(e["ownerid"]) ? py::to_int(e["ownerid"]) : 0) != 1) {
			return;
		}
		Variant v = e.get("victim", Variant());
		int64_t oid = py::truthy(v) ? py::to_int(v) : 0;
		if (retired.count(oid)) {
			return;
		}
		Variant kind = e.get("kind", Variant());
		if (kind == Variant("damage")) {
			Variant val = e.get("value", Variant());
			int64_t value = py::truthy(val) ? py::to_int(val) : 0;
			if (value <= 0) {
				return;
			}
			native_damage += 1;
			apply_all(controller->add_damage((double)value, oid, e.get("event_id", Variant())));
			publish_boss_hp(oid);
		} else if (kind == Variant("destroy")) {
			Variant r = e.get("reason", Variant());
			apply_all(controller->native_destroy(oid, py::truthy(r) ? py::to_int(r) : 0));
		}
	}

	void step(double dt) override {
		uint64_t began = Time::get_singleton()->get_ticks_usec();
		frame_start = controller->time;
		std::vector<const PlayerState *> live;
		for (int64_t key : bridge->players.order) {
			const PlayerState *p = bridge->players.find(key);
			if (p->alive) {
				live.push_back(p);
			}
		}
		controller->set_players(live);
		if (!bootstrapped && !controller->players.empty()) {
			bootstrapped = true;
			controller->start();
			phase = "fighting";
			for (int64_t id : controller->bosses.order) {
				publish_boss_hp(id);
			}
		}
		Array events = bridge->poll_events();
		for (int64_t i = 0; i < events.size(); i++) {
			if (events[i].get_type() == Variant::DICTIONARY) {
				feedback(events[i]);
			}
		}
		apply_all(controller->step(dt));
		room_time = controller->time;
		wire_ms += dt * 1000;
		int64_t ms = py::round(wire_ms);
		batch.dt = ms - sent_ms;
		sent_ms = ms;
		std::string err;
		server->send_delta(batch.encode(&err));
		batch.clear();
		frames += 1;
		max_tick_ms = std::max(max_tick_ms, (double)(Time::get_singleton()->get_ticks_usec() - began) / 1000.);
	}

	Dictionary status() override {
		return dict({ { "map", "sc_bonesaw" }, { "phase", phase }, { "seed", seed }, { "time", room_time }, { "controller", controller->status() },
				{ "frames", frames }, { "native_damage", native_damage }, { "max_tick_ms", max_tick_ms } });
	}

	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override {
		Dictionary scene = controller->scene;
		Array keys = scene.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			String key = keys[i];
			Variant value = scene[keys[i]];
			if (key.ends_with("_id") && value.get_type() == Variant::INT && terrain.count((int64_t)value)) {
				out.insert((int64_t)value);
			}
			terrain_visit(value, terrain, out);
		}
		Dictionary ids;
		for (int64_t id : controller->bosses.order) {
			ids[id] = dict({ { "id", id } });
		}
		for (int64_t id : controller->turrets.order) {
			ids[id] = dict({ { "id", id } });
		}
		for (int64_t id : controller->actors.order) {
			ids[id] = dict({ { "id", id } });
		}
		terrain_visit(ids, terrain, out);
	}
};

} // namespace

// live_hp: the game's own run (Pack::game) -- each platform publishes its
// damage still required (Session::publish_boss_hp). fullrun_sc.cpp's
// dispatch passes it once fullrun_sc_encounters.h declares this overload.
std::unique_ptr<Runtime> bonesaw_session(Transport *server, Bridge *bridge, Archive &archive, const Dictionary &level_templates, RoomInstance *instance,
		bool live_hp, std::string *error) {
	const std::string root = "maps/sc_bonesaw/";
	Dictionary entities = py::deepcopy(archive.json(root + "entities.json"));
	Dictionary scene = py::deepcopy(archive.json(root + "scene.json"));
	Dictionary objects = py::deepcopy(instance->recipe["objects"]);
	Dictionary templates;
	std::vector<std::array<double, 4>> solids;
	Array keys = objects.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		Dictionary p = objects[keys[i]];
		templates[py::to_str(keys[i])] = p;
		if (py::eq(p.get("terraintype", Variant()), (int64_t)1) && p.get("vid", Variant()) == Variant("sc.wall")) {
			solids.push_back({ num(p.get("xmp", (int64_t)0)) / 256, num(p.get("ymp", (int64_t)0)) / 256, num(p.get("wmp", (int64_t)0)) / 256,
					num(p.get("hmp", (int64_t)0)) / 256 });
		}
	}
	scene["spawn_id"] = ((Dictionary)instance->recipe["metadata"])["spawn_marker_id"];
	auto session = std::make_unique<Session>(server, bridge, instance->seed);
	session->dynamic_templates = merged_templates(level_templates, archive.json(root + "dynamic-templates.json"));
	session->controller = std::make_unique<Controller>(entities, scene, templates, solids, instance->seed);
	session->live_hp = live_hp;
	return session;
}

std::unique_ptr<Runtime> bonesaw_session(Transport *server, Bridge *bridge, Archive &archive, const Dictionary &level_templates, RoomInstance *instance,
		std::string *error) {
	return bonesaw_session(server, bridge, archive, level_templates, instance, false, error);
}

} // namespace sc
} // namespace fullrun
