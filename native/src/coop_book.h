#pragma once

// retail_game.gd's co-op ledger books, engine-free (lane R, module R16): the
// GDScript ServerGlue does not already run (its object rows have their own
// copy of _coop_value / _coop_flush, server_glue_rows.cpp).
//  * start(record)                          _coop_wanted's new ledger
//  * value(record, oid, hp, now, wall)      _coop_value: the HITPOINTS to
//      publish for an object whose true value is hp
//  * flush(record, oid, t, now)             _coop_flush: the losses credited
//      since the last publication become relays and history
//  * end(record, out, corner)               _coop_end: forget what is no
//      longer published, keep own_credit, add the ledger row (corner: the
//      room's map_bounds().position, used the first time only)
//  * arrivals(record, key, in_world, locations)   _coop_arrivals
//  * published(record, objects)             _coop_published
//  * client(record, cs, expected, observed, credit_lows, now)
//      _coop_client: [its state, made new, gone blind now]
//  * value_seen / flush_seen(..., low_view)   the same with the clients'
//      lowest view already read (_coop_low_view): never null for the view
//  * books_ok(record)   every ledger book well formed (no null ahead)
//  * low_view(record, states, locations)   _coop_low_view (`states`: each
//      client's coop_state); begin(record, now, low_view)   _coop_begin
// Null where the script would stop on a GDScript type error, or where it
// must first read the clients' views (_coop_low_view: their metas), before
// anything has changed; the script answers then. Script references:
// _coop_value_script, _coop_flush_script, _coop_end_script,
// _coop_arrivals_script, _coop_published_script, _coop_client_script and
// _coop_wanted_script in retail_game.gd (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

class CoopBook : public godot::RefCounted {
	GDCLASS(CoopBook, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static void start(godot::Dictionary record);
	static godot::Variant value(godot::Dictionary record, int64_t oid, int64_t hp, int64_t now, int64_t wall);
	static godot::Variant flush(godot::Dictionary record, int64_t oid, const godot::Variant &t, int64_t now);
	static godot::Variant value_seen(godot::Dictionary record, int64_t oid, int64_t hp, int64_t now, int64_t wall, int64_t low_view);
	static godot::Variant flush_seen(godot::Dictionary record, int64_t oid, const godot::Variant &t, int64_t now, int64_t low_view);
	static bool books_ok(const godot::Dictionary &record);
	static int64_t low_view(const godot::Dictionary &record, const godot::Dictionary &states, const godot::Dictionary &locations);
	static godot::Variant begin(godot::Dictionary record, int64_t now, int64_t low_view);
	static godot::Variant value_core(godot::Dictionary record, int64_t oid, int64_t hp, int64_t now, int64_t wall, const int64_t *view);
	static godot::Variant flush_core(godot::Dictionary record, int64_t oid, const godot::Variant &t, int64_t now, const int64_t *view);
	static godot::Variant end(godot::Dictionary record, godot::Dictionary out, const godot::Vector2 &corner);
	static godot::Variant arrivals(godot::Dictionary record, const godot::String &key, const godot::Dictionary &in_world,
			const godot::Dictionary &locations);
	static godot::Variant published(godot::Dictionary record, const godot::Dictionary &objects);
	static godot::Variant client(godot::Dictionary record, const godot::Dictionary &cs, const godot::Dictionary &expected,
			const godot::Dictionary &observed, godot::Dictionary credit_lows, int64_t now);
};
