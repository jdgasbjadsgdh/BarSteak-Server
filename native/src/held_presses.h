#pragma once

// retail_game.gd's held presses, engine-free (lane R, module R5): a press
// near loot this client was sent waits until its kit report must be in
// (USER-REPORTED 2026-11-12: a pickup in front of a portal also went through
// it), then counts as the pickup or goes ahead. LootPress has the kit and
// spot rules; this is the loop around them.
//  * hold(held, spot, room, body, span, now, kit, wait_ms)   _hold_press's
//      decision and record: false (not held) or true (appended to `held`)
//  * count_replies(held, snapshot, now, report_ms)   _count_held_replies
//  * settle_next(held, room, kit, now, replies, history_ms)
//      _settle_held_presses for the first held press: ["gone"] (every held
//      press went with the room), ["pickup", press], ["wait"] or ["resume",
//      press, span]; `held` changes as the script's does
//  * drop_due(peer, only, bots, locations, players, kit_reports)
//      _watch_drops' test of one client: [] or [id, reports]
//  * drop_seen(seen, reports, shell, kit, room, frame)
//      [the types it lost since the last report, the report kept]
// Null where the script would stop on a GDScript type error; it answers then,
// and nothing has been changed. Script references: _hold_press_script,
// _count_held_replies_script, _settle_held_presses_script and
// _watch_drops_script in retail_game.gd (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/string.hpp>

class HeldPresses : public godot::RefCounted {
	GDCLASS(HeldPresses, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Variant hold(godot::Array held, int64_t spot, const godot::String &room, const godot::Rect2 &body, int64_t span, int64_t now,
			const godot::Array &kit, int64_t wait_ms);
	static godot::Variant count_replies(const godot::Array &held, const godot::Dictionary &snapshot, int64_t now, int64_t report_ms);
	static godot::Variant settle_next(godot::Array held, const godot::Variant &room, const godot::Array &kit, int64_t now, int64_t replies,
			int64_t history_ms);
	static godot::Variant drop_due(const godot::Dictionary &peer, int64_t only, const godot::Dictionary &bots, const godot::Dictionary &locations,
			const godot::Dictionary &players, const godot::Dictionary &kit_reports);
	static godot::Variant drop_seen(const godot::Array &seen, int64_t reports, int64_t shell, const godot::Array &kit, const godot::String &room,
			int64_t frame);
};
