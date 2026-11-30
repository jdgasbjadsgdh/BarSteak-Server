#pragma once

// retail_game.gd's credit-side rules, engine-free (lane R, module R18):
//  * gate_report(record, id, oid, before, after, seen, observed, beacon)
//      _gate_report's test and books: whether this client's reply spent its
//      hit on a gate's 1 at the gate's revision (then gate_spent and the
//      pool's low are updated; the script applies the hit to the receiver)
//  * hidden_begin(record, mode)   _hidden_begin after its mode (every client
//      here lists rows below 0): a change of mode forgets the hidden-HP
//      bosses' co-op tracks, own credits and re-arms; whether it changed
//  * noextra_words(record)        _extra_hit_controls' "noextra" list: the
//      room's damage pools and hidden-HP bosses, sorted, space separated
// Null where the script would stop on a GDScript type error, before anything
// has changed; the script answers then. Script references:
// _gate_report_script, _hidden_begin_script and _extra_hit_controls_script
// in retail_game.gd (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>

class CreditRules : public godot::RefCounted {
	GDCLASS(CreditRules, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Variant gate_report(godot::Dictionary record, int64_t id, int64_t oid, const godot::Dictionary &before, const godot::Dictionary &after,
			const godot::Dictionary &seen, const godot::Dictionary &observed, int64_t beacon);
	static godot::Variant hidden_begin(godot::Dictionary record, bool mode);
	static godot::Variant noextra_words(const godot::Dictionary &record);
};
