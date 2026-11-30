// The Elite Temple of the Lost Mid fought on its own (see mb_lab_missions.h).

#include "mb_lab_missions.h"

#include "world_room_data.h"

#include "../standalone/data/world_data.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

using namespace godot;

namespace mbmission {

namespace {

constexpr double BOSS_SHOOT_ANIM[2] = { 1, 2112 };
constexpr int64_t ZOMBIE_ANIM[2] = { 0, 726 };
constexpr int64_t POSE_WALK = 5, POSE_AIR = 3, POSE_FALL = 1;
constexpr double ZOMBIE_STEP_HZ = 20.0;
constexpr double ZOMBIE_AGGRO_MP = 307200.0;
constexpr double ZOMBIE_AGGRO_VERTICAL_MP = 256000.0;
constexpr double ZOMBIE_HOP_MIN_ABOVE_MP = 25600.0;
constexpr double ZOMBIE_HOP_MAX_DX_MP = 307200.0;
constexpr double ZOMBIE_HOP_BELOW_MIN_DX_MP = 204800.0;
constexpr double ZOMBIE_CONTACT_RANGE = 40.0 * 256.0;
constexpr double ZOMBIE_RAM_VGAP_MP = 64.0 * 256.0;
constexpr double ZOMBIE_DROP_NUDGE_MP = 4.0;
constexpr double ZOMBIE_PACE_MP = 280.0 * 256.0;
constexpr double ZOMBIE_LIFETIME = 1800.0;
constexpr int64_t ZOMBIE_STAND_POSE = 4;
constexpr double ZOMBIE_STAND_S = 0.3;
constexpr double ZOMBIE_FALL_STAND_S = 0.08;
constexpr double ZOMBIE_LAND_STEP_MP = 20.0 * 256.0;
constexpr double ZOMBIE_HOP_LAUNCH_MP_S = 198000.0;
constexpr double ZOMBIE_HOP_GRAVITY_MP_S2 = 352000.0;
constexpr int64_t SEED_DEATH_JITTER_MP = 8192;
constexpr double SEED_HMP = 8192.0;
constexpr double ZOMBIE_WMP = 16384.0;
constexpr double ZOMBIE_HMP = 24576.0;
constexpr int64_t EXIT_TARGET_MP[2] = { 634880, 184320 };
constexpr double EXIT_SPEED_MP_S = 74143.0;
constexpr int64_t DEATH_BURSTS_PER_WAVE = 4;
constexpr double DEATH_WAVE_PERIOD_S = 0.5;
constexpr double BULLET_MOVE_STEP = 0.05;
constexpr double DEATH_END_EXTRA = 2.0;
constexpr double SLICE_HZ = 60.0;
constexpr double TAU = 6.283185307179586;
constexpr double PI = 3.141592653589793;

inline double F(const Variant &v) { return double(v); }
inline int64_t I(const Variant &v) { return int64_t(v); }
inline bool B(const Variant &v) { return v.booleanize(); }
inline Dictionary D(const Variant &v) { return v.get_type() == Variant::DICTIONARY ? Dictionary(v) : Dictionary(); }
inline int64_t roundi(double v) { return int64_t(std::round(v)); }
inline bool is_nil(const Variant &v) { return v.get_type() == Variant::NIL; }

Variant load(const String &map, const String &file) {
	return bs::data::WorldData::load(map, file);
}

Dictionary kv(std::initializer_list<std::pair<const char *, Variant>> items) {
	Dictionary d;
	for (const auto &it : items) d[it.first] = it.second;
	return d;
}

Array pair(const Variant &a, const Variant &b) {
	Array out;
	out.push_back(a);
	out.push_back(b);
	return out;
}

// Vector2(x, y).length(): real_t, as the script's
double vlen(double x, double y) { return double(Vector2(real_t(x), real_t(y)).length()); }

// MissionAdapter.slice_count
int64_t slice_count(double dt) { return std::max<int64_t>(1, int64_t(std::ceil(dt * SLICE_HZ - 1e-6))); }

} // namespace

LabMid::LabMid(int64_t room_seed) {
	map_id = "lab_mid";
	seed_value = room_seed;
	rng.instantiate();
	rng->set_seed(uint64_t(room_seed));
	boss_pos = pair(0.0, 0.0);
	exit_from = pair(0.0, 0.0);
	exit_to = pair(0.0, 0.0);
}

// flat: protocol enums in the recorded templates ({name, value}) to their value
Variant LabMid::flat(const Variant &value) {
	if (value.get_type() == Variant::DICTIONARY) {
		const Dictionary v = value;
		if (v.has("name") && v.has("value") && v.size() == 2) return v["value"];
		Dictionary d;
		const Array keys = v.keys();
		for (int64_t i = 0; i < keys.size(); i++) d[keys[i]] = flat(v[keys[i]]);
		return d;
	}
	if (value.get_type() == Variant::ARRAY) {
		const Array a = value;
		Array out;
		for (int64_t i = 0; i < a.size(); i++) out.push_back(flat(a[i]));
		return out;
	}
	return value;
}

Variant LabMid::objects(std::string *r_error) {
	const Variant sc = load(map_id, "scene"), mech = load(map_id, "mechanics"), tpl = load(map_id, "templates"), dyn = load(map_id, "dynamic-templates"),
				  mot = load(map_id, "rules/motion");
	if (sc.get_type() != Variant::DICTIONARY || mech.get_type() != Variant::DICTIONARY || tpl.get_type() != Variant::DICTIONARY ||
			dyn.get_type() != Variant::DICTIONARY || mot.get_type() != Variant::DICTIONARY) {
		*r_error = "the mid's pack is missing";
		return Variant();
	}
	scene = WorldRoomData::ints(sc);
	mechanics = mech;
	templates = WorldRoomData::ints(tpl);
	dynamic_templates = flat(WorldRoomData::ints(dyn));
	motion = mot;
	timegates = D(load(map_id, "rules/time-gates"));
	zombie_motion = D(load(map_id, "rules/zombie-motion"));
	boss_id = I(Dictionary(scene["boss"])["objid"]);
	return WorldRoomData::template_rows(templates);
}

int64_t LabMid::spawn_id() {
	const Array keys = templates.keys();
	for (int64_t i = 0; i < keys.size(); i++)
		if (B(Dictionary(templates[keys[i]]).get("spawn", false))) return String(keys[i]).to_int();
	return -1;
}

Array LabMid::dynamic_ids() {
	Array out;
	out.push_back(boss_id);
	const Array rows = scene["blocks"];
	for (int64_t i = 0; i < rows.size(); i++) out.push_back(I(Dictionary(rows[i])["objid"]));
	const Dictionary inventory = scene["inventory"];
	for (const char *key : { "lab.closedprevdoor", "lab.falsewall", "lab.nextdoor" }) out.append_array(inventory.get(key, Array()));
	return out;
}

int64_t LabMid::exit_id() {
	return I(Array(Dictionary(scene["inventory"])["lab.nextdoor"])[0]);
}

void LabMid::on_interact(int64_t id) {
	if (door_open && id == exit_id()) host->leave();
}

Dictionary LabMid::wire_props(const String &vid) {
	Dictionary props = D(dynamic_templates.get(vid, Dictionary())).duplicate(true);
	if (props.is_empty()) {
		const Array values = templates.values();
		for (int64_t i = 0; i < values.size(); i++) {
			const Dictionary p = values[i];
			if (String(p.get("vid", "")) == vid) {
				props = p.duplicate(true);
				break;
			}
		}
	}
	props.erase("move");
	return props;
}

// ------------------------------------------------------------------ wire

void LabMid::w_create(int64_t oid, const Dictionary &props) {
	created[oid] = true;
	host->create(oid, WorldRoomData::with_defaults(Dictionary(WorldRoomData::ints(props.duplicate(true)))));
}

void LabMid::w_props(int64_t oid, const Dictionary &values) { host->set_props(oid, values); }

void LabMid::w_destroy(int64_t oid, const String &reason) {
	retired[oid] = true;
	host->destroy(oid, reason_code(reason));
}

void LabMid::w_sound(int64_t oid, const String &name) { host->sound(oid, name); }

int64_t LabMid::alloc() {
	next_objid += 1;
	while (templates.has(String::num_int64(next_objid))) next_objid += 1;
	return next_objid;
}

String LabMid::sound(const String &key, const String &fallback) {
	return String(D(mechanics.get("sounds", Dictionary())).get(key, fallback));
}

// _refresh_players: each player's hurt box centre, in mPixel x2 (r4's)
void LabMid::refresh_players(const Dictionary &players) {
	players_now = Array();
	const Array keys = players.keys();
	for (int64_t i = 0; i < keys.size(); i++) {
		const Dictionary pl = players[keys[i]];
		if (!pl.has("box")) continue;
		const Vector2 c = Rect2(pl["box"]).get_center();
		players_now.push_back(kv({ { "center", pair(double(c.x) * 512.0, double(c.y) * 512.0) } }));
	}
}

Variant LabMid::nearest_center(double ox, double oy) {
	Variant best;
	double bd = std::numeric_limits<double>::infinity();
	for (int64_t i = 0; i < players_now.size(); i++) {
		const Array c = Dictionary(players_now[i])["center"];
		const double d = vlen(F(c[0]) - ox, F(c[1]) - oy);
		if (d < bd) {
			bd = d;
			best = c;
		}
	}
	return best;
}

// ------------------------------------------------------------------ session

void LabMid::step(double dt, const Dictionary &players) {
	refresh_players(players);
	// in 1/60 s slices (MissionAdapter.slice_count)
	const int64_t slices = slice_count(dt);
	for (int64_t i = 0; i < slices; i++) lab_slice(dt / double(slices));
}

void LabMid::lab_slice(double dt) {
	room_time += dt;
	if (phase == "waiting" && !players_now.is_empty()) begin_fight();
	if (phase == "fighting") {
		const Array events = ctl->step(dt);
		for (int64_t i = 0; i < events.size(); i++) {
			handle_event(events[i]);
			if (phase != "fighting") break;
		}
		if (phase == "fighting") {
			step_boss_script();
			step_seeds(dt);
			step_zombies(dt);
			step_bullets(dt);
		}
	} else if (phase == "death") {
		step_seeds(dt);
		step_zombies(dt);
		step_bullets(dt);
		step_death(dt);
	} else if (phase == "done") {
		step_seeds(dt);
		step_zombies(dt);
		step_bullets(dt);
	}
}

void LabMid::begin_fight() {
	boss_template = templates[String::num_int64(boss_id)];
	boss_pos = pair(F(boss_template.get("xmp", 0)), F(boss_template.get("ymp", 0)));
	terrain.instantiate();
	terrain->setup(templates, true);
	const Array rows = scene["blocks"];
	for (int64_t i = 0; i < rows.size(); i++) blocks[I(Dictionary(rows[i])["objid"])] = Dictionary(rows[i]).duplicate();
	phase = "fighting";
	ctl.instantiate();
	ctl->setup(mechanics, timegates, scene["blocks"], boss_id, rng);
	const Dictionary patrol = D(D(mechanics.get("boss_motion", Dictionary())).get("patrol", Dictionary()));
	patrol_next_at = room_time + F(patrol.get("first_patrol_s", 20.5));
}

void LabMid::handle_event(const Dictionary &event) {
	const String kind = String(event["kind"]);
	if (kind == "seed_spawn") {
		emit_seeds(event);
	} else if (kind == "block_destroy") {
		const int64_t objid = I(event["objid"]);
		if (blocks.has(objid)) {
			w_destroy(objid, "HITPOINTS");
			Dictionary block = blocks[objid];
			block["alive"] = false;
		}
	} else if (kind == "volley") {
		emit_volley(event);
	} else if (kind == "boss_segment") {
		if (boss_phase2) {
			const Array anim = ctl->boss_phase2_anim;
			host->anim(boss_id, I(anim[0]), I(anim[1]));
		} else {
			host->anim(boss_id, int64_t(BOSS_SHOOT_ANIM[0]), int64_t(BOSS_SHOOT_ANIM[1]));
		}
	} else if (kind == "boss_phase") {
		boss_phase2 = true;
		const Array anim2 = event.get("anim", pair(int64_t(2), int64_t(4224)));
		host->anim(boss_id, I(anim2[0]), I(anim2[1]));
	} else if (kind == "boss_vulnerable") {
		w_props(boss_id, kv({ { "INVULNERABLE", false } }));
	} else if (kind == "death") {
		begin_death();
	}
}

// _boss_now: where the eye is now (the store's object), else r4's mirror
Array LabMid::boss_now() {
	const Variant p = host->object_props(boss_id);
	if (p.get_type() == Variant::DICTIONARY) {
		const Dictionary props = p;
		return pair(double(I(props.get("xmp", 0))), double(I(props.get("ymp", 0))));
	}
	return boss_pos;
}

Array LabMid::boss_center() {
	const Array p = boss_now();
	return pair(F(p[0]) + F(boss_template.get("wmp", 0)) / 2.0, F(p[1]) + F(boss_template.get("hmp", 0)) / 2.0);
}

Dictionary LabMid::boss_rule() { return D(mechanics.get("boss_motion", Dictionary())); }

double LabMid::boss_speed() {
	const Dictionary rule = D(boss_rule().get("patrol", Dictionary()));
	int64_t dead = Array(scene["blocks"]).size();
	if (ctl.is_valid()) dead -= ctl->alive_count();
	const int64_t level = std::min(std::max<int64_t>(0, dead - 1), I(rule.get("speed_level_max", 7)));
	return F(rule.get("speed_base_mp_s", 54690)) + double(level) * F(rule.get("speed_step_mp_s", 5860));
}

int64_t LabMid::leg_dt(double x0, double y0, double x1, double y1, double speed) {
	if (speed <= 0.0) return 1;
	return std::max<int64_t>(1, roundi(vlen(x1 - x0, y1 - y0) / speed * 1000.0));
}

Variant LabMid::pick(const Array &list) { return list[rng->randi_range(0, int32_t(list.size() - 1))]; }

Array LabMid::next_patrol_move() {
	const Dictionary rule = D(boss_rule().get("patrol", Dictionary()));
	Array default_bands;
	{
		Array b;
		b.push_back(int64_t(-122880));
		b.push_back(int64_t(0));
		b.push_back(int64_t(122880));
		default_bands.push_back(b);
	}
	const Array band = pick(rule.get("bands_mp", default_bands));
	const int64_t ymin = I(band[0]), ymid = I(band[1]), ymax = I(band[2]);
	const int64_t left = I(rule.get("x_left_mp", 81920)), mid = I(rule.get("x_mid_mp", 311296)), right = I(rule.get("x_right_mp", 540672));
	const double speed = boss_speed();
	const Array pos = boss_now();
	Array points;
	points.push_back(kv({ { "dt", leg_dt(F(pos[0]), F(pos[1]), double(mid), double(ymin), speed) }, { "xmp", mid }, { "ymp", ymin } }));
	int64_t tour[8][2];
	if (rng->randf() < 0.5) {
		const int64_t t[8][2] = { { right, ymin }, { right, ymid }, { right, ymax }, { mid, ymax }, { left, ymax }, { left, ymid }, { left, ymin }, { mid, ymin } };
		std::copy(&t[0][0], &t[0][0] + 16, &tour[0][0]);
	} else {
		const int64_t t[8][2] = { { left, ymin }, { left, ymid }, { left, ymax }, { mid, ymax }, { right, ymax }, { right, ymid }, { right, ymin }, { mid, ymin } };
		std::copy(&t[0][0], &t[0][0] + 16, &tour[0][0]);
	}
	int64_t px = mid, py = ymin;
	for (const auto &t : tour) {
		points.push_back(kv({ { "dt", leg_dt(double(px), double(py), double(t[0]), double(t[1]), speed) }, { "xmp", t[0] }, { "ymp", t[1] } }));
		px = t[0];
		py = t[1];
	}
	Array default_rest;
	default_rest.push_back(pair(int64_t(303104), int64_t(-73728)));
	const Array rest = pick(rule.get("rest_points_mp", default_rest));
	points.push_back(kv({ { "dt", leg_dt(double(px), double(py), F(rest[0]), F(rest[1]), speed) }, { "xmp", I(rest[0]) }, { "ymp", I(rest[1]) } }));
	double duration = 0.0;
	for (int64_t i = 0; i < points.size(); i++) duration += F(Dictionary(points[i])["dt"]) / 1000.0;
	Array default_gaps;
	default_gaps.push_back(12.9);
	Array out;
	out.push_back(kv({ { "waypoint", kv({ { "points", points } }) } }));
	out.push_back(duration);
	out.push_back(F(pick(rule.get("hover_gaps_s", default_gaps))));
	return out;
}

void LabMid::apply_boss_move(const Dictionary &move) { w_props(boss_id, kv({ { "MOVE", move } })); }

double LabMid::body_damage_fraction() {
	if (!ctl.is_valid()) return 0.0;
	return std::max(0.0, ctl->boss_damage / std::max(1.0, ctl->boss_body_hp));
}

String LabMid::body_movement_mode() {
	const Dictionary rule = D(boss_rule().get("dance", Dictionary()));
	const double fraction = body_damage_fraction();
	if (fraction >= F(rule.get("orbit_damage_fraction", 0.7))) return "orbit";
	if (fraction >= F(rule.get("rapid_damage_fraction", 0.5))) return "rush";
	return "wander";
}

void LabMid::dance_begin_move() {
	const String mode = body_movement_mode();
	dance_mode = mode;
	if (mode == "orbit") dance_dash();
	else dance_wander(mode);
}

void LabMid::dance_wander(const String &mode) {
	const Dictionary rule = D(boss_rule().get("dance", Dictionary()));
	Array default_bounds;
	for (int64_t v : { int64_t(81920), int64_t(-122880), int64_t(540672), int64_t(122880) }) default_bounds.push_back(v);
	const Array b = rule.get("wander_bounds_mp", default_bounds);
	const int64_t grid = std::max<int64_t>(1, I(rule.get("wander_grid_mp", 256)));
	const int64_t tx = int64_t(rng->randi_range(int32_t(I(b[0]) / grid), int32_t(I(b[2]) / grid))) * grid;
	const int64_t ty = int64_t(rng->randi_range(int32_t(I(b[1]) / grid), int32_t(I(b[3]) / grid))) * grid;
	double speed = F(rule.get("dash_speed_mp_s", 105470));
	if (body_damage_fraction() < F(rule.get("speed_damage_fraction", 0.25))) speed = F(rule.get("first_dash_speed_mp_s", 95730));
	const Array pos = boss_now();
	const int64_t duration = leg_dt(F(pos[0]), F(pos[1]), double(tx), double(ty), speed);
	const bool rush = mode == "rush";
	Array default_hold;
	default_hold.push_back(rush ? 1.4 : 4.6);
	dance_hold = F(pick(rule.get(rush ? "short_hold_s" : "long_hold_s", default_hold)));
	dance_pending = Variant();
	apply_boss_move(kv({ { "to", kv({ { "xmp", tx }, { "ymp", ty }, { "dt", duration } }) } }));
	dance_state = "wander_dash";
	dance_due = room_time + double(duration) / 1000.0;
}

void LabMid::enter_dance() {
	boss_phase = "post";
	dance_state = "idle";
	dance_due = room_time + F(D(boss_rule().get("dance", Dictionary())).get("entry_delay_s", 1.08));
	dance_pending = Variant();
	dance_mode = Variant();
	dance_hold = 0.0;
}

Array LabMid::next_dance_radius() {
	const Dictionary rule = D(boss_rule().get("dance", Dictionary()));
	Array default_samples;
	default_samples.push_back(kv({ { "radiusamp", int64_t(103168) }, { "period", int64_t(5251) } }));
	const Dictionary sample = pick(rule.get("orbit_samples", default_samples));
	return pair(I(sample["radiusamp"]), I(sample["period"]));
}

void LabMid::dance_dash() {
	const Dictionary rule = D(boss_rule().get("dance", Dictionary()));
	const Array center = rule.get("center_mp", pair(int64_t(319488), int64_t(73728)));
	const Array rp = next_dance_radius();
	const int64_t tx = I(center[0]), ty = I(center[1]) - I(rp[0]);
	const double speed = F(rule.get("dash_speed_mp_s", 105470));
	const Array pos = boss_now();
	const int64_t dt = leg_dt(F(pos[0]), F(pos[1]), double(tx), double(ty), speed);
	apply_boss_move(kv({ { "to", kv({ { "xmp", tx }, { "ymp", ty }, { "dt", dt } }) } }));
	dance_state = "dash";
	dance_due = room_time + double(dt) / 1000.0;
	dance_pending = rp;
}

void LabMid::dance_ellipse() {
	const Dictionary rule = D(boss_rule().get("dance", Dictionary()));
	const Array center = rule.get("center_mp", pair(int64_t(319488), int64_t(73728)));
	const Array rp = !is_nil(dance_pending) ? Array(dance_pending) : next_dance_radius();
	apply_boss_move(kv({ { "elliptical", kv({ { "xmp", I(center[0]) }, { "ymp", I(center[1]) }, { "radiusamp", I(rp[0]) },
												 { "angle", I(rule.get("angle_deg", 270)) }, { "period", I(rp[1]) } }) } }));
	dance_state = "ellipse";
	dance_due = room_time + std::max(0.05, F(rp[1]) / 1000.0);
	dance_pending = Variant();
}

void LabMid::step_boss_script() {
	const double now = room_time;
	if (boss_phase == "patrol") {
		if (is_nil(patrol_next_at)) patrol_next_at = now;
		if (!is_nil(patrol_move)) {
			if (now + 1e-9 >= patrol_ends) {
				patrol_move = Variant();
				patrol_next_at = now + patrol_hover;
			}
		} else if (ctl.is_valid() && ctl->vulnerable) {
			enter_dance();
		} else if (now + 1e-9 >= F(patrol_next_at)) {
			const Array plan = next_patrol_move();
			apply_boss_move(plan[0]);
			patrol_move = plan[0];
			patrol_ends = now + F(plan[1]);
			patrol_hover = F(plan[2]);
		}
	}
	if (boss_phase == "post") {
		const Dictionary rule = D(boss_rule().get("dance", Dictionary()));
		int guard = 0;
		while (guard < 4) {
			guard += 1;
			if (now + 1e-9 < dance_due) break;
			const String st = is_nil(dance_state) ? String() : String(dance_state);
			if (is_nil(dance_state) || st == "idle" || st == "wander_hold" || st == "orbit_end") {
				dance_begin_move();
			} else if (st == "wander_dash") {
				dance_state = "wander_hold";
				dance_due += dance_hold;
			} else if (st == "dash") {
				dance_state = "orbit_start";
				Array gaps;
				gaps.push_back(0.1);
				dance_due += F(pick(rule.get("orbit_start_gaps_s", gaps)));
			} else if (st == "orbit_start") {
				dance_ellipse();
			} else if (st == "ellipse") {
				dance_state = "orbit_end";
				Array gaps;
				gaps.push_back(0.05);
				dance_due += F(pick(rule.get("orbit_end_gaps_s", gaps)));
			} else {
				break;
			}
		}
	}
	boss_pos = boss_now();
}

// _emit_seeds: ballistic seeds (the client flies them by their velocity
// law; the host mirrors the curve, r4's fitted constants)
void LabMid::emit_seeds(const Dictionary &event) {
	const int64_t count = I(event.get("count", 0));
	const Dictionary block = D(blocks.get(I(event.get("objid", 0)), Dictionary()));
	double bx = F(block.get("xmp", 0));
	double by = F(block.get("ymp", 0));
	if (!is_nil(block.get("relative_to", Variant()))) {
		const Array bp = boss_now();
		bx = F(bp[0]) + F(block.get("offset_x", 0));
		by = F(bp[1]) + F(block.get("offset_y", 0));
	}
	const int64_t jitter = I(D(mechanics.get("seeds", Dictionary())).get("spawn_jitter_mp", SEED_DEATH_JITTER_MP));
	const double cx = bx + F(block.get("wmp", 65536)) / 2.0;
	const double cy = by + F(block.get("hmp", 65536)) / 2.0;
	const Dictionary physics = D(D(motion.get("seeds", Dictionary())).get("mirror_physics", Dictionary()));
	const double kx = F(physics.get("kx", 3.93));
	const double ky = F(physics.get("ky", 4.66));
	const Variant source = event.get("source", Variant());
	const bool death = source.get_type() == Variant::STRING && String(source) == "death";
	for (int64_t i = 0; i < count; i++) {
		const double x = death ? cx : cx + double(rng->randi_range(int32_t(-jitter), int32_t(jitter)));
		const double y = death ? cy : cy + double(rng->randi_range(int32_t(-jitter), int32_t(jitter)));
		const int64_t xvel = rng->randi_range(-7500, 7500);
		const int64_t yvel = rng->randi_range(-25000, -20000);
		const int64_t objid = alloc();
		Dictionary props = wire_props("lab.zombieseed");
		props["xmp"] = int64_t(x);
		props["ymp"] = int64_t(y);
		props["move"] = kv({ { "vel", kv({ { "xvel", xvel }, { "yvel", yvel }, { "yaccel", int64_t(20) } }) } });
		w_create(objid, props);
		seeds[objid] = kv({ { "x", x }, { "y", y }, { "vx", kx * double(xvel) }, { "vy", ky * double(yvel) }, { "age", 0.0 } });
	}
}

void LabMid::step_seeds(double dt) {
	const double gravity = F(D(D(motion.get("seeds", Dictionary())).get("mirror_physics", Dictionary())).get("gravity_mp_s2", 78664.0));
	const Array ids = seeds.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		const Variant objid = ids[i];
		Dictionary seed = seeds[objid];
		const double old_y = F(seed["y"]);
		seed["age"] = F(seed["age"]) + dt;
		seed["vy"] = F(seed["vy"]) + gravity * dt;
		seed["x"] = F(seed["x"]) + F(seed["vx"]) * dt;
		seed["y"] = F(seed["y"]) + F(seed["vy"]) * dt;
		Variant landing;
		if (F(seed["vy"]) > 0.0) landing = terrain->seed_hit(F(seed["x"]), old_y, F(seed["y"]));
		if (F(seed["age"]) >= 6.0 || !is_nil(landing)) {
			if (!is_nil(landing) && rng->randf() < F(D(mechanics.get("sounds", Dictionary())).get("zspawn_chance", 0.0)))
				w_sound(I(objid), sound("zombie_spawn", "lab.zspawn"));
			w_destroy(I(objid), "BLOCKED");
			seeds.erase(objid);
			if (!is_nil(landing)) spawn_zombie(F(seed["x"]), F(landing) + SEED_HMP - ZOMBIE_HMP);
		}
	}
}

