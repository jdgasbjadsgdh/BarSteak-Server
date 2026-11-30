// DumbMidMission.MidController (game/scripts/missions/dumb_mid.gd) in native
// code: lane MB module MB11. See mb_dumb_mid.h. Each function follows the
// script's of the same name, statement for statement (r4's units: mPixel
// and seconds).

#include "mb_dumb_mid.h"

#include "mb_dumb_boss.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>

#include <cmath>

using namespace godot;

namespace {

inline double F(const Variant &v) { return double(v); }
inline int64_t I(const Variant &v) { return int64_t(v); }
inline bool is_null(const Variant &v) { return v.get_type() == Variant::NIL; }
inline bool truthy(const Variant &v) { return v.booleanize(); }
inline int64_t roundi(double v) { return int64_t(std::round(v)); }

Dictionary kv(std::initializer_list<std::pair<const char *, Variant>> list) {
	Dictionary d;
	for (const auto &p : list) {
		d[p.first] = p.second;
	}
	return d;
}
Array two(const Variant &a, const Variant &b) {
	Array out;
	out.push_back(a);
	out.push_back(b);
	return out;
}
Array three(const Variant &a, const Variant &b, const Variant &c) {
	Array out;
	out.push_back(a);
	out.push_back(b);
	out.push_back(c);
	return out;
}
constexpr int64_t SIZES[3] = { 32768, 16384, 8192 };
// d[k] = v on a Dictionary held in a Variant, in place
void put(const Variant &d, const char *k, const Variant &v) {
	Dictionary dict = d;
	dict[k] = v;
}

} // namespace

DumbMidController::DumbMidController() {
	rng.instantiate();
	state = "waiting";
	stage = 4;
	until = mb::INF;
	next_id = 100;
	player = mb::pair(192512.0, 110000.0);
	direction = 1;
	first_drop = true;
}

Variant DumbMidController::sweep_contact(const Array &start, const Array &end, const Array &size, const Array &rect) {
	double nearv = -mb::INF;
	double farv = mb::INF;
	Array axes;
	for (int64_t axis = 0; axis < 2; axis++) {
		const double a = start[axis];
		const double b = end[axis];
		const double lower = F(rect[axis]) - F(size[axis]);
		const double upper = F(rect[axis]) + F(rect[axis + 2]);
		const double delta = b - a;
		if (std::fabs(delta) < 1e-12) {
			if (a <= lower || a >= upper) {
				return Variant();
			}
			continue;
		}
		const double t1 = (lower - a) / delta;
		const double t2 = (upper - a) / delta;
		const double entry = mb::minf(t1, t2);
		const double exitv = mb::maxf(t1, t2);
		if (entry > nearv + 1e-9) {
			nearv = entry;
			axes = Array();
			axes.push_back(axis);
		} else if (std::fabs(entry - nearv) <= 1e-9) {
			axes.push_back(axis);
		}
		farv = mb::minf(farv, exitv);
	}
	if (nearv > farv || nearv < -1e-9 || nearv > 1.0 || farv <= 0.0) {
		return Variant();
	}
	return two(mb::maxf(0.0, nearv), axes);
}

Array DumbMidController::formation(const String &shp, int64_t count) {
	const int64_t d = 16384;
	Array out;
	if (shp == "square") {
		out.push_back(two((int64_t)0, (int64_t)0));
		out.push_back(two(d, (int64_t)0));
		out.push_back(two((int64_t)0, d));
		out.push_back(two(d, d));
		return out;
	}
	if (shp == "triangle") {
		out.push_back(two((int64_t)0, d));
		out.push_back(two(d, (int64_t)0));
		out.push_back(two(2 * d, d));
		return out;
	}
	for (int64_t i = 0; i < count; i++) {
		out.push_back(shp == "horizontal" ? two(i * d, (int64_t)0) : two((int64_t)0, i * d));
	}
	return out;
}

Array DumbMidController::triangle_path(const Array &start, const Array &finish, double speed) {
	const double s0 = start[0], s1 = start[1], f0 = finish[0], f1 = finish[1];
	const double distance = mb::vlength(f0 - s0, f1 - s1);
	const double fractions[3] = { 0.125, 1.0 / 3.0, 1.0 };
	const double durations[3] = { distance / (3.0 * speed), distance * 5.0 / (24.0 * speed), distance / (3.0 * speed) };
	Array out;
	for (int i = 0; i < 3; i++) {
		out.push_back(kv({ { "xmp", int64_t(std::floor((s0 + (f0 - s0) * fractions[i]) / 256.0) * 256.0) },
				{ "ymp", int64_t(std::floor((s1 + (f1 - s1) * fractions[i]) / 256.0) * 256.0) },
				{ "dt", mb::maxi(1, int64_t(durations[i] * 1000.0)) } }));
	}
	return out;
}

