// The Undercity mid-boss (Betty) in C++ (research/docs/FULL_RUN_NATIVE_PORT.md):
// dumb_mid/controller.py DumbMidController and session.py DumbMidLiveSession
// over dumb_wave/session.py and Dumb's actor host, bound to the run's room
// (eub_run/encounters.py, route.EubPlannedPack.encounter_pack).

#include "fullrun_dumb_encounters.h"

#include "fullrun_dumb.h"
#include "fullrun_gen.h"
#include "fullrun_pylit.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace godot;

namespace fullrun {
namespace dumb {

namespace {

constexpr double INF = std::numeric_limits<double>::infinity();
double num(const Variant &v) { return gen::num(v); }
Variant pget(const Dictionary &d, const char *k, const Variant &f = (int64_t)0) { return d.has(k) ? d[k] : f; }
double pmax(double a, double b) { return b > a ? b : a; }
double pmin(double a, double b) { return b < a ? b : a; }
double dist(const double a[2], const double b[2]) { return py::hypot(a[0] - b[0], a[1] - b[1]); }
double round3(double x) {
	char buffer[64];
	std::snprintf(buffer, sizeof buffer, "%.3f", x);
	return std::strtod(buffer, nullptr);
}
Dictionary dict(std::initializer_list<std::pair<const char *, Variant>> kv) {
	Dictionary d;
	for (auto &p : kv) {
		d[p.first] = p.second;
	}
	return d;
}

struct Point {
	int64_t xmp, ymp, dt;
};
Array points_array(const std::vector<Point> &points) {
	Array out;
	for (auto &p : points) {
		out.push_back(dict({ { "xmp", p.xmp }, { "ymp", p.ymp }, { "dt", p.dt } }));
	}
	return out;
}

std::vector<std::array<double, 2>> formation(const std::string &shape, int64_t count) {
	const double d = 16384;
	if (shape == "square") {
		return { { 0, 0 }, { d, 0 }, { 0, d }, { d, d } };
	}
	if (shape == "triangle") {
		return { { 0, d }, { d, 0 }, { 2 * d, d } };
	}
	std::vector<std::array<double, 2>> out;
	for (int64_t i = 0; i < count; i++) {
		out.push_back(shape == "horizontal" ? std::array<double, 2>{ (double)i * d, 0 } : std::array<double, 2>{ 0, (double)i * d });
	}
	return out;
}

std::vector<Point> triangle_path(const double start[2], const double finish[2], double speed) {
	double distance = dist(start, finish);
	double fractions[3] = { .125, 1.0 / 3, 1. };
	double durations[3] = { distance / (3 * speed), distance * 5 / (24 * speed), distance / (3 * speed) };
	std::vector<Point> out;
	for (int i = 0; i < 3; i++) {
		double f = fractions[i];
		out.push_back({ (int64_t)std::floor((start[0] + (finish[0] - start[0]) * f) / 256) * 256,
				(int64_t)std::floor((start[1] + (finish[1] - start[1]) * f) / 256) * 256, std::max((int64_t)1, (int64_t)(durations[i] * 1000)) });
	}
	return out;
}

std::vector<Point> shake_path(const double origin[2], int64_t index) {
	int64_t x = (int64_t)std::floor(origin[0] / 256) * 256, y = (int64_t)std::floor(origin[1] / 256) * 256;
	return { { x - 256 - index * 1024, (int64_t)std::floor((double)(y - index * 100) / 256) * 256, 50 }, { x, y, 50 } };
}

std::array<double, 2> waypoint_position(const double start[2], const std::vector<Point> &points, double elapsed) {
	Array pts;
	for (auto &p : points) {
		pts.push_back(dict({ { "xmp", p.xmp }, { "ymp", p.ymp }, { "dt", p.dt } }));
	}
	return motion_position(start, dict({ { "waypoint", dict({ { "points", pts } }) } }), elapsed);
}

// dumb_mid/controller.py DumbMidController
class Betty {
public:
	struct Part {
		int64_t id;
		int64_t tier;
		double pos[2];
		double size;
		int64_t hp;
		bool invulnerable;
		double vel[2];
		int64_t pose = 1;
		double damage = 0.;
		bool has_vulnerable_at = false;
		double vulnerable_at = 0;
	};
	struct Plan {
		double target[2];
		double scheduled;
		bool started = false;
		double start[2];
		double at = 0, duration = 0;
	};

	Betty(Dictionary p_config, Dictionary p_scene, const std::vector<std::array<double, 4>> &templates_geometry, int64_t seed) :
			config(p_config), scene(p_scene), rng(seed), template_geometry(templates_geometry) {}
	Dictionary config, scene;
	PyRandom rng;
	std::vector<std::array<double, 4>> template_geometry;
	double time = 0.;
	std::string state = "waiting";
	Array events;
	OrderedMap<int64_t, Part> parts;
	std::vector<int64_t> group;
	std::set<int64_t> fragments;
	std::vector<int64_t> fragment_order; // Python set order is not needed: membership and count only
	int64_t cycle = 0, stage = 4;
	double until = INF;
	int64_t next_id = 100;
	double player[2] = { 192512, 110000 };
	bool has_shape = false;
	std::string shape;
	std::vector<std::array<double, 4>> geometry;
	bool complete = false;
	std::vector<std::array<double, 2>> offsets;
	double size[2] = { 0, 0 }, anchor[2] = { 0, 0 };
	std::map<int64_t, Plan> assembly;
	int64_t direction = 1;
	double velocity[2] = { 0, 0 };
	std::string mode;
	double mode_until = 0, home_y = 0, jump_vy = 0, fall_vy = 0, active_start = 0;
	int64_t attacks = 0;
	bool first_drop = true;
	bool has_drop_at = false;
	double drop_at = 0;
	double travel_start[2] = { 0, 0 }, travel_at = 0, travel_duration = 0;
	std::vector<Point> travel_points;
	double rise_target = 0;
	double shake_start = 0, shake_at = 0, shake_move_at = 0;
	int64_t shake_index = 0;
	std::vector<Point> shake_points;

	void push(Dictionary e) {
		e["at"] = time;
		events.push_back(e);
	}
	Array take() {
		Array out = events;
		events = Array();
		return out;
	}
	double damage_sum() const {
		double s = 0;
		for (int64_t i : group) {
			s += parts.find(i)->damage;
		}
		return s;
	}
	OrderedMap<int64_t, double> remaining_damage() const {
		OrderedMap<int64_t, double> out;
		double goal = num(config["piece_damage_gate"]);
		for (int64_t i : group) {
			out.set(i, pmax(0, goal - parts.find(i)->damage));
		}
		return out;
	}
	Array arr2(const double v[2]) {
		Array a;
		a.push_back(v[0]);
		a.push_back(v[1]);
		return a;
	}