Dictionary LabMid::zombie_rules() { return D(zombie_motion.get("rules", Dictionary())); }

Dictionary LabMid::zombie_ai() {
	const Dictionary rule = D(mechanics.get("zombie", Dictionary()));
	Dictionary land = kv({ { "climb", 1.749 }, { "flat", 2.948 }, { "drop", 2.181 }, { "fall", 3.082 } });
	land.merge(D(rule.get("land_walk_s", Dictionary())), true);
	return kv({ { "aggro", F(rule.get("aggro_range_mp", ZOMBIE_AGGRO_MP)) }, { "aggro_y", F(rule.get("aggro_vertical_range_mp", ZOMBIE_AGGRO_VERTICAL_MP)) },
			{ "hop_above", F(rule.get("hop_min_above_mp", ZOMBIE_HOP_MIN_ABOVE_MP)) }, { "hop_dx", F(rule.get("hop_max_dx_mp", ZOMBIE_HOP_MAX_DX_MP)) },
			{ "hop_below_dx", F(rule.get("hop_min_dx_below_mp", ZOMBIE_HOP_BELOW_MIN_DX_MP)) }, { "land_walk", land } });
}

bool LabMid::zombie_may_hop(const Dictionary &zombie, const Dictionary &ai, double adx, double py) {
	if (adx > F(ai["hop_dx"])) return false;
	if (F(zombie["y"]) + F(zombie["h"]) * 0.5 - py >= F(ai["hop_above"])) return true;
	return adx >= F(ai["hop_below_dx"]);
}

