#pragma once

// player_stats.gd's save checks and value coercions (player stats port,
// module P1), over plain values:
// - shape_ok: _save_shape_ok, whether the parts apply_save_data reads are the
//   kinds it reads them as (a pasted save code is whatever text the player had);
// - int_keyed_for_save / int_keyed_from_save: {zone or object id: count} to
//   and from JSON's text keys;
// - coerce_mods / mods_equal: a saved item's modifier ranks (_item_from_save).
// Each answers null where the script would stop on a GDScript type error
// (player_stats_values.h); the script reference (`_*_script` in
// player_stats.gd, BARSTEAK_GLUE_NATIVE=0) answers then.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/variant.hpp>

class PlayerSaveShape : public godot::RefCounted {
	GDCLASS(PlayerSaveShape, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static godot::Variant shape_ok(const godot::Dictionary &data);
	static godot::Variant int_keyed_for_save(const godot::Dictionary &counts);
	static godot::Variant int_keyed_from_save(const godot::Variant &saved);
	static godot::Variant coerce_mods(const godot::Variant &raw);
	static godot::Variant mods_equal(const godot::Dictionary &a, const godot::Dictionary &b);
};
