#pragma once

// The item rolls behind chests, engine-free (items/player lane module IP17):
// scripts/world/mission_chests.gd roll_contents' native path (KillDrops,
// module 10) with its gear made as plain items -- each item's fields
// (ItemCatalogue.create_item, IP3) where the script makes an ItemData --
// so a server without the engine can fill a boss or midboss chest. The
// modifier ranks are KillDrops::roll_gear_modifiers', drawn from the same
// RandomNumberGenerator in the same order as the script's, so one seed gives
// the same chest.
//
// `rules` and `drop_tables` are what mission_chests.gd builds for
// KillDrops.roll_chest_contents (its `rules` dictionary, MissionDrops.ROLL_TABLES);
// `implants` is mission_chests.gd IMPLANTS ({"regular": [...], "inferior":
// {id: weight}}), for its _inferior_only. tools/chest_rolls_native_verify
// holds the chests to the script's, item by item.

#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>

class ChestRolls : public godot::RefCounted {
	GDCLASS(ChestRolls, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// roll_gear(id, rng, count): the item's fields with rolled modifiers, or null
	static godot::Variant roll_gear(const godot::String &id, const godot::Ref<godot::RandomNumberGenerator> &rng, int64_t count,
			double upper_roll);
	// roll_prototype(id, rng): four modifiers, or null
	static godot::Variant roll_prototype(const godot::String &id, const godot::Ref<godot::RandomNumberGenerator> &rng);
	// _inferior_only(specs, rng): every regular implant swapped for an Inferior one, in place
	static void inferior_only(godot::Array specs, const godot::Ref<godot::RandomNumberGenerator> &rng, const godot::Dictionary &implants,
			double upper_roll);
	// roll_contents: the chest's specs, gear as {"gear": item fields}
	// mission_chests.gd _add_standard on plain items (KillDrops'
	// add_standard_with): one standard piece into `out`
	static void add_standard(godot::Array out, const godot::Ref<godot::RandomNumberGenerator> &rng, const godot::Dictionary &rules);
	static godot::Array roll_contents(const godot::Ref<godot::RandomNumberGenerator> &rng, const godot::Dictionary &rules,
			const godot::Dictionary &drop_tables, const godot::Dictionary &implants);
};