bool LabMid::zombie_over_ledge(const Dictionary &zombie) {
	const Variant objid = terrain->support(F(zombie["x"]), F(zombie["y"]), F(zombie["w"]), F(zombie["h"]));
	if (is_nil(objid)) return false;
	const Array surfaces = terrain->surfaces;
	for (int64_t i = 0; i < surfaces.size(); i++) {
		const Array s = surfaces[i];
		if (s[0] == objid) return I(s[2]) == 2;
	}
	return false;
}

void LabMid::zombie_drop_through(int64_t objid, Dictionary zombie) {
	zombie["grounded"] = false;
	zombie["vy"] = 0.0;
	zombie["vx"] = 0.0;
	zombie["air_kind"] = "fall";
	zombie["walk_time"] = 0.0;
	zombie["y"] = F(zombie["y"]) + ZOMBIE_DROP_NUDGE_MP;
	zombie_pose(objid, zombie, POSE_FALL);
}

bool LabMid::zombie_in_aggro(const Dictionary &zombie, const Dictionary &ai, double px, double py) {
	const double dx = px - (F(zombie["x"]) + F(zombie["w"]) * 0.5);
	const double dy = py - (F(zombie["y"]) + F(zombie["h"]) * 0.5);
	return std::pow(dx / F(ai["aggro"]), 2) + std::pow(dy / F(ai["aggro_y"]), 2) <= 1.0;
}

