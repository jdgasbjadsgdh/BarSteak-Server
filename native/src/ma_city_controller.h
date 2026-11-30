#pragma once

// Lane MA (port-missions-a), modules MA1-MA2: game/scripts/missions/city.gd's
// fight controller (CityMission.Controller with its MidController and
// BossController) in native code. The Elite and normal Vanquished runs nest
// these two fights (full_run.gd objects(): r4's city_mid / city_boss), and
// the standalone city missions play them.
//
// It keeps the GDScript controller's own state as the GDScript keeps it (the
// actors as Dictionaries, positions in doubles, the same RandomNumberGenerator
// calls in the same order), so every event it returns is the script's event
// (tools/city_controller_native_verify compares them by var_to_str). The
// GDScript classes stay as the reference (BARSTEAK_GLUE_NATIVE=0, or
// `-- --no-native`); CityMission chooses in _native_controller().
//
// r4's units: client px and seconds.

#include "mission_grid.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <array>

// The Dictionary keys and kind names the controller uses, made once per
// controller (String keys, as the script's literals are).
#define MA_CITY_KEYS(X)                                                                                              \
	X(id) X(kind) X(vid) X(pos) X(size) X(vel) X(hp) X(born) X(expiry) X(owner) X(facing) X(pose) X(children)      \
	X(next_attack) X(next_jump) X(grounded) X(properties) X(wire_y) X(wire_facing) X(at) X(values) X(anim) X(duration) X(name)    \
	X(actor) X(reason) X(quiet) X(callback) X(carrier) X(hawk) X(hammer) X(alive) X(center) X(hitpoints)           \
	X(xmp) X(ymp) X(wmp) X(hmp) X(value) X(hit_source) X(speed) X(life) X(lifetime) X(move) X(xvel) X(yvel)       \
	X(wire_linear) X(blocktype) X(removetype) X(rotate) X(target) X(direction) X(shotkind) X(large) X(heading)     \
	X(count) X(velocities) X(armed) X(damage) X(next_trail) X(target_dy) X(trail) X(spacing) X(segments)           \
	X(launch_speed) X(gravity) X(wait_min_s) X(wait_max_s) X(first_s) X(x) X(y) X(time) X(slot) X(index)           \
	X(spread) X(mode) X(mode_until) X(attack_facing) X(charge_sign) X(next_charge) X(stop_x) X(platform_edge)     \
	X(entering) X(max_speed) X(arrived) X(depart) X(blocked) X(contact_ids) X(contact_damage) X(hitboxdamage)     \
	X(hammer_start) X(hammer_until) X(active) X(attack_until) X(until) X(sign) X(falling) X(from_y) X(claw)        \
	X(position) X(edge) X(left) X(right) X(boss_hp) X(counts) X(state) X(phase) X(kills) X(start) X(end)           \
	X(attached) X(jump_target) X(hurt_leap) X(jump_end) X(leap_start) X(leap_origin) X(leap_landing)              \
	X(leap_duration) X(landed_once) X(vertical) X(edge_limited) X(lane) X(native_path) X(path) X(wander_until)     \
	X(wander_offset) X(drop) X(invulnerable) X(trigger) X(quota) X(round) X(side) X(timer) X(damage_taken)        \
	X(roll_at) X(roll_slot) X(z) X(elapsed) X(anchors) X(offset) X(relativeto) X(objid) X(to) X(anchor) X(links)   \
	X(links_configured) X(lerp) X(percentage) X(step_delta) X(next_mode) X(ids) X(angles) X(angle) X(magnitude)   \
	X(soundprefix) X(armor) X(opening_spawned) X(claws) X(special_final) X(sentry_ids) X(cargo_ids) X(tracks)     \
	X(mid_center) X(tank_starts) X(tank_ends) X(boss_start) X(boss_ground_y) X(boss_hover_y) X(npc)               \
	X(projectile) X(worm) X(mid) X(encounter) X(FACING) X(POSE) X(HITPOINTS) X(MOVE) X(TERRAINTYPE) X(DAMAGE)     \
	X(BLOCKTYPE) X(HITBOXDAMAGE) X(INVULNERABLE) X(cargo) X(sentry) X(flyer) X(infantry) X(skiff) X(copter)       \
	X(wreck) X(shot) X(ghostshot) X(missile) X(bomb) X(blast) X(fx) X(cart) X(arm) X(wormpart) X(clone)           \
	X(midboss) X(body) X(tank) X(chain) X(corpse) X(tank_wreck) X(INTERNAL) X(SHIELD)         \
	X(DAMAGES) X(BLOCKED) X(LIFETIME)

