// IceBossMission.Controller (game/scripts/missions/ice_boss.gd) in native
// code: lane MB module MB4. See mb_ice_boss.h. Each function follows the
// script's of the same name, statement for statement (r4's units: client px
// and seconds); in-place writes stay in place and new arrays stay new.

#include "mb_ice_boss.h"
#include "mb_sort.h"

#include "gds_rules.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>

#include <cmath>

using namespace godot;

namespace {

constexpr double STEP = 1.0 / 120.0;

inline double F(const Variant &v) { return double(v); }
inline int64_t I(const Variant &v) { return int64_t(v); }
inline bool truthy(const Variant &v) { return v.booleanize(); }
inline bool is_null(const Variant &v) { return v.get_type() == Variant::NIL; }
inline bool text_is(const Variant &v, const char *s) { return v.get_type() == Variant::STRING && String(v) == s; }
inline int64_t ceili(double v) { return int64_t(std::ceil(v)); }
inline int64_t posmod(int64_t x, int64_t y) {
	int64_t value = x % y;
	if ((value < 0 && y > 0) || (value > 0 && y < 0)) {
		value += y;
	}
	return value;
}

Dictionary kv(std::initializer_list<std::pair<const char *, Variant>> list) {
	Dictionary d;
	for (const auto &p : list) {
		d[p.first] = p.second;
	}
	return d;
}
Dictionary values_of(const Variant &id, std::initializer_list<std::pair<const char *, Variant>> values) {
	return kv({ { "id", id }, { "values", kv(values) } });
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
Dictionary D(const Dictionary &d, const char *k) { return d[k]; }
// d[k][i] = v, in place
void put(const Dictionary &d, const char *k, int64_t i, const Variant &v) {
	Array a = d[k];
	a[i] = v;
}

// spans.sort_custom(func(a1, b1): return a1[0] < b1[0])
bool by_start(const Variant &a, const Variant &b) { return F(Array(a)[0]) < F(Array(b)[0]); }

} // namespace

IceBossController::IceBossController() {
	rng.instantiate();
	next_id = 20000;
	state = "waiting";
	combat_phase = "approach";
	large_next_horn = mb::INF;
	next_horn = mb::INF;
}

Array IceBossController::center(const Dictionary &a) {
	const Array pos = a["pos"];
	const Array size = a["size"];
	return mb::pair(F(pos[0]) + F(size[0]) / 2.0, F(pos[1]) + F(size[1]) / 2.0);
}

double IceBossController::dist(const Array &a, const Array &b) {
	const float ax = float(F(a[0])), ay = float(F(a[1])), bx = float(F(b[0])), by = float(F(b[1]));
	return double(std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by)));
}

void IceBossController::setup(const Dictionary &p_templates, const Dictionary &p_dynamic, const Dictionary &p_entities, const Dictionary &p_scene,
		const Array &p_solids, const Array &p_ledges, const Array &p_surfaces, const Dictionary &p_spikes, int64_t p_seed,
		const Callable &p_players_script) {
	templates = p_templates;
	dynamic_templates = p_dynamic;
	entities = p_entities;
	scene = p_scene;
	solids = p_solids;
	ledges = p_ledges;
	surfaces = p_surfaces;
	spikes = p_spikes;
	players_script = p_players_script;
	seed_value = p_seed;
	rng->set_seed(p_seed);
	small = _static(I(scene["small_id"]));
	large = _static(I(scene["large_id"]));
	small.merge(kv({ { "action", "idle" }, { "until", 0.0 }, { "attack_at", 0.0 }, { "throw_at", 0.0 }, { "jump_at", 0.0 }, { "aggro", false } }), true);
	large.merge(kv({ { "action", "hidden" }, { "until", 0.0 }, { "side", (int64_t)-1 }, { "on_platform", false } }), true);
}

Dictionary IceBossController::_static(int64_t oid) const {
	const Dictionary p = templates[String::num_int64(oid)];
	const Array r = mb::rect(p);
	return kv({ { "id", oid }, { "vid", p["vid"] }, { "pos", two(r[0], r[1]) }, { "size", two(r[2], r[3]) }, { "vel", mb::pair(0.0, 0.0) },
			{ "facing", I(p.get("facing", (int64_t)180)) }, { "pose", I(p.get("pose", (int64_t)4)) }, { "hp", p.get("hitpoints", Variant()) },
			{ "grounded", true } });
}

void IceBossController::_emit(const char *kind, const Dictionary &fields) {
	mb::emit(events, time, kind, fields);
}

void IceBossController::emit(const String &kind, const Dictionary &fields) {
	Dictionary e = fields.duplicate(true);
	e["kind"] = kind;
	e["at"] = time;
	events.push_back(e);
}

Array IceBossController::drain() {
	Array out = events;
	events = Array();
	return out;
}

void IceBossController::set_players(const Dictionary &all) {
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
		if (bool(alive)) {
			const Variant c = pl.get("center", Variant());
			if (!pl.has("center") || !gds::is_array(c) || Array(c).size() < 2 || !gds::num_ok(Array(c)[0]) || !gds::num_ok(Array(c)[1])) {
				players_script.call(this, all);
				return;
			}
		}
	}
	players = Dictionary();
	for (int64_t n = 0; n < keys.size(); n++) {
		const Dictionary pl = all[keys[n]];
		if (bool(pl.get("alive", true))) {
			const Array c = pl["center"];
			players[keys[n]] = mb::pair(gds::as_float(c[0]) / 256.0, gds::as_float(c[1]) / 256.0);
		}
	}
}

void IceBossController::start() {
	if (state == "waiting") {
		state = "small";
		_emit("start");
	}
}

double IceBossController::phase_elapsed() const {
	return is_null(phase_started) ? 0.0 : time - F(phase_started);
}

Array IceBossController::phase_requirements() const {
	const Dictionary e = entities;
	if (combat_phase == "body") {
		return mb::pair(F(D(e, "small")["body_damage"]), F(D(e, "small")["body_min_s"]));
	}
	if (combat_phase == "horn") {
		return mb::pair(F(D(e, "small")["horn_damage"]), F(D(e, "small")["horn_min_s"]));
	}
	if (combat_phase == "large") {
		return mb::pair(F(D(e, "large")["required_damage"]), F(D(e, "large")["min_s"]));
	}
	return mb::pair(0.0, 0.0);
}

int64_t IceBossController::hp_left() const {
	return mb::maxi(1, ceili(F(phase_requirements()[0]) - phase_damage));
}

