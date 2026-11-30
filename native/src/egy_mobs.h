#pragma once

// The Graveyard's mobs (game/scripts/egy_enemy.gd, EgyEnemy) without the
// engine: lane W, module G2, for the no-Godot server's Graveyard runs
// (egy_run, gy_run; full_run_egy.gd steps each mob with EgyEnemy.step).
//
// Converted from EgyMobStepper (egy_mob_stepper.cpp: the step and the
// machines, already a verified mirror of the script, which reads and writes
// the mob's GDScript members) onto plain state, with the parts that stepper
// hands back to the script (the wake, an attack's start and shots, the
// flames, the drill, the rover's blast, the touch, damage and death) ported
// from egy_enemy.gd. Each function keeps the script's name and its order of
// random draws. The body is an egyphys::Body (G1: CharacterBody2D's own
// motion) in the fight's egyphys::Space; the art is Art (BpbSprite's clock
// and state choice, from the exported clips); what a mob asks of its fight
// goes through Fight (EgyFight's answers).
//
// Float rules (as GDScript): Vector2 parts are real_t (float); scalar math on
// them is double, so parts are promoted before arithmetic.
//
// Data: native/standalone/data/egy_tables.json (tools/godot_export_egy_tables.gd):
// EgyEnemy's constant map, the EgyArena constants the mobs use, EgyFsm.THINK,
// HitFlash.DURATION_MS and the `hulk` clips.
// Script reference: egy_enemy.gd (tools/egy_mobs_native_verify).

#include "egy_physics.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cmath>
#include <map>
#include <memory>
#include <set>
#include <vector>

