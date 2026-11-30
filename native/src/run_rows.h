#pragma once

// retail_game.gd _objects' rows of a world host's objects, engine-free (lane
// R, module R19): _object_rows_script (natively ServerGlue.object_rows, on
// WorldObjects) with every object as plain data, for the no-Godot server's
// run rooms.
//  * object_rows(record, dynamic, out, pools, opts)
//      dynamic: {oid: {props: {...}, alive: bool, meta: {...}}}, meta the
//      WorldObject's metas this reads (refusing, encounter_hp, credited_at,
//      placed, retail_shield_at); pools: the room's damage pools of the last
//      publication; opts: {coop, solo, kernel_events, live_laws, hidden_vids,
//      counter_vids, death_zero_vids (the script's HIDDEN_HP_VIDS,
//      BARRICADE_TURRET_VIDS, HIDDEN_HP_DEATH_ZERO), now (ms), wall (ms),
//      low_view (_coop_low_view, read once: with teammates)}.
//      Each live object's row goes into `out` (its hit points gated, held,
//      hidden or co-op valued; its client law; no interactlabel), the
//      record's books are kept (damage_pools, floors, ungated, refusing,
//      refusal_end, rearm, own_credit, hidden, gate_revision, client_laws,
//      the co-op ledger), `receivers` and `targets` (box + node: the object's
//      own data) are filled, and a refused credit restores the object's hit
//      points (its props and meta change as the WorldObject's do). Returns
//      the lines the script prints (RETAIL_HP_REFUSED ...).
//  * keep_target_boxes(record, now, history_ms)   _keep_target_boxes_script
//  * static_rows(record, out, objects, dynamic, dynamic_ids, host)   the
//      room data's static rows (_static_row's copies), as _objects skips them
//  * finish_books(record, out, corner)   past the rows: each object's first
//      and value-changing publication, the gate beacon (_gate_beacon; corner:
//      map_bounds().position, read the first time), the stale books
//  * hit_sounds(out, table, silent)   _hit_sounds (HIT_SOUNDS,
//      SILENT_SOUND_PREFIXES)
// object_rows answers null, having changed nothing, where anything it reads is malformed (the
// script would stop on a type error). The reference: _object_rows_script in
// retail_game.gd (with the snap58 _client_law / _live_law / _marker_flight).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/vector2.hpp>

class RunRows : public godot::RefCounted {
	GDCLASS(RunRows, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Variant object_rows(godot::Dictionary record, const godot::Dictionary &dynamic, godot::Dictionary out, const godot::Dictionary &pools,
			const godot::Dictionary &opts);
	static void keep_target_boxes(godot::Dictionary record, int64_t now, int64_t history_ms);
	static void static_rows(godot::Dictionary record, godot::Dictionary out, const godot::Array &objects, const godot::Dictionary &dynamic,
			const godot::Dictionary &dynamic_ids, bool host);
	static void finish_books(godot::Dictionary record, godot::Dictionary out, const godot::Vector2 &corner);
	static void hit_sounds(godot::Dictionary out, const godot::Dictionary &table, const godot::Array &silent);
	// The press targets of a room host that writes its own rows (the
	// standalone's RetailRunRoom, GodotRunRoom, MaRunRoom; C++ only, not
	// bound): _objects' start, the targets' boxes kept (_keep_target_boxes,
	// PRESS_HISTORY_MS) and the targets made anew, then _object_rows_script's
	// last step for each live object it publishes, interact > 0: a target,
	// its box WorldObject.rect_logical (mp / 512), its node the object's
	// props (PlayRules: a world object, pressed through the room's interact).
	static constexpr int64_t PRESS_HISTORY_MS = 2000; // retail_game.gd PRESS_HISTORY_MS
	static void press_targets_begin(godot::Dictionary record, int64_t now);
	static void press_target(godot::Dictionary record, int64_t oid, const godot::Dictionary &props);
};
