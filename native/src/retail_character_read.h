#pragma once

// The command model reading a session's character document
// (server/retail_character.gd read_native, _read_loadout and godot_item),
// items/player lane module IP5: what every chat command's model takes from
// the document -- the level and score, each shell's gear and bag (which
// catalogue item each ItemProperties stands for, with its modifiers decoded by
// RetailItemCodec), cosmetics and boosts (RetailShellStats), the Home bays,
// the active shell, hit points, ammo, the implant slot, the name, EC, UC, the
// keys and the Home chests.
//
// An item choice is {} (no item: an unknown type) or {"id": the catalogue id,
// "mods": modifiers, "props": the ItemProperties}; the script makes the
// ItemData from it as godot_item does (Items.create_item, else the base's
// with_modifiers, the record kept as meta). `items` is the Items autoload's
// _items, `item_ids` the model's native type -> id table (_fill_item_ids; null
// while it is not filled: the first item read answers {"fill_ids": true}, and
// the caller fills it and asks again, as godot_item fills it on first use),
// `configs` each combat shell's boost table (get_boost_config), `tables` the
// script's constants (TYPES, SLOTS, BOOST_FIELDS, ITEM_STATS, STASH_KEYS,
// INVENTORY_CAPACITY, COMBAT_SHELLS). Where the script would stop on a type
// error these answer null and the script answers instead. Script reference:
// retail_character.gd's _read_native_script, _read_loadout_script and
// _godot_item_script (BARSTEAK_GLUE_NATIVE=0); tools/retail_character_read_native_verify.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

class RetailCharacterRead : public godot::RefCounted {
	GDCLASS(RetailCharacterRead, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// godot_item(props): an item choice, or null
	static godot::Variant item(const godot::Dictionary &props, const godot::Variant &item_ids, const godot::Dictionary &items,
			const godot::Dictionary &item_stats);
	// _read_loadout(props): [shell, {slot: choice}, [choice x capacity],
	// cosmetic, boosts], or null
	static godot::Variant loadout(const godot::Dictionary &props, const godot::Variant &item_ids, const godot::Dictionary &items,
			const godot::Dictionary &configs, const godot::String &last_combat_shell, const godot::Dictionary &tables);
	// read_native(document, live): {"level", "quick_mode", "experience",
	// "mission_completions", "loadouts" (charprops' first), "bays" ([index,
	// shell] in order), "shell", "hitpoints" / "maxhitpoints" / "ammo" (absent:
	// the model's own max), "implant", "name", "godmode", "ec", "uc", "keys"
	// ([zone, count] in order), "stash" ([chest key, index, choice] in order)},
	// or null
	static godot::Variant plan(const godot::Dictionary &document, const godot::Dictionary &live, const godot::Variant &item_ids,
			const godot::Dictionary &items, const godot::Dictionary &configs, const godot::String &last_combat_shell,
			int64_t storage_size, const godot::Dictionary &tables);
};