namespace egymob {

using godot::Array;
using godot::Dictionary;
using godot::Rect2;
using godot::String;
using godot::Vector2;

enum Template { SHOOTER = 0, MELEE = 1, PATROL = 2, MECH = 3, ROVER = 4 };

// BpbDocument.Box
struct Box {
	int64_t id = 0, start_ms = 0, duration_ms = 0, left = 0, top = 0, width = 0, height = 0;
	Rect2 logical_rect() const;
	bool is_hit() const { return id == 1; }
	bool active_at(int64_t t_ms) const { return t_ms >= start_ms && t_ms < start_ms + std::max<int64_t>(duration_ms, 1); }
};

// BpbDocument.BpbState
struct State {
	int64_t index = 0, flags = -1, prev_pose = -1, param = -1, duration_ms = 0;
	String name;
	std::vector<int64_t> frames; // each frame's time_ms
	std::vector<Box> boxes;
	int frame_at(double t_ms, bool loop) const;
};

// BpbDocument.Clip
struct Clip {
	String name;
	std::vector<State> states;
	Rect2 hit_reach; // Clip.hit_reach(): empty when it has no HIT box
	int find_state(const String &sname, int64_t sflags) const;
};

// EgyEnemy's constants (its script's constant map), and the few of EgyArena,
// EgyFsm and HitFlash it uses.
struct Consts {
	Dictionary map; // the whole constant map, by name
	Dictionary variants, cooldown, melee_anim_cooldown, attack_reach, attack_hazard, level_bouts, below_bouts,
			attack_chance, attack_band, root_after, mech_root, mech_turn_after, muzzle, shot_frame, sound_prefix,
			attack_sound, spawn_stand, swoop_jump_delay, pose_flags, normal_units;
	Array attack_chance_dx, wakes_facing, attack_front_only, ship_crouch, cover_crouch, cover_crouch_hold,
			awaken_walk_placed, awaken_walk_spawned, awaken_walk_engineer, engineer_walk, engineer_stand,
			mech_hurt_react, mech_wake_react, mech_drill_react, mech_death_delay, neighbour_wake_delay,
			melee_leap_delay, flame_launch_origins, flame_lob_origins, flame_gaps, shotgun_pellets;
	double gravity, fall_cap, drop_max, level_dy, air_pose_after, far_idle, chase_blink, chase_close, edge_turn,
			edge_off, edge_jump, climb_jump_standing, climb_jump_moving, climb_stop, climb_speed, climb_min,
			climb_max, climb_let_go_below, wall_let_go, wall_drop, wall_spring_vy, melee_close, melee_leap_vy,
			melee_leap_below, tail_from, tail_near_chance, tail_far_chance, engineer_far, mech_stand, mech_walk,
			mech_crouch_clip, mech_dash_after, mech_dash_creep, mech_dash_pass, mech_dash_edge, drill_reach,
			drill_up, drill_down, eloader_flame_after, flame_launch_at, flame_lob_at, flame_lob_above,
			attack_chance_up, attack_chance_down, aim_diagonal_deg, commando_throw_chance, rpg_rocket_chance,
			frame, neighbour_wake_range;
	int64_t climb_clip, let_go_clip, mech_crouch_param, punch_damage, tail_damage, flame_count, shotgun_spread;
	Vector2 drop_crouch, wake_box, melee_pause, pace_past_open, climb_reach, climb_wait, ship_crouch_hold,
			mech_dash_speed, eloader_sight, grenade_muzzle, rpg_muzzle, ngrenade_muzzle;
	// EgyArena, EgyFsm, HitFlash
	Vector2 ledge_size;
	double berserker_climb_speed = 0, berserker_climb_time = 0, berserker_leap_up = 0, think = 0.05,
		   flash_duration_ms = 132.0;
	bool victory_immune = true;
	// EgyProjectile's constant map (DATA, SPEED, NORMAL_SPEED, Kind, ...)
	Dictionary projectile, kinds;
	// EgyDrone's constant map; EgyArena.NORMAL_DRONE_HP
	Dictionary drone;
	int64_t normal_drone_hp = 0;
	// the exported EgyArena constants and the misc tables (drops' kinds, EC, stats)
	Dictionary arena, misc;
	std::map<String, Clip> clips;
	// EgyProjectile's kind by name (Kind.SGMBULLET ...)
	int64_t kind(const char *name) const;
	// EgyProjectile.speed(kind, fight)
	double shot_speed(int64_t kind, bool normal) const;
	// EgyProjectile.DATA[kind][1]
	Vector2 shot_size(int64_t kind) const;
	double proj(const char *name) const;
};

// The tables, from the decoded `data` of egy_tables.json; false (and the
// reason in `error`) when a part is missing.
bool load(const Dictionary &data, String *error = nullptr);
bool load_file(const String &path, String *error = nullptr);
bool loaded();
const Consts &consts();
const Clip *clip(const String &vid);
// godot_export_run_chests.gd's typed JSON, decoded (+ "r2": Rect2)
godot::Variant decode(const godot::Variant &v);

// A mob's BpbSprite (set "hulk"): which state it plays and its clock.
struct Art {
	String animation_name;
	const Clip *clip = nullptr;
	int state = -1; // index into clip->states (-1: none)
	String state_name;
	int64_t state_flags = -1; // _state_key
	bool loop = true;
	bool playing = true;
	double speed_scale = 1.0;
	double time_ms = 0.0;
	int frame_index = -1;
	bool finished = false;
	double facing = 1.0;
	// BpbSprite.animation_name = name: its _resolve (the state of the same
	// name and flags in the new clip, else none)
	void set_animation(const String &name);
	bool play_state_index(int index, bool restart = false);
	const State *current_state() const;
	int current_state_index() const { return state; }
	int64_t current_time_ms() const;
	// BpbSprite._process (its clock)
	void process(double delta);
};

// EgyFsm
struct Fsm {
	String state, previous, prefix;
	double time_in_state = 0.0, sleep_left = 0.0;
	void go(const String &next, double sleep = 0.0);
	void restart(const String &next, double sleep = 0.0);
	bool is_in(const String &which) const { return state == which; }
};

class Mob;
class Shot;
class Drone;

// Godot's global random numbers (Math::default_rand: the GDScript randf(),
// randf_range(), randi_range() the shots use): RandomPCG, bit for bit
// (core/math/random_pcg.h, as bs_compat/random.hpp).
struct Pcg {
	uint64_t state = 0, inc = 0;
	uint64_t current_inc = 1442695040888963407ULL;
	explicit Pcg(uint64_t p_seed = 12047754176567800795ULL) { seed(p_seed); }
	uint32_t rand();
	void seed(uint64_t p_seed);
	uint32_t rand(uint32_t p_bound);
	double randd();
	float randf();
	// Math::randf(), the GDScript global randf(): one draw over UINT32_MAX
	// (not RandomPCG::randf)
	float math_randf() { return float(rand()) / float(UINT32_MAX); }
	// Math::random(double, double), Math::random(int, int)
	double random(double p_from, double p_to) { return randd() * (p_to - p_from) + p_from; }
	int32_t random(int32_t p_from, int32_t p_to);
};

// EgyProjectile.make(fight.projectile_host(), kind, at, vel, fight): at is the
// shot's top-left in the host's space (the shot's centre less half its size).
struct ShotOut {
	int64_t kind = 0;
	Vector2 centre; // where the mob made it (world)
	Vector2 vel;
};

// What a mob asks of its fight (EgyFight / full_run_egy.gd).
class Fight {
public:
	virtual ~Fight() {}
	virtual Vector2 target_feet(const Vector2 &from) = 0;
	// INF while the fight has no late view yet
	virtual Vector2 lizard_view(const Vector2 &from) = 0;
	virtual bool target_airborne(const Vector2 &from) = 0;
	// EgyFight.initial_seed (>= 0: seeded) and next_entity_seed()
	virtual int64_t initial_seed() = 0;
	virtual int64_t next_entity_seed() = 0;
	// EgyArena.is_normal(fight): the normal Graveyard
	virtual bool normal() = 0;
	// fight.victory
	virtual bool victory() = 0;
	// the fight's global position (EgyFight is a Node2D at the room's origin)
	virtual Vector2 origin() { return Vector2(); }
	// the touch's gate: fight.anyone_touching(area) (true where the fight has
	// only anyone_near: `anyone_near(feet)`)
	virtual bool anyone_touching(const Rect2 &area, const Vector2 &feet) = 0;
	// fight.hurt_player_in(box, damage, from_centre, mob): true if it hurt one
	virtual bool hurt_player_in(const Rect2 &box, int64_t damage, const Vector2 &from_centre, Mob &mob) = 0;
	// a shot made (EgyProjectile.make), the bomb rover's blast among them
	virtual void shot(const ShotOut &shot, Mob &mob) = 0;
	// a shot's own child (a pulse, a burst, napalm: EgyProjectile._spawn_child)
	virtual void child_shot(const ShotOut &, Shot &) {}
	// EgyShip.sfx(name, mob)
	virtual void sfx(const String &name, Mob &mob) = 0;
	// fight.enemy_died(mob) (die())
	virtual void enemy_died(Mob &mob) = 0;
	// Net.current_hitter() at a killing hit
	virtual int64_t current_hitter() { return 0; }
	// the Dropship's ledges (fight.ship.ledge_under(feet)): the ledge's id, 0
	// for none; and a ledge's place (its global position), false when gone
	virtual int64_t ledge_under(const Vector2 &) { return 0; }
	virtual bool ledge_position(int64_t, Vector2 *) { return false; }
	virtual bool has_ship() { return false; }