double LabMid::zombie_pace(int64_t objid, Dictionary zombie, double dx, double walk) {
	const int64_t facing = std::fabs(dx) > ZOMBIE_PACE_MP ? (dx > 0.0 ? 1 : -1) : I(zombie.get("facing", 1));
	zombie_facing(objid, zombie, facing);
	return walk * double(facing);
}

double LabMid::zombie_patrol(int64_t objid, Dictionary zombie, double walk) {
	int64_t facing = I(zombie.get("facing", 1));
	double vx = walk * double(facing);
	const double ahead = F(zombie["x"]) + (vx >= 0.0 ? F(zombie["w"]) : -F(zombie["w"]));
	if (is_nil(terrain->support(ahead, F(zombie["y"]), F(zombie["w"]), F(zombie["h"])))) {
		facing = -facing;
		zombie_facing(objid, zombie, facing);
		vx = walk * double(facing);
	}
	return vx;
}

void LabMid::zombie_pose(int64_t objid, Dictionary zombie, int64_t pose) {
	if (I(zombie.get("pose", -1)) == pose) return;
	zombie["pose"] = pose;
	w_props(objid, kv({ { "POSE", pose } }));
}

void LabMid::zombie_facing(int64_t objid, Dictionary zombie, int64_t facing) {
	if (I(zombie.get("facing", 0)) == facing) return;
	zombie["facing"] = facing;
	w_props(objid, kv({ { "FACING", facing > 0 ? int64_t(0) : int64_t(180) } }));
}

