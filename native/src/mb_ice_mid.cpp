// IceMidMission's pack and controller (game/scripts/missions/ice_mid.gd) in
// native code: lane MB module MB1. See mb_ice_mid.h. Each function follows
// the script's of the same name, statement for statement; r4's units
// (client px, seconds) as the script keeps them.

#include "mb_ice_mid.h"

#include "gds_rules.h"

#include <godot_cpp/core/class_db.hpp>

#include <algorithm>
#include <vector>

using namespace godot;

namespace {

constexpr double STEP = 1.0 / 120.0;

Dictionary boss_params(const Dictionary &entities) { return entities["boss"]; }
Dictionary fire_params(const Dictionary &entities) { return entities["fire"]; }
Dictionary sounds(const Dictionary &entities) { return entities["sounds"]; }

// Pack._terrain
void terrain(Dictionary &out, int64_t &oid, const char *vid, int64_t x, int64_t y, int64_t w, int64_t h) {
	oid += 1;
	const bool wall = String(vid) == "ice.wall";
	Dictionary t;
	t["vid"] = vid;
	t["xmp"] = x * 256;
	t["ymp"] = y * 256;
	t["wmp"] = w * 256;
	t["hmp"] = h * 256;
	t["terraintype"] = (int64_t)(wall ? 1 : 2);
	t["draw"] = true;
	t["z"] = (int64_t)60;
	t["isinternal"] = !wall;
	t["boundsworld"] = wall;
	out[String::num_int64(oid)] = t;
}

void merge_into(Dictionary &out, const char *key, const Dictionary &values) {
	Dictionary d = out[key];
	d.merge(values, true);
}

} // namespace

IceMidController::IceMidController() {
	rng.instantiate();
	until = mb::INF;
	state = "waiting";
	next_id = 20000;
	phase = 1;
	started_at = -1.0;
	phase_started = -1.0;
}

Variant IceMidController::generate(const Dictionary &base, int64_t seed) const {
	static const char *const KEEP[] = { "9", "10", "37", "38", "39" };
	for (const char *k : KEEP) {
		if (!base.has(k) || !gds::is_dict(base[k])) {
			return Variant();
		}
	}
	Ref<RandomNumberGenerator> r;
	r.instantiate();
	r->set_seed(seed);
	Dictionary out;
	for (const char *k : KEEP) {
		out[k] = mb::ints(Dictionary(base[k]).duplicate(true));
	}
	static const std::vector<std::vector<int64_t>> CHOICES = { { 288, 288, 128 }, { 288, 288, 288 }, { 288, 288, 288, 288 } };
	const std::vector<int64_t> &widths = CHOICES[r->randi_range(0, 2)];
	int64_t oid = 100;
	int64_t x = 832;
	terrain(out, oid, "ice.wall", 384, 0, 64, 1344);
	terrain(out, oid, "ice.ledge", 800, 1120, 32, 32);
	for (int64_t y : { 480, 640, 800, 960 }) {
		terrain(out, oid, "ice.ledge", 448, y, 384, 32);
	}
	Array omitted;
	static const int64_t ROWS[] = { 480, 640, 800, 960, 1120 };
	for (int64_t w : widths) {
		int64_t gap = ROWS[r->randi_range(0, 4)];
		if (!omitted.is_empty() && int64_t(omitted[omitted.size() - 1]) == gap) {
			std::vector<int64_t> others;
			for (int64_t v : ROWS) {
				if (v != gap) {
					others.push_back(v);
				}
			}
			gap = others[r->randi_range(0, int64_t(others.size()) - 1)];
		}
		omitted.push_back(gap);
		for (int64_t y : ROWS) {
			if (y != gap) {
				terrain(out, oid, "ice.ledge", x, y, w, 32);
			}
		}
		x += w;
	}
	const int64_t right = x + 320;
	for (int64_t y : ROWS) {
		terrain(out, oid, "ice.ledge", x, y, 320, 32);
	}
	terrain(out, oid, "ice.wall", 448, 1280, right - 448, 64);
	terrain(out, oid, "ice.wall", 448, 0, right + 384 - 448, 64);
	terrain(out, oid, "ice.wall", right, 448, 64, 896);
	terrain(out, oid, "ice.wall", right + 64, 448, 320, 64);
	terrain(out, oid, "ice.wall", right + 320, 64, 64, 384);
	{
		Dictionary m;
		m["xmp"] = (right + 160) * 256;
		m["ymp"] = (int64_t)(224 * 256);
		m["interact"] = (int64_t)0;
		merge_into(out, "37", m);
	}
	{
		Dictionary m;
		m["xmp"] = (right + 172) * 256;
		m["ymp"] = (int64_t)(448 * 256);
		merge_into(out, "38", m);
	}
	{
		Dictionary m;
		m["xmp"] = (right - 256) * 256;
		m["ymp"] = (int64_t)(816 * 256);
		m["pose"] = (int64_t)4;
		m["hitpoints"] = (int64_t)1000;
		m["removetype"] = (int64_t)0;
		m["soundprefix"] = "ice.crossbeast";
		merge_into(out, "39", m);
	}
	Array rows;
	for (int64_t y : ROWS) {
		rows.push_back(y);
	}
	Array middle;
	for (int64_t w : widths) {
		middle.push_back(w);
	}
	Dictionary sc;
	sc["left"] = (int64_t)448;
	sc["right"] = right;
	sc["floor"] = (int64_t)1280;
	sc["top"] = (int64_t)64;
	sc["boss_id"] = (int64_t)39;
	sc["spawn_id"] = (int64_t)10;
	sc["exit_id"] = (int64_t)37;
	sc["rows"] = rows;
	sc["middle_widths"] = middle;
	sc["missing_rows"] = omitted;
	sc["seed"] = seed;
	Array result;
	result.push_back(out);
	result.push_back(sc);
	result.push_back(oid);
	return result;
}

