#pragma once

// A save's items (scripts/player_stats.gd _apply_saved_items, _item_from_save
// and _item_from_save_for_shell), items/player lane module IP4: which
// catalogue item each saved record stands for, and where it goes.
//
// A choice is one of
//   {}                         no item
//   {"warning": text}          no item; the script pushes the warning
//   {"id": id, "form": n}      Items.create_form(id, n)
//   {"id": id, "mods": mods}   Items.create_item(id, mods)
// and the script makes the ItemData from it. For a form-locked item the form
// is the first whose modifiers equal the saved ones (else the first form), as
// the script finds it by making each candidate. `items` is the Items
// autoload's _items (id -> ItemData, read through Object::get) or, engine-
// free, id -> a Dictionary of the item's fields (ItemCatalogue.item).
// Where the script would stop on a type error these answer null and the
// script answers instead. Script reference: player_stats.gd's
// _apply_saved_items_script and _item_from_save_script
// (BARSTEAK_GLUE_NATIVE=0); tools/player_save_items_native_verify.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

class PlayerSaveItems : public godot::RefCounted {
	GDCLASS(PlayerSaveItems, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// _item_from_save(entry): a choice, or null
	static godot::Variant from_save(const godot::Variant &entry, const godot::Dictionary &items);
	// _apply_saved_items' items: {"legacy": bool, "loadouts": [[shell,
	// {slot: choice}, [choice, ...]], ...], "stash": [[chest key, [choice,
	// ...]], ...]}, in the order the script makes them; equipment choices
	// must be usable by their shell (the caller checks the made item), or null
	static godot::Variant plan(const godot::Dictionary &data, const godot::String &loadout_shell,
			const godot::Array &combat_shells, const godot::Array &slot_order, int64_t inventory_capacity,
			const godot::Dictionary &items);
};