void LabMid::spawn_zombie(double x, double y) {
	const int64_t objid = alloc();
	Dictionary props = wire_props("lab.pogozombie");
	props["xmp"] = int64_t(x);
	props["ymp"] = int64_t(y);
	const Dictionary zmodel = D(motion.get("zombies", Dictionary()));
	props["hitpoints"] = I(D(zmodel.get("props", Dictionary())).get("hitpoints", 400));
	w_create(objid, props);
	const Dictionary anim = D(zombie_rules().get("animprops", Dictionary()));
	host->anim(objid, I(anim.get("animid", ZOMBIE_ANIM[0])), I(anim.get("time", ZOMBIE_ANIM[1])));
	zombies[objid] = kv({ { "hp", int64_t(400) }, { "x", x }, { "y", y }, { "w", ZOMBIE_WMP }, { "h", ZOMBIE_HMP }, { "vy", 0.0 }, { "vx", 0.0 },
			{ "grounded", true }, { "air_kind", Variant() }, { "hop_from_y", y }, { "walk_time", 0.0 }, { "pose", ZOMBIE_STAND_POSE },
			{ "facing", int64_t(1) }, { "stand_left", ZOMBIE_STAND_S }, { "expire", room_time + F(zmodel.get("lifetime_s", ZOMBIE_LIFETIME)) },
			{ "next_move", 0.0 } });
	w_props(objid, kv({ { "POSE", ZOMBIE_STAND_POSE } }));
}

