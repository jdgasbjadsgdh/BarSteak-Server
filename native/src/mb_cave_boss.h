#pragma once

// The Elite Fungus Cave boss (game/scripts/missions/cave_boss.gd,
// CaveBossMission.Controller) in native code: lane MB module MB5. The live
// Elite and normal Fungus Cave runs fight it nested in full_run.gd, and the
// standalone mission plays it alone. Field for field (MB_FIELD properties of
// the script's names and shapes) and method for method; the mission's data
// (scene, entities, dynamic templates, solids, ledges, surfaces) comes in at
// setup instead of through the controller's `m`. The flies are the existing
// CaveBossKernel's (fly, sink_release, claw_release), made and seeded where
// the script makes it, so the draws are the same; the script's own r4 flight
// (no kernel: `-- --no-native`) stays in the script, which is then chosen.
// The script's emit merges the fields into {kind, at} without a copy, so
// events share arrays with the state where the script's do: this keeps the
// same sharing.
// Script reference: the inner Controller (BARSTEAK_GLUE_NATIVE=0,
// `-- --no-native`, or a library without this class);
// tools/cave_boss_native_verify. A players snapshot the script would stop
// on goes to CaveBossMission._players_script on this object, as in MB1.

#include "mb_rules.h"

#include "cave_boss_kernel.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/callable.hpp>

class CaveBossController : public godot::RefCounted {
	GDCLASS(CaveBossController, godot::RefCounted)

	godot::Dictionary dynamic_templates;
	godot::Array solids, ledges, surfaces;
	godot::Callable players_script;
	godot::Ref<CaveBossKernel> kernel;
	bool kernel_checked = false;

	void _emit(const char *kind, const godot::Dictionary &values = godot::Dictionary());
	double _uniform(const godot::Variant &pair);
	godot::Dictionary _new(const godot::String &kind, const godot::String &vid, const godot::Array &pos,
			godot::Dictionary fields = godot::Dictionary());
	void _remove(godot::Dictionary row, const godot::String &reason = "INTERNAL", bool native = false);
	void _effect(const godot::Array &pos);
	void _round(int64_t number);
	void _body();
	void _phase();
	bool _weak_all_dead() const;
	void _mouths();
	double _corner_y(double height) const;
	int64_t _schedule_sink(int64_t rise);
	void _schedule_claw(const godot::Dictionary &mouth, const char *kind, int64_t number);
	void _releases();
	void _spawn_hives();
	godot::Variant _insect(const godot::Array &pos, int64_t parent, int64_t facing);
	CaveBossKernel *_native();
	void _fly(godot::Dictionary row, double dt);
	void _ball(godot::Dictionary row, double dt);
	godot::Dictionary _spawn_roller(const godot::Array &pos);
	void _roller(godot::Dictionary row, double dt);
	void _consume_roller(godot::Dictionary row);
	void _pools(godot::Dictionary row, const godot::Variant &surface = godot::Variant());
	void _actors(double dt);

protected:
	static void _bind_methods();

public:
	MB_FIELD(godot::Dictionary, scene)
	MB_FIELD(godot::Dictionary, rules)
	MB_FIELD(godot::Ref<godot::RandomNumberGenerator>, rng)
	MB_FIELD(double, time)
	MB_FIELD(godot::String, state)
	MB_FIELD(godot::Dictionary, players)
	MB_FIELD(godot::Array, events)
	MB_FIELD(int64_t, weak_round)
	MB_FIELD(int64_t, body_number)
	MB_FIELD(double, deadline)
	MB_FIELD(godot::Array, body_pos)
	MB_FIELD(double, body_at)
	MB_FIELD(double, body_leg)
	MB_FIELD(double, transition_at)
	MB_FIELD(double, death_at)
	MB_FIELD(godot::Dictionary, mouths)
	MB_FIELD(godot::Dictionary, actors)
	MB_FIELD(godot::Dictionary, retired)
	MB_FIELD(int64_t, _next_id)
	MB_FIELD(double, hives_due)
	MB_FIELD(bool, hives_spawned)
	MB_FIELD(double, next_roller)
	MB_FIELD(double, next_explosion)
	MB_FIELD(bool, roller_started)
	MB_FIELD(godot::Dictionary, stats)
	MB_FIELD(godot::Array, releases)

	CaveBossController();

	// CaveBossMission.overlap / sweep_box and Controller._roller_contact
	static bool overlap(const godot::Array &a, const godot::Array &b);
	static double sweep_box(const godot::Array &start, const godot::Array &end, const godot::Array &size, const godot::Array &wall);
	static godot::Variant roller_contact(const godot::Array &start, const godot::Array &end, const godot::Array &size, const godot::Array &rect,
			bool platform);

	// Controller._init(mission, seed): the mission's data and the script's
	// players function.
	void setup(const godot::Dictionary &p_scene, const godot::Dictionary &p_entities, const godot::Dictionary &p_dynamic,
			const godot::Array &p_solids, const godot::Array &p_ledges, const godot::Array &p_surfaces, int64_t p_seed,
			const godot::Callable &p_players_script);
	void emit(const godot::String &kind, const godot::Dictionary &values);
	godot::Array drain();
	void set_players(const godot::Dictionary &all);
	void start();
	godot::Array chain_positions(const godot::Dictionary &mouth) const;
	godot::Array add_damage(double value, int64_t objid, const godot::Variant &player_id);
	godot::Array native_destroy(int64_t objid, int64_t reason);
	godot::Array step(double dt);
	godot::Dictionary status() const;
};