Array DumbMidController::shake_path(const Array &origin, int64_t index) {
	const double x = std::floor(F(origin[0]) / 256.0) * 256.0;
	const double y = std::floor(F(origin[1]) / 256.0) * 256.0;
	return two(kv({ { "xmp", int64_t(x - 256.0 - double(index) * 1024.0) }, { "ymp", int64_t(std::floor((y - double(index) * 100.0) / 256.0) * 256.0) },
					   { "dt", (int64_t)50 } }),
			kv({ { "xmp", int64_t(x) }, { "ymp", int64_t(y) }, { "dt", (int64_t)50 } }));
}

void DumbMidController::setup(const Dictionary &p_config, const Array &p_playable_bounds, int64_t p_seed) {
	config = p_config;
	playable_bounds = p_playable_bounds;
	rng->set_seed(p_seed);
}

void DumbMidController::_emit(const char *kind, const Dictionary &values) {
	Dictionary e;
	e["kind"] = kind;
	e["at"] = time;
	e.merge(values, true);
	events.push_back(e);
}

void DumbMidController::emit(const String &kind, const Dictionary &values) {
	Dictionary e;
	e["kind"] = kind;
	e["at"] = time;
	e.merge(values, true);
	events.push_back(e);
}

Array DumbMidController::take_events() {
	Array out = events;
	events = Array();
	return out;
}

Dictionary DumbMidController::remaining_damage() const {
	const double goal = config["piece_damage_gate"];
	Dictionary out;
	for (int64_t n = 0; n < group.size(); n++) {
		out[group[n]] = mb::maxf(0.0, goal - F(Dictionary(parts[group[n]])["damage"]));
	}
	return out;
}

Array DumbMidController::_scatter_velocity() {
	const double s = config["scatter_axis_speed"];
	const double a = s * (rng->randi_range(0, 1) == 0 ? -1.0 : 1.0);
	const double b = s * (rng->randi_range(0, 1) == 0 ? -1.0 : 1.0);
	return mb::pair(a, b);
}

Dictionary DumbMidController::_piece(int64_t identity, int64_t tier, const Array &pos, bool invulnerable) {
	const int64_t sz = SIZES[tier];
	const int64_t hp = I(Array(config["split_hp"])[tier]);
	Array vel;
	if (tier == 0) {
		vel = _scatter_velocity();
	} else {
		const double angle = rng->randf_range(0.0, Math::TAU);
		const Array r = Dictionary(config["fragment_speed_ranges_mp_s"])[String::num_int64(tier)];
		const double speed = rng->randf_range(F(r[0]), F(r[1]));
		vel = mb::pair(mb::cos(angle) * speed, mb::sin(angle) * speed);
	}
	const double protection = tier > 0 ? F(config["fragment_scatter_grace_s"]) : 0.0;
	invulnerable = invulnerable || protection > 0.0;
	Dictionary p = kv({ { "id", identity }, { "tier", tier }, { "pos", pos.duplicate() }, { "size", sz }, { "hp", hp }, { "invulnerable", invulnerable },
			{ "vel", vel }, { "pose", (int64_t)1 }, { "damage", 0.0 }, { "vulnerable_at", protection > 0.0 ? Variant(time + protection) : Variant() } });
	parts[identity] = p;
	_emit("create_piece", kv({ { "identity", identity }, { "tier", tier }, { "pos", pos.duplicate() }, { "invulnerable", invulnerable }, { "hp", hp } }));
	return p;
}

Array DumbMidController::begin() {
	group = Array();
	for (int64_t id : { 20, 21, 22, 23 }) {
		group.push_back(id);
	}
	for (int64_t n = 0; n < group.size(); n++) {
		const double x = rng->randf_range(40000.0, 310000.0);
		const double y = rng->randf_range(-10000.0, 70000.0);
		_piece(I(group[n]), 0, mb::pair(x, y), true);
	}
	_assemble();
	return take_events();
}