class CityController : public godot::RefCounted {
	GDCLASS(CityController, godot::RefCounted)

public:
	struct Keys {
#define MA_CITY_DECLARE(name) godot::Variant name;
		MA_CITY_KEYS(MA_CITY_DECLARE)
#undef MA_CITY_DECLARE
		Keys();
	};

private:
	Keys K;
	bool boss_kind = false;
	godot::String kind = "mid";
	// the mission's tables (CityMission's own, shared)
	godot::Dictionary entities, templates, dynamic_templates, emitters, scene;
	godot::Array solids, ledges;
	godot::Ref<godot::RandomNumberGenerator> rng;

	// Controller
	double time = 0.0;
	godot::String state = "waiting";
	int64_t phase = 0;
	godot::Dictionary actors;
	godot::Array events;
	godot::Array pending;
	godot::Dictionary players;
	godot::Dictionary retired;
	godot::Dictionary seen_damage;
	int64_t next_id = 2000;
	double next_wire = 0.0;
	int64_t kills = 0;
	godot::Array tick_boxes;
	godot::Array tick_surfaces;
	godot::Variant boss;
	double next_worm = 0.0;
	godot::Variant worm;
	godot::Dictionary contact_cooldowns;
	double next_contacts = 0.0;
	godot::Ref<MissionGrid> solid_grid, platform_grid, fixed_grid, static_solid_grid, static_platform_grid;

	// MidController
	std::array<double, 4> next_cart;
	std::array<bool, 4> lane_unlocked = { false, false, false, false };
	double next_flyer = 0.05;
	godot::Variant boss_started;
	godot::Variant motion;
	double next_clone = 0.0;
	bool reposition = false;
	double death_at = 0.0;

	// BossController
	int64_t opening_spawned = 0;
	double next_opening = 0.0;
	double stage_at = 0.0;
	godot::Array tanks;
	double next_copter = 0.0;
	double next_formation = 0.0;
	double next_tank_fly = 0.0;
	godot::Variant locked_target;
	godot::Variant ramp_at;
	godot::Variant final_at;
	godot::Array claws;
	int64_t round_number = 0;
	double last_burst = 0.0;
	bool special_final = false;