	std::array<double, 2> scatter_velocity() {
		std::array<double, 2> v;
		for (int j = 0; j < 2; j++) {
			v[j] = (rng.choice_index(2) == 0 ? -1. : 1.) * num(config["scatter_axis_speed"]);
		}
		return v;
	}

	Part &piece(int64_t identity, int64_t tier, const double pos[2], bool invulnerable = false, std::optional<double> angle_in = std::nullopt) {
		static const double sizes[3] = { 32768, 16384, 8192 };
		double sz = sizes[tier];
		int64_t hp = py::to_int(((Array)config["split_hp"])[tier]);
		std::array<double, 2> vel;
		if (tier == 0) {
			vel = scatter_velocity();
		} else {
			double angle = angle_in ? *angle_in : rng.uniform(0, 2 * 3.141592653589793);
			Array range = ((Dictionary)config["fragment_speed_ranges_mp_s"])[String::num_int64(tier)];
			double speed = rng.uniform(num(range[0]), num(range[1]));
			vel = { std::cos(angle) * speed, std::sin(angle) * speed };
		}
		double protection = tier > 0 ? num(config["fragment_scatter_grace_s"]) : 0.;
		invulnerable = invulnerable || protection > 0;
		Part p;
		p.id = identity;
		p.tier = tier;
		p.pos[0] = pos[0];
		p.pos[1] = pos[1];
		p.size = sz;
		p.hp = hp;
		p.invulnerable = invulnerable;
		p.vel[0] = vel[0];
		p.vel[1] = vel[1];
		if (protection) {
			p.has_vulnerable_at = true;
			p.vulnerable_at = time + protection;
		}
		Part &stored = parts.set(identity, p);
		push(dict({ { "kind", "create_piece" }, { "identity", identity }, { "tier", tier }, { "pos", arr2(pos) }, { "invulnerable", invulnerable }, { "hp", hp } }));
		return stored;
	}

	Array begin() {
		group = { 20, 21, 22, 23 };
		for (int64_t identity : group) {
			double pos[2];
			pos[0] = rng.uniform(40000, 310000);
			pos[1] = rng.uniform(-10000, 70000);
			piece(identity, 0, pos, true);
		}
		assemble();
		return take();
	}

	void assemble() {
		state = "assembling";
		stage = (int64_t)group.size();
		rng.shuffle(group);
		Array pool = ((Dictionary)config["shape_pools"])[String::num_int64(stage)];
		shape = py::utf8(pool[rng.choice_index(pool.size())]);
		has_shape = true;
		offsets = formation(shape, stage);
		for (int j = 0; j < 2; j++) {
			double m = offsets[0][j];
			for (auto &o : offsets) {
				m = pmax(m, o[j]);
			}
			size[j] = 32768 + m;
		}
		Array pb = scene["playable_bounds_mp"];
		double lo = num(pb[0]), top = num(pb[1]), hi = num(pb[2]);
		anchor[0] = rng.uniform(lo + 16384, hi - size[0] - 16384);
		anchor[1] = rng.uniform(top + 8192, 40000);
		assembly.clear();
		for (size_t index = 0; index < group.size() && index < offsets.size(); index++) {
			int64_t identity = group[index];
			parts.find(identity)->invulnerable = true;
			double delay = cycle == 0 ? num(config["initial_assemble_delay_s"]) : num(config["assemble_first_delay_s"]);
			Plan plan;
			plan.target[0] = anchor[0] + offsets[index][0];
			plan.target[1] = anchor[1] + offsets[index][1];
			plan.scheduled = time + delay + (double)index * num(config["assemble_stagger_s"]);
			assembly[identity] = plan;
			push(dict({ { "kind", "shield" }, { "identity", identity }, { "enabled", true } }));
		}
		until = INF;
	}

	void assembly_motion() {
		for (int64_t identity : group) {
			auto f = assembly.find(identity);
			if (f == assembly.end()) {
				continue;
			}
			Plan &plan = f->second;
			Part &p = *parts.find(identity);
			if (!plan.started) {
				if (time < plan.scheduled) {
					continue;
				}
				plan.started = true;
				plan.start[0] = p.pos[0];
				plan.start[1] = p.pos[1];
				plan.at = time;
				int64_t ms = std::max((int64_t)1, (int64_t)(dist(p.pos, plan.target) / num(config["assemble_speed"]) * 1000));
				plan.duration = (double)ms / 1000.;
				push(dict({ { "kind", "assembly_path" }, { "identity", identity }, { "start", arr2(plan.start) },
						{ "points", points_array({ { py::round(plan.target[0]), py::round(plan.target[1]), ms } }) } }));
			}
			p.pose = 1;
			double fraction = pmin(1., (time - plan.at) / plan.duration);
			for (int j = 0; j < 2; j++) {
				p.pos[j] = plan.start[j] + (plan.target[j] - plan.start[j]) * fraction;
			}
		}
		bool all = true;
		double latest = -INF;
		for (auto &[id, plan] : assembly) {
			all = all && plan.started;
			if (plan.started) {
				latest = pmax(latest, plan.at + plan.duration);
			}
		}
		if (all) {
			until = latest + num(config["assemble_settle_s"]);
		}
		if (time >= until) {
			activate();
		}
	}

	void activate() {
		state = "active";
		active_start = time;
		double duration = cycle == 0 ? num(config["introduction_active_s"]) : num(config["active_s"]);
		until = time + duration;
		direction = player[0] >= anchor[0] + size[0] / 2 ? 1 : -1;
		double speed = num(config["speed"]);
		velocity[0] = (double)direction * speed;
		velocity[1] = (rng.choice_index(2) == 0 ? -1. : 1.) * speed;
		mode = "lead";
		mode_until = time + (shape == "triangle" ? 3. : 2.1);
		home_y = anchor[1];
		jump_vy = 0.;
		attacks = 0;
		fall_vy = 0.;
		first_drop = true;
		for (int64_t identity : group) {
			Part &p = *parts.find(identity);
			p.invulnerable = false;
			p.damage = 0.;
			p.hp = py::to_int(config["piece_damage_gate"]);
			push(dict({ { "kind", "shield" }, { "identity", identity }, { "enabled", false } }));
			push(dict({ { "kind", "hp" }, { "identity", identity }, { "value", p.hp } }));
		}
	}