Array IceMidController::index(const Dictionary &room_templates, const Dictionary &room_scene) const {
	Array s, l;
	const Array values = room_templates.values();
	for (int64_t n = 0; n < values.size(); n++) {
		const Dictionary p = values[n];
		const int64_t type = int64_t(p.get("terraintype", (int64_t)0));
		if (type == 1) {
			s.push_back(mb::rect(p));
		} else if (type == 2) {
			l.push_back(mb::rect(p));
		}
	}
	Dictionary r;
	const Array rows = room_scene["rows"];
	Array both = s.duplicate();
	both.append_array(l);
	for (int64_t n = 0; n < both.size(); n++) {
		const Array rc = both[n];
		const double y = rc[0 + 1];
		if (rows.has(int64_t(y)) || int64_t(y) == 1280) {
			const int64_t key = int64_t(mb::round(y));
			if (!r.has(key)) {
				r[key] = Array();
			}
			Array(r[key]).push_back(mb::pair(double(rc[0]), double(rc[0]) + double(rc[2])));
		}
	}
	const Array keys = r.keys();
	for (int64_t n = 0; n < keys.size(); n++) {
		const Array spans = r[keys[n]];
		std::vector<std::pair<double, double>> v;
		for (int64_t m = 0; m < spans.size(); m++) {
			const Array sp = spans[m];
			v.emplace_back(double(sp[0]), double(sp[1]));
		}
		std::sort(v.begin(), v.end(), [](const auto &a, const auto &b) { return a.first < b.first || (a.first == b.first && a.second < b.second); });
		std::vector<std::pair<double, double>> merged;
		for (const auto &sp : v) {
			if (!merged.empty() && sp.first <= merged.back().second) {
				merged.back() = { merged.back().first, mb::maxf(sp.second, merged.back().second) };
			} else {
				merged.push_back(sp);
			}
		}
		Array out;
		for (const auto &sp : merged) {
			out.push_back(mb::pair(sp.first, sp.second));
		}
		r[keys[n]] = out;
	}
	Array result;
	result.push_back(s);
	result.push_back(l);
	result.push_back(r);
	return result;
}

