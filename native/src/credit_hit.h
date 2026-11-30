#pragma once

// retail_game.gd _credit_hit, engine-free (lane R, module R24), for the
// no-Godot server's run rooms: one credit of `fresh` from a client on an
// object it hit, with the object as plain data ({props, alive, meta, host})
// as RunRows publishes it. The kernel's own reaction (WorldHost.on_damage)
// sits in the middle, so the credit is two calls around it:
//  * hit(cx, oid, object, before, after, hp, remaining, fresh, by_view)
//      up to the kernel: Extra Hit (cx.kick.extra_hit), the pool's low, the
//      tally (MissionRewards.tally on cx.mission_damage), the object's hit
//      points (an encounter's floor in below-zero rooms), credited_at, the
//      hidden-HP and own credits. Returns {kill_pending, credit_local,
//      on_damage (the amount to hand the kernel, -1 none), then (call
//      after() once the kernel has answered), pending (for after())}
//  * after(cx, oid, object, before, pending, own_state, late, by_view)
//      past the kernel: hp_pending, a below-zero own credit, the co-op
//      credit and its extra, the Extra Hit's number (cx.extra_numbers).
//      Returns {kill_pending, remove (REASON_HITPOINTS)}
//  * dummy(cx, oid, before, after, hp, remaining, fresh, by_view, lows)
//      the hub's training dummy (main's snap58 branch: a jump of
//      DUMMY_REBASE or more is the published value changing): {kill_pending,
//      credit_local, take_damage (-1 none)}; `lows` is the player's dummy_low
//  * absent(object, hp, now) / absent_removes(object)   _credit_absent: an
//      enemy the client killed unseen: its hit points 0, credited_at, the
//      kernel's on_damage(hp), then whether it goes (REASON_HITPOINTS)
//  * gate_hit(cx, object) / gate_removes(object, removetype)   _gate_report's
//      hit on a gate's object (after CreditRules.gate_report): the tally, its
//      1 hit point, the kernel's on_damage(1), then whether it goes
//  * resync(record, oid, seen, credit_lows, missing, coop)   _credit_resync:
//      the Delta that makes the object again on the client, its books
// cx: {record, id, kick, hidden_now, credit_lows, extra_numbers,
// mission_damage, below_zero_credit (_below_zero_credit), population
// (_population of the room), now, wall}. Null, having changed nothing, where
// anything read is malformed. Reference: _credit_hit in retail_game.gd
// (the WorldObject and TrainingDummy branches).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>

class CreditHit : public godot::RefCounted {
	GDCLASS(CreditHit, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Variant hit(const godot::Dictionary &cx, int64_t oid, godot::Dictionary object, const godot::Dictionary &before,
			const godot::Dictionary &after, int64_t hp, int64_t remaining, int64_t fresh, bool by_view);
	static godot::Variant after(const godot::Dictionary &cx, int64_t oid, godot::Dictionary object, const godot::Dictionary &before,
			const godot::Dictionary &pending, const godot::Dictionary &own_state, bool late, bool by_view);
	static godot::Variant absent(godot::Dictionary object, int64_t hp, int64_t now);
	static bool absent_removes(const godot::Dictionary &object);
	static godot::Variant gate_hit(const godot::Dictionary &cx, godot::Dictionary object);
	static bool gate_removes(const godot::Dictionary &object, int64_t removetype);
	static godot::Variant resync(godot::Dictionary record, int64_t oid, godot::Dictionary seen, godot::Dictionary credit_lows, godot::Dictionary missing,
			bool coop);
	static godot::Variant dummy(const godot::Dictionary &cx, int64_t oid, const godot::Dictionary &before, const godot::Dictionary &after, int64_t hp,
			int64_t remaining, int64_t fresh, bool by_view, godot::Dictionary lows);
};
