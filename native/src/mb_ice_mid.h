#pragma once

// The Elite Frozen Blight Mid, the Crossbeast (game/scripts/missions/
// ice_mid.gd, IceMidMission), in native code: lane MB module MB1.
//   - generate / index: Pack._generate (the room rolled from the seed) and
//     Pack._init's solids, ledges and row runs;
//   - the rest: IceMidMission.Controller, field for field (MB_FIELD
//     properties of the script's names and shapes), method for method.
// Script references: Pack._generate_script / _index_script and the inner
// Controller (BARSTEAK_GLUE_NATIVE=0, or a library without this class);
// tools/ice_mid_native_verify.
//
// The one external input of a shape the script could stop on is the players
// snapshot (set_players). Where any entry would make the script stop on a
// type error, the native code changes nothing and calls the script's own
// IceMidMission._players_script on this object instead (`players_script`),
// which fills `players` up to the entry it stops on, as the script does.
// generate answers null where the script would stop on the base templates.

#include "mb_rules.h"

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/callable.hpp>

class IceMidController : public godot::RefCounted {
	GDCLASS(IceMidController, godot::RefCounted)

	// Pack
	godot::Dictionary templates, entities, scene, runs, dynamic;
	godot::Array solids, ledges;
	godot::Callable players_script;

	void _emit(const char *kind, const godot::Dictionary &fields = godot::Dictionary()) { mb::emit(events, time, kind, fields); }
	void _pose(int64_t pose);
	void _state(const godot::String &s);
	godot::Array _support(double y, double x) const;
	godot::Dictionary _vertical_options() const;
	void _choose_move();
	void _edge_attack();
	godot::Dictionary _new(const char *vid, double x, double y, const godot::Dictionary &fields = godot::Dictionary());
	void _remove(godot::Dictionary actor, const godot::String &reason = "INTERNAL");
	void _throw();
	void _split(godot::Dictionary actor, const godot::String &reason);
	void _fire_tick(double dt);
	void _boss_tick(double dt);
	void _phase_tick();
	void _die();

protected:
	static void _bind_methods();

public:
	MB_FIELD(int64_t, seed_value)
	MB_FIELD(godot::Ref<godot::RandomNumberGenerator>, rng)
	MB_FIELD(double, time)
	MB_FIELD(double, remainder)
	MB_FIELD(godot::String, state)
	MB_FIELD(godot::Dictionary, players)
	MB_FIELD(godot::Array, events)
	MB_FIELD(godot::Dictionary, actors)
	MB_FIELD(godot::Array, rays)
	MB_FIELD(godot::Dictionary, retired)
	MB_FIELD(int64_t, next_id)
	MB_FIELD(godot::Dictionary, boss)
	MB_FIELD(double, damage)
	MB_FIELD(double, started_at)
	MB_FIELD(int64_t, phase)
	MB_FIELD(double, phase_started)
	MB_FIELD(godot::Array, phase_history)
	MB_FIELD(int64_t, shots)
	MB_FIELD(int64_t, volleys)
	MB_FIELD(int64_t, splits)
	MB_FIELD(godot::Array, pending)
	MB_FIELD(double, next_sync)
	MB_FIELD(double, until)
	MB_FIELD(double, landing_y)
	MB_FIELD(double, vertical_v)

	IceMidController();

	// Pack._generate(base, seed): [templates, scene, last terrain id], or
	// null where the script would stop (a base template missing or not a
	// Dictionary).
	godot::Variant generate(const godot::Dictionary &base, int64_t seed) const;
	// Pack._init's loop: [solids, ledges, runs]
	godot::Array index(const godot::Dictionary &room_templates, const godot::Dictionary &room_scene) const;

	// Controller._init(pack, seed): the pack's fields, the map's dynamic
	// templates (IceMidMission.dyn's source) and the script's players
	// function; then prepare().
	void setup(const godot::Dictionary &p_templates, const godot::Dictionary &p_entities, const godot::Dictionary &p_scene,
			const godot::Array &p_solids, const godot::Array &p_ledges, const godot::Dictionary &p_runs, const godot::Dictionary &p_dynamic,
			int64_t p_seed, const godot::Callable &p_players_script);
	void prepare();
	void emit(const godot::String &kind, const godot::Dictionary &fields);
	godot::Array drain();
	void set_players(const godot::Dictionary &all);
	void start();
	godot::Array add_damage(double value, int64_t objid, int64_t player);
	godot::Array native_destroy(int64_t oid, int64_t reason);
	godot::Array step(double dt);
	godot::Dictionary status() const;
};