void IceMidController::setup(const Dictionary &p_templates, const Dictionary &p_entities, const Dictionary &p_scene, const Array &p_solids,
		const Array &p_ledges, const Dictionary &p_runs, const Dictionary &p_dynamic, int64_t p_seed, const Callable &p_players_script) {
	templates = p_templates;
	entities = p_entities;
	scene = p_scene;
	solids = p_solids;
	ledges = p_ledges;
	runs = p_runs;
	dynamic = p_dynamic;
	seed_value = p_seed;
	players_script = p_players_script;
	prepare();
}

void IceMidController::prepare() {
	rng->set_seed(seed_value);
	time = 0.0;
	remainder = 0.0;
	state = "waiting";
	players = Dictionary();
	events = Array();
	actors = Dictionary();
	rays = Array();
	retired = Dictionary();
	next_id = 20000;
	const Array r = mb::rect(templates["39"]);
	boss = Dictionary();
	boss["id"] = (int64_t)39;
	boss["pos"] = mb::pair(r[0], r[1]);
	boss["size"] = mb::pair(224.0, 144.0);
	boss["facing"] = (int64_t)180;
	boss["pose"] = (int64_t)4;
	damage = 0.0;
	started_at = -1.0;
	phase = 1;
	phase_started = -1.0;
	phase_history = Array();
	shots = 0;
	volleys = 0;
	splits = 0;
	pending = Array();
	next_sync = 0.0;
	until = mb::INF;
}

void IceMidController::emit(const String &kind, const Dictionary &fields) {
	Dictionary e = fields.duplicate(true);
	e["kind"] = kind;
	e["at"] = time;
	events.push_back(e);
}

Array IceMidController::drain() {
	Array out = events;
	events = Array();
	return out;
}

void IceMidController::set_players(const Dictionary &all) {
	// every entry read first: one the script would stop on leaves it to the
	// script, from the start
	const Array keys = all.keys();
	for (int64_t n = 0; n < keys.size(); n++) {
		const Variant pv = all[keys[n]];
		if (!gds::is_dict(pv)) {
			players_script.call(this, all);
			return;
		}
		const Dictionary pl = pv;
		const Variant alive = pl.get("alive", true);
		if (!gds::bool_ok(alive)) {
			players_script.call(this, all);
			return;
		}
		if (bool(alive) && pl.has("center")) {
			const Variant c = pl["center"];
			if (!gds::is_array(c) || Array(c).size() < 2 || !gds::num_ok(Array(c)[0]) || !gds::num_ok(Array(c)[1])) {
				players_script.call(this, all);
				return;
			}
		}
	}
	players = Dictionary();
	for (int64_t n = 0; n < keys.size(); n++) {
		const Dictionary pl = all[keys[n]];
		if (bool(pl.get("alive", true)) && pl.has("center")) {
			const Array c = pl["center"];
			players[keys[n]] = mb::pair(gds::as_float(c[0]) / 256.0, gds::as_float(c[1]) / 256.0);
		}
	}
}

void IceMidController::start() {
	if (state == "waiting" && !players.is_empty()) {
		started_at = time;
		phase_started = time;
		_state("walk");
		_emit("start");
	}
}

void IceMidController::_pose(int64_t pose) {
	if (int64_t(boss["pose"]) != pose) {
		boss["pose"] = pose;
		Dictionary values;
		values["POSE"] = pose;
		Dictionary f;
		f["id"] = (int64_t)39;
		f["values"] = values;
		_emit("props", f);
	}
}

