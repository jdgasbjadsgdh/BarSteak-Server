#pragma once

// retail_game.gd's telepad presentation, engine-free (helper A, module A3):
// the Underground Base's telepads as the live server shows them
// (_telepad_presentation, _end_telepad_fx; the measurements are beside those
// in retail_game.gd).
//  * present  a publication's pads: which anchors pair up (an anchor's
//             teleport reaction, its pad the next object), who stands on
//             which, a use (a player's position jumping from an anchor to its
//             partner, more than JUMP_PX), both pads lit for LIT_MS, and each
//             use's two dumb.teleportfx creates with the times they end.
//  * fx_due   the flashes to destroy in a room now, and the list kept.
// The script keeps the map test, the players' positions, the clock, the sends
// and the log. Null where the script would stop on a GDScript type error; it
// answers then, and nothing has been changed. Script references:
// retail_game.gd _telepad_present_script, _telepad_fx_due_script
// (BARSTEAK_GLUE_NATIVE=0).

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class TelepadFx : public godot::RefCounted {
	GDCLASS(TelepadFx, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static constexpr int64_t FX_IDS = 6100000; // TELEPAD_FX_IDS
	static constexpr double JUMP_PX = 80.0; // TELEPAD_JUMP_PX
	static constexpr int64_t LIT_MS = 280; // TELEPAD_LIT_MS
	static constexpr int64_t FX_MS = 594; // TELEPAD_FX_MS
	// {} no pads here; else {"uses": [[from, to, client] ...], "creates": [a
	// use's two creates ...], "ends": [[due, key, objid] ...], "fx_next"}.
	// `feet`: client id -> Vector2 of the players in this room.
	static godot::Variant present(godot::Dictionary record, godot::Dictionary out, const godot::String &key, const godot::Dictionary &locations,
			const godot::Dictionary &feet, int64_t now, int64_t fx_next);
	// [due destroys, kept rows]
	static godot::Variant fx_due(const godot::Array &ends, const godot::String &key, int64_t now);
	static godot::Array constants();
};