	// --- the shots' (EgyProjectile) --------------------------------------------
	// fight.missile_target(from) (homing missiles), INF for none
	virtual Vector2 missile_target(const Vector2 &) { return Vector2(INFINITY, INFINITY); }
	// fight.hurt_player_in(box, damage, from_centre, shot)
	virtual bool hurt_player_by(const Rect2 &, int64_t, const Vector2 &, Shot &) { return false; }
	// fight.player_blast(shot, box, damage, hit_ids) (a barrel's blast)
	virtual void player_blast(Shot &, const Rect2 &, int64_t, std::set<int64_t> &) {}
	// ShieldBlock.taken_at_end(shot): an Ironclad shield took it as it ended
	virtual bool shield_takes_end(Shot &) { return false; }
	// EgyShip.sfx(name, shot)
	virtual void shot_sfx(const String &, Shot &) {}
	// the GDScript global generator the shots draw from
	virtual Pcg &global_rng() = 0;
	// a charging shot's launcher (attached_to): its global position, false
	// when it is gone
	virtual bool attached_place(int64_t, Vector2 *) { return false; }

	// --- the drones' (EgyDrone) ------------------------------------------------
	// fight.view_feet(delay, from): the target's feet `delay` s ago, INF none
	virtual Vector2 view_feet(double, const Vector2 &) { return Vector2(INFINITY, INFINITY); }
	// fight.interior(): the room the drones fly in
	virtual Rect2 interior() { return Rect2(16, 16, 2336, 848); }
	virtual void drone_shot(const ShotOut &, Drone &) {}
	virtual void drone_sfx(const String &, Drone &) {}
	virtual void drone_died(Drone &) {}
	// is_instance_valid(maker) and maker.is_alive()
	virtual bool mob_alive(int64_t) { return false; }
};

// One EgyEnemy.
class Mob {
	friend class Room;

public:
	Fight *fight = nullptr;
	egyphys::Space *space = nullptr;
	// the fight's mobs in tree order (group "egy_enemies"), for the
	// neighbours' wake
	std::vector<Mob *> *group = nullptr;
	int64_t id = 0; // the caller's own
	int64_t kernel_id = 0; // full_run_egy.gd's full_run_id meta (0: none)

