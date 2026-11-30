// LabMidMission.Terrain and Controller (game/scripts/missions/lab_mid.gd) in
// native code: lane MB module MB8. See mb_lab_mid.h. Each function follows
// the script's of the same name, statement for statement (r4's units:
// mPixel and seconds).

#include "mb_lab_mid.h"
#include "mb_sort.h"

#include <godot_cpp/core/class_db.hpp>

#include <cmath>

using namespace godot;

namespace {

inline double F(const Variant &v) { return double(v); }
inline int64_t I(const Variant &v) { return int64_t(v); }
inline bool is_null(const Variant &v) { return v.get_type() == Variant::NIL; }
inline bool truthy(const Variant &v) { return v.booleanize(); }

Dictionary kv(std::initializer_list<std::pair<const char *, Variant>> list) {
	Dictionary d;
	for (const auto &p : list) {
		d[p.first] = p.second;
	}
	return d;
}
Dictionary gd(const Dictionary &d, const char *k) { return d.get(k, Dictionary()); }

bool by_objid(const Variant &a, const Variant &b) { return I(Dictionary(a)["objid"]) < I(Dictionary(b)["objid"]); }

} // namespace

// ------------------------------------------------------------------ terrain

void LabMidTerrain::setup(const Dictionary &templates, bool use_kernel) {
	const Array keys = templates.keys();
	for (int64_t n = 0; n < keys.size(); n++) {
		const Dictionary p = templates[keys[n]];
		const int64_t kind = I(p.get("terraintype", (int64_t)0));
		if (kind == 1 || kind == 2) {
			Array s;
			s.push_back(I(keys[n]));
			s.push_back(mb::quad(F(p.get("xmp", (int64_t)0)), F(p.get("ymp", (int64_t)0)), F(p.get("wmp", (int64_t)0)), F(p.get("hmp", (int64_t)0))));
			s.push_back(kind);
			surfaces.push_back(s);
		}
	}
	if (use_kernel) {
		kernel.instantiate();
	}
}

Variant LabMidTerrain::support(double x, double y, double w, double h) const {
	for (int64_t n = 0; n < surfaces.size(); n++) {
		const Array s = surfaces[n];
		const Array r = s[1];
		const double r0 = r[0], r1 = r[1], r2 = r[2];
		if (std::fabs(y + h - r1) < 2.0 && x < r0 + r2 && x + w > r0) {
			return s[0];
		}
	}
	return Variant();
}