void IceMidController::_state(const String &s) {
	state = s;
	int64_t pose = 4;
	if (s == "walk") {
		pose = 5;
	} else if (s == "attack") {
		pose = 4;
	} else if (s == "up") {
		pose = 3;
	} else if (s == "down") {
		pose = 1;
	} else if (s == "land") {
		pose = 4;
	}
	_pose(pose);
	Dictionary f;
	f["state"] = s;
	f["pos"] = boss["pos"];
	f["facing"] = boss["facing"];
	_emit("state", f);
}

Array IceMidController::_support(double y, double x) const {
	if (std::isnan(x)) {
		x = Array(boss["pos"])[0];
	}
	const Variant spans = runs.get(int64_t(mb::round(y)), Array());
	const Array list = spans;
	for (int64_t n = 0; n < list.size(); n++) {
		const Array span = list[n];
		if (double(span[0]) - 0.01 <= x && x + 224.0 <= double(span[1]) + 0.01) {
			return span;
		}
	}
	return Array();
}

Dictionary IceMidController::_vertical_options() const {
	const Array pos = boss["pos"];
	const double x = pos[0];
	const double y = pos[1];
	const double feet = y + 144.0;
	Dictionary result;
	result["walk"] = Variant();
	for (const char *mode : { "up", "down" }) {
		const bool up = String(mode) == "up";
		const double destination = up ? feet - 160.0 : feet + 160.0;
		if (_support(destination, NAN).is_empty()) {
			continue;
		}
		const double rx = x, ry = mb::minf(y, destination - 144.0), rw = 224.0, rh = std::fabs(destination - feet) + 144.0;
		bool blocked = false;
		for (int64_t n = 0; n < solids.size(); n++) {
			if (mb::overlap(rx, ry, rw, rh, solids[n])) {
				blocked = true;
				break;
			}
		}
		if (!blocked) {
			result[mode] = destination;
		} else if (!up && int64_t(destination) == int64_t(scene["floor"])) {
			result[mode] = destination;
		}
	}
	return result;
}

void IceMidController::_choose_move() {
	const Dictionary options = _vertical_options();
	const Array keys = options.keys();
	const String mode = keys[rng->randi_range(0, int32_t(keys.size() - 1))];
	Dictionary f;
	f["choice"] = mode;
	f["available"] = keys;
	_emit("choice", f);
	if (mode == "walk") {
		_state("walk");
	} else {
		landing_y = double(options[mode]) - 144.0;
		vertical_v = mode == "up" ? -double(boss_params(entities)["jump_v_px_s"]) : 0.0;
		_state(mode);
	}
}

void IceMidController::_edge_attack() {
	boss["facing"] = int64_t(boss["facing"]) == 0 ? (int64_t)180 : (int64_t)0;
	{
		Dictionary values;
		values["FACING"] = boss["facing"];
		Dictionary f;
		f["id"] = (int64_t)39;
		f["values"] = values;
		_emit("props", f);
	}
	_state("attack");
	volleys += 1;
	const Dictionary p = boss_params(entities);
	until = time + double(p["attack_s"]);
	pending = Array();
	for (int64_t n = 0; n < 3; n++) {
		pending.push_back(time + double(p["first_shot_s"]) + double(n) * double(p["shot_gap_s"]));
	}
	Dictionary f;
	f["count"] = (int64_t)3;
	_emit("volley", f);
}

Dictionary IceMidController::_new(const char *vid, double x, double y, const Dictionary &fields) {
	next_id += 1;
	// IceMidMission.dyn(vid): ints of a copy of the dynamic template; only
	// its rect and lifetime are read, both through int()
	const Dictionary t = dynamic.get(vid, Dictionary());
	const Array r = mb::rect(t);
	Dictionary actor;
	actor["id"] = next_id;
	actor["vid"] = vid;
	actor["pos"] = mb::pair(x, y);
	actor["size"] = mb::pair(r[2], r[3]);
	actor["facing"] = (int64_t)0;
	actor["pose"] = (int64_t)1;
	actor["born"] = time;
	actor["expiry"] = time + double(int64_t(t.get("lifetime", (int64_t)0))) / 1000.0;
	actor["kind"] = "fire";
	actor.merge(fields, true);
	actors[actor["id"]] = actor;
	Dictionary f;
	f["actor"] = actor;
	_emit("create", f);
	return actor;
}