	struct SweepResult {
		double pos[2], vel[2];
		std::set<int> hit;
	};
	SweepResult sweep(const double pos_in[2], const double sz[2], const double vel_in[2], double dt, bool bounce = true) {
		SweepResult r;
		double remaining = dt;
		r.pos[0] = pos_in[0];
		r.pos[1] = pos_in[1];
		r.vel[0] = vel_in[0];
		r.vel[1] = vel_in[1];
		for (int i = 0; i < 6; i++) {
			double end[2] = { r.pos[0] + r.vel[0] * remaining, r.pos[1] + r.vel[1] * remaining };
			std::vector<SweepContact> contacts;
			for (auto &rect : geometry) {
				auto c = dumb_sweep_contact(r.pos, end, sz, rect.data());
				if (c) {
					contacts.push_back(*c);
				}
			}
			if (contacts.empty()) {
				r.pos[0] = end[0];
				r.pos[1] = end[1];
				break;
			}
			double fraction = contacts[0].fraction;
			for (auto &c : contacts) {
				fraction = pmin(fraction, c.fraction);
			}
			std::set<int> axes;
			for (auto &c : contacts) {
				if (std::fabs(c.fraction - fraction) < 1e-8) {
					axes.insert(c.axes.begin(), c.axes.end());
				}
			}
			for (int j = 0; j < 2; j++) {
				r.pos[j] = r.pos[j] + (end[j] - r.pos[j]) * fraction;
			}
			for (int axis : axes) {
				r.hit.insert(axis);
				r.vel[axis] = bounce ? -r.vel[axis] : 0.;
				if (r.vel[axis]) {
					r.pos[axis] += std::copysign(.001, r.vel[axis]);
				}
			}
			remaining *= 1 - fraction;
			if (remaining < 1e-9) {
				break;
			}
		}
		return r;
	}

	void triangle_travel() {
		Array pb = scene["playable_bounds_mp"];
		double lo = num(pb[0]), hi = num(pb[2]);
		double target[2] = { rng.uniform(lo + 16384, hi - size[0] - 16384), home_y };
		travel_start[0] = anchor[0];
		travel_start[1] = anchor[1];
		travel_at = time;
		travel_points = triangle_path(anchor, target, num(config["triangle_cruise_speed"]));
		double sum = 0;
		for (auto &p : travel_points) {
			sum += (double)p.dt;
		}
		travel_duration = sum / 1000.;
		mode = "triangle_move";
		has_drop_at = false;
		Array members, offs;
		for (int64_t g : group) {
			members.push_back(g);
		}
		for (auto &o : offsets) {
			Array a;
			a.push_back((int64_t)o[0]);
			a.push_back((int64_t)o[1]);
			offs.push_back(a);
		}
		push(dict({ { "kind", "triangle_path" }, { "start", arr2(anchor) }, { "points", points_array(travel_points) }, { "members", members }, { "offsets", offs } }));
	}

	void formation_motion(double dt) {
		double speed = num(config["speed"]);
		int64_t pose = 3;
		if (shape == "square" || (shape == "triangle" && mode == "lead")) {
			auto r = sweep(anchor, size, velocity, dt);
			anchor[0] = r.pos[0];
			anchor[1] = r.pos[1];
			velocity[0] = r.vel[0];
			velocity[1] = r.vel[1];
			direction = velocity[0] > 0 ? 1 : -1;
			if (shape == "triangle" && time >= mode_until) {
				triangle_travel();
			}
		} else if (shape == "triangle") {
			pose = 1;
			if (mode == "triangle_pause" && has_drop_at && time >= drop_at) {
				Array range = config["triangle_drop_count"];
				int64_t count = rng.randint(py::to_int(range[0]), py::to_int(range[1]));
				push(dict({ { "kind", "balls" }, { "count", count }, { "x", anchor[0] }, { "y", anchor[1] + 24576 }, { "width", size[0] } }));
				attacks += 1;
				has_drop_at = false;
			}
			if (mode == "triangle_pause" && time >= mode_until) {
				triangle_travel();
			}
			if (mode == "triangle_move") {
				double elapsed = time - travel_at;
				auto p = waypoint_position(travel_start, travel_points, elapsed);
				anchor[0] = p[0];
				anchor[1] = p[1];
				if (elapsed >= travel_duration) {
					mode = "triangle_pause";
					mode_until = time + num(config["triangle_pause_s"]);
					has_drop_at = true;
					drop_at = time + num(config["triangle_drop_delay_s"]);
				}
			}
		} else if (shape == "horizontal") {
			if (mode == "lead") {
				double v[2] = { (double)direction * speed, 0 };
				auto r = sweep(anchor, size, v, dt, false);
				anchor[0] = r.pos[0];
				anchor[1] = r.pos[1];
				pose = 2;
				if (r.hit.count(0)) {
					direction *= -1;
					mode = "pause";
					mode_until = time + num(config["horizontal_repeat_pause_s"]);
				} else if (time >= mode_until) {
					mode = "pause";
					mode_until = time + (first_drop ? num(config["horizontal_first_pause_s"]) : num(config["horizontal_repeat_pause_s"]));
				}
			} else if (mode == "pause") {
				pose = 1;
				if (time >= mode_until) {
					mode = "fall";
					fall_vy = 0.;
					first_drop = false;
				}
			} else if (mode == "fall") {
				double terminal = num(config["terminal_speed"]), g = num(config["gravity"]);
				double vel = pmin(terminal, fall_vy + .5 * g * dt);
				fall_vy = pmin(terminal, fall_vy + g * dt);
				double v[2] = { 0, vel };
				auto r = sweep(anchor, size, v, dt, false);
				anchor[0] = r.pos[0];
				anchor[1] = r.pos[1];
				if (r.hit.count(1)) {
					mode = "ground";
					mode_until = time + num(config["horizontal_ground_windup_s"]);
					rise_target = pmax(num(((Array)scene["playable_bounds_mp"])[1]), anchor[1] - num(config["horizontal_rise_height"]));
					push(dict({ { "kind", "sound" }, { "name", "dumb.bettysquash" } }));
				}
			} else if (mode == "ground") {
				pose = 1;
				if (time >= mode_until) {
					mode = "rise";
				}
			} else if (mode == "rise") {
				anchor[1] = pmax(rise_target, anchor[1] - speed * dt);
				if (anchor[1] <= rise_target) {
					attacks += 1;
					mode = "air_pause";
					mode_until = time + .15;
				}
			} else if (mode == "air_pause") {
				pose = 1;
				if (time >= mode_until) {
					mode = "lead";
					Array range = config["horizontal_traverse_s"];
					mode_until = time + rng.uniform(num(range[0]), num(range[1]));
				}
			}
		} else {
			if (mode == "lead") {
				double v[2] = { 0, velocity[1] };
				auto r = sweep(anchor, size, v, dt);
				anchor[0] = r.pos[0];
				anchor[1] = r.pos[1];
				velocity[0] = r.vel[0];
				velocity[1] = r.vel[1];
				if (time >= mode_until) {
					mode = "pause";
					mode_until = time + rng.uniform(1., 1.5);
				}
			} else if (mode == "pause") {
				pose = 1;
				if (time >= mode_until) {
					mode = "hop";
					jump_vy = -num(config["jump_speed"]);
					push(dict({ { "kind", "sound" }, { "name", "dumb.bettypogo" } }));
				}
			} else if (mode == "hop") {
				jump_vy = pmin(num(config["terminal_speed"]), jump_vy + num(config["gravity"]) * dt);
				double before_vy = jump_vy;
				double v[2] = { (double)direction * speed, jump_vy };
				auto r = sweep(anchor, size, v, dt, false);
				anchor[0] = r.pos[0];
				anchor[1] = r.pos[1];
				if (r.hit.count(0)) {
					direction *= -1;
				}
				if (r.hit.count(1)) {
					if (before_vy > 0) {
						jump_vy = -num(config["jump_speed"]);
						push(dict({ { "kind", "sound" }, { "name", "dumb.bettypogo" } }));
						attacks += 1;
					} else {
						jump_vy = 0.;
					}
				}
			}
		}
		for (size_t i = 0; i < group.size() && i < offsets.size(); i++) {
			Part &p = *parts.find(group[i]);
			p.pos[0] = anchor[0] + offsets[i][0];
			p.pos[1] = anchor[1] + offsets[i][1];
			p.pose = pose;
		}
	}

