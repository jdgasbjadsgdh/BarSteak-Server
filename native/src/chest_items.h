#pragma once

// A chest's items as the original client gets them, engine-free
// (items/player lane module IP18): retail_game.gd _offer_chest's
// ItemProperties for a chest's contents (gear as its record, the Toaster's
// gear as it came, a Super Stat as the client's own, every pickup by its loot
// clip's type) and _chest_key_items' keys for a boss-kill winner, with
// EgyPickup's clip names (egy_pickup.gd clip_name, MissionDrops.make's
// reading of a spec). Types are the server catalogue's (`names`:
// NewPlayerTables.catalogue_names of the login catalogue), else
// RetailCatalogue's own clip table (`clip_types`: IP8's "clips"), as
// RetailCatalogue.clip_type finds them; gear records are
// RetailCharacterWrite.plain_item's (IP11; `steps` the roll steps, IP10).
// Null where the script would stop on a type error (int() of a value it has no
// constructor for, String() of a number, a contents entry that is not a
// Dictionary, a kind CLIPS lacks). tools/chest_items_native_verify holds them
// to the scripts.

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

class ChestItems : public godot::RefCounted {
	GDCLASS(ChestItems, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// EgyPickup's Kind, CLIPS, EC_CLIPS, UC_CLIPS, KEY_CLIPS, ELITE_KEY_CLIP,
	// BOOST_CLIPS, SUPER_STAT
	static godot::Dictionary tables();
	// MissionDrops.make(spec).clip_name()
	static godot::Variant pickup_clip(const godot::Dictionary &spec);
	// RetailCatalogue.clip_type
	static int64_t clip_type(const godot::String &clip, const godot::Dictionary &names, const godot::Dictionary &clip_types);
	// _offer_chest's items for `contents` (MissionChests' specs, gear as item fields)
	static godot::Variant chest_items(const godot::Array &contents, const godot::Dictionary &names, const godot::Dictionary &clip_types,
			const godot::Dictionary &steps);
	// _chest_key_items' items for a winner's key zones
	static godot::Variant key_items(const godot::Array &zones, const godot::Dictionary &names, const godot::Dictionary &clip_types);
};