void IceMidController::_remove(Dictionary actor, const String &reason) {
	if (retired.has(actor["id"])) {
		return;
	}
	retired[actor["id"]] = true;
	actors.erase(actor["id"]);
	Dictionary f;
	f["actor"] = actor;
	f["reason"] = reason;
	_emit("remove", f);
}

void IceMidController::_throw() {
	const Dictionary p = fire_params(entities);
	const Array bpos = boss["pos"];
	const double x = bpos[0];
	const double y = bpos[1];
	const double sx = x + 96.0, sy = y - 16.0;
	Array target;
	if (!players.is_empty()) {
		const Array vals = players.values();
		target = vals[rng->randi_range(0, int32_t(vals.size() - 1))];
	} else {
		target = mb::pair(x + 112.0, y + 72.0);
	}
	const double tx = target[0], ty = target[1];
	const double flight = rng->randf_range(1.4, 2.5);
	const double limit = p["seed_vx_limit"];
	const double g = p["gravity_px_s2"];
	double vx = (tx - sx - 16.0) / flight;
	vx = mb::clampf(vx + rng->randf_range(-80.0, 80.0), -limit, limit);
	double vy = (ty - sy - 16.0 - 0.5 * g * flight * flight) / flight;
	vy = vy + rng->randf_range(-120.0, 40.0);
	vy = mb::clampf(vy, -double(p["seed_up_max"]), -double(p["seed_up_min"]));
	Variant layer;
	bool any = false;
	Array best;
	for (int64_t n = 0; n < ledges.size(); n++) {
		const Array s = ledges[n];
		if (double(s[0]) <= tx && tx <= double(s[0]) + double(s[2])) {
			if (!any) {
				best = s;
				any = true;
			} else if (std::fabs(double(s[1]) - ty) < std::fabs(double(best[1]) - ty)) {
				best = s;
			}
		}
	}
	if (any) {
		layer = best[1];
	}
	if (rng->randf() < 0.5) {
		layer = Variant();
	}
	Dictionary fields;
	fields["kind"] = "seed";
	fields["velocity"] = mb::pair(vx, vy);
	fields["anchor_y"] = layer;
	fields["owner"] = (int64_t)39;
	const Dictionary actor = _new("ice.crossseed", sx, sy, fields);
	{
		Dictionary f;
		f["id"] = actor["id"];
		f["name"] = sounds(entities)["seed"];
		_emit("sound", f);
	}
	shots += 1;
	Dictionary f;
	f["id"] = actor["id"];
	f["target"] = target;
	f["velocity"] = mb::pair(vx, vy);
	f["anchor_y"] = layer;
	_emit("shot", f);
}

void IceMidController::_split(Dictionary actor, const String &reason) {
	if (retired.has(actor["id"])) {
		return;
	}
	const Array pos = actor["pos"];
	const Array centre = mb::pair(double(pos[0]) + 16.0, double(pos[1]) + 16.0);
	_remove(actor, reason);
	const Dictionary fx = _new("ice.crossx", double(centre[0]) - 24.0, double(centre[1]) - 24.0);
	{
		Dictionary f;
		f["id"] = fx["id"];
		f["name"] = sounds(entities)["split"];
		_emit("sound", f);
	}
	const Dictionary p = fire_params(entities);
	Dictionary ray;
	ray["centre"] = centre;
	ray["radius"] = double(p["first_distance_px"]);
	ray["next"] = time + double(p["split_period_s"]);
	ray["until"] = time + double(p["ray_life_s"]);
	Array directions;
	for (int64_t d : { 0, 90, 180, 270 }) {
		directions.push_back(d);
	}
	ray["directions"] = directions;
	rays.push_back(ray);
	splits += 1;
	Dictionary f;
	f["id"] = actor["id"];
	f["centre"] = centre;
	f["reason"] = reason;
	_emit("split", f);
}