	// --- EgyEnemy's members --------------------------------------------------
	String vid = "hulk.scavengergunman";
	int64_t hitpoints = 750;
	bool berserker = false;
	int64_t bay = -1;
	double _spawn_stand = -1.0;
	bool _spawn_stood = false, _spawn_held = false;
	// _v: hp, armor, contact damage, size, walk, run, jump, template
	int64_t v_hp = 750, v_armor = 0, v_contact = 30;
	double v_walk = 37.8, v_run = 154.2, v_jump = 356.6;
	Vector2 _size = Vector2(25, 45);
	int _template = SHOOTER;
	double _facing = 1.0;
	double _cooldown = 0.0;
	bool hurtbox = false; // _hurtbox != null
	bool hurtbox_on = false; // its ENEMY_LAYER bit (an unarmed rover: off)
	bool readout_visible = false;
	bool _dead = false;
	bool freed = false; // queue_free()
	int64_t killer_peer = 0;
	String _action;
	double _action_t = 0.0, _action_len = 0.0;
	int64_t _box_damage = 0;
	int64_t _flames_left = 0;
	double _flame_in = -1.0;
	bool _hurt = false;
	double _flame_next = 0.0;
	Vector2 _flame_dir = Vector2(1, 0);
	int64_t _flame_gap_i = 0;
	double _patrol_dir = 1.0;
	bool _aggro = false;
	String _mode;
	double _mode_t = 0.0, _mode_dir = 1.0, _pace_dir = 0.0;
	String _bout;
	double _bout_left = 0.0, _bout_toward = 0.0, _walk_dir = 0.0;
	struct Pending {
		double t = 0.0;
		int64_t kind = 0;
		Vector2 rel, vel;
	};
	std::vector<Pending> _pending_shots;
	double _action_air_t = 0.0;
	int64_t _bout_rel = -1;
	double _crouch_left = 0.0;
	int64_t _crouch_for = 0; // a ledge (Fight::ledge_*), 0: null
	double _pace_past = 600.0;
	int64_t _climb = 0;
	double _climb_t = 0.0, _climb_up_t = 0.0, _wall_side = 1.0;
	bool _wall_capped = false;
	godot::Ref<godot::RandomNumberGenerator> _rng;
	double _armed_at = 0.25;
	bool _armed = false;
	double _age = 0.0;
	String _pose = "stand";
	double _trans_left = -1.0, _jump_in = -1.0, _air_t = 0.0;
	bool _leaping = false;
	double _target_air = 0.0, _leap_after = -1.0, _since_damage_ms = -1.0, _emerge_left = 0.0;
	int64_t _drop_from = 0; // a ledge, 0: null
	double _drop_left = 0.0;
	bool ledge_drops = true;
	Fsm _atk, _mov;
	double _think_left = 0.0;
	Vector2 _late = Vector2(INFINITY, INFINITY);
	double _root_left = 0.0, _dying_left = -1.0, kill_latency = 0.0, _mech_react = -1.0, _drill_react = -1.0,
		   _crouch_at = -1.0;
	bool _dash_stop = false;
	double _provoke_in = -1.0;
	bool _provoked = false;
	double _attack_end = -1.0;
	String _woke_by;
	double _wake_in = -1.0;
	// _edge: [dir, choice, time left]
	double edge_dir = 0.0, edge_t = 0.0;
	String edge_choice;
	bool _think_now = false;
	double _frame_dt = 1.0 / 60.0;
	Vector2 _live = Vector2(INFINITY, INFINITY);
	double _awaken_len = 0.0, _patrol_len = 0.0, _climb_wait = 0.0;
	int64_t entity_seed = -1;
	// HitFlash.apply(_art, amount): the flash amount last set
	double flash = 0.0;

