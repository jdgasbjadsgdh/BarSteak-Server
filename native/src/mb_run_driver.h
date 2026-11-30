#pragma once

// The run room's kernel driver (game/scripts/missions/full_run.gd) with
// plain inputs and outputs, for the no-Godot server: lane MB module MB12.
// Asked for by the main port session (2026-11-22): "which command to send
// next for a room (players' inputs in, kernel step out) and what a reply
// changes (object creates, updates, destroys, events) as Dictionaries";
// WorldHost and the nodes stay in the script.
//
// Entry points (static, Variant containers only, no Object):
//   RunDriver.run_props(raw)            FullRun._run_props: ints, the client's
//                                       defaults, the hurting volume
//   RunDriver.step_command(role, waiting, rows, feedback, interact, progress)
//                                       FullRun._step_command_script with the
//                                       player rows given (FullRun._players
//                                       reads the nodes)
//   RunDriver.step_send(waiting, interval, in_flight)
//                                       FullRun.step's send rule: [send, waiting
//                                       after]
//   RunDriver.snapshot_ops(rows, existing, local_ids, replaced, walk_in,
//                          static_ids, sc)
//                                       _poll's reconcile of a reply's objects
//   RunDriver.event_ops(events, local_ids, existing)
//                                       FullRun._native_event over a reply's
//                                       events
// An op is an Array in the script's call order: ["clear", id, keys],
// ["set", id, values], ["create", id, props], ["destroy", id] /
// ["destroy", id, reason], ["friendly", id], ["boss_fall", id],
// ["move", id, x, y, dt], ["sound", id, name], ["shake", magnitude,
// duration], ["flash", start, hold, end, color], ["title", text, x, y],
// ["announce", text], ["say", speaker, text], ["damage", id, value].
// `existing` is {id: props} of the room's objects as the host holds them,
// in the host's order; event_ops keeps it current as its ops would (merge
// on set, keys erased on clear, removed on destroy).
// Script reference: FullRun._reconcile_script / _native_event / _step_command
// _script, applied by FullRun._apply_ops; tools/run_driver_native_verify.

#include "mb_rules.h"

#include <godot_cpp/classes/ref_counted.hpp>

class RunDriver : public godot::RefCounted {
	GDCLASS(RunDriver, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Variant run_props(const godot::Variant &raw);
	static godot::Dictionary step_command(const godot::String &role, double waiting, const godot::Array &rows, const godot::Array &feedback,
			const godot::Array &interact, const godot::Variant &progress);
	static godot::Array step_send(double waiting, double interval, int64_t in_flight);
	static godot::Variant snapshot_ops(const godot::Array &rows, const godot::Dictionary &existing, const godot::Dictionary &local_ids,
			const godot::Dictionary &replaced, const godot::Dictionary &walk_in, const godot::Dictionary &static_ids, bool sc);
	static godot::Variant event_ops(const godot::Variant &events, const godot::Dictionary &local_ids, godot::Dictionary existing);
};
