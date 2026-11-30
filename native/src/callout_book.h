#pragma once

// retail_game.gd _call_out's rules, engine-free (lane R, module R17): a boss
// room's callout once a mission, its draw and the performer's counters.
//  * open(mission_damage, tallies, key, locations, hidden, bots, downed, sparks)
//      the mission's tally (made if new), marked called: [tally key, the
//      draw {id: damage}], [] when it was called already. The draw: everyone
//      in the mission's rooms (`tallies`: room key -> its tally) who is not
//      invisible, not an AI teammate and still eligible (_callout_eligible:
//      not downed, never left the mission, not a Spark: `sparks`)
//  * spark_reads(mission_damage, tallies, key, locations, hidden, bots, downed)
//      the ids whose Spark state the draw reads (is_spark), in its order:
//      the script asks only for those
//  * performer_stats(character, downed)   the performer's character: its
//      _simulator callouts + 1 and, unless downed, its shell's CHARSTAT
//      callouts + 1 (MissionRewards.charstat_add, as _charstat_add)
// Null where the script would stop on a GDScript type error, before anything
// has changed; the script answers then. Script reference: _call_out_script
// in retail_game.gd (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class CalloutBook : public godot::RefCounted {
	GDCLASS(CalloutBook, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Variant open(godot::Dictionary mission_damage, const godot::Dictionary &tallies, const godot::String &key,
			const godot::Dictionary &locations, const godot::Dictionary &hidden, const godot::Dictionary &bots, const godot::Dictionary &downed,
			const godot::Dictionary &sparks);
	static godot::Variant spark_reads(const godot::Dictionary &mission_damage, const godot::Dictionary &tallies, const godot::String &key,
			const godot::Dictionary &locations, const godot::Dictionary &hidden, const godot::Dictionary &bots, const godot::Dictionary &downed);
	static godot::Variant performer_stats(godot::Dictionary character, bool downed);
};
