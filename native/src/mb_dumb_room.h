#pragma once

// The Elite Underground Base's shared robots, shots and lifts (game/scripts/
// missions/dumb_common.gd, DumbRoom: r4's dumb_common) in native code: lane
// MB module MB14. DumbWaveMission, DumbMidMission and DumbBossMission build
// on it; their own glue (prepare, slices, controller events, telepads, doors)
// stays theirs.
//
// dumbroom::Room is engine-free (Variant containers and RandomNumberGenerator
// only): the NPCs' and projectiles' step (_step_dynamics: _step_npcs,
// _step_projectiles, with the robots' AI, aiming, firing, sweeps, bounces,
// bursts, explosions and retirement) and the lifts (step_elevators), method
// for method on the script's own rows: an actor is the same Dictionary with
// the same keys and value types, so the missions' scripts read and change
// them as before. What it asks of the room goes through dumbroom::Host: the
// host's objects (a static actor's place), its effects (_w_create,
// _w_props, _w_move, _w_sound, _anim, destroy, drop_supply) and the
// mission's own hook (_controller_npc_died). munitions_floor is a rule
// number (DumbRoom's floor, or DumbMidMission's walls).
//
// The standalone server gives Room its own containers and a Host over its
// object store. (Until 2026-11-29 a Godot class, DumbRoomCore, also ran a
// Room on the script's DumbRoom, reading its fields at each call.)
// Script reference: DumbRoom's methods (BARSTEAK_GLUE_NATIVE=0, `-- --no-native`,
// `core_script_only`, or a library without the class);
// tools/dumb_room_native_verify.

#include "mb_rules.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <memory>

namespace dumbroom {

constexpr int64_t DESTROY_INTERNAL = 1;
constexpr int64_t DESTROY_HITPOINTS = 2;
constexpr int64_t DESTROY_LIFETIME = 6;
constexpr double MUNITIONS_GRAVITY = 340000.0;
constexpr double MUNITIONS_TERMINAL = 160000.0;
constexpr double MUNITIONS_SIDE_SPEED = 59000.0;
constexpr double RIDE_MOUNT_MP = 6144.0;
constexpr double RIDE_BAND_MP = 8192.0;

// munitions_floor's rule
constexpr int64_t FLOOR_ROOM = 0; // DumbRoom: 262144
constexpr int64_t FLOOR_WALLS = 1; // DumbMidMission: the nearest wall below

// DumbRoom.NPC (r4's params.py), key for key and type for type
godot::Dictionary npc_table();

class Host {
public:
	virtual ~Host() {}
	// _host != null
	virtual bool present() = 0;
	// the live object's props' xmp/ymp, as int (WorldHost.get_object); false: none
	virtual bool object_place(int64_t oid, double &x, double &y) = 0;
	// _w_create (it marks `created` and makes the host's object)
	virtual void create(int64_t oid, const godot::Dictionary &props) = 0;
	virtual void set_props(int64_t oid, const godot::Dictionary &values) = 0;
	virtual void move_to_mp(int64_t oid, double x, double y, int64_t dt_ms) = 0;
	virtual void sound(int64_t oid, const godot::String &name) = 0;
	virtual void anim(int64_t oid, int64_t anim_id, int64_t time_ms) = 0;
	virtual void destroy(int64_t oid, int64_t reason) = 0;
	virtual void drop_supply(const godot::String &map, const godot::Vector2 &feet_cpx) = 0;
	// the mission's _controller_npc_died
	virtual void npc_died(int64_t oid) = 0;
};

class Room {
public:
	Host *host = nullptr;
	godot::Dictionary NPC = npc_table();
	// the script's fields
	godot::Dictionary actors, retired, counts, drone_children, drone_parents, lifts, animations, archetypes;
	godot::Array walls, bounds, players;
	double npc_ceiling = 0.0;
	int64_t next_id = 0;
	godot::Ref<godot::RandomNumberGenerator> rng;
	godot::String map_id;
	int64_t floor_rule = FLOOR_ROOM;

	godot::Dictionary projectile_props(const godot::String &key);
	godot::Array emit_points(const godot::String &vid, int64_t slot, const godot::Array &position, const godot::Array &size, int64_t facing);
	bool pose(int64_t oid, int64_t pose);
	godot::Array position_of(int64_t objid);
	godot::Variant nearest_player(const godot::Array &origin);
	godot::Dictionary add_actor(int64_t objid, const godot::Dictionary &props, double at, const godot::String &kind = "static",
			const godot::Variant &hp = godot::Variant(), const godot::Variant &ai = godot::Variant(), const godot::Array &vel = mb::pair(0.0, 0.0),
			const godot::Array &accel = mb::pair(0.0, 0.0));
	void sync_actor(godot::Dictionary row, double at);
	void retire(int64_t objid, int64_t reason, double at, bool native = false);
	void npc_died(int64_t objid, const godot::Dictionary &row, double at, int64_t reason);
	void munitions_burst(const godot::Dictionary &row, double at);
	void drone_burst(const godot::Dictionary &row, double at);
	void projectile_explosion(const godot::String &key, const godot::Dictionary &parent, double at);
	void native_velocity(int64_t objid, double at);
	int64_t drone_child_count(int64_t parent);
	godot::Variant spawn_shot(const godot::String &key, int64_t creator, double at, const godot::Variant &position = godot::Variant(),
			godot::Variant vel = godot::Variant(), const godot::Variant &accel = godot::Variant(), const godot::Variant &lifetime_ms = godot::Variant(),
			const godot::Variant &target = godot::Variant(), const godot::Variant &facing = godot::Variant());
	void step_dynamics(double start, double end);
	void step_npcs(double start, double end);
	void step_projectiles(double start, double end);
	void step_bounding(godot::Dictionary row, double dt, double end);
	double munitions_floor(const godot::Dictionary &row, double nx, double ny);
	void step_munitions(godot::Dictionary row, double dt, double end);
	bool outside(double x, double y, const godot::Dictionary &props);
	bool blocked(double x, double y, const godot::Dictionary &props);
	static double sweep_entry(const godot::Array &start, const godot::Array &end, const godot::Array &size, const godot::Array &rect);
	static godot::Variant sweep_contact(const godot::Array &start, const godot::Array &end, const godot::Array &size, const godot::Array &rect);
	godot::Array surfaces();
	void face(godot::Dictionary row, double dx);
	godot::Array ground_step(godot::Dictionary row, double dt, double vx);
	bool fly_step(godot::Dictionary row, double dt, double vx, double vy);
	godot::Array muzzle(const godot::Dictionary &row, const godot::String &key, int64_t direction);
	void fire(godot::Dictionary row, const godot::String &key, double at, int64_t direction = 0);
	double triangular(double low, double high, double mode);
	void announce(godot::Dictionary row, const godot::Variant &key, int64_t anim, const godot::Variant &emit, double at, double duration);
	bool acquire_target(godot::Dictionary row, const godot::Dictionary &player, const godot::Dictionary &spec, double at);
	void npc_tick(godot::Dictionary row, double dt, double at);
	void rocketeer_tick(godot::Dictionary row, const godot::Dictionary &p, double dt, double at, double dx, double dy, bool acquired);
	void step_elevators(double start, double end, const godot::Dictionary &rule, const godot::Array &identities);
	godot::Variant lift_rider(const godot::Dictionary &state, double x, double y, double w);
};

} // namespace dumbroom

