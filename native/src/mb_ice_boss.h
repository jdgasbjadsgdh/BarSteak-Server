#pragma once

// The Elite Frozen Blight boss fought on its own (game/scripts/missions/
// ice_boss.gd, IceBossMission.Controller) in native code: lane MB module MB4.
// Field for field (MB_FIELD properties of the script's names and shapes) and
// method for method; the pack's data (templates, dynamic templates,
// entities, scene, solids, ledges, surfaces, spikes) comes in at setup. The
// pack's layout roll stays in the script (it only picks one of r4's layouts).
// The falling spikes' shuffle is the engine's Array.shuffle, on the global
// RNG, as the script's.
// Script reference: the inner Controller (BARSTEAK_GLUE_NATIVE=0, or a
// library without this class); tools/ice_boss_native_verify. A players
// snapshot the script would stop on goes to IceBossMission._players_script
// on this object (`players_script`), as in MB1.

#include "mb_rules.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/callable.hpp>

class IceBossController : public godot::RefCounted {
	GDCLASS(IceBossController, godot::RefCounted)

	godot::Dictionary templates, dynamic_templates, entities, scene, spikes;
	godot::Array solids, ledges, surfaces;
	godot::Callable players_script;

	void _emit(const char *kind, const godot::Dictionary &fields = godot::Dictionary());
	godot::Dictionary _static(int64_t oid) const;
	void _enter_phase(const godot::String &phase_name);
	void _horn(godot::Dictionary actor, bool summon = true, bool animate = true);
	void _small_phase_tick();
	void facing(godot::Dictionary a, double sign);
	void pose(godot::Dictionary a, int64_t value);
	void anim(const godot::Dictionary &a, int64_t anim_id, double duration);
	godot::Dictionary _new(const godot::String &kind, const godot::String &vid, const godot::Array &pos,
			const godot::Dictionary &fields = godot::Dictionary());
	void remove(godot::Dictionary a, const godot::String &reason = "INTERNAL");
	void ground(godot::Dictionary a, double dt, double gravity = 1400.0, bool platforms = true);
	void _small_tick(double dt);
	void _wave();
	void _spawn_egg(godot::Dictionary warning);
	godot::Variant _select_fire_target();
	godot::Variant _fire_target(godot::Dictionary actor);
	godot::Variant _projectile(godot::Dictionary owner, const godot::String &kind);
	void _home_fire(godot::Dictionary actor);
	void _npc_tick(godot::Dictionary a, double dt);
	int64_t _choose_side() const;
	void _big_state(const godot::String &action, double duration);
	void _begin_volley();
	void _jump(bool up, const godot::Variant &height = godot::Variant());
	void _begin_move(bool allow_platform = true, bool choose_side = true);
	void _large_tick(double dt);
	void _start_death();
	void _fall_spikes();
	void _flying_tick(godot::Dictionary a, double dt);
	void _tick(double dt);

protected:
	static void _bind_methods();

public:
	MB_FIELD(int64_t, seed_value)
	MB_FIELD(godot::Ref<godot::RandomNumberGenerator>, rng)
	MB_FIELD(double, time)
	MB_FIELD(double, remainder)
	MB_FIELD(godot::Array, events)
	MB_FIELD(godot::Dictionary, players)
	MB_FIELD(godot::Dictionary, actors)
	MB_FIELD(godot::Dictionary, retired)
	MB_FIELD(int64_t, next_id)
	MB_FIELD(godot::String, state)
	MB_FIELD(double, engaged)
	MB_FIELD(int64_t, wave)
	MB_FIELD(int64_t, volley)
	MB_FIELD(godot::String, combat_phase)
	MB_FIELD(godot::Variant, phase_started)
	MB_FIELD(double, phase_damage)
	MB_FIELD(godot::Array, phase_history)
	MB_FIELD(double, large_next_horn)
	MB_FIELD(double, next_horn)
	MB_FIELD(godot::Array, pending)
	MB_FIELD(godot::Dictionary, fallen)
	MB_FIELD(int64_t, spike_wave)
	MB_FIELD(double, next_sync)
	MB_FIELD(godot::Dictionary, small)
	MB_FIELD(godot::Dictionary, large)
	MB_FIELD(double, damage_received)
	MB_FIELD(int64_t, shots)
	MB_FIELD(int64_t, npc_kills)
	MB_FIELD(double, deadline)

	IceBossController();

	// IceBossMission.center / dist (Vector2.distance_to: real_t components)
	static godot::Array center(const godot::Dictionary &a);
	static double dist(const godot::Array &a, const godot::Array &b);

	// Controller._init(pack, seed): the pack's fields and the script's
	// players function.
	void setup(const godot::Dictionary &p_templates, const godot::Dictionary &p_dynamic, const godot::Dictionary &p_entities,
			const godot::Dictionary &p_scene, const godot::Array &p_solids, const godot::Array &p_ledges, const godot::Array &p_surfaces,
			const godot::Dictionary &p_spikes, int64_t p_seed, const godot::Callable &p_players_script);
	void emit(const godot::String &kind, const godot::Dictionary &fields);
	godot::Array drain();
	void set_players(const godot::Dictionary &all);
	void start();
	double phase_elapsed() const;
	godot::Array phase_requirements() const;
	int64_t hp_left() const;
	bool phase_ready() const;
	godot::Variant target(const godot::Dictionary &a, double distance = mb::INF, int64_t side = 0) const;
	godot::Variant full_platform() const;
	godot::Array step(double dt);
	godot::Array add_damage(double value, int64_t objid, int64_t player);
	godot::Array native_destroy(int64_t oid, int64_t reason);
	godot::Dictionary status() const;
};