void LabMidTerrain::step(Dictionary body, double dt, double vx, double gravity, double terminal) const {
	const double x = body["x"];
	const double y = body["y"];
	const double w = body["w"];
	const double h = body["h"];
	const double oldvy = F(body.get("vy", 0.0));
	if (truthy(body.get("grounded", false)) && is_null(support(x, y, w, h))) {
		body["grounded"] = false;
	}
	const bool grounded = body.get("grounded", false);
	double tx = x + vx * dt;
	bool blocked = false;
	for (int64_t n = 0; n < surfaces.size(); n++) {
		const Array s = surfaces[n];
		const Array r = s[1];
		const double r0 = r[0], r1 = r[1], r2 = r[2], r3 = r[3];
		if (I(s[2]) != 1 || y >= r1 + r3 || y + h <= r1) {
			continue;
		}
		if (vx > 0.0 && x + w <= r0 && tx + w > r0) {
			tx = r0 - w;
			blocked = true;
		} else if (vx < 0.0 && x >= r0 + r2 && tx < r0 + r2) {
			tx = r0 + r2;
			blocked = true;
		}
	}
	if (grounded && !is_null(support(tx, y, w, h))) {
		body.merge(kv({ { "x", tx }, { "vy", 0.0 }, { "grounded", true }, { "blocked", blocked } }), true);
		return;
	}
	const double accelerated = mb::minf(dt, mb::maxf(0.0, (terminal - oldvy) / gravity));
	double ty = y + oldvy * accelerated + 0.5 * gravity * accelerated * accelerated + terminal * (dt - accelerated);
	double vy = mb::minf(terminal, oldvy + gravity * dt);
	bool floor_any = false, ceil_any = false;
	double floor_y = 0.0, ceil_y = 0.0;
	for (int64_t n = 0; n < surfaces.size(); n++) {
		const Array s2 = surfaces[n];
		const Array r2 = s2[1];
		const double a0 = r2[0], a1 = r2[1], a2 = r2[2], a3 = r2[3];
		if (ty + h >= a1 && y + h <= a1 + 1.0 && ty > y) {
			const double f = mb::clampf((a1 - y - h) / (ty - y), 0.0, 1.0);
			const double cx = x + (tx - x) * f;
			if (cx < a0 + a2 && cx + w > a0 && (!floor_any || a1 < floor_y)) {
				floor_any = true;
				floor_y = a1;
			}
		}
		if (I(s2[2]) == 1 && ty < a1 + a3 && a1 + a3 <= y && ty < y) {
			const double f2 = mb::clampf((a1 + a3 - y) / (ty - y), 0.0, 1.0);
			const double cx2 = x + (tx - x) * f2;
			if (cx2 < a0 + a2 && cx2 + w > a0 && (!ceil_any || a1 + a3 > ceil_y)) {
				ceil_any = true;
				ceil_y = a1 + a3;
			}
		}
	}
	if (floor_any) {
		ty = floor_y - h;
		vy = 0.0;
	} else if (ceil_any) {
		ty = ceil_y;
		vy = 0.0;
	}
	body.merge(kv({ { "x", tx }, { "y", ty }, { "vy", vy }, { "grounded", floor_any }, { "blocked", blocked } }), true);
}

Variant LabMidTerrain::seed_hit(double x, double old_y, double new_y) const {
	const double w = 16384.0;
	const double h = 8192.0;
	for (int64_t n = 0; n < surfaces.size(); n++) {
		const Array r = Array(surfaces[n])[1];
		const double r0 = r[0], r1 = r[1], r2 = r[2];
		if (x + w <= r0 || x >= r0 + r2) {
			continue;
		}
		if (mb::minf(old_y + h, new_y + h) <= r1 && r1 <= mb::maxf(old_y + h, new_y + h)) {
			return r1 - h;
		}
	}
	return Variant();
}

bool LabMidTerrain::bullet_hit(const Array &start, const Array &end) const {
	if (kernel.is_valid()) {
		return kernel->lab_bullet_hit(surfaces, start, end);
	}
	const double w = 5120.0;
	const double h = 5120.0;
	const double dx = F(end[0]) - F(start[0]);
	const double dy = F(end[1]) - F(start[1]);
	for (int64_t n = 0; n < surfaces.size(); n++) {
		const Array s = surfaces[n];
		if (I(s[2]) != 1) {
			continue;
		}
		const Array r = s[1];
		double enter = 0.0;
		double leave = 1.0;
		bool miss = false;
		const double rows[2][4] = { { F(start[0]), dx, F(r[0]) - w, F(r[0]) + F(r[2]) }, { F(start[1]), dy, F(r[1]) - h, F(r[1]) + F(r[3]) } };
		for (const auto &pair : rows) {
			if (std::fabs(pair[1]) < 1e-12) {
				if (pair[0] < pair[2] || pair[0] > pair[3]) {
					miss = true;
					break;
				}
			} else {
				const double a = (pair[2] - pair[0]) / pair[1];
				const double b = (pair[3] - pair[0]) / pair[1];
				enter = mb::maxf(enter, mb::minf(a, b));
				leave = mb::minf(leave, mb::maxf(a, b));
			}
		}
		if (!miss && enter <= leave) {
			return true;
		}
	}
	return false;
}