	bool can_finish_attack() {
		if (time < until) {
			return false;
		}
		Dictionary minimum = config["minimum_attacks"];
		if ((double)attacks < num(minimum.get(py::str(shape), (int64_t)0))) {
			return false;
		}
		if (shape == "horizontal" && mode != "lead" && mode != "air_pause") {
			return false;
		}
		if (shape == "triangle" && (mode != "triangle_pause" || has_drop_at)) {
			return false;
		}
		double x = anchor[0], y = anchor[1], w = size[0], h = size[1];
		double clearance_rule = num(config["split_floor_clearance"]);
		if (y + h > num(((Array)scene["playable_bounds_mp"])[3]) - clearance_rule) {
			return false;
		}
		double clearance = 100000;
		bool any = false;
		for (auto &g : geometry) {
			if (x + w > g[0] && x < g[0] + g[2] && g[1] >= y + h - 1) {
				double c = g[1] - y - h;
				clearance = any ? pmin(clearance, c) : c;
				any = true;
			}
		}
		return clearance >= clearance_rule;
	}

	void scatter() {
		auto remaining = remaining_damage();
		bool ready = remaining.size() > 0;
		for (int64_t k : remaining.order) {
			ready = ready && *remaining.find(k) == 0;
		}
		std::vector<int64_t> detached;
		if (ready) {
			if (group.size() == 2) {
				detached = group;
			} else {
				detached = { group[(size_t)rng.choice_index((int64_t)group.size())] };
			}
			for (int64_t identity : detached) {
				group.erase(std::find(group.begin(), group.end(), identity));
				Part &p = *parts.find(identity);
				p.invulnerable = false;
				// the first split tier's health (2100, the Elite's, as before;
				// ub_run's 1050)
				p.hp = py::to_int(((Array)config["split_hp"])[0]);
				fragments.insert(identity);
				push(dict({ { "kind", "shield" }, { "identity", identity }, { "enabled", false } }));
				push(dict({ { "kind", "hp" }, { "identity", identity }, { "value", p.hp } }));
			}
		}
		cycle += 1;
		for (int64_t identity : group) {
			parts.find(identity)->invulnerable = true;
			push(dict({ { "kind", "shield" }, { "identity", identity }, { "enabled", true } }));
		}
		std::vector<int64_t> all = detached;
		all.insert(all.end(), group.begin(), group.end());
		for (int64_t identity : all) {
			auto v = scatter_velocity();
			Part &p = *parts.find(identity);
			p.vel[0] = v[0];
			p.vel[1] = v[1];
		}
		state = group.empty() ? "fragments" : "scatter";
		until = time + num(config["scatter_s"]);
	}

	void damage_piece(int64_t identity, int64_t value) {
		Part *p = parts.find(identity);
		if (p == nullptr || p->invulnerable || value <= 0) {
			return;
		}
		if (std::find(group.begin(), group.end(), identity) != group.end()) {
			double goal = num(config["piece_damage_gate"]);
			double before = p->damage;
			p->damage = pmin(goal, before + (double)value);
			if (p->damage < goal) {
				p->hp = (int64_t)(goal - p->damage);
			} else {
				p->hp = py::to_int(config["depleted_native_hp"]);
			}
			push(dict({ { "kind", "hp" }, { "identity", identity }, { "value", p->hp } }));
			return;
		}
		p->hp -= value;
		if (p->hp > 0) {
			push(dict({ { "kind", "hp" }, { "identity", identity }, { "value", p->hp } }));
			return;
		}
		Part dead = *p;
		parts.pop(identity);
		fragments.erase(identity);
		push(dict({ { "kind", "destroy_piece" }, { "identity", identity } }));
		int64_t tier = dead.tier;
		if (tier < 2) {
			int64_t count = py::to_int(((Array)config["split_counts"])[tier]);
			int64_t newtier = tier + 1;
			static const double sizes[3] = { 32768, 16384, 8192 };
			double sz = sizes[newtier];
			for (int64_t i = 0; i < count; i++) {
				next_id += 1;
				double offset = (dead.size - sz) / 2;
				double pos[2] = { dead.pos[0] + offset, dead.pos[1] + offset };
				Part &child = piece(next_id, newtier, pos);
				fragments.insert(child.id);
			}
			if (tier == 0) {
				push(dict({ { "kind", "sound" }, { "name", "dumb.bettysplit" } }));
			}
		}
		push(dict({ { "kind", "piece_killed" }, { "identity", identity }, { "tier", tier }, { "position", arr2(dead.pos) }, { "size", dead.size } }));
	}

