#pragma once

// retail_game.gd _capture_node's row making, engine-free (lane R, module R1):
// the 2000000+ interact rows (an Interactable's prompt box, its description
// and reaction, and the press target it leaves in record.targets or
// record.walkins), a Toaster station's 3000000+ screen row, and the 3000000+
// art row of a shown BpbSprite (its clip, its transform as the native object
// fields, its hat-stock and shot layers, its hit-flash link to the receiver's
// 3500000+ hurtbox). The inputs are node-free tables ("entries") that
// retail_game.gd makes from the nodes (_interact_entry, _sprite_entry), so a
// server without Godot can make the same rows from an exported table
// (game/tools/capture_table_export.gd; decode_entry reads its JSON form).
//  * interact_row(entry, ctx)               [oid, props, target, walk_in, screen|null]
//  * sprite_row(entry, ctx, record, out)    [oid, row, rotates_now, hurtbox_meta|null]
//      (it puts the row into `out`, keeps record.sprite_flash and names the
//      receiver's hurtbox vid, as the script does)
//  * sprite_orientation(x_axis, y_axis, facing, turns, old_form)
//  * decode_entry(json_entry)               [x, y] -> Vector2, [x, y, w, h] -> Rect2
// Null where the script would stop on a GDScript type error (the tables come
// from the script itself, so only a malformed table can); nothing has been
// changed then. Script references: _interact_rule_script and
// _sprite_rule_script in retail_game.gd (BARSTEAK_GLUE_NATIVE=0), the node
// versions; game/tools/capture_rows_native_verify.gd holds table versions.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2.hpp>

class CaptureRows : public godot::RefCounted {
	GDCLASS(CaptureRows, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	static constexpr int64_t INTERACT_BASE = 2000000;
	static constexpr int64_t ART_BASE = 3000000;
	static constexpr int64_t HURTBOX_BASE = 3500000;
	static godot::Variant interact_row(const godot::Dictionary &entry, const godot::Dictionary &ctx);
	static godot::Variant sprite_row(const godot::Dictionary &entry, const godot::Dictionary &ctx, godot::Dictionary record, godot::Dictionary out);
	// [orientation fields, rotates_now]
	static godot::Array sprite_orientation(const godot::Vector2 &x_axis, const godot::Vector2 &y_axis, double facing, bool turns, bool old_form);
	static godot::Variant decode_entry(const godot::Dictionary &entry);
	// Godot's Math::wrapf
	static double wrapf(double value, double min, double max);
};