void LabMidTerrain::_bind_methods() {
	ClassDB::bind_method(D_METHOD("setup", "templates", "use_kernel"), &LabMidTerrain::setup);
	ClassDB::bind_method(D_METHOD("support", "x", "y", "w", "h"), &LabMidTerrain::support);
	ClassDB::bind_method(D_METHOD("step", "body", "dt", "vx", "gravity", "terminal"), &LabMidTerrain::step, DEFVAL(160000.0));
	ClassDB::bind_method(D_METHOD("seed_hit", "x", "old_y", "new_y"), &LabMidTerrain::seed_hit);
	ClassDB::bind_method(D_METHOD("bullet_hit", "start", "end"), &LabMidTerrain::bullet_hit);
	MB_BIND(LabMidTerrain, ARRAY, surfaces)
}

// ------------------------------------------------------------------ controller

LabMidController::LabMidController() {
	check_period = 15.014;
	first_gate = 15.014;
	seed_damage = 200.0;
	death_seed_min = 5;
	death_seed_max = 10;
	boss_body_hp = 17000.0;
	boss_phase2_fraction = 0.75;
	bullet_period = 0.571;
	segment_period = 10.3;
	segment_pause = 1.63;
	segment_resume = 1.39;
	state = "blocks";
	pattern_size = 2;
	boss_phase = 1;
	next_bullet = 3.0;
}

void LabMidController::setup(const Dictionary &p_mechanics, const Dictionary &p_timegates, const Array &p_blocks, int64_t p_boss_id,
		const Ref<RandomNumberGenerator> &r) {
	mechanics = p_mechanics;
	boss_id = p_boss_id;
	rng = r;
	const Dictionary rule = mechanics;
	const Dictionary gates = gd(p_timegates, "rules");
	const Dictionary death_rule = gd(gates, "block_death");
	const Dictionary cycle = gd(gates, "attack_cycle");
	check_period = F(death_rule.get("time_gate_s", Dictionary(rule["blocks"])["check_period_s"]));
	first_gate = F(death_rule.get("first_gate_s", check_period));
	const Dictionary seeds = gd(rule, "seeds");
	seed_damage = F(seeds.get("damage_per_spawn", (int64_t)200));
	death_seed_min = I(seeds.get("death_seed_min", (int64_t)5));
	death_seed_max = I(seeds.get("death_seed_max", (int64_t)10));
	const Dictionary boss_rule = gd(rule, "boss");
	boss_body_hp = F(boss_rule.get("body_hitpoints", boss_rule.get("hitpoints", (int64_t)1)));
	boss_phase2_fraction = F(boss_rule.get("phase2_damage_fraction", 0.75));
	Array default_anim;
	default_anim.push_back((int64_t)2);
	default_anim.push_back((int64_t)4224);
	boss_phase2_anim = boss_rule.get("phase2_anim", default_anim);
	bullet_period = F(Dictionary(rule["bullets"])["volley_period_s"]);
	segment_period = F(cycle.get("period_s", 10.3));
	segment_pause = F(cycle.get("pause_s", 1.63));
	segment_resume = F(cycle.get("resume_delay_s", 1.39));
	next_death_at = first_gate;
	next_segment = 3.0 + segment_period - segment_pause;
	boss_hp = boss_body_hp;
	for (int64_t n = 0; n < p_blocks.size(); n++) {
		const Dictionary row = p_blocks[n];
		const int64_t objid = I(row["objid"]);
		const double hp = F(row.get("hitpoints", (int64_t)9000));
		blocks[objid] = kv({ { "objid", objid }, { "hp", hp }, { "pending", false }, { "alive", true }, { "x", I(row.get("xmp", (int64_t)0)) },
				{ "y", I(row.get("ymp", (int64_t)0)) }, { "w", I(row.get("wmp", (int64_t)0)) }, { "h", I(row.get("hmp", (int64_t)0)) },
				{ "seed_acc", 0.0 } });
		order.push_back(objid);
	}
}

Array LabMidController::drain() {
	Array out = events;
	events = Array();
	return out;
}