void LabMid::zombie_hop(int64_t objid, Dictionary zombie, double vx) {
	const Dictionary rules = zombie_rules();
	const double launch = F(rules.get("hop_launch_mp_s", ZOMBIE_HOP_LAUNCH_MP_S));
	const double hop_v = F(rules.get("hop_horizontal_mp_s", 0.0));
	if (vx != 0.0 && hop_v != 0.0) vx = vx > 0.0 ? hop_v : -hop_v;
	zombie["vy"] = -launch;
	zombie["vx"] = vx;
	zombie["grounded"] = false;
	zombie["walk_time"] = 0.0;
	zombie["air_kind"] = "hop";
	zombie["hop_from_y"] = zombie["y"];
	zombie_pose(objid, zombie, POSE_AIR);
}

Dictionary LabMid::body_step(Dictionary zombie, double dt, double vx, double gravity) {
	Dictionary body = kv({ { "x", zombie["x"] }, { "y", zombie["y"] }, { "w", zombie["w"] }, { "h", zombie["h"] }, { "vy", zombie["vy"] },
			{ "grounded", zombie["grounded"] } });
	terrain->step(body, dt, vx, gravity, 160000.0);
	zombie["x"] = body["x"];
	zombie["y"] = body["y"];
	zombie["vy"] = body["vy"];
	zombie["grounded"] = body["grounded"];
	return body;
}

