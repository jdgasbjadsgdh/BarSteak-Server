#pragma once

// ItemData (scripts/item_data.gd), an item's rules, engine-free (items/player
// lane module IP2): its properties and their defaults as data, the modifiers
// an instance takes (with_modifiers: which, at what rank, the properties they
// change and the tier-prefixed name), how many it carries, a modifier named
// the way a player types it, the tooltip's rows and modifier lines, and the
// number formatting they use.
//
// `item` is an ItemData (its properties read through Object::get, as the
// script reads its own) or, engine-free, a Dictionary of its fields with the
// missing ones at ItemData's defaults (`defaults()`). Where the script would
// stop on a GDScript type error these answer null and the script answers
// instead (player_stats_values.h, ip_values.h). Script reference:
// item_data.gd's _*_script functions (BARSTEAK_GLUE_NATIVE=0);
// tools/item_data_native_verify.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

class ItemDataRules : public godot::RefCounted {
	GDCLASS(ItemDataRules, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// every @export property of ItemData and its default, in declaration order
	static godot::Dictionary defaults();
	// SLOT_KEYS, SLOT_LABELS, MAX_APPLIED_MODIFIERS, MODIFIER_TIER_PREFIX,
	// COUNT_MODIFIER_PROPERTIES, TOOLTIP_ROW_PROPERTIES, the four sort-rank
	// lists, MODIFIER_ORDER_OVERRIDE, QUICK_SHOT_ANIM_SPEED_BOOST
	static godot::Dictionary tables();

	// with_modifiers(requested): {"applied", "base" (modifier_base_values),
	// "set" (property -> its new value), "display_name"}; the caller applies
	// them to `item.duplicate(true)`; a base value that is a container is the
	// instance's own there (the script's holds its instance's). Null where the
	// script would stop.
	static godot::Variant with_modifiers(const godot::Variant &item, const godot::Dictionary &requested);
	static godot::Variant modifier_count(const godot::Variant &item);
	static godot::Variant is_count_modifier(const godot::Variant &spec);
	static godot::Variant modifier_weight(const godot::Variant &spec, int64_t rank);
	static godot::Variant modifier_key(const godot::Variant &item, const godot::String &alias);
	static godot::Variant modifier_names(const godot::Variant &item);
	static godot::Variant modifier_input_to_rank(const godot::Variant &item, const godot::String &key, int64_t value);
	// Array[Dictionary] of {"text", "modified"}
	static godot::Variant tooltip_rows(const godot::Variant &item);
	static godot::Variant tooltip_lines(const godot::Variant &item);
	static godot::Variant modifier_tooltip_lines(const godot::Variant &item);

	static godot::String trim_number(double value);
	static godot::String signed_percent(double fraction);
	static godot::String normalize_key(const godot::String &value);
	static godot::String title_from_key(const godot::String &value);
};
