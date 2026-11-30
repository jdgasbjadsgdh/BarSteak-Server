#pragma once

// retail_character.gd new_player_tables(), engine-free (items/player lane
// module IP9): the plain data RetailCharacterNative::new_player (P7) makes a
// newcomer's character from -- per catalogue item its native type for each
// count of applied modifiers (the count names the item: ItemData's tier
// prefix), slot, shells, modifier specs, forms and own modifiers; each combat
// shell's boost table; and the scripts' constants (player_stats.gd,
// retail_character.gd, key_depository.gd, mission_score.gd). The items come
// from ItemCatalogue's table (IP3), their types as RetailItemCodec::item_type
// finds them: the item's own native type, else the catalogue's type for its
// name, its id, or its loot clip (ItemCatalogue::loot_clip).
//
// `names` is the server catalogue's name table as StarBreakServer keeps it
// (`catalogue_names`: bundled items by name and loot clip, added ones by
// name). For the standalone server in place of the exported
// data/new_player/new_player_tables.json. tools/new_player_tables_native_verify
// holds it to the script on the hub's catalogue.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class NewPlayerTables : public godot::RefCounted {
	GDCLASS(NewPlayerTables, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// StarBreakServer's item_names: `bundled` the recorded ItemDescriptions in
	// their order (name and loot clip), `added` those registered after (name),
	// keys with or without their trailing underscores
	static godot::Dictionary catalogue_names(const godot::Array &bundled, const godot::Array &added);
	// RetailItemCodec::item_type of an item's fields (`display_name` as given)
	static int64_t item_type(const godot::Dictionary &fields, const godot::Dictionary &names);
	// new_player_tables()
	static godot::Dictionary tables(const godot::Dictionary &names);
	// retail_character.gd _fill_item_ids (RetailItemCodec.type_index): native
	// type -> catalogue id, over the ids in order (a later id of one type wins)
	static godot::Dictionary type_index(const godot::Dictionary &names);
	// retail_character.gd roll_steps(): {native type: {stat: one roll's
	// StatBoost val}} of every item that rolls a modifier more than once (IP10),
	// what StarBreakServer.set_roll_steps takes
	static godot::Dictionary roll_steps(const godot::Dictionary &names);
	// the command model's tables (IP12): types, slots, boost_fields, item_stats,
	// stash_keys, inventory_capacity, combat_shells, configs (each combat
	// shell's boost table), count_properties, bays
	static godot::Dictionary model_tables();
};