void LabMid::step_zombies(double dt) {
	const Dictionary rules = zombie_rules();
	const Dictionary model = D(motion.get("zombies", Dictionary()));
	const double gravity = F(rules.get("hop_gravity_mp_s2", model.get("gravity_mp_s2", ZOMBIE_HOP_GRAVITY_MP_S2)));
	const double walk = F(rules.get("walk_speed_mp_s", model.get("walk_speed_mp_s", 29411.0)));
	const double walk_duration = F(rules.get("walk_duration_s", 1.7));
	const Dictionary ai = zombie_ai();
	const Array ids = zombies.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		const Variant key = ids[i];
		const int64_t objid = I(key);
		Dictionary zombie = zombies[key];
		if (room_time >= F(zombie["expire"])) {
			w_destroy(objid, "LIFETIME");
			zombies.erase(key);
			continue;
		}
		const bool was_airborne = !B(zombie["grounded"]);
		double vx = 0.0;
		bool chasing = false;
		const Variant target = nearest_center(F(zombie["x"]) + F(zombie["w"]) / 2.0, F(zombie["y"]) + F(zombie["h"]) / 2.0);
		if (F(zombie.get("stand_left", 0.0)) > 0.0) {
			zombie["stand_left"] = F(zombie["stand_left"]) - dt;
			if (F(zombie["stand_left"]) > 0.0) {
				body_step(zombie, dt, 0.0, gravity);
				continue;
			}
			zombie_pose(objid, zombie, POSE_WALK);
		}
		double px = 0.0, py = 0.0;
		if (B(zombie["grounded"])) {
			zombie["walk_time"] = F(zombie.get("walk_time", 0.0)) + dt;
			if (is_nil(target)) {
				vx = zombie_patrol(objid, zombie, walk);
			} else {
				px = F(Array(target)[0]);
				py = F(Array(target)[1]);
				const double dx = px - (F(zombie["x"]) + F(zombie["w"]) * 0.5);
				const double adx = std::fabs(dx);
				chasing = zombie_in_aggro(zombie, ai, px, py);
				if (!chasing) {
					vx = zombie_patrol(objid, zombie, walk);
				} else {
					const double gap_y = (F(zombie["y"]) + F(zombie["h"]) * 0.5) - py;
					const bool may_hop = zombie_may_hop(zombie, ai, adx, py);
					const bool below = gap_y < -ZOMBIE_RAM_VGAP_MP;
					if (below && !may_hop && room_time >= F(zombie.get("hop_cool", 0.0)) && zombie_over_ledge(zombie)) zombie_drop_through(objid, zombie);
					else vx = zombie_pace(objid, zombie, dx, walk);
					if (may_hop && room_time >= F(zombie.get("hop_cool", 0.0))) {
						const int64_t toward = adx > ZOMBIE_CONTACT_RANGE ? (dx > 0.0 ? 1 : -1) : I(zombie.get("facing", 1));
						zombie_hop(objid, zombie, walk * double(toward));
						zombie["hop_cool"] = room_time + walk_duration + 0.15;
					}
				}
			}
		} else {
			vx = F(zombie.get("vx", 0.0));
		}
		const Dictionary body = body_step(zombie, dt, vx, gravity);
		if (B(body.get("blocked", false)) && B(zombie["grounded"])) {
			if (chasing && !is_nil(target) && zombie_may_hop(zombie, ai, std::fabs(px - F(zombie["x"]) - F(zombie["w"]) * 0.5), py) &&
					room_time >= F(zombie.get("hop_cool", 0.0))) {
				zombie_hop(objid, zombie, 0.0);
				zombie["hop_cool"] = room_time + walk_duration + 0.15;
			} else {
				const int64_t facing = -I(zombie.get("facing", 1));
				zombie_facing(objid, zombie, facing);
				body_step(zombie, dt, walk * double(facing), gravity);
			}
		}
		if (!B(zombie["grounded"]) && is_nil(zombie.get("air_kind", Variant()))) {
			zombie["air_kind"] = F(zombie["vy"]) < 0.0 ? "hop" : "fall";
			if (String(zombie["air_kind"]) == "fall") zombie_pose(objid, zombie, POSE_FALL);
		}
		if (B(zombie["grounded"]) && was_airborne) {
			const Variant air_kind = zombie.get("air_kind", Variant());
			zombie.erase("air_kind");
			zombie["walk_time"] = 0.0;
			zombie["vx"] = 0.0;
			const Dictionary land_walk = ai["land_walk"];
			if (air_kind.get_type() == Variant::STRING && String(air_kind) == "fall") {
				zombie["stand_left"] = ZOMBIE_FALL_STAND_S;
				zombie["hop_cool"] = room_time + F(land_walk["fall"]);
				zombie_pose(objid, zombie, ZOMBIE_STAND_POSE);
			} else {
				const double dy = F(zombie["y"]) - F(zombie.get("hop_from_y", zombie["y"]));
				const char *step_kind = dy < -ZOMBIE_LAND_STEP_MP ? "climb" : (dy > ZOMBIE_LAND_STEP_MP ? "drop" : "flat");
				zombie["hop_cool"] = room_time + F(land_walk[step_kind]);
				zombie_pose(objid, zombie, POSE_WALK);
			}
			w_sound(objid, sound("zombie_land", "lab.pogo"));
		}
		if (room_time >= F(zombie["next_move"])) {
			host->move_to_mp(objid, double(int64_t(F(zombie["x"]))), double(int64_t(F(zombie["y"]))), roundi(1000.0 / ZOMBIE_STEP_HZ));
			zombie["next_move"] = room_time + 1.0 / ZOMBIE_STEP_HZ;
		}
	}
}

void LabMid::emit_volley(const Dictionary &event) {
	const Dictionary model = D(motion.get("bullets", Dictionary()));
	const int64_t count = I(event.get("count", 2));
	const Array c = boss_center();
	Array angles, origins;
	if (count >= 5) {
		const Array patterns = D(model.get("five_shot", Dictionary())).get("angles", Array());
		if (!patterns.is_empty()) angles = Array(patterns[dense_index % patterns.size()]).duplicate();
		else
			for (double a : { 0.0, 72.0, 144.0, 216.0, 288.0 }) angles.push_back(a);
		dense_index += 1;
		for (int64_t i = 0; i < angles.size(); i++) origins.push_back(c);
	} else {
		const Array patterns2 = D(model.get("two_shot", Dictionary())).get("angles", Array());
		if (!patterns2.is_empty()) angles = Array(patterns2[pair_index % patterns2.size()]).duplicate();
		else angles = pair(0.0, 180.0);
		pair_index += 1;
		const Dictionary mounts = D(model.get("mounts", Dictionary()));
		const Array right = mounts.get("right_mp", pair(int64_t(0), int64_t(0)));
		const Array left = mounts.get("left_mp", pair(int64_t(0), int64_t(0)));
		origins.push_back(pair(F(c[0]) + F(right[0]), F(c[1]) + F(right[1])));
		origins.push_back(pair(F(c[0]) + F(left[0]), F(c[1]) + F(left[1])));
		while (origins.size() < angles.size()) origins.push_back(c);
	}
	const int64_t n = std::min(origins.size(), angles.size());
	for (int64_t i = 0; i < n; i++) {
		const Array o = origins[i];
		spawn_bullet(F(o[0]), F(o[1]), F(angles[i]));
	}
}

void LabMid::spawn_bullet(double x, double y, double angle) {
	const int64_t objid = alloc();
	Dictionary props = wire_props("lab.sbullet");
	props["xmp"] = int64_t(x);
	props["ymp"] = int64_t(y);
	// posmod(int(angle), 360)
	int64_t facing = int64_t(angle) % 360;
	if (facing < 0) facing += 360;
	props["facing"] = facing;
	w_create(objid, props);
	w_sound(objid, sound("bullet_fire", "lab.bullet"));
	const double speed = F(D(motion.get("bullets", Dictionary())).get("speed_mp_s", Dictionary(mechanics["bullets"])["speed"]));
	const double rad = angle * (PI / 180.0);
	bullets[objid] = kv({ { "x", x }, { "y", y }, { "vx", std::cos(rad) * speed }, { "vy", std::sin(rad) * speed }, { "next_move", room_time } });
}