	egyphys::Body body; // CharacterBody2D (position: global_position)
	Art art;

	// EgyEnemy.make + _ready: in the space, seeded (as the fight seeds it)
	void ready(Fight *p_fight, egyphys::Space *p_space, std::vector<Mob *> *p_group, const String &p_vid,
			const Vector2 &feet, bool as_berserker = false, int64_t with_seed = -1);
	void step(double delta);

	// --- what the fight and the server call ------------------------------------
	bool is_mech() const { return _template == MECH; }
	void swoop_jump();
	bool is_leaping() const { return _leaping; }
	void emerge(double facing);
	bool is_emerging() const { return _emerge_left > 0.0; }
	void from_bay(int64_t i);
	void roll_ledge_drop(int64_t ledge, double rate, double delta);
	void drop_through(int64_t ledge);
	bool is_dropping() const { return _drop_from != 0 || _crouch_for != 0; }
	bool is_alive() const { return !_dead; }
	Rect2 body_rect() const;
	Vector2 centre() const;
	int64_t readout_armor() const { return v_armor; }
	String sound_prefix() const;
	void take_damage(double amount, bool is_crit = false, int64_t armor_pierce = 0, const Vector2 &hit_position = Vector2(INFINITY, INFINITY));
	void apply_hit(int64_t dealt, bool is_crit = false, const Vector2 &hit_position = Vector2(INFINITY, INFINITY), bool mitigated = false);
	int64_t native_death_delay_ms() const { return _template == MECH ? 247 : 0; }
	bool dies_at_zero_hp() const { return _template != MECH && !(_template == ROVER && !_armed); }
	void die();
	bool is_engaged() const { return _aggro; }
	const String &action() const { return _action; }
	// [Rect2 (fight space + origin), damage] while it can hurt
	struct HurtBox {
		Rect2 box;
		int64_t damage = 0;
	};
	std::vector<HurtBox> net_hurt_boxes() const;
	// {damage, hitboxdamage}
	void net_hurt_on_body(int64_t *damage, int64_t *hitboxdamage) const;
	Vector2 global_position() const { return body.position; }

	// --- the step's parts (public for the verifier) ---------------------------
	void wake(const String &cause);
	double quantile(const Array &q);