void DumbMidController::_shuffle(Array list) {
	for (int64_t i = list.size() - 1; i > 0; i--) {
		const int64_t j = rng->randi_range(0, int32_t(i));
		const Variant t = list[i];
		list[i] = list[j];
		list[j] = t;
	}
}

void DumbMidController::_assemble() {
	state = "assembling";
	stage = group.size();
	_shuffle(group);
	const Array pool = Dictionary(config["shape_pools"])[String::num_int64(stage)];
	shape = pool[rng->randi_range(0, int32_t(pool.size() - 1))];
	offsets = formation(shape, stage);
	int64_t mx = 0, my = 0;
	for (int64_t n = 0; n < offsets.size(); n++) {
		const Array o = offsets[n];
		mx = mb::maxi(mx, I(o[0]));
		my = mb::maxi(my, I(o[1]));
	}
	size = mb::pair(32768.0 + double(mx), 32768.0 + double(my));
	const Array &pb = playable_bounds;
	const double ax = rng->randf_range(F(pb[0]) + 16384.0, F(pb[2]) - F(size[0]) - 16384.0);
	const double ay = rng->randf_range(F(pb[1]) + 8192.0, 40000.0);
	anchor = mb::pair(ax, ay);
	assembly = Dictionary();
	for (int64_t index = 0; index < group.size(); index++) {
		const Variant identity = group[index];
		const Array off = offsets[index];
		put(parts[identity], "invulnerable", true);
		const double delay = cycle == 0 ? F(config["initial_assemble_delay_s"]) : F(config["assemble_first_delay_s"]);
		assembly[identity] = kv({ { "target", mb::pair(ax + F(off[0]), ay + F(off[1])) },
				{ "scheduled", time + delay + double(index) * F(config["assemble_stagger_s"]) }, { "start", Variant() }, { "at", Variant() },
				{ "duration", Variant() } });
		_emit("shield", kv({ { "identity", identity }, { "enabled", true } }));
	}
	until = mb::INF;
}

void DumbMidController::_assembly_motion() {
	const Array keys = assembly.keys();
	for (int64_t n = 0; n < keys.size(); n++) {
		Dictionary plan = assembly[keys[n]];
		Dictionary p = parts[keys[n]];
		const Array target = plan["target"];
		if (is_null(plan["start"])) {
			if (time < F(plan["scheduled"])) {
				continue;
			}
			plan["start"] = Array(p["pos"]).duplicate();
			plan["at"] = time;
			const Array pos = p["pos"];
			const double dist = mb::vlength(F(pos[0]) - F(target[0]), F(pos[1]) - F(target[1]));
			const int64_t ms = mb::maxi(1, int64_t(dist / F(config["assemble_speed"]) * 1000.0));
			plan["duration"] = double(ms) / 1000.0;
			Array points;
			points.push_back(kv({ { "xmp", roundi(F(target[0])) }, { "ymp", roundi(F(target[1])) }, { "dt", ms } }));
			_emit("assembly_path", kv({ { "identity", keys[n] }, { "start", plan["start"] }, { "points", points } }));
		}
		p["pose"] = (int64_t)1;
		const double f = mb::minf(1.0, (time - F(plan["at"])) / F(plan["duration"]));
		const Array start = plan["start"];
		p["pos"] = mb::pair(F(start[0]) + (F(target[0]) - F(start[0])) * f, F(start[1]) + (F(target[1]) - F(start[1])) * f);
	}
	bool all_started = true;
	double latest = 0.0;
	const Array plans = assembly.values();
	for (int64_t n = 0; n < plans.size(); n++) {
		const Dictionary plan2 = plans[n];
		if (is_null(plan2["start"])) {
			all_started = false;
		} else {
			latest = mb::maxf(latest, F(plan2["at"]) + F(plan2["duration"]));
		}
	}
	if (all_started) {
		until = latest + F(config["assemble_settle_s"]);
	}
	if (time >= until) {
		_activate();
	}
}