void LabMid::step_bullets(double dt) {
	const Array ids = bullets.keys();
	for (int64_t i = 0; i < ids.size(); i++) {
		const Variant key = ids[i];
		Dictionary b = bullets[key];
		const Array start = pair(F(b["x"]), F(b["y"]));
		b["x"] = F(b["x"]) + F(b["vx"]) * dt;
		b["y"] = F(b["y"]) + F(b["vy"]) * dt;
		if (terrain->bullet_hit(start, pair(b["x"], b["y"]))) {
			w_destroy(I(key), "BLOCKED");
			bullets.erase(key);
			continue;
		}
		if (room_time >= F(b["next_move"])) {
			host->move_to_mp(I(key), double(int64_t(F(b["x"]))), double(int64_t(F(b["y"]))), roundi(BULLET_MOVE_STEP * 1000.0));
			b["next_move"] = room_time + BULLET_MOVE_STEP;
		}
	}
}

void LabMid::begin_death() {
	if (phase == "death" || phase == "done") return;
	phase = "death";
	death_time = 0.0;
	corpse_done = false;
	const Dictionary rule = D(D(timegates.get("rules", Dictionary())).get("death", Dictionary()));
	const Array target = rule.get("exit_target_mp", pair(EXIT_TARGET_MP[0], EXIT_TARGET_MP[1]));
	const double speed = F(rule.get("exit_speed_mp_s", EXIT_SPEED_MP_S));
	death_wave_bursts = I(rule.get("bursts_per_wave", DEATH_BURSTS_PER_WAVE));
	death_wave_period = F(rule.get("wave_period_s", DEATH_WAVE_PERIOD_S));
	exit_from = boss_now();
	exit_to = pair(F(target[0]), F(target[1]));
	death_duration = std::max(0.1, vlen(F(exit_to[0]) - F(exit_from[0]), F(exit_to[1]) - F(exit_from[1])) / speed);
	death_waves = std::max<int64_t>(1, int64_t(std::ceil(death_duration / death_wave_period)));
	death_wave_index = 0;
	w_props(boss_id, kv({ { "MOVE", kv({ { "to", kv({ { "xmp", int64_t(F(exit_to[0])) }, { "ymp", int64_t(F(exit_to[1])) },
														   { "dt", roundi(death_duration * 1000.0) } }) } }) } }));
}

void LabMid::spawn_burst() {
	const int64_t objid = alloc();
	Dictionary props = wire_props("lab.bossx");
	const double angle = double(rng->randf()) * TAU;
	const double distance = double(rng->randf()) * 96.0 * 256.0;
	props["xmp"] = int64_t(F(boss_pos[0]) + std::cos(angle) * distance);
	props["ymp"] = int64_t(F(boss_pos[1]) + std::sin(angle) * distance);
	w_create(objid, props);
	w_sound(objid, sound("death_burst", "lab.bossx"));
}

// _open_door: the entrance opens, the false wall drops, the next door is
// made usable (r4 leaves its own exit to the client's door)
void LabMid::open_door() {
	const Dictionary inventory = scene["inventory"];
	const Array prev = inventory.get("lab.closedprevdoor", Array());
	for (int64_t i = 0; i < prev.size(); i++) w_props(I(prev[i]), kv({ { "VID", "lab.prevdoor" } }));
	const Array walls = inventory.get("lab.falsewall", Array());
	for (int64_t i = 0; i < walls.size(); i++) w_destroy(I(walls[i]), "INTERNAL");
	w_props(exit_id(), kv({ { "INTERACT", int64_t(1) } }));
	door_open = true;
	host->victory();
}

void LabMid::step_death(double dt) {
	death_time += dt;
	const double progress = std::min(1.0, death_time / death_duration);
	boss_pos = pair(F(exit_from[0]) + (F(exit_to[0]) - F(exit_from[0])) * progress, F(exit_from[1]) + (F(exit_to[1]) - F(exit_from[1])) * progress);
	const int64_t due = std::min(death_waves, int64_t(death_time / death_wave_period) + 1);
	while (death_wave_index < due) {
		for (int64_t i = 0; i < death_wave_bursts; i++) spawn_burst();
		death_wave_index += 1;
	}
	if (!corpse_done && death_time >= 0.5) {
		corpse_done = true;
		open_door();
	}
	if (death_time >= death_duration + DEATH_END_EXTRA) phase = "done";
}

void LabMid::on_damage(int64_t id, int64_t dealt) {
	if (dealt <= 0) return;
	if (blocks.has(id)) {
		if (phase == "fighting" && ctl.is_valid()) {
			ctl->add_damage(double(dealt), id);
			const Array events = ctl->drain();
			for (int64_t i = 0; i < events.size(); i++) handle_event(events[i]);
		}
	} else if (id == boss_id) {
		if (phase == "fighting" && ctl.is_valid()) {
			ctl->add_damage(double(dealt), id);
			w_props(boss_id, kv({ { "HITPOINTS", roundi(ctl->boss_hp) } }));
			const Array events = ctl->drain();
			for (int64_t i = 0; i < events.size(); i++) handle_event(events[i]);
		}
	} else if (zombies.has(id)) {
		Dictionary z = zombies[id];
		z["hp"] = I(z["hp"]) - dealt;
		if (I(z["hp"]) <= 0) {
			w_destroy(id, "HITPOINTS");
			zombies.erase(id);
			host->drop_supply(map_id, Vector2(real_t((F(z["x"]) + F(z["w"]) * 0.5) / 256.0), real_t((F(z["y"]) + F(z["h"]) * 0.5) / 256.0)));
		} else {
			w_props(id, kv({ { "HITPOINTS", I(z["hp"]) } }));
		}
	}
}

void LabMid::on_native_destroy(int64_t id, int64_t) {
	bullets.erase(id);
	seeds.erase(id);
}

} // namespace mbmission