int64_t LabMidController::alive_count() const {
	int64_t n = 0;
	const Array list = blocks.values();
	for (int64_t i = 0; i < list.size(); i++) {
		if (truthy(Dictionary(list[i])["alive"])) {
			n += 1;
		}
	}
	return n;
}

Array LabMidController::pending_blocks() const {
	Array out;
	for (int64_t n = 0; n < order.size(); n++) {
		const Dictionary b = blocks[order[n]];
		if (truthy(b["alive"]) && truthy(b["pending"])) {
			out.push_back(b);
		}
	}
	mb::sort_custom(out, &by_objid);
	return out;
}

void LabMidController::add_damage(double value, int64_t objid) {
	if (state == "done" || value <= 0.0) {
		return;
	}
	const Variant bv = blocks.get(objid, Variant());
	if (!is_null(bv) && truthy(Dictionary(bv)["alive"])) {
		Dictionary block = bv;
		block["hp"] = F(block["hp"]) - value;
		if (F(block["hp"]) <= 0.0 && !truthy(block["pending"])) {
			block["pending"] = true;
		}
		block["seed_acc"] = F(block["seed_acc"]) + value;
		const int64_t spawn = int64_t(F(block["seed_acc"]) / seed_damage);
		if (spawn > 0) {
			block["seed_acc"] = F(block["seed_acc"]) - double(spawn) * seed_damage;
			_emit_seeds(block, spawn, "damage");
		}
		return;
	}
	if (objid == boss_id && state == "vulnerable") {
		boss_hp -= value;
		boss_damage += value;
		if (boss_hp <= 0.0 && !death_emitted) {
			death_emitted = true;
			state = "death";
			events.push_back(kv({ { "kind", "death" }, { "at", time } }));
		}
	}
}

void LabMidController::_emit_seeds(const Dictionary &block, int64_t count, const char *source) {
	if (count <= 0) {
		return;
	}
	events.push_back(kv({ { "kind", "seed_spawn" }, { "at", time }, { "objid", block["objid"] }, { "count", count }, { "source", source } }));
}

void LabMidController::_kill_block(Dictionary block) {
	block["alive"] = false;
	block["pending"] = false;
	const int64_t burst = rng->randi_range(int32_t(death_seed_min), int32_t(death_seed_max));
	events.push_back(kv({ { "kind", "block_destroy" }, { "at", time }, { "objid", block["objid"] } }));
	_emit_seeds(block, burst, "death");
}

int64_t LabMidController::_pattern_for(int64_t alive) const {
	const Dictionary b = mechanics["bullets"];
	if (state == "vulnerable") {
		return I(b.get("volley_size_vulnerable", (int64_t)2));
	}
	if (alive >= 1 && alive <= 2) {
		return I(b.get("volley_size_le_two_blocks", (int64_t)5));
	}
	return I(b.get("volley_size_many_blocks", (int64_t)2));
}

void LabMidController::_enter_segment() {
	pattern_size = _pattern_for(alive_count());
	events.push_back(kv({ { "kind", "boss_segment" }, { "at", time } }));
	if (state == "blocks" && alive_count() == 0) {
		vulnerable = true;
		state = "vulnerable";
		events.push_back(kv({ { "kind", "boss_vulnerable" }, { "at", time } }));
	} else if (state == "vulnerable" && boss_phase == 1 && boss_damage >= boss_body_hp * boss_phase2_fraction) {
		boss_phase = 2;
		events.push_back(kv({ { "kind", "boss_phase" }, { "at", time }, { "phase", (int64_t)2 }, { "anim", boss_phase2_anim } }));
	}
}