void IceMidController::_fire_tick(double dt) {
	const Dictionary p = fire_params(entities);
	const double g = p["gravity_px_s2"];
	const Array snapshot = actors.values();
	for (int64_t n = 0; n < snapshot.size(); n++) {
		Dictionary actor = snapshot[n];
		if (String(actor["kind"]) != "seed") {
			if (time + 1e-8 >= double(actor["expiry"])) {
				_remove(actor, "LIFETIME");
			}
			continue;
		}
		Array pos = actor["pos"];
		Array vel = actor["velocity"];
		const double old_y = pos[1];
		const double vx = vel[0];
		const double vy = vel[1];
		pos[0] = double(pos[0]) + vx * dt;
		pos[1] = double(pos[1]) + (vy * dt + 0.5 * g * dt * dt);
		vel[1] = double(vel[1]) + g * dt;
		const double x = pos[0];
		const double y = pos[1];
		bool blocked = false;
		for (int64_t m = 0; m < solids.size(); m++) {
			if (mb::overlap(x, y, 32.0, 32.0, solids[m])) {
				blocked = true;
				break;
			}
		}
		const Variant anchor = actor["anchor_y"];
		if (!blocked && anchor.get_type() != Variant::NIL && double(vel[1]) >= 0.0) {
			for (int64_t m = 0; m < ledges.size(); m++) {
				const Array s = ledges[m];
				if (Variant(s[1]) == anchor && old_y + 32.0 <= double(s[1]) && double(s[1]) <= y + 32.0 && x + 32.0 > double(s[0]) &&
						x < double(s[0]) + double(s[2])) {
					pos[1] = double(s[1]) - 32.0;
					blocked = true;
					break;
				}
			}
		}
		if (blocked) {
			_split(actor, "BLOCKED");
		} else if (time + 1e-8 >= double(actor["expiry"])) {
			_split(actor, "LIFETIME");
		}
	}
	const double period = p["split_period_s"];
	const double step_px = p["step_px"];
	const Array ray_list = rays.duplicate();
	for (int64_t n = 0; n < ray_list.size(); n++) {
		Dictionary ray = ray_list[n];
		if (time + 1e-8 < double(ray["next"])) {
			continue;
		}
		ray["next"] = double(ray["next"]) + period;
		const Array centre = ray["centre"];
		const double cx = centre[0];
		const double cy = centre[1];
		const double radius = ray["radius"];
		Array directions = ray["directions"];
		const Array dirs = directions.duplicate();
		for (int64_t m = 0; m < dirs.size(); m++) {
			const int64_t direction = dirs[m];
			double dx = 0.0, dy = 0.0;
			switch (direction) {
				case 0: dx = 1.0; break;
				case 90: dy = 1.0; break;
				case 180: dx = -1.0; break;
				default: dy = -1.0; break;
			}
			const double px = cx + dx * radius - 24.0;
			const double py = cy + dy * radius - 24.0;
			bool hit = false;
			for (int64_t k = 0; k < solids.size(); k++) {
				if (mb::overlap(px, py, 48.0, 48.0, solids[k])) {
					hit = true;
					break;
				}
			}
			if (hit) {
				directions.erase(direction);
			} else {
				Dictionary fields;
				fields["facing"] = direction;
				_new("ice.crosspart", px, py, fields);
			}
		}
		ray["radius"] = radius + step_px;
		if (directions.is_empty() || time >= double(ray["until"])) {
			rays.erase(ray);
		}
	}
}

