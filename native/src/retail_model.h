#pragma once

// The chat commands' character model, engine-free (items/player lane module
// IP12): server/retail_character.gd read_native on a plain model, the state
// RetailCharacterWrite.plain_rest (IP11) writes back. The state is the
// RetailCharacter's members as a Dictionary (shell, _last_combat_shell,
// shell_storage, equipment, inventory_slots, shell_equipment,
// shell_inventory_slots, shell_cosmetics, shell_cosmetic, boost_filled,
// shell_boost_filled, the derived stats _recompute_from_boosts sets,
// health, energy, implant_slot_unlocked, player_name, godmode, ec, uc, keys,
// stash, level, experience, mission_completions, quick_mode, document);
// `equipment`, `inventory_slots` and `boost_filled` are the active shell's own
// containers, as on the Godot model. Items are their fields
// (ItemCatalogue.create_item, or the base's with_modifiers for a form-locked
// item) with the ItemProperties they came from under "retail_native_item".
//
// The plan is RetailCharacterRead's (IP5) on ItemCatalogue's items and the
// catalogue's type index (NewPlayerTables.type_index); the stats are
// PlayerBoostStats.recompute's (P2). `names` is the server catalogue's name
// table (NewPlayerTables.catalogue_names). Null where the script would stop
// on a type error. tools/retail_model_native_verify holds it to the script.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/variant.hpp>

class RetailModel : public godot::RefCounted {
	GDCLASS(RetailModel, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// a new RetailCharacter's members, as a plain model
	static godot::Dictionary fresh();
	// read_native(document, live) on a copy of `state`: the new state, or null
	static godot::Variant read(const godot::Dictionary &document, const godot::Dictionary &live, const godot::Dictionary &state,
			const godot::Dictionary &names);
	// save_data(false) of the state (IP15; PlayerSaveData.character_plain):
	// the loadout shell's gear is remembered in `state` first, as on the model
	static godot::Variant save_data(godot::Dictionary state);
	// apply_save_data(data, false) (IP16: /loadcode, the starting profile):
	// [whether it loaded, the new state], or null where the script would stop
	static godot::Variant apply_save(const godot::Dictionary &state, const godot::Dictionary &data);
	// write_native(before, replace_items) (IP15): P6's write_changes of the
	// state's changed fields into its document, then write_rest
	static godot::Variant write_native(const godot::Dictionary &state, const godot::Dictionary &before, bool replace_items,
			const godot::Dictionary &names);
	// _write_native_rest(out, replace_items) of the state (IP11's plain_rest)
	static godot::Variant write_rest(const godot::Dictionary &state, const godot::Dictionary &out, bool replace_items,
			const godot::Dictionary &names);
};