void DumbMidController::_activate() {
	state = "active";
	active_start = time;
	const double duration = cycle == 0 ? F(config["introduction_active_s"]) : F(config["active_s"]);
	until = time + duration;
	direction = F(player[0]) >= F(anchor[0]) + F(size[0]) / 2.0 ? 1 : -1;
	const double sp = config["speed"];
	const double vy = sp * (rng->randi_range(0, 1) == 0 ? -1.0 : 1.0);
	velocity = mb::pair(double(direction) * sp, vy);
	mode = "lead";
	mode_until = time + (shape == "triangle" ? 3.0 : 2.1);
	home_y = anchor[1];
	jump_vy = 0.0;
	attacks = 0;
	fall_vy = 0.0;
	first_drop = true;
	for (int64_t n = 0; n < group.size(); n++) {
		Dictionary p = parts[group[n]];
		p["invulnerable"] = false;
		p["damage"] = 0.0;
		p["hp"] = I(config["piece_damage_gate"]);
		_emit("shield", kv({ { "identity", group[n] }, { "enabled", false } }));
		_emit("hp", kv({ { "identity", group[n] }, { "value", p["hp"] } }));
	}
}

Array DumbMidController::_sweep(Array pos, const Array &sz, Array vel, double dt, bool bounce) const {
	double remaining = dt;
	pos = pos.duplicate();
	vel = vel.duplicate();
	Dictionary hit;
	for (int n = 0; n < 6; n++) {
		const Array end = mb::pair(F(pos[0]) + F(vel[0]) * remaining, F(pos[1]) + F(vel[1]) * remaining);
		Array contacts;
		for (int64_t m = 0; m < geometry.size(); m++) {
			const Variant c = sweep_contact(pos, end, sz, geometry[m]);
			if (!is_null(c)) {
				contacts.push_back(c);
			}
		}
		if (contacts.is_empty()) {
			pos = end;
			break;
		}
		double fraction = mb::INF;
		for (int64_t m = 0; m < contacts.size(); m++) {
			fraction = mb::minf(fraction, F(Array(contacts[m])[0]));
		}
		Dictionary axes;
		for (int64_t m = 0; m < contacts.size(); m++) {
			const Array c3 = contacts[m];
			if (std::fabs(F(c3[0]) - fraction) < 1e-8) {
				const Array list = c3[1];
				for (int64_t k = 0; k < list.size(); k++) {
					axes[list[k]] = true;
				}
			}
		}
		pos = mb::pair(F(pos[0]) + (F(end[0]) - F(pos[0])) * fraction, F(pos[1]) + (F(end[1]) - F(pos[1])) * fraction);
		const Array ak = axes.keys();
		for (int64_t k = 0; k < ak.size(); k++) {
			const int64_t axis = ak[k];
			hit[axis] = true;
			vel[axis] = bounce ? -F(vel[axis]) : 0.0;
			if (F(vel[axis]) != 0.0) {
				pos[axis] = F(pos[axis]) + (F(vel[axis]) > 0.0 ? 0.001 : -0.001);
			}
		}
		remaining *= 1.0 - fraction;
		if (remaining < 1e-9) {
			break;
		}
	}
	return three(pos, vel, hit);
}

void DumbMidController::_triangle_travel() {
	const Array &pb = playable_bounds;
	const Array target = mb::pair(rng->randf_range(F(pb[0]) + 16384.0, F(pb[2]) - F(size[0]) - 16384.0), home_y);
	travel_start = anchor.duplicate();
	travel_at = time;
	travel_points = triangle_path(anchor, target, F(config["triangle_cruise_speed"]));
	travel_duration = 0.0;
	for (int64_t n = 0; n < travel_points.size(); n++) {
		travel_duration += F(Dictionary(travel_points[n])["dt"]) / 1000.0;
	}
	mode = "triangle_move";
	drop_at = Variant();
	_emit("triangle_path", kv({ { "start", anchor.duplicate() }, { "points", travel_points }, { "members", group.duplicate() },
								   { "offsets", offsets.duplicate(true) } }));
}