bool IceBossController::phase_ready() const {
	const Array req = phase_requirements();
	return (combat_phase == "body" || combat_phase == "horn" || combat_phase == "large") && phase_damage >= F(req[0]) &&
			phase_elapsed() + 1e-8 >= F(req[1]);
}

void IceBossController::_enter_phase(const String &phase_name) {
	if (!is_null(phase_started)) {
		phase_history.push_back(kv({ { "phase", combat_phase }, { "start", phase_started }, { "end", time }, { "damage", phase_damage },
				{ "elapsed", phase_elapsed() } }));
	}
	combat_phase = phase_name;
	phase_started = time;
	phase_damage = 0.0;
	if (phase_name == "horn") {
		next_horn = time + F(D(entities, "small")["first_horn_s"]);
	} else if (phase_name == "large") {
		large_next_horn = time + F(D(entities, "large")["summon_first_s"]);
	}
	const Array req = phase_requirements();
	_emit("combat_phase", kv({ { "phase", phase_name }, { "required_damage", req[0] }, { "min_s", req[1] } }));
	if (phase_name == "body" || phase_name == "horn") {
		_emit("props", values_of(small["id"], { { "HITPOINTS", hp_left() } }));
	} else if (phase_name == "large") {
		_emit("props", values_of(large["id"], { { "HITPOINTS", hp_left() } }));
	}
}

void IceBossController::_horn(Dictionary actor, bool summon, bool animate) {
	put(actor, "vel", 0, 0.0);
	if (animate) {
		anim(actor, 9, F(D(entities, "small")["horn_s"]));
	}
	_emit("sound", kv({ { "id", actor["id"] }, { "name", "ice.horn" } }));
	if (summon) {
		pending.push_back(three(time + F(D(entities, "small")["summon_delay_s"]), "wave", Variant()));
	}
	_emit("horn", kv({ { "id", actor["id"] }, { "summon", summon }, { "phase", combat_phase } }));
}

void IceBossController::_small_phase_tick() {
	if (combat_phase == "body" && phase_ready()) {
		_enter_phase("horn");
	}
	if (combat_phase == "horn" && phase_ready()) {
		_enter_phase("transition");
		state = "final_horn";
		small["aggro"] = false;
		deadline = time + F(D(entities, "small")["horn_s"]);
		_horn(small, false);
		return;
	}
	if (combat_phase == "horn" && time + 1e-8 >= next_horn) {
		next_horn += F(D(entities, "small")["horn_interval_s"]);
		wave += 1;
		small["action"] = "horn";
		small["until"] = time + F(D(entities, "small")["horn_s"]);
		_horn(small);
	}
}

Variant IceBossController::target(const Dictionary &a, double distance, int64_t side) const {
	const Array c = center(a);
	const double cx = c[0];
	Variant best;
	double best_d = mb::INF;
	const Array list = players.values();
	for (int64_t n = 0; n < list.size(); n++) {
		const Array p = list[n];
		if (side != 0 && (F(p[0]) - cx) * double(side) < 0) {
			continue;
		}
		const double d = dist(c, p);
		if (d < best_d) {
			best_d = d;
			best = p;
		}
	}
	if (is_null(best)) {
		return Variant();
	}
	return best_d <= distance ? best : Variant();
}

void IceBossController::facing(Dictionary a, double sign) {
	const int64_t value = sign >= 0 ? 0 : 180;
	if (I(a["facing"]) != value) {
		a["facing"] = value;
		_emit("props", values_of(a["id"], { { "FACING", value } }));
	}
}

void IceBossController::pose(Dictionary a, int64_t value) {
	if (I(a["pose"]) != value) {
		a["pose"] = value;
		_emit("props", values_of(a["id"], { { "POSE", value } }));
	}
}

void IceBossController::anim(const Dictionary &a, int64_t anim_id, double duration) {
	_emit("anim", kv({ { "id", a["id"] }, { "anim", anim_id }, { "duration", duration } }));
}

Dictionary IceBossController::_new(const String &kind, const String &vid, const Array &pos, const Dictionary &fields) {
	next_id += 1;
	const Dictionary p = Dictionary(dynamic_templates.get(vid, Dictionary())).duplicate(true);
	const Array r = mb::rect(p);
	Dictionary a = kv({ { "id", next_id }, { "kind", kind }, { "vid", vid }, { "pos", two(pos[0], pos[1]) }, { "size", two(r[2], r[3]) },
			{ "vel", mb::pair(0.0, 0.0) }, { "hp", p.get("hitpoints", Variant()) }, { "facing", (int64_t)0 }, { "pose", (int64_t)1 },
			{ "grounded", false }, { "born", time }, { "expiry", mb::INF } });
	a.merge(fields, true);
	actors[a["id"]] = a;
	_emit("create", kv({ { "actor", a } }));
	return a;
}

void IceBossController::remove(Dictionary a, const String &reason) {
	if (retired.has(a["id"])) {
		return;
	}
	retired[a["id"]] = true;
	actors.erase(a["id"]);
	_emit("remove", kv({ { "actor", a }, { "reason", reason } }));
	if (text_is(a["kind"], "npc") && reason == "HITPOINTS") {
		npc_kills += 1;
	}
}

void IceBossController::ground(Dictionary a, double dt, double gravity, bool platforms) {
	const Array pos = a["pos"];
	const Array size = a["size"];
	Array vel = a["vel"];
	const double x = pos[0];
	const double y = pos[1];
	const double w = size[0];
	const double h = size[1];
	const double vx = vel[0];
	double vy = vel[1];
	double nx = mb::clampf(x + vx * dt, F(scene["left"]), F(scene["right"]) - w);
	for (int64_t n = 0; n < solids.size(); n++) {
		const Array s = solids[n];
		const double s0 = s[0], s1 = s[1], s2 = s[2], s3 = s[3];
		if (y + h > s1 + 0.05 && y < s1 + s3 - 0.05) {
			if (vx > 0 && x + w <= s0 + 0.05 && nx + w > s0) {
				nx = s0 - w;
			}
			if (vx < 0 && x >= s0 + s2 - 0.05 && nx < s0 + s2) {
				nx = s0 + s2;
			}
		}
	}
	vy += gravity * dt;
	double ny = y + vy * dt;
	a["grounded"] = false;
	const Array &list = platforms ? surfaces : solids;
	if (vy >= 0) {
		double best = mb::INF;
		for (int64_t n = 0; n < list.size(); n++) {
			const Array s = list[n];
			const double s0 = s[0], s1 = s[1], s2 = s[2];
			if (nx + w > s0 + 0.05 && nx < s0 + s2 - 0.05 && y + h <= s1 + 0.1 && ny + h >= s1) {
				best = mb::minf(best, s1);
			}
		}
		if (best < mb::INF) {
			ny = best - h;
			vy = 0.0;
			a["grounded"] = true;
		}
	} else {
		double top = -mb::INF;
		for (int64_t n = 0; n < solids.size(); n++) {
			const Array s = solids[n];
			const double s0 = s[0], s1 = s[1], s2 = s[2], s3 = s[3];
			if (nx + w > s0 && nx < s0 + s2 && y >= s1 + s3 - 0.05 && ny < s1 + s3) {
				top = mb::maxf(top, s1 + s3);
			}
		}
		if (top > -mb::INF) {
			ny = top;
			vy = 0.0;
		}
	}
	a["pos"] = mb::pair(nx, ny);
	put(a, "vel", 1, vy);
}

