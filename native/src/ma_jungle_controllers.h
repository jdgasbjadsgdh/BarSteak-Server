#pragma once

// Lane MA (port-missions-a), module MA8: the Elite Strands controllers of
// game/scripts/missions/jungle_mid.gd and jungle_boss.gd in native code.
//   JungleMidController: r4's jungle_mid controller.py, the Swirl's thirteen
//     bars, their waves, recoveries, motions, egg casts and the victory, on a
//     queue ordered by time and arrival.
//   JungleBossController: r4's jungle_boss controller.py, the boss's sweeps
//     and holds over four phases with time-and-damage gates, the lane choice
//     (a player's height or a uniform legal lane), and the snake, skitter and
//     fireshot waves on exponential and cooldown clocks.
// Same state, RandomNumberGenerator draws and events as the scripts
// (tools/jungle_controllers_native_verify); the GDScript classes stay the
// reference (BARSTEAK_GLUE_NATIVE=0 or `-- --no-native`). The missions read
// (and set) the fields they always did, as properties.

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

class JungleMidController : public godot::RefCounted {
	GDCLASS(JungleMidController, godot::RefCounted)

	godot::Dictionary entities;
	godot::Ref<godot::RandomNumberGenerator> rng;
	double time = 0.0;
	int64_t broken = 0;
	double damage_total = 0.0;
	double hp = 575.0;
	godot::String state = "idle";
	bool started = false;
	godot::Array queue;
	int64_t sequence = 0;
	bool cocoons = false;

	void schedule(double at, const char *kind, const godot::Dictionary &values);

protected:
	static void _bind_methods();

public:
	void setup(const godot::Variant &mission, int64_t seed_value);
	godot::Array begin();
	godot::Array add_damage(double value);
	godot::Array step(double dt);
	godot::Dictionary status() const;
	godot::Dictionary internals() const;

	int64_t get_broken() const { return broken; }
	double get_hp() const { return hp; }
	godot::String get_state() const { return state; }
	double get_time() const { return time; }
};

class JungleBossController : public godot::RefCounted {
	GDCLASS(JungleBossController, godot::RefCounted)

	godot::Dictionary P;
	godot::Ref<godot::RandomNumberGenerator> rng;
	godot::String state = "dormant";
	int64_t phase = 1;
	double time = 0.0;
	double phase_started = 0.0;
	double damage_total = 0.0;
	double phase_damage = 0.0;
	int64_t pass_index = 0;
	double lane = 0.0;
	int64_t dir = -1;
	double span[2] = { 0.0, 0.0 };
	double x = 0.0;
	double pass_t = 0.0;
	double pass_dur = 0.0;
	double dwell_t = 0.0;
	int64_t hold_phase = 1;
	bool kill_unlocked = false;
	bool kill_armed = false;
	double hp = 0.0;
	godot::Dictionary worms;
	int64_t passes = 0;
	double next_snake = 0.0;
	double next_skitter = 0.0;
	double next_fireshot = 0.0;

	double draw(const godot::Variant &table);
	double draw_fireshot();
	double pass_duration() const;
	godot::Dictionary pass_event() const;
	godot::Array spawn_events(bool skitter);

protected:
	static void _bind_methods();

public:
	void setup(const godot::Variant &mission, int64_t seed_value);
	double add_damage(double value);
	bool defeated() const;
	double remaining_hp() const;
	bool gate_open() const;
	godot::Array npc_died(int64_t objid);
	godot::Array activate();
	double choose_lane(const godot::Array &player_ys);
	godot::Array step(double dt, const godot::Array &player_ys);
	godot::Dictionary status() const;
	godot::Dictionary internals() const;

	godot::String get_state() const { return state; }
	void set_state(const godot::String &s) { state = s; }
	int64_t get_phase() const { return phase; }
	godot::Dictionary get_worms() const { return worms; }
	void set_worms(const godot::Dictionary &w) { worms = w; }
	bool get_kill_unlocked() const { return kill_unlocked; }
	double get_phase_damage() const { return phase_damage; }
	double get_time() const { return time; }
	double get_hp() const { return hp; }
};