void DumbMidController::_formation_motion(double dt) {
	const double speed = config["speed"];
	int64_t pose = 3;
	if (shape == "square" || (shape == "triangle" && mode == "lead")) {
		const Array r = _sweep(anchor, size, velocity, dt);
		anchor = r[0];
		velocity = r[1];
		direction = F(velocity[0]) > 0.0 ? 1 : -1;
		if (shape == "triangle" && time >= mode_until) {
			_triangle_travel();
		}
	} else if (shape == "triangle") {
		pose = 1;
		if (mode == "triangle_pause" && !is_null(drop_at) && time >= F(drop_at)) {
			const Array dc = config["triangle_drop_count"];
			const int64_t count = rng->randi_range(int32_t(I(dc[0])), int32_t(I(dc[1])));
			_emit("balls", kv({ { "count", count }, { "x", anchor[0] }, { "y", F(anchor[1]) + 24576.0 }, { "width", size[0] } }));
			attacks += 1;
			drop_at = Variant();
		}
		if (mode == "triangle_pause" && time >= mode_until) {
			_triangle_travel();
		}
		if (mode == "triangle_move") {
			const double elapsed = time - travel_at;
			anchor = DumbBossController::motion_position(travel_start, kv({ { "waypoint", kv({ { "points", travel_points } }) } }), elapsed);
			if (elapsed >= travel_duration) {
				mode = "triangle_pause";
				mode_until = time + F(config["triangle_pause_s"]);
				drop_at = time + F(config["triangle_drop_delay_s"]);
			}
		}
	} else if (shape == "horizontal") {
		if (mode == "lead") {
			const Array r2 = _sweep(anchor, size, mb::pair(double(direction) * speed, 0.0), dt, false);
			anchor = r2[0];
			pose = 2;
			if (Dictionary(r2[2]).has(0)) {
				direction *= -1;
				mode = "pause";
				mode_until = time + F(config["horizontal_repeat_pause_s"]);
			} else if (time >= mode_until) {
				mode = "pause";
				mode_until = time + F(first_drop ? config["horizontal_first_pause_s"] : config["horizontal_repeat_pause_s"]);
			}
		} else if (mode == "pause") {
			pose = 1;
			if (time >= mode_until) {
				mode = "fall";
				fall_vy = 0.0;
				first_drop = false;
			}
		} else if (mode == "fall") {
			const double terminal = config["terminal_speed"];
			const double gravity = config["gravity"];
			const double v = mb::minf(terminal, fall_vy + 0.5 * gravity * dt);
			fall_vy = mb::minf(terminal, fall_vy + gravity * dt);
			const Array r3 = _sweep(anchor, size, mb::pair(0.0, v), dt, false);
			anchor = r3[0];
			if (Dictionary(r3[2]).has(1)) {
				mode = "ground";
				mode_until = time + F(config["horizontal_ground_windup_s"]);
				rise_target = mb::maxf(F(playable_bounds[1]), F(anchor[1]) - F(config["horizontal_rise_height"]));
				_emit("sound", kv({ { "name", "dumb.bettysquash" } }));
			}
		} else if (mode == "ground") {
			pose = 1;
			if (time >= mode_until) {
				mode = "rise";
			}
		} else if (mode == "rise") {
			anchor[1] = mb::maxf(rise_target, F(anchor[1]) - speed * dt);
			if (F(anchor[1]) <= rise_target) {
				attacks += 1;
				mode = "air_pause";
				mode_until = time + 0.15;
			}
		} else if (mode == "air_pause") {
			pose = 1;
			if (time >= mode_until) {
				const Array tr = config["horizontal_traverse_s"];
				mode = "lead";
				mode_until = time + rng->randf_range(F(tr[0]), F(tr[1]));
			}
		}
	} else {
		if (mode == "lead") {
			const Array r4 = _sweep(anchor, size, mb::pair(0.0, F(velocity[1])), dt);
			anchor = r4[0];
			velocity = r4[1];
			if (time >= mode_until) {
				mode = "pause";
				mode_until = time + rng->randf_range(1.0, 1.5);
			}
		} else if (mode == "pause") {
			pose = 1;
			if (time >= mode_until) {
				mode = "hop";
				jump_vy = -F(config["jump_speed"]);
				_emit("sound", kv({ { "name", "dumb.bettypogo" } }));
			}
		} else if (mode == "hop") {
			jump_vy = mb::minf(F(config["terminal_speed"]), jump_vy + F(config["gravity"]) * dt);
			const double before_vy = jump_vy;
			const Array r5 = _sweep(anchor, size, mb::pair(double(direction) * speed, jump_vy), dt, false);
			anchor = r5[0];
			const Dictionary hit = r5[2];
			if (hit.has(0)) {
				direction *= -1;
			}
			if (hit.has(1)) {
				if (before_vy > 0.0) {
					jump_vy = -F(config["jump_speed"]);
					_emit("sound", kv({ { "name", "dumb.bettypogo" } }));
					attacks += 1;
				} else {
					jump_vy = 0.0;
				}
			}
		}
	}
	for (int64_t k = 0; k < group.size(); k++) {
		Dictionary p = parts[group[k]];
		const Array off = offsets[k];
		p["pos"] = mb::pair(F(anchor[0]) + F(off[0]), F(anchor[1]) + F(off[1]));
		p["pose"] = pose;
	}
}