	Array step(double dt, const double *target, const std::vector<std::array<double, 4>> *geo) {
		if (target != nullptr) {
			player[0] = target[0];
			player[1] = target[1];
		}
		if (geo != nullptr) {
			geometry = *geo;
		}
		if (geometry.empty()) {
			geometry = template_geometry;
		}
		double end = time + dt;
		while (time < end - 1e-9) {
			double tick = pmin(1.0 / 120, end - time);
			time += tick;
			for (int64_t id : parts.order) {
				Part &p = *parts.find(id);
				if (p.has_vulnerable_at && time >= p.vulnerable_at) {
					p.has_vulnerable_at = false;
					p.invulnerable = false;
					push(dict({ { "kind", "shield" }, { "identity", p.id }, { "enabled", false } }));
				}
			}
			std::vector<int64_t> moving(fragments.begin(), fragments.end());
			if (state == "scatter") {
				moving.insert(moving.end(), group.begin(), group.end());
			} else if (state == "assembling" && cycle > 0) {
				for (int64_t i : group) {
					if (!assembly[i].started) {
						moving.push_back(i);
					}
				}
			}
			for (int64_t identity : moving) {
				Part &p = *parts.find(identity);
				double sz[2] = { p.size, p.size };
				auto r = sweep(p.pos, sz, p.vel, tick);
				p.pos[0] = r.pos[0];
				p.pos[1] = r.pos[1];
				p.vel[0] = r.vel[0];
				p.vel[1] = r.vel[1];
				p.pose = std::fabs(p.vel[0]) > std::fabs(p.vel[1]) ? 2 : 3;
			}
			if (state == "assembling") {
				assembly_motion();
			} else if (state == "active") {
				formation_motion(tick);
				if (can_finish_attack()) {
					state = "shake";
					until = time + num(config["shake_s"]);
					shake_start = time;
					shake_index = 0;
					shake_at = time;
					shake_points.clear();
				}
			} else if (state == "shake") {
				if (shake_index < py::to_int(config["shake_pulses"]) && time >= shake_at) {
					shake_points = shake_path(anchor, shake_index);
					Array pb = scene["playable_bounds_mp"];
					double lo = num(pb[0]), top = num(pb[1]), hi = num(pb[2]), floor = num(pb[3]);
					for (auto &point : shake_points) {
						point.xmp = (int64_t)pmax(lo, pmin(hi - size[0], (double)point.xmp));
						point.ymp = (int64_t)pmax(top, pmin(floor - size[1], (double)point.ymp));
					}
					shake_move_at = time;
					Array members, offs;
					for (int64_t g : group) {
						members.push_back(g);
					}
					for (auto &o : offsets) {
						Array a;
						a.push_back((int64_t)o[0]);
						a.push_back((int64_t)o[1]);
						offs.push_back(a);
					}
					push(dict({ { "kind", "shake_path" }, { "start", arr2(anchor) }, { "points", points_array(shake_points) }, { "members", members },
							{ "offsets", offs } }));
					shake_index += 1;
					shake_at = shake_start + (double)shake_index * num(config["shake_s"]) / num(config["shake_pulses"]);
				}
				if (!shake_points.empty()) {
					auto pos = waypoint_position(anchor, shake_points, time - shake_move_at);
					for (size_t i = 0; i < group.size() && i < offsets.size(); i++) {
						Part &p = *parts.find(group[i]);
						p.pos[0] = pos[0] + offsets[i][0];
						p.pos[1] = pos[1] + offsets[i][1];
						p.pose = 1;
					}
				}
				if (time >= until) {
					scatter();
				}
			} else if (state == "scatter" && time >= until) {
				assemble();
			}
			if (state == "fragments" && fragments.empty()) {
				state = "done";
				complete = true;
				push(dict({ { "kind", "complete" } }));
			}
		}
		return take();
	}

	Dictionary status() {
		Dictionary out;
		out["state"] = py::str(state);
		out["time"] = round3(time);
		out["formation"] = has_shape ? Variant(py::str(shape)) : Variant();
		out["big_sections"] = (int64_t)group.size();
		out["cycle"] = cycle;
		out["round_damage"] = py::round(damage_sum());
		Dictionary remaining;
		auto r = remaining_damage();
		for (int64_t k : r.order) {
			remaining[k] = *r.find(k);
		}
		out["remaining_damage"] = remaining;
		out["fragments"] = (int64_t)fragments.size();
		out["complete"] = complete;
		return out;
	}
};

// DumbMidLiveSession (over DumbWaveLiveSession and DumbActorHost)
class MidSession : public Runtime, public DumbHost {
public:
	Transport *server;
	Bridge *live_bridge;
	DeltaBatch own_batch;
	OrderedMap<int64_t, Actor> own_actors;
	std::set<int64_t> own_retired;
	PyRandom own_rng;
	std::unique_ptr<SupplyDrops> own_supplies;
	Dictionary scene, betty;
	int64_t seed;
	double room_time_ = 0., frame_start_ = 0.;
	int64_t next_id_ = 10000;
	std::string phase = "waiting";
	std::unique_ptr<Betty> controller;
	double wire_ms = 0.;
	int64_t sent_ms = 0;
	int64_t frames = 0;
	std::map<int64_t, int64_t> shields;
	std::map<int64_t, double> native_path_until;
	std::map<int64_t, Dictionary> lifts;
	bool doors_open = false;
	std::vector<std::array<double, 4>> template_geometry;

	MidSession(Transport *p_server, Bridge *p_bridge, Archive &archive, const std::string &root, const Dictionary &room, int64_t p_seed) :
			server(p_server), live_bridge(p_bridge), own_batch(p_server->layouts, 1), own_rng(p_seed), seed(p_seed) {
		layouts = p_server->layouts;
		actors = &own_actors;
		retired = &own_retired;
		batch = &own_batch;
		rng = &own_rng;
		bridge = live_bridge;
		own_supplies = std::make_unique<SupplyDrops>(server, &error, "dumb_mid", SupplyDrops::os_random());
		supplies = own_supplies.get();
		params = py_literals(py::utf8(String::utf8((const char *)archive.read("localserver/maps/dumb_common/params.py").ptr(),
				archive.read("localserver/maps/dumb_common/params.py").size())));
		{
			// (ub_run's archive: the normal values, fullrun_ub.cpp)
			Variant literals = params;
			archive.apply(literals, "localserver/maps/dumb_common/params.py");
		}
		tick_params = params;
		scene = py::deepcopy(archive.json(root + "scene.json"));
		betty = py::deepcopy(archive.json(root + "betty.json"));
		pack.archetypes = py::deepcopy(archive.json(root + "archetypes.json"));
		pack.animations = ((Dictionary)archive.json(root + "animation-points.json"))["vids"];
		Dictionary species = archive.json(root + "species.json");
		Array sk = species.keys();
		for (int64_t i = 0; i < sk.size(); i++) {
			pack.species_cache[py::utf8(sk[i])] = py::deepcopy(species[sk[i]]);
		}
		Dictionary metadata = room["metadata"];
		scene["bounds_mp"] = py::deepcopy(metadata["bounds_mp"]);
		Dictionary objects = room["objects"];
		Array doors;
		Array ids = objects.keys();
		for (int64_t i = 0; i < ids.size(); i++) {
			if (((Dictionary)objects[ids[i]]).get("vid", Variant()) == Variant("dumb.closedDoor")) {
				doors.push_back(ids[i]);
			}
		}
		scene["doors"] = doors;
		Dictionary mechanics = room["mechanics"];
		scene["elevators"] = mechanics["elevators"];
		scene["telepads"] = mechanics["telepad_pairs"];
		for (const char *k : { "spawns", "npcs", "shots", "native_damage", "native_destroy", "splits", "cap_skips", "wall_hits", "lifetime" }) {
			counts.set(k, 0);
		}
		npc_ceiling = num(((Array)scene["playable_bounds_mp"])[1]);
		has_ceiling = true;
		for (int64_t i = 0; i < ids.size(); i++) {
			base_add_actor(py::to_int(ids[i]), objects[ids[i]], 0., "static");
		}
		for (int64_t i = 0; i < ids.size(); i++) {
			Dictionary p = objects[ids[i]];
			Variant t = p.get("terraintype", Variant());
			if (py::eq(t, (int64_t)1) || py::eq(t, (int64_t)2)) {
				template_geometry.push_back({ num(pget(p, "xmp")), num(pget(p, "ymp")), num(pget(p, "wmp")), num(pget(p, "hmp")) });
				if (py::eq(t, (int64_t)1)) {
					walls.push_back({ num(pget(p, "xmp")), num(pget(p, "ymp")), num(pget(p, "wmp")), num(pget(p, "hmp")), 1 });
				}
			}
		}
		Array b = scene["bounds_mp"];
		for (int i = 0; i < 4; i++) {
			bounds[i] = num(b[i]);
		}
		own_batch.clear();
	}

