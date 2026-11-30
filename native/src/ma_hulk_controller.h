#pragma once

// Lane MA (port-missions-a), module MA3: game/scripts/missions/hulk_mid.gd's
// Controller (r4's hulk_mid controller.py: the two Seekers of the Elite
// Graveyard mid, the normal Graveyard's one) in native code. The Graveyard
// runs nest this fight (full_run.gd objects()); the standalone hulk_mid
// mission plays it.
//
// The Seekers stay Dictionaries in `bosses`, as the script keeps them: the
// mission moves them there itself (_action "move"), and reads them for their
// hit points and the chest. Same events, same RandomNumberGenerator draws,
// Godot's MAX/MIN and real_t Vector2 lengths (tools/hulk_controller_native_verify).
// HulkMidMission.Controller stays the reference (BARSTEAK_GLUE_NATIVE=0 or
// `-- --no-native`); HulkMidMission chooses in _new_controller().
//
// r4's units: mPixel (256 per client px) and seconds.

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

#define MA_HULK_KEYS(X)                                                                                              \
	X(id) X(pos) X(vel) X(activated) X(activator) X(target) X(damage_by_player) X(first_hit) X(phase) X(damage)    \
	X(late_damage) X(action) X(summons) X(dead) X(next_fan) X(fan_release) X(next_summon) X(summon_start)         \
	X(mini_index) X(next_mini) X(next_trail) X(cycle_origin) X(kind) X(at) X(alive) X(center) X(player)           \
	X(last_velocity) X(summon_heading) X(summon_initial_speed) X(round) X(index) X(angle) X(fan_angle)            \
	X(velocity) X(dt) X(time) X(state) X(late) X(xmp) X(ymp) X(boss) X(boss_spawns) X(chase) X(summon) X(idle)    \
	X(first_damage) X(remaining_damage) X(fan_period_s) X(late_slow_px_s) X(summon_animation_s)                   \
	X(summon_period_s) X(activation_px) X(trail_jitter) X(trail_period_s) X(death_time_s) X(first_time_s)        \
	X(summon_drift_px_s) X(summon_brake_s) X(mini_spacing_s) X(motion_period_s) X(pause_s) X(dash_s)             \
	X(late_fast_px_s) X(fast_px_s) X(slow_px_s) X(fan_range_px) X(fan_windup_s)

class HulkController : public godot::RefCounted {
	GDCLASS(HulkController, godot::RefCounted)

public:
	struct Keys {
#define MA_HULK_DECLARE(name) godot::Variant name;
		MA_HULK_KEYS(MA_HULK_DECLARE)
#undef MA_HULK_DECLARE
		Keys();
	};

private:
	Keys K;
	godot::Dictionary rule;
	godot::Ref<godot::RandomNumberGenerator> rng;
	double time = 0.0;
	godot::String state = "waiting";
	godot::Dictionary players;
	godot::Array events;
	godot::Dictionary bosses;

	void emit(const char *kind, const godot::Dictionary &values);
	godot::Array drain();
	godot::Variant target_of(godot::Dictionary b);
	void activate(godot::Dictionary b, const godot::Variant &player_id);
	void summon(godot::Dictionary b);

protected:
	static void _bind_methods();

public:
	// Controller._init(room_pack, seed_value): the pack's scene and entities
	void setup(const godot::Variant &pack, int64_t seed_value);
	// set_players: true, or null where the script stops on a type error
	// (the players before the bad row kept, as the script leaves them)
	godot::Variant set_players(const godot::Dictionary &all);
	godot::Array add_damage(double value, int64_t objid, const godot::Variant &player_id);
	godot::Array step(double dt);
	godot::Dictionary status() const;

	godot::Dictionary get_bosses() const { return bosses; }
	godot::Dictionary get_rule() const { return rule; }
	godot::Dictionary get_players() const { return players; }
	godot::String get_state() const { return state; }
	double get_time() const { return time; }
	godot::Array get_events() const { return events; }
};