bool DumbMidController::_can_finish_attack() const {
	if (time < until) {
		return false;
	}
	if (attacks < I(Dictionary(config["minimum_attacks"]).get(shape, (int64_t)0))) {
		return false;
	}
	if (shape == "horizontal" && mode != "lead" && mode != "air_pause") {
		return false;
	}
	if (shape == "triangle" && (mode != "triangle_pause" || !is_null(drop_at))) {
		return false;
	}
	const double x = anchor[0];
	const double y = anchor[1];
	const double w = size[0];
	const double h = size[1];
	const double floor_clearance = config["split_floor_clearance"];
	if (y + h > F(playable_bounds[3]) - floor_clearance) {
		return false;
	}
	double clearance = 100000.0;
	bool found = false;
	for (int64_t n = 0; n < geometry.size(); n++) {
		const Array s = geometry[n];
		const double s0 = s[0], s1 = s[1], s2 = s[2];
		if (x + w > s0 && x < s0 + s2 && s1 >= y + h - 1.0) {
			clearance = !found ? (s1 - y - h) : mb::minf(clearance, s1 - y - h);
			found = true;
		}
	}
	return clearance >= floor_clearance;
}

void DumbMidController::_scatter() {
	const Dictionary rem = remaining_damage();
	bool ready = !rem.is_empty();
	const Array vals = rem.values();
	for (int64_t n = 0; n < vals.size(); n++) {
		if (F(vals[n]) != 0.0) {
			ready = false;
		}
	}
	Array detached;
	if (ready) {
		if (group.size() == 2) {
			detached = group.duplicate();
		} else {
			detached.push_back(group[rng->randi_range(0, int32_t(group.size() - 1))]);
		}
		for (int64_t n = 0; n < detached.size(); n++) {
			const Variant identity = detached[n];
			group.erase(identity);
			Dictionary p = parts[identity];
			p["invulnerable"] = false;
			p["hp"] = (int64_t)2100;
			fragments[identity] = true;
			_emit("shield", kv({ { "identity", identity }, { "enabled", false } }));
			_emit("hp", kv({ { "identity", identity }, { "value", (int64_t)2100 } }));
		}
	}
	cycle += 1;
	for (int64_t n = 0; n < group.size(); n++) {
		put(parts[group[n]], "invulnerable", true);
		_emit("shield", kv({ { "identity", group[n] }, { "enabled", true } }));
	}
	Array all = detached.duplicate();
	all.append_array(group);
	for (int64_t n = 0; n < all.size(); n++) {
		put(parts[all[n]], "vel", _scatter_velocity());
	}
	state = !group.is_empty() ? "scatter" : "fragments";
	until = time + F(config["scatter_s"]);
}

void DumbMidController::damage_piece(int64_t identity, int64_t value) {
	const Variant pv = parts.get(identity, Variant());
	if (is_null(pv) || truthy(Dictionary(pv)["invulnerable"]) || value <= 0) {
		return;
	}
	Dictionary p = pv;
	if (group.has(identity)) {
		const double goal = config["piece_damage_gate"];
		const double before = p["damage"];
		p["damage"] = mb::minf(goal, before + double(value));
		if (F(p["damage"]) < goal) {
			p["hp"] = int64_t(goal - F(p["damage"]));
		} else {
			p["hp"] = I(config["depleted_native_hp"]);
		}
		_emit("hp", kv({ { "identity", identity }, { "value", p["hp"] } }));
		return;
	}
	p["hp"] = I(p["hp"]) - value;
	if (I(p["hp"]) > 0) {
		_emit("hp", kv({ { "identity", identity }, { "value", p["hp"] } }));
		return;
	}
	parts.erase(identity);
	fragments.erase(identity);
	_emit("destroy_piece", kv({ { "identity", identity } }));
	const int64_t tier = p["tier"];
	if (tier < 2) {
		const int64_t count = I(Array(config["split_counts"])[tier]);
		const int64_t newtier = tier + 1;
		const int64_t sz = SIZES[newtier];
		const Array pos = p["pos"];
		for (int64_t n = 0; n < count; n++) {
			next_id += 1;
			const double offset = (F(p["size"]) - double(sz)) / 2.0;
			const Dictionary child = _piece(next_id, newtier, mb::pair(F(pos[0]) + offset, F(pos[1]) + offset));
			fragments[child["id"]] = true;
		}
		if (tier == 0) {
			_emit("sound", kv({ { "name", "dumb.bettysplit" } }));
		}
	}
	_emit("piece_killed", kv({ { "identity", identity }, { "tier", tier }, { "position", Array(p["pos"]).duplicate() }, { "size", p["size"] } }));
}