	double room_time() const override { return room_time_; }
	double frame_start() const override { return frame_start_; }
	int64_t &next_id() override { return next_id_; }
	DeltaBatch *delta_batch() override { return &own_batch; }
	void set_bridge(Bridge *p) override {
		live_bridge = p;
		bridge = p;
	}

	double munitions_floor(Actor &row, double nx, double ny) override {
		double x = row.pos[0], y = row.pos[1], w = num(row.props["wmp"]), h = num(row.props["hmp"]);
		bool any = false;
		double best = 0;
		for (auto &wall : walls) {
			if (pmax(x, nx) + w > wall[0] && pmin(x, nx) < wall[0] + wall[2] && wall[1] >= y + h - 256) {
				best = any ? pmin(best, wall[1]) : wall[1];
				any = true;
			}
		}
		return any ? best : 155648.;
	}

	std::array<double, 2> pos_of(int64_t identity, double at) {
		Actor *row = actor(identity);
		if (row != nullptr && d(*row).kind == "betty") {
			return { row->pos[0], row->pos[1] };
		}
		return position(identity, at);
	}

	void open_doors(double at) {
		if (doors_open) {
			return;
		}
		doors_open = true;
		Array doors = scene.get("doors", Array());
		for (int64_t i = 0; i < doors.size(); i++) {
			int64_t identity = py::to_int(doors[i]);
			Actor *row = actor(identity);
			if (row == nullptr) {
				continue;
			}
			row->vid = "dumb.nextDoor";
			row->props["vid"] = "dumb.nextDoor";
			own_batch.modify(identity, "VID", Variant(), Variant(), "dumb.nextDoor", String(), Variant(), offset(at));
			anim(identity, 0, 660, at);
		}
		own_batch.general.push_back(dict({ { "offset_", offset(at) }, { "worldtitle_", dict({ { "title_", "Complete" }, { "x_", (int64_t)50 }, { "y_", (int64_t)20 } }) } }));
	}