	// helpers
	godot::Dictionary props_of(const godot::Variant &vid) const;
	godot::Ref<MissionGrid> grid(const godot::Array &entries, const godot::Ref<MissionGrid> &under) const;
	void emit(const godot::Variant &k, const godot::Dictionary &data = godot::Dictionary());
	godot::Array drain();
	void on_start();
	godot::Variant target(const godot::Dictionary &a, double distance) const;
	void face(godot::Dictionary a, double dx);
	void pose(godot::Dictionary a, int64_t value);
	void anim(const godot::Dictionary &a, int64_t slot, double duration);
	void sound(const godot::Dictionary &a, const godot::String &sound_name);
	void world_sound(const godot::String &sound_name);
	void props(const godot::Dictionary &a, const godot::Dictionary &values);
	godot::Dictionary make(const godot::Variant &k, const godot::Dictionary &p, int64_t oid) const;
	godot::Dictionary new_actor(const godot::Variant &k, const godot::String &vid, const godot::Array &pos,
			const godot::Array &vel, double life, const godot::Dictionary &extra);
	void remove(godot::Dictionary a, const godot::Variant &reason);
	void gated_damage(godot::Dictionary a, double value);
	void schedule(double delay, const char *callback, const godot::Dictionary &data);
	godot::Dictionary fire(const godot::Dictionary &owner, const godot::String &vid, godot::Variant target_pos,
			godot::Variant direction, const godot::Variant &pos, const godot::Variant &k, godot::Dictionary extra);
	void pending_fire(const godot::Dictionary &e);
	void impact(godot::Dictionary a);
	godot::Dictionary spawn_flyer(godot::Variant pos);
	godot::Dictionary spawn_infantry(const godot::Array &pos, const godot::Variant &carrier, godot::String vid,
			int64_t facing);
	godot::Variant spawn_formation(int64_t side, bool initial);
	godot::Array ground_physics(godot::Dictionary a, double dt);
	void hammer_step(const godot::Dictionary &a);
	godot::Dictionary launch_missile(const godot::Dictionary &a, bool large);
	void projectiles_step(double dt);
	void worm_step(double dt);
	void victory();
	void encounter_step(double dt);
	void call_back(const godot::Dictionary &e);
	void wire_pass();
	void cargo_step(double dt);
	void claw_crush(int64_t oid, const godot::Dictionary &claw);
	void cargo_damage(int64_t oid, double value, const godot::Variant &attacker);
	godot::Array move_actor(godot::Dictionary a, double dt, double gravity, bool platforms);
	void cargo_contacts();
	godot::Array emit_point(const godot::Dictionary &a, int64_t slot, int64_t index) const;
	void start_volley(godot::Dictionary a, const godot::Array &tgt);
	void npc_emit(const godot::Dictionary &e);
	void flyer_step(godot::Dictionary a, double dt, const godot::Variant &tgt);
	godot::Array skiff_stop(int64_t side, double y) const;
	void skiff_step(godot::Dictionary a, double dt);
	void skiff_lob(const godot::Dictionary &e);
	void infantry_step(godot::Dictionary a, double dt, const godot::Variant &tgt);
	void npcs_step(double dt);

	// MidController
	void mid_gated_damage(godot::Dictionary a, double value);
	void jump(const godot::Array &destination, double duration);
	double leap_area(double t, double duration) const;
	double leap_vertical_speed(double dy, double duration) const;
	void jump_away(godot::Variant a);
	void walk_platforms(godot::Dictionary a, double dt);
	void start_mid_volley(godot::Dictionary a);
	void mid_emit(const godot::Dictionary &e);
	void spawn_cart(int64_t lane);
	void clone();
	void clone_step(godot::Dictionary a, double dt);
	void mid_encounter_step(double dt);

	// BossController
	void enter(const godot::String &s);
	void boss_gated_damage(godot::Dictionary a, double value);
	void begin_tanks();
	void tanks_step();
	void tank_slam(const godot::Dictionary &e);
	void tank_missile(const godot::Dictionary &e);
	void spawn_body();
	void make_claws();
	void claw_step(double dt);
	void arm_links(godot::Dictionary a);
	void collapse();
	godot::Variant choose_locked_target();
	void body_attack();
	void body_emit(const godot::Dictionary &e);
	void body_round(const godot::Dictionary &e);
	bool final_ready() const;
	void explode();
	void body_step(double dt);
	void boss_encounter_step(double dt);

protected:
	static void _bind_methods();

public:
	CityController();
	// Controller._init(mission, seed_value): the mission's kind and tables
	void setup(const godot::Variant &mission, int64_t seed_value);
	void start();
	// set_players: true, or null where the script stops on a type error
	// (with the players before the bad entry kept, as the script leaves them)
	godot::Variant set_players(const godot::Dictionary &all);
	godot::Array step(double dt);
	godot::Array add_damage(double value, int64_t objid, const godot::Variant &player_id,
			const godot::Variant &event_id);
	godot::Array native_destroy(int64_t objid, int64_t reason);
	godot::Array current_targets() const;
	godot::Dictionary status() const;

	godot::Dictionary get_actors() const { return actors; }
	godot::String get_state() const { return state; }
	int64_t get_phase() const { return phase; }
	double get_time() const { return time; }
	godot::Variant get_boss() const { return boss; }
	int64_t get_kills() const { return kills; }
	godot::Dictionary get_players() const { return players; }
	godot::Array get_pending() const { return pending; }
	godot::Array get_events() const { return events; }
	godot::Dictionary get_retired() const { return retired; }
	godot::String get_kind() const { return kind; }
	// the rest of the state, for the parity check
	godot::Dictionary internals() const;
};