Array DumbMidController::step(double dt, const Variant &target, const Array &geo) {
	if (!is_null(target)) {
		player = target;
	}
	if (!geo.is_empty()) {
		geometry = geo;
	}
	const double end = time + dt;
	while (time < end - 1e-9) {
		const double tick = mb::minf(1.0 / 120.0, end - time);
		time += tick;
		{
			const Array list = parts.values();
			for (int64_t n = 0; n < list.size(); n++) {
				Dictionary p = list[n];
				if (!is_null(p["vulnerable_at"]) && time >= F(p["vulnerable_at"])) {
					p["vulnerable_at"] = Variant();
					p["invulnerable"] = false;
					_emit("shield", kv({ { "identity", p["id"] }, { "enabled", false } }));
				}
			}
		}
		Array waiting;
		if (state == "assembling" && cycle > 0) {
			for (int64_t n = 0; n < group.size(); n++) {
				if (is_null(Dictionary(assembly[group[n]])["start"])) {
					waiting.push_back(group[n]);
				}
			}
		}
		Array movers = fragments.keys();
		movers.append_array(state == "scatter" ? group : waiting);
		for (int64_t n = 0; n < movers.size(); n++) {
			if (!parts.has(movers[n])) {
				continue;
			}
			Dictionary p2 = parts[movers[n]];
			const Array r = _sweep(p2["pos"], two(p2["size"], p2["size"]), p2["vel"], tick);
			p2["pos"] = r[0];
			p2["vel"] = r[1];
			const Array vel = p2["vel"];
			p2["pose"] = std::fabs(F(vel[0])) > std::fabs(F(vel[1])) ? (int64_t)2 : (int64_t)3;
		}
		if (state == "assembling") {
			_assembly_motion();
		} else if (state == "active") {
			_formation_motion(tick);
			if (_can_finish_attack()) {
				state = "shake";
				until = time + F(config["shake_s"]);
				shake_start = time;
				shake_index = 0;
				shake_at = time;
				shake_points = Variant();
			}
		} else if (state == "shake") {
			if (shake_index < I(config["shake_pulses"]) && time >= shake_at) {
				shake_points = shake_path(anchor, shake_index);
				const Array &pb = playable_bounds;
				const Array sp = shake_points;
				for (int64_t n = 0; n < sp.size(); n++) {
					Dictionary point = sp[n];
					point["xmp"] = int64_t(mb::maxf(F(pb[0]), mb::minf(F(pb[2]) - F(size[0]), F(point["xmp"]))));
					point["ymp"] = int64_t(mb::maxf(F(pb[1]), mb::minf(F(pb[3]) - F(size[1]), F(point["ymp"]))));
				}
				shake_move_at = time;
				_emit("shake_path", kv({ { "start", anchor.duplicate() }, { "points", shake_points }, { "members", group.duplicate() },
											{ "offsets", offsets.duplicate(true) } }));
				shake_index += 1;
				shake_at = shake_start + double(shake_index) * F(config["shake_s"]) / F(config["shake_pulses"]);
			}
			if (!is_null(shake_points)) {
				const Array pos = DumbBossController::motion_position(anchor, kv({ { "waypoint", kv({ { "points", shake_points } }) } }), time - shake_move_at);
				for (int64_t k = 0; k < group.size(); k++) {
					Dictionary p = parts[group[k]];
					const Array off = offsets[k];
					p["pos"] = mb::pair(F(pos[0]) + F(off[0]), F(pos[1]) + F(off[1]));
					p["pose"] = (int64_t)1;
				}
			}
			if (time >= until) {
				_scatter();
			}
		} else if (state == "scatter" && time >= until) {
			_assemble();
		}
		if (state == "fragments" && fragments.is_empty()) {
			state = "done";
			complete = true;
			_emit("complete");
		}
	}
	return take_events();
}