void IceBossController::_small_tick(double dt) {
	Dictionary a = small;
	const Dictionary p = entities["small"];
	const Variant tgt = target(a, truthy(a["aggro"]) ? F(p["release_px"]) : F(p["acquire_px"]));
	if (combat_phase == "approach" && !is_null(tgt)) {
		_enter_phase("body");
	}
	_small_phase_tick();
	if (state != "small") {
		return;
	}
	const bool busy = (text_is(a["action"], "windup") || text_is(a["action"], "charge") || text_is(a["action"], "jump") || text_is(a["action"], "horn")) &&
			time < F(a["until"]);
	if (!busy) {
		a["aggro"] = !is_null(tgt);
	}
	if (truthy(a["aggro"])) {
		engaged += dt;
	}
	if (text_is(a["action"], "horn")) {
		put(a, "vel", 0, 0.0);
		if (time >= F(a["until"])) {
			a["action"] = "idle";
		}
	} else if (text_is(a["action"], "windup")) {
		put(a, "vel", 0, 0.0);
		if (time >= F(a["until"])) {
			a["action"] = "charge";
			a["until"] = time + F(p["melee_s"]);
			put(a, "vel", 0, F(a["sign"]) * F(p["run_px_s"]));
			pose(a, 6);
			_emit("charge", kv({ { "id", a["id"] } }));
		}
	} else if ((text_is(a["action"], "charge") || text_is(a["action"], "jump")) && time >= F(a["until"])) {
		a["action"] = "idle";
		put(a, "vel", 0, 0.0);
	}
	if (!busy && text_is(a["action"], "idle")) {
		if (!is_null(tgt)) {
			const Array tg = tgt;
			const int64_t sign = F(tg[0]) >= F(center(a)[0]) ? 1 : -1;
			facing(a, double(sign));
			a["sign"] = sign;
			const Array apos = a["pos"];
			const Array asize = a["size"];
			if (truthy(a["grounded"]) && time >= F(a["jump_at"]) &&
					(F(apos[1]) + F(asize[1]) < F(scene["floor"]) - 10.0 || F(tg[1]) < F(center(a)[1]) - 90.0)) {
				a["action"] = "jump";
				a["until"] = time + 1.25;
				a["jump_at"] = time + 6.0;
				a["vel"] = mb::pair(double(sign) * F(p["run_px_s"]), -F(p["jump_px_s"]));
				pose(a, 3);
			} else if (time >= F(a["attack_at"])) {
				a["action"] = "windup";
				a["until"] = time + F(p["melee_windup_s"]);
				a["attack_at"] = time + F(p["melee_cd_s"]);
				anim(a, 2, F(p["melee_windup_s"]));
			} else {
				pose(a, 4);
				put(a, "vel", 0, 0.0);
			}
		} else {
			pose(a, 4);
			put(a, "vel", 0, 0.0);
		}
	}
	if (!is_null(tgt) && !text_is(a["action"], "horn") && time >= F(a["throw_at"])) {
		const bool axe = rng->randf() < 0.3;
		int64_t used = 0;
		const Array list = actors.values();
		for (int64_t n = 0; n < list.size(); n++) {
			if (text_is(Dictionary(list[n])["kind"], "disc")) {
				used += 1;
			}
		}
		for (int64_t n = 0; n < pending.size(); n++) {
			if (text_is(Array(pending[n])[1], "disc")) {
				used += 1;
			}
		}
		if (axe || used < I(D(entities, "projectile")["disc_cap"])) {
			anim(a, axe ? 6 : 5, 0.99);
			pending.push_back(three(time + (axe ? 0.462 : F(p["throw_windup_s"])), axe ? "axe" : "disc", a["id"]));
		}
		a["throw_at"] = time + F(p["throw_cd_s"]);
	}
	ground(a, dt, F(p["gravity_px_s2"]));
	if (truthy(a["grounded"]) && text_is(a["action"], "jump") && time + 1.0 < F(a["until"])) {
		a["until"] = time;
	}
}