	void controller_event(const Dictionary &event) {
		String kind = event["kind"];
		double at = num(event["at"]);
		int64_t identity = py::to_int(event.get("identity", (int64_t)0));
		if (kind == "create_piece") {
			static const char *vids[3] = { "dumb.bouncingbetty", "dumb.smallbetty", "dumb.minibetty" };
			int64_t tier = py::to_int(event["tier"]);
			Dictionary props = py::deepcopy(((Dictionary)betty["templates"])[vids[tier]]);
			Array pos = event["pos"];
			props["xmp"] = py::round(num(pos[0]));
			props["ymp"] = py::round(num(pos[1]));
			props["invulnerable"] = event["invulnerable"];
			props["pose"] = (int64_t)1;
			base_add_actor(identity, props, at, "betty", event["hp"]);
			own_batch.create(identity, wire_props(props), 0, offset(at));
			if (tier == 0) {
				int64_t shield_id = identity + 4;
				shields[identity] = shield_id;
				Dictionary shield = py::deepcopy(((Dictionary)betty["templates"])["dumb.forcefieldbetty"]);
				shield["xmp"] = props["xmp"];
				shield["ymp"] = props["ymp"];
				shield["draw"] = event["invulnerable"];
				shield["move"] = dict({ { "relativeto", dict({ { "objid", identity } }) }, { "to", dict({ { "xmp", (int64_t)0 }, { "ymp", (int64_t)0 } }) } });
				base_add_actor(shield_id, shield, at, "static");
				own_batch.create(shield_id, wire_props(shield), 0, offset(at));
				anim(shield_id, 1, 396, at);
			}
		} else if (kind == "shield") {
			Actor *row = actor(identity);
			if (row != nullptr) {
				row->props["invulnerable"] = event["enabled"];
				own_batch.modify(identity, "INVULNERABLE", Variant(), event["enabled"], Variant(), String(), Variant(), offset(at));
				auto s = shields.find(identity);
				if (s != shields.end() && actors->has(s->second)) {
					own_batch.modify(s->second, "DRAW", Variant(), event["enabled"], Variant(), String(), Variant(), offset(at));
				}
			}
		} else if (kind == "hp") {
			Actor *row = actor(identity);
			if (row != nullptr) {
				row->hp = event["value"];
				own_batch.modify(identity, "HITPOINTS", event["value"], Variant(), Variant(), String(), Variant(), offset(at));
			}
		} else if (kind == "destroy_piece") {
			auto s = shields.find(identity);
			if (s != shields.end()) {
				int64_t shield = s->second;
				shields.erase(s);
				retire(shield, (int64_t)1, at);
			}
			retire(identity, (int64_t)2, at);
		} else if (kind == "balls") {
			int64_t balls = py::to_int(event["count"]);
			for (int64_t i = 0; i < balls; i++) {
				double x = rng->uniform(num(event["x"]), num(event["x"]) + num(event["width"]) - 8192);
				Dictionary props = pack.projectile_props("munitions");
				props["xmp"] = py::round(x);
				props["ymp"] = py::round(num(event["y"]));
				props["wmp"] = (int64_t)8192;
				props["hmp"] = (int64_t)8192;
				props["lifetime"] = betty["ball_lifetime_ms"];
				props["damage"] = (int64_t)30;
				props["ownertype"] = (int64_t)2;
				props["blocktype"] = (int64_t)2;
				props["removetype"] = (int64_t)3;
				props["vid"] = "dumb.munitions";
				props["pose"] = (int64_t)3;
				next_id_ += 1;
				double zero[2] = { 0, 0 };
				Actor &row = base_add_actor(next_id_, props, at, "projectile", Variant(), Variant(), zero);
				d(row).bounce = true;
				d(row).has_expire = true;
				d(row).expire = at + num(props["lifetime"]) / 1000.;
				own_batch.create(row.id, wire_props(props), 0, offset(at));
				own_batch.sound(row.id, "dumb.grenadegen", offset(at));
				count("shots");
			}
		} else if (kind == "triangle_path" || kind == "shake_path" || kind == "assembly_path") {
			Array members, offs;
			if (event.has("members")) {
				members = event["members"];
			} else {
				members.push_back(identity);
			}
			if (event.has("offsets")) {
				offs = event["offsets"];
			} else {
				Array zero;
				zero.push_back((int64_t)0);
				zero.push_back((int64_t)0);
				offs.push_back(zero);
			}
			Array pts = event["points"];
			for (int64_t m = 0; m < members.size() && m < offs.size(); m++) {
				int64_t member = py::to_int(members[m]);
				Actor *row = actor(member);
				if (row == nullptr) {
					continue;
				}
				Array shift = offs[m];
				Array points;
				double total = 0;
				for (int64_t k = 0; k < pts.size(); k++) {
					Dictionary p = ((Dictionary)pts[k]).duplicate(false);
					p["xmp"] = num(p["xmp"]) + num(shift[0]);
					p["ymp"] = num(p["ymp"]) + num(shift[1]);
					if (((Dictionary)pts[k])["xmp"].get_type() == Variant::INT && shift[0].get_type() == Variant::INT) {
						p["xmp"] = py::to_int(((Dictionary)pts[k])["xmp"]) + py::to_int(shift[0]);
					}
					if (((Dictionary)pts[k])["ymp"].get_type() == Variant::INT && shift[1].get_type() == Variant::INT) {
						p["ymp"] = py::to_int(((Dictionary)pts[k])["ymp"]) + py::to_int(shift[1]);
					}
					total += num(p["dt"]);
					points.push_back(p);
				}
				Dictionary move;
				if (kind == "assembly_path") {
					Dictionary target = ((Dictionary)points[0]).duplicate(false);
					target["pos"] = (int64_t)0;
					Array start = event["start"];
					target["start"] = dict({ { "xmp", py::round(num(start[0])) }, { "ymp", py::round(num(start[1])) } });
					move["to"] = target;
				} else {
					move["waypoint"] = dict({ { "points", points } });
				}
				own_batch.modify(member, "MOVE", Variant(), Variant(), Variant(), "Properties_Move", dumb_normalize(*layouts, "Properties_Move", move, &error), offset(at));
				double until_ = at + total / 1000.;
				native_path_until[member] = until_;
				Dictionary last = points[points.size() - 1];
				d(*row).sent[0] = num(last["xmp"]);
				d(*row).sent[1] = num(last["ymp"]);
				d(*row).sent_at = until_;
				d(*row).send_at = until_;
			}
		} else if (kind == "sound") {
			int64_t source = controller && !controller->parts.order.empty() ? controller->parts.order.front() : 19;
			own_batch.sound(source, event["name"], offset(at));
		} else if (kind == "piece_killed") {
			if (py::to_int(event["tier"]) < 2) {
				count("splits");
			}
			Array position = event["position"];
			double sz = num(event["size"]);
			supplies->killed(num(position[0]) + sz / 2, num(position[1]) + sz / 2);
		} else if (kind == "complete") {
			open_doors(at);
		}
	}

	void feedback(const Dictionary &event) {
		if (py::to_int(event.get("ownerid", worldid)) != worldid) {
			return;
		}
		Variant victim = event.get("victim", Variant());
		int64_t identity = py::truthy(victim) ? py::to_int(victim) : 0;
		if (controller && controller->parts.has(identity)) {
			Betty::Part &p = *controller->parts.find(identity);
			Variant kind = event.get("kind", Variant());
			if (kind == Variant("damage")) {
				count("native_damage");
				Variant v = event.get("value", Variant());
				controller->damage_piece(identity, py::truthy(v) ? py::to_int(v) : 0);
			} else if (kind == Variant("destroy") && !p.invulnerable && std::find(controller->group.begin(), controller->group.end(), identity) == controller->group.end()) {
				Variant r = event.get("reason", Variant());
				int64_t reason = py::truthy(r) ? py::to_int(r) : 0;
				if (reason == 1 || reason == 2) {
					controller->damage_piece(identity, p.hp);
				}
			}
			Array events = controller->take();
			for (int64_t i = 0; i < events.size(); i++) {
				controller_event(events[i]);
			}
			return;
		}
		Actor *row = actor(identity);
		if (row == nullptr || !row->dumb || (d(*row).kind != "projectile" && d(*row).kind != "fx")) {
			return;
		}
		// DumbWaveLiveSession._feedback
		Variant kind = event.get("kind", Variant());
		if (kind == Variant("damage") && num(event.get("value", (int64_t)0)) > 0 && row->hp.get_type() != Variant::NIL) {
			note_npc_damage(*row, room_time_);
			count("native_damage");
			int64_t hp = py::to_int(row->hp) - py::to_int(event["value"]);
			row->hp = hp;
			if (hp <= 0) {
				retire(identity, (int64_t)2, room_time_);
			} else {
				own_batch.modify(identity, "HITPOINTS", hp);
			}
		} else if (kind == Variant("destroy")) {
			Variant r = event.get("reason", Variant());
			int64_t reason = py::truthy(r) ? py::to_int(r) : 1;
			if (row->vid == "dumb.drone" && reason == 6 && !d(*row).has_expire) {
				return;
			}
			count("native_destroy");
			retire(identity, reason, room_time_, true);
		}
	}