void IceMidController::_boss_tick(double dt) {
	const Dictionary p = boss_params(entities);
	Array pos = boss["pos"];
	const double x = pos[0];
	const double y = pos[1];
	if (state == "walk") {
		const Array support = _support(y + 144.0, NAN);
		if (support.is_empty()) {
			_edge_attack();
			return;
		}
		const double lo = support[0];
		const double hi = support[1];
		const double sign = int64_t(boss["facing"]) == 0 ? 1.0 : -1.0;
		const double nx = mb::clampf(x + sign * double(p["speed_px_s"]) * dt, lo, hi - 224.0);
		pos[0] = nx;
		if ((nx <= lo + 0.001 && sign < 0.0) || (nx >= hi - 224.0 - 0.001 && sign > 0.0)) {
			_edge_attack();
		}
	} else if (state == "attack") {
		while (!pending.is_empty() && time + 1e-8 >= double(pending[0])) {
			pending.pop_front();
			_throw();
		}
		if (time + 1e-8 >= until) {
			_choose_move();
		}
	} else if (state == "up" || state == "down") {
		const double g = p["gravity_px_s2"];
		const double old_v = vertical_v;
		pos[1] = double(pos[1]) + (old_v * dt + 0.5 * g * dt * dt);
		vertical_v += g * dt;
		if (old_v < 0.0 && vertical_v >= 0.0) {
			_pose(1);
		}
		if (vertical_v > 0.0 && double(pos[1]) >= landing_y) {
			pos[1] = landing_y;
			_state("land");
			until = time + 0.05;
		}
	} else if (state == "land" && time + 1e-8 >= until) {
		_state("walk");
	}
}

Array IceMidController::add_damage(double value, int64_t objid, int64_t) {
	if (objid != 39 || state == "waiting" || state == "dying" || state == "done" || !std::isfinite(value) || value <= 0.0) {
		return Array();
	}
	const Dictionary p = boss_params(entities);
	const double required = p["required_damage"];
	damage = mb::minf(required, damage + value);
	Dictionary values;
	values["HITPOINTS"] = mb::maxi(1, int64_t(required - damage));
	Dictionary f;
	f["id"] = (int64_t)39;
	f["values"] = values;
	_emit("props", f);
	return drain();
}

void IceMidController::_phase_tick() {
	const Dictionary p = boss_params(entities);
	const double required = p["required_damage"];
	if (damage < required || time + 1e-8 < phase_started + double(p["phase_min_s"])) {
		return;
	}
	Dictionary h;
	h["phase"] = phase;
	h["start"] = phase_started;
	h["end"] = time;
	h["elapsed"] = time - phase_started;
	h["damage"] = damage;
	phase_history.push_back(h);
	if (phase == int64_t(p["phases"])) {
		_die();
	} else {
		phase += 1;
		phase_started = time;
		damage = 0.0;
		Dictionary values;
		values["HITPOINTS"] = int64_t(required);
		Dictionary f;
		f["id"] = (int64_t)39;
		f["values"] = values;
		_emit("props", f);
		Dictionary r;
		r["phase"] = phase;
		r["hitpoints"] = p["required_damage"];
		_emit("refill", r);
	}
}

Array IceMidController::native_destroy(int64_t oid, int64_t reason) {
	const Variant actor = actors.get(oid, Variant());
	if (actor.get_type() != Variant::NIL && reason == 3) {
		_remove(actor, "SHIELD");
	}
	return drain();
}

void IceMidController::_die() {
	_state("dying");
	pending = Array();
	rays = Array();
	const Array snapshot = actors.values();
	for (int64_t n = 0; n < snapshot.size(); n++) {
		_remove(snapshot[n]);
	}
	until = time + double(boss_params(entities)["death_s"]);
	Dictionary f;
	f["id"] = (int64_t)39;
	_emit("death_begin", f);
}

