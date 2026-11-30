#pragma once

// The rest of the command model's write after a command
// (server/retail_character.gd _write_native_rest, _write_loadout and
// native_item), items/player lane module IP6: for /reset and /loadcode the
// active shell's loadout, every stored shell's (its Home bay and charid) and
// the Home chests, each item's ItemProperties by RetailItemCodec (module 13)
// and each shell's boosts by RetailShellStats (module 14); then, after every
// command, the _simulator entry (level, experience, mission completions,
// quick mode). It follows RetailCharacterNative.write_changes (P6).
//
// `model` is the RetailCharacter command model, its members read through
// Object::get; `endpoint` the StarBreakServer whose catalogue gives each item's
// type; `loot_clip` and `roll_steps` the script's _item_loot_clip and
// roll_steps (called when the script would call them); `tables` its
// constants (TYPES, SLOTS, BOOST_FIELDS, ITEM_STATS, STASH_KEYS,
// COUNT_MODIFIER_PROPERTIES, COMBAT_SHELLS, each combat shell's boost table,
// the ItemData script). `out` is changed in place, as the script changes it,
// and only once everything is known: where the script would stop on a type
// error the answer is null with `out` untouched, and the script answers
// instead. Script reference: _write_native_rest_script, with _write_loadout
// and native_item (BARSTEAK_GLUE_NATIVE=0);
// tools/retail_character_write_rest_native_verify.
//
// The same writer runs engine-free on a plain model (module IP11, for the
// no-Godot server): `plain_rest` takes the model's members as a Dictionary
// (shell, _last_combat_shell, shell_storage, stash, equipment,
// inventory_slots, shell_equipment, shell_inventory_slots, shell_cosmetics,
// boost_filled, shell_boost_filled, implant_slot_unlocked, level, experience,
// mission_completions, quick_mode), each item as its fields
// (ItemCatalogue.create_item) with its kept ItemProperties under
// "retail_native_item"; each item's type comes from the server catalogue's
// name table (NewPlayerTables.catalogue_names) and the roll steps from
// NewPlayerTables.roll_steps. `split_rolls` is StarBreakServer::split_item_rolls
// engine-free. tools/retail_character_plain_write_native_verify.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/variant.hpp>

class RetailCharacterWrite : public godot::RefCounted {
	GDCLASS(RetailCharacterWrite, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// _write_native_rest(out, replace_items): `out`, or null
	static godot::Variant rest(godot::Object *model, godot::Dictionary out, bool replace_items, godot::Object *endpoint,
			const godot::Callable &loot_clip, const godot::Callable &roll_steps, const godot::Dictionary &tables);
	// native_item(item, slot): the ItemProperties ({} for none), or null
	static godot::Variant item(const godot::Variant &item, int64_t slot, godot::Object *endpoint, const godot::Callable &loot_clip,
			const godot::Callable &roll_steps, const godot::Dictionary &tables);
	// engine-free (IP11)
	static godot::Dictionary split_rolls(const godot::Dictionary &record, const godot::Dictionary &steps);
	static godot::Variant plain_item(const godot::Variant &fields, int64_t slot, const godot::Dictionary &names,
			const godot::Dictionary &steps, const godot::Dictionary &tables);
	static godot::Variant plain_rest(const godot::Dictionary &state, godot::Dictionary out, bool replace_items,
			const godot::Dictionary &names, const godot::Dictionary &steps, const godot::Dictionary &tables);
};