Dictionary DumbMidController::status() const {
	return kv({ { "state", state }, { "time", time }, { "formation", shape }, { "big_sections", group.size() }, { "cycle", cycle },
			{ "fragments", fragments.size() }, { "complete", complete } });
}

void DumbMidController::_bind_methods() {
	ClassDB::bind_static_method("DumbMidController", D_METHOD("sweep_contact", "start", "end", "size", "rect"), &DumbMidController::sweep_contact);
	ClassDB::bind_static_method("DumbMidController", D_METHOD("formation", "shp", "count"), &DumbMidController::formation);
	ClassDB::bind_static_method("DumbMidController", D_METHOD("triangle_path", "start", "finish", "speed"), &DumbMidController::triangle_path,
			DEFVAL(78125.0));
	ClassDB::bind_static_method("DumbMidController", D_METHOD("shake_path", "origin", "index"), &DumbMidController::shake_path);
	ClassDB::bind_method(D_METHOD("setup", "config", "playable_bounds", "seed"), &DumbMidController::setup);
	ClassDB::bind_method(D_METHOD("emit", "kind", "values"), &DumbMidController::emit, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("take_events"), &DumbMidController::take_events);
	ClassDB::bind_method(D_METHOD("remaining_damage"), &DumbMidController::remaining_damage);
	ClassDB::bind_method(D_METHOD("begin"), &DumbMidController::begin);
	ClassDB::bind_method(D_METHOD("damage_piece", "identity", "value"), &DumbMidController::damage_piece);
	ClassDB::bind_method(D_METHOD("step", "dt", "target", "geo"), &DumbMidController::step);
	ClassDB::bind_method(D_METHOD("status"), &DumbMidController::status);
	MB_BIND(DumbMidController, DICTIONARY, config)
	MB_BIND(DumbMidController, OBJECT, rng)
	MB_BIND(DumbMidController, FLOAT, time)
	MB_BIND(DumbMidController, STRING, state)
	MB_BIND(DumbMidController, ARRAY, events)
	MB_BIND(DumbMidController, DICTIONARY, parts)
	MB_BIND(DumbMidController, ARRAY, group)
	MB_BIND(DumbMidController, DICTIONARY, fragments)
	MB_BIND(DumbMidController, INT, cycle)
	MB_BIND(DumbMidController, INT, stage)
	MB_BIND(DumbMidController, FLOAT, until)
	MB_BIND(DumbMidController, INT, next_id)
	MB_BIND(DumbMidController, ARRAY, player)
	MB_BIND(DumbMidController, STRING, shape)
	MB_BIND(DumbMidController, ARRAY, geometry)
	MB_BIND(DumbMidController, BOOL, complete)
	MB_BIND(DumbMidController, ARRAY, offsets)
	MB_BIND(DumbMidController, ARRAY, size)
	MB_BIND(DumbMidController, ARRAY, anchor)
	MB_BIND(DumbMidController, DICTIONARY, assembly)
	MB_BIND(DumbMidController, FLOAT, active_start)
	MB_BIND(DumbMidController, INT, direction)
	MB_BIND(DumbMidController, ARRAY, velocity)
	MB_BIND(DumbMidController, STRING, mode)
	MB_BIND(DumbMidController, FLOAT, mode_until)
	MB_BIND(DumbMidController, FLOAT, home_y)
	MB_BIND(DumbMidController, FLOAT, jump_vy)
	MB_BIND(DumbMidController, INT, attacks)
	MB_BIND(DumbMidController, FLOAT, fall_vy)
	MB_BIND(DumbMidController, BOOL, first_drop)
	MB_BIND(DumbMidController, FLOAT, rise_target)
	MB_BIND(DumbMidController, ARRAY, travel_start)
	MB_BIND(DumbMidController, FLOAT, travel_at)
	MB_BIND(DumbMidController, ARRAY, travel_points)
	MB_BIND(DumbMidController, FLOAT, travel_duration)
	MB_BIND_VAR(DumbMidController, drop_at)
	MB_BIND(DumbMidController, FLOAT, shake_start)
	MB_BIND(DumbMidController, INT, shake_index)
	MB_BIND(DumbMidController, FLOAT, shake_at)
	MB_BIND_VAR(DumbMidController, shake_points)
	MB_BIND(DumbMidController, FLOAT, shake_move_at)
}