Array IceMidController::step(double dt) {
	if (state == "waiting") {
		return drain();
	}
	remainder += dt;
	while (remainder + 1e-10 >= STEP) {
		remainder -= STEP;
		time += STEP;
		if (state == "waiting" || state == "done") {
			continue;
		}
		if (state == "dying") {
			if (time + 1e-8 >= until) {
				_state("done");
				_emit("victory");
			}
			continue;
		}
		_phase_tick();
		if (state == "dying") {
			continue;
		}
		_boss_tick(STEP);
		_fire_tick(STEP);
		if (time + 1e-8 >= next_sync) {
			next_sync = time + 0.05;
			{
				Dictionary f;
				f["id"] = (int64_t)39;
				f["pos"] = boss["pos"];
				_emit("move", f);
			}
			const Array values = actors.values();
			for (int64_t n = 0; n < values.size(); n++) {
				const Dictionary actor = values[n];
				if (String(actor["kind"]) == "seed") {
					Dictionary f;
					f["id"] = actor["id"];
					f["pos"] = actor["pos"];
					_emit("move", f);
				}
			}
		}
	}
	return drain();
}

Dictionary IceMidController::status() const {
	Dictionary out;
	out["state"] = state;
	out["time"] = time;
	out["damage"] = damage;
	out["phase"] = phase;
	out["shots"] = shots;
	out["volleys"] = volleys;
	out["splits"] = splits;
	out["actors"] = actors.size();
	out["rays"] = rays.size();
	return out;
}

void IceMidController::_bind_methods() {
	ClassDB::bind_method(D_METHOD("generate", "base", "seed"), &IceMidController::generate);
	ClassDB::bind_method(D_METHOD("index", "templates", "scene"), &IceMidController::index);
	ClassDB::bind_method(D_METHOD("setup", "templates", "entities", "scene", "solids", "ledges", "runs", "dynamic", "seed", "players_script"),
			&IceMidController::setup);
	ClassDB::bind_method(D_METHOD("prepare"), &IceMidController::prepare);
	ClassDB::bind_method(D_METHOD("emit", "kind", "fields"), &IceMidController::emit, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("drain"), &IceMidController::drain);
	ClassDB::bind_method(D_METHOD("set_players", "all"), &IceMidController::set_players);
	ClassDB::bind_method(D_METHOD("start"), &IceMidController::start);
	ClassDB::bind_method(D_METHOD("add_damage", "value", "objid", "player"), &IceMidController::add_damage, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("native_destroy", "oid", "reason"), &IceMidController::native_destroy);
	ClassDB::bind_method(D_METHOD("step", "dt"), &IceMidController::step);
	ClassDB::bind_method(D_METHOD("status"), &IceMidController::status);
	MB_BIND(IceMidController, INT, seed_value)
	MB_BIND(IceMidController, OBJECT, rng)
	MB_BIND(IceMidController, FLOAT, time)
	MB_BIND(IceMidController, FLOAT, remainder)
	MB_BIND(IceMidController, STRING, state)
	MB_BIND(IceMidController, DICTIONARY, players)
	MB_BIND(IceMidController, ARRAY, events)
	MB_BIND(IceMidController, DICTIONARY, actors)
	MB_BIND(IceMidController, ARRAY, rays)
	MB_BIND(IceMidController, DICTIONARY, retired)
	MB_BIND(IceMidController, INT, next_id)
	MB_BIND(IceMidController, DICTIONARY, boss)
	MB_BIND(IceMidController, FLOAT, damage)
	MB_BIND(IceMidController, FLOAT, started_at)
	MB_BIND(IceMidController, INT, phase)
	MB_BIND(IceMidController, FLOAT, phase_started)
	MB_BIND(IceMidController, ARRAY, phase_history)
	MB_BIND(IceMidController, INT, shots)
	MB_BIND(IceMidController, INT, volleys)
	MB_BIND(IceMidController, INT, splits)
	MB_BIND(IceMidController, ARRAY, pending)
	MB_BIND(IceMidController, FLOAT, next_sync)
	MB_BIND(IceMidController, FLOAT, until)
	MB_BIND(IceMidController, FLOAT, landing_y)
	MB_BIND(IceMidController, FLOAT, vertical_v)
}
