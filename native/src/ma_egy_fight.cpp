// Lane MA, G6: see ma_egy_fight.h. Each function names the egy_fight.gd
// (EgyFight) one it follows.
#include "ma_egy_fight.h"

#include "egy_drones.h"
#include "egy_shots.h"

#include <godot_cpp/core/math.hpp>

#include <algorithm>
#include <cmath>

using namespace godot;

namespace maegy {

namespace {

const Vector2 VINF = Vector2(INFINITY, INFINITY);
inline bool finite(const Vector2 &v) {
	return std::isfinite(v.x) && std::isfinite(v.y);
}
inline double lerpd(double a, double b, double w) {
	return a + (b - a) * w;
}
inline double clampd(double v, double lo, double hi) {
	return v < lo ? lo : (v > hi ? hi : v);
}

const Arena &AR() {
	return Arena::get();
}
double D(const char *k) {
	return (double)AR().all.get(String(k), 0.0);
}
int64_t I(const char *k) {
	return (int64_t)AR().all.get(String(k), (int64_t)0);
}
Variant VAL(const char *k) {
	return AR().all.get(String(k), Variant());
}

// egy_physics.cpp's Transform2D arithmetic for a translation (Rect2 xform,
// Rect2::expand_to), to place a static body at once
void expand_to(Rect2 &r, const Vector2 &p_vector) {
	Vector2 begin = r.position;
	Vector2 end = r.position + r.size;
	if (p_vector.x < begin.x) begin.x = p_vector.x;
	if (p_vector.y < begin.y) begin.y = p_vector.y;
	if (p_vector.x > end.x) end.x = p_vector.x;
	if (p_vector.y > end.y) end.y = p_vector.y;
	r.position = begin;
	r.size = end - begin;
}
Rect2 rect_xform(const Rect2 &r, const Vector2 &origin) {
	const Vector2 x(r.size.x * 1.0f, r.size.x * 0.0f);
	const Vector2 y(r.size.y * 0.0f, r.size.y * 1.0f);
	const Vector2 pos = Vector2(r.position.x * 1.0f + r.position.y * 0.0f, r.position.x * 0.0f + r.position.y * 1.0f) + origin;
	Rect2 n;
	n.position = pos;
	expand_to(n, pos + x);
	expand_to(n, pos + y);
	expand_to(n, pos + x + y);
	return n;
}
Vector2 xf(const Vector2 &v, const Vector2 &origin) {
	return Vector2(1.0f * v.x + 0.0f * v.y, 0.0f * v.x + 1.0f * v.y) + origin;
}

// PhysicsServer2D.body_set_state(TRANSFORM) on a static body: at once
void place_static(egyphys::Space &space, int64_t id, const Vector2 &body_origin) {
	const int i = space.find(id);
	if (i < 0) return;
	egyphys::Collider &c = space.colliders[i];
	const Vector2 shape_offset = c.origin - c.body_origin;
	c.body_origin = body_origin;
	c.origin = xf(shape_offset, c.body_origin);
	c.aabb_cache = rect_xform(c.shape.aabb, c.origin);
}

void set_velocity(egyphys::Space &space, int64_t id, const Vector2 &v) {
	const int i = space.find(id);
	if (i >= 0) space.colliders[i].linear_velocity = v;
}

void set_margin(egyphys::Space &space, int64_t id, real_t m) {
	const int i = space.find(id);
	if (i >= 0) space.colliders[i].one_way_margin = m;
}

const int64_t LAYER_1 = 1, LAYER_2 = 2, LAYER_6 = 32;

Dictionary note(const char *kind) {
	Dictionary d;
	d["kind"] = String(kind);
	return d;
}

} // namespace

// --- set-up -------------------------------------------------------------------

// EgyFight.seed_with
void BossFight::seed_with(int64_t value) {
	rng->set_seed((uint64_t)value);
	drop_rng->set_seed((uint64_t)(value + 2));
	bay_seed = value + 3;
	bay_rngs.clear();
	salvo_rng->set_seed((uint64_t)(value + 4));
	if (ship_alive) ship.seed_with(value + 1);
}

// EgyFight._bay_rng
RandomNumberGenerator &BossFight::bay_rng(int64_t i) {
	if (bay_seed < 0) bay_seed = (int64_t)(rng->randi() & 0x3fffffff);
	while ((int64_t)bay_rngs.size() <= i) {
		Ref<RandomNumberGenerator> r;
		r.instantiate();
		r->set_seed((uint64_t)(bay_seed + 7919 * ((int64_t)bay_rngs.size() + 1)));
		bay_rngs.push_back(r);
	}
	return *bay_rngs[i].ptr();
}

// EgyFight._ready
void BossFight::open(int64_t seed, bool p_normal, bool rapid, const Dictionary &turrets) {
	is_normal = p_normal;
	world_bounds = (Rect2)VAL("INTERIOR");
	seed_initial = seed;
	rng.instantiate();
	drop_rng.instantiate();
	salvo_rng.instantiate();
	slide_chance = D("SLIDE_CHANCE");
	bay_sleep_chance = D("BAY_SLEEP_CHANCE");
	bay_wake_chance = D("BAY_WAKE_CHANCE");
	bay_hurry_chance = D("BAY_HURRY_CHANCE");
	bay_wake_alone = D("BAY_WAKE_ALONE");
	roll_left = D("THINK") * 0.5;
	if (seed >= 0) {
		seed_with(seed);
	} else {
		rng->randomize();
		drop_rng->randomize();
		salvo_rng->randomize();
	}
	build_ship();
	if (seed >= 0) ship.seed_with(seed + 1);
	if (rapid && turrets.has("counts")) {
		const Array rows = turrets["counts"];
		const Vector4i counts{ int32_t(int64_t(rows[0])), int32_t(int64_t(rows[1])), int32_t(int64_t(rows[2])), int32_t(int64_t(rows[3])) };
		seeking = int64_t(turrets.get("seeking", int64_t(-1)));
		shotgun = int64_t(turrets.get("shotgun", int64_t(-1)));
		build_turrets(maegy::turret_layout(*rng.ptr(), counts, seeking, shotgun, is_normal));
	}
	build_opening(!rapid);
	if (rapid) begin_rapid_round();
}

// EgyFight._begin_rapid_round: the Dropship has made its last entry leg.
void BossFight::begin_rapid_round() {
	entry_at = 0.0;
	clock = D("ENTRY_FIRST_BOB");
	const Arena &arena = AR();
	ship.position.x += real_t(arena.entry_leg_dx * double(arena.entry_leg_ms.size()));
	for (Turret &turret : ship.turrets) turret.visible = true;
	for (int64_t i = 0; i < int64_t(ship.ledges.size()); ++i) {
		ship.ledges[i].art.visible = true;
		ship.ledge_extend_now(i);
	}
	panel_next = D("PANEL_FIRST");
	auto next = [this](double at, double period) {
		while (at < clock) at += period;
		return at;
	};
	salvo_next[CSBULLET] = next(D("CSBULLET_FIRST"), D("CSBULLET_PERIOD"));
	salvo_next[SCATTER] = next(D("SCATTER_FIRST"), D("SCATTER_PERIOD"));
	salvo_next[MISSILE] = next(D("MISSILE_FIRST"), D("MISSILE_PERIOD"));
	entry_hover(clock);
}

void BossFight::add_statics() {
	const Array rects = VAL("SOLID_RECTS");
	Array none;
	set_static(rects, none);
}

// EgyFight._build_ship
void BossFight::build_ship() {
	ship = Ship();
	ship.build(this, is_normal);
	ship_alive = true;
	build_turrets(maegy::turret_layout(*rng.ptr(), Vector4i(), -1, -1, is_normal));
	// the ledges exist from the first frame but draw=false until the entry
	for (Ledge &l : ship.ledges) {
		l.art.visible = false;
	}
	// their bodies (StaticBody2D: no layer until solid; one-way down, margin
	// 3) and the generators' (no layer until armed), in the order the ship
	// made them
	const Arena &A = AR();
	for (size_t i = 0; i < ship.ledges.size(); i++) {
		space.add(ledge_body_id((int64_t)i), egyphys::Shape::rectangle(A.ledge_size * 0.5f), ship.ledge_at((int64_t)i), A.ledge_size * 0.5f, 0,
				true, (real_t)A.one_way_margin, false);
	}
	for (size_t i = 0; i < ship.weakspots.size(); i++) {
		space.add(generator_body_id((int64_t)i), egyphys::Shape::rectangle(A.weakspot_size * 0.5f),
				ship.position + ship.weakspots[i].position, A.weakspot_size * 0.5f, 0, false, 0.0f, false);
	}
}

// EgyFight._build_turrets
void BossFight::build_turrets(const std::vector<TurretSpec> &layout) {
	turret_layout = layout;
	turret_locks.clear();
	ship.build_turrets(layout);
}

// EgyFight._build_opening
void BossFight::build_opening(bool with_mechs) {
	const Vector2i mech_count = (Vector2i)VAL("OPENING_MECH_COUNT");
	const int64_t n_mech = with_mechs ? (int64_t)rng->randi_range(mech_count.x, mech_count.y) : 0;
	const Array slots = VAL("OPENING_MECH_SLOTS");
	const double floor_y = D("FLOOR_Y");
	for (int64_t i = 0; i < n_mech; i++) {
		const double x = slots[i];
		egymob::Mob *m = add_boss_mob(VAL("OPENING_MECH_VID"), Vector2((real_t)(x + 20.0), (real_t)floor_y), false, -1);
		opening_mechs.push_back(m->id);
		log("mech", x);
	}
	const Vector2i barrel_count = (Vector2i)VAL("OPENING_BARREL_COUNT");
	const Array barrel_slots = VAL("OPENING_BARREL_SLOTS");
	const int64_t n_barrel = rng->randi_range(barrel_count.x, barrel_count.y);
	const int64_t start = rng->randi_range(0, (int32_t)(barrel_slots.size() - n_barrel));
	for (int64_t i = 0; i < n_barrel; i++) {
		// EgyBarrel.SIZE 32 x 48
		const Vector2 at((real_t)(double)barrel_slots[start + i], (real_t)(floor_y - 48.0));
		const int64_t id = BARREL_IDS + (int64_t)barrels.size() + 1;
#ifdef MB_EGY_BARREL
		auto b = std::make_unique<egybarrel::Barrel>();
		b->host = this;
		b->place(space, id, at);
		barrels.push_back(std::move(b));
		layer.push_back({ BARREL, id });
#endif
		log("barrel", (double)at.x);
	}
}

// EgyEnemy.make(_mobs, vid, feet, self, berserker, seed)
egymob::Mob *BossFight::add_boss_mob(const String &vid, const Vector2 &feet, bool berserker, int64_t with_seed) {
	auto m = std::make_unique<egymob::Mob>();
	m->id = next_local++;
	egymob::Mob *raw = m.get();
	mob_store.push_back(std::move(m));
	actors.push_back({ raw, nullptr });
	group.push_back(raw);
	layer.push_back({ MOB, raw->id });
	raw->ready(this, &space, &group, vid, feet, berserker, with_seed);
	return raw;
}

void BossFight::stage_note() {
	Dictionary d = note("stage");
	d["stage"] = stage;
	notes.push_back(d);
}

void BossFight::log(const String &what, const Variant &detail) {
	Array row;
	row.push_back(clock);
	row.push_back(what);
	row.push_back(detail);
	history.push_back(row);
}

// --- the schedule -------------------------------------------------------------

// EgyFight._at
void BossFight::at(double t, Event what) {
	event_seq += 1;
	Due ev{ t, event_seq, what };
	size_t i = events.size();
	while (i > 0 && events[i - 1].t > t) {
		i--;
	}
	events.insert(events.begin() + i, ev);
}

// EgyFight._run_due
void BossFight::run_due() {
	while (!events.empty() && events.front().t <= clock + 0.000001) {
		const Due ev = events.front();
		events.erase(events.begin());
		fire(ev.what, ev.t);
	}
}

void BossFight::fire(Event what, double t) {
	switch (what) {
		case BEGIN_ENTRY: begin_entry(t); break;
		case EXTEND_ALL: extend_all(); break;
		case ENTRY_HOVER: entry_hover(t); break;
		case FIRST_WAVE_BATCH: first_wave_batch(t); break;
		case BOB:
			if (stage == FIGHT && ship_alive) ship.start_bob();
			break;
		case DECIDE: decide(t); break;
		case SWOOP: swoop(t); break;
		case SWOOP_DONE: swoop_done(t); break;
		case SETTLE: settle(t); break;
		case HOVER10: start_hover(t, I("HOVER_BOBS")); break;
		case SLIDE_OUT_A: slide_out_a(t); break;
		case SLIDE_OUT_B: slide_out_b(t); break;
		case SLIDE_BACK_A: slide_back_a(t); break;
		case SLIDE_BACK_B: slide_back_b(t); break;
		case RETRACT_ALL: retract_all(); break;
		case BEGIN_CRASH: begin_crash(); break;
	}
}

// --- the step -----------------------------------------------------------------

// EgyFight._physics_process + step
void BossFight::step_fight(double delta, const std::vector<egymob::PlayerView> &p_players) {
	players = p_players;
	if (!started) {
		// _player_loaded: a fight the host runs for others starts once one of
		// them is in it
		started = !players.empty();
		if (!started) return;
	}
	clock += delta;
	roll_left -= delta;
	roll_dt = 0.0;
	if (roll_left <= 0.0) {
		roll_left = std::max(roll_left + D("THINK"), 0.0);
		roll_dt = D("THINK");
	}
	record_target();
	step_opening();
	run_due();
	step_door();
	if (ship_alive) {
		ship.step(delta);
		sync_ship_bodies(ship.last_step != Vector2());
		// the crash can replace the ship during its own step
		if (ship_alive) {
			if (ship.pose == 2 && ship_pose != 2) ship_dropped();
			ship_pose = ship.pose;
		}
	}
	step_turrets();
	step_panels();
	step_bays(delta);
	step_ghosts(delta);
	step_boss_engineers();
	step_crash(delta);
	step_ledge_drops(roll_dt);
	const size_t n = actors.size();
	for (size_t i = 0; i < n; i++) {
		const Actor a = actors[i];
		if (a.mob != nullptr) {
			if (a.mob->freed) continue;
			a.mob->step(delta);
		} else if (a.drone != nullptr) {
			if (a.drone->freed) continue;
			a.drone->step(delta);
		}
	}
	const size_t m = shots.size();
	for (size_t i = 0; i < m; i++) {
		shots[i]->step(delta);
	}
#ifdef MB_EGY_BARREL
	// the barrels' own _physics_process (children of _mobs: after the fight)
	const size_t nb = barrels.size();
	for (size_t i = 0; i < nb; i++) {
		if (!barrels[i]->freed) barrels[i]->step(space, delta);
	}
#endif
}

// EgyShip.step's bodies: the ledges' and armed generators' transforms at once
// with the ship's velocity, the ledges' margin by the climb, their layers as
// the parts are now (Ledge._set_solid, Weakspot._set_damageable)
void BossFight::sync_ship_bodies(bool moved) {
	for (size_t i = 0; i < ship.ledges.size(); i++) {
		const int64_t id = ledge_body_id((int64_t)i);
		set_velocity(space, id, ship.velocity);
		if (moved) place_static(space, id, ship.ledge_at((int64_t)i));
		set_margin(space, id, ship.ledges[i].margin);
		space.set_layer(id, ship.ledges[i].solid ? LAYER_2 : 0);
	}
	for (size_t i = 0; i < ship.weakspots.size(); i++) {
		const int64_t id = generator_body_id((int64_t)i);
		set_velocity(space, id, ship.velocity);
		if (moved) place_static(space, id, ship.position + ship.weakspots[i].position);
		space.set_layer(id, ship.weakspots[i].damageable ? (LAYER_1 | LAYER_6) : 0);
	}
}

// the frame's end: EgyFight's deferred berserkers (_spawn_berserker), then
// the freed nodes gone (Room::end_frame)
void BossFight::end_frame_fight() {
	// EgyShip.sfx's physics frame ends here (the host's hits and presses
	// before the next step count to the next frame, as the verifier's do)
	heard.clear();
	for (size_t i = 0; i < deferred_berserkers.size(); i++) {
		const String v = deferred_berserkers[i].first;
		egymob::Mob *b = add_boss_mob(v, deferred_berserkers[i].second - Vector2(0.0f, (real_t)D("BERSERKER_EMERGE_ABOVE")), true, -1);
		b->emerge(deferred_facing[i]);
		log("berserker", v);
	}
	deferred_berserkers.clear();
	deferred_facing.clear();
	if (pending_ship_free) {
		// the ship, its ledges and generators freed (queue_free)
		pending_ship_free = false;
		for (size_t i = 0; i < ship.ledges.size(); i++) {
			space.remove(ledge_body_id((int64_t)i));
		}
		for (size_t i = 0; i < ship.weakspots.size(); i++) {
			space.remove(generator_body_id((int64_t)i));
		}
		turret_locks.clear();
	}
	end_frame();
#ifdef MB_EGY_BARREL
	// a barrel's queue_free: it and its collider gone
	for (const auto &b : barrels) {
		if (b->freed) space.remove(b->id);
	}
	barrels.erase(std::remove_if(barrels.begin(), barrels.end(), [](const std::unique_ptr<egybarrel::Barrel> &b) { return b->freed; }),
			barrels.end());
#endif
	layer.erase(std::remove_if(layer.begin(), layer.end(),
						[this](const Child &c) {
							if (c.kind == MOB) return mob(c.id) == nullptr;
							if (c.kind == DRONE) return drone(c.id) == nullptr;
							if (c.kind == BARREL) return barrel(c.id) == nullptr;
							for (const Ghost &g : ghosts) {
								if (g.id == c.id) return c.kind == COVER ? !g.cover_alive : false;
							}
							return true;
						}),
			layer.end());
}

// EgyFight._step_opening
void BossFight::step_opening() {
	if (stage != OPENING || entry_at >= 0.0) return;
	for (int64_t id : opening_mechs) {
		egymob::Mob *m = mob(id);
		if (m != nullptr && m->is_alive()) return;
	}
	// MEASURED: the door and the ship's entry start on the tick after the
	// last opening mech's death
	entry_at = clock + D("DOOR_AFTER_LAST_MECH");
	at(entry_at, BEGIN_ENTRY);
}

// EgyFight._begin_entry
void BossFight::begin_entry(double t) {
	stage = ENTRY;
	stage_note();
	log("entry");
	ship.start_entry();
	for (Ledge &l : ship.ledges) {
		l.art.visible = true;
	}
	at(t + D("LEDGE_FIRST_EXTEND"), EXTEND_ALL);
	at(t + D("ENTRY_FIRST_BOB"), ENTRY_HOVER);
	panel_next = t + D("PANEL_FIRST");
	// the three turret clocks are phase-locked to this tick
	salvo_next.clear();
	salvo_next[CSBULLET] = t + D("CSBULLET_FIRST");
	salvo_next[SCATTER] = t + D("SCATTER_FIRST");
	salvo_next[MISSILE] = t + D("MISSILE_FIRST");
}

// EgyFight._step_door (the decor's door: door_tops)
void BossFight::step_door() {
	if (entry_at < 0.0 || clock < entry_at) return;
	const double e = clock - entry_at;
	const double travel = D("DOOR_TRAVEL"), close_after = D("DOOR_CLOSE_AFTER");
	double open_f = clampd(e / travel, 0.0, 1.0);
	if (e >= close_after) open_f = 1.0 - clampd((e - close_after) / travel, 0.0, 1.0);
	if (Math::is_equal_approx(open_f, door_open) && e > close_after + travel) return;
	door_open = open_f;
}

Vector2 BossFight::door_tops() const {
	const Rect2 upper = (Rect2)VAL("DOOR_UPPER_CLOSED");
	const Rect2 lower = (Rect2)VAL("DOOR_LOWER_CLOSED");
	return Vector2((real_t)lerpd(upper.position.y, D("DOOR_UPPER_OPEN_Y"), door_open), (real_t)lerpd(lower.position.y, D("DOOR_LOWER_OPEN_Y"), door_open));
}

// --- the ship's programs ------------------------------------------------------

// EgyFight._entry_hover
void BossFight::entry_hover(double t) {
	stage = FIGHT;
	stage_note();
	const Array offs = VAL("FIRST_WAVE_AFTER_FIRST_BOB");
	for (int64_t i = 0; i < offs.size(); i++) {
		at(t + (double)offs[i], FIRST_WAVE_BATCH);
	}
	start_hover(t, I("FIRST_HOVER_BOBS"));
}

// EgyFight._start_hover
void BossFight::start_hover(double t, int64_t bobs) {
	if (stage != FIGHT) return;
	log("hover", bobs);
	const double period = D("BOB_PERIOD");
	for (int64_t k = 0; k < bobs; k++) {
		at(t + (double)k * period, BOB);
	}
	at(t + (double)bobs * period, DECIDE);
}

// EgyFight._decide
void BossFight::decide(double t) {
	if (stage != FIGHT) return;
	const bool at_home = std::abs((double)ship.position.x - AR().home_right_x) < 1.0;
	const bool slide = at_home && (double)rng->randf() < slide_chance;
	if (slide) {
		slide_out_a(t);
	} else {
		at(t + D("SWOOP_FIRST_STEP") + D("SWOOP_TICK"), SWOOP);
	}
}

// EgyFight._swoop
void BossFight::swoop(double t) {
	if (stage != FIGHT) return;
	log("swoop", (double)ship.position.x);
	const int64_t samples = ship.start_swoop();
	at(t + (double)(samples - 1) * D("SWOOP_TICK"), SWOOP_DONE);
}

// EgyFight._swoop_done
void BossFight::swoop_done(double t) {
	if (stage != FIGHT) return;
	const double last_step = t - D("SWOOP_TICK");
	if ((double)ship.position.x > (AR().home_left_x + AR().home_right_x) * 0.5) {
		at(last_step + D("SETTLE_AFTER_SWOOP"), SETTLE);
	} else {
		at(last_step + D("HOVER_AFTER_LEFT_SWOOP"), HOVER10);
	}
}

// EgyFight._settle
void BossFight::settle(double t) {
	if (stage != FIGHT) return;
	ship.start_settle();
	at(t + D("HOVER_AFTER_SETTLE"), HOVER10);
}

double BossFight::legs_seconds(const std::vector<int64_t> &ms) const {
	int64_t total = 0;
	for (int64_t x : ms) {
		total += x;
	}
	return (double)total / 1000.0;
}

// EgyFight._slide_out_a .. _slide_back_b
void BossFight::slide_out_a(double t) {
	log("slide");
	ship.start_slide_half(true, false);
	at(t + legs_seconds(AR().slide_a_ms) + D("SLIDE_HALF_GAP"), SLIDE_OUT_B);
}

void BossFight::slide_out_b(double t) {
	if (stage != FIGHT) return;
	ship.start_slide_half(true, true);
	pattern_retract();
	at(t + legs_seconds(AR().slide_b_ms) + D("SLIDE_DWELL_FAR"), SLIDE_BACK_A);
}

void BossFight::slide_back_a(double t) {
	if (stage != FIGHT) return;
	ship.start_slide_half(false, false);
	at(t + legs_seconds(AR().slide_a_ms) + D("SLIDE_HALF_GAP"), SLIDE_BACK_B);
}

void BossFight::slide_back_b(double t) {
	if (stage != FIGHT) return;
	ship.start_slide_half(false, true);
	pattern_retract();
	// then a zero-length settle at 1008, then the hover
	at(t + legs_seconds(AR().slide_b_ms) + D("SLIDE_DWELL_HOME") + D("HOVER_AFTER_ZERO_SETTLE"), HOVER10);
}

// --- ledges -------------------------------------------------------------------

// EgyFight._extend_all
void BossFight::extend_all() {
	if (!ship_alive) return;
	log("ledges extend");
	for (int64_t i = 0; i < (int64_t)ship.ledges.size(); i++) {
		ship.ledge_set_extended(i, true);
	}
	ship_sound("ledgeextend", "fight", 0, Vector2());
}

// EgyFight._retract_all
void BossFight::retract_all() {
	if (!ship_alive) return;
	log("ledges retract");
	for (int64_t i = 0; i < (int64_t)ship.ledges.size(); i++) {
		ship.ledge_retract_for(i, D("LEDGE_OFF_TIME"));
	}
	ship_sound("ledgeretract", "fight", 0, Vector2());
}

// EgyFight._pattern_retract
void BossFight::pattern_retract() {
	const Array weights = VAL("LEDGE_SLIDE_PAIR_WEIGHTS");
	const Array pairs = VAL("LEDGE_SLIDE_PAIRS");
	double total = 0.0;
	for (int64_t i = 0; i < weights.size(); i++) {
		total += (double)weights[i];
	}
	double r = (double)rng->randf() * total;
	Array pick = pairs[0];
	for (int64_t i = 0; i < pairs.size(); i++) {
		r -= (double)weights[i];
		if (r <= 0.0) {
			pick = pairs[i];
			break;
		}
	}
	log("pattern retract", pick);
	for (int64_t i = 0; i < (int64_t)ship.ledges.size(); i++) {
		if (pick.has(ship.ledges[i].row)) ship.ledge_retract_for(i, D("LEDGE_OFF_TIME"));
	}
	ship_sound("ledgeretract", "fight", 0, Vector2());
}

// --- turrets ------------------------------------------------------------------

// EgyFight.turrets_active
bool BossFight::turrets_active() {
	return entry_at >= 0.0 && clock >= entry_at + D("TURRET_ACTIVE_AFTER");
}

// EgyFight._step_turrets
void BossFight::step_turrets() {
	if (!ship_alive || salvo_next.empty()) return;
	// (the Dictionary's keys in their order: CSBULLET, SCATTER, MISSILE)
	for (int64_t weapon : { (int64_t)CSBULLET, (int64_t)SCATTER, (int64_t)MISSILE }) {
		auto it = salvo_next.find(weapon);
		if (it == salvo_next.end()) continue;
		while (clock >= salvo_next[weapon]) {
			const double period = weapon == CSBULLET ? D("CSBULLET_PERIOD") : (weapon == SCATTER ? D("SCATTER_PERIOD") : D("MISSILE_PERIOD"));
			salvo_next[weapon] = salvo_next[weapon] + period;
			salvo(weapon);
		}
	}
}

// EgyFight._salvo
void BossFight::salvo(int64_t weapon) {
	const bool telegraph = weapon == CSBULLET && (double)salvo_rng->randf() < D("CSBULLET_TELEGRAPH_CHANCE");
	int64_t fired = 0;
	for (int64_t i = 0; i < (int64_t)ship.turrets.size(); i++) {
		if (ship.turrets[i].weapon == weapon && ship.turrets[i].awake) {
			fire_turret(i);
			fired += 1;
		}
	}
	if (fired > 0) {
		log("salvo", weapon);
		if (telegraph) ship_sound("bullettelegraph", "fight", 0, Vector2());
	}
}

// EgyFight._fire_turret
void BossFight::fire_turret(int64_t i) {
	const egymob::Consts &k = egymob::consts();
	Turret &t = ship.turrets[i];
	if (t.weapon == CSBULLET) {
		const Vector2 muzzle = t.muzzle(ship.position, D("CSBULLET_BARREL"), D("CSBULLET_BARREL_ANGLE"));
		egymob::Shot *shot = attached_shot(k.kind("CSBULLET"), muzzle, i, D("CSBULLET_CHARGE"));
		// Vector2.from_angle (real_t: the angle as a float, its cos and sin in float)
		shot->velocity = Vector2::from_angle((real_t)Math::deg_to_rad(Math::round(t.facing))) * (real_t)k.shot_speed(k.kind("CSBULLET"), is_normal);
		shot->launch_sound = "bulletshoot";
		t.hold = std::max(t.hold, D("CSBULLET_CHARGE"));
	} else if (t.weapon == SCATTER) {
		const int64_t pellets = I("SCATTER_PELLETS");
		const int64_t spread = (int64_t)D("SCATTER_SPREAD");
		for (int64_t p = 0; p < pellets; p++) {
			const double a = Math::round(t.facing) + (double)salvo_rng->randi_range((int32_t)-spread, (int32_t)spread);
			egymob::Shot *pellet = attached_shot(k.kind("SCATTER"), t.muzzle(ship.position, D("SCATTER_BARREL"), 0.0), i, D("SCATTER_CHARGE"));
			pellet->velocity = Vector2::from_angle((real_t)Math::deg_to_rad(a)) * (real_t)k.shot_speed(k.kind("SCATTER"), is_normal);
		}
		t.hold = std::max(t.hold, D("SCATTER_CHARGE"));
	} else if (t.weapon == MISSILE) {
		egymob::Shot *m = attached_shot(k.kind("BOSSMISSILE"), t.muzzle(ship.position, D("MISSILE_BARREL"), 0.0), i, D("MISSILE_CHARGE"));
		m->velocity = Vector2::from_angle((real_t)Math::deg_to_rad(Math::round(t.facing))) * (real_t)k.proj("BOSSMISSILE_SLOW");
		t.hold = std::max(t.hold, D("MISSILE_CHARGE"));
	}
}

// EgyFight._attached_shot
egymob::Shot *BossFight::attached_shot(int64_t kind, const Vector2 &centre_at, int64_t turret_index, double charge) {
	const egymob::Consts &k = egymob::consts();
	const Vector2 sz = k.shot_size(kind);
	const Vector2 local = centre_at - origin() - sz * 0.5f;
	auto shot = std::make_unique<egymob::Shot>();
	shot->id = next_local++;
	egymob::Shot *raw = shot.get();
	shots.push_back(std::move(shot));
	raw->ready(this, &space, kind, local, Vector2());
	const Turret &t = ship.turrets[turret_index];
	raw->charge_left = charge;
	raw->attached_to = turret_key(t.id);
	raw->attach_offset = local - ((ship.position + t.position) - origin());
	return raw;
}

// the turret a charging shot rides (attached_to): its global position
bool BossFight::attached_place(int64_t launcher, Vector2 *r_at) {
	if (!ship_alive) return false;
	for (const Turret &t : ship.turrets) {
		if (turret_key(t.id) == launcher) {
			*r_at = ship.position + t.position;
			return true;
		}
	}
	return false;
}

// EgyFight.turret_player
const egymob::PlayerView *BossFight::turret_player(int64_t turret) {
	const Turret &t = ship.turrets[turret];
	auto it = turret_locks.find(t.id);
	if (it != turret_locks.end()) {
		if (lock_holds(it->second)) {
			for (const egymob::PlayerView &p : players) {
				if (p.id == it->second) return &p;
			}
		}
		turret_locks.erase(t.id);
	}
	const egymob::PlayerView *nearest = target_player(t.centre(ship.position));
	// the fight's start: no lock while the ship is still coming in
	if (turrets_active() && nearest != nullptr && lock_holds(nearest->id)) turret_locks[t.id] = nearest->id;
	return nearest;
}

// EgyFight._lock_holds: the player is in this fight and may be targeted
bool BossFight::lock_holds(int64_t player_id) const {
	for (const egymob::PlayerView &p : players) {
		if (p.id == player_id) return p.targetable;
	}
	return false;
}

// EgyFight.turret_centre
Vector2 BossFight::turret_centre(Ship &, int64_t turret) {
	const egymob::PlayerView *p = turret_player(turret);
	if (p == nullptr || !p->targetable) return VINF;
	return p->feet - origin() - Vector2(0.0f, (real_t)((double)p->size.y * 0.5));
}

// --- generators ---------------------------------------------------------------

// EgyFight._step_panels
void BossFight::step_panels() {
	if (stage != FIGHT || panel_next < 0.0 || clock < panel_next) return;
	panel_next += D("PANEL_PERIOD");
	std::vector<int64_t> alive;
	for (int64_t i = 0; i < (int64_t)ship.weakspots.size(); i++) {
		if (ship.weakspots[i].state != "destroyed") alive.push_back(i);
	}
	if (alive.empty()) return;
	const int64_t pick = alive[(int64_t)rng->randi() % (int64_t)alive.size()];
	log("panel", pick);
	if (pick == lit_panel && ship.panels[pick].lit) return;
	if (lit_panel >= 0) ship.panel_light(lit_panel, false);
	lit_panel = pick;
	ship.panel_light(pick, true);
}

// EgyFight.panel_used
void BossFight::panel_used(int64_t index) {
	log("panel used", index);
	if (index == lit_panel) lit_panel = -1;
}

// EgyFight.generator_destroyed
void BossFight::generator_destroyed(int64_t index) {
	kills += 1;
	log("generator", index);
	at(clock + D("LEDGE_RETRACT_AFTER_KILL"), RETRACT_ALL);
	if (lit_panel >= 0) {
		ship.panel_light(lit_panel, false);
		lit_panel = -1;
	}
	panel_next = clock + D("PANEL_PERIOD");
	if (kills >= (int64_t)AR().weakspots.size()) {
		stage = CRASH;
		stage_note();
		bay_next.clear();
		bay_asleep.clear();
		bay_wake.clear();
		at(clock + D("CRASH_AFTER_KILL"), BEGIN_CRASH);
	}
}

int64_t BossFight::damage_generator(int64_t index, double amount) {
	if (!ship_alive || index < 0 || index >= (int64_t)ship.weakspots.size()) return 0;
	// Weakspot.take_damage's DamageNumber: its setup draws the GDScript
	// global randi() (damage_number.gd: "keeps the server's random sequence
	// the same"; once a hit on a headless server, BpbLibrary.art_free), before
	// the generator's death
	const Weakspot &w = ship.weakspots[index];
	if (w.damageable && w.state != "destroyed" && std::max<int64_t>((int64_t)Math::round(amount), 0) >= 1) global.rand();
	const int64_t dealt = ship.weakspot_damage(index, amount);
	if (ship_alive) space.set_layer(generator_body_id(index), ship.weakspots[index].damageable ? (LAYER_1 | LAYER_6) : 0);
	return dealt;
}

void BossFight::use_panel(int64_t index) {
	if (ship_alive && index >= 0 && index < (int64_t)ship.panels.size()) ship.use_panel(index);
}

// --- bay spawns ---------------------------------------------------------------

// EgyFight.alive_scavengers
int64_t BossFight::alive_scavengers() const {
	int64_t n = 0;
	for (const Actor &a : actors) {
		if (a.mob != nullptr && a.mob->is_alive() && a.mob->vid != "hulk.pathlighton") n++;
	}
	return n;
}

// EgyFight._first_wave_batch
void BossFight::first_wave_batch(double t) {
	if (stage != FIGHT) return;
	log("first wave");
	const int64_t bays = (int64_t)AR().portals.size();
	for (int64_t i = 0; i < bays; i++) {
		spawn_from_bay(i);
	}
	first_wave_batches += 1;
	if (first_wave_batches == Array(VAL("FIRST_WAVE_AFTER_FIRST_BOB")).size()) {
		// from the last batch on, each bay keeps its own timer
		if (bay_onset < 0) {
			const Array onsets = VAL("BAY_SLEEP_ONSETS");
			bay_onset = (int64_t)onsets[rng->randi_range(0, (int32_t)(onsets.size() - 1))];
		}
		log("bay onset", bay_onset);
		const Vector2 interval = (Vector2)VAL("BAY_INTERVAL");
		for (int64_t i = 0; i < bays; i++) {
			bay_next.push_back(t + (double)bay_rng(i).randf_range(interval.x, interval.y));
			bay_asleep.push_back(false);
			bay_wake.push_back(-1.0);
		}
	}
}

// EgyFight._step_bays
void BossFight::step_bays(double delta) {
	if (stage != FIGHT || bay_next.empty()) return;
	const Vector2 interval = (Vector2)VAL("BAY_INTERVAL");
	const int64_t cap = I("ENTITY_CAP");
	for (int64_t i = 0; i < (int64_t)bay_next.size(); i++) {
		if (bay_is_asleep(i)) {
			// its wake-alone roll once a server tick (_roll_dt)
			step_sleeping_bay(i, roll_dt);
			continue;
		}
		while (clock >= bay_next[i]) {
			bay_next[i] = bay_next[i] + (double)bay_rng(i).randf_range(interval.x, interval.y);
			// the entity limit: at ENTITY_CAP (spawns in flight counted) the
			// bay is refused and waits for its next timer
			const int64_t alive = alive_scavengers();
			if (alive + (int64_t)ghosts.size() >= cap) continue;
			// from the fight's onset on, a due bay may fall asleep instead
			if (alive >= bay_onset && (double)bay_rng(i).randf() < bay_sleep_chance) {
				bay_asleep[i] = true;
				bay_wake[i] = -1.0;
				log("bay sleeps", i);
				break;
			}
			spawn_from_bay(i);
		}
	}
}

bool BossFight::bay_is_asleep(int64_t i) const {
	return i >= 0 && i < (int64_t)bay_asleep.size() && bay_asleep[i];
}

// EgyFight._step_sleeping_bay
void BossFight::step_sleeping_bay(int64_t i, double roll) {
	if (roll > 0.0 && bay_wake[i] < 0.0 && (double)bay_rng(i).randf() < roll / bay_wake_alone) bay_wake[i] = clock;
	if (bay_wake[i] < 0.0 || clock < bay_wake[i]) return;
	bay_wake[i] = -1.0;
	// DERIVED: at the cap a wake is spent and the bay sleeps on
	if (alive_scavengers() + (int64_t)ghosts.size() >= I("ENTITY_CAP")) return;
	bay_asleep[i] = false;
	const Vector2 interval = (Vector2)VAL("BAY_INTERVAL");
	bay_next[i] = clock + (double)bay_rng(i).randf_range(interval.x, interval.y);
	log("bay wakes", i);
	spawn_from_bay(i);
}

// EgyFight.bay_enemy_died
void BossFight::bay_enemy_died(int64_t i) {
	if (i < 0 || i >= (int64_t)bay_next.size()) return;
	RandomNumberGenerator &r = bay_rng(i);
	const Vector2 lag = (Vector2)VAL("BAY_WAKE_LAG");
	const double when = clock + (double)r.randf_range(lag.x, lag.y);
	if (bay_is_asleep(i)) {
		if (bay_wake[i] < 0.0 && (double)r.randf() < bay_wake_chance) bay_wake[i] = when;
	} else if ((double)r.randf() < bay_hurry_chance && when < bay_next[i]) {
		bay_next[i] = when;
	}
}

// EgyFight._spawn_from_bay
void BossFight::spawn_from_bay(int64_t i) {
	RandomNumberGenerator &r = bay_rng(i);
	const String v = pick_weighted(r, is_normal ? (Dictionary)VAL("NORMAL_SPAWN_POOL") : (Dictionary)VAL("SPAWN_POOL"));
	// its own seed, from its bay (a seeded fight seeds its enemies)
	const int64_t entity_seed = (int64_t)(r.randi() & 0x3fffffff);
	const Vector2 feet = ship.bay_spawn_feet(i);
	Ghost g;
	g.id = next_ghost++;
	g.vid = v;
	g.bay = i;
	g.t = D("SPAWN_GHOST");
	g.seed = entity_seed;
	g.cover.animation_name = "hulk.spawncover";
	g.cover.loop = false;
	g.cover.z = -48;
	g.cover.play(0);
	g.cover_at = feet;
	// MEASURED: the ghost is drawn with the spawn's own vid; an eloader's
	// ghost is a scavengerloader
	g.ghost.animation_name = v == "hulk.eloader" ? String("hulk.scavengerloader") : v;
	g.ghost.z = -49;
	g.ghost.play(0);
	g.ghost_at = feet;
	ghosts.push_back(g);
	layer.push_back({ COVER, g.id });
	layer.push_back({ GHOST, g.id });
	log("spawn", v);
}

// EgyFight._step_ghosts
void BossFight::step_ghosts(double delta) {
	const std::vector<Ghost> list = ghosts;
	for (const Ghost &snapshot : list) {
		auto it = std::find_if(ghosts.begin(), ghosts.end(), [&](const Ghost &x) { return x.id == snapshot.id; });
		if (it == ghosts.end()) continue;
		Ghost &g = *it;
		g.t -= delta;
		// the ghost rides the bay until it becomes the real enemy
		Vector2 feet = ship_alive ? ship.bay_spawn_feet(g.bay) : g.ghost_at;
		g.ghost_at = feet;
		if (g.cover_alive) {
			g.cover_at = feet;
			if (g.t <= D("SPAWN_GHOST") - D("SPAWNCOVER_LIFE")) g.cover_alive = false;
		}
		if (g.t > 0.0) continue;
		const Ghost done = g;
		ghosts.erase(it);
		// the ghost's and cover's sprites go (queue_free): out of the layer now
		layer.erase(std::remove_if(layer.begin(), layer.end(), [&](const Child &c) { return (c.kind == COVER || c.kind == GHOST) && c.id == done.id; }),
				layer.end());
		// EgyArena.SPAWN_ON_LEDGE: on the ledge under the bay, or at the
		// cover's feet above it, by the ship's motion
		const double vy = ship_alive ? (double)ship.velocity.y : 0.0;
		const double still = D("SPAWN_SHIP_STILL");
		const int64_t band = vy < -still ? 0 : (vy > still ? 2 : 1);
		RandomNumberGenerator &r = bay_rng(done.bay);
		const Array on_ledge = VAL("SPAWN_ON_LEDGE");
		if ((double)r.randf() < (double)on_ledge[band]) feet.y = (real_t)((double)feet.y + D("SPAWN_ABOVE_LEDGE"));
		egymob::Mob *e = add_boss_mob(done.vid, feet, false, done.seed);
		e->from_bay(done.bay);
		if (e->vid == "hulk.scavengerengineer") {
			// its drones draw from their own generator, seeded from its bay's
			BossEngineer rec;
			rec.drone_rng.instantiate();
			rec.drone_rng->set_seed((uint64_t)(r.randi() & 0x3fffffff));
			rec.next = clock + draw_quantile_with(VAL("DRONE_FIRST"), *rec.drone_rng.ptr());
			boss_engineers[e->id] = rec;
		}
	}
}

// --- deaths -------------------------------------------------------------------

// EgyFight.enemy_died
void BossFight::enemy_died(egymob::Mob &e) {
	// MEASURED (soloer's own client): the drop appears at the dead enemy's
	// centre and falls
	const int64_t before = drops.size();
	maybe_drop(e.body.position - Vector2(0.0f, (real_t)((double)e._size.y * 0.5)), std::max<int64_t>(e.killer_peer, 1));
	if (drops.size() > before) {
		const Dictionary spec = Dictionary(drops[drops.size() - 1])["spec"];
		const Dictionary kinds = egymob::consts().misc.get("PICKUP_KIND", Dictionary());
		const Variant kind = spec.get("kind", Variant());
		String name = "other";
		if (kind == kinds.get("HEALTH", Variant())) name = "health";
		else if (kind == kinds.get("AMMO", Variant())) name = "ammo";
		else if (kind == kinds.get("EC", Variant())) name = "ec";
		else if (kind == kinds.get("BOOST", Variant())) name = "boost";
		log(name + " drop", Dictionary(drops[drops.size() - 1])["feet"]);
	}
	bay_enemy_died(e.bay);
	if (e.is_mech()) {
		// MEASURED: a berserker on the same tick, climbing out of the mech
		const String v = (double)rng->randf() < D("BERSERKER_ENERGY_CHANCE") ? "hulk.scavengershredderenergy" : "hulk.scavengershredder";
		deferred_berserkers.push_back({ v, e.body.position });
		deferred_facing.push_back(e._facing);
	}
	auto it = boss_engineers.find(e.id);
	if (it != boss_engineers.end()) {
		egymob::Drone *d = it->second.drone != 0 ? drone(it->second.drone) : nullptr;
		if (d != nullptr && !d->freed) d->engineer_died();
		boss_engineers.erase(it);
	}
}

// EgyFight.drone_died
void BossFight::drone_died(egymob::Drone &d) {
	for (auto &e : boss_engineers) {
		if (e.second.drone == d.id) {
			e.second.drone = 0;
			RandomNumberGenerator &r = e.second.drone_rng.is_valid() ? *e.second.drone_rng.ptr() : *rng.ptr();
			e.second.next = clock + draw_quantile_with(VAL("DRONE_REPLACE"), r);
		}
	}
}

// EgyFight._draw_quantile
double BossFight::draw_quantile_with(const Array &q, RandomNumberGenerator &r) {
	const double u = r.randf();
	for (int64_t i = 1; i < q.size(); i++) {
		const Array b = q[i];
		if (u <= (double)b[0]) {
			const Array a = q[i - 1];
			return lerpd((double)a[1], (double)b[1], (u - (double)a[0]) / std::max((double)b[0] - (double)a[0], 1e-6));
		}
	}
	return (double)Array(q[q.size() - 1])[1];
}

// EgyFight._step_engineers
void BossFight::step_boss_engineers() {
	std::vector<int64_t> keys;
	for (const auto &e : boss_engineers) {
		keys.push_back(e.first);
	}
	for (int64_t key : keys) {
		BossEngineer &rec = boss_engineers[key];
		egymob::Mob *eng = mob(key);
		if (eng == nullptr || eng->freed || !eng->is_alive()) {
			boss_engineers.erase(key);
			continue;
		}
		if (rec.drone == 0 && clock >= rec.next) {
			RandomNumberGenerator &r = rec.drone_rng.is_valid() ? *rec.drone_rng.ptr() : *rng.ptr();
			const String v = (double)r.randf() < 0.5 ? "hulk.bdrone" : "hulk.sdrone";
			const int64_t drone_seed = rec.drone_rng.is_valid() ? (int64_t)(r.randi() & 0x3fffffff) : -1;
			egymob::Drone *d = add_drone(v, eng->body.position, eng, drone_seed);
			layer.push_back({ DRONE, d->id });
			rec.drone = d->id;
			rec.next = INFINITY;
		}
	}
}

// EgyFight._step_ledge_drops
void BossFight::step_ledge_drops(double delta) {
	if (!ship_alive || delta <= 0.0) return;
	const Vector2 target = target_feet(VINF);
	if (!finite(target)) return;
	const double rate = D("LEDGE_DROP_RATE");
	for (const Actor &a : actors) {
		egymob::Mob *e = a.mob;
		if (e == nullptr || e->freed || !e->is_alive() || !e->ledge_drops || e->is_dropping() || !e->body.on_floor || e->vid == "hulk.pathlighton")
			continue;
		const int64_t l = ledge_under(e->body.position);
		if (l == 0) continue;
		e->roll_ledge_drop(l, rate, delta);
	}
}

// EgyFight.ship_dropped
void BossFight::ship_dropped() {
	log("ship drops");
	const double floor_y = D("FLOOR_Y");
	for (const Actor &a : actors) {
		egymob::Mob *e = a.mob;
		if (e != nullptr && e->is_alive() && e->body.on_floor && std::abs((double)e->body.position.y - floor_y) < 2.0) e->swoop_jump();
	}
}

int64_t BossFight::ledge_under(const Vector2 &feet) {
	if (!ship_alive) return 0;
	return ship.ledge_under(feet) + 1;
}

bool BossFight::ledge_position(int64_t ledge, Vector2 *r_at) {
	if (!ship_alive || ledge <= 0 || ledge > (int64_t)ship.ledges.size()) return false;
	*r_at = ship.ledge_at(ledge - 1);
	return true;
}

// EgyFight.player_blast: every enemy, drone and standing barrel the box
// touches, once each (the groups egy_enemies, egy_drones, egy_barrels in
// tree order: every node not yet deleted)
void BossFight::player_blast(egymob::Shot &, const Rect2 &box, int64_t damage, std::set<int64_t> &hit_ids) {
	std::vector<egymob::Mob *> mobs_now;
	std::vector<egymob::Drone *> drones_now;
	for (const Actor &a : actors) {
		if (a.mob != nullptr) mobs_now.push_back(a.mob);
		if (a.drone != nullptr) drones_now.push_back(a.drone);
	}
	for (egymob::Mob *m : mobs_now) {
		if (hit_ids.count(m->id)) continue;
		const Rect2 r = m->body_rect();
		if (r.size != Vector2() && r.intersects(box)) {
			hit_ids.insert(m->id);
			m->take_damage((double)damage, false, 0, r.get_center());
		}
	}
	for (egymob::Drone *d : drones_now) {
		if (hit_ids.count(d->id)) continue;
		const Rect2 r = d->body_rect();
		if (r.size != Vector2() && r.intersects(box)) {
			hit_ids.insert(d->id);
			d->take_damage((double)damage);
		}
	}
#ifdef MB_EGY_BARREL
	std::vector<egybarrel::Barrel *> standing;
	for (const auto &b : barrels) {
		if (!b->rolling) standing.push_back(b.get());
	}
	for (egybarrel::Barrel *b : standing) {
		if (hit_ids.count(b->id)) continue;
		const Rect2 r = b->rect();
		if (r.size != Vector2() && r.intersects(box)) {
			hit_ids.insert(b->id);
			b->take_damage((double)damage);
		}
	}
#endif
}

// --- barrels ------------------------------------------------------------------

egybarrel::Barrel *BossFight::barrel(int64_t id) const {
#ifdef MB_EGY_BARREL
	for (const auto &b : barrels) {
		if (b->id == id) return b.get();
	}
#endif
	return nullptr;
}

void BossFight::damage_barrel(int64_t id, double amount) {
#ifdef MB_EGY_BARREL
	egybarrel::Barrel *b = barrel(id);
	if (b != nullptr && !b->freed) b->take_damage(amount);
#endif
}

void BossFight::kick_barrel(int64_t id, int direction) {
#ifdef MB_EGY_BARREL
	egybarrel::Barrel *b = barrel(id);
	if (b != nullptr && !b->freed) b->kick(space, direction);
#endif
}

#ifdef MB_EGY_BARREL
// break_now: EgyProjectile.make(projectile_host, BARRELX, top_left, ZERO, fight), player-owned
void BossFight::barrel_blast(const Vector2 &top_left, egybarrel::Barrel &) {
	auto shot = std::make_unique<egymob::Shot>();
	shot->id = next_local++;
	egymob::Shot *raw = shot.get();
	shots.push_back(std::move(shot));
	raw->ready(this, &space, egymob::consts().kind("BARRELX"), top_left, Vector2());
	raw->player_owned = true;
}

// EgyShip.sfx(name, barrel): from its place (its top-left)
void BossFight::barrel_sfx(const String &name, egybarrel::Barrel &from) {
	ship_sound(name, "barrel", from.id, from.position);
}

// EgyBarrel._touch: the first enemy, drone or other standing barrel (in the
// groups' order, every node not yet deleted) whose rect meets the box takes
// the hit, and the barrel goes off
bool BossFight::barrel_touch(const Rect2 &box, double amount, egybarrel::Barrel &self) {
	for (const Actor &a : actors) {
		if (a.mob == nullptr) continue;
		const Rect2 r = a.mob->body_rect();
		if (r.size != Vector2() && r.intersects(box)) {
			a.mob->take_damage(amount, false, 0, r.get_center());
			return true;
		}
	}
	for (const Actor &a : actors) {
		if (a.drone == nullptr) continue;
		const Rect2 r = a.drone->body_rect();
		if (r.size != Vector2() && r.intersects(box)) {
			a.drone->take_damage(amount);
			return true;
		}
	}
	for (const auto &b : barrels) {
		if (b.get() == &self || b->rolling) continue;
		const Rect2 r = b->rect();
		if (r.size != Vector2() && r.intersects(box)) {
			b->take_damage(amount);
			return true;
		}
	}
	return false;
}
#endif

// --- the crash and the win ----------------------------------------------------

// EgyFight._begin_crash
void BossFight::begin_crash() {
	log("crash");
	shake = D("CRASH_SHAKE");
	ship.start_crash();
	// from the ship, not the fight: the original client hears a sound only
	// near its view
	ship_sound("bossdeath", "ship", 0, ship.position + AR().ship_size * 0.5f);
}

// EgyFight._step_crash
void BossFight::step_crash(double delta) {
	if (stage != CRASH || shake <= 0.0 || !ship_alive) return;
	const egymob::Consts &k = egymob::consts();
	crash_tick -= delta;
	while (crash_tick <= 0.0) {
		crash_tick += D("SWOOP_TICK");
		const Vector2i per_tick = (Vector2i)VAL("CRASH_BOSSX_PER_TICK");
		const int64_t n = rng->randi_range(per_tick.x, per_tick.y);
		std::vector<int64_t> blasts;
		for (int64_t i = 0; i < n; i++) {
			const Vector2 point = ship.random_explosion_point() - origin();
			const int64_t kind = k.kind("BOSSX");
			const Vector2 size = k.shot_size(kind);
			auto shot = std::make_unique<egymob::Shot>();
			shot->id = next_local++;
			egymob::Shot *raw = shot.get();
			shots.push_back(std::move(shot));
			raw->ready(this, &space, kind, point - size * 0.5f, Vector2());
			blasts.push_back(raw->id);
		}
		// MEASURED: a sound tick's explosions each carry the sound
		if ((double)rng->randf() < D("CRASH_BOSSX_SOUND_CHANCE") && !blasts.empty()) {
			for (size_t b = 0; b < blasts.size(); b++) {
				for (const auto &s : shots) {
					if (s->id != blasts[b]) continue;
					// EgyShip.sfx_each: played once (sfx), heard from each
					if (b == 0) {
						shot_sfx("bossx", *s);
					} else {
						Array row;
						row.push_back(String("bossx"));
						row.push_back(String("shot"));
						row.push_back(s->id);
						row.push_back(s->position + s->size() * 0.5f);
						sound_rows.push_back(row);
					}
				}
			}
		}
	}
}

// the `crashed` signal: EgyFight._on_crashed (the ship goes at the frame's end)
void BossFight::crashed() {
	log("wreck");
	stage = VICTORY;
	victory_won = true;
	won = true;
	shake = 0.0;
	stage_note();
	ship_alive = false; // `ship = null`: the rest of this step sees no ship
	ruin = true;
	ruin_feet = ship.position + Vector2(AR().ship_size.x * 0.5f, AR().ship_size.y);
	// the ship and everything riding it go on the wreck's tick; shots still
	// charging on its turrets go with them
	for (auto &s : shots) {
		if (!s->freed && s->is_charging()) s->freed = true;
	}
	pending_ship_free = true;
	// USER-STATED (2026-11-05): "bosses and midbosses drop chests only": the
	// Dropship's chest beside the way out (INFERRED: 96 px right of its feet)
	const Vector2 portal = victory_portal_feet();
	Dictionary defeated = note("defeated");
	defeated["portal_feet"] = portal;
	defeated["chest_feet"] = portal + Vector2(96, 0);
	notes.push_back(defeated);
}

Vector2 BossFight::victory_portal_feet() const {
	return (Vector2)VAL("VICTORY_PORTAL_AT");
}

// --- sounds -------------------------------------------------------------------

// EgyShip.sfx: one play per name a physics frame, heard from `at`
// (retail_game.gd _egy_sound's place: the node's global position, the ship's
// and a shot's centre)
void BossFight::ship_sound(const String &sound, const String &kind, int64_t index, const Vector2 &where) {
	if (heard.count(sound)) return;
	heard[sound] = true;
	Array row;
	row.push_back(sound);
	row.push_back(kind);
	row.push_back(index);
	row.push_back(where);
	sound_rows.push_back(row);
}

void BossFight::sfx(const String &sound, const PartRef &from) {
	static const char *kinds[] = { "ship", "ledge", "weakspot", "panel", "turret", "bay" };
	Vector2 where = ship.position;
	switch (from.kind) {
		case SHIP: where = ship.position + AR().ship_size * 0.5f; break;
		case LEDGE: where = ship.ledge_at(from.index); break;
		case WEAKSPOT: where = ship.position + ship.weakspots[from.index].position; break;
		case PANEL: where = ship.position + ship.panels[from.index].position; break;
		case TURRET: where = ship.position + ship.turrets[from.index].position; break;
		default: break;
	}
	ship_sound(sound, kinds[from.kind], from.index, where);
}

void BossFight::sfx(const String &name, egymob::Mob &m) {
	ship_sound(name, "mob", m.id, m.body.position);
}

void BossFight::shot_sfx(const String &name, egymob::Shot &s) {
	ship_sound(name, "shot", s.id, s.position + s.size() * 0.5f);
}

void BossFight::drone_sfx(const String &name, egymob::Drone &d) {
	ship_sound(name, "drone", d.id, d.position);
}

Array BossFight::take_sounds() {
	Array out = sound_rows;
	sound_rows = Array();
	return out;
}

// --- /set ---------------------------------------------------------------------

Vector4i BossFight::turret_counts() const {
	Vector4i c;
	for (const Turret &t : ship.turrets) {
		c[t.side] += 1;
	}
	return c;
}

// EgyFight.set_turret_counts
String BossFight::set_turret_counts(const Vector4i &counts) {
	if (!can_set_turrets()) return "started";
	if (!turret_counts_valid(counts, is_normal)) return "impossible";
	if (seeking >= 0) seeking = std::min<int64_t>(seeking, counts.y + counts.z);
	if (shotgun >= 0) shotgun = std::min<int64_t>(shotgun, counts.x + counts.w);
	build_turrets(maegy::turret_layout(*rng.ptr(), counts, seeking, shotgun, is_normal));
	Array c;
	c.push_back(counts.x);
	c.push_back(counts.y);
	c.push_back(counts.z);
	c.push_back(counts.w);
	log("turrets set", c);
	return "";
}

// EgyFight.set_seeking
String BossFight::set_seeking(int64_t n) {
	if (!can_set_turrets()) return "started";
	const Vector4i c = turret_counts();
	if (n < 0 || n > c.y + c.z) return "impossible";
	seeking = n;
	std::vector<TurretSpec> layout = turret_layout;
	choose_weapons(*rng.ptr(), layout, { 1, 2 }, n, MISSILE);
	build_turrets(layout);
	log("seeking set", n);
	return "";
}

// EgyFight.set_shotgun
String BossFight::set_shotgun(int64_t n) {
	if (!can_set_turrets()) return "started";
	const Vector4i c = turret_counts();
	if (n < 0 || n > c.x + c.w) return "impossible";
	shotgun = n;
	std::vector<TurretSpec> layout = turret_layout;
	choose_weapons(*rng.ptr(), layout, { 0, 3 }, n, SCATTER);
	build_turrets(layout);
	log("shotgun set", n);
	return "";
}

Dictionary BossFight::rng_states() const {
	Dictionary d;
	d["rng"] = (int64_t)rng->get_state();
	d["drop"] = (int64_t)drop_rng->get_state();
	d["salvo"] = (int64_t)salvo_rng->get_state();
	d["ship"] = ship_alive ? (int64_t)ship.rng_state() : (int64_t)0;
	Array bays;
	for (const auto &r : bay_rngs) {
		bays.push_back((int64_t)r->get_state());
	}
	d["bays"] = bays;
	d["bay_seed"] = bay_seed;
	return d;
}

} // namespace maegy