	// the wallers' build (full_run_egy_waller.gd: _begin("build", ...))
	void begin_action(const String &action_name, int64_t param, double seconds) { begin(action_name, param, seconds); }
	bool is_waller = false;

private:
	const Consts *k = nullptr;
	// the art
	void set_pose(const String &p);
	bool play_flags(int64_t flags);
	void step_transition(double delta);
	void play_param(int64_t param);
	void update_air_pose(double delta);
	void update_flash();
	// helpers
	Vector2 rel(const Vector2 &t) const;
	void face(const Vector2 &t);
	void begin(const String &action_name, int64_t param, double seconds, int64_t box_damage = 0);
	void cancel_action();
	void run_action(double delta);
	int64_t relation(const Vector2 &t) const;
	bool engaged(const Vector2 &t);
	Vector2 view(const Vector2 &t);
	void sense(const Vector2 &t);
	void stand();
	void take_off(double delta);
	void move(double dir, double speed, const String &pose);
	double reach(int64_t rel) const;
	bool blocked(double dir);
	void pace(const Vector2 &target, double speed, bool cover = false);
	void wall_contact(double ran);
	void start_climb(double side);
	void climb_step(double delta);
	void let_go(bool capped);
	void cling(double side);
	void wall_drop();
	void spring();
	void over_the_top();
	void wall_clip(int64_t param);
	Vector2 muzzle(const Vector2 &offset) const;
	void fire(const Vector2 &target);
	void shot(int64_t kind, const Vector2 &from_centre, const Vector2 &vel, int64_t frame = -1);
	void emit_shot(int64_t kind, const Vector2 &from_centre, const Vector2 &vel);
	void step_pending_shots(double delta);
	void think();
	void landed();
	void fsm_think(Fsm &f, double dt);
	void dispatch(Fsm &f, double dt);
	// the attack machine
	void atk_ready(double dt);
	void atk_windup(double dt);
	void atk_rooted(double dt);
	double attack_chance(const Vector2 &t) const;
	void start_attack(const Vector2 &t);
	// the cover machine
	void cover_idle(double dt);
	void cover_awaken(double dt);
	void walk_toward_late(bool keep = true);
	void cover_engaged(double dt);
	void cover_chase(double dx);
	void cover_above(const Vector2 &t);
	void climb_up();
	void cover_climb(double dt);
	void cover_below(double dt, const Vector2 &t);
	void cover_crouch(double dt);
	void cover_cover(double dt);
	// the melee machine
	void melee_idle(double dt);
	void melee_stand(double dt);
	void melee_step(double dt);
	void melee_chase(double dt);
	// the patrolling machine
	void patrol_idle(double dt);
	void patrol_awaken(double dt);
	void patrol_away(double dt);
	void patrol_stand(double dt);
	void patrol_mech(double dt);
	void level_bouts(double delta, const Vector2 &target);
	void below_bouts(double delta, const Vector2 &target);
	void ride(const Vector2 &target);
	bool leap_at_airborne(double delta, const Vector2 &target);
	double leap_delay();
	double bout_length(double mean);
	double toward_now(double dx) const;
	double bout_seconds(const String &bout, double mean);
	bool ground_at(double off) const;
	bool ground_ahead_at(double dir) const;
	bool solid_ahead(double dir) const;
	bool wall_ahead(double dir) const;
	bool edge_ahead(double dir) const;
	bool edge_go(double dir);
	bool ledge_overhead() const;
	bool on_ship_ledge() const;
	bool on_solid() const;
	bool spawn_standing();
	void drop_now(int64_t ledge);
	// the mechs, the rover
	void mech(double delta, const Vector2 &target);
	void mech_cycle(double delta, const Vector2 &target, double dx, double adx);
	void crouch();
	bool mech_dash(const Vector2 &target);
	void mech_walk(double dx, double adx);
	bool in_drill_reach(double adx, double dy) const;
	void begin_drill(const Vector2 &target);
	void turn(double after);
	void after_attack();
	bool eloader_flames_at(double dx, double dy) const;
	void begin_flames(const Vector2 &target);
	void emit_flame();
	void rover(double delta);
	void rover_explode();
	void touch_player();
	void touch_hit();
	std::vector<Rect2> authored_boxes() const;
	bool ray_hits(const Vector2 &from, const Vector2 &to, uint32_t mask) const;
	void set_mask_2(bool on);
	double randf();
	double randf_range(double a, double b);
};

} // namespace egymob