Array LabMidController::step(double dt) {
	const double end = time + dt;
	if (state == "done") {
		time = end;
		return drain();
	}
	while (state == "blocks" || state == "vulnerable") {
		const Array pending = state == "blocks" ? pending_blocks() : Array();
		const bool has_kill = !pending.is_empty();
		const double kill_at = has_kill ? mb::maxf(next_death_at, time) : 0.0;
		double when = mb::INF;
		if (has_kill && kill_at < when) {
			when = kill_at;
		}
		if (next_segment < when) {
			when = next_segment;
		}
		if (next_bullet < when) {
			when = next_bullet;
		}
		if (when == mb::INF || when > end + 1e-9) {
			break;
		}
		time = when;
		if (has_kill && when + 1e-9 >= kill_at && !pending_blocks().is_empty()) {
			_kill_block(pending_blocks()[0]);
			next_death_at = when + check_period;
			continue;
		}
		if (when + 1e-9 >= next_segment) {
			_enter_segment();
			next_segment += segment_period;
			next_bullet = mb::maxf(next_bullet, when + segment_resume);
			continue;
		}
		if (when + 1e-9 >= next_bullet) {
			events.push_back(kv({ { "kind", "volley" }, { "at", time }, { "count", pattern_size } }));
			next_bullet += bullet_period;
			continue;
		}
		break;
	}
	time = end;
	return drain();
}

Dictionary LabMidController::status() const {
	return kv({ { "time", time }, { "state", state }, { "alive_blocks", alive_count() }, { "pending_blocks", pending_blocks().size() },
			{ "boss_hp", boss_hp }, { "boss_damage", boss_damage }, { "boss_phase", boss_phase }, { "vulnerable", vulnerable } });
}

void LabMidController::_bind_methods() {
	ClassDB::bind_method(D_METHOD("setup", "mechanics", "timegates", "blocks", "boss_id", "rng"), &LabMidController::setup);
	ClassDB::bind_method(D_METHOD("drain"), &LabMidController::drain);
	ClassDB::bind_method(D_METHOD("alive_count"), &LabMidController::alive_count);
	ClassDB::bind_method(D_METHOD("pending_blocks"), &LabMidController::pending_blocks);
	ClassDB::bind_method(D_METHOD("add_damage", "value", "objid"), &LabMidController::add_damage);
	ClassDB::bind_method(D_METHOD("step", "dt"), &LabMidController::step);
	ClassDB::bind_method(D_METHOD("status"), &LabMidController::status);
	MB_BIND(LabMidController, OBJECT, rng)
	MB_BIND(LabMidController, FLOAT, check_period)
	MB_BIND(LabMidController, FLOAT, first_gate)
	MB_BIND(LabMidController, FLOAT, seed_damage)
	MB_BIND(LabMidController, INT, death_seed_min)
	MB_BIND(LabMidController, INT, death_seed_max)
	MB_BIND(LabMidController, FLOAT, boss_body_hp)
	MB_BIND(LabMidController, FLOAT, boss_phase2_fraction)
	MB_BIND_VAR(LabMidController, boss_phase2_anim)
	MB_BIND(LabMidController, FLOAT, bullet_period)
	MB_BIND(LabMidController, FLOAT, segment_period)
	MB_BIND(LabMidController, FLOAT, segment_pause)
	MB_BIND(LabMidController, FLOAT, segment_resume)
	MB_BIND(LabMidController, FLOAT, time)
	MB_BIND(LabMidController, ARRAY, events)
	MB_BIND(LabMidController, STRING, state)
	MB_BIND(LabMidController, DICTIONARY, blocks)
	MB_BIND(LabMidController, ARRAY, order)
	MB_BIND(LabMidController, FLOAT, next_death_at)
	MB_BIND(LabMidController, FLOAT, next_segment)
	MB_BIND(LabMidController, INT, pattern_size)
	MB_BIND(LabMidController, BOOL, vulnerable)
	MB_BIND(LabMidController, FLOAT, boss_hp)
	MB_BIND(LabMidController, FLOAT, boss_damage)
	MB_BIND(LabMidController, INT, boss_phase)
	MB_BIND(LabMidController, BOOL, death_emitted)
	MB_BIND(LabMidController, FLOAT, next_bullet)
}
