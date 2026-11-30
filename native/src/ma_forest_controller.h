#pragma once

// Lane MA (port-missions-a), module MA5: game/scripts/missions/forest.gd's
// Controller (r4's fireforest controller.py: the Goblin Master of the Elite
// Fire Forest mid, the Goblin Mother of its boss) in native code, for the
// standalone forest_mid / forest_boss missions.
//
// It keeps the script's state as the script keeps it (actors as
// Dictionaries, the same RandomNumberGenerator draws, the lob order from
// Array.shuffle's global generator as the script draws it), and uses
// MissionKernel's forest helpers (platform rise, walking, embedding, sweeps)
// where the script uses them, so every event it returns is the script's
// (tools/forest_controller_native_verify). ForestMission.Controller stays
// the reference (BARSTEAK_GLUE_NATIVE=0 or `-- --no-native`).
//
// r4's units: client px and seconds.

#include "mission_kernel.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

class ForestController : public godot::RefCounted {
	GDCLASS(ForestController, godot::RefCounted)

	godot::Ref<MissionKernel> kernel;
	godot::String kind = "mid";
	godot::Dictionary entities, scene, templates, dynamic_templates;
	godot::Array solids;
	godot::Ref<godot::RandomNumberGenerator> rng;
	double time = 0.0;
	godot::String state = "waiting";
	int64_t phase = 0;
	godot::Dictionary players;
	godot::Array events;
	godot::Dictionary actors;
	int64_t next_id = 2000;
	double next_wire = 0.0;
	godot::Dictionary seen_damage;
	godot::Dictionary retired;
	godot::Array pending;
	double damage = 0.0;
	godot::Variant timer_start;
	double phase_start = 0.0;
	double next_attack = 0.0;
	godot::String action = "idle";
	godot::Variant motion;
	double next_slam = 0.0;
	double next_turn = 0.0;
	int64_t direction = -1;
	double next_bug = 0.0;
	double next_fire = 0.0;
	godot::Variant death_at;
	int64_t kills = 0;
	int64_t boss_pillar = 0;
	godot::Array spawn_regions;
	godot::Array platform_next;
	godot::Array platform_boxes;
	godot::Array tick_boxes;
	godot::Dictionary boss;
	double until = 0.0;
	int64_t slam_pillar = 0;
	godot::Array death_landing;

	godot::Dictionary props_of(const godot::String &vid) const;
	void emit(const char *k, const godot::Dictionary &data = godot::Dictionary());
	godot::Array drain();
	godot::Variant target(const godot::Dictionary &a, double distance) const;
	void face(godot::Dictionary a, double sign);
	void pose(godot::Dictionary a, int64_t value);
	void anim(const godot::Dictionary &a, int64_t slot, double duration);
	void sound(const godot::Dictionary &a, const char *sound_name);
	godot::Dictionary new_actor(const char *k, const godot::String &vid, const godot::Array &pos, const godot::Array &vel,
			double life, const godot::Dictionary &extra);
	void remove(godot::Dictionary a, const char *reason);
	void schedule(double delay, const char *k, const godot::Dictionary &data);
	bool ready() const;
	void activate();
	void mid_attack();
	void mid_emit(const godot::Dictionary &e);
	int64_t count_bugs() const;
	godot::Dictionary spawn_platform(int64_t region);
	void platforms_step();
	void bugs(bool air);
	void fire(bool air);
	int64_t choose_pillar(bool adjacent);
	void begin_motion(const godot::Array &destination, double duration, const godot::String &mode, double arc);
	void ground_attack();
	void phase_transition();
	double flight_height(int64_t ph) const;
	void begin_flight();
	void move_boss(double dt);
	void air_step(double dt);
	void begin_death();
	void finish_death();
	void dispatch(const godot::Dictionary &e);
	void impact(godot::Dictionary a);
	void ground(godot::Dictionary a, double dt);
	void resolve_embedded(godot::Dictionary a);
	void actors_step(double dt);
	void tick(double dt);

protected:
	static void _bind_methods();

public:
	// Controller._init(room_pack, seed_value)
	void setup(const godot::Variant &pack, int64_t seed_value);
	void start();
	godot::Variant set_players(const godot::Dictionary &all);
	godot::Array add_damage(double value, int64_t objid, const godot::Variant &player_id, const godot::Variant &event_id);
	godot::Array native_destroy(int64_t objid, int64_t reason);
	godot::Array step(double dt);
	godot::Dictionary status() const;
	// the whole state, for the parity check
	godot::Dictionary internals() const;

	godot::Dictionary get_actors() const { return actors; }
	godot::String get_state() const { return state; }
	int64_t get_phase() const { return phase; }
	double get_time() const { return time; }
	godot::Dictionary get_boss() const { return boss; }
	godot::Dictionary get_players() const { return players; }
	godot::String get_action() const { return action; }
};