void IceBossController::_wave() {
	const Dictionary p = entities["small"];
	const int64_t limit = I(D(entities, "npc")["cap"]);
	int64_t used = 0;
	{
		const Array list = actors.values();
		for (int64_t n = 0; n < list.size(); n++) {
			const Dictionary a = list[n];
			if (text_is(a["kind"], "npc") || text_is(a["kind"], "egg") ||
					(bool(a.get("warning", false)) && !bool(a.get("egg_spawned", false)))) {
				used += 1;
			}
		}
	}
	const int64_t available = limit - used;
	const double floor_y = F(scene["floor"]);
	Array platforms;
	for (int64_t n = 0; n < surfaces.size(); n++) {
		const Array s = surfaces[n];
		if (F(s[2]) >= 64 && 64 <= F(s[1]) && F(s[1]) <= floor_y) {
			platforms.push_back(s);
		}
	}
	static const char *const SPECIES[] = { "ice.maxethrower", "ice.mrangthrower", "ice.msworder", "ice.mcharger" };
	const int64_t count = mb::mini(I(p["wave_size"]), available);
	const double left = F(scene["left"]);
	const double right = F(scene["right"]);
	for (int64_t i = 0; i < count; i++) {
		bool found = false;
		double x = 0.0;
		Array s;
		for (int attempt = 0; attempt < 100; attempt++) {
			s = platforms[rng->randi_range(0, int32_t(platforms.size() - 1))];
			x = rng->randf_range(mb::maxf(F(s[0]), left), mb::minf(F(s[0]) + F(s[2]) - 64.0, right - 64.0));
			bool blocked = false;
			for (int64_t m = 0; m < solids.size(); m++) {
				if (mb::overlap(x, F(s[1]) - 230.0, 64.0, 230.0, solids[m])) {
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
		const Dictionary npc = entities["npc"];
		const char *species = SPECIES[i % 4];
		Dictionary fx = _new("fx", "ice.sambush", mb::pair(x - 32.0, F(s[1]) - 128.0),
				kv({ { "warning", true }, { "egg_spawned", false }, { "egg_pos", mb::pair(x, F(s[1]) - 64.0) }, { "species", species },
						{ "landing", s[1] }, { "spawn_at", time + F(npc["spawn_warning_s"]) } }));
		fx["expiry"] = time + F(npc["spawn_fx_s"]);
		anim(fx, 1, F(npc["spawn_fx_s"]));
		_emit("spawn_warning", kv({ { "id", fx["id"] }, { "species", species }, { "pos", fx["pos"] } }));
	}
	_emit("wave", kv({ { "number", wave }, { "count", count } }));
}

void IceBossController::_spawn_egg(Dictionary warning) {
	warning["egg_spawned"] = true;
	_emit("sound", kv({ { "id", warning["id"] }, { "name", "ice.smalla" } }));
	const Dictionary egg = _new("egg", "ice.miteball", warning["egg_pos"],
			kv({ { "species", warning["species"] }, { "landing", warning["landing"] }, { "hp", (int64_t)45 }, { "vel", mb::pair(0.0, -460.0) },
					{ "pose", (int64_t)3 } }));
	_emit("egg_emerge", kv({ { "id", egg["id"] }, { "warning_id", warning["id"] }, { "species", warning["species"] } }));
}

Variant IceBossController::_select_fire_target() {
	const Array origin = center(large);
	Array sides;
	const Array keys = players.keys();
	for (int64_t sign : { -1, 1 }) {
		Variant best;
		double best_d = mb::INF;
		for (int64_t n = 0; n < keys.size(); n++) {
			const Array pos = players[keys[n]];
			if ((F(pos[0]) < F(origin[0])) == (sign == -1)) {
				const double d = dist(origin, pos);
				if (d < best_d) {
					best_d = d;
					best = keys[n];
				}
			}
		}
		if (!is_null(best)) {
			sides.push_back(best);
		}
	}
	if (sides.is_empty()) {
		return Variant();
	}
	if (sides.size() == 1) {
		return sides[0];
	}
	return sides[rng->randf() < 0.5 ? 0 : 1];
}

Variant IceBossController::_fire_target(Dictionary actor) {
	Variant key = actor.get("target_key", Variant());
	if (is_null(key) || !players.has(key)) {
		key = _select_fire_target();
		actor["target_key"] = key;
	}
	return !is_null(key) ? players.get(key, Variant()) : Variant();
}

Variant IceBossController::_projectile(Dictionary owner, const String &kind) {
	const Dictionary p = entities["projectile"];
	const int64_t sign = I(owner["facing"]) == 0 ? 1 : -1;
	if (kind == "disc") {
		int64_t discs = 0;
		const Array list = actors.values();
		for (int64_t n = 0; n < list.size(); n++) {
			if (text_is(Dictionary(list[n])["kind"], "disc")) {
				discs += 1;
			}
		}
		if (discs >= I(p["disc_cap"])) {
			return Variant();
		}
	}
	const char *vid = kind == "disc" ? "ice.trang" : kind == "fire" ? "ice.tfireball" : kind == "axe" ? "ice.maxe" : "ice.mrang";
	const Array r = mb::rect(dynamic_templates[vid]);
	const double w = r[2];
	const double h = r[3];
	const Dictionary anchors = entities.get("emit", Dictionary());
	const Array opos = owner["pos"];
	const Array osize = owner["size"];
	const Array d = anchors.get(String(owner["vid"]) + ":" + kind, mb::pair(F(osize[0]) / 2.0 + 12.0, -F(osize[1]) * 0.62));
	const double x = F(opos[0]) + F(osize[0]) / 2.0 + double(sign) * F(d[0]) - w / 2.0;
	const double y = F(opos[1]) + F(osize[1]) + F(d[1]) - h / 2.0;
	Dictionary a = _new(kind, vid, mb::pair(x, y), kv({ { "owner", owner["id"] }, { "sign", sign } }));
	const char *life_key = kind == "disc" ? "disc_life_s" : kind == "fire" ? "fire_life_s" : "axe_life_s";
	const char *speed_key = kind == "disc" ? "disc_px_s" : kind == "fire" ? "fire_px_s" : kind == "axe" ? "axe_px_s" : "rang_px_s";
	a["expiry"] = time + F(p[life_key]);
	a["vel"] = mb::pair(double(sign) * F(p[speed_key]), kind == "axe" ? -F(p["axe_up_px_s"]) : 0.0);
	if (kind == "fire") {
		a["target_key"] = _select_fire_target();
		_home_fire(a);
	}
	facing(a, double(sign));
	shots += 1;
	if (kind == "axe" || kind == "rang") {
		_emit("sound", kv({ { "id", a["id"] }, { "name", String("ice.gen") + kind } }));
	}
	_emit("shot", kv({ { "id", a["id"] }, { "species", kind }, { "owner", owner["id"] }, { "target", a.get("target_key", Variant()) } }));
	return a;
}

void IceBossController::_home_fire(Dictionary actor) {
	const Variant tv = _fire_target(actor);
	if (!is_null(tv)) {
		const Array tgt = tv;
		const Array c = center(actor);
		const double dx = F(tgt[0]) - F(c[0]);
		const double dy = F(tgt[1]) - F(c[1]);
		const double distance = std::sqrt(dx * dx + dy * dy);
		if (distance > 1e-8) {
			const double speed = F(D(entities, "projectile")["fire_px_s"]);
			actor["vel"] = mb::pair(speed * dx / distance, speed * dy / distance);
		}
	}
}

void IceBossController::_npc_tick(Dictionary a, double dt) {
	const Dictionary p = entities["npc"];
	const Variant tgt = target(a, bool(a.get("aggro", false)) ? F(p["release_px"]) : F(p["acquire_px"]));
	const bool busy = time < F(a.get("until", 0.0));
	if (busy) {
		if (!text_is(a.get("action", Variant()), "charge")) {
			put(a, "vel", 0, 0.0);
		}
	} else {
		a["aggro"] = !is_null(tgt);
		put(a, "vel", 0, 0.0);
		a["action"] = "idle";
		pose(a, 4);
		if (!is_null(tgt)) {
			const Array tg = tgt;
			const int64_t sign = F(tg[0]) >= F(center(a)[0]) ? 1 : -1;
			facing(a, double(sign));
			if (time >= F(a.get("next_attack", 0.0))) {
				a["next_attack"] = time + F(p["attack_cd_s"]);
				const String vid = a["vid"];
				if (vid == "ice.maxethrower" || vid == "ice.mrangthrower") {
					anim(a, 3, 2.64);
					a["until"] = time + 2.64;
					a["action"] = "throw";
					pending.push_back(three(time + 1.782, vid == "ice.maxethrower" ? "axe" : "rang", a["id"]));
				} else if (vid == "ice.msworder") {
					const double dx = std::fabs(F(tg[0]) - F(center(a)[0]));
					const double dy = F(tg[1]) - F(center(a)[1]);
					const double angle = std::fabs(dy) <= F(p["spear_level_tolerance_px"]) ? 0.0 : Math::rad_to_deg(std::atan2(dy, dx));
					const int64_t anim_id = angle < -30.0 ? 5 : (angle > 30.0 ? 6 : 4);
					anim(a, anim_id, 0.99);
					_emit("sound", kv({ { "id", a["id"] }, { "name", "ice.msswing" } }));
					a["until"] = time + 0.99;
					a["action"] = "spear";
					_emit("spear", kv({ { "id", a["id"] }, { "anim", anim_id }, { "facing", a["facing"] }, { "target", tgt } }));
				} else if (vid == "ice.mcharger") {
					a["until"] = time + F(p["charge_s"]);
					a["action"] = "charge";
					put(a, "vel", 0, double(sign) * F(p["charge_px_s"]));
					pose(a, 5);
				}
			}
		}
	}
	ground(a, dt);
	if (!truthy(a["grounded"])) {
		pose(a, 1);
	}
}

int64_t IceBossController::_choose_side() const {
	const double c = F(center(large)[0]);
	bool left = false;
	bool right = false;
	const Array list = players.values();
	for (int64_t n = 0; n < list.size(); n++) {
		if (F(Array(list[n])[0]) < c) {
			left = true;
		} else {
			right = true;
		}
	}
	if (left && right) {
		return -I(large["side"]);
	}
	if (left) {
		return -1;
	}
	if (right) {
		return 1;
	}
	return I(large["side"]);
}

Variant IceBossController::full_platform() const {
	const Array pos = large["pos"];
	const Array size = large["size"];
	const double x = pos[0];
	const double y = pos[1];
	const double w = size[0];
	const double h = size[1];
	Dictionary candidates;
	for (int64_t n = 0; n < ledges.size(); n++) {
		const Array l = ledges[n];
		if (0 < y + h - F(l[1]) && y + h - F(l[1]) <= 360) {
			candidates[l[1]] = true;
		}
	}
	Array ys = candidates.keys();
	ys.sort();
	ys.reverse();
	for (int64_t n = 0; n < ys.size(); n++) {
		const double py = ys[n];
		Array spans;
		for (int64_t m = 0; m < ledges.size(); m++) {
			const Array l = ledges[m];
			if (std::fabs(F(l[1]) - py) < 0.01) {
				spans.push_back(mb::pair(F(l[0]), F(l[0]) + F(l[2])));
			}
		}
		mb::sort_custom(spans, &by_start);
		double end = x;
		for (int64_t m = 0; m < spans.size(); m++) {
			const Array sp = spans[m];
			if (F(sp[0]) > end + 0.01) {
				break;
			}
			if (F(sp[1]) >= end) {
				end = sp[1];
			}
			if (end >= x + w) {
				bool clear = true;
				for (int64_t k = 0; k < solids.size(); k++) {
					if (mb::overlap(x, py - h, w, h, solids[k])) {
						clear = false;
						break;
					}
				}
				if (clear) {
					return ys[n];
				}
			}
		}
	}
	return Variant();
}

void IceBossController::_big_state(const String &action, double duration) {
	large["action"] = action;
	large["until"] = time + duration;
	_emit("large_state", kv({ { "action", action }, { "volley", volley }, { "side", large["side"] } }));
}

void IceBossController::_begin_volley() {
	const Dictionary p = entities["large"];
	_big_state("fire", F(p["shots"]) * F(p["shot_period_s"]));
	large["shots_left"] = I(p["shots"]);
	large["next_shot"] = time;
	pose(large, 4);
}

void IceBossController::_jump(bool up, const Variant &height) {
	const Dictionary p = entities["large"];
	const Array pos = large["pos"];
	large["jump_start"] = two(pos[0], pos[1]);
	const double end_y = (up ? F(height) : F(scene["floor"])) - F(Array(large["size"])[1]);
	large["jump_end"] = two(pos[0], end_y);
	large["jump_began"] = time;
	_big_state(up ? "jump_up" : "jump_down", F(p["jump_s"]));
	pose(large, 1);
	_emit("shake", kv({ { "magnitude", (int64_t)8 }, { "duration", (int64_t)500 } }));
	_fall_spikes();
}

void IceBossController::_begin_move(bool allow_platform, bool choose_side) {
	const Dictionary p = entities["large"];
	const int64_t side = choose_side ? _choose_side() : I(large["side"]);
	if (side != I(large["side"])) {
		large["side"] = side;
		anim(large, 5, F(p["turn_s"]));
		_big_state("turn", F(p["turn_s"]));
		return;
	}
	const Variant platform = allow_platform ? full_platform() : Variant();
	if (!is_null(platform) && !truthy(large["on_platform"])) {
		_jump(true, platform);
		return;
	}
	facing(large, double(side));
	pose(large, 5);
	_big_state("walk", F(p["walk_s"]));
	large["spike_at"] = time;
}

void IceBossController::_large_tick(double dt) {
	Dictionary a = large;
	const Dictionary p = entities["large"];
	const String action = a["action"];
	if (combat_phase == "large") {
		if (phase_ready() && action != "jump_up" && action != "jump_down") {
			_start_death();
			return;
		}
		if (!phase_ready() && time + 1e-8 >= large_next_horn) {
			large_next_horn += F(p["summon_interval_s"]);
			_horn(a, true, false);
		}
	}
	if (action == "rise") {
		if (time >= F(a["until"])) {
			a["vid"] = "ice.cgdino";
			a["hp"] = (int64_t)1;
			_emit("props", values_of(a["id"], { { "VID", a["vid"] }, { "DRAW", true }, { "HITPOINTS", (int64_t)1 }, { "HITBOXDAMAGE", (int64_t)30 },
								   { "BLOCKTYPE", (int64_t)1 } }));
			_enter_phase("large");
			a["side"] = _choose_side();
			facing(a, F(a["side"]));
			_begin_move();
		}
	} else if (action == "turn") {
		if (time >= F(a["until"])) {
			facing(a, F(a["side"]));
			_begin_move(true, false);
		}
	} else if (action == "walk") {
		const double margin = F(p["edge_clearance_px"]);
		const double lo = F(scene["left"]) + margin;
		const double hi = F(scene["right"]) - F(Array(a["size"])[0]) - margin;
		Array pos = a["pos"];
		pos[0] = mb::clampf(F(pos[0]) + F(a["side"]) * F(p["speed_px_s"]) * dt, lo, hi);
		if (time >= F(a["spike_at"])) {
			_fall_spikes();
			_emit("shake", kv({ { "magnitude", (int64_t)5 }, { "duration", (int64_t)250 } }));
			a["spike_at"] = time + 0.55;
		}
		if (time >= F(a["until"])) {
			_begin_volley();
		}
	} else if (action == "jump_up" || action == "jump_down") {
		const double t = mb::minf(1.0, (time - F(a["jump_began"])) / F(p["jump_s"]));
		const Array js = a["jump_start"];
		const Array je = a["jump_end"];
		Array pos = a["pos"];
		pos[1] = F(js[1]) + (F(je[1]) - F(js[1])) * t - 100.0 * mb::sin(Math::PI * t);
		if (time >= F(a["until"])) {
			a["pos"] = two(je[0], je[1]);
			a["on_platform"] = action == "jump_up";
			_emit("shake", kv({ { "magnitude", (int64_t)9 }, { "duration", (int64_t)500 } }));
			if (truthy(a["on_platform"])) {
				_begin_volley();
			} else {
				_begin_move(false);
			}
		}
	} else if (action == "fire") {
		if (I(a["shots_left"]) > 0 && time >= F(a["next_shot"])) {
			anim(a, 7, 0.99);
			pending.push_back(three(time + F(p["windup_s"]), "fire", a["id"]));
			a["shots_left"] = I(a["shots_left"]) - 1;
			a["next_shot"] = F(a["next_shot"]) + F(p["shot_period_s"]);
		}
		if (time >= F(a["until"])) {
			volley += 1;
			anim(a, 6, F(p["recover_s"]));
			_big_state("recover", F(p["recover_s"]));
		}
	} else if (action == "recover" && time >= F(a["until"])) {
		if (truthy(a["on_platform"])) {
			_jump(false);
		} else {
			_begin_move();
		}
	}
}

void IceBossController::_start_death() {
	if (state == "death" || state == "done") {
		return;
	}
	_enter_phase("complete");
	state = "death";
	_big_state("death", F(D(entities, "large")["death_s"]));
	_emit("props", values_of(large["id"], { { "HITBOXDAMAGE", (int64_t)0 }, { "DAMAGE", (int64_t)0 }, { "INVULNERABLE", true } }));
	_emit("death_begin", kv({ { "id", large["id"] } }));
	pending = Array();
	const Array list = actors.values();
	for (int64_t n = 0; n < list.size(); n++) {
		remove(list[n]);
	}
	_emit("ceiling_safe");
}

void IceBossController::_fall_spikes() {
	const int64_t cap = I(D(entities, "projectile")["debris_cap"]);
	int64_t live = 0;
	Dictionary active_sources;
	{
		const Array list = actors.values();
		for (int64_t n = 0; n < list.size(); n++) {
			const Dictionary a = list[n];
			if (text_is(a["kind"], "debris")) {
				live += 1;
				active_sources[a["source"]] = true;
			}
		}
	}
	if (live >= cap) {
		return;
	}
	Array candidates;
	const Array keys = spikes.keys();
	for (int64_t n = 0; n < keys.size(); n++) {
		if (!active_sources.has(keys[n])) {
			candidates.push_back(keys[n]);
		}
	}
	const int64_t free = cap - live;
	const int64_t take = mb::mini(8, mb::mini(candidates.size(), free));
	candidates.shuffle();
	for (int64_t i = 0; i < take; i++) {
		const int64_t oid = candidates[i];
		fallen[oid] = true;
		const Array r = spikes[oid];
		Dictionary a = _new("debris", "ice.ddebris", two(r[0], r[1]), kv({ { "source", oid } }));
		a["expiry"] = time + 8.0;
		a["fall_at"] = time + 0.528;
		anim(kv({ { "id", oid } }), 2, 0.528);
		_emit("props", values_of(a["id"], { { "DRAW", false }, { "DAMAGE", (int64_t)0 } }));
	}
	spike_wave += 1;
}

void IceBossController::_flying_tick(Dictionary a, double dt) {
	const String kind = a["kind"];
	const Dictionary p = entities["projectile"];
	const Array pos = a["pos"];
	const Array size = a["size"];
	const double x = pos[0];
	const double y = pos[1];
	const double w = size[0];
	const double h = size[1];
	if (time >= F(a["expiry"])) {
		remove(a, "LIFETIME");
		return;
	}
	if (kind == "fire" || kind == "disc") {
		if (kind == "fire") {
			_home_fire(a);
		} else {
			const Variant tgt = target(a);
			const double speed = F(p["disc_px_s"]);
			const Array vel = a["vel"];
			double angle = std::atan2(F(vel[1]), F(vel[0]));
			if (!is_null(tgt)) {
				const Array tg = tgt;
				const Array c = center(a);
				const double wanted = std::atan2(F(tg[1]) - F(c[1]), F(tg[0]) - F(c[0]));
				const double delta = Math::fposmod(wanted - angle + Math::PI, Math::TAU) - Math::PI;
				const double turn = Math::deg_to_rad(F(p["disc_turn_deg_s"])) * dt;
				angle += mb::clampf(delta, -turn, turn);
			}
			a["vel"] = mb::pair(mb::cos(angle) * speed, mb::sin(angle) * speed);
		}
	} else if (kind == "rang") {
		Array vel = a["vel"];
		vel[0] = F(vel[0]) - F(a["sign"]) * F(p["rang_accel_px_s2"]) * dt;
		if (time - F(a["born"]) > 2.0 * F(p["rang_px_s"]) / F(p["rang_accel_px_s2"])) {
			remove(a);
			return;
		}
	} else if (kind == "axe") {
		if (truthy(a.get("stuck", false))) {
			return;
		}
		ground(a, dt, F(p["axe_gravity_px_s2"]));
		if (truthy(a["grounded"])) {
			a["stuck"] = true;
			a["vel"] = mb::pair(0.0, 0.0);
			pose(a, 4);
			_emit("axe_stuck", kv({ { "id", a["id"] }, { "pos", a["pos"] } }));
		}
		return;
	} else if (kind == "debris") {
		if (time < F(a["fall_at"])) {
			return;
		}
		if (!truthy(a.get("released", false))) {
			a["released"] = true;
			_emit("props", values_of(a["id"], { { "DRAW", true }, { "DAMAGE", (int64_t)10 } }));
		}
		Array vel = a["vel"];
		vel[1] = F(vel[1]) + F(p["debris_gravity_px_s2"]) * dt;
	}
	const Array vel = a["vel"];
	const double nx = x + F(vel[0]) * dt;
	const double ny = y + F(vel[1]) * dt;
	const double sx = mb::minf(x, nx), sy = mb::minf(y, ny), sw = w + std::fabs(nx - x), sh = h + std::fabs(ny - y);
	if (kind == "fire" || kind == "disc" || kind == "rang" || kind == "debris") {
		for (int64_t n = 0; n < solids.size(); n++) {
			if (mb::overlap(sx, sy, sw, sh, solids[n])) {
				remove(a, "BLOCKED");
				return;
			}
		}
	}
	a["pos"] = mb::pair(nx, ny);
}

void IceBossController::_tick(double dt) {
	time += dt;
	if (state == "small") {
		_small_tick(dt);
	} else if (state == "final_horn") {
		ground(small, dt, F(D(entities, "small")["gravity_px_s2"]));
		if (time + 1e-8 >= deadline) {
			state = "center";
			small["action"] = "idle";
			_emit("transition_to_center");
		}
	} else if (state == "center") {
		Dictionary a = small;
		const double tx = F(Array(large["pos"])[0]) + F(Array(large["size"])[0]) / 2.0 - F(Array(a["size"])[0]) / 2.0;
		const double delta = tx - F(Array(a["pos"])[0]);
		const int64_t sign = delta > 0 ? 1 : -1;
		facing(a, double(sign));
		pose(a, 5);
		put(a, "vel", 0, std::fabs(delta) > 5.0 ? double(sign) * F(D(entities, "small")["run_px_s"]) : 0.0);
		ground(a, dt, 1400.0, false);
		if (std::fabs(delta) <= 5.0) {
			state = "summon";
			deadline = time;
		}
	} else if (state == "summon" && time >= deadline) {
		state = "large";
		_emit("retire_small", kv({ { "id", small["id"] } }));
		_emit("props", values_of(large["id"], { { "DRAW", true } }));
		anim(large, 0, F(D(entities, "large")["rise_s"]));
		_big_state("rise", F(D(entities, "large")["rise_s"]));
		_fall_spikes();
		_emit("shake", kv({ { "magnitude", (int64_t)12 }, { "duration", (int64_t)2600 } }));
	} else if (state == "large") {
		_large_tick(dt);
	} else if (state == "death" && time >= F(large["until"])) {
		state = "done";
		_emit("victory");
	}
	const Array due = pending;
	pending = Array();
	for (int64_t n = 0; n < due.size(); n++) {
		const Array row = due[n];
		const double when = row[0];
		const String kind = row[1];
		const Variant oid = row[2];
		if (when > time + 1e-9) {
			pending.push_back(row);
			continue;
		}
		if (kind == "wave") {
			_wave();
			continue;
		}
		Variant owner;
		if (oid == small["id"] && (state == "small" || state == "center")) {
			owner = small;
		} else if (oid == large["id"] && state == "large") {
			owner = large;
		} else {
			owner = actors.get(oid, Variant());
		}
		if (!is_null(owner)) {
			const Dictionary od = owner;
			if (!text_is(od.get("kind", Variant()), "npc") || !is_null(target(od, F(D(entities, "npc")["release_px"])))) {
				_projectile(od, kind);
			}
		}
	}
	const Array list = actors.values();
	for (int64_t n = 0; n < list.size(); n++) {
		Dictionary a = list[n];
		if (retired.has(a["id"])) {
			continue;
		}
		if (text_is(a["kind"], "npc")) {
			_npc_tick(a, dt);
		} else if (text_is(a["kind"], "egg")) {
			ground(a, dt, 700.0);
			if (truthy(a["grounded"]) && !a.has("landed_at")) {
				a["landed_at"] = time;
			}
			if (truthy(a["grounded"]) && time + 1e-8 >= F(a["landed_at"]) + F(D(entities, "npc")["landing_settle_s"])) {
				const Array apos = a["pos"];
				const Array asize = a["size"];
				const Array cpos = mb::pair(F(apos[0]) + 7.0, F(apos[1]) + F(asize[1]) - 110.0);
				const double duration = F(D(entities, "npc")["emerge_s"]);
				const Dictionary child = _new("npc", a["species"], cpos,
						kv({ { "hp", a["hp"] }, { "pose", (int64_t)1 }, { "grounded", a["grounded"] }, { "owner", a["id"] }, { "action", "emerge" },
								{ "until", time + duration }, { "next_attack", time + duration } }));
				anim(child, 1, duration);
				_emit("hatch", kv({ { "id", child["id"] }, { "egg_id", a["id"] }, { "landed_at", a["landed_at"] },
									  { "ground_wait_s", time - F(a["landed_at"]) }, { "emerge_s", duration } }));
				remove(a);
			}
		} else {
			if (truthy(a.get("warning", false)) && !truthy(a["egg_spawned"]) && time + 1e-8 >= F(a["spawn_at"])) {
				_spawn_egg(a);
			}
			_flying_tick(a, dt);
		}
	}
	if (time + 1e-8 >= next_sync) {
		next_sync += 0.05;
		Array visible;
		if (state == "small" || state == "final_horn" || state == "center" || state == "summon") {
			visible.push_back(small);
		} else if (state == "large") {
			visible.push_back(large);
		}
		visible.append_array(actors.values());
		for (int64_t n = 0; n < visible.size(); n++) {
			const Dictionary a = visible[n];
			_emit("move", kv({ { "id", a["id"] }, { "pos", a["pos"] } }));
			const Variant k = a.get("kind", Variant());
			if (text_is(k, "disc") || text_is(k, "fire")) {
				const Array vel = a["vel"];
				const int64_t f = posmod(int64_t(std::round(Math::rad_to_deg(std::atan2(F(vel[1]), F(vel[0]))))), 360);
				_emit("props", values_of(a["id"], { { "FACING", f } }));
			}
		}
	}
}

Array IceBossController::step(double dt) {
	if (state == "waiting") {
		return drain();
	}
	remainder += dt;
	while (remainder + 1e-10 >= STEP) {
		remainder -= STEP;
		_tick(STEP);
	}
	return drain();
}

Array IceBossController::add_damage(double value, int64_t objid, int64_t) {
	if (value <= 0) {
		return Array();
	}
	if (objid == I(small["id"]) || objid == I(large["id"])) {
		if ((objid == I(small["id"]) && state == "small") || (objid == I(large["id"]) && state == "large" && !text_is(large["action"], "rise"))) {
			if (objid == I(small["id"]) && combat_phase == "approach") {
				_enter_phase("body");
			}
			const double required = phase_requirements()[0];
			phase_damage += mb::minf(value, mb::maxf(0.0, required - phase_damage));
			damage_received += value;
			_emit("props", values_of(objid, { { "HITPOINTS", hp_left() } }));
		}
		return drain();
	}
	const Variant av = actors.get(objid, Variant());
	if (!is_null(av)) {
		Dictionary a = av;
		if (!is_null(a.get("hp", Variant())) && I(a["hp"]) > 0) {
			a["hp"] = mb::maxi(0, I(a["hp"]) - int64_t(value));
			if (I(a["hp"]) == 0) {
				remove(a, "HITPOINTS");
			} else {
				_emit("props", values_of(objid, { { "HITPOINTS", a["hp"] } }));
			}
		}
	}
	return drain();
}

Array IceBossController::native_destroy(int64_t oid, int64_t reason) {
	const Variant av = actors.get(oid, Variant());
	if (!is_null(av)) {
		remove(av, reason == 2 ? "HITPOINTS" : (reason == 5 ? "BLOCKED" : "INTERNAL"));
	}
	return drain();
}

Dictionary IceBossController::status() const {
	const Array req = phase_requirements();
	return kv({ { "state", state }, { "time", Math::snapped(time, 0.001) }, { "wave", wave }, { "volley", volley }, { "large_action", large["action"] },
			{ "small_action", small["action"] }, { "actors", actors.size() }, { "damage", damage_received }, { "shots", shots }, { "kills", npc_kills },
			{ "combat_phase", combat_phase }, { "phase_damage", phase_damage }, { "required_damage", req[0] }, { "min_s", req[1] } });
}

void IceBossController::_bind_methods() {
	ClassDB::bind_static_method("IceBossController", D_METHOD("center", "a"), &IceBossController::center);
	ClassDB::bind_static_method("IceBossController", D_METHOD("dist", "a", "b"), &IceBossController::dist);
	ClassDB::bind_method(D_METHOD("setup", "templates", "dynamic_templates", "entities", "scene", "solids", "ledges", "surfaces", "spikes", "seed",
								 "players_script"),
			&IceBossController::setup);
	ClassDB::bind_method(D_METHOD("emit", "kind", "fields"), &IceBossController::emit, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("drain"), &IceBossController::drain);
	ClassDB::bind_method(D_METHOD("set_players", "all"), &IceBossController::set_players);
	ClassDB::bind_method(D_METHOD("start"), &IceBossController::start);
	ClassDB::bind_method(D_METHOD("phase_elapsed"), &IceBossController::phase_elapsed);
	ClassDB::bind_method(D_METHOD("phase_requirements"), &IceBossController::phase_requirements);
	ClassDB::bind_method(D_METHOD("hp_left"), &IceBossController::hp_left);
	ClassDB::bind_method(D_METHOD("phase_ready"), &IceBossController::phase_ready);
	ClassDB::bind_method(D_METHOD("target", "a", "distance", "side"), &IceBossController::target, DEFVAL(mb::INF), DEFVAL(0));
	ClassDB::bind_method(D_METHOD("full_platform"), &IceBossController::full_platform);
	ClassDB::bind_method(D_METHOD("step", "dt"), &IceBossController::step);
	ClassDB::bind_method(D_METHOD("add_damage", "value", "objid", "player"), &IceBossController::add_damage, DEFVAL(0));
	ClassDB::bind_method(D_METHOD("native_destroy", "oid", "reason"), &IceBossController::native_destroy);
	ClassDB::bind_method(D_METHOD("status"), &IceBossController::status);
	MB_BIND(IceBossController, INT, seed_value)
	MB_BIND(IceBossController, OBJECT, rng)
	MB_BIND(IceBossController, FLOAT, time)
	MB_BIND(IceBossController, FLOAT, remainder)
	MB_BIND(IceBossController, ARRAY, events)
	MB_BIND(IceBossController, DICTIONARY, players)
	MB_BIND(IceBossController, DICTIONARY, actors)
	MB_BIND(IceBossController, DICTIONARY, retired)
	MB_BIND(IceBossController, INT, next_id)
	MB_BIND(IceBossController, STRING, state)
	MB_BIND(IceBossController, FLOAT, engaged)
	MB_BIND(IceBossController, INT, wave)
	MB_BIND(IceBossController, INT, volley)
	MB_BIND(IceBossController, STRING, combat_phase)
	MB_BIND_VAR(IceBossController, phase_started)
	MB_BIND(IceBossController, FLOAT, phase_damage)
	MB_BIND(IceBossController, ARRAY, phase_history)
	MB_BIND(IceBossController, FLOAT, large_next_horn)
	MB_BIND(IceBossController, FLOAT, next_horn)
	MB_BIND(IceBossController, ARRAY, pending)
	MB_BIND(IceBossController, DICTIONARY, fallen)
	MB_BIND(IceBossController, INT, spike_wave)
	MB_BIND(IceBossController, FLOAT, next_sync)
	MB_BIND(IceBossController, DICTIONARY, small)
	MB_BIND(IceBossController, DICTIONARY, large)
	MB_BIND(IceBossController, FLOAT, damage_received)
	MB_BIND(IceBossController, INT, shots)
	MB_BIND(IceBossController, INT, npc_kills)
	MB_BIND(IceBossController, FLOAT, deadline)
}