	void step_elevators(double start, double end) {
		if (player == nullptr || !player->alive) {
			return;
		}
		Dictionary rule = scene["elevator"];
		Array identities = scene["elevators"];
		double dt = pmax(0., end - start), bottom = num(rule["bottom_ymp"]), speed = num(rule["speed_mp_s"]);
		const double MOUNT = 6144, BAND = 8192;
		for (int64_t i = 0; i < identities.size(); i++) {
			int64_t objid = py::to_int(identities[i]);
			Actor *row = actor(objid);
			if (row == nullptr) {
				continue;
			}
			DumbRow &r = d(*row);
			double x = r.start[0], y = r.start[1], pw = num(row->props["wmp"]);
			Dictionary state = lifts.count(objid) ? lifts[objid] : Dictionary();
			double feet = (double)(player->ymp + player->hmp), gap = feet - y;
			bool ov = (double)(player->xmp + player->wmp) > x && (double)player->xmp < x + pw;
			double ceiling = num(rule.get("ceiling_ymp", (int64_t)0));
			for (int64_t key : actors->order) {
				Actor *solid = actor(key);
				if (!py::eq(solid->props.get("terraintype", Variant()), (int64_t)1)) {
					continue;
				}
				auto sp = pos_of(key, start);
				double underside = sp[1] + num(pget(solid->props, "hmp"));
				if ((double)(player->xmp + player->wmp) > sp[0] && (double)player->xmp < sp[0] + num(pget(solid->props, "wmp")) &&
						underside <= (double)player->ymp + 256) {
					ceiling = pmax(ceiling, underside);
				}
			}
			bool released = py::truthy(state.get("released", false));
			if (!ov || (double)player->ymp > ceiling + (double)player->hmp + 512) {
				released = false;
			}
			bool occupied = ov && !released && std::fabs(gap) <= (py::truthy(state.get("occupied", Variant())) ? BAND : MOUNT);
			bool squeeze = py::truthy(state.get("squeeze", false)) && ov;
			if (occupied && (double)player->ymp <= ceiling + 512 && y <= ceiling + (double)player->hmp + 1024) {
				squeeze = true;
			}
			if (squeeze) {
				occupied = true;
				if (y <= ceiling + 1) {
					squeeze = false;
					occupied = false;
					released = true;
				}
			}
			double target = occupied ? ceiling : bottom;
			double new_y = y + pmax(-speed * dt, pmin(speed * dt, target - y));
			new_y = pmax(ceiling, pmin(bottom, new_y));
			if (std::fabs(new_y - y) > 1e-6) {
				r.start[0] = x;
				r.start[1] = new_y;
				row->pos[0] = x;
				row->pos[1] = new_y;
				own_batch.move_to(objid, py::round(x), py::round(new_y), std::max((int64_t)1, py::round(dt * 1000)), offset(end));
			}
			lifts[objid] = dict({ { "y", new_y }, { "target", target }, { "occupied", occupied }, { "squeeze", squeeze }, { "released", released } });
		}
	}

	void step(double dt) override {
		const PlayerState *state = live_bridge->player();
		if (state != nullptr) {
			player = state;
		}
		frame_start_ = room_time_;
		if (!controller && state != nullptr && state->alive) {
			controller = std::make_unique<Betty>(betty, scene, template_geometry, seed);
			room_time_ = frame_start_ = 0.;
			Array events = controller->begin();
			for (int64_t i = 0; i < events.size(); i++) {
				controller_event(events[i]);
			}
		}
		Array events = live_bridge->poll_events();
		for (int64_t i = 0; i < events.size(); i++) {
			if (events[i].get_type() == Variant::DICTIONARY) {
				feedback(events[i]);
			}
		}
		if (controller) {
			double end = room_time_ + dt;
			step_elevators(room_time_, end);
			std::vector<std::array<double, 4>> geometry;
			for (int64_t key : actors->order) {
				Actor *row = actor(key);
				Variant t = row->props.get("terraintype", Variant());
				if (py::eq(t, (int64_t)1) || py::eq(t, (int64_t)2)) {
					auto p = pos_of(key, end);
					geometry.push_back({ p[0], p[1], num(row->props["wmp"]), num(row->props["hmp"]) });
				}
			}
			double target[2];
			bool has_target = player != nullptr;
			if (has_target) {
				target[0] = (double)player->cx();
				target[1] = (double)player->cy();
			}
			Array out = controller->step(dt, has_target ? target : nullptr, &geometry);
			for (int64_t i = 0; i < out.size(); i++) {
				controller_event(out[i]);
			}
			for (int64_t identity : std::vector<int64_t>(controller->parts.order)) {
				Betty::Part &p = *controller->parts.find(identity);
				Actor *row = actor(identity);
				if (row != nullptr) {
					row->pos[0] = p.pos[0];
					row->pos[1] = p.pos[1];
					set_pose(identity, p.pose, end);
					auto until_ = native_path_until.find(identity);
					if (end >= (until_ == native_path_until.end() ? 0 : until_->second)) {
						sync_actor(*actor(identity), end);
					}
				}
			}
			step_projectiles(room_time_, end);
			room_time_ = end;
			phase = controller->state;
		}
		supplies->flush();
		wire_ms += dt * 1000;
		int64_t target_ms = py::round(wire_ms);
		own_batch.dt = target_ms - sent_ms;
		sent_ms = target_ms;
		std::string err;
		PackedByteArray payload = own_batch.encode(&err);
		server->send_delta(payload);
		frames += 1;
		own_batch.clear();
	}

	Dictionary status() override {
		Dictionary out;
		out["map"] = "dumb_mid";
		out["phase"] = py::str(phase);
		out["time"] = round3(room_time_);
		out["frames"] = frames;
		out["controller"] = controller ? Variant(controller->status()) : Variant();
		int64_t npcs = 0;
		for (int64_t key : actors->order) {
			Actor *r = actor(key);
			npcs += r->dumb && d(*r).kind == "npc" ? 1 : 0;
		}
		out["npcs"] = npcs;
		Dictionary c;
		for (auto &k : counts.order) {
			c[py::str(k)] = *counts.find(k);
		}
		out["counts"] = c;
		return out;
	}

	void terrain_ids(const std::set<int64_t> &terrain, std::set<int64_t> &out) const override {
		// run_generation.runtime_terrain_ids: a session has no enemies,
		// mechanics or (before its first step) controller; only pack.scene
		terrain_visit(scene, terrain, out);
	}
};

} // namespace

std::unique_ptr<Runtime> mid_session(Transport *server, Bridge *bridge, Archive &archive, const Dictionary &room, int64_t seed, int64_t next_id) {
	auto session = std::make_unique<MidSession>(server, bridge, archive, "maps/eub_run/encounters/mid/", room, seed);
	session->next_id_ = std::max(session->next_id_, next_id);
	return session;
}

bool mid_finished(Runtime *runtime) { return static_cast<MidSession *>(runtime)->phase == "done"; }

} // namespace dumb
} // namespace fullrun
